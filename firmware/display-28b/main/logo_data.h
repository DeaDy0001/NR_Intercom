#pragma once
#include <stdint.h>

// Masken der Startanimation (8 Bit Deckkraft je Pixel), erzeugt von tools/mk_logo.py
typedef struct { int w, h; const uint8_t *px; } logo_mask_t;

extern const logo_mask_t logo_box;       // Kasten des Symbols
extern const logo_mask_t logo_sym;       // Pause/Play-Zeichen im Kasten
extern const logo_mask_t logo_box_glow;  // weicher Schein um den Kasten (Rand 22 px, halbe Aufloesung)
extern const logo_mask_t logo_txt1;      // NETROCK
extern const logo_mask_t logo_txt2;      // ENTERTAINMENT
extern const logo_mask_t logo_txt_glow; // Schein um beide Zeilen (Rand 22 px, halbe Aufloesung)
extern const int logo_txt_gap;           // Abstand zwischen den Zeilen
#define LOGO_GLOW 22
