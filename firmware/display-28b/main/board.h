#pragma once
#include <stdbool.h>
#include "esp_err.h"
#include "driver/i2c_master.h"

esp_err_t board_init(void);                 // I2C, Portbaustein, Touch, Display (Licht bleibt aus)
void board_early(void);                 // ganz am Anfang: Hintergrundbeleuchtung aus
void      board_backlight(int percent);     // 0..100
void      board_set_flip(bool flip);        // Bild und Touch um 180 Grad drehen
int       board_touch_read(int *x, int *y); // 1 = beruehrt, 0 = losgelassen, -1 = nichts Neues
const char *board_touch_name(void);
void      board_buzzer(bool on);            // Summer des Display-Boards
i2c_master_bus_handle_t board_i2c(void);    // derselbe Bus fuehrt auf der Traegerplatine zum TCA9555 (Drehgeber)
