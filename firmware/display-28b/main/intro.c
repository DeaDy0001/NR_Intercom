// Startanimation: Lichtstrich -> Audio-Welle mit Funkwellen -> Welle zieht sich zusammen, das NetRock-Symbol
// waechst heraus -> Schriftzug wird mit einem Lichtstreifen aufgedeckt -> "INTERCOM" -> Glanzlicht ->
// weiche Ueberblendung in die Oberflaeche.
//
// Alles wird pro Bild neu gezeichnet (Streifen fuer Streifen wie die Oberflaeche), zeitgesteuert: auf dem Geraet
// und in der PC-Vorschau laeuft sie gleich schnell, egal wie viele Bilder pro Sekunde das Display schafft.
#include <math.h>
#include <string.h>
#include "intro.h"
#include "gfx.h"
#include "fonts.h"
#include "logo_data.h"

// Farben von NetRock
#define C_NAVY  RGB(2, 58, 82)      // #023a52
#define C_BLUE  RGB(0, 169, 242)    // #00A9F2
#define C_GREEN RGB(0, 253, 131)    // #00fd83
#define C_WHITE RGB(255, 255, 255)

// Zeitplan in Sekunden
#define T_BG1     0.60f             // Hintergrund ist da
#define T_LINE0   0.15f             // Lichtstrich zuendet
#define T_LINE1   0.55f
#define T_WAVE1   1.45f             // Welle hat sich zusammengezogen
#define T_COLL0   1.15f             // Welle beginnt sich zusammenzuziehen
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
#define T_EXIT0   3.35f             // Ueberblenden in die Oberflaeche
#define T_EXIT1   3.90f

// Aufbau (Hochformat 480 x 640)
#define ICON_Y   130
#define TXT_GAP  36
#define TAG_GAP  30

static bool s_run;
static int64_t s_t0, s_last;
static float s_t;                                       // Zeit seit dem Start in Sekunden
static uint8_t s_fx[DISP_W], s_fy[DISP_H];              // Verlauf des Hintergrunds (getrennt in x und y)
static color_t s_lut[4][256];                           // Hintergrundfarbe je Helligkeit, 4 Stufen Rasterung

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
    // Navy bei voller Helligkeit. RGB565 hat nur 32/64 Stufen: Rasterung (2 x 2) gegen sichtbare Ringe
    static const float off[4] = { -0.375f, 0.125f, 0.375f, -0.125f };
    for (int d = 0; d < 4; d++) {
        for (int i = 0; i < 256; i++) {
            const float f = (float)i / 255.0f;
            const float r = 2.0f * f + off[d] * 8.0f, g = 58.0f * f + off[d] * 4.0f, b = 82.0f * f + off[d] * 8.0f;
            s_lut[d][i] = RGB((int)clampf(r + 4.0f, 0, 255), (int)clampf(g + 2.0f, 0, 255), (int)clampf(b + 4.0f, 0, 255));
        }
    }
}

void intro_start(int64_t now_us)
{
    make_tables();
    s_run = true;
    s_t0 = now_us;
    s_last = 0;
    s_t = 0;
    gfx_invalidate_all();
}

bool intro_running(void) { return s_run; }

void intro_skip(int64_t now_us)
{
    if (!s_run) return;
    const float t = (float)(now_us - s_t0) / 1e6f;
    if (t < T_EXIT0) s_t0 = now_us - (int64_t)(T_EXIT0 * 1e6f);   // gleich zum Ueberblenden
}

bool intro_step(int64_t now_us)
{
    if (!s_run) return false;
    if (s_last && now_us - s_last < 33000) return false;          // hoechstens ca. 30 Bilder/s
    s_last = now_us;
    s_t = (float)(now_us - s_t0) / 1e6f;
    if (s_t >= T_EXIT1) {
        s_run = false;
        gfx_invalidate_all();
        return false;
    }
    if (s_t < T_BG1 + 0.05f || s_t >= T_EXIT0) gfx_invalidate_all();
    else gfx_invalidate(0, 40, DISP_W, 480);                       // Welle, Funkwellen, Logo
    return true;
}

// ---------------------------------------------------------------- Zeichnen
// Hintergrund: Navy-Licht in der Mitte. inten = Helligkeit 0..255, over = Deckkraft ueber der Oberflaeche
static void draw_bg(int inten, int over)
{
    for (int y = 0; y < DISP_H; y++) {
        int x0, x1;
        uint16_t *row = gfx_row(y, &x0, &x1);
        if (!row) continue;
        const int fy = (s_fy[y] * inten) >> 8, yd = (y & 1) * 2;
        const color_t *l0 = s_lut[yd], *l1 = s_lut[yd + 1];
        if (over >= 255) {
            for (int x = x0; x < x1; x++) row[x] = ((x & 1) ? l1 : l0)[(s_fx[x] * fy) >> 8];
        } else {
            for (int x = x0; x < x1; x++) row[x] = gfx_blend(row[x], ((x & 1) ? l1 : l0)[(s_fx[x] * fy) >> 8], (unsigned)over);
        }
    }
}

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
        for (int xx = x0; xx < x1; xx++) {
            const int a = (mp[xx] * alpha) >> 8;
            if (a <= 0) continue;
            color_t col = c;
            if (shine >= 0) {
                const int d = xx + yy / 2 - shine;
                const int ad = d < 0 ? -d : d;
                if (ad < 26) col = gfx_blend(c, C_WHITE, (unsigned)((26 - ad) * 230 / 26));
            }
            row[xx] = gfx_blend(row[xx], col, (unsigned)a);
        }
    }
}

// Hintergrundfarbe bei (x, y): fuer Farben, die "in den Hintergrund" ausblenden
static color_t bg_at(int x, int y) { return s_lut[0][(s_fx[x] * s_fy[y]) >> 8]; }

static float voice(float u, float t)                    // Wellenform, die wie eine Stimme aussieht
{
    const float tau = 6.2831853f;
    return 0.55f * sinf(tau * (3.1f * u - 2.3f * t)) + 0.30f * sinf(tau * (7.3f * u + 3.7f * t)) +
           0.15f * sinf(tau * (13.0f * u - 5.1f * t));
}

static void draw_wave(float t)
{
    if (t < T_LINE0 || t >= T_WAVE1) return;
    const int cy = icon_cy();
    const color_t bgc = bg_at(DISP_W / 2, cy);
    float span = 230.0f * ease_out(phase(t, T_LINE0, T_LINE1));           // halbe Breite
    float amp = 70.0f * ease_out(phase(t, T_LINE1, T_LINE1 + 0.3f));
    const float coll = ease_io(phase(t, T_COLL0, T_WAVE1));               // zusammenziehen
    span *= 1.0f - coll;
    amp *= 1.0f - coll;
    if (span < 1.0f) return;
    enum { N = 48 };
    float px = 0, py = 0;
    const color_t glow = mix(bgc, C_GREEN, 0.28f), mid = mix(bgc, C_GREEN, 0.6f);
    for (int pass = 0; pass < 3; pass++) {               // breiter Schein, mittlerer Schein, heller Kern
        const float th = pass == 0 ? 12.0f : pass == 1 ? 6.0f : 2.6f;
        const color_t c = pass == 0 ? glow : pass == 1 ? mid : C_GREEN;
        for (int i = 0; i <= N; i++) {
            const float u = (float)i / N;
            const float w = sinf(3.1415927f * u);                        // an den Enden flach
            const float x = DISP_W / 2.0f + (u * 2.0f - 1.0f) * span;
            const float y = (float)cy - amp * w * voice(u, t);
            if (i) gfx_line(px, py, x, y, th, c);
            px = x;
            py = y;
        }
    }
    // Funken an den Enden, solange der Strich waechst
    if (t < T_LINE1 + 0.1f) {
        const float a = 1.0f - phase(t, T_LINE1 - 0.1f, T_LINE1 + 0.1f);
        const color_t c = mix(bgc, C_WHITE, a);
        gfx_circle((int)(DISP_W / 2.0f - span), cy, 4, c);
        gfx_circle((int)(DISP_W / 2.0f + span), cy, 4, c);
    }
}

static void draw_rings(float t)                          // Funkwellen von der Mitte nach aussen
{
    const int cy = icon_cy();
    static const float start[3] = { 0.60f, 0.85f, 1.10f };
    for (int k = 0; k < 3; k++) {
        const float p = phase(t, start[k], start[k] + 0.95f);
        if (p <= 0.0f || p >= 1.0f) continue;
        const float r = 20.0f + 210.0f * ease_out(p);
        const color_t c = mix(bg_at(DISP_W / 2, cy), C_BLUE, (1.0f - p) * 0.85f);
        gfx_arc(DISP_W / 2.0f, (float)cy, r, 2.5f, 0, 360, c);
    }
    // Blitz, wenn die Welle im Kasten verschwindet
    const float f = phase(t, T_WAVE1 - 0.08f, T_WAVE1 + 0.3f);
    if (f > 0.0f && f < 1.0f) {
        const float r = 10.0f + 150.0f * ease_out(f);
        gfx_arc(DISP_W / 2.0f, (float)cy, r, 4.0f * (1.0f - f) + 1.0f, 0, 360, mix(bg_at(DISP_W / 2, cy), C_WHITE, 1.0f - f));
    }
}

static void draw_logo(float t, int alpha, int dy)
{
    const int ix = icon_x(), iy = ICON_Y + dy, tx = txt_x();
    const int shine = t >= T_SHINE0 && t < T_SHINE1 ? (int)(-120.0f + 900.0f * ease_io(phase(t, T_SHINE0, T_SHINE1))) : -1;
    // Schein hinter dem Kasten: Aufleuchten, dann leise
    if (t >= T_BOX1 - 0.12f) {
        const float pulse = expf(-powf((t - 1.95f) / 0.28f, 2.0f));
        const float g = (0.30f + 0.70f * pulse) * phase(t, T_BOX1 - 0.12f, T_BOX1 + 0.05f);
        blit(&logo_box_glow, ix - LOGO_GLOW, iy - LOGO_GLOW, C_BLUE, (int)(g * 200.0f) * alpha / 255, DISP_W, -1);
    }
    // Kasten: waechst aus der Mitte (leicht ueber das Ziel hinaus), danach die echte Form aus dem Logo
    if (t >= T_BOX0 && t < T_BOX1 && alpha >= 255) {
        const float s = ease_back(phase(t, T_BOX0, T_BOX1));
        const int w = (int)(logo_box.w * s), h = (int)(logo_box.h * s);
        if (w > 2 && h > 2) gfx_rrect(DISP_W / 2 - w / 2, icon_cy() + dy - h / 2, w, h, (int)(19.0f * s) + 1, C_BLUE);
    } else if (t >= T_BOX1) {
        blit(&logo_box, ix, iy, C_BLUE, alpha, DISP_W, shine);
    }
    // Pause/Play: von links nach rechts aufgedeckt
    if (t >= T_SYM0) {
        const int wipe = ix + (int)(logo_sym.w * ease_out(phase(t, T_SYM0, T_SYM1)));
        blit(&logo_sym, ix, iy, C_WHITE, alpha, wipe, -1);
    }
    // Schein hinter dem Schriftzug (folgt dem Lichtstreifen)
    const int y1 = txt1_y() + dy, y2 = txt2_y() + dy;
    const float tp = ease_io(phase(t, T_TXT0, T_TXT1));
    const int edge = tx + (int)((logo_txt1.w + 60) * tp) - 30;
    if (t >= T_TXT0) {
        const float pulse = expf(-powf((t - 2.35f) / 0.3f, 2.0f));
        blit(&logo_txt_glow, tx - LOGO_GLOW, y1 - LOGO_GLOW, C_BLUE, (int)((0.18f + 0.5f * pulse) * 255.0f) * alpha / 255,
             tp < 1.0f ? edge + 8 : DISP_W, -1);
    }
    // NETROCK: Lichtstreifen deckt auf, an seiner Kante leuchtet es weiss
    if (t >= T_TXT0) {
        const float p = tp;
        const int sh = p < 1.0f ? edge - y1 / 2 : shine;   // Kante = Glanzstreifen, der mitlaeuft
        blit(&logo_txt1, tx, y1, C_WHITE, alpha, edge + 8, sh);
        if (p > 0.0f && p < 1.0f) {                          // Lichtsaeule an der Kante
            const color_t c = mix(bg_at(DISP_W / 2, y1), C_WHITE, 0.9f);
            gfx_line((float)edge + 8, (float)y1 - 14, (float)edge + 8, (float)(y1 + logo_txt1.h + 14), 2.0f, c);
        }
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
    // feine Linie darunter, waechst aus der Mitte
    const float lp = ease_out(phase(t, T_TAG0 + 0.25f, T_TAG0 + 0.7f)) * (1.0f - out);
    if (lp > 0.0f) {
        const int lw = (int)((float)w * 0.5f * lp);
        gfx_line((float)(DISP_W / 2 - lw), (float)(y + f->line_h + 8), (float)(DISP_W / 2 + lw), (float)(y + f->line_h + 8), 2.0f,
                 mix(bgc, C_GREEN, 0.7f * lp));
    }
}

void intro_draw(void (*ui_draw)(void))
{
    const float t = s_t;
    const float ex = ease_io(phase(t, T_EXIT0, T_EXIT1));
    int over = 255;
    if (ex > 0.0f) {
        ui_draw();                                       // Oberflaeche darunter, Intro blendet darueber aus
        over = (int)(255.0f * (1.0f - ex));
        if (over <= 0) return;
    }
    const int inten = (int)(255.0f * ease_out(phase(t, 0.0f, T_BG1)));
    draw_bg(inten, over);
    if (ex <= 0.0f) {
        draw_rings(t);
        draw_wave(t);
        draw_tag(t);
    }
    const float lx = phase(t, T_EXIT0, T_EXIT0 + 0.6f * (T_EXIT1 - T_EXIT0));   // Logo geht schneller als der Hintergrund
    draw_logo(t, (int)(255.0f * (1.0f - ease_io(lx))), -(int)(40.0f * ex));
}
