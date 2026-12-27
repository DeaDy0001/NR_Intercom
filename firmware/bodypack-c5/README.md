# Bodypack-Firmware ESP32-C5

Dieselbe Datei läuft auf der **Trägerplatine** und im **Testaufbau**. Beim Start sucht der C5 den Baustein U10 (I2C 0x20):
gefunden = Trägerplatine, sonst Testaufbau mit WM8960-Board.

## Trägerplatine in Betrieb nehmen

> Stand 23.12.2026 auf der echten Platine: U10, Codec (ADC und DAC laufen) und Lader antworten, VSYS 3,66 V.
> Noch offen: Verbindung zum Display, Ton, Akkubetrieb. Ohne Akku nahm der Lader nur 500 mA (am D+/D− hängt auch der Hub, das stört seine Erkennung).
> Seit 23.12. stellt der C5 den Eingang selbst ein: 900 mA am PC, 1500 mA am Netzteil. `c5 platine` zeigt auch den Grund des letzten Neustarts.
>
> **Verbindung zum Display:** RXD und TXD sind auf der Platine V1 gegenüber dem Display vertauscht. Der C5 sendet dort deshalb auf GP3 und
> hört auf GP2 (nach 7 s ohne Antwort probiert er die andere Richtung). `c5 platine` zeigt „Display: verbunden“.

1. **Akku und Headset noch nicht anstecken.** USB nur von Laptop, USB-Hub oder einfachem 5-V-Netzteil: Bis die neue Firmware
   läuft, kann der Lader U3 von Schnellladegeräten 9/12 V anfordern, U1 und U2 vertragen das nicht.
2. **Neuer, leerer C5:** Er startet ohne Programm ständig neu, sein COM-Port verschwindet dabei immer wieder. Deshalb einmal
   einzeln aufspielen: C5 von der Platine nehmen, **BOOT** halten, sein eigenes USB-Kabel anstecken, BOOT loslassen, dann
   `c5 update`. Danach Kabel ab- und wieder anstecken. WLAN und Zugangsdaten sind neu einzugeben (sie liegen im C5).
3. Das Display ebenso einzeln über seine eigene USB-Buchse: `lcd update`. Danach zuerst nur den C5, dann beide auf die Platine
   stecken. Die USB-Buchse der Platine verbindet beide (R63 muss entfernt sein), spätere Updates gehen darüber mit `update`.
   Ohne Akku nimmt der Lader am Laptop nur etwa 500 mA. Fallen beide Ports immer wieder weg, reicht das vermutlich nicht.
4. `c5 platine` zeigt Spannungen, Lader, Codec und Tasten.

| Befehl | Wirkung |
|---|---|
| `c5 platine` | Selbsttest: U10, Tasten, Schalter, Codec U9, Lader U3, Spannungen |
| `c5 p48 on` / `off` | Phantomspeisung 48 V, nach jedem Start aus |
| `c5 motor` | Vibrationsmotor 0,3 s |
| `c5 aus` | Gerät ausschalten (nur ohne USB) |
| `c5 reg <seite> <register> [wert]` | Codec-Register lesen oder schreiben |

- **Update über WLAN:** Der C5 startet dafür neu und läuft nur mit WLAN und Display-Verbindung. Neben Ton und Intercom reicht der RAM nicht:
  Das WLAN bekam keinen Speicher für seine Sendepakete, die Anfrage kam erst nach 10 s oder gar nicht am Server an. 3 Versuche, danach
  startet er immer wieder normal. Das Display zeigt den Fortschritt. Fehlermeldungen nennen freien RAM und größten Block. Code: `main/ota.c`.
- **Ein/Aus (S1):** kurz drücken = Touch sperren. **5 s halten = ausschalten** (Rückwärts-Zähler am Display, früher loslassen bricht ab).
  - Im Akkubetrieb ist das Gerät dann ganz aus. Einschalten: etwa 2 s drücken, oder USB anstecken.
  - Mit USB oder Station gehen Ton, Funk und Tasten-LEDs aus, der Akku lädt weiter. Das Display zeigt nur Logo, Ladestand und Restzeit.
    Einschalten: 1 s halten. Wird USB abgesteckt, schaltet sich das Gerät ganz ab.
  - Der Akku wird erst beim Loslassen getrennt: Die Taste liegt auch am Lader (QON) und schaltet ihn dort wieder ein. Zu sehen ist
    davon nichts. Ablauf und Befehle: `main/power.h`.
  - Notausgang im Akkubetrieb, falls das Display hängt: 12 bis 18 s halten, der Lader nimmt dann kurz den Strom weg.
- **Einschaltfolge:** alles aus → Lader einstellen → I2S-Takt → ±5 V → Codec → 0,6 s später Kopfhörerverstärker.
  Antwortet der Codec nicht, wird die Analogversorgung wieder abgeschaltet.
- **Akku:** unter 3,4 V geht die Phantomspeisung aus, unter 3,2 V schaltet das Gerät ab.
- **Tasten 1 bis 4** machen nur, was am Display darauf gelegt wurde (Bereich „Buttons“).
- Noch nicht enthalten: Dock (LAN), höherer Eingangsstrom am Dock, Vibration bei Ruf.

# Testaufbau

Diese Firmware läuft auf dem **Waveshare ESP32-C5-Zero** zusammen mit dem vorhandenen **Waveshare WM8960 Audio Board**.
Damit lässt sich testen:

- **Audio:** Mikrofon → Kopfhörer (`loop`), Testton (`tone`)
- **WLAN 5 GHz:** Verbindung, Signalstärke, AP-Wechsel, Antenne intern/extern
- **Funk-Messung:** Umlaufzeit, Schwankung und Paketverlust zum PC (`nettest`)
- **Audio über WLAN:** Mikrofon → PC und PC → Kopfhörer als RTP mit **Opus** (48 kHz, Payload-Typ 111 wie NR_Com) oder unkomprimiert (L16)
- **Messwerte:** Opus-Rechenzeit, freier RAM, Jitter, Verluste, FEC
- **4 Tasten** und RGB-LED

## 1. Verkabelung Testaufbau

![Verdrahtungsplan C5 + WM8960 + Tasten](../../docs/img/verkabelung-c5-wm8960.png)

*Jede Linie ist ein Draht (erzeugt mit `tools/wiring_diagram.py`).*


| WM8960 Audio Board | ESP32-C5-Zero | Hinweis |
|---|---|---|
| VCC (3V3) | **3V3** | |
| GND | **GND** | |
| SDA | **GP9** | |
| SCL | **GP10** | |
| CLK (Pin 5 oder 13) | **GP4** | Takt kommt vom WM8960 |
| WS (Pin 6 oder 14) | **GP5** | Takt kommt vom WM8960 |
| TXSDA (Pin 15) | **GP6** | Mikrofon-Daten zum ESP |
| RXSDA (Pin 7) | **GP8** | Kopfhörer-Daten zum WM8960 |
| RXMCLK / TXMCLK | **nicht anschließen** | Der WM8960 hat seinen eigenen 24-MHz-Takt |

| S3-Display (UART, 115200 Baud) | ESP32-C5-Zero | Hinweis |
|---|---|---|
| GPIO4 (TX) | **GP3** (RX) | Befehle vom Display |
| GPIO10 (RX) | **GP2** (TX) | Status und Pegel zum Display |
| GND | **GND** | gemeinsame Masse |

| Taste (schaltet nach GND) | ESP32-C5-Zero |
|---|---|
| Taste 1 | **GP0** |
| Taste 2 | **GP1** |
| Taste 3 | **GP12** |
| Taste 4 | **GP11** |

- Eine Taste macht **nur, was am Display im Bereich „Buttons“ darauf liegt**: in einen oder mehrere Kanäle sprechen (gespeichert
  im C5, je Benutzer, `main/keymap.c`) oder ein **Direkt-Knopf** aus NR_Com (hat Vorrang). Unbelegt ist sie ohne Wirkung.
  Modus, Mikrofon und Status gibt es am Display bzw. auf der Konsole (`mode`, `mic`, `status`).
- LED je Taste (nur Trägerplatine): unbelegt aus, Kanäle blau, Direkt-Knopf violett oder eigene Farbe, rot = spricht
  (Farbwerte in `main/buttons.c`).
- Die RGB-LED auf dem Board zeigt den Modus: grün = loop, blau = tone, türkis = rtp, rot = Talk, gelb blinkend = kein WLAN.
- Externe Antenne am IPEX-Anschluss: Die Firmware schaltet per Standard auf **extern** (`ant ext`).
  Welcher Pegel an GP26 die externe Antenne wählt, ist noch nicht bestätigt. Siehe Test 3.
- Alle Pins lassen sich in `idf.py menuconfig` → **NR Bodypack → Pins** ändern.

**Headset am WM8960-Board:** Die 3,5-mm-Buchse ist für 4-polige Handy-Headsets gedacht.
Für das **BPHS1** brauchst du einen Adapter von XLR (Mikrofon) und 6,35 mm (Kopfhörer) auf 3,5 mm 4-polig (CTIA).
Das BPHS1-Mikrofon ist dynamisch und braucht viel Verstärkung: `mic jack 30 3`.
Auf dem WM8960-Board liegt eine feste Mikrofonspeisung. Für einen kurzen Test mit dem dynamischen Mikrofon ist das unkritisch,
die richtige Lösung kommt mit der eigenen Platine.

## 2. Flashen

### Empfohlen: `NR-Intercom.bat` (ein Fenster für alles, ohne Arduino IDE)
**`NR-Intercom.bat`** im Hauptordner des Repositorys doppelklicken. Beim ersten Start wird bei Bedarf
`esptool` installiert (`py -m pip install esptool`). Dann im Fenster Befehle eingeben, `help` zeigt alle:

| Befehl | Wirkung |
|---|---|
| `c5 update` | neueste Firmware holen (`git pull`) und flashen |
| `update` | `git pull`, dann C5 und S3 flashen |
| `c5 monitor` | Log mitlesen und Befehle tippen, zurück mit **Strg+Q** |
| `c5 reset` | Board neu starten |
| `c5 status`, `c5 com`, `c5 rxgain 18` … | Befehl am C5 ausführen und Antwort zeigen |
| `devices` | Bodypacks im WLAN suchen (Name, IP, Firmware C5 und S3) |
| `c5 wlan` / `wlan` | Firmware holen und **über WLAN** aufspielen (ohne Kabel, ohne Tasten). Einmalig vorher per USB `update`. |
| `ports` / `c5 port COM6` | COM-Ports anzeigen / festlegen (wird gemerkt) |

Beim Flashen bleiben WLAN, Passwort, PIN und alle Einstellungen erhalten: Es werden nur Bootloader,
Partitionstabelle, Startinfo und Programm geschrieben (`*-bootloader.bin`, `*-partitions.bin`, `*-otadata.bin`,
`*-app.bin` bei 0x20000), der Einstellungsbereich 0x9000–0xEFFF nicht.

**Update über WLAN (OTA):** Der Flash hat zwei Programmbereiche (`partitions.csv`). Ein Update wird in den freien
Bereich geladen, danach startet das Board neu. Läuft die neue Version nicht sauber an (C5: kein WLAN innerhalb
90 s, S3: keine Verbindung zum C5 innerhalb 60 s), springt der Bootloader automatisch auf die alte Version zurück.
Abgesichert ist das Update mit einem Update-Code (Standard `nrintercom`, ändern mit `c5 otacode …` und im
Werkzeug `code …`). Der S3 verbindet sich fürs Update selbst kurz mit dem WLAN (nur 2,4 GHz). Den Monitor der Arduino IDE vorher **schließen** (blockiert den Port).
Nach einem eigenen Build: `sh tools/export_bins.sh`.

### Variante A: fertige Datei, ohne Entwicklungsumgebung
1. Chrome oder Edge öffnen: <https://espressif.github.io/esptool-js/>
2. ESP32-C5-Zero per USB-C anschließen → **Connect** (bei Problemen BOOT-Taste halten und dann Reset drücken)
3. Datei `firmware/bin/nr-bodypack-c5.bin` mit **Flash Address 0x0** (setzt alle Einstellungen zurück) auswählen → **Program**
4. Danach im Terminal derselben Seite (115200 Baud) oder mit einem anderen seriellen Terminal arbeiten

### Variante B: selbst bauen (ESP-IDF 5.5)
Die Opus-Bibliothek ist ein Git-Submodul und muss einmal mitgeholt werden:
```bash
git submodule update --init
cd firmware/bodypack-c5
idf.py set-target esp32c5
idf.py build flash monitor
```

## 3. Erste Schritte in der Konsole

```text
help                          alle Befehle
status                        Zustand: WLAN, Audio, RTP, Speicher
wifi MeinNetz MeinPasswort    WLAN setzen (wird gespeichert)
band 5g                       nur 5 GHz (Standard), "auto" oder "2g" zum Vergleich
scan                          Netze in der Umgebung mit Kanal und Signalstärke
```

## 4. Tests

### Test 1: Audio lokal

> **Waveshare-WM8960-Board:** Die 3,5-mm-Buchse ist **nur ein Kopfhörer-Ausgang**. Laut Schaltplan sind nur die zwei
> MEMS-Mikrofone auf dem Board angeschlossen (LINPUT1 = „Left“, RINPUT1 = „Right“); MICBIAS und der Mikrofon-Kontakt
> der Buchse sind nicht verbunden. Ein Headset-Mikrofon (z. B. MMX 300) wird hier also **nicht** aufgenommen.
```text
mode loop                 Mikrofon -> Kopfhörer
mic board 0 1             Board-Mikrofon "Left" (LINPUT1), PGA 0 dB, Boost +13 dB
mic jack 0 1              Board-Mikrofon "Right" (RINPUT1); auf der eigenen Platine der Headset-Eingang
mic both 0 1              Test: links ins linke Ohr, rechts ins rechte Ohr
vol 60                    Lautstärke
mode tone                 1-kHz-Testton
pegel                     Pegel live: erst still sein (= Grundrauschen), dann sprechen
gate -50                  Mikrofon-Gate: Schwelle ca. 6-10 dB ueber dem Grundrauschen, 'gate off' = aus
```
Mikrofon -> Kopfhörer dauert ca. 5-6 ms (I2S-Blöcke 1 ms, 4 Puffer je Richtung).
Erwartung: klarer Ton ohne Rauschen und Pfeifen. `status` zeigt den Pegel (Mic dBFS) und `I2S-Fehler 0`.
Wenn „kein I2S-Takt vom WM8960“ erscheint: CLK/WS-Leitungen und die I2C-Verbindung prüfen.

### Test 2: Funk-Messung
Auf dem PC (Python 3, im selben Netz, Server-PC per Kabel):
```bash
python tools/udp_echo.py
```
Am Bodypack:
```text
nettest 192.168.1.10                  IP des PCs, 10 s, 50 Pakete/s
nettest 192.168.1.10 5007 60 10       60 s mit 100 Paketen/s (wie 10-ms-Audio)
```
Ausgabe pro Sekunde: Verlust, Umlaufzeit (RTT min/avg/max), Jitter, Signalstärke.
**Damit geht man die Location ab.** Richtwerte: RSSI besser als −67 dBm, Verlust < 1 %, RTT avg < 10 ms.

### Test 3: Antenne intern/extern
```text
ant int        dann: status (RSSI ablesen)
ant ext        dann: status
```
Mit angeschlossener externer Antenne muss `ant ext` das deutlich bessere Signal zeigen.
Ist es umgekehrt, ist der Pegel vertauscht: In `menuconfig` unter **NR Bodypack → Pegel für externe Antenne** auf 0 stellen.

### Test 3b: Wechsel zwischen Access Points (Roaming)
```text
roam                       Zustand: Signal, bekannte Kanaele, andere APs, Dauer des letzten und laengsten Wechsels
roam now                   sofort zum besten anderen AP wechseln (zum Testen)
roam off                   nicht von selbst wechseln (bleibt gespeichert), "roam on" = wieder an
```
So arbeitet es (`main/roam.c` entscheidet, `main/net.c` fuehrt aus):
- Ab **-67 dBm** hoert das Bodypack einzelne Kanaele kurz ab (40 ms, DFS-Kanaele 115 ms), ab **-75 dBm** schneller.
  Bei gutem Signal lernt es die Umgebung nur in Sprechpausen kennen. Mit einem einzigen AP sucht es nur noch alle 20 s.
- Es wechselt, wenn der andere AP **8 dB** besser ist (unter -75 dBm: 5 dB).
- Die Kanaele der anderen APs merkt es sich dauerhaft. 802.11k/v sind aus: Der AP koennte das Bodypack sonst alle Kanaele
  absuchen lassen, und dafuer reicht der RAM des C5 nicht.
- Beim Wechsel **bleibt die IP-Adresse**, Ton und Anmeldung laufen weiter. Mit 802.11r ist der Schluessel schon ausgehandelt.
- Faellt ein AP aus, geht es direkt zum naechsten bekannten statt alle Kanaele abzusuchen.

### Test 3c: Anlernen und Funk einmessen
```text
com pair                   WLAN-Daten von der Box holen ("com pair off" = abbrechen)
```
Zum Testen ohne Box: ein 2,4-GHz-WLAN `NR-Setup` mit reinem WPA3 und Passwort `nr-setup-bodypack`, darin ein PC mit
`python tools/mock_gateway.py --pair "MeinWLAN:MeinPasswort" --survey 20`.

### Test 4a: Opus lokal (ohne Netz)
```text
rtp 127.0.0.1 5004         Pakete an sich selbst schicken (Opus-Encoder -> Decoder)
mode rtp
side 0
opus 48 5 lowdelay         48 kbit/s, Komplexitaet 5, geringste Latenz
```
`talk on` eingeben und sprechen (danach `talk off`): Man hört sich über den Opus-Codec. Danach `status`:
- **CPU: Opus-Encoder / Decoder in µs pro Paket.** Bei 10-ms-Paketen sollte der Encoder deutlich unter 10.000 µs liegen.
- **Stack: Codec-Task frei.** Sollte über 2.000 Byte bleiben.
- **RAM: frei / minimal.** Sollte über 20.000 Byte bleiben.

Zum Vergleich: `opus 48 10 lowdelay`, `opus 32 5 voip`, `rtp frame 20`. Bitte die Werte notieren.

### Test 4: Echo über WLAN (eigene Stimme über das Netz)
PC: `python tools/udp_echo.py` läuft. Am Bodypack:
```text
rtp 192.168.1.10 5006      Ziel = PC, Echo-Port
mode rtp
side 0                     Mithörton aus (sonst hört man sich doppelt)
```
**`talk on` eingeben und sprechen** (danach `talk off`). Man hört die eigene Stimme zurück, mit der Verzögerung Funk hin + zurück + Jitterbuffer.
Mit `rtp jb 20` / `rtp jb 60` lässt sich der Jitterbuffer verändern. `status` zeigt Verluste und Jitter.

### Test 5: Audio zum PC und vom PC (GStreamer)
Dafür `udp_echo.py` beenden, weil Port 5006 belegt ist. Am Bodypack: `rtp <pc-ip> 5006`, `mode rtp`.

Bodypack → PC (Lautsprecher am PC), **Opus**:
```bash
gst-launch-1.0 udpsrc port=5006 caps="application/x-rtp,media=audio,clock-rate=48000,encoding-name=OPUS,payload=111" ! rtpjitterbuffer latency=30 ! rtpopusdepay ! opusdec ! audioconvert ! audioresample ! autoaudiosink
```

PC → Bodypack (Testton in den Kopfhörer), **Opus**:
```bash
gst-launch-1.0 audiotestsrc is-live=true wave=sine freq=440 volume=0.3 ! audioconvert ! audioresample ! audio/x-raw,rate=48000,channels=1 ! opusenc bitrate=48000 frame-size=10 ! rtpopuspay pt=111 ! udpsink host=<BODYPACK-IP> port=5004
```

Unkomprimiert (L16) zum Vergleich: am Bodypack `rtp codec l16` (immer 5-ms-Pakete).
```bash
gst-launch-1.0 udpsrc port=5006 caps="application/x-rtp,media=audio,clock-rate=48000,encoding-name=L16,channels=1,payload=96" ! rtpjitterbuffer latency=30 ! rtpL16depay ! audioconvert ! audioresample ! autoaudiosink
gst-launch-1.0 audiotestsrc is-live=true wave=sine freq=440 volume=0.3 ! audioconvert ! audioresample ! audio/x-raw,format=S16BE,rate=48000,channels=1 ! rtpL16pay pt=96 min-ptime=5000000 max-ptime=5000000 ! udpsink host=<BODYPACK-IP> port=5004
```

### Test 6: Intercom (Kanäle, Talk) mit dem Mock-Server
Bis das echte Gateway in NR_Com fertig ist ([Prompt für den Com-Dev](../../docs/prompt-com-dev.md),
[API](../../docs/device-gateway-api.md)), spielt `tools/mock_gateway.py` den Server:
6 Kanäle, simulierte Sprecher, und was du beim Talk sagst, kommt als „Mix“ zurück (Echo über WLAN).

Auf dem PC (im selben WLAN/LAN, Windows-Firewall für Python erlauben, inkl. UDP 3010 für die Server-Suche):
```bash
py tools\mock_gateway.py
```
Die Ausgabe zeigt die PC-IP, z. B. `Am Bodypack als Server eintragen: 192.168.178.20  Port 3002`.

Am S3 (alles mit **Drehgeber 1**: drehen = wählen, drücken = OK):
1. **Menü → WLAN**: Netz wählen, Passwort mit dem Zeichenrad eingeben, auf **OK** drehen und drücken.
   Taucht dein Netz nicht auf: **Band** auf „Auto“ stellen (Standard ist nur 5 GHz) und **Neu suchen**.
2. **Menü → Intercom-Server**: PIN `1234` (beim Mock) eintragen, dann **Server im Netzwerk suchen** →
   **Automatisch** (oder den gefundenen Server) wählen. Das Bodypack verbindet sofort und sucht künftig bei
   jedem Start selbst. Nur wenn die Suche nichts findet (Firewall): „Server (von Hand)“ = PC-IP, Port 3002.
3. Sobald „verbunden“ dasteht, zeigt die Hauptseite die **Kanalliste**:
   - drehen = Kanal wählen, **kurz drücken = Kanal betreten/verlassen** (grün HÖRT),
   - **lang drücken = Talk** an/aus (rot), Drehgeber 2 drehen = Kanal-Lautstärke,
   - gelber Punkt = dort spricht gerade jemand, letzte Zeile **Menü**.
4. Talk in einem betretenen Kanal und sprechen: Du hörst dich mit der vollen Funk-Latenz zurück.
   `status` und `com` in der C5-Konsole zeigen RTP-Pakete, Jitter, Verluste und die Kanäle.

Dasselbe geht auch über die C5-Konsole: `wifi <ssid> <passwort>`, `com find`, `com server auto`
(oder `com server <ip> 3002`), `com pin 1234`,
`com` (Status und Kanalliste), `com join 0`, `com talk 0`, `com untalk 0`, `com vol 0 80`.

## 5. Was die Ergebnisse uns sagen

Bitte die Ausgaben von `status` und `nettest` (aus verschiedenen Entfernungen) zurückschicken. Daraus ergeben sich:
- ob 5 GHz mit dem ESP32-C5 stabil genug ist (Verlust, Jitter)
- wie groß der Jitterbuffer sein muss (direkt Latenz)
- wie weit die Bodypacks vom AP weg dürfen
- ob die interne Antenne reicht oder die externe nötig ist

## Speicher (wichtig für das C5-Zero ohne PSRAM)
Beim Start sind ca. 170 KB RAM frei. WLAN, Opus-Encoder (ca. 25 KB) + Decoder (ca. 18 KB) und der Codec-Task (32 KB Stack) passen hinein.
Encoder und Decoder laufen deshalb in **einem** gemeinsamen Task.
Wenn `status` beim minimalen freien RAM unter 10.000 Byte fällt, auf ein C5-Board mit PSRAM wechseln (z. B. mit ESP32-C5-WROOM-1U-N8R8). Die Firmware läuft dort unverändert.

## Noch nicht enthalten (nächste Schritte)
- Anbindung an NR_Com (Login, Socket.IO, PlainTransport), sobald der Com-Dev das Server-Event fertig hat
- ~~Verbindung zum ESP32-S3-Display-Board (UART)~~ erledigt: Menü „Bodypack-Einstellungen“ am S3

## Update über WLAN: Reihenfolge und Diagnose

Zuerst der C5, dann das Display (`wlan` und die Server-Seite „Bodypack-Updates“ machen das so). Der C5 stößt das Display-Update an:
Firmware bis `4e5cc20` stürzt dabei ab (Stack-Überlauf in `udp_task`) und braucht deshalb zuerst das C5-Update.
Meldet sich das Display 60 s nicht, bricht der C5 mit „Display antwortet nicht“ ab und ist wieder bereit.
`c5 status` zeigt unter „Stack“ den kleinsten freien Stack des Update-Tasks (mindestens 500 Byte sollten bleiben) und darunter den freien RAM.
