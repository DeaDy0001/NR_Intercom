#pragma once
#include <stdbool.h>

// Touch-Oberflaeche fuer das 2,8"-Display (480 x 640 hochkant).
// ui.c enthaelt keine ESP-IDF-Aufrufe: dieselbe Datei laeuft in der PC-Vorschau (sim/).

typedef enum { TP_DOWN, TP_MOVE, TP_UP } touch_type_t;
typedef struct { touch_type_t type; int x, y; } touch_ev_t;

// Tasten der Traegerplatine (TCA9555 U16): zwei Drehgeber und die Ein/Aus-Taste
typedef enum { KEY_ENC1_TURN, KEY_ENC2_TURN, KEY_ENC1_PRESS, KEY_ENC2_PRESS, KEY_ENC1_LONG, KEY_ENC2_LONG,
               KEY_PWR, KEY_PWR_LONG } key_type_t;
#define PWR_HOLD_US 500000       // Ein/Aus-Taste: ab hier KEY_PWR_LONG mit Wert 1, beim Loslassen mit Wert 0

void ui_init(void);
void ui_touch(const touch_ev_t *ev);
void ui_key(key_type_t type, int value);
void ui_step(void);              // regelmaessig aufrufen (etwa alle 10 ms): Daten holen, Animation, zeichnen
void ui_print_status(void);      // Zustand fuer die USB-Konsole (Befehl "status")
