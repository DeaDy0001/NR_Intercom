#pragma once
#include <stdbool.h>

bool battery_init(void);
int  battery_mv(void);        // Spannung am Akku-Anschluss des Display-Boards (mV), -1 = unbekannt
int  battery_percent(void);   // 0..100, grobe Li-Ionen-Kennlinie
