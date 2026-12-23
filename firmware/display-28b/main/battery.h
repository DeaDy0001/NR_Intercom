#pragma once
#include <stdbool.h>

bool battery_init(void);
bool battery_gauge_init(void);    // Traegerplatine: MAX17048 (U5, 0x36) am I2C-Bus des Displays
void battery_deinit(void);    // GP4 wieder freigeben (dort haengt dann ein Drehgeber)
int  battery_mv(void);        // Spannung am Akku-Anschluss des Display-Boards (mV), -1 = unbekannt
int  battery_percent(void);   // 0..100, grobe Li-Ionen-Kennlinie
