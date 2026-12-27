#include <string.h>
#include "roam.h"

// Reihenfolge = Bits der Maske. EU-Kanaele 5 GHz, dann 2,4 GHz
static const uint8_t CH[ROAM_NCH] = { 36, 40, 44, 48, 52, 56, 60, 64, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140,
                                      1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13 };
#define N5 19
#define MASK5 ((1u << N5) - 1)

#define NCAND       8
#define CAND_AGE    6000           // so lange gilt eine Messung
#define MIN_STAY    3000           // so lange mindestens beim neuen AP bleiben
#define BACK_TIME   15000          // so lange braucht der Weg zurueck zum alten AP 4 dB mehr Vorteil (kein Hin und Her)
#define SLOW_MAX    5              // laengste Pause: 250 ms * 32 = 8 s bzw. 22 s
#define ALONE       20000          // nur ein AP im Netz: nur noch selten nachsehen
#define MISS_MAX    40             // so oft nichts gehoert: der Kanal gehoert nicht mehr zum Netz

static roam_cand_t s_c[NCAND];
static uint32_t s_known, s_allowed;
static uint8_t  s_miss[ROAM_NCH];
static uint8_t  s_bssid[6], s_prev[6], s_ch;
static bool     s_have_prev, s_hit;
static float    s_avg;
static bool     s_avg_ok;
static int      s_pos_k, s_pos_u;  // Position in der Runde: bekannte / unbekannte Kanaele
static int      s_pass;            // schon abgehoerte bekannte Kanaele dieser Runde
static int      s_turn;            // jeder vierte Versuch gilt einem unbekannten Kanal
static int      s_slow;            // Runden ohne Erfolg: Pausen verdoppeln
static float    s_slow_avg;        // Signal, bei dem gebremst wurde
static uint32_t s_swept;           // Kanaele, die seit dem Verbinden schon abgehoert wurden
static int64_t  s_t_conn, s_t_scan;
static struct { uint8_t b[6]; int64_t until; int n; } s_ban[3];
static uint8_t  s_confirm;         // diesen Kanal gleich noch einmal messen

static int idx(uint8_t ch)
{
    for (int i = 0; i < ROAM_NCH; i++) if (CH[i] == ch) return i;
    return -1;
}

uint8_t roam_channel(int i) { return i >= 0 && i < ROAM_NCH ? CH[i] : 0; }
bool    roam_is_dfs(uint8_t ch) { return ch >= 52 && ch <= 144; }
uint32_t roam_known(void) { return s_known; }
int     roam_level(void) { return s_avg_ok ? (int)(s_avg - 0.5f) : 0; }

void roam_reset(uint32_t known, bool g2, bool g5)
{
    s_allowed = (g5 ? MASK5 : 0) | (g2 ? ~MASK5 : 0);
    s_known = known & s_allowed;
    memset(s_c, 0, sizeof(s_c));
    memset(s_miss, 0, sizeof(s_miss));
    memset(s_ban, 0, sizeof(s_ban));
    memset(s_bssid, 0, sizeof(s_bssid));
    s_have_prev = s_avg_ok = false;
    s_swept = 0;
    s_ch = s_confirm = 0;
}

void roam_learn(uint8_t ch)
{
    const int i = idx(ch);
    if (i < 0 || !(s_allowed & (1u << i))) return;
    s_known |= 1u << i;
    s_miss[i] = 0;
}

void roam_connected(const uint8_t bssid[6], uint8_t ch, int64_t now)
{
    if (memcmp(s_bssid, bssid, 6)) {
        memcpy(s_prev, s_bssid, 6);
        s_have_prev = s_ch != 0;
        memcpy(s_bssid, bssid, 6);
    }
    s_ch = ch;
    s_t_conn = s_t_scan = now;
    s_avg_ok = false;
    s_slow = s_pass = 0;
    s_confirm = 0;
    s_swept = 0;
    roam_forget(bssid);
    for (int i = 0; i < 3; i++) if (!memcmp(s_ban[i].b, bssid, 6)) memset(&s_ban[i], 0, sizeof(s_ban[i]));
    roam_learn(ch);
}

void roam_rssi(int rssi)
{
    if (rssi >= 0 || rssi < -110) return;
    if (!s_avg_ok) { s_avg = rssi; s_avg_ok = true; }
    // nach unten schneller als nach oben: wer sich vom AP wegdreht, verliert in einem Schritt 10 bis 15 dB
    else s_avg += (rssi - s_avg) * (rssi < s_avg ? 0.45f : 0.25f);
    if (s_slow && (s_avg < s_slow_avg - 6 || s_avg > ROAM_LOOK + 4)) { s_slow = 0; s_pass = 0; }
}

// Dieser AP hat uns nicht angenommen: 20 s, dann 40 s, ... hoechstens 5 min in Ruhe lassen
void roam_ban(const uint8_t bssid[6], int64_t now)
{
    int k = 0;
    for (int i = 0; i < 3; i++) {
        if (!memcmp(s_ban[i].b, bssid, 6)) { k = i; break; }
        if (s_ban[i].until < s_ban[k].until) k = i;
    }
    if (memcmp(s_ban[k].b, bssid, 6)) { memcpy(s_ban[k].b, bssid, 6); s_ban[k].n = 0; }
    int64_t d = 20000LL << (s_ban[k].n < 4 ? s_ban[k].n : 4);
    if (d > 300000) d = 300000;
    s_ban[k].n++;
    s_ban[k].until = now + d;
    roam_forget(bssid);
}

bool roam_banned(const uint8_t bssid[6], int64_t now)
{
    for (int i = 0; i < 3; i++) if (s_ban[i].until > now && !memcmp(s_ban[i].b, bssid, 6)) return true;
    return false;
}

static roam_cand_t *find(const uint8_t bssid[6])
{
    for (int i = 0; i < NCAND; i++) if (s_c[i].t && !memcmp(s_c[i].bssid, bssid, 6)) return &s_c[i];
    return NULL;
}

void roam_forget(const uint8_t bssid[6])
{
    roam_cand_t *c = find(bssid);
    if (c) memset(c, 0, sizeof(*c));
}

void roam_seen(const uint8_t bssid[6], uint8_t ch, int rssi, int64_t now)
{
    roam_learn(ch);
    s_hit = true;
    if (!memcmp(bssid, s_bssid, 6) || roam_banned(bssid, now)) return;
    roam_cand_t *c = find(bssid);
    if (!c) {
        c = &s_c[0];                                       // freier oder aeltester Platz
        for (int i = 1; i < NCAND; i++) if (s_c[i].t < c->t) c = &s_c[i];
        memset(c, 0, sizeof(*c));
        memcpy(c->bssid, bssid, 6);
    }
    if (c->n && now - c->t <= CAND_AGE) {
        c->rssi = (int8_t)((c->rssi + rssi) / 2);
        if (c->n < 255) c->n++;
    } else {
        c->rssi = (int8_t)rssi;
        c->n = 1;
    }
    c->ch = ch;
    c->t = now ? now : 1;
}

// So viel besser muss dieser AP sein
static int need(const roam_cand_t *c, int64_t now)
{
    int d = s_avg < ROAM_BAD ? ROAM_DIFF_BAD : ROAM_DIFF;
    if (s_have_prev && !memcmp(c->bssid, s_prev, 6) && now - s_t_conn < BACK_TIME) d += 4;
    if (c->ch <= 14 && s_ch > 14) d += 8;                  // 2,4 GHz nur, wenn es wirklich viel bringt
    return d;
}

static bool better(const roam_cand_t *c, int64_t now)
{
    return c->t && now - c->t <= CAND_AGE && c->rssi >= s_avg + need(c, now);
}

void roam_scan_done(uint8_t ch, int64_t now)
{
    const int i = idx(ch);
    s_t_scan = now;
    s_confirm = 0;
    if (i >= 0) {
        s_swept |= 1u << i;
        if (s_hit) s_miss[i] = 0;
        else if ((s_known & (1u << i)) && ch != s_ch && ++s_miss[i] >= MISS_MAX) { s_known &= ~(1u << i); s_miss[i] = 0; }
    }
    s_hit = false;
    // Ein guter Kandidat mit nur einer Messung: gleich noch einmal hinhoeren
    for (int k = 0; k < NCAND; k++) {
        if (s_c[k].n == 1 && s_c[k].ch == ch && better(&s_c[k], now)) s_confirm = ch;
    }
}

static uint8_t next_in(uint32_t mask, int *pos)
{
    if (!mask) return 0;
    for (int k = 0; k < ROAM_NCH; k++) {
        *pos = (*pos + 1) % ROAM_NCH;
        if (mask & (1u << *pos)) return CH[*pos];
    }
    return 0;
}

static int count(uint32_t m) { int n = 0; while (m) { m &= m - 1; n++; } return n; }

uint8_t roam_next_channel(int64_t now, bool quiet)
{
    if (!s_ch || !s_avg_ok || now - s_t_conn < 1000) return 0;
    const int64_t since = now - s_t_scan;
    const uint32_t unknown = s_allowed & ~s_known;
    if (s_avg > ROAM_LOOK) {
        // Gutes Signal: nur in Sprechpausen die Umgebung kennenlernen, einmal rundum, danach selten
        if (!quiet) return 0;
        const uint32_t left = s_allowed & ~s_swept;
        if (left) return since >= 1500 ? next_in(left, &s_pos_u) : 0;
        if (s_avg < ROAM_LOOK + 8 && since >= 15000) { s_swept = 0; }
        return 0;
    }
    const bool bad = s_avg < ROAM_BAD;
    if (s_confirm) return since >= 150 ? s_confirm : 0;
    const int64_t gap = (int64_t)(bad ? 250 : 700) << s_slow;
    const int nk = count(s_known);
    if (since < gap) return 0;
    if (nk <= 1 && !(s_allowed & ~s_swept) && since < ALONE) return 0;   // alles abgehoert, es gibt nur diesen einen AP
    // Bekannte Kanaele der Reihe nach, dazwischen die unbekannten (oft, solange noch welche nie abgehoert wurden)
    s_turn++;
    const uint32_t fresh = unknown & ~s_swept;             // hier noch nie hingehoert, seit wir an diesem AP haengen
    if (fresh && s_turn % (nk <= 1 ? 4 : 2)) return next_in(fresh, &s_pos_u);
    if (++s_pass > (nk <= 1 ? 6 : nk + 2)) {               // eine Runde ohne Erfolg: seltener suchen, jedes Abhoeren kostet Ton
        s_pass = 1;
        if (s_slow < SLOW_MAX) s_slow++;
        s_slow_avg = s_avg;
    }
    if (unknown && (nk <= 1 ? s_turn % 4 : s_turn % 4 == 0)) return next_in(unknown, &s_pos_u);
    return next_in(s_known, &s_pos_k);
}

const roam_cand_t *roam_best(int64_t now, int max_age)
{
    const roam_cand_t *b = NULL;
    for (int i = 0; i < NCAND; i++) {
        const roam_cand_t *c = &s_c[i];
        if (!c->t || now - c->t > max_age || c->rssi < -85) continue;
        if (!b || c->rssi > b->rssi) b = c;
    }
    return b;
}

const roam_cand_t *roam_pick(int64_t now)
{
    if (!s_ch || !s_avg_ok || s_avg > ROAM_LOOK || now - s_t_conn < MIN_STAY) return NULL;
    const roam_cand_t *b = NULL;
    for (int i = 0; i < NCAND; i++) {
        const roam_cand_t *c = &s_c[i];
        if (!better(c, now)) continue;
        if (c->n < 2 && s_avg >= ROAM_BAD) continue;       // eine einzelne Messung kann ein Ausreisser sein
        if (!b || c->rssi > b->rssi) b = c;
    }
    return b;
}

const roam_cand_t *roam_list(int i)
{
    for (int k = 0; k < NCAND; k++) if (s_c[k].t && i-- == 0) return &s_c[k];
    return NULL;
}
