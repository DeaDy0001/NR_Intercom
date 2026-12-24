#pragma once
#include <stdbool.h>
#include "esp_err.h"

// Updates ueber WLAN (OTA), gesteuert vom Werkzeug NR-Intercom.bat (tools/nrtool.py):
//   UDP 3011  "NRBP?"                          -> Antwort JSON: Name, MAC, IP, Versionen C5/S3, Intercom-Benutzer
//   UDP 3011  "NRBP_OTA <code> <c5|s3> <url>"  -> Update starten, Fortschritt als JSON an den Absender
// C5: startet zuerst neu in den Update-Modus (nur WLAN, sonst reicht der RAM nicht), laedt das Programm per HTTP in den
//     freien OTA-Bereich (3 Versuche) und startet wieder neu, auch nach einem Fehler. Startet die neue Version
//     nicht sauber (kein WLAN innerhalb 90 s), springt der Bootloader auf die alte zurueck.
// S3: der C5 schickt URL und WLAN-Zugang ueber die UART, der S3 laedt selbst.
#define OTA_UDP_PORT 3011

bool        ota_mode_begin(void);            // ganz am Anfang von app_main: true = dieser Start ist nur fuer ein Update
bool        ota_mode(void);
int         ota_c5_progress(void);           // -1 = kein Update des C5, sonst Prozent
esp_err_t   ota_init(void);
void        ota_s3_line(const char *line);   // Zeile "O ..." vom S3 (Fortschritt) bzw. "V ..." (Version)
const char *ota_s3_version(void);
unsigned    ota_stack_free(void);            // kleinster freier Stack des Update-Tasks in Byte
