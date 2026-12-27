#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

// Intercom-Client fuer das NR_Com Device-Gateway (docs/device-gateway-api.md):
// HTTP/JSON fuer Login, Kanalliste (Long-Poll) und Befehle, Audio per RTP/Opus ueber rtp.c.

typedef enum {
    COM_OFF = 0,       // ausgeschaltet (g_set.com_on = 0)
    COM_NO_WIFI,       // wartet auf WLAN
    COM_SEARCH,        // Server wird gesucht / antwortet nicht
    COM_PIN_WRONG,     // Login abgelehnt
    COM_ONLINE,        // angemeldet, Kanalliste aktuell
    COM_ERROR,         // sonstiger Fehler (siehe msg)
    COM_NO_PIN,        // abgemeldet: keine PIN eingetragen, wartet auf die Eingabe am Display
    COM_PASSWORD,      // PIN stimmt, der Benutzer hat aber ein Passwort: fehlt oder falsch (siehe msg)
    COM_IN_USE,        // mit der PIN ist schon ein anderes Bodypack angemeldet (msg = dessen Name), wartet auf "ja"
    COM_REPLACED,      // ein anderes Bodypack hat uebernommen (msg = dessen Name), meldet sich NICHT von selbst an
    COM_PAIR,          // Anlernen: holt die WLAN-Daten von der Box (com_status_t.pair und .code)
} com_state_t;

typedef enum {
    PAIR_NONE = 0,
    PAIR_SEARCH,       // sucht das Anlern-Netz: an der Box "Bodypacks anlernen" antippen
    PAIR_SERVER,       // im Anlern-Netz, sucht den Server
    PAIR_WAIT,         // Code steht an der Box, wartet auf "Zulassen"
    PAIR_REJECTED,     // an der Box abgelehnt
    PAIR_OLD,          // Server kennt das Anlernen nicht
    PAIR_ERROR,        // Server nimmt die Anfrage nicht an (siehe msg)
} com_pair_t;

#define COM_MAX_CH   16
#define COM_MAX_MEM  20      // Teilnehmer des beobachteten Kanals, die gemerkt und ans Display geschickt werden
#define COM_NAME_LEN 24

// Zustand eines Teilnehmers (Feld "flags" der Gateway-Antwort, siehe docs/device-gateway-api.md)
#define COM_MEM_SPEAKING  1  // spricht gerade in diesem Kanal (gruener Punkt)
#define COM_MEM_MIC_MUTED 2  // Mikrofon in diesem Kanal zu
#define COM_MEM_HS_MUTED  4  // Headset stumm (hoert diesen Kanal nicht)
#define COM_MEM_ME        8  // das ist dieses Geraet
#define COM_MEM_DEVICE    16 // Bodypack / Geraet (kein Browser)

typedef struct {
    char    name[COM_NAME_LEN];
    uint8_t flags;
} com_member_t;

typedef struct {
    int     id;
    char    name[COM_NAME_LEN];
    bool    joined;
    bool    talk;
    uint8_t volume;     // 0..100
    uint8_t talkers;    // andere, die gerade in diesem Kanal sprechen
    int16_t count;      // Teilnehmer im Kanal (mit diesem Geraet), -1 = Server liefert die Zahl nicht
    char    speaker[COM_NAME_LEN];   // wer gerade spricht (ein anderer), leer = niemand oder Server zu alt
    uint8_t direct;     // Direktverbindung: 0 nein (normaler Kanal), 1 eigener Knopf (owner), 2 ich werde gerufen (target)
    bool    reply;      // Direktverbindung: Gerufene duerfen antworten
    char    with[32];   // Direktverbindung: die anderen Teilnehmer, mit ", " getrennt (gekuerzt)
} com_channel_t;

// Direkt-Knoepfe (eigene Knoepfe des Benutzers, "&direct=1" in /state)
#define COM_DIRECT_BASE 800000000     // Kanal-IDs ab hier sind aktive Direktverbindungen
#define COM_MAX_DIRECT  24
#define COM_DIRECT_TGT  8
typedef struct {
    int     id;                       // 0 = neu (beim Speichern)
    char    name[32];
    int8_t  key;                      // Bodypack-Taste 1..9, 0 = keine
    uint8_t toggle;                   // 0 = halten (ptt), 1 = umschalten (toggle)
    uint8_t active;
    int8_t  reply, isolate;           // 1/0, -1 = unbekannt (Server liefert es nicht)
    int8_t  duck;                     // Absenkung der anderen Kanaele beim Gerufenen 0..100, -1 = unbekannt
    uint8_t nt;                       // Zahl der Personen, 255 = unbekannt
    int     targets[COM_DIRECT_TGT];  // Benutzer-IDs
} com_direct_t;

// Externe Ein-/Ausgaenge am Server-PC (Audio-I/O: Dante, USB-Interface, Line-In, Lautsprecher)
#define COM_MAX_IO 16

typedef struct {
    int     id;
    char    name[COM_NAME_LEN];
    bool    on;         // ich hoere diesen Eingang
    uint8_t vol;        // 0..100
    uint8_t st;         // 0 bereit, 1 Geraet am Server fehlt / Fehler, 2 vom Admin deaktiviert
} com_in_t;

typedef struct {
    int     id;
    char    name[COM_NAME_LEN];
    bool    talk;       // ich spreche gerade auf diesen Ausgang
    uint8_t vol;        // eigene Lautstaerke 0..200 (100 = normal)
    uint8_t st;
    char    busy[COM_NAME_LEN];   // ein anderer spricht gerade darauf, sonst leer
} com_out_t;

typedef struct {
    com_state_t state;
    char        server_ip[16];
    char        user[32];
    char        msg[48];
    int         nch;
    uint32_t    rev;    // aendert sich bei jeder neuen Kanalliste
    int         nin, nout;   // externe Ein-/Ausgaenge
    uint32_t    io_rev;      // aendert sich nur, wenn sich an den Ein-/Ausgaengen etwas aendert
    bool        io_ok;       // der Server liefert Ein-/Ausgaenge ("io" in /state)
    int         user_id;     // -1 = unbekannt
    int         has_pw;      // Benutzer hat ein Passwort: 1 ja, 0 nein, -1 unbekannt (Server zu alt)
    char        role[24];    // Rolle des Benutzers (leer = unbekannt)
    int         ndirect;     // eigene Direkt-Knoepfe
    bool        dir_ok;      // der Server liefert Direkt-Knoepfe ("direct" in /state)
    uint32_t    dir_rev;     // aendert sich nur, wenn sich an den Knoepfen etwas aendert
    uint8_t     pair;        // com_pair_t
    char        code[5];     // Code fuers Anlernen, bei jedem Start neu, leer = noch keiner
} com_status_t;

#define COM_HOST_AUTO "auto"          // Server automatisch suchen (Broadcast, dann nr-com.local)
#define COM_DISC_PORT 3010            // UDP-Port der Server-Suche

typedef struct {
    char     ip[16];
    uint16_t port;                    // HTTP-Port des Gateways
    char     name[24];
    char     project[32];
} com_server_t;

esp_err_t com_init(void);
int       com_discover(com_server_t *out, int max, int ms);   // blockiert ms Millisekunden
void      com_stop(int ms);                         // Geraet geht aus: abmelden (wartet hoechstens ms), dann Ruhe
void      com_restart(void);                        // nach Aenderung von Host/Port/PIN/Ein-Aus
// Eigenes Profil am Server aendern (POST /device/v1/profile): field = "name" | "pin" | "password" | "nopassword".
// Laeuft im Hintergrund, das Ergebnis kommt als Meldung ans Display.
void      com_profile(const char *field, const char *value);
void com_pair(bool on);             // Anlernen starten (auch mit gespeichertem WLAN) / abbrechen
void com_force(void);               // trotzdem anmelden: das andere Bodypack mit derselben PIN abmelden
void com_logout(void);              // PIN/Passwort sind schon geloescht: sofort "abgemeldet", dann am Server abmelden
void      com_get_status(com_status_t *st);
int       com_get_channels(com_channel_t *out, int max);
bool      com_get_channel(int idx, com_channel_t *out);       // ein Kanal (ohne grosses Feld auf dem Stack)
// Teilnehmerliste: der Server schickt sie nur fuer EINEN Kanal, den das Geraet "beobachtet" (spart RAM und Daten).
void      com_watch(int idx);                       // Kanal beobachten, -1 = keinen. Darf oft aufgerufen werden.
int       com_get_members(int idx, com_member_t *out, int max);   // -1 = fuer diesen Kanal (noch) keine Liste da
bool      com_online(void);
// Befehle an den Server (asynchron). idx = Position in der Kanalliste.
void      com_join(int idx, bool join);
void      com_talk(int idx, bool on);
void      com_volume(int idx, int value);
void      com_talk_all(bool on);                    // Talk in allen betretenen Kanaelen (S3 Talk)
bool      com_channel_state(int id, bool *joined, bool *talk);   // Kanal nach Server-ID, false = gibt es nicht
void      com_talk_id(int id, bool on);             // wie com_talk, aber nach Server-ID
// Externe Ein-/Ausgaenge. idx = Position in der jeweiligen Liste.
bool      com_get_in(int idx, com_in_t *out);
bool      com_get_out(int idx, com_out_t *out);
void      com_io(const char *cmd, int idx, int value);   // "in" 0|1, "invol" 0..100, "out" 0|1, "outvol" 0..200
// Direkt-Knoepfe
bool      com_get_direct(int idx, com_direct_t *out);
bool      com_key(int key, bool down);              // Bodypack-Taste 1..9: true = ein Direkt-Knopf liegt darauf
bool      com_key_direct(int key);                  // liegt ein Direkt-Knopf auf dieser Taste?
bool      com_key_active(int key);                  // ... und laeuft seine Verbindung gerade?
void      com_direct_press(int id, bool down);      // Knopf direkt ausloesen (Display), wie eine Taste
void      com_direct_save(const com_direct_t *d);   // anlegen (id 0) oder aendern, Ergebnis als Meldung
void      com_direct_delete(int id);
void      com_direct_key(int id, int key);              // nur die Taste umhaengen (0 = keine), Rest bleibt am Server
void      com_users_request(void);                  // Personenliste holen, geht zeilenweise ans Display
const char *com_state_name(com_state_t s);
