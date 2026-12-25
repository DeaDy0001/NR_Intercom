// Startanimation (Version 2): Lichtpunkt -> Lichtstreifen -> Audio-Welle mit Funkwellen -> Implosion, Blitz,
// Schockwelle und Funken-Explosion -> das Symbol wirbelt in einer 3D-Drehung herein -> ein Laser graviert
// NETROCK und ENTERTAINMENT (Funken an der Schnittkante) -> INTERCOM -> Sternglitzer -> das Logo zoomt heran
// und verblasst, das Licht geht aus, die Oberflaeche blendet ein.
//
// Das Logo selbst ist immer weiss (Zeichen im Kasten: Navy #023a52). Blau/Gruen nur fuer Effekte.
//
// Zeitgesteuert: laeuft auf dem Geraet und in der PC-Vorschau gleich schnell. Pro Bild wird nur der Bereich neu
// gezeichnet, in dem sich etwas bewegt; Ein-/Ausblenden macht die Hintergrundbeleuchtung (kostet keine Rechenzeit).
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

#define C_NAVY  RGB(2, 58, 82)      // #023a52: Zeichen im Kasten, Hintergrund
#define C_GREEN RGB(0, 253, 131)    // #00fd83: nur Welle
#define C_BLUE  RGB(0, 169, 242)    // #00A9F2: Funken, Schein, Funkwellen
#define C_WHITE RGB(255, 255, 255)  // das Logo

// Zeitplan in Sekunden
#define T_LIGHT1  0.45f             // Licht ist an
#define T_LINE0   0.30f             // Lichtstreifen schiesst auseinander
#define T_LINE1   0.62f
#define T_COLL0   1.12f             // Welle beginnt sich zusammenzuziehen
#define T_BURST   1.42f             // Implosion fertig: Blitz, Schockwelle, Funken
#define T_ICON1   2.02f             // Symbol ist gelandet
#define T_LAS0    1.98f             // Laser graviert NETROCK
#define T_LAS1    2.56f
#define T_LAS2    2.50f             // Laser graviert ENTERTAINMENT
#define T_LAS3    2.92f
#define T_TAG0    2.88f             // I N T E R C O M
#define T_GLINT0  3.10f             // Sternglitzer
#define T_HOLD    3.84f             // alles steht: hier wartet der Start auf die Verbindung
#define T_EXIT0   4.00f             // Logo zoomt heran und verblasst
#define T_DARK0   4.13f             // Licht geht aus
#define T_END     4.40f
#define MAX_STEP  66000             // dauert ein Bild laenger, laeuft die Animation langsamer statt zu springen

// Aufbau (Hochformat 480 x 640)
#define ICON_Y   130
#define TXT_GAP  36
#define TAG_GAP  30
#define WAVE_G   7.0f               // Breite des Scheins um die Welle (halb)
#define MAXP     340                // Funken
#define FL       64                 // Kantenlaenge des Licht-Sprites

typedef struct { float x, y, vx, vy, life, max; uint8_t kind; } spark_t;   // kind 0 = Explosion, 1 = Laser

static bool s_run, s_hold, s_held, s_logo_only;
static int64_t s_real0;
static int64_t s_t0, s_last;
static float s_t, s_dt;                                 // Zeit seit dem Start, Dauer des letzten Bildes (Sekunden)
static uint8_t s_fx[DISP_W], s_fy[DISP_H];              // Verlauf des Hintergrunds (getrennt in x und y)
static color_t s_lut[4][256];                           // Hintergrundfarbe je Helligkeit, 4 Stufen Rasterung
static uint8_t s_flare[FL * FL];                        // weicher Lichtfleck (fuer Punkt, Streifen, Blitz, Glitzer)
static float s_wy[DISP_W], s_wk[DISP_W];                // Welle: Hoehe und Neigungsfaktor je Spalte (pro Bild)
static int s_wx0, s_wx1, s_wy0, s_wy1;                  // Spalten / Zeilen mit Welle
static const uint8_t *s_glow_box, *s_glow_txt;          // Scheine, wenn moeglich im schnellen internen RAM
static spark_t s_p[MAXP];
static bool s_burst_done;
static uint32_t s_rng;
static int s_px0, s_py0, s_px1, s_py1;                  // im letzten Bild gezeichneter Bereich
static uint32_t s_frames, s_sum_us, s_max_us;           // Statistik
static int64_t s_ran_us;
#ifndef ESP_PLATFORM
long intro_cost;                                        // PC-Vorschau: ueberblendete Pixel (Mass fuer die Rechenzeit)
#define COST(n) (intro_cost += (n))
#else
#define COST(n) ((void)0)
#endif

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float phase(float t, float a, float b) { return clampf((t - a) / (b - a), 0.0f, 1.0f); }
static float ease_out(float p) { const float q = 1.0f - p; return 1.0f - q * q * q; }
static float ease_in(float p) { return p * p * p; }
static float ease_io(float p) { return p < 0.5f ? 4.0f * p * p * p : 1.0f - powf(-2.0f * p + 2.0f, 3.0f) / 2.0f; }
static float ease_back(float p)                         // schiesst leicht ueber das Ziel hinaus
{
    const float c1 = 1.70158f, c3 = c1 + 1.0f, q = p - 1.0f;
    return 1.0f + c3 * q * q * q + c1 * q * q;
}
static float rnd(void)                                  // 0..1, immer dieselbe Folge (Geraet = Vorschau)
{
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return (float)(s_rng & 0xFFFFFF) / 16777216.0f;
}

// Ueberblenden bg -> fg, a = 0..255. Hier noch einmal als inline: pro Bild laeuft das ueber 100.000-mal.
static inline uint16_t bl(uint16_t bg, uint16_t fg, unsigned a)
{
    const unsigned a5 = (a + 4) >> 3;                   // 0..32
    if (a5 == 0) return bg;
    if (a5 >= 32) return fg;
    const uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81F;
    const uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81F;
    const uint32_t r = (b + (((f - b) * a5) >> 5)) & 0x07E0F81F;
    return (uint16_t)(r | (r >> 16));
}

static color_t mix(color_t a, color_t b, float f) { return bl(a, b, (unsigned)(clampf(f, 0, 1) * 255.0f)); }

static int icon_x(void) { return (DISP_W - logo_box.w) / 2; }
static int icon_cy(void) { return ICON_Y + logo_box.h / 2; }
static int txt_x(void) { return (DISP_W - logo_txt1.w) / 2; }
static int txt1_y(void) { return ICON_Y + logo_box.h + TXT_GAP; }
static int txt2_y(void) { return txt1_y() + logo_txt1.h + logo_txt_gap; }
static int tag_y(void) { return txt2_y() + logo_txt2.h + TAG_GAP; }
static int logo_cy(void) { return (ICON_Y + txt2_y() + logo_txt2.h) / 2; }
static float exit_zoom(float t) { return 1.0f + 0.22f * ease_in(phase(t, T_EXIT0, T_END)); }
static int logo_alpha(float t) { return (int)(255.0f * (1.0f - ease_io(phase(t, T_EXIT0 + 0.05f, T_END - 0.05f)))); }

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
    for (int y = 0; y < FL; y++) {                      // Lichtfleck: heller Kern, weicher Auslauf
        for (int x = 0; x < FL; x++) {
            const float dx = ((float)x + 0.5f - FL / 2.0f) / (FL / 2.0f), dy = ((float)y + 0.5f - FL / 2.0f) / (FL / 2.0f);
            const float d2 = dx * dx + dy * dy;
            const float v = d2 >= 1.0f ? 0.0f : 0.72f * expf(-d2 * 3.4f) + 0.28f * expf(-d2 * 34.0f);
            s_flare[y * FL + x] = (uint8_t)(255.0f * clampf(v * (1.0f - d2), 0, 1));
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
    memset(s_p, 0, sizeof(s_p));
    s_rng = 0x2F6E2B1u;
    s_burst_done = false;
    s_run = true;
    s_hold = s_held = s_logo_only = false;
    s_t0 = s_real0 = now_us;
    s_ran_us = 0;
    s_last = 0;
    s_t = 0;
    s_frames = s_sum_us = s_max_us = 0;
    s_px0 = s_py0 = 0;
    s_px1 = DISP_W;
    s_py1 = DISP_H;
    gfx_invalidate_all();
}

void intro_start_logo(int64_t now_us)
{
    intro_start(now_us);
    s_logo_only = true;
    s_burst_done = true;
}

void intro_hold(bool on) { s_hold = on; }
bool intro_held(void) { return s_run && s_held; }
bool intro_running(void) { return s_run; }

void intro_skip(int64_t now_us)
{
    if (!s_run) return;
    const float t = (float)(now_us - s_t0) / 1e6f;
    if (t < T_EXIT0) {                                   // gleich zum Ausblenden
        s_t0 = now_us - (int64_t)(T_EXIT0 * 1e6f);
        memset(s_p, 0, sizeof(s_p));
        s_burst_done = true;
    }
}

float intro_light(void)
{
    if (!s_run) return 1.0f;
    const float on = s_logo_only ? (float)(s_last - s_real0) / 1e6f : s_t;
    return ease_out(phase(on, 0.0f, T_LIGHT1)) * (1.0f - ease_io(phase(s_t, T_DARK0, T_END)));
}

void intro_note_frame(uint32_t us)
{
    if (s_held || s_logo_only) return;                   // gezaehlt wird nur die Animation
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

// ---------------------------------------------------------------- Bewegung (einmal pro Bild)
static float voice(float u, float t)                    // Wellenform, die wie eine Stimme aussieht
{
    const float tau = 6.2831853f;
    return 0.55f * sinf(tau * (3.1f * u - 2.3f * t)) + 0.30f * sinf(tau * (7.3f * u + 3.7f * t)) +
           0.15f * sinf(tau * (13.0f * u - 5.1f * t));
}

static void calc_wave(float t)
{
    s_wx0 = s_wx1 = 0;
    if (t < T_LINE0 || t >= T_BURST) return;
    const float coll = ease_in(phase(t, T_COLL0, T_BURST));
    const float span = 230.0f * ease_out(phase(t, T_LINE0, T_LINE1)) * (1.0f - coll);
    const float amp = 74.0f * ease_out(phase(t, T_LINE1 - 0.05f, T_LINE1 + 0.28f)) * (1.0f - coll * 0.6f);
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
    static const float start[3] = { 0.62f, 0.84f, 1.06f };
    *p = phase(t, start[k], start[k] + 0.80f);
    return *p <= 0.0f || *p >= 1.0f ? 0.0f : 20.0f + 210.0f * ease_out(*p);
}

static spark_t *spawn(void)
{
    for (int i = 0; i < MAXP; i++) if (s_p[i].life <= 0.0f) return &s_p[i];
    return NULL;
}

static float laser_x(float t, float a, float b, int w)  // x des Laserstrahls relativ zum Text (ausserhalb: -1000)
{
    if (t < a || t > b + 0.02f) return -1000.0f;
    return -24.0f + ((float)w + 48.0f) * ease_io(phase(t, a, b));
}

static void laser_sparks(float t, float a, float b, const logo_mask_t *m, int y0)
{
    const float lx = laser_x(t, a, b, m->w);
    const int mx = (int)lx;
    if (mx < 0 || mx >= m->w) return;
    for (int n = 0; n < 9; n++) {                        // dort, wo der Strahl gerade Schrift schneidet
        const int ry = (int)(rnd() * (float)m->h);
        if (m->px[ry * m->w + mx] < 120) continue;
        spark_t *p = spawn();
        if (!p) return;
        p->x = (float)(txt_x() + mx);
        p->y = (float)(y0 + ry);
        p->vx = -40.0f + 240.0f * rnd();
        p->vy = -260.0f * rnd() - 30.0f;
        p->max = p->life = 0.22f + 0.33f * rnd();
        p->kind = 1;
    }
}

static void step_sparks(float t, float dt)
{
    if (!s_burst_done && t >= T_BURST) {                 // Explosion: Funken in alle Richtungen
        s_burst_done = true;
        for (int i = 0; i < 210; i++) {
            spark_t *p = spawn();
            if (!p) break;
            const float a = rnd() * 6.2831853f, v = 110.0f + 520.0f * rnd() * rnd();
            p->x = DISP_W / 2.0f;
            p->y = (float)icon_cy();
            p->vx = cosf(a) * v * 1.15f;
            p->vy = sinf(a) * v;
            p->max = p->life = 0.40f + 0.65f * rnd();
            p->kind = 0;
        }
    }
    laser_sparks(t, T_LAS0, T_LAS1, &logo_txt1, txt1_y());
    laser_sparks(t, T_LAS2, T_LAS3, &logo_txt2, txt2_y());
    for (int i = 0; i < MAXP; i++) {
        spark_t *p = &s_p[i];
        if (p->life <= 0.0f) continue;
        p->life -= dt;
        const float drag = expf(-(p->kind ? 1.2f : 2.6f) * dt);
        p->vx *= drag;
        p->vy = p->vy * drag + (p->kind ? 620.0f : 150.0f) * dt;   // Schwerkraft
        p->x += p->vx * dt;
        p->y += p->vy * dt;
        if (p->x < 2 || p->x > DISP_W - 3 || p->y < 2 || p->y > DISP_H - 3) p->life = 0;
    }
}

static float glint(float t, int i, float *x, float *y)   // Sternglitzer i: Staerke 0..1 und Ort
{
    const float pos[3][2] = {
        { (float)(icon_x() + logo_box.w - 10), (float)(ICON_Y + 10) },
        { (float)(txt_x() + 8), (float)(txt1_y() + 6) },
        { (float)(txt_x() + logo_txt1.w - 8), (float)(txt1_y() + logo_txt1.h - 8) },
    };
    *x = pos[i][0];
    *y = pos[i][1];
    const float p = phase(t, T_GLINT0 + 0.14f * (float)i, T_GLINT0 + 0.14f * (float)i + 0.42f);
    return p <= 0.0f || p >= 1.0f ? 0.0f : sinf(p * 3.1415927f);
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
    s_dt = first ? 0.0f : clampf((float)(now_us - s_last) / 1e6f, 0.0f, 0.1f);
    if (first) s_t0 = now_us - (s_logo_only ? (int64_t)(T_HOLD * 1e6f) : 0);
    else if (now_us - s_last > MAX_STEP) s_t0 += now_us - s_last - MAX_STEP;
    s_last = now_us;
    s_t = (float)(now_us - s_t0) / 1e6f;
    s_held = s_hold && s_t >= T_HOLD;
    if (s_held) {
        s_t = T_HOLD;
        s_t0 = now_us - (int64_t)(T_HOLD * 1e6f);
    } else if (s_t < T_HOLD) {
        s_ran_us = now_us - s_real0;
    }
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
    step_sparks(t, s_dt);
    // Bereich, in dem sich in diesem Bild etwas bewegt (dazu der vom letzten Bild, damit Altes verschwindet)
    int x0 = DISP_W, y0 = DISP_H, x1 = 0, y1 = 0;
    const int cx = DISP_W / 2, cy = icon_cy();
    if (t < T_LINE1 + 0.2f) add(&x0, &y0, &x1, &y1, 0, cy - 64, DISP_W, cy + 64);                 // Punkt und Lichtstreifen
    if (s_wx1 > s_wx0) add(&x0, &y0, &x1, &y1, s_wx0 - 8, s_wy0, s_wx1 + 8, s_wy1);
    for (int k = 0; k < 3; k++) {
        float p;
        const int r = (int)ring_r(t, k, &p);
        if (r) add(&x0, &y0, &x1, &y1, cx - r - 4, cy - r - 4, cx + r + 4, cy + r + 4);
    }
    if (t >= T_COLL0 && t < T_BURST + 0.55f) add(&x0, &y0, &x1, &y1, 0, cy - 238, DISP_W, cy + 238);   // Blitz, Schockwelle
    for (int i = 0; i < MAXP; i++) {
        if (s_p[i].life <= 0.0f) continue;
        add(&x0, &y0, &x1, &y1, (int)s_p[i].x - 14, (int)s_p[i].y - 14, (int)s_p[i].x + 14, (int)s_p[i].y + 14);
    }
    // Logo-Teile nur, solange sich daran etwas tut - danach stehen sie still und kosten nichts mehr
    if (t >= T_BURST && t < T_ICON1 + 0.27f)
        add(&x0, &y0, &x1, &y1, icon_x() - 60, ICON_Y - 60, icon_x() + logo_box.w + 60, ICON_Y + logo_box.h + 60);
    if (t >= T_LAS0 && t < T_LAS3 + 0.32f)
        add(&x0, &y0, &x1, &y1, 0, txt1_y() - LOGO_GLOW - 40, DISP_W, txt2_y() + logo_txt2.h + LOGO_GLOW + 30);
    if ((t >= T_TAG0 && t < T_TAG0 + 0.75f) || (t >= T_EXIT0 - 0.15f && t < T_EXIT0 + 0.12f))
        add(&x0, &y0, &x1, &y1, 40, tag_y() - 8, DISP_W - 40, tag_y() + 56);
    if (t >= T_EXIT0) add(&x0, &y0, &x1, &y1, 0, ICON_Y - 70, DISP_W, txt2_y() + logo_txt2.h + 70);   // Logo zoomt heran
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
    // Sternglitzer: jeder ein eigener kleiner Bereich (liegen weit auseinander)
    for (int i = 0; i < 3; i++) {
        float gx, gy;
        if (glint(t, i, &gx, &gy) > 0.0f || glint(t - 0.07f, i, &gx, &gy) > 0.0f)
            gfx_invalidate((int)gx - 80, (int)gy - 80, 160, 160);
    }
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

// Maske (8 Bit Deckkraft) in Farbe c auf das Rechteck (x, y, w, h) zeichnen: beliebig gestreckt, alpha 0..255,
// nur Spalten < wipe_x (Aufdecken). Unverzerrt (w, h = Maskengroesse) ist es am schaerfsten.
static void blit(const uint8_t *px, int mw, int mh, int x, int y, int w, int h, color_t c, int alpha, int wipe_x)
{
    if (alpha <= 3 || w <= 0 || h <= 0 || !gfx_visible(x, y, w, h)) return;
    const int sx = (mw << 16) / w, sy = (mh << 16) / h;         // Schritt in der Maske je Bildpunkt (16.16)
    for (int yy = y; yy < y + h; yy++) {
        int x0, x1;
        uint16_t *row = gfx_row(yy, &x0, &x1);
        if (!row) continue;
        if (x0 < x) x0 = x;
        if (x1 > x + w) x1 = x + w;
        if (x1 > wipe_x) x1 = wipe_x;
        if (x1 > x0) COST(x1 - x0);
        const uint8_t *mp = px + (((yy - y) * sy) >> 16) * mw;
        if (w == mw) {                                           // nicht gestreckt: schnellster Weg
            mp -= x;
            for (int xx = x0; xx < x1; xx++) {
                const unsigned a = mp[xx];
                if (!a) continue;
                row[xx] = a == 255 && alpha >= 255 ? c : bl(row[xx], c, (a * (unsigned)alpha) >> 8);
            }
            continue;
        }
        int fx = (x0 - x) * sx;
        for (int xx = x0; xx < x1; xx++, fx += sx) {
            const unsigned a = (mp[fx >> 16] * (unsigned)alpha) >> 8;
            if (a > 3) row[xx] = bl(row[xx], c, a);
        }
    }
}

static void blit_m(const logo_mask_t *m, int x, int y, color_t c, int alpha, int wipe_x)
{
    blit(m->px, m->w, m->h, x, y, m->w, m->h, c, alpha, wipe_x);
}

// Lichtfleck mit Mitte (cx, cy), Breite w und Hoehe h (gestreckt: Lichtstreifen)
static void flare(float cx, float cy, float w, float h, color_t c, float alpha)
{
    if (alpha <= 0.01f || w < 2.0f || h < 2.0f) return;
    blit(s_flare, FL, FL, (int)(cx - w * 0.5f), (int)(cy - h * 0.5f), (int)w, (int)h, c, (int)(clampf(alpha, 0, 1) * 255.0f), DISP_W);
}

static void star(float cx, float cy, float size, float alpha)   // Sternglitzer: zwei gekreuzte Lichtstreifen + Kern
{
    flare(cx, cy, size * 2.2f, size * 0.16f, C_WHITE, alpha);
    flare(cx, cy, size * 0.16f, size * 2.2f, C_WHITE, alpha);
    flare(cx, cy, size * 0.7f, size * 0.7f, C_WHITE, alpha);
}

static void draw_wave(void)                             // Welle mit weichem Schein, spaltenweise (schnell)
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
            uint16_t p = bl(row[x], C_GREEN, (unsigned)(g * g * 130.0f));   // Schein
            const float core = 1.9f - d;                                           // Kern ca. 3 px, innen fast weiss
            if (core > 0.0f) p = bl(p, core >= 1.0f ? RGB(200, 255, 228) : C_GREEN, (unsigned)(clampf(core, 0, 1) * 255.0f));
            row[x] = p;
        }
    }
}

static void draw_light(float t)                         // Lichtpunkt, Lichtstreifen, Implosion, Blitz
{
    const float cx = DISP_W / 2.0f, cy = (float)icon_cy();
    // Punkt: pulsiert, dann schiesst der Streifen auseinander
    if (t < T_LINE1 + 0.15f) {
        const float beat = 0.55f + 0.45f * sinf(t * 21.0f);
        const float a = ease_out(phase(t, 0.02f, 0.18f)) * (1.0f - phase(t, T_LINE1 - 0.1f, T_LINE1 + 0.15f));
        flare(cx, cy, 90.0f * beat + 30.0f, 90.0f * beat + 30.0f, C_BLUE, 0.55f * a);
        flare(cx, cy, 26.0f + 10.0f * beat, 26.0f + 10.0f * beat, C_WHITE, a);
        const float s = ease_out(phase(t, T_LINE0, T_LINE1));
        if (s > 0.0f) {
            const float fa = 1.0f - phase(t, T_LINE1 - 0.05f, T_LINE1 + 0.2f);
            flare(cx, cy, 520.0f * s, 34.0f, C_BLUE, 0.6f * fa);
            flare(cx, cy, 500.0f * s, 9.0f, C_WHITE, fa);
        }
    }
    // Implosion: Licht sammelt sich in der Mitte
    if (t >= T_COLL0 && t < T_BURST) {
        const float p = ease_in(phase(t, T_COLL0, T_BURST));
        flare(cx, cy, 60.0f + 150.0f * p, 60.0f + 150.0f * p, C_BLUE, 0.7f * p);
        flare(cx, cy, 20.0f + 60.0f * p, 20.0f + 60.0f * p, C_WHITE, p);
    }
    // Blitz: gross und kurz, dazu ein Lichtstreifen quer
    if (t >= T_BURST && t < T_BURST + 0.5f) {
        const float p = phase(t, T_BURST, T_BURST + 0.5f), a = 1.0f - p * (2.0f - p);   // sofort hell, klingt weich aus
        // nicht groesser: jeder Bildpunkt davon wird ueberblendet. Mit dem Verblassen wird er auch kleiner.
        const float sz = (250.0f + 130.0f * ease_out(p)) * (0.55f + 0.45f * a);
        if (a > 0.05f) flare(cx, cy, sz, sz, C_BLUE, a);
        flare(cx, cy, 230.0f * (0.35f + 0.65f * a), 230.0f * (0.35f + 0.65f * a), C_WHITE, a);
        flare(cx, cy, 480.0f, 30.0f * a + 4.0f, C_WHITE, a);
    }
}

static void draw_rings(float t)                          // Funkwellen und Schockwelle
{
    const int cy = icon_cy();
    const color_t bgc = bg_at(DISP_W / 2, cy);
    for (int k = 0; k < 3; k++) {
        float p;
        const float r = ring_r(t, k, &p);
        if (r > 0.0f) gfx_arc(DISP_W / 2.0f, (float)cy, r, 2.5f, 0, 360, mix(bgc, C_BLUE, (1.0f - p) * 0.85f));
    }
    const float f = phase(t, T_BURST, T_BURST + 0.45f);          // Schockwelle: erst dick und weiss, dann duenn und blau
    if (f > 0.0f && f < 1.0f) {
        const float r = 24.0f + 205.0f * ease_out(f);
        gfx_arc(DISP_W / 2.0f, (float)cy, r, 9.0f * (1.0f - f) + 1.5f, 0, 360, mix(bgc, mix(C_WHITE, C_BLUE, f), 1.0f - f * f));
        if (f > 0.15f) {
            const float f2 = (f - 0.15f) / 0.85f;
            gfx_arc(DISP_W / 2.0f, (float)cy, 16.0f + 150.0f * ease_out(f2), 2.0f, 0, 360, mix(bgc, C_BLUE, 0.7f * (1.0f - f2)));
        }
    }
}

static void put(int x, int y, color_t c, unsigned a)
{
    int x0, x1;
    uint16_t *row = gfx_row(y, &x0, &x1);
    if (row && x >= x0 && x < x1) row[x] = bl(row[x], c, a);
}

static void draw_sparks(int kind)                       // Funken mit kurzem Schweif (0 = Explosion, 1 = Laser)
{
    for (int i = 0; i < MAXP; i++) {
        const spark_t *p = &s_p[i];
        if (p->life <= 0.0f || p->kind != kind) continue;
        const float f = p->life / p->max;
        const color_t c = f > 0.55f ? C_WHITE : mix(C_BLUE, C_WHITE, f / 0.55f);
        const unsigned a = (unsigned)(255.0f * clampf(f * 1.6f, 0, 1));
        const int x = (int)p->x, y = (int)p->y;
        put(x, y, c, a);
        put(x + 1, y, c, a);
        put(x, y + 1, c, a);
        put(x + 1, y + 1, c, a);
        put(x - 1, y, c, a / 2); put(x + 2, y, c, a / 2); put(x, y - 1, c, a / 2); put(x, y + 2, c, a / 2);
        put(x - 1, y + 1, c, a / 2); put(x + 2, y + 1, c, a / 2); put(x + 1, y - 1, c, a / 2); put(x + 1, y + 2, c, a / 2);
        for (int k = 1; k <= 3; k++) {                   // Schweif entgegen der Flugrichtung
            const float q = 0.011f * (float)k;
            put((int)(p->x - p->vx * q), (int)(p->y - p->vy * q), c, a / (unsigned)(k + 1));
        }
    }
}

// Symbol: weisser Kasten, Zeichen in Navy. Mitte (cx, cy), gestreckt um (sx, sy)
static void draw_icon(float cx, float cy, float sx, float sy, int alpha)
{
    const int w = (int)((float)logo_box.w * sx + 0.5f), h = (int)((float)logo_box.h * sy + 0.5f);
    if (w < 3 || h < 3) return;
    const int x = (int)(cx - (float)w * 0.5f), y = (int)(cy - (float)h * 0.5f);
    blit(logo_box.px, logo_box.w, logo_box.h, x, y, w, h, C_WHITE, alpha, DISP_W);
    blit(logo_sym.px, logo_sym.w, logo_sym.h, x, y, w, h, C_NAVY, alpha, DISP_W);
}

static void draw_logo(float t)
{
    if (t < T_BURST) return;
    const int alpha = logo_alpha(t);
    if (alpha <= 0) return;
    const float z = exit_zoom(t);
    const bool zoom = t >= T_EXIT0;                      // ab hier ohne Schein: gestreckt und verblassend
    const float mx = DISP_W / 2.0f, my = (float)logo_cy();          // Mittelpunkt beim Heranzoomen
    const float gl = 0.26f;                              // leiser blauer Schein hinter dem weissen Logo
    // Symbol: wirbelt herein (Drehung um die senkrechte Achse), landet mit Federn
    if (t < T_ICON1) {
        const float p = phase(t, T_BURST, T_ICON1);
        const float ang = (1.0f - ease_out(p)) * 2.5f * 3.1415927f;
        const float sc = 0.2f + 0.8f * ease_back(p);
        float c = fabsf(cosf(ang));
        if (c < 0.06f) c = 0.06f;
        draw_icon(mx, (float)icon_cy(), sc * c, sc, 255);
    } else if (!zoom) {
        blit(s_glow_box, logo_box_glow.w, logo_box_glow.h, icon_x() - LOGO_GLOW, ICON_Y - LOGO_GLOW, logo_box_glow.w * 2,
             logo_box_glow.h * 2, C_BLUE, (int)(gl * 255.0f * phase(t, T_ICON1, T_ICON1 + 0.2f)), DISP_W);
        draw_icon(mx, (float)icon_cy(), 1.0f, 1.0f, alpha);
    } else {
        draw_icon(mx, my + ((float)icon_cy() - my) * z, z, z, alpha);
    }
    // Schriftzug: vom Laser graviert, immer weiss
    if (t < T_LAS0) return;
    const int tx = txt_x(), y1 = txt1_y(), y2 = txt2_y();
    const float l1 = laser_x(t, T_LAS0, T_LAS1, logo_txt1.w), l2 = laser_x(t, T_LAS2, T_LAS3, logo_txt2.w);
    if (!zoom) {
        const int w1 = t > T_LAS1 ? DISP_W : tx + (int)l1, w2 = t > T_LAS3 ? DISP_W : t < T_LAS2 ? 0 : tx + (int)l2;
        if (t > T_LAS3)                                  // Schein erst, wenn beide Zeilen stehen
            blit(s_glow_txt, logo_txt_glow.w, logo_txt_glow.h, tx - LOGO_GLOW, y1 - LOGO_GLOW, logo_txt_glow.w * 2,
                 logo_txt_glow.h * 2, C_BLUE, (int)(gl * 255.0f * phase(t, T_LAS3, T_LAS3 + 0.25f)), DISP_W);
        blit_m(&logo_txt1, tx, y1, C_WHITE, alpha, w1);
        blit_m(&logo_txt2, tx, y2, C_WHITE, alpha, w2);
    } else {                                             // Heranzoomen: beide Zeilen um den Mittelpunkt gestreckt
        const int w = (int)((float)logo_txt1.w * z + 0.5f);
        const int x = (int)(mx - (float)w * 0.5f);
        blit(logo_txt1.px, logo_txt1.w, logo_txt1.h, x, (int)(my + ((float)y1 - my) * z), w, (int)((float)logo_txt1.h * z + 0.5f),
             C_WHITE, alpha, DISP_W);
        blit(logo_txt2.px, logo_txt2.w, logo_txt2.h, x, (int)(my + ((float)y2 - my) * z), w, (int)((float)logo_txt2.h * z + 0.5f),
             C_WHITE, alpha, DISP_W);
    }
    // Laserstrahl: heller Kern, blauer Schein, Brennpunkt
    for (int k = 0; k < 2; k++) {
        const float lx = k ? l2 : l1;
        const logo_mask_t *m = k ? &logo_txt2 : &logo_txt1;
        if (lx < -30.0f || lx > (float)m->w + 30.0f) continue;
        const float bx = (float)tx + lx, by = (float)(k ? y2 : y1) + (float)m->h * 0.5f, bh = (float)m->h + 44.0f;
        flare(bx, by, 46.0f, bh * 1.5f, C_BLUE, 0.8f);
        flare(bx, by, 10.0f, bh * 1.35f, C_WHITE, 1.0f);
        flare(bx, by, 60.0f, 60.0f, C_WHITE, 0.55f);
    }
}

static void draw_glints(float t)                         // Sternglitzer an drei Ecken, kurz nacheinander
{
    for (int i = 0; i < 3; i++) {
        float x, y;
        const float a = glint(t, i, &x, &y);
        if (a > 0.0f) star(x, y, 26.0f + 44.0f * a, a);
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
    const float out = phase(t, T_EXIT0 - 0.12f, T_EXIT0 + 0.08f);
    int x = (DISP_W - w) / 2;
    for (int i = 0; i < n; i++) {
        ch[0] = word[i];
        const float a = phase(t, T_TAG0 + 0.045f * (float)i, T_TAG0 + 0.045f * (float)i + 0.15f) * (1.0f - out);
        if (a > 0.0f) gfx_text(f, x, y + (int)(6.0f * (1.0f - a)), ch, mix(bgc, C_BLUE, a));
        x += gfx_text_width(f, ch) + sp;
    }
    const float lp = ease_out(phase(t, T_TAG0 + 0.2f, T_TAG0 + 0.6f)) * (1.0f - out);   // feine Linie darunter
    if (lp > 0.0f) {
        const int lw = (int)((float)w * 0.5f * lp);
        gfx_line((float)(DISP_W / 2 - lw), (float)(y + f->line_h + 8), (float)(DISP_W / 2 + lw), (float)(y + f->line_h + 8), 2.0f,
                 mix(bgc, C_BLUE, 0.7f * lp));
    }
}

void intro_draw(void)
{
    const float t = s_t;
    draw_bg();
    draw_rings(t);
    draw_wave();
    draw_light(t);
    draw_tag(t);
    draw_sparks(0);                                      // Explosion: fliegt hinter dem Symbol hervor
    draw_logo(t);
    draw_glints(t);
    draw_sparks(1);                                      // Laserfunken: vor der Schrift
}

// ---------------------------------------------------------------- Ausschalten
void outro_prepare(void) { make_tables(); }

static void draw_bg_dim(int k)                           // Hintergrund mit Helligkeit k = 0..256
{
    if (k >= 256) { draw_bg(); return; }
    for (int y = 0; y < DISP_H; y++) {
        int x0, x1;
        uint16_t *row = gfx_row(y, &x0, &x1);
        if (!row) continue;
        const int fy = (s_fy[y] * k) >> 8, yd = (y & 1) * 2;
        for (int x = x0; x < x1; x++) row[x] = s_lut[yd + (x & 1)][(s_fx[x] * fy) >> 8];
    }
}

void outro_draw_count(float left, float total)
{
    const float cx = DISP_W / 2.0f, cy = OUTRO_CY, r = 100.0f;
    draw_bg();
    const color_t bg = bg_at(DISP_W / 2, OUTRO_CY);
    const float p = clampf(left / total, 0, 1);
    const color_t c = mix(RGB(255, 80, 70), C_BLUE, (left - 0.6f) / 2.0f);   // zum Schluss rot
    const int n = (int)ceilf(left - 0.001f);
    const float f = clampf((float)n - left, 0, 1);       // Anteil der laufenden Sekunde: ein Ring laeuft nach aussen
    gfx_arc(cx, cy, 52.0f + 40.0f * ease_out(f), 2.0f, 0, 360, mix(bg, c, 0.45f * (1.0f - f)));
    gfx_arc(cx, cy, r, 10.0f, 0, 360, mix(bg, C_WHITE, 0.12f));
    if (p > 0.002f) {
        const float a = (-90.0f + 360.0f * p) * 0.01745329f, tx = cx + r * cosf(a), ty = cy + r * sinf(a);
        gfx_arc(cx, cy, r, 10.0f, -90.0f, -90.0f + 360.0f * p, c);
        flare(tx, ty, 52, 52, c, 0.8f);
        flare(tx, ty, 26, 26, C_WHITE, 1.0f);
    }
    const char b[2] = { (char)('0' + (n < 1 ? 1 : n > 9 ? 9 : n)), 0 };
    gfx_text_box(&font_xl, 0, OUTRO_CY - font_xl.line_h / 2, DISP_W, ALIGN_CENTER, b, C_WHITE);
    gfx_text_box(&font_m, 0, 92, DISP_W, ALIGN_CENTER, "Ausschalten in", C_WHITE);
    gfx_text_box(&font_s, 0, 430, DISP_W, ALIGN_CENTER, "Loslassen = abbrechen", RGB(150, 172, 188));
}

static void logo_squash(float cy, float sx, float sy, int alpha)   // ganzes Logo um seine Mitte gestreckt
{
    const float mx = DISP_W / 2.0f, my = (float)logo_cy();
    draw_icon(mx, cy + ((float)icon_cy() - my) * sy, sx, sy, alpha);
    const int w = (int)((float)logo_txt1.w * sx + 0.5f), x = (int)(mx - (float)w * 0.5f);
    blit(logo_txt1.px, logo_txt1.w, logo_txt1.h, x, (int)(cy + ((float)txt1_y() - my) * sy), w,
         (int)((float)logo_txt1.h * sy + 0.5f), C_WHITE, alpha, DISP_W);
    blit(logo_txt2.px, logo_txt2.w, logo_txt2.h, x, (int)(cy + ((float)txt2_y() - my) * sy), w,
         (int)((float)logo_txt2.h * sy + 0.5f), C_WHITE, alpha, DISP_W);
}

// Ring stuerzt ein -> Blitz, das Logo erscheint -> faellt zu einer Lichtlinie zusammen -> Punkt -> dunkel
void outro_draw(float t)
{
    const float cx = DISP_W / 2.0f, cy = OUTRO_CY;
    draw_bg_dim((int)(256.0f * (1.0f - ease_io(phase(t, 0.85f, 1.20f)))));
    if (t < 0.28f) {
        const float p = ease_in(phase(t, 0.0f, 0.28f));
        gfx_arc(cx, cy, 100.0f * (1.0f - p) + 3.0f, 10.0f * (1.0f - p) + 3.0f, 0, 360, mix(RGB(255, 80, 70), C_WHITE, p));
        flare(cx, cy, 40.0f + 140.0f * p, 40.0f + 140.0f * p, C_WHITE, p);
        return;
    }
    if (t < 1.12f) {
        const float in = phase(t, 0.28f, 0.50f), q = phase(t, 0.88f, 1.12f);
        const float s = 0.72f + 0.28f * ease_back(in);
        logo_squash(cy, s * (1.0f + 0.10f * q), s * (1.0f - 0.99f * ease_in(q)), (int)(255.0f * phase(t, 0.28f, 0.38f)));
        const float a = 1.0f - ease_out(phase(t, 0.28f, 0.62f));                // Blitz klingt aus
        if (a > 0.04f) {
            flare(cx, cy, 380.0f, 380.0f, C_BLUE, a);
            flare(cx, cy, 200.0f, 200.0f, C_WHITE, a);
            flare(cx, cy, 480.0f, 26.0f * a + 4.0f, C_WHITE, a);
        }
        if (q > 0.0f) {                                                          // Licht sammelt sich in der Linie
            flare(cx, cy, 480.0f, 40.0f, C_BLUE, 0.7f * q);
            flare(cx, cy, 480.0f, 12.0f, C_WHITE, q);
        }
        return;
    }
    const float l = 1.0f - ease_io(phase(t, 1.12f, 1.38f)), d = 1.0f - ease_io(phase(t, 1.40f, OUTRO_T - 0.05f));
    flare(cx, cy, 480.0f * l, 36.0f, C_BLUE, 0.7f);
    flare(cx, cy, 480.0f * l, 11.0f, C_WHITE, 1.0f);
    if (d > 0.02f) {
        const float k = 1.0f - 0.7f * l;
        flare(cx, cy, 120.0f * k * d + 8.0f, 120.0f * k * d + 8.0f, C_BLUE, 0.7f * d);
        star(cx, cy, 60.0f * k * d + 6.0f, d);
    }
}

float outro_light(float t) { return 1.0f - ease_io(phase(t, 1.50f, OUTRO_T)); }

// Maske in halber Groesse: Mittelwert aus 2 x 2 Punkten (glatte Kanten)
static void blit_half(const logo_mask_t *m, int x, int y, color_t c)
{
    const int w = m->w / 2, h = m->h / 2;
    if (!gfx_visible(x, y, w, h)) return;
    for (int yy = y; yy < y + h; yy++) {
        int x0, x1;
        uint16_t *row = gfx_row(yy, &x0, &x1);
        if (!row) continue;
        if (x0 < x) x0 = x;
        if (x1 > x + w) x1 = x + w;
        const uint8_t *a = m->px + (yy - y) * 2 * m->w, *b = a + m->w;
        for (int xx = x0; xx < x1; xx++) {
            const int i = (xx - x) * 2;
            const unsigned v = (unsigned)(a[i] + a[i + 1] + b[i] + b[i + 1]) / 4;
            if (v) row[xx] = bl(row[xx], c, v);
        }
    }
}

void logo_draw_small(int cx, int y)
{
    blit_half(&logo_box, cx - logo_box.w / 4, y, C_WHITE);
    blit_half(&logo_sym, cx - logo_box.w / 4, y, C_NAVY);
    const int y1 = y + (logo_box.h + TXT_GAP) / 2, y2 = y1 + (logo_txt1.h + logo_txt_gap) / 2;
    blit_half(&logo_txt1, cx - logo_txt1.w / 4, y1, C_WHITE);
    blit_half(&logo_txt2, cx - logo_txt2.w / 4, y2, C_WHITE);
}

// ---------------------------------------------------------------- Energie-Strahlen beim Anstecken
// Gerade Lichtstrahlen schiessen aus der Ecke unten rechts (dort steckt das Kabel) faecherfoermig ueber den Bildschirm.
// Je Strahl laufen zwei Werte linear mit x mit: q = Abstand hinter der Spitze, p = Abstand quer zur Mitte. Deckkraft und
// Farbe kommen aus Tabellen, gezeichnet wird je Zeile nur das Stueck, das der Strahl wirklich belegt.
#define CB_N     36                                      // Strahlen (CB_N - CB_WIDE und CB_WIDE prim: jeder bekommt einen eigenen Winkel)
#define CB_WIDE  7                                       // davon breite, zarte Lichtbahnen (zuerst gezeichnet)
#define CB_FLY   0.80f                                   // Flugzeit der Spitze ueber die Diagonale (Sekunden)
#define CB_REACH 830.0f
#define CB_Q     256                                     // Stufen laengs
#define CB_P     64                                      // Stufen quer (halbe Breite)
typedef struct { float c, s, ic, is, t0, fly, len, w, a, head, kq, kp; } beam_t;
static beam_t   s_cb[CB_N];
static uint8_t  s_cbq[2][CB_Q], s_cbp[2][CB_P];
static uint16_t s_cbc[2][CB_P];
static float    s_cbt;
static color_t  s_cbcol;

void cbeam_start(bool warn)
{
    make_tables();                                       // fuer die Lichtpunkte
    s_cbcol = warn ? RGB(255, 196, 0) : RGB(0, 235, 110);
    const color_t deep = warn ? RGB(200, 120, 0) : RGB(0, 170, 80), hot = warn ? RGB(255, 246, 210) : RGB(220, 255, 236);
    for (int i = 0; i < CB_Q; i++) {                     // 0 = Spitze, 255 = Ende des Schweifs
        const float q = (float)i / (CB_Q - 1);
        s_cbq[0][i] = (uint8_t)(255.0f * clampf(q / 0.03f, 0, 1) * powf(1.0f - q, 1.25f));
        s_cbq[1][i] = (uint8_t)(255.0f * ease_io(clampf(q / 0.45f, 0, 1)) * ease_io(clampf((1.0f - q) / 0.55f, 0, 1)));   // weich auslaufend
    }
    for (int i = 0; i < CB_P; i++) {
        const float u = (float)i / CB_P, core = expf(-u * u * 90.0f), glow = 0.62f * (1.0f - u) * (1.0f - u) * (1.0f - u);
        s_cbp[0][i] = (uint8_t)(250.0f * clampf(core + glow, 0, 1));
        s_cbc[0][i] = mix(mix(s_cbcol, deep, u), hot, core);
        const float e = 1.0f - u * u;
        s_cbp[1][i] = (uint8_t)(110.0f * e * e);         // breite Bahn: weich, durchscheinend
        s_cbc[1][i] = mix(s_cbcol, deep, u);
    }
    for (int i = 0; i < CB_N; i++) {
        const bool wide = i < CB_WIDE;
        const int n = wide ? CB_WIDE : CB_N - CB_WIDE, k = wide ? i : i - CB_WIDE;
        const float h1 = (float)((i * 37 + 11) % 64) / 64.0f, h2 = (float)((i * 23 + 5) % 32) / 32.0f;
        const int slot = (k * (wide ? 3 : 11)) % n;       // Reihenfolge springt im Faecher hin und her, Abstaende bleiben gleichmaessig
        const float ang = 1.5707963f * ((float)slot + 0.25f + 0.5f * h1) / (float)n;
        s_cb[i] = (beam_t){
            .c = cosf(ang), .s = sinf(ang), .ic = 1.0f / cosf(ang), .is = 1.0f / sinf(ang),   // nie genau 0 oder 90 Grad
            .t0 = (CBEAM_T - 0.90f) * (float)k / (float)n + 0.05f * h2,
            .fly = CB_FLY * (0.85f + 0.35f * h2),
            .len = wide ? 640.0f : 240.0f + 260.0f * h1,
            .w = wide ? 44.0f + 22.0f * h2 : 11.0f + 13.0f * h2 * h2,
            .a = wide ? 1.0f : 0.72f + 0.28f * h1,
        };
        s_cb[i].kq = (CB_Q - 1) * 65536.0f / s_cb[i].len;
        s_cb[i].kp = CB_P * 65536.0f / s_cb[i].w;
    }
}

void cbeam_step(float t)
{
    s_cbt = t;
    float far = 0;
    for (int i = 0; i < CB_N; i++) {
        beam_t *b = &s_cb[i];
        const float p = (t - b->t0) / b->fly;
        b->head = p <= 0 ? -1.0f : CB_REACH * p * (0.55f + 0.45f * p);           // schiesst los und wird schneller
        if (b->head > far) far = b->head;
    }
    const int r = (int)far + 130;                        // so weit reicht das Licht von der Ecke aus
    gfx_invalidate(DISP_W - r, DISP_H - r, r, r);
}

// Schneidet [*lo, *hi] mit dem Bereich, in dem min <= v0 + dx / ik <= max gilt (ik > 0)
static inline void cb_span(float v0, float ik, float min, float max, float *lo, float *hi)
{
    const float a = (min - v0) * ik, b = (max - v0) * ik;
    if (a > *lo) *lo = a;
    if (b < *hi) *hi = b;
}

void cbeam_draw(void)
{
    static const uint8_t dither[4] = { 0, 4, 6, 2 };     // RGB565 hat wenig Stufen: Rasterung gegen sichtbare Stufen
    for (int y = 0; y < DISP_H; y++) {
        int x0, x1;
        uint16_t *row = gfx_row(y, &x0, &x1);
        if (!row) continue;
        const float dy = (float)(DISP_H - y);
        const uint8_t *di = dither + (y & 1) * 2;
        for (int i = 0; i < CB_N; i++) {
            const beam_t *b = &s_cb[i];
            if (b->head <= 0 || b->head - b->len > CB_REACH || dy > b->head * b->s + b->w) continue;
            // dx = Abstand vom rechten Rand: laengs = dx * c + dy * s, quer = dx * s - dy * c
            float lo = (float)(DISP_W - x1 + 1), hi = (float)(DISP_W - x0);
            cb_span(dy * b->s, b->ic, b->head - b->len + 1.0f, b->head - 0.5f, &lo, &hi);
            cb_span(-dy * b->c, b->is, -b->w + 0.5f, b->w - 0.5f, &lo, &hi);
            const int d0 = (int)ceilf(lo), d1 = (int)floorf(hi);
            if (d0 > d1) continue;
            const float kq = b->kq, kp = b->kp;
            int32_t q = (int32_t)((b->head - (float)d1 * b->c - dy * b->s) * kq), p = (int32_t)(((float)d1 * b->s - dy * b->c) * kp);
            const int32_t qi = (int32_t)(b->c * kq), pi = (int32_t)(-b->s * kp);
            const uint8_t *ap = s_cbp[i < CB_WIDE], *aq = s_cbq[i < CB_WIDE];
            const uint16_t *cp = s_cbc[i < CB_WIDE];
            const unsigned ba = (unsigned)(b->a * 256.0f);
            for (int x = DISP_W - d1, xe = DISP_W - d0; x <= xe; x++, q += qi, p += pi) {
                const unsigned iq = (unsigned)(q >> 16), ip = (unsigned)((p < 0 ? -p : p) >> 16);
                if (iq >= CB_Q || ip >= CB_P) continue;
                const unsigned a = ((unsigned)aq[iq] * ap[ip] * ba) >> 16;
                if (a > 5) row[x] = bl(row[x], cp[ip], a + di[x & 1] > 255 ? 255 : a + di[x & 1]);
            }
        }
    }
    for (int i = CB_WIDE; i < CB_N; i++) {               // Lichtpunkt an der Spitze der duennen Strahlen
        const beam_t *b = &s_cb[i];
        if (b->head < 30.0f || b->head > CB_REACH) continue;
        const float r = b->head - 6.0f, x = DISP_W - r * b->c, y = DISP_H - r * b->s, z = b->w * 2.0f;
        flare(x, y, z * 1.6f, z * 1.6f, s_cbcol, 0.8f * b->a);
        if (i % 3 == 0) star(x, y, z, b->a);
    }
    const float on = ease_out(phase(s_cbt, 0.0f, 0.18f)) * (1.0f - ease_io(phase(s_cbt, CBEAM_T - 0.75f, CBEAM_T - 0.15f)));
    if (on > 0.02f) {                                    // Quelle in der Ecke: flackert leicht, solange Strahlen kommen
        const float z = (105.0f + 14.0f * sinf(s_cbt * 31.0f)) * on;
        flare(DISP_W, DISP_H, z, z, s_cbcol, on);
        flare(DISP_W, DISP_H, z * 0.45f, z * 0.45f, C_WHITE, on);
    }
}
