#pragma once
#include <stdint.h>
void esp_rom_gpio_connect_out_signal(uint32_t gpio,uint32_t signal,bool out_inv,bool oen_inv);
