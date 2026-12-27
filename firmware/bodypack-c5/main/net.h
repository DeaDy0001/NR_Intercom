#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

typedef struct {
    bool     connected;
    char     ip[16];
    char     ssid[33];
    uint8_t  bssid[6];
    int8_t   rssi;
    uint8_t  channel;
    bool     band_5g;
    uint32_t disconnects;
    uint32_t roams;
    uint32_t roam_ms;     // Dauer des letzten Wechsels
} net_info_t;

esp_err_t net_init(void);
esp_err_t net_connect(void);              // nutzt g_set.ssid / g_set.pass / g_set.band
void      net_stop(void);                 // Funk aus (Geraet ausgeschaltet, laedt nur noch)
void      net_kick(void);                 // Sicherheitsnetz: Verbindungsversuch neu anstossen
void      net_remember(void);             // Kanal des WLANs merken: der naechste Start sucht zuerst dort
void      net_get_info(net_info_t *info);
bool      net_is_connected(void);
void      net_set_antenna(bool external);
void      net_scan(void);
void      net_roam_start(void);           // ab jetzt Umgebung abhoeren und zum besseren AP wechseln
void      net_roam_set(bool on);          // dauerhaft an/aus
void      net_roam_now(void);             // Test: zum besten anderen AP wechseln
void      net_roam_print(void);

typedef struct {
    char    ssid[33];
    int8_t  rssi;
    uint8_t channel;
    uint8_t secure;       // 1 = Passwort noetig
} net_ap_t;

int       net_scan_list(net_ap_t *out, int max);   // blockiert 2-4 s, staerkster AP je SSID, sortiert
void      net_get_mac_hex(char out[13]);
uint32_t  net_broadcast_addr(void);                // gerichtete Broadcast-Adresse des WLANs (Netzwerk-Byteorder), 0 = keine

// Anlernen: Verbindung mit dem Anlern-Netz der Box ("NR-Setup"), dort holt com.c die WLAN-Daten. Ohne gespeichertes WLAN
// geschieht das von selbst.
void      net_setup(bool on);                      // true: Anlernen auch mit gespeichertem WLAN, false: zurueck ins eigene WLAN
bool      net_setup_requested(void);
bool      net_in_setup(void);

typedef struct { uint8_t ch; int8_t rssi; uint8_t width; uint8_t own; } net_sv_t;      // width in MHz, 0 = unbekannt
int       net_survey(net_sv_t *out, int max);      // blockiert ca. 3,5 s, -1 = nicht verbunden
