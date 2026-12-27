#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#include "ota.h"
#include "esp_app_desc.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "sdkconfig.h"

static const char *TAG = "link";
#define LINK_UART UART_NUM_1
#define LINK_BAUD 115200

static c5_state_t s_st;
static link_channel_t s_ch[LINK_MAX_CH], s_ch_new[LINK_MAX_CH];
static int s_nch;
static uint32_t s_ch_gen;
static link_direct_t s_dir[LINK_MAX_DIRECT], s_dir_new[LINK_MAX_DIRECT];
static int s_ndir;
static bool s_dir_ok;
static uint32_t s_dir_gen;
static link_user_t s_users[LINK_MAX_USERS], s_users_new[LINK_MAX_USERS];
static int s_nusers = -1;
static link_key_t s_keys[LINK_MAX_KEYS], s_keys_new[LINK_MAX_KEYS];
static bool s_keys_ok;
static uint32_t s_keys_gen;
static bool s_users_ok;
static link_ap_t s_ap[LINK_MAX_AP];
static int s_nap, s_nap_new;
static bool s_scanning;
static link_member_t s_mem[LINK_MAX_MEM], s_mem_new[LINK_MAX_MEM];
static int s_nmem = -1;                  // -1 = fuer den gewaehlten Kanal noch nichts empfangen
static bool s_mem_ok;                    // der Server liefert Teilnehmer
static int s_sel = -1;                   // am Display hervorgehobener Kanal
static void (*s_key_cb)(bool down);
static link_in_t s_in[LINK_MAX_IO], s_in_new[LINK_MAX_IO];
static link_out_t s_out[LINK_MAX_IO], s_out_new[LINK_MAX_IO];
static int s_nin, s_nout;
static bool s_io_ok;
static uint32_t s_io_gen;
static char s_note[64];
static link_server_t s_srv[LINK_MAX_SRV];
static int s_nsrv, s_nsrv_new;
static bool s_discovering;

static int hexv(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

static void hex_dec(const char *s, char *out, size_t max)
{
    size_t o = 0;
    if (s && strcmp(s, "-")) {
        for (; s[0] && s[1] && o + 1 < max; s += 2) {
            int a = hexv(s[0]), b = hexv(s[1]);
            if (a < 0 || b < 0) break;
            out[o++] = (char)(a * 16 + b);
        }
    }
    out[o] = 0;
}

static void hex_enc(const char *s, char *out, size_t max)
{
    static const char *h = "0123456789abcdef";
    size_t o = 0;
    for (; *s && o + 2 < max; s++) {
        out[o++] = h[(uint8_t)*s >> 4];
        out[o++] = h[(uint8_t)*s & 15];
    }
    out[o] = 0;
    if (o == 0 && max > 1) { out[0] = '-'; out[1] = 0; }
}

// Wert zu einem Schluessel in einer "k=v k=v"-Zeile (Zeile wird nicht veraendert)
static bool kv(const char *line, const char *key, char *out, size_t max)
{
    size_t kl = strlen(key);
    for (const char *p = line; (p = strstr(p, key)); p += kl) {
        if ((p == line || p[-1] == ' ') && p[kl] == '=') {
            p += kl + 1;
            size_t n = 0;
            while (p[n] && p[n] != ' ' && p[n] != '\r' && n + 1 < max) { out[n] = p[n]; n++; }
            out[n] = 0;
            return true;
        }
    }
    return false;
}

static int kvi(const char *line, const char *key, int def)
{
    char b[16];
    return kv(line, key, b, sizeof(b)) ? atoi(b) : def;
}

static void kvhex(const char *line, const char *key, char *out, size_t max)
{
    char b[140];
    if (kv(line, key, b, sizeof(b))) hex_dec(b, out, max);
}
static int64_t s_last_rx;
static volatile uint32_t s_rx_bytes;
static SemaphoreHandle_t s_lock;

static void parse_kv(char *tok, bool settings)
{
    char *eq = strchr(tok, '=');
    if (!eq) return;
    *eq = 0;
    const char *k = tok, *v = eq + 1;
    int i = atoi(v);
    float f = strtof(v, NULL);
    c5_state_t *s = &s_st;
    if (settings) {
        if (!strcmp(k, "mode")) s->mode = i;
        else if (!strcmp(k, "mic")) s->mic = i;
        else if (!strcmp(k, "pga")) s->pga = i;
        else if (!strcmp(k, "boost")) s->boost = i;
        else if (!strcmp(k, "vol")) s->vol = i;
        else if (!strcmp(k, "side")) s->side = i;
        else if (!strcmp(k, "gate")) s->gate = i;
        else if (!strcmp(k, "band")) s->band = i;
        else if (!strcmp(k, "ant")) s->ant = i;
        else if (!strcmp(k, "codec")) s->codec = i;
        else if (!strcmp(k, "kbps")) s->kbps = i;
        else if (!strcmp(k, "frame")) s->frame = i;
        else if (!strcmp(k, "jb")) s->jb = i;
        else if (!strcmp(k, "latch")) s->latch = i;
        else if (!strcmp(k, "rxgain")) s->rxgain = i;
        else if (!strcmp(k, "comon")) s->com_on = i;
        else if (!strcmp(k, "comport")) s->com_port = i;
        else if (!strcmp(k, "comhost")) hex_dec(v, s->com_host, sizeof(s->com_host));
        else if (!strcmp(k, "compin")) hex_dec(v, s->com_pin, sizeof(s->com_pin));
        else if (!strcmp(k, "wssid")) hex_dec(v, s->wifi_ssid, sizeof(s->wifi_ssid));
    } else {
        if (!strcmp(k, "jack")) s->jack_db = f;
        else if (!strcmp(k, "board")) s->board_db = f;
        else if (!strcmp(k, "peak")) s->peak_db = f;
        else if (!strcmp(k, "out")) s->out_db = f;
        else if (!strcmp(k, "gateg")) s->gate_gain_db = f;
        else if (!strcmp(k, "talk")) s->talk = i;
        else if (!strcmp(k, "codecok")) s->codec_ok = i;
        else if (!strcmp(k, "wifi")) s->wifi = i;
        else if (!strcmp(k, "rssi")) s->rssi = i;
        else if (!strcmp(k, "chg")) s->chg = i < 0 ? 0 : i;
        else if (!strcmp(k, "ichg")) s->ichg_ma = i;
        else if (!strcmp(k, "pw")) s->power = i;
        else if (!strcmp(k, "upd")) s->upd = i;
        else if (!strcmp(k, "ch")) s->channel = i;
        else if (!strcmp(k, "g5")) s->band_5g = i;
        else if (!strcmp(k, "clip")) s->clips = strtoul(v, NULL, 10);
        else if (!strcmp(k, "xrun")) s->xruns = strtoul(v, NULL, 10);
        else if (!strcmp(k, "ip")) strlcpy(s->ip, v, sizeof(s->ip));
        else if (!strcmp(k, "ssid")) strlcpy(s->ssid, v, sizeof(s->ssid));
    }
}

static void handle_line(char *line)
{
    if (!strncmp(line, "OTA ", 4)) {                   // Update vom Werkzeug ueber den C5
        static char url[200], ssid[33], pass[65];
        char *save, *u = strtok_r(line + 4, " \r", &save), *s = strtok_r(NULL, " \r", &save),
             *p = strtok_r(NULL, " \r", &save);
        hex_dec(u, url, sizeof(url));
        hex_dec(s, ssid, sizeof(ssid));
        hex_dec(p, pass, sizeof(pass));
        ota_start(url, ssid, pass);
        return;
    }
    if (line[0] == 'A' && line[1] == 'I') {             // externer Eingang
        int i = kvi(line, "i", -1);
        if (i < 0 || i >= LINK_MAX_IO) return;
        link_in_t *e = &s_in_new[i];
        e->on = kvi(line, "o", 0);
        e->vol = kvi(line, "v", 100);
        e->st = kvi(line, "st", 0);
        e->name[0] = 0;
        kvhex(line, "n", e->name, sizeof(e->name));
        return;
    }
    if (line[0] == 'A' && line[1] == 'O') {             // externer Ausgang
        int i = kvi(line, "i", -1);
        if (i < 0 || i >= LINK_MAX_IO) return;
        link_out_t *e = &s_out_new[i];
        e->talk = kvi(line, "t", 0);
        e->vol = kvi(line, "v", 100);
        e->st = kvi(line, "st", 0);
        e->name[0] = e->busy[0] = 0;
        kvhex(line, "n", e->name, sizeof(e->name));
        kvhex(line, "b", e->busy, sizeof(e->busy));
        return;
    }
    if (line[0] == 'A' && line[1] == 'E') {             // Liste vollstaendig -> uebernehmen
        int ni = kvi(line, "i", 0), no = kvi(line, "o", 0);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(s_in, s_in_new, sizeof(s_in));
        memcpy(s_out, s_out_new, sizeof(s_out));
        s_nin = ni < 0 ? 0 : ni > LINK_MAX_IO ? LINK_MAX_IO : ni;
        s_nout = no < 0 ? 0 : no > LINK_MAX_IO ? LINK_MAX_IO : no;
        s_io_ok = kvi(line, "ok", 0);
        s_io_gen++;
        xSemaphoreGive(s_lock);
        return;
    }
    if (line[0] == 'T' && line[1] == ' ') {             // kurze Meldung vom C5
        xSemaphoreTake(s_lock, portMAX_DELAY);
        hex_dec(line + 2, s_note, sizeof(s_note));
        xSemaphoreGive(s_lock);
        return;
    }
    if (line[0] == 'K' && line[1] == ' ') {             // Drehgeber-Taster am C5
        s_last_rx = esp_timer_get_time();
        if (s_key_cb) s_key_cb(line[2] == '1');
        return;
    }
    // Intercom-Status, Kanalliste, WLAN-Suche
    if (line[0] == 'N' && line[1] == ' ') {
        xSemaphoreTake(s_lock, portMAX_DELAY);
        s_st.com_state = kvi(line, "st", 0);
        s_st.com_nch = kvi(line, "nch", 0);
        s_st.com_rev = (uint32_t)kvi(line, "rev", 0);
        if (!kv(line, "ip", s_st.com_ip, sizeof(s_st.com_ip)) || !strcmp(s_st.com_ip, "-")) s_st.com_ip[0] = 0;
        kvhex(line, "user", s_st.com_user, sizeof(s_st.com_user));
        kvhex(line, "msg", s_st.com_msg, sizeof(s_st.com_msg));
        s_st.com_has_pw = kvi(line, "pw", -1);
        s_st.com_uid = kvi(line, "uid", -1);
        s_st.com_role[0] = 0;
        kvhex(line, "role", s_st.com_role, sizeof(s_st.com_role));
        s_st.com_pin_set = kvi(line, "pin", 1);
        s_st.com_pair = kvi(line, "pp", 0);
        if (!kv(line, "pc", s_st.com_code, sizeof(s_st.com_code)) || !strcmp(s_st.com_code, "-")) s_st.com_code[0] = 0;
        s_last_rx = esp_timer_get_time();
        xSemaphoreGive(s_lock);
        return;
    }
    if (line[0] == 'C' && line[1] == ' ') {             // ein Kanal (Index i)
        int i = kvi(line, "i", -1);
        if (i < 0 || i >= LINK_MAX_CH) return;
        link_channel_t *c = &s_ch_new[i];
        c->id = kvi(line, "id", -1);
        c->joined = kvi(line, "j", 0);
        c->talk = kvi(line, "t", 0);
        c->volume = kvi(line, "v", 100);
        c->talkers = kvi(line, "a", 0);
        c->count = kvi(line, "m", -1);
        c->name[0] = 0;
        kvhex(line, "n", c->name, sizeof(c->name));
        c->speaker[0] = 0;
        kvhex(line, "s", c->speaker, sizeof(c->speaker));
        c->direct = kvi(line, "d", 0);
        c->reply = kvi(line, "r", 0);
        c->with[0] = 0;
        kvhex(line, "w", c->with, sizeof(c->with));
        return;
    }
    if (line[0] == 'M' && line[1] == ' ') {             // ein Teilnehmer des hervorgehobenen Kanals
        int i = kvi(line, "i", -1);
        if (i < 0 || i >= LINK_MAX_MEM || kvi(line, "c", -1) != s_sel) return;
        s_mem_new[i].flags = (uint8_t)kvi(line, "f", 0);
        s_mem_new[i].name[0] = 0;
        kvhex(line, "n", s_mem_new[i].name, sizeof(s_mem_new[i].name));
        return;
    }
    if (line[0] == 'M' && line[1] == 'E') {             // Teilnehmerliste vollstaendig -> uebernehmen
        if (kvi(line, "c", -1) != s_sel) return;
        int n = kvi(line, "n", 0);
        if (n > LINK_MAX_MEM) n = LINK_MAX_MEM;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(s_mem, s_mem_new, sizeof(s_mem));
        s_nmem = n;
        s_mem_ok = kvi(line, "ok", 0);
        xSemaphoreGive(s_lock);
        return;
    }
    if (line[0] == 'C' && line[1] == 'E') {             // Liste vollstaendig -> uebernehmen
        int n = kvi(line, "n", 0);
        if (n > LINK_MAX_CH) n = LINK_MAX_CH;
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(s_ch, s_ch_new, sizeof(s_ch));
        s_nch = n;
        s_ch_gen++;
        xSemaphoreGive(s_lock);
        return;
    }
    if (line[0] == 'B' && line[1] == ' ') {             // eigener Direkt-Knopf
        int i = kvi(line, "i", -1);
        if (i < 0 || i >= LINK_MAX_DIRECT) return;
        link_direct_t *d = &s_dir_new[i];
        memset(d, 0, sizeof(*d));
        d->id = kvi(line, "id", 0);
        d->key = kvi(line, "k", 0);
        d->toggle = kvi(line, "m", 0);
        d->active = kvi(line, "a", 0);
        d->reply = kvi(line, "r", -1);
        d->isolate = kvi(line, "s", -1);
        d->duck = kvi(line, "du", -1);
        d->nt = kvi(line, "nt", 255);
        if (d->nt == 255) d->nt = -1;
        char t[LINK_DIRECT_TGT * 12 + 2];
        int n = 0;
        if (kv(line, "t", t, sizeof(t)) && strcmp(t, "-")) {
            for (char *p = t; *p && n < LINK_DIRECT_TGT;) {
                d->targets[n++] = atoi(p);
                p = strchr(p, ',');
                if (!p) break;
                p++;
            }
        }
        if (d->nt > n) d->nt = n;
        kvhex(line, "n", d->name, sizeof(d->name));
        return;
    }
    if (line[0] == 'B' && line[1] == 'E') {             // Knopf-Liste vollstaendig -> uebernehmen
        int n = kvi(line, "n", 0);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(s_dir, s_dir_new, sizeof(s_dir));
        s_ndir = n < 0 ? 0 : n > LINK_MAX_DIRECT ? LINK_MAX_DIRECT : n;
        s_dir_ok = kvi(line, "ok", 0);
        s_dir_gen++;
        xSemaphoreGive(s_lock);
        return;
    }
    if (line[0] == 'Q' && line[1] == ' ') {             // Kanaele auf einer Taste
        const int i = kvi(line, "k", 0) - 1;
        if (i < 0 || i >= LINK_MAX_KEYS) return;
        link_key_t *q = &s_keys_new[i];
        memset(q, 0, sizeof(*q));
        q->toggle = kvi(line, "m", 0);
        q->active = kvi(line, "a", 0);
        q->color = kvi(line, "c", 0);
        char t[LINK_KEY_CH * 12 + 2];
        if (kv(line, "t", t, sizeof(t))) {
            for (char *p = t; *p && q->n < LINK_KEY_CH;) {
                q->id[q->n++] = atoi(p);
                p = strchr(p, ',');
                if (!p) break;
                p++;
            }
        }
        return;
    }
    if (line[0] == 'Q' && line[1] == 'E') {             // alle belegten Tasten geschickt -> uebernehmen
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(s_keys, s_keys_new, sizeof(s_keys));
        s_keys_ok = true;
        s_keys_gen++;
        xSemaphoreGive(s_lock);
        memset(s_keys_new, 0, sizeof(s_keys_new));
        return;
    }
    if (line[0] == 'U' && line[1] == ' ') {             // eine Person (fuer Direkt-Knoepfe)
        int i = kvi(line, "i", -1);
        if (i < 0 || i >= LINK_MAX_USERS) return;
        s_users_new[i].id = kvi(line, "id", 0);
        s_users_new[i].name[0] = 0;
        kvhex(line, "n", s_users_new[i].name, sizeof(s_users_new[i].name));
        return;
    }
    if (line[0] == 'U' && line[1] == 'E') {
        int n = kvi(line, "n", 0);
        xSemaphoreTake(s_lock, portMAX_DELAY);
        memcpy(s_users, s_users_new, sizeof(s_users));
        s_nusers = n < 0 ? 0 : n > LINK_MAX_USERS ? LINK_MAX_USERS : n;
        s_users_ok = kvi(line, "ok", 0);
        xSemaphoreGive(s_lock);
        return;
    }
    if (line[0] == 'D' && line[1] == 'S') { s_discovering = true; s_nsrv_new = 0; return; }
    if (line[0] == 'd' && line[1] == ' ') {
        if (s_nsrv_new >= LINK_MAX_SRV) return;
        link_server_t *v = &s_srv[s_nsrv_new];
        if (!kv(line, "ip", v->ip, sizeof(v->ip))) return;
        v->port = kvi(line, "p", 3002);
        v->name[0] = v->project[0] = 0;
        kvhex(line, "n", v->name, sizeof(v->name));
        kvhex(line, "j", v->project, sizeof(v->project));
        s_nsrv_new++;
        return;
    }
    if (line[0] == 'D' && line[1] == 'E') { s_nsrv = s_nsrv_new; s_discovering = false; return; }
    if (line[0] == 'W' && line[1] == 'S') { s_scanning = true; s_nap_new = 0; return; }
    if (line[0] == 'w' && line[1] == ' ') {
        if (s_nap_new >= LINK_MAX_AP) return;
        link_ap_t *a = &s_ap[s_nap_new];                // waehrend der Suche wird die Liste neu gefuellt
        a->rssi = kvi(line, "r", -100);
        a->channel = kvi(line, "c", 0);
        a->secure = kvi(line, "k", 1);
        a->ssid[0] = 0;
        kvhex(line, "s", a->ssid, sizeof(a->ssid));
        s_nap_new++;
        return;
    }
    if (line[0] == 'W' && line[1] == 'E') { s_nap = s_nap_new; s_scanning = false; return; }

    if ((line[0] != 'S' && line[0] != 'L') || line[1] != ' ') return;
    bool settings = line[0] == 'S';
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (!settings) s_st.upd = -1;                      // aeltere C5-Firmware kennt das Feld nicht
    char *save;
    for (char *t = strtok_r(line + 2, " \r", &save); t; t = strtok_r(NULL, " \r", &save)) parse_kv(t, settings);
    if (settings) s_st.have_settings = true;
    s_st.lines++;
    s_last_rx = esp_timer_get_time();
    xSemaphoreGive(s_lock);
}

static void send(const char *s)
{
    uart_write_bytes(LINK_UART, s, strlen(s));
}

void link_send_line(const char *s)
{
    send(s);
}

static bool s_drop;                  // aktuelle Zeile ist zu lang und wird verworfen
static int64_t s_last_line;          // wann zuletzt eine Zeile ankam (Diagnose)

static void link_task(void *arg)
{
    static char line[672];                             // laengste Zeile: OTA mit Adresse, WLAN-Name und Passwort als Hex
    int n = 0;
    uint8_t buf[128];
    int64_t last_get = 0;
    while (1) {
        int r = uart_read_bytes(LINK_UART, buf, sizeof(buf), pdMS_TO_TICKS(20));
        if (r > 0) s_rx_bytes += (uint32_t)r;
        for (int i = 0; i < r; i++) {
            char c = (char)buf[i];
            if (c == '\n') {
                line[n] = 0;
                if (!s_drop) {
                    const int64_t t = esp_timer_get_time();
                    if (s_last_line) {
                        const int64_t gap = t - s_last_line;
                        if (gap / 1000 > s_st.gap_max_ms) s_st.gap_max_ms = (uint32_t)(gap / 1000);
                        if (gap > 2500000) s_st.link_lost++;
                    }
                    s_last_line = t;
                    handle_line(line);
                }
                s_drop = false;
                n = 0;
            } else if (n < (int)sizeof(line) - 1) {
                line[n++] = c;
            } else if (!s_drop) {
                s_drop = true;   // Zeile zu lang -> bis zum Zeilenende verwerfen (nicht den Rest als neue Zeile lesen)
                s_st.bad_lines++;
            }
        }
        // solange keine Einstellungen da sind, jede Sekunde danach fragen
        int64_t now = esp_timer_get_time();
        static int64_t last_ver;
        if (now - last_ver > 5000000) {                   // eigene Version an den C5 (fuer die Update-Anzeige)
            last_ver = now;
            char v[64];
            snprintf(v, sizeof(v), "V ver=%s\n", esp_app_get_description()->version);
            send(v);
        }
        static int64_t last_sel;
        if (s_sel >= 0 && now - last_sel > 3000000) {     // Auswahl auffrischen (z. B. nach einem Neustart des C5)
            last_sel = now;
            char b[24];
            snprintf(b, sizeof(b), "CHSEL %d\n", s_sel);
            send(b);
        }
        if (!s_st.have_settings && now - last_get > 1000000) {
            last_get = now;
            send("GET\nIOGET\nDGET\n");                     // Einstellungen und externe Ein-/Ausgaenge anfordern
        }
    }
}

void link_get(c5_state_t *st)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    *st = s_st;
    st->bytes = s_rx_bytes;
    st->online = s_last_rx && (esp_timer_get_time() - s_last_rx) < 2500000;   // kurze Pausen des C5 (Suche, Last) tolerieren
    xSemaphoreGive(s_lock);
}

void link_set(const char *name, int value)
{
    char b[48];
    snprintf(b, sizeof(b), "SET %s %d\n", name, value);
    send(b);
}

void link_talk(bool on)
{
    send(on ? "TALK 1\n" : "TALK 0\n");
}

int link_get_channels(link_channel_t *out, int max, uint32_t *gen)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_nch < max ? s_nch : max;
    memcpy(out, s_ch, n * sizeof(link_channel_t));
    if (gen) *gen = s_ch_gen;
    xSemaphoreGive(s_lock);
    return n;
}

void link_channel(int idx, const char *cmd, int value)
{
    char b[48];
    snprintf(b, sizeof(b), "CH %d %s %d\n", idx, cmd, value);
    send(b);
    // sofort lokal anzeigen, der C5 bestaetigt mit der naechsten Liste
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (idx >= 0 && idx < s_nch) {
        link_channel_t *c = &s_ch[idx];
        if (!strcmp(cmd, "join")) c->joined = true;
        else if (!strcmp(cmd, "leave")) { c->joined = false; c->talk = false; }
        else if (!strcmp(cmd, "talk") && c->joined) c->talk = value;
        else if (!strcmp(cmd, "vol")) c->volume = value;
        s_ch_gen++;
    }
    xSemaphoreGive(s_lock);
}

bool link_get_io(link_in_t *in, int *nin, link_out_t *out, int *nout, uint32_t *gen)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(in, s_in, sizeof(s_in));
    memcpy(out, s_out, sizeof(s_out));
    *nin = s_nin;
    *nout = s_nout;
    if (gen) *gen = s_io_gen;
    const bool ok = s_io_ok;
    xSemaphoreGive(s_lock);
    return ok;
}

void link_io(const char *cmd, int idx, int value)
{
    char b[40];
    snprintf(b, sizeof(b), "IO %s %d %d\n", cmd, idx, value);
    send(b);
    // sofort lokal anzeigen, der C5 bestaetigt mit der naechsten Liste
    xSemaphoreTake(s_lock, portMAX_DELAY);
    if (idx >= 0 && idx < LINK_MAX_IO) {
        if (!strcmp(cmd, "in")) s_in[idx].on = s_in_new[idx].on = value;
        else if (!strcmp(cmd, "invol")) s_in[idx].vol = s_in_new[idx].vol = value;
        else if (!strcmp(cmd, "out")) s_out[idx].talk = s_out_new[idx].talk = value;
        else if (!strcmp(cmd, "outvol")) s_out[idx].vol = s_out_new[idx].vol = value;
        s_io_gen++;
    }
    xSemaphoreGive(s_lock);
}

bool link_take_note(char *out, size_t max)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const bool have = s_note[0] != 0;
    if (have) { snprintf(out, max, "%s", s_note); s_note[0] = 0; }
    xSemaphoreGive(s_lock);
    return have;
}

void link_on_key(void (*cb)(bool down))
{
    s_key_cb = cb;
}

void link_select(int idx)
{
    if (idx == s_sel) return;
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_sel = idx;
    s_nmem = -1;
    xSemaphoreGive(s_lock);
    char b[24];
    snprintf(b, sizeof(b), "CHSEL %d\n", idx);
    send(b);
}

int link_get_members(link_member_t *out, int max, bool *supported)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_nmem < max ? s_nmem : max;
    if (n > 0) memcpy(out, s_mem, (size_t)n * sizeof(link_member_t));
    if (supported) *supported = s_mem_ok;
    xSemaphoreGive(s_lock);
    return n;
}

void link_discover(void)
{
    s_discovering = true;
    s_nsrv_new = 0;
    send("DISC\n");
}

bool link_discover_busy(void)
{
    return s_discovering;
}

int link_get_servers(link_server_t *out, int max)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_discovering ? 0 : (s_nsrv < max ? s_nsrv : max);
    memcpy(out, s_srv, n * sizeof(link_server_t));
    xSemaphoreGive(s_lock);
    return n;
}

void link_scan(void)
{
    s_scanning = true;
    s_nap_new = 0;
    send("SCAN\n");
}

bool link_scan_busy(void)
{
    return s_scanning;
}

int link_get_scan(link_ap_t *out, int max)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    int n = s_scanning ? 0 : (s_nap < max ? s_nap : max);
    memcpy(out, s_ap, n * sizeof(link_ap_t));
    xSemaphoreGive(s_lock);
    return n;
}

void link_wifi(const char *ssid, const char *pass)
{
    char b[220], hs[70], hp[132];
    hex_enc(ssid, hs, sizeof(hs));
    hex_enc(pass, hp, sizeof(hp));
    snprintf(b, sizeof(b), "WIFI %s %s\n", hs, hp);
    send(b);
}

void link_com(bool on, int port, const char *host, const char *pin)
{
    char b[200], hh[100], hp[34];
    hex_enc(host, hh, sizeof(hh));
    hex_enc(pin, hp, sizeof(hp));
    snprintf(b, sizeof(b), "COM %d %d %s %s\n", on ? 1 : 0, port, hh, hp);
    send(b);
}

void link_login(const char *pin, const char *password)
{
    char b[200], hp[34], hw[132];
    hex_enc(pin, hp, sizeof(hp));
    hex_enc(password ? password : "", hw, sizeof(hw));
    snprintf(b, sizeof(b), "LOGIN %s %s\n", hp, hw);
    send(b);
}

void link_login_force(void)
{
    send("FORCE\n");
}

void link_pair(bool on)
{
    send(on ? "PAIR 1\n" : "PAIR 0\n");
}

void link_logout(void)
{
    send("LOGOUT\n");
}

void link_profile(const char *field, const char *value)
{
    char b[180], hv[132];
    hex_enc(value ? value : "", hv, sizeof(hv));
    snprintf(b, sizeof(b), "PROF %s %s\n", field, hv);
    send(b);
}

bool link_get_direct(link_direct_t *out, int *n, uint32_t *gen)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(out, s_dir, sizeof(s_dir));
    *n = s_ndir;
    if (gen) *gen = s_dir_gen;
    const bool ok = s_dir_ok;
    xSemaphoreGive(s_lock);
    return ok;
}

void link_direct_press(int id, bool down)
{
    char b[40];
    snprintf(b, sizeof(b), "DPRESS %d %d\n", id, down);
    send(b);
}

void link_direct_save(const link_direct_t *d)
{
    char b[300], hn[66], tg[LINK_DIRECT_TGT * 12 + 2] = "";
    hex_enc(d->name, hn, sizeof(hn));
    for (int i = 0; i < d->nt && i < LINK_DIRECT_TGT; i++) {
        char t[14];
        snprintf(t, sizeof(t), "%s%d", i ? "," : "", d->targets[i]);
        strlcat(tg, t, sizeof(tg));
    }
    snprintf(b, sizeof(b), "DSAVE %d %d %d %d %d %d %s %s\n", d->id, d->key, d->toggle, d->reply != 0, d->isolate != 0,
             d->duck < 0 ? 30 : d->duck, tg[0] ? tg : "-", hn);
    send(b);
}

void link_direct_key(int id, int key)
{
    char b[40];
    snprintf(b, sizeof(b), "DKEY %d %d\n", id, key);
    send(b);
}

void link_direct_delete(int id)
{
    char b[24];
    snprintf(b, sizeof(b), "DDEL %d\n", id);
    send(b);
}

bool link_get_keys(link_key_t out[LINK_MAX_KEYS], uint32_t *gen)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    memcpy(out, s_keys, sizeof(s_keys));
    if (gen) *gen = s_keys_gen;
    const bool ok = s_keys_ok;
    xSemaphoreGive(s_lock);
    return ok;
}

void link_key_set(int key, const link_key_t *k)
{
    char b[LINK_KEY_CH * 12 + 24];
    int n = snprintf(b, sizeof(b), "KEYCH %d %d ", key, k->toggle);
    for (int i = 0; i < k->n && i < LINK_KEY_CH; i++) n += snprintf(b + n, sizeof(b) - (size_t)n, "%s%d", i ? "," : "", k->id[i]);
    snprintf(b + n, sizeof(b) - (size_t)n, k->n ? "\n" : "-\n");
    send(b);
}

void link_key_color(int key, int color)
{
    char b[24];
    snprintf(b, sizeof(b), "KEYCOL %d %d\n", key, color);
    send(b);
}

void link_key_press(int key, bool down)
{
    char b[24];
    snprintf(b, sizeof(b), "KEYP %d %d\n", key, down);
    send(b);
}

void link_users_request(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    s_nusers = -1;
    xSemaphoreGive(s_lock);
    send("USERS\n");
}

int link_get_users(link_user_t *out, int max, bool *ok)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    const int n = s_nusers < 0 ? -1 : s_nusers < max ? s_nusers : max;
    if (n > 0) memcpy(out, s_users, sizeof(link_user_t) * (size_t)n);
    if (ok) *ok = s_users_ok;
    xSemaphoreGive(s_lock);
    return n;
}

esp_err_t link_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    uart_config_t cfg = {
        .baud_rate = LINK_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_driver_install(LINK_UART, 2048, 512, 0, NULL, 0);
    if (err != ESP_OK) return err;
    uart_param_config(LINK_UART, &cfg);
    uart_set_pin(LINK_UART, CONFIG_NRD_LINK_TX, CONFIG_NRD_LINK_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    gpio_pullup_en(CONFIG_NRD_LINK_RX);
    xTaskCreate(link_task, "link", 4096, NULL, 6, NULL);
    ESP_LOGI(TAG, "Verbindung zum C5: UART1 TX=GPIO%d RX=GPIO%d, %d Baud", CONFIG_NRD_LINK_TX, CONFIG_NRD_LINK_RX,
             LINK_BAUD);
    return ESP_OK;
}
