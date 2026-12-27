// PC-Vorschau der Touch-Oberflaeche: dieselbe ui.c / gfx.c / fonts.c wie auf dem Display,
// Bodypack (C5) und Touch werden hier nachgestellt. Schreibt Bilder (PPM) in den angegebenen Ordner.
//
//   sh sim/build.sh          -> baut und erzeugt sim/out/*.png
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gfx.h"
#include "ui.h"
#include "plat.h"
#include "link.h"
#include "ota.h"
#include "battery.h"

static uint16_t fb[DISP_W * DISP_H];
static int64_t now_us = 5000000;
static c5_state_t st;
static link_channel_t chs[LINK_MAX_CH];
static int nch;
static uint32_t gen;
static link_ap_t aps[LINK_MAX_AP];
static int naps;
static bool scanning, discovering;
static link_server_t srvs[LINK_MAX_SRV];
static int nsrv;
static int ota_pct = -1, bat_mv = 3920;
static link_member_t mems[LINK_MAX_MEM];
static int nmem = 0, sel = -1;
static bool mem_ok = true;
static link_in_t ins[LINK_MAX_IO];
static link_out_t outs[LINK_MAX_IO];
static int nin, nout;
static bool io_ok;
static char note[64];
static const char *outdir = ".";

// ---- Display
static long blit_px;                             // Statistik: wie viele Pixel pro Bild in den Bildspeicher gehen
void display_blit(const uint16_t *src, int stride, int x, int y, int w, int h)
{
    blit_px += (long)w * h;
    for (int r = 0; r < h; r++) memcpy(fb + (y + r) * DISP_W + x, src + r * stride, (size_t)w * 2);
}

void display_present(void) {}

static bool off_deaf;                            // C5 reagiert nicht aufs Ausschalten
static bool sim_intro;                           // Startanimation nur im Modus "intro"
static int sim_bl;
static void shot(const char *name)
{
    char p[256];
    snprintf(p, sizeof(p), "%s/%s.ppm", outdir, name);
    FILE *f = fopen(p, "wb");
    if (!f) { perror(p); exit(1); }
    fprintf(f, "P6\n%d %d\n255\n", DISP_W, DISP_H);
    const int bl = sim_intro ? (sim_bl > 80 ? 80 : sim_bl) : 80;    // 80 % = normale Helligkeit
    for (int i = 0; i < DISP_W * DISP_H; i++) {
        const uint16_t c = fb[i];
        const uint8_t px[3] = { (uint8_t)(((c >> 11) & 31) * 255 / 31 * bl / 80), (uint8_t)(((c >> 5) & 63) * 255 / 63 * bl / 80),
                                (uint8_t)((c & 31) * 255 / 31 * bl / 80) };
        fwrite(px, 1, 3, f);
    }
    fclose(f);
}

// ---- Plattform
int64_t plat_now_us(void) { return now_us; }
void plat_settings_load(ui_settings_t *s) { s->intro = sim_intro; }
void plat_settings_save(const ui_settings_t *s) { (void)s; }
// Hintergrundbeleuchtung (Startanimation: Bilder entsprechend dunkler)
void plat_backlight(int percent) { sim_bl = percent; }
void plat_flip(bool flip) { (void)flip; }
const char *plat_version(void) { return "28b-vorschau"; }
const char *plat_build(void) { return "PC-Vorschau"; }
void plat_info(plat_info_t *o)
{
    memset(o, 0, sizeof(*o));
    o->ram_int_kb = 212; o->ram_ps_kb = 6480; o->draw_ms = 24;
    snprintf(o->touch, sizeof(o->touch), "GT911 480x640");
    snprintf(o->reset, sizeof(o->reset), "Unterspannung"); o->restarts = 12;
    snprintf(o->keys, sizeof(o->keys), "1 direkt (GP4/GP0)");
}
bool battery_init(void) { return true; }
int battery_mv(void) { return bat_mv; }
static int bat_pct = 74;
int battery_percent(void) { return bat_mv < 2500 ? -1 : bat_pct; }
static int restarts;
void plat_restart(void) { restarts++; printf("  -> NEUSTART (einschalten)\n"); }
int ota_progress(void) { return ota_pct; }
const char *ota_message(void) { return "WLAN nicht erreichbar (S3 kann nur 2,4 GHz)"; }
void ota_clear_error(void) { ota_pct = -1; }
void ota_check_new_version(bool c5_online) { (void)c5_online; }
void ota_start(const char *u, const char *s, const char *p) { (void)u; (void)s; (void)p; }

// ---- Bodypack (C5) nachgestellt
esp_err_t link_init(void) { return ESP_OK; }
void link_get(c5_state_t *o) { *o = st; }
void link_set(const char *name, int v)
{
    printf("  %.2f s -> SET %s %d\n", (double)now_us / 1e6, name, v);
    if (!strcmp(name, "off") && v >= 2 && st.power && !off_deaf) st.power = v;
    if (!strcmp(name, "off") && v == 0) st.power = 1;
    if (!strcmp(name, "vol")) st.vol = v; else if (!strcmp(name, "pga")) st.pga = v; else if (!strcmp(name, "boost")) st.boost = v;
    else if (!strcmp(name, "latch")) st.latch = v; else if (!strcmp(name, "side")) st.side = v; else if (!strcmp(name, "gate")) st.gate = v;
    else if (!strcmp(name, "mic")) st.mic = v; else if (!strcmp(name, "rxgain")) st.rxgain = v; else if (!strcmp(name, "band")) st.band = v;
}
void link_talk(bool on) { printf("  -> TALK %d\n", on); st.talk = on; }
int link_get_channels(link_channel_t *o, int max, uint32_t *g)
{
    const int n = nch < max ? nch : max;
    memcpy(o, chs, (size_t)n * sizeof(*o));
    if (g) *g = gen;
    return n;
}
void link_channel(int i, const char *cmd, int v)
{
    printf("  -> CH %d %s %d\n", i, cmd, v);
    if (i < 0 || i >= nch) return;
    if (!strcmp(cmd, "join")) chs[i].joined = true;
    else if (!strcmp(cmd, "leave")) { chs[i].joined = false; chs[i].talk = false; }
    else if (!strcmp(cmd, "talk")) chs[i].talk = v;
    else if (!strcmp(cmd, "vol")) chs[i].volume = v;
    gen++;
}
void link_select(int idx) { printf("  -> CHSEL %d\n", idx); sel = idx; }
int link_get_members(link_member_t *o, int max, bool *ok)
{
    const int n = nmem < max ? nmem : max;
    if (n > 0) memcpy(o, mems, (size_t)n * sizeof(*o));
    if (ok) *ok = mem_ok;
    return n;
}
static void add_mem(const char *name, int flags)
{
    snprintf(mems[nmem].name, sizeof(mems[nmem].name), "%s", name);
    mems[nmem++].flags = (uint8_t)flags;
}
bool link_get_io(link_in_t *in, int *ni, link_out_t *out, int *no, uint32_t *g)
{
    memcpy(in, ins, sizeof(ins)); memcpy(out, outs, sizeof(outs));
    *ni = nin; *no = nout;
    if (g) *g = gen;
    return io_ok;
}
void link_io(const char *cmd, int i, int v)
{
    printf("  -> IO %s %d %d\n", cmd, i, v);
    if (!strcmp(cmd, "in")) ins[i].on = v; else if (!strcmp(cmd, "invol")) ins[i].vol = v;
    else if (!strcmp(cmd, "out")) outs[i].talk = v; else if (!strcmp(cmd, "outvol")) outs[i].vol = v;
}
bool link_take_note(char *o, size_t max)
{
    if (!note[0]) return false;
    snprintf(o, max, "%s", note);
    note[0] = 0;
    return true;
}
static void add_in(const char *name, bool on, int vol, int st)
{
    snprintf(ins[nin].name, sizeof(ins[nin].name), "%s", name);
    ins[nin].on = on; ins[nin].vol = vol; ins[nin++].st = st;
}
static void add_out(const char *name, int vol, const char *busy, int st)
{
    snprintf(outs[nout].name, sizeof(outs[nout].name), "%s", name);
    snprintf(outs[nout].busy, sizeof(outs[nout].busy), "%s", busy);
    outs[nout].vol = vol; outs[nout++].st = st;
}
void link_scan(void) { printf("  -> SCAN\n"); scanning = true; }
bool link_scan_busy(void) { return scanning; }
int link_get_scan(link_ap_t *o, int max) { const int n = naps < max ? naps : max; memcpy(o, aps, (size_t)n * sizeof(*o)); return scanning ? 0 : n; }
void link_wifi(const char *s, const char *p) { printf("  -> WIFI '%s' '%s'\n", s, p); }
void link_com(bool on, int port, const char *host, const char *pin)
{
    printf("  -> COM %d %d '%s' '%s'\n", on, port, host, pin);
    st.com_on = on; st.com_port = port;
    snprintf(st.com_host, sizeof(st.com_host), "%s", host);
    snprintf(st.com_pin, sizeof(st.com_pin), "%s", pin);
}
void link_discover(void) { printf("  -> DISC\n"); discovering = true; }
bool link_discover_busy(void) { return discovering; }
int link_get_servers(link_server_t *o, int max) { const int n = nsrv < max ? nsrv : max; memcpy(o, srvs, (size_t)n * sizeof(*o)); return discovering ? 0 : n; }

// ---- Bedienung nachstellen
// Direkt-Knoepfe und Personenliste wie am Server
static link_direct_t dirs[LINK_MAX_DIRECT];
static int ndir;
static bool dir_ok = true, users_full = true;
static uint32_t dir_gen;
static const link_user_t users[] = { { 8, "Anna" }, { 9, "Bernhard" }, { 10, "Christoph (Licht)" }, { 11, "Daniela" },
                                     { 12, "Emil" }, { 13, "Franziska Kamera 2" }, { 14, "Gregor" } };
static int nusers = -1;
bool link_get_direct(link_direct_t *o, int *n, uint32_t *g)
{
    memcpy(o, dirs, sizeof(dirs)); *n = ndir; if (g) *g = dir_gen; return dir_ok;
}
void link_direct_press(int id, bool down)
{
    printf("  -> DPRESS %d %d\n", id, down);
    for (int i = 0; i < ndir; i++) if (dirs[i].id == id) dirs[i].active = dirs[i].toggle ? !dirs[i].active : down;
    dir_gen++;
}
void link_direct_save(const link_direct_t *d)
{
    printf("  -> DSAVE id=%d key=%d toggle=%d reply=%d iso=%d duck=%d nt=%d name='%s'\n", d->id, d->key, d->toggle,
           d->reply, d->isolate, d->duck, d->nt, d->name);
    int i = 0;
    while (i < ndir && dirs[i].id != d->id) i++;
    if (d->key) for (int k = 0; k < ndir; k++) if (dirs[k].key == d->key) dirs[k].key = 0;
    if (i == ndir) { ndir++; dirs[i] = *d; dirs[i].id = 20 + i; } else dirs[i] = *d;
    dir_gen++;
    snprintf(note, sizeof(note), "Direkt-Knopf gespeichert");
}
void link_direct_delete(int id)
{
    printf("  -> DDEL %d\n", id);
    int n = 0;
    for (int i = 0; i < ndir; i++) if (dirs[i].id != id) dirs[n++] = dirs[i];
    ndir = n; dir_gen++;
}
static int err;                                     // Fehler der Bedientests
#define EXPECT(c) do { if (!(c)) { printf("FEHLER Zeile %d: %s\n", __LINE__, #c); err++; } } while (0)
static bool dkey_lag;
void link_direct_key(int id, int key)
{
    printf("  -> DKEY %d %d\n", id, key);
    if (dkey_lag) return;
    for (int i = 0; i < ndir; i++) if (key && dirs[i].key == key) dirs[i].key = 0;
    for (int i = 0; i < ndir; i++) if (dirs[i].id == id) dirs[i].key = key;
    dir_gen++;
    snprintf(note, sizeof(note), "Taste belegt");
}
// Kanaele auf den Tasten wie im C5
static link_key_t keys[LINK_MAX_KEYS];
static uint32_t key_gen;
static bool key_ok = true;
bool link_get_keys(link_key_t o[LINK_MAX_KEYS], uint32_t *g) { memcpy(o, keys, sizeof(keys)); if (g) *g = key_gen; return key_ok; }
void link_key_set(int key, const link_key_t *k)
{
    printf("  -> KEYCH %d %d", key, k->toggle);
    for (int i = 0; i < k->n; i++) printf(" %d", k->id[i]);
    printf("\n");
    keys[key - 1] = *k; key_gen++;
}
void link_key_color(int key, int color) { printf("  -> KEYCOL %d %d\n", key, color); keys[key - 1].color = color; key_gen++; }
void link_key_press(int key, bool down)
{
    printf("  -> KEYP %d %d\n", key, down);
    link_key_t *k = &keys[key - 1];
    if (!k->toggle) k->active = down; else if (down) k->active = !k->active;
    key_gen++;
}
static bool users_mute;
void link_users_request(void) { printf("  -> USERS\n"); if (!users_mute) nusers = 7; }
int link_get_users(link_user_t *o, int max, bool *ok)
{
    if (ok) *ok = true;
    if (nusers < 0) return -1;
    int n = nusers < max ? nusers : max;
    memcpy(o, users, sizeof(link_user_t) * (size_t)n);
    return n;
}
static void add_dir(int id, const char *name, int key, bool toggle, int nt, const int *t)
{
    link_direct_t *d = &dirs[ndir++];
    memset(d, 0, sizeof(*d));
    d->id = id; snprintf(d->name, sizeof(d->name), "%s", name); d->key = key; d->toggle = toggle;
    d->reply = users_full ? 1 : -1; d->isolate = users_full ? 1 : -1; d->duck = users_full ? 30 : -1;
    d->nt = users_full ? nt : -1;
    for (int i = 0; i < nt; i++) d->targets[i] = t[i];
}

// Anmeldung wie am Server: PIN 4711 ohne Passwort, PIN 1234 mit Passwort "geheim"
void link_login(const char *pin, const char *pw)
{
    printf("  -> LOGIN '%s' '%s'\n", pin, pw);
    snprintf(st.com_pin, sizeof(st.com_pin), "%s", pin);
    st.com_msg[0] = 0;
    if (!strcmp(pin, "4711") || (!strcmp(pin, "1234") && !strcmp(pw, "geheim"))) {
        st.com_state = COM_ST_ONLINE;
        snprintf(st.com_user, sizeof(st.com_user), "%s", !strcmp(pin, "4711") ? "Michael" : "Anna Berger");
        st.com_has_pw = !strcmp(pin, "1234"); st.com_uid = !strcmp(pin, "4711") ? 7 : 12;
    } else if (!strcmp(pin, "1234")) {
        st.com_state = COM_ST_PASSWORD;
        snprintf(st.com_msg, sizeof(st.com_msg), "%s", pw[0] ? "Passwort falsch" : "Passwort erforderlich");
    } else {
        st.com_state = COM_ST_PIN;
    }
}
void link_login_force(void)
{
    printf("  -> FORCE\n");
    st.com_state = COM_ST_ONLINE; st.com_msg[0] = 0;
}
void link_pair(bool on) { printf("  -> PAIR %d\n", on); st.com_state = on ? COM_ST_PAIR : COM_ST_NOWIFI; st.com_pair = PAIR_SEARCH; }
void link_logout(void)
{
    printf("  -> LOGOUT\n");
    st.com_pin[0] = 0; st.com_user[0] = 0; st.com_role[0] = 0; st.com_uid = -1; st.com_has_pw = -1;
    st.com_state = COM_ST_NOPIN; st.com_pin_set = false;
    snprintf(st.com_msg, sizeof(st.com_msg), "PIN am Display eingeben");
}
void link_profile(const char *f, const char *v)
{
    printf("  -> PROF %s '%s'\n", f, v);
    if (!strcmp(f, "name")) snprintf(st.com_user, sizeof(st.com_user), "%s", v);
    snprintf(note, sizeof(note), "Gespeichert");
}

static void run(int ms)
{
    for (int t = 0; t < ms; t += 10) { now_us += 10000; ui_step(); }
}

static void tp(touch_type_t t, int x, int y)
{
    const touch_ev_t e = { t, x, y };
    ui_touch(&e);
}

static void tap(int x, int y)
{
    tp(TP_DOWN, x, y); run(60); tp(TP_UP, x, y); run(160);
}

#define PROF_LOGOUT_Y 582
static void pin_tap(int k)                       // Ziffernblock der Anmeldung (wie in draw_login)
{
    const int kw = 132, kh = 74, gap = 10, x0 = (DISP_W - 3 * kw - 2 * gap) / 2;
    const int y0 = 52 + (DISP_H - 52 - 84) - 4 * kh - 3 * gap - 12;
    const int r = k == 0 || k >= 10 ? 3 : (k - 1) / 3, c = k == 0 ? 1 : k == 10 ? 0 : k == 11 ? 2 : (k - 1) % 3;
    tap(x0 + c * (kw + gap) + kw / 2, y0 + r * (kh + gap) + kh / 2);
}

#define PORT_Y 470
#define KEY2_Y (52 + 6 + 38 + 12 + 84 + 42)
#define KEY4_Y (52 + 6 + 38 + 12 + 3 * 84 + 22 + 42)      // Taste 3: Gruppe mit zwei Zeilen Namen
#define KDIR3_Y 416                                       // Taste belegen, nach unten gerollt: dritter Direkt-Knopf
#define DIR1_Y (52 + 6 + 38 + 12 + 4 * 84 + 22 + 12 + 10 + 38 + 12 + 14)   // oberer Rand, darunter liegt die Leiste
#define DE_USERS_Y (52 + 64 + 6 + 12 + 76 + 38)
#define USER3_Y (52 + 64 + 6 + 38 + 12 + 2 * 76 + 38)
static void drag(int x0, int y0, int x1, int y1)
{
    tp(TP_DOWN, x0, y0); run(20);
    for (int i = 1; i <= 12; i++) { tp(TP_MOVE, x0 + (x1 - x0) * i / 12, y0 + (y1 - y0) * i / 12); run(20); }
    run(200);
    tp(TP_UP, x1, y1); run(900);
}

static void add_ch(const char *name, bool joined, bool talk, int vol, int talkers)
{
    link_channel_t *c = &chs[nch++];
    snprintf(c->name, sizeof(c->name), "%s", name);
    c->id = nch + 2; c->joined = joined; c->talk = talk; c->volume = vol; c->talkers = talkers;
    c->count = nch * 5 % 13;                      // 5, 10, 2, 7 ... Teilnehmer
    gen++;
}

static void add_ap(const char *ssid, int rssi, int chn, bool sec)
{
    link_ap_t *a = &aps[naps++];
    snprintf(a->ssid, sizeof(a->ssid), "%s", ssid);
    a->rssi = rssi; a->channel = chn; a->secure = sec;
}

static void type(const char *s)                 // nur Kleinbuchstaben der ersten Ebene
{
    static const char *rows[3] = { "qwertzuiop", "asdfghjkl", "yxcvbnm" };
    for (; *s; s++) {
        for (int r = 0; r < 3; r++) {
            const char *p = strchr(rows[r], *s);
            if (!p) continue;
            const int n = (int)strlen(rows[r]), x0 = r == 2 ? 72 : (DISP_W - n * 48) / 2;
            tap(x0 + (int)(p - rows[r]) * 48 + 24, DISP_H - 4 * 68 - 4 + r * 68 + 34);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc > 1) outdir = argv[1];
    memset(&st, 0, sizeof(st));
    st.online = st.have_settings = true;
    st.upd = -1;
    st.mode = 3; st.mic = 1; st.pga = 12; st.boost = 2; st.vol = 65; st.side = 20; st.gate = -46; st.kbps = 48; st.frame = 10; st.jb = 40;
    st.rxgain = 6; st.codec_ok = true; st.wifi = true; st.rssi = -57; st.channel = 44; st.band_5g = true;
    st.jack_db = -23; st.board_db = -60; st.peak_db = -11; st.out_db = -19; st.gate_gain_db = 0; st.lines = 18234;
    snprintf(st.ip, sizeof(st.ip), "192.168.10.57");
    snprintf(st.ssid, sizeof(st.ssid), "NETROCK-Stage");
    snprintf(st.wifi_ssid, sizeof(st.wifi_ssid), "NETROCK-Stage");
    st.com_on = 1; st.com_port = 3002; st.com_state = COM_ST_ONLINE; st.com_nch = 4;
    snprintf(st.com_host, sizeof(st.com_host), "auto");
    snprintf(st.com_pin, sizeof(st.com_pin), "4711");
    snprintf(st.com_ip, sizeof(st.com_ip), "192.168.10.20");
    snprintf(st.com_user, sizeof(st.com_user), "Michael");
    snprintf(st.com_role, sizeof(st.com_role), "Regie");
    st.com_uid = 7; st.com_has_pw = 0; st.com_pin_set = true;
    add_ch("Regie", true, false, 80, 0);
    add_ch("Bühne", true, true, 70, 0);
    add_ch("Licht", true, false, 55, 1);
    add_ch("Ton", false, false, 60, 0);
    add_ap("NETROCK-Stage", -57, 44, true);
    add_ap("NETROCK-Stage", -63, 6, true);
    add_ap("Venue-Guest", -71, 11, false);
    add_ap("Produktion 5G mit langem Namen", -78, 100, true);
    add_ap("FOH", -84, 1, true);
    snprintf(srvs[0].ip, 16, "192.168.10.20"); srvs[0].port = 3002; snprintf(srvs[0].name, 24, "NR_Com Regie"); snprintf(srvs[0].project, 32, "Sommerfest");
    snprintf(srvs[1].ip, 16, "192.168.10.31"); srvs[1].port = 3002; snprintf(srvs[1].name, 24, "NR_Com Backup"); snprintf(srvs[1].project, 32, "Probe");
    nsrv = 2;

    if (argc > 2 && !strncmp(argv[2], "start", 5)) {    // Start: wartet auf die Verbindung (start = Server kommt, startx = kommt nie)
        const bool never = argv[2][5] == 'x';
        sim_intro = true;
        st.online = st.wifi = false; st.com_state = COM_ST_OFF; const int nch0 = nch; nch = 0;
        const int64_t t0 = now_us;
        ui_init();
        ui_key(KEY_PWR, 1);                             // Loslassen des Einschaltknopfs darf nichts ueberspringen
        int last_bl = -1, dark = 0, lit = 0;
        for (int ms = 0; ms < (never ? 26000 : 9000); ms += 100) {
            if (ms == 1000) { st.online = true; st.com_state = COM_ST_NOWIFI; }
            if (ms == (never ? 7000 : 5500)) { st.wifi = true; st.com_state = COM_ST_SEARCH; }
            if (ms == 6500 && !never) { st.com_state = COM_ST_ONLINE; }
            if (ms == 6700 && !never) nch = nch0;
            if (never && ms == 13000) tp(TP_DOWN, 200, 300);
            if (never && ms == 24000) tp(TP_UP, 200, 300);
            run(100);
            if (sim_bl > 20) lit = 1;
            if (lit && sim_bl < 5 && last_bl >= 5) dark++;
            last_bl = sim_bl;
            char n[32]; snprintf(n, sizeof(n), "s%05d", ms + 100);
            if ((ms + 100) % 500 == 0) shot(n);
        }
        printf("Licht zwischendurch aus: %d-mal (Soll 0 oder 1: Uebergang zur Oberflaeche), %.1f s\n", dark, (double)(now_us - t0) / 1e6);
        return 0;
    }
    if (argc > 2 && !strcmp(argv[2], "usb")) {          // USB anstecken: gruene Strahlen; gesperrt: gelbe Strahlen; kein Fehlalarm
        int err = 0;
        ui_init();
        st.chg = 1; run(2500); shot("w-ref0"); st.chg = 0; run(1000); st.chg = 1; run(1500); shot("w-ref1");   // zu kurz ohne USB
        st.chg = 0; run(3000); shot("w00-vorher");
        st.chg = 3; run(1000); st.chg = 1; run(100);
        for (int i = 1; i <= 13; i++) { char n[16]; snprintf(n, sizeof(n), "w%02d", i); run(100); shot(n); if (i == 8) tap(240, 600); }
        run(3000); shot("w99-danach");
        st.chg = 0; run(3000); st.chg = 4; run(4000); shot("w-gelb"); run(4000);
        run(40000); if (sim_bl > 10) { printf("FEHLER nicht dunkel\n"); err++; }
        st.chg = 0; run(3000); st.chg = 1; run(300); if (sim_bl != 80) { printf("FEHLER Licht %d\n", sim_bl); err++; }
        ui_key(KEY_PWR_LONG, 1); run(300); shot("w-aus"); ui_key(KEY_PWR_LONG, 0); run(300); shot("w-abbruch");
        printf("USB: %d Fehler\n", err);
        return err != 0;
    }
    if (argc > 2 && !strcmp(argv[2], "upd")) {          // Update des C5: er startet dafuer neu, die Anzeige bleibt stehen
        ui_init();
        run(2500);
        shot("u0-vorher");
        st.upd = 0; run(300); st.online = false; run(5000); shot("u1-neustart");
        st.online = true; st.upd = 42; run(500); ui_key(KEY_PWR_LONG, 1); run(500); shot("u2-42");
        ui_key(KEY_PWR_LONG, 0); st.upd = 100; run(300); st.online = false; run(3000);
        st.online = true; st.upd = -1; run(500); shot("u3-danach");
        st.upd = 10; run(300); st.online = false; run(16000); shot("u4-c5-weg");
        return 0;
    }
    if (argc > 2 && !strcmp(argv[2], "off")) {          // Ausschalten: abbrechen, Akku, USB, volle Ladung, gesperrt, einschalten
        st.power = 1;
        ui_init();
        run(2500);
        sim_intro = true;                               // ab hier mit Hintergrundbeleuchtung
        int err = 0;
        ui_key(KEY_PWR, 1); run(100); ui_key(KEY_PWR, 1); run(100);     // kurz druecken sperrt weiter nur den Touch
        ui_key(KEY_PWR_LONG, 1); run(1200); shot("o1-zaehler4");
        ui_key(KEY_PWR_LONG, 0); run(200); shot("o2-abgebrochen"); EXPECT(st.power == 1 && sim_bl == 80);
        tp(TP_DOWN, 363, 262); run(200); EXPECT(chs[2].talk || chs[0].talk || chs[1].talk);       // TALK gehalten: muss losgehen
        ui_key(KEY_PWR_LONG, 1); run(200); tp(TP_UP, 363, 262); run(4100); shot("o3-zaehler1"); EXPECT(st.power == 1);
        run(230);
        for (int i = 0; i < 18; i++) { char n[16]; snprintf(n, sizeof(n), "p%02d", i); shot(n); run(100); }
        EXPECT(st.power == 2 && sim_bl == 0);           // Taste noch gehalten, kein USB: dunkel, Akku noch verbunden
        run(3000); EXPECT(st.power == 2 && sim_bl == 0);
        ui_key(KEY_PWR_LONG, 0); run(600); EXPECT(st.power == 3 && sim_bl == 0); shot("o4-dunkel");
        st.chg = 1; st.ichg_ma = 0; run(2000); st.ichg_ma = 1400; run(4000); shot("o5-laedt"); EXPECT(sim_bl == 80);
        run(30000); EXPECT(sim_bl == 15); ui_touch(&(touch_ev_t){ TP_DOWN, 5, 5 }); ui_touch(&(touch_ev_t){ TP_UP, 5, 5 });
        run(100); EXPECT(sim_bl == 80);
        bat_pct = 31; run(30000); ui_key(KEY_PWR, 1); run(100); shot("o6-31"); EXPECT(!restarts);
        st.chg = 4; st.ichg_ma = 0; run(4000); shot("o7-gesperrt");
        st.chg = 2; bat_pct = 99; run(4000); shot("o8-voll");
        ui_key(KEY_PWR_LONG, 1); run(300); ui_key(KEY_PWR_LONG, 0); run(500); EXPECT(!restarts);    // zu kurz
        st.chg = 0; run(1000); EXPECT(sim_bl == 0);     // abgesteckt: gleich dunkel
        st.chg = 1; run(1000); EXPECT(sim_bl > 0);
        ui_key(KEY_PWR_LONG, 1); run(480); EXPECT(!restarts); run(100); EXPECT(restarts >= 1); EXPECT(st.power == 1);
        printf("Ausschalten: %d Fehler\n", err);
        return err != 0;
    }
    if (argc > 2 && !strcmp(argv[2], "intro")) {        // Startanimation Bild fuer Bild (30 Bilder/s)
        sim_intro = true;
        ui_init();
        char n[32];
        for (int i = 0; i < 5 * 30; i++) {
            snprintf(n, sizeof(n), "f%03d", i);
            shot(n);
            extern long intro_cost;
            printf("  Bild %3d (%.2f s): %6ld Pixel neu gezeichnet, %6ld ueberblendet\n", i, i / 30.0, blit_px, intro_cost);
            blit_px = 0;
            intro_cost = 0;
            for (int k = 0; k < 4; k++) { now_us += 8334; ui_step(); }   // wie am Geraet: Schleife alle ~8 ms
        }
        return 0;
    }
    ui_init();
    run(2500);
    shot("01-kanaele");

    tp(TP_DOWN, 363, 262); run(120);              // TALK auf "Licht" halten
    shot("02-talk-gehalten");
    tp(TP_UP, 363, 262); run(200);

    nch = 2; gen++; st.com_nch = 2; run(300);
    shot("03-zwei-kanaele");
    nch = 4;
    add_ch("Kamera", true, false, 60, 0); add_ch("Video", false, false, 60, 0); add_ch("Inspizienz", true, false, 90, 2);
    run(300); shot("03b-sieben-kanaele");
    drag(240, 450, 240, 150);                       // 7 Kanaele: nach unten rollen
    shot("04-seite-2");
    drag(240, 150, 240, 520);
    nch = 4; gen++; run(300);

    tap(431, 96); run(200); shot("04b-dauer");      // DAUER auf "Regie"
    tap(431, 96); run(200);
    tap(180, 600); shot("05-audio");
    drag(240, 480, 240, 140); shot("06-audio-unten");
    tap(420, 600); tap(240, 146); shot("07-netz");          // System -> Netzwerk
    drag(240, 480, 240, 100); shot("08-netz-unten");
    drag(240, 200, 240, 600); drag(240, 200, 240, 600);
    tap(240, 389);                                  // WLAN waehlen
    shot("09-wlan-suche");
    scanning = false; run(300); shot("10-wlan-liste");
    tap(240, 180);                                  // erstes Netz -> Passwort
    type("geheim"); tp(TP_DOWN, 300, DISP_H - 4 * 68 - 4 + 34); run(80);
    shot("11-tastatur");
    tp(TP_UP, 300, DISP_H - 4 * 68 - 4 + 34); run(100);
    tap(48, DISP_H - 40); shot("12-tastatur-zeichen");
    tap(40, 84); run(100); tap(40, 84); run(100); tap(40, 84); run(100);   // Tastatur, WLAN, Netzwerk zurueck
    shot("13-system");
    drag(240, 480, 240, 80); shot("14-system-unten");
    tap(240, 373); shot("15-info");
    tap(40, 84);
    tap(60, 600);

    st.com_state = COM_ST_SEARCH; run(300); shot("16-suche-server");
    st.wifi = false; st.com_state = COM_ST_NOWIFI; run(300); shot("17-kein-wlan");
    {
        char sv[33]; snprintf(sv, sizeof(sv), "%s", st.wifi_ssid);
        snprintf(st.com_code, sizeof(st.com_code), "0471");
        st.com_state = COM_ST_PAIR; st.com_pair = PAIR_SEARCH; st.wifi_ssid[0] = 0; run(300); shot("p1-anlernen-suche");
        st.com_pair = PAIR_SERVER; st.wifi = true; run(300); shot("p2-anlernen-server");
        st.com_pair = PAIR_WAIT; run(300); shot("p3-anlernen-code");
        snprintf(st.wifi_ssid, sizeof(st.wifi_ssid), "%s", sv);
        st.com_pair = PAIR_REJECTED; run(300); shot("p4-anlernen-abgelehnt");
        st.com_pair = PAIR_OLD; run(300); shot("p5-anlernen-alt");
        st.com_pair = PAIR_ERROR; snprintf(st.com_msg, sizeof(st.com_msg), "Server nimmt die Anfrage nicht an"); run(300); shot("p6-anlernen-fehler"); st.com_msg[0] = 0;
        st.com_pair = 0; st.wifi = false; st.com_state = COM_ST_NOWIFI; run(300);
    }
    st.wifi = true; st.com_state = COM_ST_ONLINE;
    st.chg = 1; st.ichg_ma = 1300; run(4500); tap(430, 26); run(200); shot("17b-laedt");
    st.chg = 4; st.ichg_ma = 0; run(400); shot("17c-laden-gesperrt");
    st.chg = 0; run(2600);
    st.online = false; bat_mv = 0; run(2600); shot("18-bodypack-fehlt");
    st.online = true; st.wifi = true; st.com_state = COM_ST_ONLINE; bat_mv = 3920; run(2600);

    tap(336, 26); run(200); shot("19-gesperrt");
    tp(TP_DOWN, 336, 26); run(900); tp(TP_UP, 336, 26); run(2600);
    tap(420, 600); tap(240, 146); drag(240, 480, 240, 100); tap(240, PORT_Y);     // Port -> Zifferntasten
    shot("20-ziffern");
    tap(40, 84); tap(40, 84); tap(60, 600);
    // Kanal hervorheben: Teilnehmerliste
    snprintf(chs[0].speaker, sizeof(chs[0].speaker), "Anna"); chs[0].talkers = 1;
    snprintf(chs[2].speaker, sizeof(chs[2].speaker), "Bernhard"); gen++;
    run(300); shot("22-kacheln-sprecher");
    {   // lange Namen, groesste Zahlen, dann ein Server ohne Teilnehmerzahl
        link_channel_t sv[4];
        memcpy(sv, chs, sizeof(sv));
        snprintf(chs[0].name, sizeof(chs[0].name), "Kamera 2"); chs[0].volume = 100; chs[0].count = 20;
        snprintf(chs[1].name, sizeof(chs[1].name), "Bühnentechnik links"); chs[1].volume = 100; chs[1].count = 88;
        chs[2].talkers = 3; chs[3].volume = 0; chs[3].count = 0; gen++; run(300); shot("22b-lange-namen");
        for (int i = 0; i < 4; i++) { chs[i] = sv[i]; chs[i].count = -1; }
        gen++; run(300); shot("22c-ohne-teilnehmerzahl");
        memcpy(chs, sv, sizeof(sv)); gen++; run(300);
    }
    add_mem("Anna", MEM_SPEAKING); add_mem("Bernhard", MEM_MIC_MUTED); add_mem("Bodypack 1", MEM_ME | MEM_MIC_MUTED | MEM_DEVICE);
    add_mem("Christoph (Licht)", MEM_MIC_MUTED | MEM_HS_MUTED); add_mem("Daniela", 0); add_mem("Emil", MEM_MIC_MUTED);
    add_mem("Franziska Kamera 2", MEM_HS_MUTED | MEM_MIC_MUTED); add_mem("Gregor", MEM_MIC_MUTED); add_mem("Hannah", MEM_MIC_MUTED);
    tap(49, 96); run(300); shot("23-teilnehmer");
    mems[4].flags = MEM_SPEAKING; run(300); shot("24-teilnehmer-zwei-sprechen");
    drag(240, 500, 240, 380); shot("25-teilnehmer-gerollt");
    mem_ok = false; nmem = 0; tap(442, 80); run(300); shot("26-teilnehmer-alter-server");
    mem_ok = true; tap(60, 80); run(300);
    // Drehgeber: Bereich wechseln, auswaehlen, Regler veraendern, Tastatur
    tap(60, 600); run(200);
    ui_key(KEY_ENC1_LONG, 1); run(200);                  // -> Audio, Rahmen auf der ersten Flaeche
    shot("27-drehgeber-audio");
    ui_key(KEY_ENC2_TURN, 1); run(100); ui_key(KEY_ENC2_TURN, 1); run(100); ui_key(KEY_ENC2_TURN, 1); run(100);
    ui_key(KEY_ENC2_TURN, 1); run(200);
    shot("28-drehgeber-weiter");
    ui_key(KEY_ENC2_PRESS, 1); run(100); ui_key(KEY_ENC2_TURN, 3); run(200);
    shot("29-drehgeber-regler");
    ui_key(KEY_ENC2_PRESS, 1); run(100);
    for (int i = 0; i < 12; i++) { ui_key(KEY_ENC2_TURN, 1); run(60); }
    run(300); shot("30-drehgeber-gerollt");
    ui_key(KEY_ENC1_LONG, 1); run(200);                  // -> Netz
    for (int i = 0; i < 6; i++) { ui_key(KEY_ENC2_TURN, 1); run(60); }
    run(200); shot("31-drehgeber-netz");
    ui_key(KEY_ENC2_PRESS, 1); run(300);                 // PIN -> Ziffern
    ui_key(KEY_ENC2_TURN, 1); run(60); ui_key(KEY_ENC2_TURN, 1); run(60); ui_key(KEY_ENC2_TURN, 1); run(60);
    ui_key(KEY_ENC2_TURN, 1); run(60); ui_key(KEY_ENC2_PRESS, 1); run(200);
    shot("32-drehgeber-ziffern");
    ui_key(KEY_ENC1_PRESS, 1); run(200); ui_key(KEY_ENC1_PRESS, 1); run(300);
    shot("33-drehgeber-zurueck");
    ui_key(KEY_ENC2_TURN, 1); run(300);
    shot("34-drehgeber-kanal");
    // ein Drehgeber: nach dem letzten Kanal auf die Leiste, lang = zurueck
    for (int i = 0; i < 4; i++) { ui_key(KEY_ENC2_TURN, 1); run(60); }
    run(200); shot("35-ein-drehgeber-leiste");
    ui_key(KEY_ENC2_PRESS, 1); run(300); shot("36-ein-drehgeber-audio");
    ui_key(KEY_ENC2_LONG, 1); run(300); shot("37-ein-drehgeber-lang-zurueck");
    tap(60, 80); run(200);
    // externe Ein-/Ausgaenge: fuenfter Bereich "I/O"
    add_in("Regie Rückweg", true, 80, 0); add_in("Dante Saal L/R", false, 60, 0); add_in("Line-In Pult", false, 100, 1);
    add_out("PA Saal", 100, "Anna", 0); add_out("Durchsage Foyer", 120, "", 0); add_out("Lautsprecher Büro", 100, "", 2);
    io_ok = true; run(300);
    shot("38-leiste-mit-io");
    tap(144, 600); run(200); shot("39-io-eingaenge");
    drag(240, 500, 240, 150); shot("40-io-ausgaenge");
    tp(TP_DOWN, 150, 330); run(150); shot("41-io-talk-gehalten");
    tp(TP_UP, 150, 330); run(200);
    tap(400, 330); run(200); shot("42-io-dauer");
    snprintf(note, sizeof(note), "Kein Recht für diesen Ein-/Ausgang"); outs[0].talk = false; run(300); shot("43-io-abgelehnt");
    run(2500); tap(48, 600); run(200);
    // Profil: Name antippen, abmelden, mit PIN (und Passwort) wieder anmelden
    tap(100, 26); run(300); shot("44-profil");
    drag(240, 500, 240, 100); shot("45-profil-unten");
    tap(240, PROF_LOGOUT_Y); run(200); shot("46-abmelden-nochmal");
    tap(240, PROF_LOGOUT_Y); run(300); shot("47-anmelden");
    pin_tap(9); pin_tap(9); run(200); shot("48-pin-halb");
    pin_tap(9); pin_tap(9); pin_tap(9); pin_tap(9); run(200); shot("48b-pin-lang");
    pin_tap(11); run(2000); shot("49-pin-falsch");
    pin_tap(1); pin_tap(2); pin_tap(3); pin_tap(4); pin_tap(11); run(2000); shot("50-passwort");
    tap(240, 290); run(200); type("geheim"); run(300); shot("51-passwort-tippen");
    tap(432, DISP_H - 40); run(2000); shot("52-angemeldet");
    tap(100, 26); run(300); shot("53-profil-mit-passwort");
    tap(40, 84); run(200);
    // Buttons: Tasten am Bodypack und Direkt-Knoepfe
    { const int t1[] = { 8 }, t2[] = { 9, 10, 13 }, t3[] = { 11 };
      add_dir(12, "Anna direkt", 2, false, 1, t1); add_dir(13, "Bühne", 3, true, 3, t2); add_dir(14, "Daniela", 0, false, 1, t3); }
    dir_gen++; run(300);
    tap(300, 600); run(300); shot("57-buttons");
    {   // ohne Personenliste, volle Gruppe, nichts belegt
        link_direct_t sv[3];
        memcpy(sv, dirs, sizeof(sv));
        const int un = nusers;
        nusers = -1; users_mute = true; dir_gen++; run(300); shot("57b-buttons-ohne-namen");
        nusers = un; users_mute = false;
        dirs[1].nt = 6; for (int i = 0; i < 6; i++) dirs[1].targets[i] = users[i].id;
        dirs[1].active = true; dirs[0].nt = 0; dirs[2].key = 1; dir_gen++; run(300); shot("57c-buttons-gruppe");
        drag(240, 480, 240, 140); shot("57d-buttons-unten"); drag(240, 140, 240, 500);
        for (int i = 0; i < 3; i++) dirs[i].key = 0;
        dir_gen++; run(300); shot("57e-buttons-leer");
        memcpy(dirs, sv, sizeof(sv)); dir_gen++; run(300);
    }
    tp(TP_DOWN, 420, KEY2_Y); run(300); shot("58-buttons-rufen"); tp(TP_UP, 420, KEY2_Y); run(300);
    tap(150, KEY4_Y); run(300); shot("59-taste-belegen");
#define KCH_Y(i) (52 + 64 + 6 + 38 + 12 + (i) * 76 + 38)      // Taste belegen: Kanal i
    tap(240, KCH_Y(0)); run(150); tap(240, KCH_Y(2)); run(150); tap(240, KCH_Y(1)); run(150); tap(240, KCH_Y(1)); run(200);
    EXPECT(keys[3].n == 2 && keys[3].id[0] == chs[0].id && keys[3].id[1] == chs[2].id);
    tap(240, KCH_Y(1)); run(200); EXPECT(keys[3].n == 3); shot("59b-taste-kanaele");
    tap(40, 84); run(200); shot("59c-buttons-kanaele");
#define KCOL_X(i) (12 + 14 + ((i) % 5) * 85 + 42)
#define KCOL_Y(i) (330 + ((i) / 5) * 70)                   // nach unten gerollt (Bild 59j)
    tap(150, KEY4_Y); run(300); drag(240, 560, 240, 360); run(600); shot("59j-farbe-auto");
    tap(KCOL_X(5), KCOL_Y(5)); run(200); EXPECT(keys[3].color == 5 && keys[3].n == 3); shot("59k-farbe-gruen");
    tap(40, 84); run(200); shot("59l-buttons-farbe");
    tp(TP_DOWN, 420, KEY4_Y); run(300); EXPECT(keys[3].active); shot("59d-buttons-spricht"); tp(TP_UP, 420, KEY4_Y); run(300);
    EXPECT(!keys[3].active);
    dkey_lag = true;                                   // Taste 2 (Direkt-Knopf) auf Kanaele umstellen, der Server ist langsam
    tap(150, KEY2_Y); run(300); tap(240, KCH_Y(0)); run(200); tap(240, KCH_Y(1)); run(200);
    EXPECT(keys[1].n == 2); shot("59e-direkt-zu-kanal");
    dkey_lag = false; dirs[0].key = 0; dir_gen++; run(4200); EXPECT(keys[1].n == 2);
    chs[1].joined = false; gen++; run(200); shot("59f-verlassen");
    tap(40, 84); run(300); shot("59g-buttons-verlassen"); chs[1].joined = true; gen++;
    link_direct_key(12, 2); run(3000); EXPECT(keys[1].n == 2);   // vom PC belegt: Direkt-Knopf hat Vorrang
    shot("59h-direkt-vorrang");
    memset(&keys[1], 0, sizeof(keys[1])); key_gen++; run(100);
    tap(150, KEY4_Y); run(300); drag(240, 560, 240, 160); drag(240, 560, 240, 160); run(500); shot("59i-taste-unten");
    tap(240, KDIR3_Y); run(500); EXPECT(!keys[3].n && dirs[2].key == 4 && keys[3].color == 5); shot("60-taste-belegt");
    tap(240, DIR1_Y); run(300); shot("61-knopf-bearbeiten");
    tap(240, DE_USERS_Y); run(300); shot("62-personen");
    tap(240, USER3_Y); run(200); shot("63-personen-gewaehlt");
    tap(40, 84); run(200); tap(40, 84); run(300);
    // Direkt-Knopf mit eigener Farbe, danach leeren: Farbe wieder automatisch
    tap(150, KEY4_Y); run(300); shot("59m-direkt-farbe"); drag(240, 560, 240, 160); drag(240, 560, 240, 160); run(500);
    tap(240, 586); run(400); EXPECT(!dirs[2].key && !keys[3].color); shot("59n-geleert");
    tap(60, 600); run(200);
    // laufende Direktverbindung: ich werde gerufen
    snprintf(chs[nch].name, sizeof(chs[nch].name), "Direkt: Michael"); chs[nch].joined = true; chs[nch].direct = 2;
    chs[nch].reply = true; chs[nch].talkers = 1; snprintf(chs[nch].speaker, sizeof(chs[nch].speaker), "Michael");
    nch++; gen++; st.com_nch = nch; run(400); shot("64-direkt-gerufen");
    snprintf(chs[nch - 1].name, sizeof(chs[nch - 1].name), "Anna direkt"); chs[nch - 1].direct = 1; chs[nch - 1].talk = true;
    snprintf(chs[nch - 1].with, sizeof(chs[nch - 1].with), "Anna"); chs[nch - 1].speaker[0] = 0; chs[nch - 1].talkers = 0;
    gen++; run(400); shot("65-direkt-eigener");
    nch--; gen++; st.com_nch = nch; run(300);
    // zweites Bodypack mit derselben PIN
    st.com_state = COM_ST_REPLACED; snprintf(st.com_msg, sizeof(st.com_msg), "Bodypack 2"); run(400); shot("54-abgeloest");
    tap(240, 52 + 18 + 200 + 24 + 38); run(2000); shot("55-wieder-angemeldet");
    st.com_state = COM_ST_INUSE; snprintf(st.com_msg, sizeof(st.com_msg), "Bodypack 1"); run(400); shot("56-schon-angemeldet");
    st.com_state = COM_ST_ONLINE; st.com_msg[0] = 0; run(400);
    ota_pct = 42; run(200); shot("21-update");
    ota_pct = -1; run(200);
    printf("Seiten: %d Fehler\n", err);
    return err != 0;
}
