#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Startanimation mit dem NetRock-Logo (ca. 3,8 s). Ein- und Ausblenden ueber die Hintergrundbeleuchtung.
void  intro_start(int64_t now_us);
bool  intro_running(void);
void  intro_skip(int64_t now_us);                // Beruehrung / Taste: gleich zum Ausblenden
bool  intro_step(int64_t now_us);                // true = jetzt ein neues Bild zeichnen (hoechstens ca. 30/s)
void  intro_draw(void);                          // Zeichenfunktion fuer gfx_render
float intro_light(void);                         // Faktor fuer die Hintergrundbeleuchtung 0..1
void  intro_note_frame(uint32_t us);             // Dauer eines gezeichneten Bildes (Statistik)
void  intro_stats(char *out, size_t max);        // "N Bilder in x s (y Bilder/s) ..."
