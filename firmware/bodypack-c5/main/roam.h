#pragma once
#include <stdbool.h>
#include <stdint.h>

// Wechsel zwischen mehreren Access Points (gleiche SSID): entscheidet, wann welcher Kanal kurz abgehoert wird und wann
// gewechselt wird. Reine Logik ohne ESP-IDF (Test am PC moeglich), die Ausfuehrung liegt in net.c.
// Nur aus einer Task aufrufen (Ereignis-Task). Zeiten in ms.

#define ROAM_LOOK   (-67)          // ab hier nach einem besseren AP suchen
#define ROAM_BAD    (-75)          // ab hier schnell suchen und schon bei kleinerem Vorteil wechseln
#define ROAM_DIFF   8              // so viele dB muss der neue AP besser sein
#define ROAM_DIFF_BAD 5
#define ROAM_NCH    32

typedef struct {
    uint8_t bssid[6];
    uint8_t ch;
    uint8_t n;                     // Messungen in Folge
    int8_t  rssi;                  // geglaettet
    int64_t t;                     // letzte Messung, 0 = frei
} roam_cand_t;

void     roam_reset(uint32_t known, bool g2, bool g5);   // neues Netz: bekannte Kanaele, erlaubte Baender
void     roam_connected(const uint8_t bssid[6], uint8_t ch, int64_t now);
void     roam_rssi(int rssi);                            // laufend, alle ~200 ms
int      roam_level(void);                               // geglaettetes Signal
uint8_t  roam_next_channel(int64_t now, bool quiet);     // 0 = jetzt nichts abhoeren. quiet: gerade kein Ton, eine Luecke stoert nicht
void     roam_seen(const uint8_t bssid[6], uint8_t ch, int rssi, int64_t now);
void     roam_scan_done(uint8_t ch, int64_t now);
const roam_cand_t *roam_pick(int64_t now);               // lohnt sich ein Wechsel? NULL = bleiben
const roam_cand_t *roam_best(int64_t now, int max_age);  // bester anderer AP (nach Abbruch), NULL = keiner
void     roam_forget(const uint8_t bssid[6]);
void     roam_ban(const uint8_t bssid[6], int64_t now);   // hat uns nicht angenommen: eine Weile nicht mehr versuchen
bool     roam_banned(const uint8_t bssid[6], int64_t now);
void     roam_learn(uint8_t ch);                         // Kanal gehoert zum Netz (Nachbarliste des AP)
uint32_t roam_known(void);
bool     roam_is_dfs(uint8_t ch);                        // Kanal darf nur lauschend abgehoert werden
uint8_t  roam_channel(int i);                            // i-tes Bit der Maske -> Kanal
const roam_cand_t *roam_list(int i);                     // fuer die Anzeige, NULL = Ende
