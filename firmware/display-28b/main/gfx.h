#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "fonts.h"

// Grafik fuer das 2,8"-Display (ST7701S, 480 x 640 hochkant, RGB565).
//
// Gezeichnet wird streifenweise: gfx_render() ruft die Zeichenfunktion fuer jeden geaenderten Bereich
// in 32 Zeilen hohen Streifen auf. Der Streifen liegt im schnellen internen RAM und wird danach in den
// Bildspeicher des Displays (PSRAM) kopiert. Die Zeichenfunktion zeichnet immer die ganze Seite,
// alles ausserhalb des Streifens wird von den Grundfunktionen verworfen.

#define DISP_W 480
#define DISP_H 640

typedef uint16_t color_t;
#define RGB(r, g, b) ((color_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

typedef enum { ALIGN_LEFT, ALIGN_CENTER, ALIGN_RIGHT } align_t;
typedef struct { int x, y, w, h; } rect_t;

void gfx_invalidate(int x, int y, int w, int h);      // Bereich muss neu gezeichnet werden
void gfx_invalidate_all(void);
bool gfx_dirty(void);
void gfx_render(void (*draw)(void));                  // zeichnet alle geaenderten Bereiche und schickt sie zum Display

void gfx_clip(int x, int y, int w, int h);            // zusaetzliche Begrenzung (z. B. Rollbereich)
void gfx_clip_none(void);
bool gfx_visible(int x, int y, int w, int h);         // liegt etwas davon im aktuellen Streifen?

// Fuer eigene Effekte (Startanimation): Zeile y des aktuellen Streifens, beschreibbar von *x0 bis *x1 (exklusiv).
// NULL, wenn die Zeile ausserhalb des Streifens bzw. der Begrenzung liegt. Index = x-Koordinate.
uint16_t *gfx_row(int y, int *x0, int *x1);
color_t gfx_blend(color_t bg, color_t fg, unsigned alpha);   // alpha 0..255

void gfx_fill_rect(int x, int y, int w, int h, color_t c);
void gfx_fill_rect_a(int x, int y, int w, int h, color_t c, int alpha);          // alpha 0..255
void gfx_rrect(int x, int y, int w, int h, int r, color_t c);                    // gefuellt, geglaettete Ecken
void gfx_rrect_tb(int x, int y, int w, int h, int r, color_t c, bool top, bool bottom);   // nur oben/unten rund
void gfx_rrect_frame(int x, int y, int w, int h, int r, int t, color_t border, color_t fill);
void gfx_circle(int cx, int cy, int r, color_t c);
void gfx_arc(float cx, float cy, float r, float t, float a0, float a1, color_t c);   // Grad, 0 = rechts, im Uhrzeigersinn
void gfx_line(float x0, float y0, float x1, float y1, float t, color_t c);           // geglaettet, runde Enden

int  gfx_text(const font_t *f, int x, int y, const char *utf8, color_t c);
int  gfx_text_width(const font_t *f, const char *utf8);
void gfx_text_box(const font_t *f, int x, int y, int w, align_t a, const char *utf8, color_t c);
void gfx_text_fit(const font_t *f, int x, int y, int w, align_t a, const char *utf8, color_t c);   // kuerzt mit "…"

// vom Board bzw. von der PC-Vorschau bereitgestellt: Rechteck aus dem Streifen in den (unsichtbaren) Bildspeicher
// kopieren, und nach allen Streifen das fertige Bild zeigen
void display_blit(const uint16_t *src, int stride, int x, int y, int w, int h);
void display_present(void);
