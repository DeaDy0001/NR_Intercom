#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"

// UART-Verbindung zum ESP32-C5 (Funk + Audio), Protokoll siehe firmware/bodypack-c5/main/link.h
// Gemeinsam fuer beide Displays (Pins je Projekt in Kconfig: CONFIG_NRD_LINK_TX / _RX):
//   AMOLED 1,91" (display-s3):   GPIO4  = TX -> C5 GP3,   GPIO10 = RX <- C5 GP2
//   LCD 2,8" (display-28b):      TXD (GPIO43) -> C5 GP3,  RXD (GPIO44) <- C5 GP2
//   GND gemeinsam

typedef struct {
    bool  online;          // in den letzten 2,5 s Daten vom C5 empfangen
    bool  have_settings;
    // Einstellungen (S-Zeile)
    int   mode, mic, pga, boost, vol, side, gate, band, ant, codec, kbps, frame, jb, latch, rxgain;
    // Live-Werte (L-Zeile)
    float jack_db, board_db, peak_db, out_db, gate_gain_db;
    bool  talk, codec_ok, wifi;
    int   chg;             // Lader der Traegerplatine: 0 unbekannt/kein Netz, 1 laedt, 2 voll, 3 laedt nicht, 4 Temperaturfuehler, 5 Fehler
    int   ichg_ma;         // Ladestrom
    int   upd;             // Update des C5 ueber WLAN: Prozent, -1 = keines
    int   power;           // 1 an, 2 aus (Taste noch gedrueckt), 3 aus; 0 = aeltere C5-Firmware, kennt es nicht
    int   rssi, channel;
    bool  band_5g;
    uint32_t clips;        // Millisekunden mit uebersteuertem Mikrofon seit Start des C5
    uint32_t xruns;        // I2S-Aussetzer am C5
    char  ip[16];
    char  ssid[33];
    uint32_t lines;        // empfangene Zeilen (Diagnose)
    uint32_t bytes;        // empfangene Bytes (Diagnose: Bytes ohne Zeilen = falsche Baudrate / Stoerung)
    // Intercom-Einstellungen (S-Zeile)
    int   com_on, com_port;
    char  com_host[48];
    char  com_pin[16];
    char  wifi_ssid[33];   // eingestellte SSID
    // Intercom-Status (N-Zeile)
    int   com_state;       // 0 aus, 1 kein WLAN, 2 suche Server, 3 PIN falsch, 4 verbunden, 5 Fehler
    int   com_nch;
    uint32_t com_rev;
    char  com_ip[16];
    char  com_user[32];
    char  com_msg[48];
    int   com_has_pw;      // Benutzer hat ein Passwort: 1 ja, 0 nein, -1 unbekannt (Server zu alt)
    int   com_uid;         // Benutzer-ID, -1 unbekannt
    char  com_role[24];    // Rolle (leer = unbekannt)
    bool  com_pin_set;     // am C5 ist eine PIN eingetragen
    int   com_pair;        // Schritt beim Anlernen, PAIR_*
    char  com_code[5];     // vierstelliger Code dazu, leer = keiner
    // Diagnose der Verbindung zum C5
    uint32_t link_lost;    // wie oft 2,5 s lang nichts kam
    uint32_t gap_max_ms;   // laengste Pause zwischen zwei Zeilen
    uint32_t bad_lines;    // zu lange (verstuemmelte) Zeilen
} c5_state_t;

#define LINK_MAX_CH   16
#define LINK_MAX_AP   16
#define LINK_MAX_MEM  20

// Zustand eines Teilnehmers (wie COM_MEM_* im C5 und "flags" im Device-Gateway)
#define MEM_SPEAKING  1    // spricht gerade in diesem Kanal
#define MEM_MIC_MUTED 2    // Mikrofon in diesem Kanal zu
#define MEM_HS_MUTED  4    // Headset stumm
#define MEM_ME        8    // dieses Geraet
#define MEM_DEVICE    16   // Bodypack / Geraet

typedef struct {
    char    name[24];
    uint8_t flags;
} link_member_t;

typedef struct {
    int  id;               // Kanal-ID am Server, -1 = C5-Firmware zu alt
    char name[24];
    bool joined, talk;
    int  volume;           // 0..100
    int  talkers;          // andere, die gerade sprechen
    int  count;            // Teilnehmer im Kanal, -1 = unbekannt (Server oder C5 zu alt)
    char speaker[24];      // wer gerade spricht (ein anderer), leer = niemand oder unbekannt
    int  direct;           // Direktverbindung: 0 nein, 1 eigener Knopf, 2 ich werde gerufen
    bool reply;            // Direktverbindung: Gerufene duerfen antworten
    char with[40];         // Direktverbindung: die anderen Teilnehmer ("Anna, Tom")
} link_channel_t;

// Eigene Direkt-Knoepfe (wie com_direct_t im C5)
#define LINK_MAX_DIRECT 24
#define LINK_DIRECT_TGT 8
typedef struct {
    int  id;               // 0 = neu
    char name[32];
    int  key;              // Bodypack-Taste 1..9, 0 = keine
    bool toggle;           // false = halten, true = umschalten
    bool active;
    int  reply, isolate;   // 1/0, -1 = unbekannt (Server liefert es nicht)
    int  duck;             // 0..100, -1 = unbekannt
    int  nt;               // Personen, -1 = unbekannt
    int  targets[LINK_DIRECT_TGT];
} link_direct_t;

// Kanaele auf den Tasten am Bodypack (wie keymap.h im C5): druecken = in alle hineinsprechen
#define LINK_MAX_KEYS 9
#define LINK_KEY_CH   8
typedef struct {
    int  n;                // Zahl der Kanaele, 0 = keine
    bool toggle;           // false = halten, true = umschalten
    bool active;           // spricht gerade
    int  color;            // LED-Farbe 0..9, 0 = automatisch (Liste in keymap.h)
    int  id[LINK_KEY_CH];  // Kanal-IDs
} link_key_t;

#define LINK_MAX_USERS 50
typedef struct {
    int  id;
    char name[32];
} link_user_t;

typedef struct {
    char ssid[33];
    int  rssi, channel;
    bool secure;
} link_ap_t;

// Externe Ein-/Ausgaenge am Server-PC (Audio-I/O), wie com_in_t / com_out_t im C5
#define LINK_MAX_IO 16
typedef struct {
    char name[24];
    bool on;               // ich hoere diesen Eingang
    int  vol;              // 0..100
    int  st;               // 0 bereit, 1 Geraet am Server fehlt / Fehler, 2 deaktiviert
} link_in_t;

typedef struct {
    char name[24];
    bool talk;             // ich spreche gerade auf diesen Ausgang
    int  vol;              // eigene Lautstaerke 0..200 (100 = normal)
    int  st;
    char busy[24];         // ein anderer spricht gerade darauf, sonst leer
} link_out_t;

enum { COM_ST_OFF, COM_ST_NOWIFI, COM_ST_SEARCH, COM_ST_PIN, COM_ST_ONLINE, COM_ST_ERROR,
       COM_ST_NOPIN,      // abgemeldet, wartet auf die PIN
       COM_ST_PASSWORD,   // PIN stimmt, Passwort fehlt oder ist falsch
       COM_ST_INUSE,      // mit der PIN ist schon ein anderes Bodypack angemeldet (com_msg = dessen Name)
       COM_ST_REPLACED,   // ein anderes Bodypack hat uebernommen (com_msg = dessen Name)
       COM_ST_PAIR };     // Anlernen: holt die WLAN-Daten von der Box (com_pair, com_code)
// Schritte beim Anlernen (com_pair_t im C5)
enum { PAIR_NONE, PAIR_SEARCH, PAIR_SERVER, PAIR_WAIT, PAIR_REJECTED, PAIR_OLD, PAIR_ERROR };

esp_err_t link_init(void);
void      link_get(c5_state_t *st);
void      link_set(const char *name, int value);   // Einstellung am C5 setzen
void      link_talk(bool on);
int       link_get_channels(link_channel_t *out, int max, uint32_t *gen);   // gen aendert sich mit jeder neuen Liste
void      link_channel(int idx, const char *cmd, int value);              // join | leave | talk | vol
// Teilnehmerliste: der C5 schickt sie nur fuer den am Display hervorgehobenen Kanal.
void      link_select(int idx);                                           // -1 = kein Kanal hervorgehoben
// Externe Ein-/Ausgaenge. Liefert false, solange der Server keine liefert (*gen aendert sich mit jeder neuen Liste).
bool      link_get_io(link_in_t *in, int *nin, link_out_t *out, int *nout, uint32_t *gen);
void      link_io(const char *cmd, int idx, int value);                   // in | invol | out | outvol
// Kurze Meldungen vom C5 (z. B. "Kein Recht fuer diesen Ausgang"): einmal abholen, dann leer
bool      link_take_note(char *out, size_t max);
// Taster des Drehgebers, der im Testaufbau am C5 haengt (GP7): der C5 meldet "K 1" / "K 0"
void      link_on_key(void (*cb)(bool down));
// Liefert die Zahl der Teilnehmer, -1 = Liste noch nicht da. *supported = false: der Server liefert keine.
int       link_get_members(link_member_t *out, int max, bool *supported);
// Direkt-Knoepfe. Liefert false, solange der Server keine liefert (*gen aendert sich mit jeder neuen Liste).
bool      link_get_direct(link_direct_t *out, int *n, uint32_t *gen);
void      link_direct_press(int id, bool down);                           // wie eine Taste druecken / loslassen
void      link_direct_save(const link_direct_t *d);                       // anlegen (id 0) oder aendern
void      link_direct_delete(int id);
void      link_direct_key(int id, int key);                              // nur die Taste umhaengen (0 = keine)
// Kanaele auf den Tasten, out[0] = Taste 1. Liefert false, solange der C5 keine schickt (Firmware zu alt).
bool      link_get_keys(link_key_t out[LINK_MAX_KEYS], uint32_t *gen);
void      link_key_set(int key, const link_key_t *k);                     // belegen, n = 0: leeren
void      link_key_color(int key, int color);                             // LED-Farbe
void      link_key_press(int key, bool down);                             // wie die Taste am Bodypack
void      link_users_request(void);                                       // Personenliste neu holen
int       link_get_users(link_user_t *out, int max, bool *ok);            // -1 = noch keine Antwort
void      link_scan(void);                                                // WLAN-Suche am C5 starten
bool      link_scan_busy(void);
int       link_get_scan(link_ap_t *out, int max);
void      link_wifi(const char *ssid, const char *pass);
void      link_com(bool on, int port, const char *host, const char *pin);
void      link_login(const char *pin, const char *password);              // anmelden (Passwort optional, "" = keins)
void      link_login_force(void);                                         // trotzdem anmelden, das andere Bodypack abmelden
void      link_pair(bool on);                                             // Anlernen an der Box starten / abbrechen
void      link_logout(void);                                              // abmelden, PIN vergessen
void      link_profile(const char *field, const char *value);             // name | pin | password | nopassword

typedef struct {
    char ip[16];
    int  port;
    char name[24];
    char project[32];
} link_server_t;

#define LINK_MAX_SRV 6
void      link_discover(void);                                            // NR_Com-Server im Netz suchen
bool      link_discover_busy(void);
int       link_get_servers(link_server_t *out, int max);
