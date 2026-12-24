#pragma once
#include <stdint.h>
#include <stdbool.h>

// Was die Oberflaeche vom Geraet braucht (ESP: plat_esp.c, PC-Vorschau: sim/sim.c)

typedef struct {
    int  brightness;     // 5..100 %
    bool flip;           // um 180 Grad gedreht
    int  dim;            // Abdunkeln nach: 0 = nie, 1 = 15 s, 2 = 30 s, 3 = 1 min, 4 = 5 min
    bool intro;          // Startanimation beim Einschalten
} ui_settings_t;

typedef struct {
    unsigned ram_int_kb, ram_ps_kb;
    char     touch[24];      // z. B. "GT911 480x640"
    bool     expander;       // TCA9555 gefunden (Traegerplatine oder Modul)
    char     keys[28];       // Drehgeber: "TCA9555 an 0x27", "1 direkt (GP4/GP0)" oder "nicht angeschlossen"
    char     reset[24];      // Grund des letzten Starts
    int      restarts;       // Neustarts ohne Aus/Ein seit dem Einschalten
    int      draw_ms;        // Dauer des letzten ganzen Bildaufbaus
} plat_info_t;

int64_t     plat_now_us(void);
void        plat_settings_load(ui_settings_t *s);
void        plat_settings_save(const ui_settings_t *s);
void        plat_backlight(int percent);
void        plat_flip(bool flip);
const char *plat_version(void);
const char *plat_build(void);
void        plat_info(plat_info_t *out);
void        plat_restart(void);        // gewollter Neustart (Einschalten vom Ladebildschirm), zaehlt nicht
void        plat_count_restart(void);  // einmal beim Start
