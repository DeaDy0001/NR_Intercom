// Startanimation: Lichtstrich -> Audio-Welle mit Funkwellen -> Welle zieht sich zusammen, das NetRock-Symbol
// waechst heraus -> Schriftzug wird mit einem Lichtstreifen aufgedeckt -> "INTERCOM" -> Glanzlicht ->
// Logo gleitet nach oben, das Licht geht aus, die Oberflaeche blendet ein (Hintergrundbeleuchtung).
//
// Zeitgesteuert: laeuft auf dem Geraet und in der PC-Vorschau gleich schnell, egal wie viele Bilder pro Sekunde
// das Display schafft. Damit es fluessig bleibt, wird pro Bild nur der Bereich neu gezeichnet, in dem sich
// etwas bewegt, und Ein-/Ausblenden macht die Hintergrundbeleuchtung (kostet keine Rechenzeit).
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "intro.h"
#include "gfx.h"
#include "fonts.h"
#include "logo_data.h"
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

// Farben von NetRock
#define C_GREEN RGB(0, 253, 131)    // #00fd83
#define C_BLUE  RGB(0, 169, 242)    // #00A9F2
#define C_WHITE RGB(255, 255, 255)  // Hintergrund: #023a52 (Navy) in s_lut

// Zeitplan in Sekunden
#define T_LIGHT1  0.50f             // Licht ist an
#define T_LINE0   0.15f             // Lichtstrich zuendet
#define T_LINE1   0.55f
#define T_COLL0   1.15f             // Welle beginnt sich zusammenzuziehen
#define T_WAVE1   1.45f             // Welle ist weg
#define T_BOX0    1.40f             // Kasten waechst
#define T_BOX1    1.80f
#define T_SYM0    1.70f             // Pause/Play wird aufgedeckt
#define T_SYM1    2.05f
#define T_TXT0    1.90f             // NETROCK: Lichtstreifen von links nach rechts
#define T_TXT1    2.40f
#define T_SUB0    2.20f             // ENTERTAINMENT blendet ein
#define T_SUB1    2.60f
#define T_TAG0    2.45f             // I N T E R C O M, Buchstabe fuer Buchstabe
#define T_SHINE0  2.75f             // Glanzlicht ueber das ganze Logo
#define T_SHINE1  3.25f
#define T_EXIT0   3.35f             // Logo gleitet nach oben und verblasst
#define T_DARK0   3.50f             // Licht geht aus
#define T_END     3.80f

// Aufbau (Hochformat 480 x 640)
#define ICON_Y   130
#define TXT_GAP  36
#define TAG_GAP  30
#define WAVE_G   7.0f               // Breite des Scheins um die Welle (halb)

static bool s_run;
static int64_t s_t0, s_last;
static float s_t;                                       // Zeit seit dem Start in Sekunden
static uint8_t s_fx[DISP_W], s_fy[DISP_H];              // Verlauf des Hintergrunds (getrennt in x und y)
static color_t s_lut[4][256];                           // Hintergrundfarbe je Helligkeit, 4 Stufen Rasterung
static float s_wy[DISP_W], s_wk[DISP_W];                // Welle: Hoehe und Neigungsfaktor je Spalte (pro Bild)
static int s_wx0, s_wx1, s_wy0, s_wy1;                  // Spalten / Zeilen mit Welle
static const uint8_t *s_glow_box, *s_glow_txt;          // Scheine, wenn moeglich im schnellen internen RAM
static int s_px0, s_py0, s_px1, s_py1;                  // im letzten Bild gezeichneter Bereich
static uint32_t s_frames, s_sum_us, s_max_us;           // Statistik
static int64_t s_ran_us;

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float phase(float t, float a, float b) { return clampf((t - a) / (b - a), 0.0f, 1.0f); }
static float ease_out(float p) { const float q = 1.0f - p; return 1.0f - q * q * q; }
static float ease_io(float p) { return p < 0.5f ? 4.0f * p * p * p : 1.0f - powf(-2.0f * p + 2.0f, 3.0f) / 2.0f; }
static float ease_back(float p)                         // schiesst leicht ueber das Ziel hinaus
{
    const float c1 = 1.70158f, c3 = c1 + 1.0f, q = p - 1.0f;
    return 1.0f + c3 * q * q * q + c1 * q * q;
}

static color_t mix(color_t a, color_t b, float f) { return gfx_blend(a, b, (unsigned)(clampf(f, 0, 1) * 255.0f)); }

static int icon_x(void) { return (DISP_W - logo_box.w) / 2; }
static int icon_cy(void) { return ICON_Y + logo_box.h / 2; }
static int txt_x(void) { return (DISP_W - logo_txt1.w) / 2; }
static int txt1_y(void) { return ICON_Y + logo_box.h + TXT_GAP; }
static int txt2_y(void) { return txt1_y() + logo_txt1.h + logo_txt_gap; }
static int tag_y(void) { return txt2_y() + logo_txt2.h + TAG_GAP; }
static int exit_dy(float t) { return -(int)(40.0f * ease_io(phase(t, T_EXIT0, T_END))); }
static int logo_alpha(float t) { return (int)(255.0f * (1.0f - ease_io(phase(t, T_EXIT0, T_DARK0 + 0.15f)))); }

// ---------------------------------------------------------------- Vorbereitung
static void make_tables(void)
{
    for (int x = 0; x < DISP_W; x++) {                  // weiches Licht in der Mitte, zu den Raendern schwarz
        const float d = ((float)x - DISP_W / 2.0f) / 300.0f;
        s_fx[x] = (uint8_t)(255.0f * expf(-d * d));
    }
    for (int y = 0; y < DISP_H; y++) {
        const float d = ((float)y - (float)icon_cy() - 70.0f) / 330.0f;
        s_fy[y] = (uint8_t)(255.0f * expf(-d * d));
    }
    // Navy (#023a52) bei voller Helligkeit. RGB565 hat nur 32/64 Stufen: Rasterung (2 x 2) gegen sichtbare Ringe
    static const float off[4] = { -0.375f, 0.125f, 0.375f, -0.125f };
    for (int d = 0; d < 4; d++) {
        for (int i = 0; i < 256; i++) {
            const float f = (float)i / 255.0f;
            const float r = 2.0f * f + off[d] * 8.0f, g = 58.0f * f + off[d] * 4.0f, b = 82.0f * f + off[d] * 8.0f;
            s_lut[d][i] = RGB((int)clampf(r + 4.0f, 0, 255), (int)clampf(g + 2.0f, 0, 255), (int)clampf(b + 4.0f, 0, 255));
        }
    }
}

static const uint8_t *fast_copy(const logo_mask_t *m)  // Maske ins interne RAM (schneller als PSRAM/Flash)
{
    const size_t n = (size_t)m->w * (size_t)m->h;
#ifdef ESP_PLATFORM
    uint8_t *p = heap_caps_malloc(n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
    uint8_t *p = malloc(n);
#endif
    if (!p) return m->px;
    memcpy(p, m->px, n);
    return p;
}

static void fast_free(const uint8_t *p, const logo_mask_t *m)
{
    if (p && p != m->px) free((void *)p);
}

void intro_start(int64_t now_us)
{
    make_tables();
    if (!s_glow_box) s_glow_box = fast_copy(&logo_box_glow);
    if (!s_glow_txt) s_glow_txt = fast_copy(&logo_txt_glow);
    s_run = true;
    s_t0 = now_us;
    s_last = 0;
    s_t = 0;
    s_frames = s_sum_us = s_max_us = 0;
    s_px0 = s_py0 = 0;
    s_px1 = DISP_W;
    s_py1 = DISP_H;
    gfx_invalidate_all();
}

bool intro_running(void) { return s_run; }

void intro_skip(int64_t now_us)
{
    if (!s_run) return;
    const float t = (float)(now_us - s_t0) / 1e6f;
    if (t < T_EXIT0) s_t0 = now_us - (int64_t)(T_EXIT0 * 1e6f);   // gleich zum Ausblenden
}

float intro_light(void)
{
    if (!s_run) return 1.0f;
    return ease_out(phase(s_t, 0.0f, T_LIGHT1)) * (1.0f - ease_io(phase(s_t, T_DARK0, T_END)));
}

void intro_note_frame(uint32_t us)
{
    s_frames++;
    s_sum_us += us;
    if (us > s_max_us) s_max_us = us;
}

void intro_stats(char *out, size_t max)
{
    if (!s_frames) { snprintf(out, max, "noch nicht gelaufen"); return; }
    const float secs = (float)s_ran_us / 1e6f;
    snprintf(out, max, "%lu Bilder in %.1f s (%.0f Bilder/s), Bild im Mittel %lu ms, max %lu ms", (unsigned long)s_frames,
             (double)secs, (double)(secs > 0 ? (float)s_frames / secs : 0), (unsigned long)(s_sum_us / s_frames / 1000),
             (unsigned long)(s_max_us / 1000));
}

// Welle fuer dieses Bild berechnen (einmal, nicht fuer jeden Streifen)
static float voice(float u, float t)                    // Wellenform, die wie eine Stimme aussieht
{
    const float tau = 6.2831853f;
    return 0.55f * sinf(tau * (3.1f * u - 2.3f * t)) + 0.30f * sinf(tau * (7.3f * u + 3.7f * t)) +
           0.15f * sinf(tau * (13.0f * u - 5.1f * t));
}

static void calc_wave(float t)
{
    s_wx0 = s_wx1 = 0;
    if (t < T_LINE0 || t >= T_WAVE1) return;
    const float coll = ease_io(phase(t, T_COLL0, T_WAVE1));
    const float span = 230.0f * ease_out(phase(t, T_LINE0, T_LINE1)) * (1.0f - coll);
    const float amp = 70.0f * ease_out(phase(t, T_LINE1, T_LINE1 + 0.3f)) * (1.0f - coll);
    if (span < 1.0f) return;
    const float cy = (float)icon_cy();
    s_wx0 = (int)(DISP_W / 2.0f - span);
    s_wx1 = (int)(DISP_W / 2.0f + span) + 1;
    if (s_wx0 < 0) s_wx0 = 0;
    if (s_wx1 > DISP_W) s_wx1 = DISP_W;
    float lo = cy, hi = cy;
    for (int x = s_wx0; x < s_wx1; x++) {
        const float u = ((float)x + 0.5f - (DISP_W / 2.0f - span)) / (2.0f * span);
        const float y = cy - amp * sinf(3.1415927f * clampf(u, 0, 1)) * voice(u, t);
        s_wy[x] = y;
        if (y < lo) lo = y;
        if (y > hi) hi = y;
    }
    for (int x = s_wx0; x < s_wx1; x++) {               // senkrechter Abstand -> Abstand zur Kurve
        const float k = (s_wy[x + 1 < s_wx1 ? x + 1 : x] - s_wy[x > s_wx0 ? x - 1 : x]) * 0.5f;
        s_wk[x] = 1.0f / sqrtf(1.0f + k * k);
    }
    s_wy0 = (int)(lo - WAVE_G * 2.5f) - 2;
    s_wy1 = (int)(hi + WAVE_G * 2.5f) + 3;
}

static float ring_r(float t, int k, float *p)           // Radius der Funkwelle k (0 = gerade nicht da)
{
    static const float start[3] = { 0.60f, 0.85f, 1.10f };
    *p = phase(t, start[k], start[k] + 0.95f);
    return *p <= 0.0f || *p >= 1.0f ? 0.0f : 20.0f + 210.0f * ease_out(*p);
}

static void add(int *x0, int *y0, int *x1, int *y1, int ax, int ay, int bx, int by)
{
    if (ax < *x0) *x0 = ax;
    if (ay < *y0) *y0 = ay;
    if (bx > *x1) *x1 = bx;
    if (by > *y1) *y1 = by;
}

bool intro_step(int64_t now_us)
{
    if (!s_run) return false;
    if (s_last && now_us - s_last < 33000) return false;          // hoechstens ca. 30 Bilder/s
    const bool first = !s_last;
    s_last = now_us;
    s_t = (float)(now_us - s_t0) / 1e6f;
    s_ran_us = now_us - s_t0;
    if (s_t >= T_END) {
        s_run = false;
        fast_free(s_glow_box, &logo_box_glow);
        fast_free(s_glow_txt, &logo_txt_glow);
        s_glow_box = s_glow_txt = NULL;
        gfx_invalidate_all();
        return false;
    }
    const float t = s_t;
    calc_wave(t);
    // Bereich, in dem sich in diesem Bild etwas bewegt (dazu der vom letzten Bild, damit Altes verschwindet)
    int x0 = DISP_W, y0 = DISP_H, x1 = 0, y1 = 0;
    const int cx = DISP_W / 2, cy = icon_cy();
    if (s_wx1 > s_wx0) add(&x0, &y0, &x1, &y1, s_wx0 - 8, s_wy0, s_wx1 + 8, s_wy1);
    for (int k = 0; k < 3; k++) {
        float p;
        const int r = (int)ring_r(t, k, &p);
        if (r) add(&x0, &y0, &x1, &y1, cx - r - 4, cy - r - 4, cx + r + 4, cy + r + 4);
    }
    if (t >= T_WAVE1 - 0.1f && t < T_WAVE1 + 0.35f) add(&x0, &y0, &x1, &y1, cx - 168, cy - 168, cx + 168, cy + 168);   // Blitz
    // Logo nur, solange sich daran etwas tut (Aufbau, Leuchten, Glanzlicht) - dazwischen steht es still
    const bool moving = t < 2.65f || (t >= T_SHINE0 && t < T_SHINE1 + 0.04f);
    if (t >= T_BOX0 && moving) {
        add(&x0, &y0, &x1, &y1, icon_x() - LOGO_GLOW - 12, ICON_Y - LOGO_GLOW - 12, icon_x() + logo_box.w + LOGO_GLOW + 12,
            ICON_Y + logo_box.h + LOGO_GLOW + 12);
    }
    if (t >= T_TXT0 && moving)
        add(&x0, &y0, &x1, &y1, txt_x() - LOGO_GLOW, txt1_y() - LOGO_GLOW - 16, txt_x() + logo_txt1.w + LOGO_GLOW,
            txt2_y() + logo_txt2.h + LOGO_GLOW + 12);
    if (t >= T_TAG0 && t < T_EXIT0 + 0.1f) add(&x0, &y0, &x1, &y1, 40, tag_y() - 8, DISP_W - 40, tag_y() + 56);
    if (t >= T_EXIT0) {                                  // Logo gleitet nach oben und verblasst
        const int dy = exit_dy(t);
        add(&x0, &y0, &x1, &y1, 0, ICON_Y - LOGO_GLOW + dy - 4, DISP_W, txt2_y() + logo_txt2.h + LOGO_GLOW + 4);
    }
    if (first) {
        gfx_invalidate_all();
    } else if (x1 > x0 || s_px1 > s_px0) {
        int ux0 = x0 < s_px0 ? x0 : s_px0, uy0 = y0 < s_py0 ? y0 : s_py0;
        int ux1 = x1 > s_px1 ? x1 : s_px1, uy1 = y1 > s_py1 ? y1 : s_py1;
        if (ux0 < 0) ux0 = 0;
        if (uy0 < 0) uy0 = 0;
        if (ux1 > DISP_W) ux1 = DISP_W;
        if (uy1 > DISP_H) uy1 = DISP_H;
        if (ux1 > ux0 && uy1 > uy0) gfx_invalidate(ux0, uy0, ux1 - ux0, uy1 - uy0);
    }
    s_px0 = x0; s_py0 = y0; s_px1 = x1; s_py1 = y1;
    return gfx_dirty();
}

// ---------------------------------------------------------------- Zeichnen
static void draw_bg(void)                                // Navy-Licht in der Mitte
{
    for (int y = 0; y < DISP_H; y++) {
        int x0, x1;
        uint16_t *row = gfx_row(y, &x0, &x1);
        if (!row) continue;
        const int fy = s_fy[y], yd = (y & 1) * 2;
        const color_t *l0 = s_lut[yd], *l1 = s_lut[yd + 1];
        int x = x0;
        if (x & 1) { row[x] = l1[(s_fx[x] * fy) >> 8]; x++; }
        for (; x + 1 < x1; x += 2) {
            row[x] = l0[(s_fx[x] * fy) >> 8];
            row[x + 1] = l1[(s_fx[x + 1] * fy) >> 8];
        }
        if (x < x1) row[x] = l0[(s_fx[x] * fy) >> 8];
    }
}

static color_t bg_at(int x, int y) { return s_lut[0][(s_fx[x] * s_fy[y]) >> 8]; }

// Maske in Farbe c zeichnen. alpha 0..255, nur Spalten < wipe_x (Aufdecken). shine >= 0: diagonaler
// Glanzstreifen an dieser Stelle (x + y / 2 in Bildschirmkoordinaten).
static void blit(const logo_mask_t *m, int x, int y, color_t c, int alpha, int wipe_x, int shine)
{
    if (alpha <= 0 || !gfx_visible(x, y, m->w, m->h)) return;
    for (int yy = y; yy < y + m->h; yy++) {
        int x0, x1;
        uint16_t *row = gfx_row(yy, &x0, &x1);
        if (!row) continue;
        if (x0 < x) x0 = x;
        if (x1 > x + m->w) x1 = x + m->w;
        if (x1 > wipe_x) x1 = wipe_x;
        const uint8_t *mp = m->px + (yy - y) * m->w - x;
        if (shine < 0) {
            for (int xx = x0; xx < x1; xx++) {
                const unsigned a = mp[xx];
                if (!a) continue;
                row[xx] = a == 255 && alpha >= 255 ? c : gfx_blend(row[xx], c, (a * (unsigned)alpha) >> 8);
            }
            continue;
        }
        for (int xx = x0; xx < x1; xx++) {
            const int a = (mp[xx] * alpha) >> 8;
            if (a <= 0) continue;
            color_t col = c;
            const int d = xx + yy / 2 - shine;
            const int ad = d < 0 ? -d : d;
            if (ad < 26) col = gfx_blend(c, C_WHITE, (unsigned)((26 - ad) * 230 / 26));
            row[xx] = gfx_blend(row[xx], col, (unsigned)a);
        }
    }
}

// Schein (halbe Aufloesung, doppelt so gross gezeichnet). Nur bis wipe_x.
static void blit_glow(const logo_mask_t *m, const uint8_t *px, int x, int y, color_t c, int alpha, int wipe_x)
{
    const int w = m->w * 2, h = m->h * 2;
    if (alpha <= 4 || !gfx_visible(x, y, w, h)) return;
    for (int yy = y; yy < y + h; yy++) {
        int x0, x1;
        uint16_t *row = gfx_row(yy, &x0, &x1);
        if (!row) continue;
        if (x0 < x) x0 = x;
        if (x1 > x + w) x1 = x + w;
        if (x1 > wipe_x) x1 = wipe_x;
        const uint8_t *mp = px + ((yy - y) >> 1) * m->w;
        for (int xx = x0; xx < x1; xx++) {
            const unsigned a = (mp[(xx - x) >> 1] * (unsigned)alpha) >> 8;
            if (a > 3) row[xx] = gfx_blend(row[xx], c, a);
        }
    }
}

static void draw_wave(float t)                          // Welle mit weichem Schein, spaltenweise (schnell)
{
    if (s_wx1 <= s_wx0) return;
    for (int y = s_wy0; y < s_wy1; y++) {
        int x0, x1;
        uint16_t *row = gfx_row(y, &x0, &x1);
        if (!row) continue;
        if (x0 < s_wx0) x0 = s_wx0;
        if (x1 > s_wx1) x1 = s_wx1;
        const float fy = (float)y + 0.5f;
        for (int x = x0; x < x1; x++) {
            const float d = fabsf(fy - s_wy[x]) * s_wk[x];
            if (d >= WAVE_G) continue;
            const float g = 1.0f - d / WAVE_G;
            uint16_t p = gfx_blend(row[x], C_GREEN, (unsigned)(g * g * 120.0f));   // Schein
            const float core = 1.9f - d;                                           // Kern ca. 3 px
            if (core > 0.0f) p = gfx_blend(p, core >= 1.0f ? RGB(170, 255, 210) : C_GREEN, (unsigned)(clampf(core, 0, 1) * 255.0f));
            row[x] = p;
        }
    }
    if (t < T_LINE1 + 0.1f) {                            // Funken an den Enden, solange der Strich waechst
        const float a = 1.0f - phase(t, T_LINE1 - 0.1f, T_LINE1 + 0.1f);
        const int cy = icon_cy();
        const color_t c = mix(bg_at(DISP_W / 2, cy), C_WHITE, a);
        gfx_circle(s_wx0, cy, 4, c);
        gfx_circle(s_wx1 - 1, cy, 4, c);
    }
}

static void draw_rings(float t)                          // Funkwellen von der Mitte nach aussen
{
    const int cy = icon_cy();
    const color_t bgc = bg_at(DISP_W / 2, cy);
    for (int k = 0; k < 3; k++) {
        float p;
        const float r = ring_r(t, k, &p);
        if (r > 0.0f) gfx_arc(DISP_W / 2.0f, (float)cy, r, 2.5f, 0, 360, mix(bgc, C_BLUE, (1.0f - p) * 0.85f));
    }
    const float f = phase(t, T_WAVE1 - 0.08f, T_WAVE1 + 0.3f);   // Blitz, wenn die Welle im Kasten verschwindet
    if (f > 0.0f && f < 1.0f) {
        const float r = 10.0f + 150.0f * ease_out(f);
        gfx_arc(DISP_W / 2.0f, (float)cy, r, 4.0f * (1.0f - f) + 1.0f, 0, 360, mix(bgc, C_WHITE, 1.0f - f));
    }
}

static void draw_logo(float t)
{
    const int alpha = logo_alpha(t), dy = exit_dy(t);
    if (alpha <= 0) return;
    const int ix = icon_x(), iy = ICON_Y + dy, tx = txt_x();
    const int shine = t >= T_SHINE0 && t < T_SHINE1 ? (int)(-120.0f + 900.0f * ease_io(phase(t, T_SHINE0, T_SHINE1))) : -1;
    // Schein hinter dem Kasten: Aufleuchten, dann leise
    if (t >= T_BOX1 - 0.12f) {
        const float pulse = expf(-powf((t - 1.95f) / 0.28f, 2.0f));
        const float g = (0.30f + 0.70f * pulse) * phase(t, T_BOX1 - 0.12f, T_BOX1 + 0.05f);
        blit_glow(&logo_box_glow, s_glow_box, ix - LOGO_GLOW, iy - LOGO_GLOW, C_BLUE, (int)(g * 200.0f) * alpha / 255, DISP_W);
    }
    // Kasten: waechst aus der Mitte (leicht ueber das Ziel hinaus), danach die echte Form aus dem Logo
    if (t >= T_BOX0 && t < T_BOX1) {
        const float s = ease_back(phase(t, T_BOX0, T_BOX1));
        const int w = (int)(logo_box.w * s), h = (int)(logo_box.h * s);
        if (w > 2 && h > 2) gfx_rrect(DISP_W / 2 - w / 2, icon_cy() - h / 2, w, h, (int)(19.0f * s) + 1, C_BLUE);
    } else if (t >= T_BOX1) {
        blit(&logo_box, ix, iy, C_BLUE, alpha, DISP_W, shine);
    }
    // Pause/Play: von links nach rechts aufgedeckt
    if (t >= T_SYM0) {
        const int wipe = ix + (int)(logo_sym.w * ease_out(phase(t, T_SYM0, T_SYM1)));
        blit(&logo_sym, ix, iy, C_WHITE, alpha, wipe, -1);
    }
    if (t < T_TXT0) return;
    const int y1 = txt1_y() + dy, y2 = txt2_y() + dy;
    const float tp = ease_io(phase(t, T_TXT0, T_TXT1));
    const int edge = tx + (int)((logo_txt1.w + 60) * tp) - 30;
    // Schein hinter dem Schriftzug (folgt dem Lichtstreifen)
    const float pulse = expf(-powf((t - 2.35f) / 0.3f, 2.0f));
    blit_glow(&logo_txt_glow, s_glow_txt, tx - LOGO_GLOW, y1 - LOGO_GLOW, C_BLUE,
              (int)((0.18f + 0.5f * pulse) * 255.0f) * alpha / 255, tp < 1.0f ? edge + 8 : DISP_W);
    // NETROCK: Lichtstreifen deckt auf, an seiner Kante leuchtet es weiss
    blit(&logo_txt1, tx, y1, C_WHITE, alpha, edge + 8, tp < 1.0f ? edge - y1 / 2 : shine);
    if (tp > 0.0f && tp < 1.0f) {
        const color_t c = mix(bg_at(DISP_W / 2, y1), C_WHITE, 0.9f);
        gfx_line((float)edge + 8, (float)y1 - 14, (float)edge + 8, (float)(y1 + logo_txt1.h + 14), 2.0f, c);
    }
    // ENTERTAINMENT: blendet ein und schiebt sich leicht nach oben
    if (t >= T_SUB0) {
        const float p = ease_out(phase(t, T_SUB0, T_SUB1));
        blit(&logo_txt2, tx, y2 + (int)(10.0f * (1.0f - p)), C_BLUE, (int)(p * 255.0f) * alpha / 255, DISP_W, shine);
    }
}

static void draw_tag(float t)                            // I N T E R C O M, Buchstabe fuer Buchstabe, dann wieder weg
{
    if (t < T_TAG0) return;
    static const char *const word = "INTERCOM";
    const font_t *f = &font_m;
    const int sp = 14, n = 8;
    int w = 0;
    char ch[2] = { 0, 0 };
    for (int i = 0; i < n; i++) { ch[0] = word[i]; w += gfx_text_width(f, ch) + (i < n - 1 ? sp : 0); }
    const int y = tag_y();
    const color_t bgc = bg_at(DISP_W / 2, y + 12);
    const float out = phase(t, T_EXIT0 - 0.2f, T_EXIT0 + 0.05f);
    int x = (DISP_W - w) / 2;
    for (int i = 0; i < n; i++) {
        ch[0] = word[i];
        const float a = phase(t, T_TAG0 + 0.05f * (float)i, T_TAG0 + 0.05f * (float)i + 0.15f) * (1.0f - out);
        if (a > 0.0f) gfx_text(f, x, y + (int)(6.0f * (1.0f - a)), ch, mix(bgc, C_GREEN, a));
        x += gfx_text_width(f, ch) + sp;
    }
    const float lp = ease_out(phase(t, T_TAG0 + 0.25f, T_TAG0 + 0.7f)) * (1.0f - out);   // feine Linie darunter
    if (lp > 0.0f) {
        const int lw = (int)((float)w * 0.5f * lp);
        gfx_line((float)(DISP_W / 2 - lw), (float)(y + f->line_h + 8), (float)(DISP_W / 2 + lw), (float)(y + f->line_h + 8), 2.0f,
                 mix(bgc, C_GREEN, 0.7f * lp));
    }
}

void intro_draw(void)
{
    const float t = s_t;
    draw_bg();
    draw_rings(t);
    draw_wave(t);
    draw_tag(t);
    draw_logo(t);
}
