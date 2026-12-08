#pragma once
#include <stdint.h>
using gpio_num_t=int;
using esp_err_t=int;
constexpr int ESP_OK=0,GPIO_MODE_OUTPUT=1,GPIO_NUM_25=25,GPIO_NUM_26=26;
esp_err_t gpio_set_level(gpio_num_t gpio,uint32_t level);
esp_err_t gpio_set_direction(gpio_num_t gpio,int mode);
