#pragma once
#include "gpio.h"

struct Timer {unsigned resolution, period;int group;};
struct Operator {Timer *timer;int group;unsigned numComparators;};
struct Comparator {Operator *oper;unsigned tick;};
enum mcpwm_generator_action_t {MCPWM_GEN_ACTION_LOW,MCPWM_GEN_ACTION_HIGH};
struct ComparatorAction {Comparator *comparator;mcpwm_generator_action_t action;};
struct Generator {Operator *oper;int pin,forced;mcpwm_generator_action_t start;ComparatorAction actions[2];};
using mcpwm_timer_handle_t=Timer *;
using mcpwm_oper_handle_t=Operator *;
using mcpwm_cmpr_handle_t=Comparator *;
using mcpwm_gen_handle_t=Generator *;
constexpr int MCPWM_TIMER_CLK_SRC_PLL160M=1,MCPWM_TIMER_COUNT_MODE_UP=1;
constexpr int MCPWM_TIMER_DIRECTION_UP=1,MCPWM_TIMER_EVENT_EMPTY=1,MCPWM_TIMER_START_NO_STOP=1;
struct mcpwm_timer_config_t {int group_id,clk_src;unsigned resolution_hz;int count_mode;unsigned period_ticks;};
struct mcpwm_operator_config_t {int group_id;};
struct mcpwm_comparator_config_t {};
struct mcpwm_generator_config_t {int gen_gpio_num;};
struct mcpwm_gen_timer_event_action_t {int direction,event;mcpwm_generator_action_t action;};
struct mcpwm_gen_compare_event_action_t {int direction;Comparator *comparator;mcpwm_generator_action_t action;};
#define MCPWM_GEN_TIMER_EVENT_ACTION(dir,ev,act) mcpwm_gen_timer_event_action_t{dir,ev,act}
#define MCPWM_GEN_COMPARE_EVENT_ACTION(dir,cmp,act) mcpwm_gen_compare_event_action_t{dir,cmp,act}
esp_err_t mcpwm_new_timer(const mcpwm_timer_config_t *,Timer **);
esp_err_t mcpwm_new_operator(const mcpwm_operator_config_t *,Operator **);
esp_err_t mcpwm_operator_connect_timer(Operator *,Timer *);
esp_err_t mcpwm_new_comparator(Operator *,const mcpwm_comparator_config_t *,Comparator **);
esp_err_t mcpwm_comparator_set_compare_value(Comparator *,unsigned);
esp_err_t mcpwm_new_generator(Operator *,const mcpwm_generator_config_t *,Generator **);
esp_err_t mcpwm_generator_set_force_level(Generator *,int,bool);
esp_err_t mcpwm_generator_set_action_on_timer_event(Generator *,mcpwm_gen_timer_event_action_t);
esp_err_t mcpwm_generator_set_action_on_compare_event(Generator *,mcpwm_gen_compare_event_action_t);
esp_err_t mcpwm_timer_enable(Timer *);
esp_err_t mcpwm_timer_start_stop(Timer *,int);
