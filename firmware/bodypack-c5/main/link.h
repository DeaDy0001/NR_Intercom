#pragma once
void link_print_stats(void);   // Statistik der Verbindung zum Display (Konsole "status")
#include "esp_err.h"

// UART-Verbindung zum ESP32-S3-Display (Textzeilen, 115200 Baud, 8N1)
//
// S3 -> C5:  GET                 alle Einstellungen schicken
//            SET <name> <wert>   Einstellung setzen (wird sofort angewendet, 2 s spaeter gespeichert)
//            SET off 0|1|2|3     Ein/Aus-Taste, siehe power.h (keine Einstellung, wird nicht gespeichert)
//            TALK 0|1            Sprechen aus/an
//            CH <i> join|leave|talk|vol <wert>   Kanal bedienen (i = Position in der Kanalliste)
//            CHSEL <i>           Kanal am Display hervorgehoben (-1 = keiner): dessen Teilnehmer mitschicken
//            PAIR 1|0            WLAN-Daten von der Box holen ("Bodypacks anlernen") / abbrechen
//            CHGET, SCAN, WIFI, COM, DISC   Kanalliste, WLAN-Suche, WLAN setzen, Server setzen, Server suchen
//            IO in|invol|out|outvol <i> <wert>   externen Ein-/Ausgang bedienen;  IOGET = Liste neu schicken
//            LOGIN <pin hex> <pw hex> / LOGOUT    anmelden (PIN, optional Passwort) / abmelden (PIN vergessen)
//            PROF name|pin|password|nopassword <wert hex>   eigenes Profil am Server aendern (Ergebnis als T-Zeile)
//            KEYCH <k> <m> <ids|->   Taste k mit Kanaelen belegen (m = umschalten, IDs mit Komma, - = leeren)
//            KEYCOL <k> <0..9>   LED-Farbe der Taste, 0 = automatisch (Liste in keymap.h)
//            KEYP <k> <1|0>      Kanaltaste am Display gedrueckt / losgelassen
// C5 -> S3:  N st= ... pw= uid= role=<hex> pin=   Intercom-Status, Benutzer hat Passwort, ID, Rolle, PIN eingetragen
//                 pp=<Schritt> pc=<Code>          Anlernen: com_pair_t und der vierstellige Code (com.h)
//            K 1 / K 0           Taster des Drehgebers (GP7) gedrueckt / losgelassen
//            AI i= o= v= st= n=<hex>            ein externer Eingang (hoeren, Lautstaerke, Zustand, Name)
//            AO i= t= v= st= b=<hex> n=<hex>    ein externer Ausgang (Talk, Lautstaerke, Zustand, wer spricht, Name)
//            AE i=<Anzahl> o=<Anzahl> ok=<1: Server liefert Ein-/Ausgaenge>
//            T <hex>             kurze Meldung fuers Display (z. B. Befehl vom Server abgelehnt)
// C5 -> S3:  S name=wert ...     Einstellungen (nach GET, nach jeder Aenderung und alle 5 s)
//            L name=wert ...     Live-Werte alle 100 ms (Pegel, WLAN, Talk, Codec, Lader, pw = 1 an / 2, 3 aus,
//                                upd = Prozent eines C5-Updates ueber WLAN, -1 = keines)
//            N st=.. nch=..      Intercom-Status (1 Hz)
//            Q k= m= a= c= t=<ids>  Kanaele auf einer Taste, a = spricht gerade, c = LED-Farbe; danach QE
//            C i= id= j= t= v= a= m= n=<hex> s=<hex>   ein Kanal: betreten, Talk, Lautstaerke, Zahl der Sprecher,
//                                Zahl der Teilnehmer (-1 = unbekannt),
//                                Name, Name des Sprechers ("-" = niemand);  danach CE n=<Anzahl>
//            M c=<Kanal> i=<Nr> f=<Zustand> n=<hex>   ein Teilnehmer des hervorgehobenen Kanals;
//                                danach ME c= n=<Anzahl> ok=<1: Server liefert Teilnehmer>
//                                Zustand: 1 spricht, 2 Mikro zu, 4 Headset stumm, 8 dieses Geraet, 16 Bodypack
//
// Namen: mode mic pga boost vol side gate band ant codec kbps frame jb latch
esp_err_t link_init(void);
void      link_s3_ota(const char *url);   // S3-Update anstossen: URL + WLAN-Zugang an den S3
