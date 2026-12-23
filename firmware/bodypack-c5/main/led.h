#pragma once
#include <stdint.h>
#include "esp_err.h"

esp_err_t led_init(int gpio);
void      led_set(uint8_t r, uint8_t g, uint8_t b);
esp_err_t led_chain_init(int gpio);                   // Traegerplatine: 4 LEDs an den Tasten
void      led_chain_set(const uint8_t rgb[4][3]);
