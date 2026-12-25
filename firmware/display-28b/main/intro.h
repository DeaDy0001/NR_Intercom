#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Startanimation mit dem NetRock-Logo (ca. 4 s). Ein- und Ausblenden ueber die Hintergrundbeleuchtung.
void  intro_start(int64_t now_us);
void  intro_start_logo(int64_t now_us);          // ohne Animation: das fertige Logo einblenden
void  intro_hold(bool on);                       // true = am Ende beim fertigen Logo stehen bleiben (bis false)
bool  intro_held(void);                          // steht gerade beim fertigen Logo
bool  intro_running(void);
void  intro_skip(int64_t now_us);                // Beruehrung / Taste: gleich zum Ausblenden
bool  intro_step(int64_t now_us);                // true = jetzt ein neues Bild zeichnen (hoechstens ca. 30/s)
void  intro_draw(void);                          // Zeichenfunktion fuer gfx_render
float intro_light(void);                         // Faktor fuer die Hintergrundbeleuchtung 0..1
// Ausschalten: Ring mit Rueckwaerts-Zaehler, danach die Animation (Logo faellt zu einer Lichtlinie zusammen)
#define OUTRO_CY   270
#define OUTRO_R    130                           // so weit reicht der bewegte Bereich um die Mitte
#define OUTRO_T    1.75f                         // Dauer der Animation in Sekunden
void  outro_prepare(void);
void  outro_draw_count(float left, float total); // noch left von total Sekunden
void  outro_draw(float t);                       // t = 0..OUTRO_T
float outro_light(float t);
// USB angesteckt: Lichtstrahlen schiessen von rechts unten ueber den ganzen Bildschirm. Wird ueber die fertige Oberflaeche gezeichnet
#define CBEAM_T    1.2f                          // Dauer in Sekunden
void  cbeam_start(bool warn);                    // gruen = laedt, gelb = angesteckt, laedt aber nicht
void  cbeam_step(float t);                       // vor jedem Bild: Lage berechnen und den bewegten Bereich anmelden
void  cbeam_draw(void);
void  logo_draw_small(int cx, int y);            // Logo in halber Groesse (211 x 137) auf schwarzem Grund
void  intro_note_frame(uint32_t us);             // Dauer eines gezeichneten Bildes (Statistik)
void  intro_stats(char *out, size_t max);        // "N Bilder in x s (y Bilder/s) ..."
