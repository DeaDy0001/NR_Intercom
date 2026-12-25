#pragma once
#include <stdbool.h>
#include <stdint.h>

// Kanaele auf den Tasten am Bodypack: Taste druecken = in alle ihre Kanaele sprechen.
// Eine Taste ohne Belegung macht nichts. Liegt ein Direkt-Knopf auf der Taste (Server), hat er Vorrang (com_key).
// Die Belegung liegt im C5 (NVS), getrennt je angemeldetem Benutzer.
#define KEYMAP_KEYS 9        // Taste 1..9
#define KEYMAP_CH   8        // Kanaele je Taste

typedef struct {
    uint8_t n;               // Zahl der Kanaele, 0 = nicht belegt
    bool    toggle;          // false = halten, true = umschalten
    bool    active;          // spricht gerade
    int     id[KEYMAP_CH];   // Kanal-IDs vom Server
} keymap_key_t;

void     keymap_init(void);
void     keymap_user(int uid);                        // angemeldeter Benutzer (< 0 = unbekannt: Belegung behalten)
void     keymap_set(int key, bool toggle, const int *id, int n);   // belegen und speichern, n = 0: leeren
bool     keymap_get(int key, keymap_key_t *out);
void     keymap_press(int key, bool down);            // Taste gedrueckt / losgelassen (auch vom Display)
uint32_t keymap_tick(void);                           // regelmaessig aufrufen; der Wert aendert sich, wenn sich etwas aendert
bool     keymap_active(int key);
