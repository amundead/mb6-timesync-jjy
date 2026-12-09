#include "../mb6_carrier.h"
#include <cassert>
#include <cstdio>

Timer timer{};
Operator operators[3]={};
Comparator comparators[3][2]={};
unsigned operatorCount=0;
Generator gen[2]={};
bool switchedToGpio[2]={};
int rawLevel[2]={};
bool started=false;
int failForcePin=-1,failGeneratorPin=-1;
int idx(int pin){assert(pin==25||pin==26);return pin-25;}
esp_err_t gpio_set_level(int pin,uint32_t level){rawLevel[idx(pin)]=level;return ESP_OK;}
esp_err_t gpio_set_direction(int pin,int mode){idx(pin);assert(mode==GPIO_MODE_OUTPUT);return ESP_OK;}
void esp_rom_gpio_connect_out_signal(uint32_t pin,uint32_t sel,bool invert,bool outInv){
  assert(sel==SIG_GPIO_OUT_IDX && !invert && !outInv && rawLevel[idx(pin)]==0);
  switchedToGpio[idx(pin)]=true;
}
esp_err_t mcpwm_new_timer(const mcpwm_timer_config_t *c,Timer **t){
  assert(c->count_mode==MCPWM_TIMER_COUNT_MODE_UP && c->clk_src==MCPWM_TIMER_CLK_SRC_PLL160M);
  timer={c->resolution_hz,c->period_ticks,c->group_id};*t=&timer;return ESP_OK;
}
esp_err_t mcpwm_new_operator(const mcpwm_operator_config_t *c,Operator **o){
  if(operatorCount>=3)return 1;
  *o=&operators[operatorCount++];**o={nullptr,c->group_id,0};return ESP_OK;
}
esp_err_t mcpwm_operator_connect_timer(Operator *o,Timer *t){assert(o->group==t->group);o->timer=t;return ESP_OK;}
esp_err_t mcpwm_new_comparator(Operator *o,const mcpwm_comparator_config_t *,Comparator **c){
  assert(o->timer && o->numComparators<2);
  *c=&comparators[o-operators][o->numComparators++];**c={o,0};return ESP_OK;
}
esp_err_t mcpwm_comparator_set_compare_value(Comparator *c,unsigned value){
  assert(value>0 && value<c->oper->timer->period);c->tick=value;return ESP_OK;
}
esp_err_t mcpwm_new_generator(Operator *o,const mcpwm_generator_config_t *c,Generator **g){
  if(c->gen_gpio_num==failGeneratorPin)return 1;
  const int i=idx(c->gen_gpio_num);
  gen[i]={};gen[i].pin=c->gen_gpio_num;gen[i].oper=o;*g=&gen[i];
  switchedToGpio[i]=false;return ESP_OK;
}
esp_err_t mcpwm_generator_set_force_level(Generator *g,int level,bool hold){
  assert(hold);
  if(g->pin==failForcePin)return 1;
  g->forced=level;return ESP_OK;
}
esp_err_t mcpwm_generator_set_action_on_timer_event(Generator *g,mcpwm_gen_timer_event_action_t action){
  assert(action.direction==MCPWM_TIMER_DIRECTION_UP && action.event==MCPWM_TIMER_EVENT_EMPTY);
  g->start=action.action;return ESP_OK;
}
esp_err_t mcpwm_generator_set_action_on_compare_event(Generator *g,mcpwm_gen_compare_event_action_t action){
  assert(action.direction==MCPWM_TIMER_DIRECTION_UP && action.comparator->oper==g->oper);
  for(auto &event:g->actions){
    if(!event.comparator){event={action.comparator,action.action};return ESP_OK;}
  }
  return 1;
}
esp_err_t mcpwm_timer_enable(Timer *t){assert(t==&timer);return ESP_OK;}
esp_err_t mcpwm_timer_start_stop(Timer *t,int cmd){
  assert(t==&timer && cmd==MCPWM_TIMER_START_NO_STOP && gen[0].forced==0 && gen[1].forced==0);
  started=true;return ESP_OK;
}
int at(unsigned i,unsigned tick){
  if(switchedToGpio[i])return rawLevel[i];
  if(gen[i].forced>=0)return gen[i].forced;
  auto level=gen[i].start;
  unsigned latest=0;
  for(const auto &e:gen[i].actions){
    if(e.comparator && e.comparator->tick>latest && e.comparator->tick<=tick){
      latest=e.comparator->tick;level=e.action;
    }
  }
  return level==MCPWM_GEN_ACTION_HIGH;
}
void allLow(){
  for(unsigned i=0;i<timer.period;++i)assert(at(0,i)==0 && at(1,i)==0);
}
int main(){
  mb6::Carrier carrier;
  assert(carrier.begin() && started);
  assert(gen[0].oper->timer==&timer && gen[1].oper->timer==&timer);
  assert(timer.resolution==160000000);
  const double carrierHz=static_cast<double>(timer.resolution)/timer.period;
  assert(carrierHz>=59992 && carrierHz<=60008);
  allLow();
  for(int gate=0;gate<3;++gate) {
    assert(carrier.setEnabled(true));
    // Decode the two pin states across the entire period, including the wrap.
    // 40 ticks at 160 MHz is 250 ns. Neither pin may drive during either gap.
    const int expectedLevels[]={0,1,0,2}; // both LOW, A HIGH, both LOW, B HIGH
    const unsigned expectedTicks[]={40,1293,40,1294};
    unsigned phase=0,span=0;
    for(unsigned i=0;i<timer.period;++i){
      assert(phase<4 && at(0,i)+2*at(1,i)==expectedLevels[phase]);
      if(++span==expectedTicks[phase]){++phase;span=0;}
    }
    assert(phase==4 && span==0);
    assert(carrier.setEnabled(false));
    allLow();
  }
  assert(carrier.setEnabled(true));
  failForcePin=26;
  assert(!carrier.setEnabled(false));allLow();
  failForcePin=25;
  assert(!carrier.setEnabled(true));allLow();
  failForcePin=-1;failGeneratorPin=26;started=false;operatorCount=0;
  mb6::Carrier partial;
  assert(!partial.begin() && !started);allLow();
  puts("PASS: carrier frequency, both 250 ns gaps, idle LOW and partial driver failures.");
}
