#pragma once

#include <driver/gpio.h>
#include <driver/mcpwm_prelude.h>
#include <esp_rom_gpio.h>
#include <soc/gpio_sig_map.h>

namespace mb6 {
constexpr gpio_num_t TX_A=GPIO_NUM_25, TX_B=GPIO_NUM_26;
constexpr gpio_num_t TX_PINS[]={TX_A,TX_B};
constexpr unsigned CARRIER_TARGET_HZ=60000;
constexpr unsigned CARRIER_RESOLUTION_HZ=160000000;
// Round to the nearest whole period: 160 MHz / 2667 ≈ 59,992.50 Hz.
constexpr unsigned CARRIER_PERIOD_TICKS=(CARRIER_RESOLUTION_HZ+CARRIER_TARGET_HZ/2)/CARRIER_TARGET_HZ;
constexpr unsigned CARRIER_HALF_TICKS=CARRIER_PERIOD_TICKS/2;
constexpr unsigned CARRIER_DEAD_TIME_NS=250;
constexpr unsigned CARRIER_DEAD_TICKS=(CARRIER_RESOLUTION_HZ*1ULL*CARRIER_DEAD_TIME_NS+999999999)/1000000000;
static_assert(CARRIER_DEAD_TICKS>0 && CARRIER_DEAD_TICKS<CARRIER_HALF_TICKS,
              "Dead time must be shorter than either carrier phase");

class Carrier {
 public:
  // Load the GPIO latch before selecting it; this also disconnects MCPWM on faults.
  static void disconnectLow() {
    for(gpio_num_t pin:TX_PINS) {
      gpio_set_level(pin,0);
      esp_rom_gpio_connect_out_signal(pin,SIG_GPIO_OUT_IDX,false,false);
      gpio_set_direction(pin,GPIO_MODE_OUTPUT);
    }
  }

  bool begin() {
    disconnectLow();
    mcpwm_timer_config_t timer={};
    timer.group_id=0;
    timer.clk_src=MCPWM_TIMER_CLK_SRC_PLL160M;
    timer.resolution_hz=CARRIER_RESOLUTION_HZ;
    timer.count_mode=MCPWM_TIMER_COUNT_MODE_UP;
    timer.period_ticks=CARRIER_PERIOD_TICKS;

    // Both outputs share one counter. Drop B at zero and A at the midpoint;
    // delay the opposite rising edge at each transition so both pins go LOW.
    if(mcpwm_new_timer(&timer,&timer_)!=ESP_OK ||
       !output(timer.group_id,TX_A,a_,CARRIER_DEAD_TICKS,CARRIER_HALF_TICKS) ||
       !output(timer.group_id,TX_B,b_,CARRIER_HALF_TICKS+CARRIER_DEAD_TICKS,0) ||
       mcpwm_timer_enable(timer_)!=ESP_OK ||
       mcpwm_timer_start_stop(timer_,MCPWM_TIMER_START_NO_STOP)!=ESP_OK) {
      disconnectLow();
      return false;
    }
    return true;
  }

  bool setEnabled(bool enabled) {
    // Both generators use non-inverted outputs. Force physical LOW when gated off;
    // permanently inverting the second pin would leave the bridge driving at idle.
    const int level=enabled?-1:0;
    const esp_err_t a=mcpwm_generator_set_force_level(a_,level,true);
    const esp_err_t b=mcpwm_generator_set_force_level(b_,level,true);
    if(a==ESP_OK && b==ESP_OK)return true;
    // Also handles a partial failure: neither pin remains connected to MCPWM.
    disconnectLow();
    return false;
  }

 private:
  static bool compareAction(mcpwm_oper_handle_t oper,mcpwm_gen_handle_t gen,
                            unsigned tick,mcpwm_generator_action_t action) {
    mcpwm_comparator_config_t cfg={};
    mcpwm_cmpr_handle_t compare=nullptr;
    return mcpwm_new_comparator(oper,&cfg,&compare)==ESP_OK &&
      mcpwm_comparator_set_compare_value(compare,tick)==ESP_OK &&
      mcpwm_generator_set_action_on_compare_event(gen,
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP,compare,action))==ESP_OK;
  }

  bool output(int group,gpio_num_t pin,mcpwm_gen_handle_t &gen,unsigned rise,unsigned fall) {
    // Use a second operator on the same timer: the classic ESP32 has only
    // two comparators per operator and these waveforms need three in total.
    mcpwm_operator_config_t operCfg={};
    operCfg.group_id=group;
    mcpwm_oper_handle_t oper=nullptr;
    mcpwm_generator_config_t cfg={};
    cfg.gen_gpio_num=pin;
    return mcpwm_new_operator(&operCfg,&oper)==ESP_OK &&
      mcpwm_operator_connect_timer(oper,timer_)==ESP_OK &&
      mcpwm_new_generator(oper,&cfg,&gen)==ESP_OK &&
      mcpwm_generator_set_force_level(gen,0,true)==ESP_OK &&
      mcpwm_generator_set_action_on_timer_event(gen,
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP,MCPWM_TIMER_EVENT_EMPTY,MCPWM_GEN_ACTION_LOW))==ESP_OK &&
      compareAction(oper,gen,rise,MCPWM_GEN_ACTION_HIGH) &&
      (fall==0 || compareAction(oper,gen,fall,MCPWM_GEN_ACTION_LOW));
  }

  mcpwm_timer_handle_t timer_=nullptr;
  mcpwm_gen_handle_t a_=nullptr,b_=nullptr;
};
}
