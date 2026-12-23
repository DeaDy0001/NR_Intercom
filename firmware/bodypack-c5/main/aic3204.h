#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include "driver/i2c_master.h"

// TLV320AIC3204 auf der Traegerplatine (U9, 0x18). Der ESP32-C5 ist I2S-Master, MCLK liegt an GND:
// die PLL des Codecs macht aus BCLK (1,536 MHz) den internen Takt. Der I2S-Takt muss vor aic3204_init laufen.
// Mikrofon an IN1_L (nur linker Kanal), Ausgang LOL/LOR -> OPA1622.

esp_err_t aic3204_init(i2c_master_bus_handle_t bus);
bool      aic3204_present(void);
uint32_t  aic3204_errors(void);
esp_err_t aic3204_set_mic_gain(int db);         // 0..47
esp_err_t aic3204_set_hp_volume(int percent);   // 0 = stumm
esp_err_t aic3204_mute(bool on);                // DAC und ADC
int       aic3204_read(int page, int reg);      // -1 = Fehler
esp_err_t aic3204_write(int page, int reg, int val);
