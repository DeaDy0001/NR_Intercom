#pragma once
#include "esp_err.h"
#include <stdbool.h>
#include "driver/i2c_master.h"

// Gemeinsame Bedienung beider Audio-Codecs: WM8960 (Testaufbau) oder TLV320AIC3204 (Traegerplatine, siehe hw.h)
esp_err_t   codec_init(i2c_master_bus_handle_t bus);   // schaltet auf der Platine auch die Analogversorgung und den Kopfhoerer ein
const char *codec_name(void);
bool        codec_present(void);
uint32_t    codec_errors(void);
esp_err_t   codec_set_mic(int src, int pga_db, int boost);
esp_err_t   codec_set_hp_volume(int percent);
void        codec_mute(bool on);                       // nur Traegerplatine (beim Schalten der 48 V)
void        codec_print_diag(void);
