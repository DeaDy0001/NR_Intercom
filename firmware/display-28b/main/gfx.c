#include <string.h>
#include <math.h>
#include "gfx.h"

#define BAND_H    64
#define MAX_DIRTY 6

static uint16_t s_band[DISP_W * BAND_H];
static int s_by;                         // oberste Zeile des Streifens
static int s_bx0, s_by0, s_bx1, s_by1;   // Streifen (x1/y1 exklusiv)
static int s_cx0, s_cy0, s_cx1, s_cy1;   // wirksame Begrenzung
static rect_t s_dirty[MAX_DIRTY];
static int s_ndirty;

#define PX(x, y) (s_band + ((y) - s_by) * DISP_W + (x))

// ---------------------------------------------------------------- geaenderte Bereiche
static bool touches(const rect_t *a, const rect_t *b)
{
    return a->x <= b->x + b->w && b->x <= a->x + a->w && a->y <= b->y + b->h && b->y <= a->y + a->h;
}

static void join(rect_t *a, const rect_t *b)
{
    int x0 = a->x < b->x ? a->x : b->x, y0 = a->y < b->y ? a->y : b->y;
    int x1 = a->x + a->w > b->x + b->w ? a->x + a->w : b->x + b->w;
    int y1 = a->y + a->h > b->y + b->h ? a->y + a->h : b->y + b->h;
    a->x = x0; a->y = y0; a->w = x1 - x0; a->h = y1 - y0;
}

void gfx_invalidate(int x, int y, int w, int h)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > DISP_W) w = DISP_W - x;
    if (y + h > DISP_H) h = DISP_H - y;
    if (w <= 0 || h <= 0) return;
    rect_t r = { x, y, w, h };
    for (bool again = true; again;) {                   // mit allem verschmelzen, was sich beruehrt
        again = false;
        for (int i = 0; i < s_ndirty; i++) {
            if (touches(&s_dirty[i], &r)) {
                join(&r, &s_dirty[i]);
                s_dirty[i] = s_dirty[--s_ndirty];
                again = true;
                break;
            }
        }
    }
    if (s_ndirty == MAX_DIRTY) {                        // Liste voll: alles zu einem Bereich
        for (int i = 0; i < s_ndirty; i++) join(&r, &s_dirty[i]);
        s_ndirty = 0;
    }
    s_dirty[s_ndirty++] = r;
}

void gfx_invalidate_all(void)
{
    s_ndirty = 1;
    s_dirty[0] = (rect_t){ 0, 0, DISP_W, DISP_H };
}

bool gfx_dirty(void)
{
    return s_ndirty > 0;
}

void gfx_clip_none(void)
{
    s_cx0 = s_bx0; s_cy0 = s_by0; s_cx1 = s_bx1; s_cy1 = s_by1;
}

void gfx_clip(int x, int y, int w, int h)
{
    s_cx0 = x > s_bx0 ? x : s_bx0;
    s_cy0 = y > s_by0 ? y : s_by0;
    s_cx1 = x + w < s_bx1 ? x + w : s_bx1;
    s_cy1 = y + h < s_by1 ? y + h : s_by1;
}

bool gfx_visible(int x, int y, int w, int h)
{
    return x < s_cx1 && x + w > s_cx0 && y < s_cy1 && y + h > s_cy0;
}

void gfx_render(void (*draw)(void))
{
    rect_t list[MAX_DIRTY];
    int n = s_ndirty;
    memcpy(list, s_dirty, sizeof(list));
    s_ndirty = 0;
    for (int i = 0; i < n; i++) {
        const rect_t r = list[i];
        for (int y = r.y; y < r.y + r.h; y += BAND_H) {
            int h = r.y + r.h - y;
            if (h > BAND_H) h = BAND_H;
            s_by = y;
            s_bx0 = r.x; s_by0 = y; s_bx1 = r.x + r.w; s_by1 = y + h;
            gfx_clip_none();
            draw();
            display_blit(s_band + r.x, DISP_W, r.x, y, r.w, h);
        }
    }
    s_bx0 = s_by0 = s_bx1 = s_by1 = 0;
    gfx_clip_none();
    if (n) display_present();
}

// ---------------------------------------------------------------- Grundfunktionen
static inline uint16_t blend(uint16_t bg, uint16_t fg, unsigned a /*0..255*/)
{
    const unsigned a5 = (a + 4) >> 3;                   // 0..32
    if (a5 == 0) return bg;
    if (a5 >= 32) return fg;
    const uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81F;
    const uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81F;
    const uint32_t r = (b + (((f - b) * a5) >> 5)) & 0x07E0F81F;
    return (uint16_t)(r | (r >> 16));
}

static inline void span(int x0, int x1, int y, color_t c)   // x1 exklusiv, y schon geprueft
{
    if (x0 < s_cx0) x0 = s_cx0;
    if (x1 > s_cx1) x1 = s_cx1;
    uint16_t *p = PX(x0, y);
    for (int n = x1 - x0; n > 0; n--) *p++ = c;
}

static inline void dot(int x, int y, color_t c, float cov)  // y schon geprueft
{
    if (x < s_cx0 || x >= s_cx1 || cov <= 0.0f) return;
    uint16_t *p = PX(x, y);
    *p = cov >= 1.0f ? c : blend(*p, c, (unsigned)(cov * 255.0f));
}

void gfx_fill_rect(int x, int y, int w, int h, color_t c)
{
    int y0 = y > s_cy0 ? y : s_cy0, y1 = y + h < s_cy1 ? y + h : s_cy1;
    if (x >= s_cx1 || x + w <= s_cx0) return;
    for (int yy = y0; yy < y1; yy++) span(x, x + w, yy, c);
}

color_t gfx_blend(color_t bg, color_t fg, unsigned alpha) { return blend(bg, fg, alpha); }

uint16_t *gfx_row(int y, int *x0, int *x1)
{
    if (y < s_cy0 || y >= s_cy1 || s_cx0 >= s_cx1) return NULL;
    *x0 = s_cx0;
    *x1 = s_cx1;
    return s_band + (y - s_by) * DISP_W;
}

void gfx_fill_rect_a(int x, int y, int w, int h, color_t c, int alpha)
{
    int x0 = x > s_cx0 ? x : s_cx0, x1 = x + w < s_cx1 ? x + w : s_cx1;
    int y0 = y > s_cy0 ? y : s_cy0, y1 = y + h < s_cy1 ? y + h : s_cy1;
    for (int yy = y0; yy < y1; yy++) {
        uint16_t *p = PX(x0, yy);
        for (int xx = x0; xx < x1; xx++, p++) *p = blend(*p, c, (unsigned)alpha);
    }
}

void gfx_rrect_tb(int x, int y, int w, int h, int r, color_t c, bool top, bool bottom)
{
    if (w <= 0 || h <= 0 || !gfx_visible(x, y, w, h)) return;
    if (r * 2 > h && top && bottom) r = h / 2;
    if (r > h) r = h;
    if (r * 2 > w) r = w / 2;
    int y0 = y > s_cy0 ? y : s_cy0, y1 = y + h < s_cy1 ? y + h : s_cy1;
    for (int yy = y0; yy < y1; yy++) {
        float dy = 0;
        if (top && yy < y + r) dy = (float)(y + r) - ((float)yy + 0.5f);
        else if (bottom && yy >= y + h - r) dy = ((float)yy + 0.5f) - (float)(y + h - r);
        if (dy <= 0) { span(x, x + w, yy, c); continue; }
        int i = 0;
        for (; i < r; i++) {                            // von aussen nach innen, bis die Zeile voll gedeckt ist
            const float dx = (float)r - ((float)i + 0.5f);
            const float cov = (float)r + 0.5f - sqrtf(dx * dx + dy * dy);
            if (cov >= 1.0f) break;
            if (cov > 0.0f) { dot(x + i, yy, c, cov); dot(x + w - 1 - i, yy, c, cov); }
        }
        span(x + i, x + w - i, yy, c);
    }
}

void gfx_rrect(int x, int y, int w, int h, int r, color_t c)
{
    gfx_rrect_tb(x, y, w, h, r, c, true, true);
}

void gfx_rrect_frame(int x, int y, int w, int h, int r, int t, color_t border, color_t fill)
{
    gfx_rrect(x, y, w, h, r, border);
    gfx_rrect(x + t, y + t, w - 2 * t, h - 2 * t, r - t > 0 ? r - t : 0, fill);
}

void gfx_circle(int cx, int cy, int r, color_t c)
{
    gfx_rrect(cx - r, cy - r, 2 * r, 2 * r, r, c);
}

void gfx_arc(float cx, float cy, float r, float t, float a0, float a1, color_t c)
{
    const float ro = r + t * 0.5f + 1.0f, ri = r - t * 0.5f - 1.0f;
    int x0 = (int)floorf(cx - ro), x1 = (int)ceilf(cx + ro), y0 = (int)floorf(cy - ro), y1 = (int)ceilf(cy + ro);
    if (!gfx_visible(x0, y0, x1 - x0, y1 - y0)) return;
    if (x0 < s_cx0) x0 = s_cx0;
    if (x1 > s_cx1) x1 = s_cx1;
    if (y0 < s_cy0) y0 = s_cy0;
    if (y1 > s_cy1) y1 = s_cy1;
    const bool full = a1 - a0 >= 360.0f;
    for (int yy = y0; yy < y1; yy++) {
        const float dy = (float)yy + 0.5f - cy;
        if (dy * dy > ro * ro) continue;
        // je Zeile liegt der Ring in hoechstens zwei kurzen Stuecken: nur diese pruefen (grosse Ringe: 100x schneller)
        const float xo = sqrtf(ro * ro - dy * dy), xi = ri > 0 && dy * dy < ri * ri ? sqrtf(ri * ri - dy * dy) : -1.0f;
        int sx[2][2] = { { (int)floorf(cx - xo), (int)ceilf(cx + xo) }, { 0, 0 } };
        int ns = 1;
        if (xi > 1.0f) {
            sx[0][1] = (int)ceilf(cx - xi + 1.0f);
            sx[1][0] = (int)floorf(cx + xi - 1.0f);
            sx[1][1] = (int)ceilf(cx + xo);
            ns = 2;
        }
        for (int s = 0; s < ns; s++)
        for (int xx = sx[s][0] < x0 ? x0 : sx[s][0]; xx < (sx[s][1] > x1 ? x1 : sx[s][1]); xx++) {
            const float dx = (float)xx + 0.5f - cx, d2 = dx * dx + dy * dy;
            if (d2 > ro * ro || (ri > 0 && d2 < ri * ri)) continue;
            float cov = t * 0.5f + 0.5f - fabsf(sqrtf(d2) - r);
            if (cov <= 0) continue;
            if (!full) {
                float a = atan2f(dy, dx) * 57.29578f;
                while (a < a0) a += 360.0f;
                while (a >= a0 + 360.0f) a -= 360.0f;
                if (a > a1) continue;
            }
            uint16_t *p = PX(xx, yy);
            *p = cov >= 1.0f ? c : blend(*p, c, (unsigned)(cov * 255.0f));
        }
    }
}

void gfx_line(float ax, float ay, float bx, float by, float t, color_t c)
{
    const float h = t * 0.5f + 1.0f;
    int x0 = (int)floorf((ax < bx ? ax : bx) - h), x1 = (int)ceilf((ax > bx ? ax : bx) + h);
    int y0 = (int)floorf((ay < by ? ay : by) - h), y1 = (int)ceilf((ay > by ? ay : by) + h);
    if (!gfx_visible(x0, y0, x1 - x0, y1 - y0)) return;
    if (x0 < s_cx0) x0 = s_cx0;
    if (x1 > s_cx1) x1 = s_cx1;
    if (y0 < s_cy0) y0 = s_cy0;
    if (y1 > s_cy1) y1 = s_cy1;
    const float vx = bx - ax, vy = by - ay, len2 = vx * vx + vy * vy;
    for (int yy = y0; yy < y1; yy++) {
        for (int xx = x0; xx < x1; xx++) {
            const float px = (float)xx + 0.5f - ax, py = (float)yy + 0.5f - ay;
            float u = len2 > 0 ? (px * vx + py * vy) / len2 : 0;
            if (u < 0) u = 0;
            if (u > 1) u = 1;
            const float ex = px - u * vx, ey = py - u * vy;
            const float cov = t * 0.5f + 0.5f - sqrtf(ex * ex + ey * ey);
            if (cov <= 0) continue;
            uint16_t *p = PX(xx, yy);
            *p = cov >= 1.0f ? c : blend(*p, c, (unsigned)(cov * 255.0f));
        }
    }
}

// ---------------------------------------------------------------- Text
static uint32_t utf8_next(const char **s)
{
    const uint8_t *p = (const uint8_t *)*s;
    uint32_t cp;
    if (p[0] < 0x80) { cp = p[0]; *s += 1; }
    else if ((p[0] & 0xE0) == 0xC0 && p[1]) { cp = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F); *s += 2; }
    else if ((p[0] & 0xF0) == 0xE0 && p[1] && p[2]) {
        cp = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F); *s += 3;
    } else { cp = '?'; *s += 1; }
    return cp;
}

static const glyph_t *find_glyph(const font_t *f, uint32_t cp)
{
    if (cp >= 32 && cp < 127) return &f->glyphs[cp - 32];   // ASCII liegt am Anfang
    for (int i = 95; i < f->count; i++) {
        if (f->glyphs[i].cp == cp) return &f->glyphs[i];
    }
    return &f->glyphs['?' - 32];
}

int gfx_text_width(const font_t *f, const char *s)
{
    int w = 0;
    while (*s) w += find_glyph(f, utf8_next(&s))->adv;
    return w;
}

int gfx_text(const font_t *f, int x, int y, const char *s, color_t c)
{
    const int x_start = x;
    const bool rows = y < s_cy1 && y + f->line_h + 4 > s_cy0;   // liegt die Zeile im Streifen?
    while (*s) {
        const glyph_t *g = find_glyph(f, utf8_next(&s));
        if (rows && x + g->x0 < s_cx1 && x + g->x0 + g->w > s_cx0) {
            const uint8_t *bm = f->bitmap + g->offset;
            const int row_bytes = (g->w + 1) / 2;
            for (int r = 0; r < g->h; r++) {
                const int py = y + g->y0 + r;
                if (py < s_cy0 || py >= s_cy1) continue;
                for (int col = 0; col < g->w; col++) {
                    const int px = x + g->x0 + col;
                    if (px < s_cx0 || px >= s_cx1) continue;
                    const uint8_t byte = bm[r * row_bytes + col / 2];
                    const int a = (col & 1) ? (byte & 0x0F) : (byte >> 4);
                    if (a) {
                        uint16_t *p = PX(px, py);
                        *p = a == 15 ? c : blend(*p, c, (unsigned)a * 17);
                    }
                }
            }
        }
        x += g->adv;
    }
    return x - x_start;
}

void gfx_text_box(const font_t *f, int x, int y, int w, align_t a, const char *s, color_t c)
{
    if (y >= s_cy1 || y + f->line_h + 4 <= s_cy0) return;
    const int tw = gfx_text_width(f, s);
    int ox = x;
    if (a == ALIGN_CENTER) ox = x + (w - tw) / 2;
    else if (a == ALIGN_RIGHT) ox = x + w - tw;
    gfx_text(f, ox, y, s, c);
}

void gfx_text_fit(const font_t *f, int x, int y, int w, align_t a, const char *s, color_t c)
{
    if (y >= s_cy1 || y + f->line_h + 4 <= s_cy0) return;
    if (gfx_text_width(f, s) <= w) { gfx_text_box(f, x, y, w, a, s, c); return; }
    char buf[96];
    const int ell = gfx_text_width(f, "…");
    int used = 0;
    size_t n = 0;
    const char *p = s;
    while (*p) {
        const char *q = p;
        const int adv = find_glyph(f, utf8_next(&q))->adv;
        if (used + adv + ell > w || n + (size_t)(q - p) + 4 >= sizeof(buf)) break;
        memcpy(buf + n, p, (size_t)(q - p));
        n += (size_t)(q - p);
        used += adv;
        p = q;
    }
    while (n > 0 && buf[n - 1] == ' ') n--;
    memcpy(buf + n, "…", 4);                             // 3 Byte + Ende
    gfx_text_box(f, x, y, w, a, buf, c);
}
