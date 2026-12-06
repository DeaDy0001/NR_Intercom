#pragma once
#include <stdbool.h>
#include <stdint.h>

// Startanimation mit dem NetRock-Logo (ca. 3,9 s), danach weiche Ueberblendung in die Oberflaeche.
void intro_start(int64_t now_us);
bool intro_running(void);
void intro_skip(int64_t now_us);                 // Beruehrung / Taste: gleich zum Ueberblenden
bool intro_step(int64_t now_us);                 // true = jetzt ein neues Bild zeichnen (hoechstens ca. 30/s)
void intro_draw(void (*ui_draw)(void));          // Zeichenfunktion fuer gfx_render (ui_draw: Oberflaeche darunter)
