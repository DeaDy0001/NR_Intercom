#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "link.h"
#include "settings.h"
#include "audio.h"
#include "codec.h"
#include "hw.h"
#include "net.h"
#include "rtp.h"
#include "com.h"
#include "keymap.h"
#include "ota.h"
#include "power.h"
#include "driver/uart.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "link";
#define LINK_UART   UART_NUM_1
#define LINK_BAUD   115200

volatile int g_cpu_load = -1;   // CPU-Last in % (aus der Laufzeit des Idle-Tasks), -1 = unbekannt
static int64_t s_save_at;       // 0 = nichts zu speichern
static bool    s_send_settings = true;
static bool    s_send_channels = true;
static int     s_sel = -1;              // am Display hervorgehobener Kanal: dessen Teilnehmer gehen mit
static bool    s_send_members;
static int64_t s_sel_t;                 // seit wann dieser Kanal hervorgehoben ist
static bool    s_send_io = true;
static bool    s_send_direct = true;
static bool    s_do_scan;
static bool    s_do_disc;

// Freitext (SSID, Passwort, Kanalnamen, PIN) wird als Hex uebertragen: keine Probleme mit Leerzeichen/Umlauten
static void hex_enc(const char *s, char *out, size_t max)
{
    static const char *h = "0123456789abcdef";
    size_t o = 0;
    for (; *s && o + 2 < max; s++) {
        out[o++] = h[(uint8_t)*s >> 4];
        out[o++] = h[(uint8_t)*s & 15];
    }
    out[o] = 0;
    if (o == 0 && max > 1) { out[0] = '-'; out[1] = 0; }     // leer = "-"
}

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

// Statistik der Verbindung zum Display (Konsole "status"): klemmt der C5 beim Senden, oder kommt nur nichts an?
static volatile uint32_t s_tx_bytes, s_rx_lines;
static volatile int64_t s_tx_block_max, s_loop_max, s_rx_last;

// Traegerplatine: Am Display liegen RXD und TXD andersherum als im Platinenplan (3. Stelle RXD, 4. Stelle TXD).
// Deshalb dort TX = GP3 und RX = GP2. Kommt 7 s lang nichts vom Display, wird die andere Richtung probiert
// (das Display meldet sich mindestens alle 5 s), nach der ersten gueltigen Zeile bleibt es dabei.
static bool s_swap, s_dir_known;
static int64_t s_swap_at;

static void set_pins(bool swap)
{
    const int a = CONFIG_NRB_PIN_LINK_TX, b = CONFIG_NRB_PIN_LINK_RX;
    gpio_reset_pin(a);                                  // Ausgang des alten TX-Pins sicher abschalten
    gpio_reset_pin(b);
    uart_set_pin(LINK_UART, swap ? b : a, swap ? a : b, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
    gpio_pullup_en(swap ? a : b);                       // offene Leitung darf keinen Zeichenmuell erzeugen
    s_swap = swap;
    s_swap_at = esp_timer_get_time();
}

static void send_line(const char *s)
{
    const int64_t t0 = esp_timer_get_time();
    const size_t n = strlen(s);
    uart_write_bytes(LINK_UART, s, n);
    const int64_t dt = esp_timer_get_time() - t0;
    if (dt > s_tx_block_max) s_tx_block_max = dt;
    s_tx_bytes += (uint32_t)n;
}

void link_print_stats(void)
{
    const int64_t now = esp_timer_get_time();
    printf("Display: %s (TX=GP%d, RX=GP%d)\n", !s_rx_last ? "KEINE DATEN" : now - s_rx_last < 7000000 ? "verbunden" : "VERSTUMMT",
           s_swap ? CONFIG_NRB_PIN_LINK_RX : CONFIG_NRB_PIN_LINK_TX, s_swap ? CONFIG_NRB_PIN_LINK_TX : CONFIG_NRB_PIN_LINK_RX);
    printf("Display: gesendet %lu Byte, empfangen %lu Zeilen (letzte vor %lld ms), Senden klemmte max %lld ms, "
           "Schleife max %lld ms\n", (unsigned long)s_tx_bytes, (unsigned long)s_rx_lines,
           s_rx_last ? (long long)((now - s_rx_last) / 1000) : -1LL, (long long)(s_tx_block_max / 1000),
           (long long)(s_loop_max / 1000));
}

static void send_settings(void)
{
    char b[420], host[100], pin[34], ssid[68];
    hex_enc(g_set.com_host, host, sizeof(host));
    hex_enc(g_set.com_pin, pin, sizeof(pin));
    hex_enc(g_set.ssid, ssid, sizeof(ssid));
    snprintf(b, sizeof(b),
             "S mode=%d mic=%d pga=%d boost=%d vol=%d side=%d gate=%d band=%d ant=%d codec=%d kbps=%d "
             "frame=%d jb=%d latch=%d rxgain=%d comon=%d comport=%u comhost=%s compin=%s wssid=%s\n",
             g_set.mode, g_set.mic, g_set.pga_db, g_set.boost, g_set.hp_vol, g_set.sidetone, g_set.gate_db,
             g_set.band, g_set.ant_ext, g_set.codec, g_set.opus_kbps, g_set.frame_ms, g_set.jb_ms,
             g_set.ptt_latch, g_set.rx_gain_db, g_set.com_on, g_set.com_port, host, pin, ssid);
    send_line(b);
}

// Intercom-Status (1 Hz) und Kanalliste (bei Aenderung)
static void send_com(void)
{
    com_status_t st;
    com_get_status(&st);
    char b[360], user[68], msg[100], role[52];
    hex_enc(st.user, user, sizeof(user));
    hex_enc(st.msg, msg, sizeof(msg));
    hex_enc(st.role, role, sizeof(role));
    // pw: Benutzer hat ein Passwort (1/0, -1 unbekannt), uid: Benutzer-ID, role: Rolle, pin: eine PIN ist eingetragen
    snprintf(b, sizeof(b), "N st=%d nch=%d rev=%lu ip=%s user=%s msg=%s pw=%d uid=%d role=%s pin=%d pp=%d pc=%s\n", st.state, st.nch,
             (unsigned long)st.rev, st.server_ip[0] ? st.server_ip : "-", user, msg, st.has_pw, st.user_id, role,
             g_set.com_pin[0] ? 1 : 0, st.pair, st.code[0] ? st.code : "-");
    send_line(b);
}

static void send_channels(void)
{
    com_channel_t ch;
    com_status_t st;
    com_get_status(&st);
    char b[260], name[2 * COM_NAME_LEN + 2], spk[2 * COM_NAME_LEN + 2], with[2 * sizeof(ch.with) + 2];
    int n = 0;
    for (; n < COM_MAX_CH && com_get_channel(n, &ch); n++) {
        hex_enc(ch.name, name, sizeof(name));
        hex_enc(ch.speaker, spk, sizeof(spk));
        hex_enc(ch.with, with, sizeof(with));
        // m = Teilnehmer im Kanal (-1 = Server liefert es nicht)
        // s = wer gerade spricht (ein anderer), nur mit neuerem Server, sonst "-"
        // d = Direktverbindung (0 nein, 1 eigener Knopf, 2 ich werde gerufen), r = antworten erlaubt, w = mit wem
        snprintf(b, sizeof(b), "C i=%d id=%d j=%d t=%d v=%d a=%d m=%d d=%d r=%d n=%s s=%s w=%s\n", n, ch.id, ch.joined, ch.talk, ch.volume,
                 ch.talkers, ch.count, ch.direct, ch.reply, name, spk, with);
        send_line(b);
    }
    snprintf(b, sizeof(b), "CE n=%d rev=%lu\n", n, (unsigned long)st.rev);
    send_line(b);
}

// Teilnehmer des am Display hervorgehobenen Kanals: "M c=<Kanal> i=<Nr> f=<Zustand> n=<Name hex>", dann "ME".
// Kommt vom Server 2,5 s lang keine Liste, meldet "ME ... ok=0": der Server kann das (noch) nicht.
static void send_members(void)
{
    static com_member_t mem[COM_MAX_MEM];
    if (s_sel < 0) return;
    const int n = com_get_members(s_sel, mem, COM_MAX_MEM);
    char b[96], name[2 * COM_NAME_LEN + 2];
    if (n < 0) {
        if (esp_timer_get_time() - s_sel_t > 2500000) {
            snprintf(b, sizeof(b), "ME c=%d n=0 ok=0\n", s_sel);
            send_line(b);
        }
        return;
    }
    for (int i = 0; i < n; i++) {
        hex_enc(mem[i].name, name, sizeof(name));
        snprintf(b, sizeof(b), "M c=%d i=%d f=%d n=%s\n", s_sel, i, mem[i].flags, name);
        send_line(b);
    }
    snprintf(b, sizeof(b), "ME c=%d n=%d ok=1\n", s_sel, n);
    send_line(b);
}

static void do_disc(void)
{
    static com_server_t sv[6];
    send_line("DS\n");                                  // Suche laeuft
    int n = net_is_connected() ? com_discover(sv, 6, 1600) : 0;
    char b[200], nm[50], pr[66];
    for (int i = 0; i < n; i++) {
        hex_enc(sv[i].name, nm, sizeof(nm));
        hex_enc(sv[i].project, pr, sizeof(pr));
        snprintf(b, sizeof(b), "d ip=%.15s p=%u n=%.49s j=%.65s\n", sv[i].ip, sv[i].port, nm, pr);
        send_line(b);
    }
    snprintf(b, sizeof(b), "DE n=%d\n", n);
    send_line(b);
}

static void do_scan(void)
{
    static net_ap_t aps[16];
    send_line("WS\n");                                  // Scan laeuft
    int n = net_scan_list(aps, 16);
    char b[120], ssid[68];
    for (int i = 0; i < n; i++) {
        hex_enc(aps[i].ssid, ssid, sizeof(ssid));
        snprintf(b, sizeof(b), "w r=%d c=%d k=%d s=%s\n", aps[i].rssi, aps[i].channel, aps[i].secure, ssid);
        send_line(b);
    }
    snprintf(b, sizeof(b), "WE n=%d\n", n);
    send_line(b);
}

static void send_live(void)
{
    audio_stats_t as;
    net_info_t ni;
    audio_get_stats(&as);
    net_get_info(&ni);
    hw_charger_t hc;
    hw_charger(&hc);
    char b[320];
    snprintf(b, sizeof(b),
             "L jack=%.1f board=%.1f peak=%.1f out=%.1f gateg=%.0f talk=%d codecok=%d wifi=%d rssi=%d ch=%d "
             "g5=%d clip=%lu xrun=%lu cpu=%d chg=%d ichg=%d pw=%d upd=%d ip=%s ssid=%s\n",
             as.rms_jack_db, as.rms_board_db, as.mic_peak_db, as.out_peak_db, as.gate_gain_db, g_talk ? 1 : 0,
             codec_present() ? 1 : 0, ni.connected ? 1 : 0, ni.rssi, ni.channel, ni.band_5g ? 1 : 0,
             (unsigned long)as.clips, (unsigned long)(as.rx_overflows + as.tx_underruns), g_cpu_load,
             hw_charge_state(), hc.ichg_ma, power_state(), ota_c5_progress(),
             ni.connected ? ni.ip : "-", g_set.ssid[0] ? g_set.ssid : "-");
    // Leerzeichen in der SSID wuerden das Format stoeren
    for (char *p = strstr(b, "ssid="); p && *p && *p != '\n'; p++) if (*p == ' ') *p = '_';
    send_line(b);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

// Wendet eine Einstellung an wie der passende Konsolenbefehl
static bool apply(const char *k, int v)
{
    if (!strcmp(k, "mode")) {
        g_set.mode = clampi(v, 0, MODE_COUNT - 1);
        audio_set_mode(g_set.mode);
    } else if (!strcmp(k, "mic") || !strcmp(k, "pga") || !strcmp(k, "boost")) {
        if (k[0] == 'm') g_set.mic = clampi(v, 0, 2);
        else if (k[0] == 'p') g_set.pga_db = clampi(v, -17, 30);
        else g_set.boost = clampi(v, 0, 3);
        codec_set_mic(g_set.mic, g_set.pga_db, g_set.boost);
    } else if (!strcmp(k, "vol")) {
        g_set.hp_vol = clampi(v, 0, 100);
        codec_set_hp_volume(g_set.hp_vol);
    } else if (!strcmp(k, "rxgain")) {
        g_set.rx_gain_db = clampi(v, 0, 24);
        audio_set_rx_gain(g_set.rx_gain_db);
    } else if (!strcmp(k, "side")) {
        g_set.sidetone = clampi(v, 0, 100);
    } else if (!strcmp(k, "gate")) {
        g_set.gate_db = v >= 0 ? 0 : clampi(v, -80, -20);
    } else if (!strcmp(k, "band")) {
        g_set.band = clampi(v, 0, 2);
        net_connect();
    } else if (!strcmp(k, "ant")) {
        g_set.ant_ext = v ? 1 : 0;
        net_set_antenna(g_set.ant_ext);
    } else if (!strcmp(k, "codec")) {
        g_set.codec = v ? CODEC_L16 : CODEC_OPUS;
        rtp_codec_changed();
    } else if (!strcmp(k, "kbps")) {
        g_set.opus_kbps = clampi(v, 8, 128);
        rtp_codec_changed();
    } else if (!strcmp(k, "frame")) {
        g_set.frame_ms = (v == 5 || v == 20) ? v : 10;
        rtp_codec_changed();
    } else if (!strcmp(k, "jb")) {
        g_set.jb_ms = clampi(v, 5, 300);
    } else if (!strcmp(k, "latch")) {
        g_set.ptt_latch = v ? 1 : 0;
    } else {
        return false;
    }
    return true;
}

// Externe Ein-/Ausgaenge: "AI i= id= o=<hoeren> v= st= n=<hex>", "AO i= t=<talk> v= st= b=<hex busy> n=<hex>",
// danach "AE i=<Eingaenge> o=<Ausgaenge> ok=<1: Server liefert sie>"
static void send_io(void)
{
    com_status_t st;
    com_get_status(&st);
    char b[200], name[2 * COM_NAME_LEN + 2], busy[2 * COM_NAME_LEN + 2];
    com_in_t in;
    com_out_t out;
    int ni = 0, no = 0;
    for (; ni < COM_MAX_IO && com_get_in(ni, &in); ni++) {
        hex_enc(in.name, name, sizeof(name));
        snprintf(b, sizeof(b), "AI i=%d o=%d v=%d st=%d n=%s\n", ni, in.on, in.vol, in.st, name);
        send_line(b);
    }
    for (; no < COM_MAX_IO && com_get_out(no, &out); no++) {
        hex_enc(out.name, name, sizeof(name));
        hex_enc(out.busy, busy, sizeof(busy));
        snprintf(b, sizeof(b), "AO i=%d t=%d v=%d st=%d b=%s n=%s\n", no, out.talk, out.vol, out.st, busy, name);
        send_line(b);
    }
    snprintf(b, sizeof(b), "AE i=%d o=%d ok=%d\n", ni, no, st.io_ok);
    send_line(b);
}

// Eigene Direkt-Knoepfe: "B i=<Nr> id=<ID> k=<Taste> m=<1 umschalten> a=<aktiv> r=<antworten> s=<isolieren>
// du=<Absenkung> nt=<Personen, 255 unbekannt> t=<IDs mit Komma> n=<Name hex>", dann "BE n=<Anzahl> ok=<Server kann es>"
// ("D..." ist schon die Server-Suche)
static void send_direct(void)
{
    com_status_t st;
    com_get_status(&st);
    com_direct_t d;
    char b[260], name[66], tg[COM_DIRECT_TGT * 12 + 2];
    int n = 0;
    for (; n < COM_MAX_DIRECT && com_get_direct(n, &d); n++) {
        hex_enc(d.name, name, sizeof(name));
        tg[0] = 0;
        for (int i = 0; d.nt != 255 && i < d.nt; i++) {
            char t[14];
            snprintf(t, sizeof(t), "%s%d", i ? "," : "", d.targets[i]);
            strlcat(tg, t, sizeof(tg));
        }
        snprintf(b, sizeof(b), "B i=%d id=%d k=%d m=%d a=%d r=%d s=%d du=%d nt=%d t=%s n=%s\n", n, d.id, d.key, d.toggle,
                 d.active, d.reply, d.isolate, d.duck, d.nt, tg[0] ? tg : "-", name);
        send_line(b);
    }
    snprintf(b, sizeof(b), "BE n=%d ok=%d\n", n, st.dir_ok);
    send_line(b);
}

// Kanaele auf den Tasten: "Q k=<Taste> m=<1 umschalten> a=<spricht> c=<LED-Farbe> t=<Kanal-IDs mit Komma>", dann "QE".
// Nur Tasten mit Kanaelen oder eigener Farbe (dann kann t leer sein: Direkt-Knopf auf der Taste)
static void send_keymap(void)
{
    keymap_key_t q;
    char b[160], t[14];
    for (int k = 1; k <= KEYMAP_KEYS; k++) {
        if (!keymap_get(k, &q) && !q.color) continue;
        snprintf(b, sizeof(b), "Q k=%d m=%d a=%d c=%d t=", k, q.toggle, q.active, q.color);
        for (int i = 0; i < q.n; i++) {
            snprintf(t, sizeof(t), "%s%d", i ? "," : "", q.id[i]);
            strlcat(b, t, sizeof(b));
        }
        strlcat(b, "\n", sizeof(b));
        send_line(b);
    }
    send_line("QE\n");
}

// Personenliste (kommt aus dem Befehls-Task von com.c): "U i=<Nr> id=<ID> n=<Name hex>", dann "UE n=<Anzahl> ok=<0|1>"
void link_send_user(int i, int id, const char *name)
{
    char b[120], h[66];
    hex_enc(name, h, sizeof(h));
    snprintf(b, sizeof(b), "U i=%d id=%d n=%s\n", i, id, h);
    send_line(b);
}

void link_send_users_end(int n, bool ok)
{
    char b[40];
    snprintf(b, sizeof(b), "UE n=%d ok=%d\n", n, ok);
    send_line(b);
}

// Kurze Meldung fuer das Display (z. B. Befehl vom Server abgelehnt): "T <hex>"
void link_send_note(const char *text)
{
    char b[140], h[130];
    hex_enc(text, h, sizeof(h));
    snprintf(b, sizeof(b), "T %s\n", h);
    send_line(b);
}

// Taster des Drehgebers am Display: "K 1" gedrueckt, "K 0" losgelassen
void link_send_key(bool down)
{
    send_line(down ? "K 1\n" : "K 0\n");
}

void link_s3_ota(const char *url)
{
    // Nur vom Update-Task benutzt. Fester Puffer und kein snprintf: auf dem Stack waeren das 2,6 KB (lief frueher ueber)
    static char b[640] = "OTA ";
    const char *part[3] = { url, g_set.ssid, g_set.pass };
    size_t n = 4;
    for (int i = 0; i < 3; i++) {
        hex_enc(part[i], b + n, i == 0 ? 402 : 132);
        n += strlen(b + n);
        b[n++] = i < 2 ? ' ' : '\n';
    }
    b[n] = 0;
    send_line(b);
    memset(b + 4, 0, sizeof(b) - 4);                      // WLAN-Passwort nicht liegen lassen
    ESP_LOGI(TAG, "S3-Update angestossen: %s", url);
}

static void handle_line(char *line)
{
    if ((line[0] == 'O' || line[0] == 'V') && line[1] == ' ') {   // S3: Update-Fortschritt bzw. Version
        ota_s3_line(line);
        return;
    }
    if (ota_mode()) return;                               // Update-Modus: Ton und Intercom laufen nicht
    char *cmd = strtok(line, " \r\n");
    if (!cmd) return;
    if (!strcmp(cmd, "GET")) {
        s_send_settings = true;
    } else if (!strcmp(cmd, "TALK")) {
        char *a = strtok(NULL, " \r\n");
        bool on = a && atoi(a);
        if (com_online()) com_talk_all(on);              // Intercom: Talk in allen betretenen Kanaelen
        else g_talk = on;
    } else if (!strcmp(cmd, "CH")) {                     // CH <index> join|leave|talk|vol <wert>
        char *i = strtok(NULL, " \r\n"), *c = strtok(NULL, " \r\n"), *v = strtok(NULL, " \r\n");
        if (i && c) {
            int idx = atoi(i), val = v ? atoi(v) : 0;
            if (!strcmp(c, "join")) com_join(idx, true);
            else if (!strcmp(c, "leave")) com_join(idx, false);
            else if (!strcmp(c, "talk")) com_talk(idx, val);
            else if (!strcmp(c, "vol")) com_volume(idx, val);
        }
    } else if (!strcmp(cmd, "CHSEL")) {                  // CHSEL <index>: Kanal am Display hervorgehoben, -1 = keiner
        char *a = strtok(NULL, " \r\n");
        int sel = a ? atoi(a) : -1;
        if (sel >= COM_MAX_CH) sel = -1;
        if (sel != s_sel) { s_sel = sel; s_sel_t = esp_timer_get_time(); }
        com_watch(sel);                                  // der Server schickt die Teilnehmer nur fuer diesen Kanal
        s_send_members = true;
    } else if (!strcmp(cmd, "LOGIN")) {                  // LOGIN <pin hex> <passwort hex>: anmelden (Intercom ein)
        char *pin = strtok(NULL, " \r\n"), *pw = strtok(NULL, " \r\n");
        if (pin) {
            hex_dec(pin, g_set.com_pin, sizeof(g_set.com_pin));
            hex_dec(pw ? pw : "-", g_set.com_pw, sizeof(g_set.com_pw));
            g_set.com_on = 1;
            settings_save();
            ESP_LOGI(TAG, "Anmelden vom Display (PIN %d Zeichen, %s Passwort)", (int)strlen(g_set.com_pin),
                     g_set.com_pw[0] ? "mit" : "ohne");
            com_restart();
            s_send_settings = true;
        }
    } else if (!strcmp(cmd, "FORCE")) {                  // trotzdem anmelden: anderes Bodypack mit derselben PIN abmelden
        ESP_LOGI(TAG, "Anmelden vom Display: anderes Bodypack abloesen");
        com_force();
    } else if (!strcmp(cmd, "LOGOUT")) {                 // abmelden: PIN und Passwort vergessen
        g_set.com_pin[0] = 0;
        g_set.com_pw[0] = 0;
        settings_save();
        ESP_LOGI(TAG, "Abmelden vom Display");
        com_logout();
        s_send_settings = true;
    } else if (!strcmp(cmd, "PROF")) {                   // PROF name|pin|password|nopassword <wert hex>
        char *f = strtok(NULL, " \r\n"), *v = strtok(NULL, " \r\n");
        static char val[66];
        if (f && (!strcmp(f, "name") || !strcmp(f, "pin") || !strcmp(f, "password") || !strcmp(f, "nopassword"))) {
            hex_dec(v ? v : "-", val, sizeof(val));
            com_profile(f, val);
        }
    } else if (!strcmp(cmd, "DGET")) {                   // Direkt-Knoepfe neu schicken
        s_send_direct = true;
    } else if (!strcmp(cmd, "USERS")) {                  // Personenliste fuer einen Direkt-Knopf
        com_users_request();
    } else if (!strcmp(cmd, "DPRESS")) {                 // DPRESS <id> <1|0>: Knopf am Display gedrueckt / losgelassen
        char *i = strtok(NULL, " \r\n"), *v = strtok(NULL, " \r\n");
        if (i && v) com_direct_press(atoi(i), atoi(v) != 0);
    } else if (!strcmp(cmd, "DKEY")) {                   // DKEY <id> <taste|0>: nur die Taste umhaengen
        char *i = strtok(NULL, " \r\n"), *k = strtok(NULL, " \r\n");
        if (i && k && atoi(i) > 0) com_direct_key(atoi(i), atoi(k));
    } else if (!strcmp(cmd, "KEYCH")) {                  // KEYCH <taste> <umschalten> <Kanal-IDs mit Komma|->: Taste belegen
        char *k = strtok(NULL, " \r\n"), *m = strtok(NULL, " \r\n"), *l = strtok(NULL, " \r\n");
        if (k && m && l) {
            int id[KEYMAP_CH], n = 0;
            for (char *t = strtok(strcmp(l, "-") ? l : NULL, ","); t && n < KEYMAP_CH; t = strtok(NULL, ",")) id[n++] = atoi(t);
            keymap_set(atoi(k), atoi(m) != 0, id, n);
        }
    } else if (!strcmp(cmd, "KEYCOL")) {                 // KEYCOL <taste> <0..9>: LED-Farbe, 0 = automatisch
        char *k = strtok(NULL, " \r\n"), *v = strtok(NULL, " \r\n");
        if (k && v) keymap_color(atoi(k), atoi(v));
    } else if (!strcmp(cmd, "KEYP")) {                   // KEYP <taste> <1|0>: Kanaltaste am Display gedrueckt / losgelassen
        char *k = strtok(NULL, " \r\n"), *v = strtok(NULL, " \r\n");
        if (k && v) keymap_press(atoi(k), atoi(v) != 0);
    } else if (!strcmp(cmd, "DDEL")) {                   // DDEL <id>
        char *i = strtok(NULL, " \r\n");
        if (i && atoi(i) > 0) com_direct_delete(atoi(i));
    } else if (!strcmp(cmd, "DSAVE")) {
        // DSAVE <id|0> <taste|0> <umschalten> <antworten> <isolieren> <absenkung> <ids mit Komma|-> <name hex>
        char *a[8];
        for (int k = 0; k < 8; k++) a[k] = strtok(NULL, " \r\n");
        if (a[7]) {
            static com_direct_t d;
            memset(&d, 0, sizeof(d));
            d.id = atoi(a[0]);
            d.key = (int8_t)atoi(a[1]);
            d.toggle = atoi(a[2]) != 0;
            d.reply = atoi(a[3]) != 0;
            d.isolate = atoi(a[4]) != 0;
            d.duck = (int8_t)atoi(a[5]);
            for (char *t = strtok(strcmp(a[6], "-") ? a[6] : NULL, ","); t && d.nt < COM_DIRECT_TGT; t = strtok(NULL, ","))
                d.targets[d.nt++] = atoi(t);
            hex_dec(a[7], d.name, sizeof(d.name));
            com_direct_save(&d);
        }
    } else if (!strcmp(cmd, "IO")) {                     // IO in|invol|out|outvol <index> <wert>
        char *c = strtok(NULL, " \r\n"), *i = strtok(NULL, " \r\n"), *v = strtok(NULL, " \r\n");
        if (c && i && v && (!strcmp(c, "in") || !strcmp(c, "invol") || !strcmp(c, "out") || !strcmp(c, "outvol")))
            com_io(c, atoi(i), atoi(v));
    } else if (!strcmp(cmd, "IOGET")) {
        s_send_io = true;
    } else if (!strcmp(cmd, "CHGET")) {
        s_send_channels = true;
    } else if (!strcmp(cmd, "DISC")) {
        s_do_disc = true;
    } else if (!strcmp(cmd, "SCAN")) {
        s_do_scan = true;
    } else if (!strcmp(cmd, "WIFI")) {                   // WIFI <ssid hex> <passwort hex>
        char *s = strtok(NULL, " \r\n"), *p = strtok(NULL, " \r\n");
        if (s) {
            hex_dec(s, g_set.ssid, sizeof(g_set.ssid));
            hex_dec(p, g_set.pass, sizeof(g_set.pass));
            settings_save();
            ESP_LOGI(TAG, "WLAN vom Display: '%s'", g_set.ssid);
            if (net_in_setup() || net_setup_requested()) com_pair(false);   // von Hand gewaehlt: Anlernen ist damit erledigt
            net_setup(false);
            s_send_settings = true;
        }
    } else if (!strcmp(cmd, "PAIR")) {                   // PAIR 1|0: Anlernen an der Box starten / abbrechen
        char *v = strtok(NULL, " \r\n");
        if (v) com_pair(atoi(v) != 0);
    } else if (!strcmp(cmd, "COM")) {                    // COM <ein 0|1> <port> <host hex> <pin hex>
        char *on = strtok(NULL, " \r\n"), *port = strtok(NULL, " \r\n");
        char *host = strtok(NULL, " \r\n"), *pin = strtok(NULL, " \r\n");
        if (on && port && host && pin) {
            g_set.com_on = atoi(on) ? 1 : 0;
            int pt = atoi(port);
            g_set.com_port = pt > 0 && pt < 65536 ? pt : 3002;
            hex_dec(host, g_set.com_host, sizeof(g_set.com_host));
            hex_dec(pin, g_set.com_pin, sizeof(g_set.com_pin));
            settings_save();
            ESP_LOGI(TAG, "Intercom vom Display: %s, %s:%u", g_set.com_on ? "ein" : "aus", g_set.com_host,
                     g_set.com_port);
            com_restart();
            s_send_settings = true;
        }
    } else if (!strcmp(cmd, "SET")) {
        char *k = strtok(NULL, " \r\n");
        char *v = strtok(NULL, " \r\n");
        if (k && v && !strcmp(k, "off")) {                // Ein/Aus-Taste, siehe power.h (keine Einstellung)
            power_request(atoi(v));
        } else if (k && v && apply(k, atoi(v))) {
            s_save_at = esp_timer_get_time() + 2000000;   // gesammelt speichern (Flash schonen)
            s_send_settings = true;
        } else {
            ESP_LOGW(TAG, "unbekannte Einstellung: %s", k ? k : "?");
        }
    }
}

static void link_task(void *arg)
{
    static char line[320];
    int n = 0;
    int64_t last_live = 0, last_set = 0, last_com = 0, last_ch = 0;
    uint32_t sent_rev = 0, sent_io_rev = 0, sent_dir_rev = 0;
    int64_t last_dir = 0;
    int64_t last_io = 0;
    uint8_t buf[64];
    while (1) {
        int r = uart_read_bytes(LINK_UART, buf, sizeof(buf), pdMS_TO_TICKS(20));
        for (int i = 0; i < r; i++) {
            char c = (char)buf[i];
            if (c == '\n') {
                line[n] = 0;
                s_rx_lines++;
                s_rx_last = esp_timer_get_time();
                if (!s_dir_known && (!strncmp(line, "GET", 3) || !strncmp(line, "V ver=", 6))) {
                    s_dir_known = true;
                    ESP_LOGI(TAG, "Display gefunden (TX=GP%d)", s_swap ? CONFIG_NRB_PIN_LINK_RX : CONFIG_NRB_PIN_LINK_TX);
                }
                handle_line(line);
                n = 0;
            } else if (n < (int)sizeof(line) - 1) {
                line[n++] = c;
            }
        }
        int64_t now = esp_timer_get_time();
        if (!s_dir_known && hw_is_board() && now - s_swap_at > 7000000) {
            set_pins(!s_swap);
            n = 0;
        }
        static int64_t loop_t;
        if (loop_t && now - loop_t > s_loop_max) s_loop_max = now - loop_t;   // ohne die Wartezeit von 20 ms beim Lesen
        static int64_t last_cpu;
        static uint32_t idle0;
        if (now - last_cpu >= 1000000) {               // CPU-Last einmal pro Sekunde
            uint32_t idle = ulTaskGetIdleRunTimeCounter();
            if (last_cpu) {
                int64_t dt = now - last_cpu;
                int load = 100 - (int)((int64_t)(idle - idle0) * 100 / dt);
                g_cpu_load = load < 0 ? 0 : load > 100 ? 100 : load;
            }
            idle0 = idle;
            last_cpu = now;
        }
        if (ota_mode()) {                              // Update-Modus: nur Live-Werte mit dem Fortschritt
            if (now - last_live > 100000) { last_live = now; send_live(); }
            continue;
        }
        if (s_do_disc) {
            s_do_disc = false;
            do_disc();
        }
        if (s_do_scan) {
            s_do_scan = false;
            do_scan();
        }
        com_status_t cs;
        com_get_status(&cs);
        static int sent_state = -1;                    // Zustandswechsel sofort melden, nicht erst nach 1 s
        if (cs.rev != sent_rev || (int)cs.state != sent_state || s_send_channels || now - last_ch > 5000000) {
            sent_rev = cs.rev;
            sent_state = (int)cs.state;
            s_send_channels = false;
            last_ch = now;
            send_com();
            send_channels();
            send_members();
            s_send_members = false;
            last_com = now;
        } else if (s_send_members) {
            s_send_members = false;
            send_members();
        } else if (now - last_com > 1000000) {
            last_com = now;
            send_com();
        }
        if (cs.io_rev != sent_io_rev || s_send_io || now - last_io > 10000000) {   // Ein-/Ausgaenge nur bei Aenderung
            sent_io_rev = cs.io_rev;
            s_send_io = false;
            last_io = now;
            send_io();
        }
        if (cs.dir_rev != sent_dir_rev || s_send_direct || now - last_dir > 10000000) {   // Direkt-Knoepfe
            sent_dir_rev = cs.dir_rev;
            s_send_direct = false;
            last_dir = now;
            send_direct();
        }
        if (cs.state == COM_ONLINE) keymap_user(cs.user_id);
        static uint32_t sent_km;
        static int64_t last_km;
        const uint32_t km = keymap_tick();
        if (km != sent_km || now - last_km > 10000000) {
            sent_km = km;
            last_km = now;
            send_keymap();
        }
        if (s_send_settings || now - last_set > 5000000) {
            s_send_settings = false;
            last_set = now;
            send_settings();
        }
        if (now - last_live > 100000) {
            last_live = now;
            send_live();
        }
        if (s_save_at && now > s_save_at) {
            s_save_at = 0;
            settings_save();
        }
        loop_t = esp_timer_get_time() + 20000;          // naechste Runde: 20 ms Lesen abziehen
    }
}

esp_err_t link_init(void)
{
    uart_config_t cfg = {
        .baud_rate = LINK_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    esp_err_t err = uart_driver_install(LINK_UART, 512, 2048, 0, NULL, 0);
    if (err != ESP_OK) return err;
    uart_param_config(LINK_UART, &cfg);
    set_pins(hw_is_board());
    xTaskCreate(link_task, "link", 5120, NULL, 4, NULL);   // HTTP-Abfrage bei der Server-Suche
    ESP_LOGI(TAG, "Display-Verbindung: UART1 TX=GP%d RX=GP%d, %d Baud",
             s_swap ? CONFIG_NRB_PIN_LINK_RX : CONFIG_NRB_PIN_LINK_TX,
             s_swap ? CONFIG_NRB_PIN_LINK_TX : CONFIG_NRB_PIN_LINK_RX, LINK_BAUD);
    return ESP_OK;
}
