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
// The complementary phases differ by one tick (6.25 ns); no dead time is added.
constexpr unsigned CARRIER_PERIOD_TICKS=(CARRIER_RESOLUTION_HZ+CARRIER_TARGET_HZ/2)/CARRIER_TARGET_HZ;
constexpr unsigned CARRIER_HALF_TICKS=CARRIER_PERIOD_TICKS/2;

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

    mcpwm_operator_config_t oper={};
    oper.group_id=timer.group_id;
    mcpwm_comparator_config_t compare={};
    if(mcpwm_new_timer(&timer,&timer_)!=ESP_OK ||
       mcpwm_new_operator(&oper,&operator_)!=ESP_OK ||
       mcpwm_operator_connect_timer(operator_,timer_)!=ESP_OK ||
       mcpwm_new_comparator(operator_,&compare,&compare_)!=ESP_OK ||
       mcpwm_comparator_set_compare_value(compare_,CARRIER_HALF_TICKS)!=ESP_OK ||
       !output(TX_A,a_,MCPWM_GEN_ACTION_HIGH,MCPWM_GEN_ACTION_LOW) ||
       !output(TX_B,b_,MCPWM_GEN_ACTION_LOW,MCPWM_GEN_ACTION_HIGH) ||
       mcpwm_timer_enable(timer_)!=ESP_OK ||
       mcpwm_timer_start_stop(timer_,MCPWM_TIMER_START_NO_STOP)!=ESP_OK) {
      disconnectLow();
      return false;
    }
    return true;
  }

  bool setEnabled(bool enabled) {
    // Both generators share a timer and midpoint. Force physical LOW when gated off;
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
  bool output(gpio_num_t pin,mcpwm_gen_handle_t &gen,mcpwm_generator_action_t start,
              mcpwm_generator_action_t midpoint) {
    mcpwm_generator_config_t cfg={};
    cfg.gen_gpio_num=pin;
    return mcpwm_new_generator(operator_,&cfg,&gen)==ESP_OK &&
      mcpwm_generator_set_force_level(gen,0,true)==ESP_OK &&
      mcpwm_generator_set_action_on_timer_event(gen,
        MCPWM_GEN_TIMER_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP,MCPWM_TIMER_EVENT_EMPTY,start))==ESP_OK &&
      mcpwm_generator_set_action_on_compare_event(gen,
        MCPWM_GEN_COMPARE_EVENT_ACTION(MCPWM_TIMER_DIRECTION_UP,compare_,midpoint))==ESP_OK;
  }

  mcpwm_timer_handle_t timer_=nullptr;
  mcpwm_oper_handle_t operator_=nullptr;
  mcpwm_cmpr_handle_t compare_=nullptr;
  mcpwm_gen_handle_t a_=nullptr,b_=nullptr;
};
}
