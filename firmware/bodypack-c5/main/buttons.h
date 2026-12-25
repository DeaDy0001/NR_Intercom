#pragma once
#include "esp_err.h"

// 4 Tasten (gegen GND, interne Pull-ups), entprellt.
// Belegung am Display (Bereich "Buttons"): Direkt-Knopf (Server) oder Kanaele (keymap.h). Unbelegt = ohne Wirkung.
esp_err_t buttons_init(void);
