#include <stdlib.h>
#include <string.h>
#include "net.h"
#include "roam.h"
#include "rtp.h"
#include "audio.h"
#include "settings.h"
#include "sdkconfig.h"
#include "esp_wifi.h"
#include "esp_wifi_netif.h"
#include "esp_private/wifi.h"
#include "esp_timer.h"
#include "esp_system.h"
#include "esp_netif.h"
#include "esp_netif_net_stack.h"
#include "lwip/netif.h"
#include "lwip/dhcp.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "net";

static esp_netif_t *s_netif;
static volatile bool s_connected;
static char s_ip[16];
static uint32_t s_disconnects, s_roams;
static uint8_t s_last_bssid[6];

void net_set_antenna(bool external)
{
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << CONFIG_NRB_PIN_ANT_SW,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&io);
    int lvl = external ? CONFIG_NRB_ANT_EXT_LEVEL : !CONFIG_NRB_ANT_EXT_LEVEL;
    gpio_set_level(CONFIG_NRB_PIN_ANT_SW, lvl);
    ESP_LOGI(TAG, "Antenne: %s (GPIO%d = %d)", external ? "extern (IPEX)" : "intern (Keramik)",
             CONFIG_NRB_PIN_ANT_SW, lvl);
}

// Alles, was das WLAN steuert (verbinden, wechseln, abhoeren), laeuft in der Ereignis-Task. Andere Tasks schicken ihr
// nur Auftraege (NET_EV_*). Dadurch koennen sich Verbindungsversuch, Wechsel und Suche nicht in die Quere kommen.
ESP_EVENT_DEFINE_BASE(NET_EV);
enum { NET_EV_CONNECT, NET_EV_KICK, NET_EV_TICK, NET_EV_ROAM_NOW };

// Beendet die Verbindung als Teil eines Wechsels: der Schluessel fuer 802.11r bleibt erhalten, es folgt sofort der neue AP.
// (Funktion des WLAN-Treibers, so benutzt sie auch der Supplicant von ESP-IDF, steht aber in keinem oeffentlichen Header.)
esp_err_t esp_wifi_internal_issue_disconnect(uint8_t reason_code);

#define TICK_MS       100
#define KEEP_IP_MS    5000         // so lange behaelt das Bodypack nach einem Abbruch seine IP-Adresse
#define ROAM_MAX_MS   2000         // so lange darf ein Wechsel dauern
#define TRY_MAX_MS    12000        // Verbindungsversuch ohne Ergebnis: neuer Versuch
#define SCAN_MAX_MS   3000
#define SETUP_GAP_MS  1500         // Pause zwischen zwei Suchen nach dem Anlern-Netz
#define SEC_MS        1000

// Zuletzt benutzter Kanal: alle 5-GHz-Kanaele abzusuchen dauert mehrere Sekunden (DFS-Kanaele nur lauschend).
// Der erste Versuch beginnt deshalb dort und nimmt den ersten passenden AP; klappt er nicht, folgt die volle Suche.
// known: Kanaele, auf denen dieses Netz schon gesehen wurde (Bits wie in roam.c)
typedef struct { char ssid[33]; uint8_t channel; uint8_t roam_off; uint32_t known; } last_t;
static last_t s_last;

static volatile bool s_off;        // net_stop(): nicht mehr verbinden
static volatile bool s_busy;       // net_connect() stellt gerade um: Ereignisse der alten Verbindung nicht beantworten
static volatile bool s_scanning;   // Netzliste fuer das Display: nicht dazwischen verbinden
static volatile bool s_setup_req;  // Anlernen gewuenscht (Display), auch wenn schon ein WLAN gespeichert ist
static volatile bool s_setup;      // gerade im Anlern-Netz der Box (oder auf der Suche danach) statt im eigenen WLAN
static SemaphoreHandle_t s_conn_lock;
static volatile bool s_roam_on;    // Umgebung abhoeren und von selbst wechseln (nicht im Update-Modus)
static bool s_quick;               // erster Versuch auf dem gemerkten Kanal
static bool s_assoc;               // mit einem AP verbunden
static bool s_trying;              // Verbindungsversuch laeuft
static bool s_netif_up, s_ip_ok;   // IP-Schicht laeuft / hat eine Adresse
static int  s_step;                // Versuche seit dem Abbruch
static int64_t s_t_drop, s_t_try, s_t_roam, s_t_save;    // ms, 0 = nicht aktiv
static uint32_t s_roam_ms, s_roam_ms_max;
static uint8_t s_target[6];        // AP des laufenden Wechsels
static volatile bool s_tick_wait;
static esp_timer_handle_t s_timer;

typedef enum { SC_NONE, SC_LOOK, SC_RECOVER } scan_kind_t;
static volatile scan_kind_t s_scan;
static uint8_t s_scan_ch;
static int64_t s_t_scan;

static int64_t ms(void) { return esp_timer_get_time() / 1000; }

// Anlern-Netz: Die Box sendet es nur, solange dort "Bodypacks anlernen" laeuft. Der Schluessel ist kein Geheimnis: WPA3
// verschluesselt trotzdem fuer jeden einzeln, und das richtige Passwort gibt es erst nach dem Zulassen an der Box.
#define SETUP_SSID "NR-Setup"
#define SETUP_PASS "nr-setup-bodypack"
#define SETUP_MASK 0xFFF80000u     // nur 2,4 GHz (Bits wie in roam.c)

static const char *cur_ssid(void) { return s_setup ? SETUP_SSID : g_set.ssid; }

static void sta_config(wifi_config_t *wc)
{
    memset(wc, 0, sizeof(*wc));
    // ohne strlcpy: 32 Zeichen sind erlaubt und haben dann kein Ende-Zeichen
    memcpy(wc->sta.ssid, cur_ssid(), strnlen(cur_ssid(), sizeof(wc->sta.ssid)));
    if (s_setup) {
        strlcpy((char *)wc->sta.password, SETUP_PASS, sizeof(wc->sta.password));
        wc->sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
        wc->sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
        wc->sta.threshold.authmode = WIFI_AUTH_WPA3_PSK;  // nichts Schwaecheres mit demselben Namen
        wc->sta.sae_pwe_h2e = WPA3_SAE_PWE_BOTH;
        wc->sta.pmf_cfg.capable = wc->sta.pmf_cfg.required = true;
        return;
    }
    strlcpy((char *)wc->sta.password, g_set.pass, sizeof(wc->sta.password));
    wc->sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    wc->sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;      // staerksten AP waehlen
    wc->sta.threshold.authmode = g_set.pass[0] ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    wc->sta.pmf_cfg.capable = true;
    // 802.11k und v bleiben aus: Damit darf der AP das Bodypack alle Kanaele absuchen lassen, und ESP-IDF sammelt dabei
    // bis zu 20 fremde Netze (ca. 12 KB) im RAM. So viel ist nicht frei. Gesucht wird selbst (roam.c).
    wc->sta.ft_enabled = 1;    // 802.11r
}

static void save_last(void)
{
    nvs_handle_t h;
    if (nvs_open("net", NVS_READWRITE, &h) != ESP_OK) return;
    if (nvs_set_blob(h, "last2", &s_last, sizeof(s_last)) == ESP_OK) nvs_commit(h);
    nvs_close(h);
}

void net_remember(void)
{
    wifi_ap_record_t ap;
    if (s_setup || !s_connected || esp_wifi_sta_get_ap_info(&ap) != ESP_OK) return;
    if (s_last.channel == ap.primary && !strcmp(s_last.ssid, g_set.ssid)) return;
    memset(s_last.ssid, 0, sizeof(s_last.ssid));
    strlcpy(s_last.ssid, g_set.ssid, sizeof(s_last.ssid));
    s_last.channel = ap.primary;
    s_last.known = roam_known();
    save_last();
}

// ---------------------------------------------------------------- IP-Schicht
// Eigene Behandlung statt der Standard-Handler von ESP-IDF: Diese werfen die IP-Adresse bei jedem Wechsel weg und holen
// sie neu. Alle APs einer SSID haengen im selben Netz, also bleibt sie, und Ton und Anmeldung laufen einfach weiter.
static esp_err_t ip_check_fn(void *ctx) { dhcp_network_changed_link_up((struct netif *)ctx); return ESP_OK; }

static void netif_start(void)
{
    uint8_t mac[6];
    wifi_netif_driver_t drv = esp_netif_get_io_driver(s_netif);
    if (esp_wifi_get_if_mac(drv, mac) != ESP_OK) return;
    if (esp_wifi_is_if_ready_when_started(drv)) esp_wifi_register_if_rxcb(drv, esp_netif_receive, s_netif);
    esp_wifi_internal_reg_netstack_buf_cb(esp_netif_netstack_buf_ref, esp_netif_netstack_buf_free);
    esp_netif_set_mac(s_netif, mac);
    esp_netif_action_start(s_netif, WIFI_EVENT, WIFI_EVENT_STA_START, NULL);
}

static void netif_link(bool up)
{
    if (up) {
        wifi_netif_driver_t drv = esp_netif_get_io_driver(s_netif);
        if (!esp_wifi_is_if_ready_when_started(drv)) esp_wifi_register_if_rxcb(drv, esp_netif_receive, s_netif);
        if (s_netif_up) {                                 // neuer AP im selben Netz: Adresse behalten
            if (s_ip_ok) {
                esp_wifi_internal_set_sta_ip();
                s_connected = true;
            }
            // im Hintergrund beim DHCP-Server nachfragen, ob sie noch gilt. Die Nachfrage geht an alle und zeigt den
            // Switches gleich, an welchem AP das Bodypack jetzt haengt.
            esp_netif_tcpip_exec(ip_check_fn, esp_netif_get_netif_impl(s_netif));
        } else {
            s_netif_up = true;
            esp_netif_action_connected(s_netif, WIFI_EVENT, WIFI_EVENT_STA_CONNECTED, NULL);
        }
    } else if (s_netif_up) {
        s_netif_up = s_ip_ok = false;
        esp_netif_action_disconnected(s_netif, WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED, NULL);
    }
}

// ---------------------------------------------------------------- Verbinden
static void try_connect(const uint8_t *bssid, uint8_t ch, bool first_ok)
{
    wifi_config_t wc;
    sta_config(&wc);
    if (ch) {
        wc.sta.channel = ch;
        wc.sta.scan_method = WIFI_FAST_SCAN;
    }
    if (bssid) {
        wc.sta.bssid_set = true;
        memcpy(wc.sta.bssid, bssid, 6);
    }
    if (first_ok) wc.sta.threshold.rssi = -75;            // zu schwach: lieber alle Kanaele absuchen
    s_t_try = ms();
    esp_err_t e = esp_wifi_set_config(WIFI_IF_STA, &wc);
    if (e == ESP_OK) e = esp_wifi_connect();
    s_trying = e == ESP_OK;
    if (e != ESP_OK) ESP_LOGW(TAG, "Verbindungsversuch: %s", esp_err_to_name(e));
}

// Auftrag an den Treiber, einen Kanal (oder alle bekannten) kurz nach unserer SSID abzuhoeren
static bool scan(scan_kind_t kind, uint8_t ch, uint32_t mask)
{
    wifi_scan_config_t sc = { .ssid = (uint8_t *)cur_ssid(), .channel = ch, .scan_type = WIFI_SCAN_TYPE_ACTIVE };
    sc.scan_time.active.min = 20;
    sc.scan_time.active.max = 40;
    sc.scan_time.passive = 115;                           // etwas mehr als ein Beacon-Abstand (102 ms)
    sc.home_chan_dwell_time = 30;
    if (!ch) {
        for (int i = 0; i < ROAM_NCH; i++) {
            if (!(mask & (1u << i))) continue;
            const uint8_t c = roam_channel(i);
            if (c > 14) sc.channel_bitmap.ghz_5_channels |= CHANNEL_TO_BIT(c);
            else sc.channel_bitmap.ghz_2_channels |= CHANNEL_TO_BIT(c);
        }
    } else if (roam_is_dfs(ch)) {
        sc.scan_type = WIFI_SCAN_TYPE_PASSIVE;
    }
    s_scan = kind;
    s_scan_ch = ch;
    s_t_scan = ms();
    if (esp_wifi_scan_start(&sc, false) == ESP_OK) return true;
    s_scan = SC_NONE;
    return false;
}

static void scan_finished(void)
{
    const scan_kind_t kind = s_scan;
    const int64_t now = ms();
    wifi_ap_record_t ap, top = { 0 };
    bool have = false;
    while (esp_wifi_scan_get_ap_record(&ap) == ESP_OK) {
        if (strcmp((char *)ap.ssid, cur_ssid())) continue;
        if (s_setup ? ap.authmode != WIFI_AUTH_WPA3_PSK
            : g_set.pass[0] ? (ap.authmode < WIFI_AUTH_WPA2_PSK || ap.authmode == WIFI_AUTH_WPA2_ENTERPRISE)
                          : ap.authmode != WIFI_AUTH_OPEN) continue;
        roam_seen(ap.bssid, ap.primary, ap.rssi, now);
        if (roam_banned(ap.bssid, now)) ap.rssi -= 40;    // nur, wenn sonst keiner da ist
        if (!have || ap.rssi > top.rssi) { top = ap; have = true; }
    }
    esp_wifi_clear_ap_list();
    s_scan = SC_NONE;
    if (kind == SC_LOOK) {
        roam_scan_done(s_scan_ch, now);
    } else if (kind == SC_RECOVER && !s_assoc && !s_scanning && !s_busy && !s_off) {
        s_t_try = now;
        if (have) try_connect(top.bssid, top.primary, false);
        else if (s_setup) return;                         // Box lernt gerade nicht an: gleich noch einmal suchen (tick)
        else try_connect(NULL, 0, false);
    }
}

// Keine Verbindung: der Reihe nach ein AP, der eben noch gut zu hoeren war, dann die bekannten Kanaele, dann alles
static void reconnect(void)
{
    if (s_busy || s_off || s_scanning || s_scan != SC_NONE || s_assoc || !cur_ssid()[0]) return;
    const int step = s_step++;
    s_t_try = ms();
    if (s_setup) {
        scan(SC_RECOVER, 0, SETUP_MASK);
        return;
    }
    if (step == 0) {
        const roam_cand_t *c = roam_best(ms(), 15000);
        if (c) {
            uint8_t b[6];
            memcpy(b, c->bssid, 6);
            const uint8_t ch = c->ch;
            roam_forget(b);                               // klappt es nicht, beim naechsten Mal nicht wieder derselbe
            ESP_LOGI(TAG, "weiter mit AP %02x:%02x auf Kanal %d", b[4], b[5], ch);
            try_connect(b, ch, false);
            return;
        }
    }
    if (step % 2 == 0 && roam_known() && scan(SC_RECOVER, 0, roam_known())) return;
    try_connect(NULL, 0, false);
}

// ---------------------------------------------------------------- Wechsel
static void roam_to(const roam_cand_t *best)
{
    const roam_cand_t cand = *best, *c = &cand;
    memcpy(s_target, cand.bssid, 6);
    wifi_config_t wc;
    sta_config(&wc);
    wc.sta.scan_method = WIFI_FAST_SCAN;
    wc.sta.channel = c->ch;
    wc.sta.bssid_set = true;
    memcpy(wc.sta.bssid, c->bssid, 6);
    ESP_LOGI(TAG, "Wechsel zu AP %02x:%02x, Kanal %d (%d -> %d dBm)", c->bssid[4], c->bssid[5], c->ch, roam_level(), c->rssi);
    s_t_roam = s_t_try = ms();
    esp_wifi_internal_issue_disconnect(WIFI_REASON_BSS_TRANSITION_DISASSOC);
    esp_wifi_set_config(WIFI_IF_STA, &wc);
    esp_wifi_connect();
}

static bool quiet(void) { return !g_talk && rtp_rx_quiet(); }

static void tick(void)
{
    const int64_t now = ms();
    static int n;
    n++;
    if (s_off || s_busy) return;
    if (s_scan != SC_NONE && now - s_t_scan > SCAN_MAX_MS) { s_scan = SC_NONE; esp_wifi_scan_stop(); }
    if (!s_assoc) {
        if (s_t_roam && now - s_t_roam > ROAM_MAX_MS) {   // Wechsel haengt: als Abbruch behandeln
            ESP_LOGW(TAG, "Wechsel fehlgeschlagen");
            roam_ban(s_target, now);
            s_t_roam = 0;
            s_t_drop = now;
            if (s_connected) s_disconnects++;
            s_connected = false;
            esp_wifi_disconnect();                        // es folgt ein Ereignis und damit reconnect()
            s_t_try = now - TRY_MAX_MS + SEC_MS;          // falls nicht: in 1 s selbst
        }
        if (s_netif_up && !s_t_roam && now - s_t_drop > KEEP_IP_MS) netif_link(false);
        if (!s_t_roam && s_scan == SC_NONE && now - s_t_try > (s_setup && !s_trying ? SETUP_GAP_MS : TRY_MAX_MS)) reconnect();
        return;
    }
    if (n % 2 == 0) {
        wifi_ap_record_t ap;
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) roam_rssi(ap.rssi);
    }
    if (!s_roam_on || s_setup || s_last.roam_off || s_scanning || s_scan != SC_NONE || !s_ip_ok) return;
    const roam_cand_t *c = roam_pick(now);
    if (c) { roam_to(c); return; }
    if (esp_get_free_heap_size() < 10000) return;          // RAM knapp: nicht auch noch suchen
    const bool q = quiet();
    const uint8_t ch = roam_next_channel(now, q);
    if (ch && !scan(SC_LOOK, ch, 0)) roam_scan_done(ch, now);                       // Kanal hier nicht erlaubt
    // Neue Kanaele merken, wenn es gerade nicht stoert (Schreiben in den Flash haelt den C5 kurz an)
    if (q && roam_known() != s_last.known && !strcmp(s_last.ssid, g_set.ssid) && now - s_t_save > 60000) {
        s_t_save = now;
        s_last.known = roam_known();
        save_last();
    }
}

static void tick_cb(void *arg)
{
    if (s_tick_wait) return;
    s_tick_wait = true;
    if (esp_event_post(NET_EV, NET_EV_TICK, NULL, 0, 0) != ESP_OK) s_tick_wait = false;
}

static void on_connected(const wifi_event_sta_connected_t *ev)
{
    const int64_t now = ms();
    const bool other = memcmp(s_last_bssid, ev->bssid, 6) != 0;
    if (other && (s_last_bssid[0] | s_last_bssid[1] | s_last_bssid[2])) s_roams++;
    memcpy(s_last_bssid, ev->bssid, 6);
    s_assoc = true;
    s_trying = false;
    s_step = 0;
    s_quick = false;
    if (s_t_roam || (s_netif_up && s_t_drop)) {
        s_roam_ms = (uint32_t)(now - (s_t_roam ? s_t_roam : s_t_drop));
        if (s_roam_ms > s_roam_ms_max) s_roam_ms_max = s_roam_ms;
        ESP_LOGI(TAG, "%s nach %lu ms", s_t_roam ? "Wechsel fertig" : "wieder verbunden", (unsigned long)s_roam_ms);
    }
    s_t_roam = s_t_drop = 0;
    ESP_LOGI(TAG, "verbunden mit %.*s, Kanal %d, AP %02x:%02x:%02x:%02x:%02x:%02x",
             ev->ssid_len, (const char *)ev->ssid, ev->channel,
             ev->bssid[0], ev->bssid[1], ev->bssid[2], ev->bssid[3], ev->bssid[4], ev->bssid[5]);
    roam_connected(ev->bssid, ev->channel, now);
    netif_link(true);
}

static void on_disconnected(const wifi_event_sta_disconnected_t *ev)
{
    const bool was = s_assoc;
    s_assoc = s_trying = false;
    if (s_off || s_busy) {
        s_connected = false;
        s_t_roam = 0;
        netif_link(false);
        return;
    }
    // Teil eines Wechsels (von uns oder vom AP veranlasst, 802.11v): der neue AP folgt sofort
    if (ev->reason == WIFI_REASON_ROAMING || (was && s_t_roam)) {
        if (!s_t_roam) {
            s_t_roam = s_t_try = ms();
            memset(s_target, 0, sizeof(s_target));
        }
        return;
    }
    if (s_t_roam || was) s_t_drop = ms();
    if (s_t_roam && !was) roam_ban(s_target, ms());        // der neue AP hat uns nicht angenommen
    s_t_roam = 0;
    if (s_connected) s_disconnects++;
    s_connected = false;
    if (s_scanning) return;                               // net_scan_list verbindet danach selbst wieder
    ESP_LOGW(TAG, "getrennt (Grund %d), verbinde neu ...", ev->reason);
    if (s_quick) { s_quick = false; s_step = 1; }          // erster Versuch war schon gezielt: jetzt alle Kanaele
    if (s_setup && !was) { s_t_try = ms(); return; }       // abgelehnt oder weg: nach einer Pause weiter (tick)
    reconnect();
}

static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    if (base == NET_EV) {
        if (id == NET_EV_TICK) {
            tick();
            s_tick_wait = false;
        } else if (id == NET_EV_CONNECT) {                // ab hier gehoeren alle Ereignisse zur neuen Einstellung
            s_busy = false;
            s_t_roam = 0;
            s_step = 0;
            s_scan = SC_NONE;
            s_trying = false;
            if (s_setup) {
                roam_reset(0, true, false);
                s_quick = false;
                if (!s_off) reconnect();
                return;
            }
            const bool g5 = g_set.band != BAND_2G, g2 = g_set.band != BAND_5G;
            const bool same = g_set.ssid[0] && !strcmp(s_last.ssid, g_set.ssid);
            roam_reset(same ? s_last.known : 0, g2, g5);
            if (!g_set.ssid[0] || s_off) return;
            s_quick = same && s_last.channel && (s_last.channel > 14 ? g5 : g2);
            if (s_quick) ESP_LOGI(TAG, "zuerst auf Kanal %d", s_last.channel);
            try_connect(NULL, s_quick ? s_last.channel : 0, s_quick);
        } else if (id == NET_EV_KICK) {
            if (!s_assoc && !s_t_roam && s_scan == SC_NONE) reconnect();
        } else if (id == NET_EV_ROAM_NOW) {
            const roam_cand_t *c = roam_best(ms(), 60000);
            if (s_assoc && c && s_scan == SC_NONE) roam_to(c);
            else printf("kein anderer AP bekannt (oder gerade beschaeftigt)\n");
        }
    } else if (base == WIFI_EVENT) {
        if (id == WIFI_EVENT_STA_START) netif_start();
        else if (id == WIFI_EVENT_STA_STOP) {
            s_netif_up = s_ip_ok = s_assoc = s_connected = false;
            esp_netif_action_stop(s_netif, base, id, data);
        }
        else if (id == WIFI_EVENT_STA_CONNECTED) on_connected(data);
        else if (id == WIFI_EVENT_STA_DISCONNECTED) on_disconnected(data);
        else if (id == WIFI_EVENT_SCAN_DONE && s_scan != SC_NONE) scan_finished();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = data;
        snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        esp_wifi_internal_set_sta_ip();
        esp_netif_action_got_ip(s_netif, base, id, data);
        s_ip_ok = true;
        if (s_assoc) s_connected = true;
        ESP_LOGI(TAG, "IP-Adresse: %s", s_ip);
    }
}

esp_err_t net_init(void)
{
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_config_t nc = ESP_NETIF_DEFAULT_WIFI_STA();
    s_netif = esp_netif_new(&nc);
    if (!s_netif) return ESP_ERR_NO_MEM;
    ESP_ERROR_CHECK(esp_netif_attach_wifi_station(s_netif));
    esp_register_shutdown_handler((shutdown_handler_t)esp_wifi_stop);
    esp_netif_set_hostname(s_netif, "nr-bodypack");

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));
    ESP_ERROR_CHECK(esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, on_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(NET_EV, ESP_EVENT_ANY_ID, on_event, NULL));
    ESP_ERROR_CHECK(esp_wifi_set_storage(WIFI_STORAGE_RAM));
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));

    net_set_antenna(g_set.ant_ext);
    nvs_handle_t h;
    if (nvs_open("net", NVS_READONLY, &h) == ESP_OK) {
        size_t n = sizeof(s_last);
        if (nvs_get_blob(h, "last2", &s_last, &n) != ESP_OK || n != sizeof(s_last)) memset(&s_last, 0, sizeof(s_last));
        nvs_close(h);
    }
    s_conn_lock = xSemaphoreCreateMutex();
    if (!s_conn_lock) return ESP_ERR_NO_MEM;
    const esp_timer_create_args_t ta = { .callback = tick_cb, .name = "net" };
    ESP_ERROR_CHECK(esp_timer_create(&ta, &s_timer));
    esp_err_t err = net_connect();
    esp_timer_start_periodic(s_timer, TICK_MS * 1000);
    return err;
}

esp_err_t net_connect(void)
{
    xSemaphoreTake(s_conn_lock, portMAX_DELAY);
    s_busy = true;                                        // endet mit NET_EV_CONNECT in der Ereignis-Task
    esp_wifi_stop();
    s_setup = s_setup_req || !g_set.ssid[0];              // noch kein WLAN gespeichert: von selbst nach der Box suchen
    wifi_config_t wc;
    sta_config(&wc);
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wc));

    wifi_band_mode_t bm = WIFI_BAND_MODE_AUTO;
    if (g_set.band == BAND_5G) bm = WIFI_BAND_MODE_5G_ONLY;
    if (g_set.band == BAND_2G) bm = WIFI_BAND_MODE_2G_ONLY;
    if (s_setup) bm = WIFI_BAND_MODE_AUTO;                // Anlern-Netz auf 2,4 GHz, die WLAN-Liste braucht aber beides

    ESP_ERROR_CHECK(esp_wifi_start());
    esp_err_t err = esp_wifi_set_band_mode(bm);
    if (err != ESP_OK) ESP_LOGW(TAG, "Bandwahl fehlgeschlagen: %s", esp_err_to_name(err));
    // Kein Stromsparen: sonst bis zu 100 ms zusaetzliche Verzoegerung
    esp_wifi_set_ps(WIFI_PS_NONE);

    if (s_setup) {
        ESP_LOGI(TAG, "Anlernen: suche '%s' (von Hand: wifi <ssid> <passwort>)", SETUP_SSID);
    } else {
        ESP_LOGI(TAG, "verbinde mit '%s' (Band: %s) ...", g_set.ssid,
                 g_set.band == BAND_5G ? "5 GHz" : g_set.band == BAND_2G ? "2,4 GHz" : "auto");
    }
    err = esp_event_post(NET_EV, NET_EV_CONNECT, NULL, 0, portMAX_DELAY);       // erst jetzt: Band und Kanal stehen fest
    xSemaphoreGive(s_conn_lock);
    return err;
}

void net_setup(bool on)
{
    s_setup_req = on;
    net_connect();
}

bool net_setup_requested(void) { return s_setup_req; }
bool net_in_setup(void) { return s_setup; }

void net_stop(void)
{
    s_off = true;
    if (s_timer) esp_timer_stop(s_timer);
    esp_wifi_stop();
    s_connected = false;
}

void net_kick(void)
{
    if (!s_off && !s_connected && !s_scanning && cur_ssid()[0]) esp_event_post(NET_EV, NET_EV_KICK, NULL, 0, 0);
}

// ---------------------------------------------------------------- Roaming: Schalter und Anzeige
void net_roam_start(void) { s_roam_on = true; }

void net_roam_set(bool on)
{
    s_last.roam_off = !on;
    save_last();
}

void net_roam_now(void) { esp_event_post(NET_EV, NET_EV_ROAM_NOW, NULL, 0, pdMS_TO_TICKS(100)); }

void net_roam_print(void)
{
    printf("Wechsel zwischen Access Points: %s, Signal %d dBm (Suche ab %d, schnell ab %d)\n",
           s_last.roam_off ? "AUS" : "an", roam_level(), ROAM_LOOK, ROAM_BAD);
    printf("  Wechsel %lu, Abbrueche %lu, letzter Wechsel %lu ms, laengster %lu ms\n", (unsigned long)s_roams,
           (unsigned long)s_disconnects, (unsigned long)s_roam_ms, (unsigned long)s_roam_ms_max);
    printf("  Kanaele des Netzes:");
    for (int i = 0; i < ROAM_NCH; i++) if (roam_known() & (1u << i)) printf(" %d", roam_channel(i));
    printf("\n");
    const roam_cand_t *c;
    for (int i = 0; (c = roam_list(i)) != NULL; i++) {
        printf("  anderer AP %02x:%02x:%02x:%02x:%02x:%02x  Kanal %3d  %4d dBm  vor %lld s\n", c->bssid[0], c->bssid[1],
               c->bssid[2], c->bssid[3], c->bssid[4], c->bssid[5], c->ch, c->rssi, (long long)((ms() - c->t) / 1000));
    }
}

bool net_is_connected(void)
{
    return s_connected;
}

void net_get_info(net_info_t *info)
{
    memset(info, 0, sizeof(*info));
    info->connected = s_connected;
    info->disconnects = s_disconnects;
    info->roams = s_roams;
    info->roam_ms = s_roam_ms;
    strlcpy(info->ip, s_ip, sizeof(info->ip));
    wifi_ap_record_t ap;
    if (!s_connected) return;            // sonst meldet der WLAN-Treiber 10x je Sekunde eine Warnung
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        strlcpy(info->ssid, (char *)ap.ssid, sizeof(info->ssid));
        memcpy(info->bssid, ap.bssid, 6);
        info->rssi = ap.rssi;
        info->channel = ap.primary;
        info->band_5g = ap.primary > 14;
    }
}

int net_scan_list(net_ap_t *out, int max)
{
    s_scanning = true;
    for (int i = 0; i < 30 && s_scan != SC_NONE; i++) vTaskDelay(pdMS_TO_TICKS(20));      // laufendes Abhoeren abwarten
    if (!s_connected) {
        esp_wifi_disconnect();            // ein laufender Verbindungsversuch blockiert sonst den Scan
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    wifi_scan_config_t sc = { .show_hidden = false };
    esp_err_t err = esp_wifi_scan_start(&sc, true);
    int n_out = 0;
    if (err == ESP_OK) {
        uint16_t n = 24;
        wifi_ap_record_t *recs = calloc(n, sizeof(wifi_ap_record_t));
        if (recs) {
            esp_wifi_scan_get_ap_records(&n, recs);
            for (int i = 0; i < n; i++) {
                if (!recs[i].ssid[0] || !strcmp((char *)recs[i].ssid, SETUP_SSID)) continue;
                if (g_set.band == BAND_5G && recs[i].primary <= 14) continue;       // beim Anlernen sind beide Baender an
                if (g_set.band == BAND_2G && recs[i].primary > 14) continue;
                int k;
                for (k = 0; k < n_out; k++) if (!strcmp(out[k].ssid, (char *)recs[i].ssid)) break;
                if (k < n_out) {
                    if (recs[i].rssi > out[k].rssi) { out[k].rssi = recs[i].rssi; out[k].channel = recs[i].primary; }
                    continue;
                }
                if (n_out >= max) continue;
                strlcpy(out[n_out].ssid, (char *)recs[i].ssid, sizeof(out[n_out].ssid));
                out[n_out].rssi = recs[i].rssi;
                out[n_out].channel = recs[i].primary;
                out[n_out].secure = recs[i].authmode != WIFI_AUTH_OPEN;
                n_out++;
            }
            free(recs);
        }
        // nach Signalstaerke sortieren
        for (int i = 1; i < n_out; i++) {
            net_ap_t t = out[i];
            int j = i - 1;
            while (j >= 0 && out[j].rssi < t.rssi) { out[j + 1] = out[j]; j--; }
            out[j + 1] = t;
        }
    } else {
        ESP_LOGW(TAG, "Scan fehlgeschlagen: %s", esp_err_to_name(err));
    }
    s_scanning = false;
    net_kick();
    return n_out;
}

// "Funk einmessen": alle 5-GHz-Kanaele einzeln abhoeren und nur die Kurzwerte behalten (4 Byte je Netz). Ein Suchlauf ueber
// alles wuerde die Netze aller Kanaele gleichzeitig im RAM halten. Dauert ca. 3,5 s, der Ton hat dabei Luecken.
int net_survey(net_sv_t *out, int max)
{
    if (!s_connected || s_setup) return -1;
    s_scanning = true;
    for (int i = 0; i < 30 && s_scan != SC_NONE; i++) vTaskDelay(pdMS_TO_TICKS(20));
    int n = 0;
    for (int i = 0; i < ROAM_NCH && s_connected; i++) {
        const uint8_t ch = roam_channel(i);
        if (ch <= 14) continue;
        wifi_scan_config_t sc = { .channel = ch, .show_hidden = true, .scan_type = WIFI_SCAN_TYPE_PASSIVE };
        sc.scan_time.passive = 120;                       // jeder AP sendet alle 102 ms ein Beacon
        sc.home_chan_dwell_time = 30;
        if (esp_wifi_scan_start(&sc, true) == ESP_OK) {
            wifi_ap_record_t ap;
            while (esp_wifi_scan_get_ap_record(&ap) == ESP_OK) {
                if (ap.primary != ch) continue;           // vom Nachbarkanal heruebergehoert: kommt dort noch
                int k = n;
                if (n < max) n++;
                else {                                    // voll: das schwaechste ersetzen
                    k = 0;
                    for (int j = 1; j < n; j++) if (out[j].rssi < out[k].rssi) k = j;
                    if (out[k].rssi >= ap.rssi) continue;
                }
                static const uint8_t W[6] = { 0, 20, 40, 80, 160, 80 };
                out[k].ch = ap.primary;
                out[k].rssi = ap.rssi < 0 ? ap.rssi : -1;
                out[k].width = (unsigned)ap.bandwidth < 6 ? W[ap.bandwidth] : 0;
                out[k].own = !strcmp((char *)ap.ssid, g_set.ssid) || !strcmp((char *)ap.ssid, SETUP_SSID);
            }
            esp_wifi_clear_ap_list();
        }
        vTaskDelay(pdMS_TO_TICKS(50));                    // dazwischen Ton und Server bedienen
    }
    s_scanning = false;
    net_kick();
    return n;
}

uint32_t net_broadcast_addr(void)
{
    esp_netif_ip_info_t ii;
    if (!s_connected || esp_netif_get_ip_info(s_netif, &ii) != ESP_OK) return 0;
    return ii.ip.addr | ~ii.netmask.addr;
}

void net_get_mac_hex(char out[13])
{
    uint8_t m[6] = { 0 };
    esp_wifi_get_mac(WIFI_IF_STA, m);
    snprintf(out, 13, "%02x%02x%02x%02x%02x%02x", m[0], m[1], m[2], m[3], m[4], m[5]);
}

void net_scan(void)
{
    s_scanning = true;
    for (int i = 0; i < 30 && s_scan != SC_NONE; i++) vTaskDelay(pdMS_TO_TICKS(20));
    wifi_scan_config_t sc = { .show_hidden = false };
    const esp_err_t e = esp_wifi_scan_start(&sc, true);
    s_scanning = false;
    if (e != ESP_OK) {
        printf("Scan fehlgeschlagen\n");
        net_kick();
        return;
    }
    uint16_t n = 30;
    wifi_ap_record_t *recs = calloc(n, sizeof(wifi_ap_record_t));
    if (!recs) { esp_wifi_clear_ap_list(); net_kick(); return; }
    esp_wifi_scan_get_ap_records(&n, recs);
    printf("%-32s %-17s  Kanal  RSSI\n", "SSID", "BSSID");
    for (int i = 0; i < n; i++) {
        printf("%-32s %02x:%02x:%02x:%02x:%02x:%02x  %5d  %4d\n", (char *)recs[i].ssid,
               recs[i].bssid[0], recs[i].bssid[1], recs[i].bssid[2], recs[i].bssid[3],
               recs[i].bssid[4], recs[i].bssid[5], recs[i].primary, recs[i].rssi);
    }
    free(recs);
    net_kick();
}
