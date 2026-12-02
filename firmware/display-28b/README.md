# Display-Firmware für das große Display (Waveshare ESP32-S3-Touch-LCD-2.8B)

Diese Firmware läuft auf dem **Waveshare ESP32-S3-Touch-LCD-2.8B** (ST7701S, 480 × 640, kapazitiver Touch GT911).
Sie ist das Bedienteil des Bodypacks: Kanäle hören und sprechen, Lautstärken, Mikrofon, WLAN und Server einstellen.
Funk und Audio macht weiterhin der ESP32-C5; beide reden über drei Drähte (UART) miteinander.

![Oberfläche](../../docs/img/display-28b-oberflaeche.png)

*Am PC aus genau diesem Code gerendert (siehe [PC-Vorschau](#pc-vorschau)). Obere Reihe: Kanäle, TALK gehalten, Audio, Netz.
Untere Reihe: WLAN-Liste, Tastatur fürs Passwort, System, Zustand ohne WLAN.*

> **Stand:** Die Firmware baut fehlerfrei und die Oberfläche ist in der PC-Vorschau geprüft.
> **Auf dem echten Board ist sie noch nicht gelaufen** (das Board hängt am PC des Entwicklers, nicht am Build-Rechner).
> Pins stammen aus dem Waveshare-Schaltplan, Einstellbefehle und Zeiten des Displays aus dem Waveshare-Beispiel.
> Was beim ersten Start zu prüfen ist, steht unter [Erster Start](#erster-start-was-prüfen).

## Verkabelung im Testaufbau

![Verkabelung](../../docs/img/verkabelung-lcd28-c5.png)

Es sind nur **drei Drähte** zwischen Display und C5. Die Namen stehen auf der Rückseite des Display-Boards an der Stiftleiste.

| Display 2.8B (Stiftleiste) | ESP32-C5-Zero | Bedeutung |
|---|---|---|
| **TXD** (Pin 3, GPIO43) | **GP3** | Display sendet Befehle |
| **RXD** (Pin 4, GPIO44) | **GP2** | Display empfängt Status, Kanäle, Pegel |
| **GND** (Pin 1) | **GND** | gemeinsame Masse |

- Vom alten AMOLED-Display umstecken: GPIO4 → **TXD**, GPIO10 → **RXD**, GND → **GND**. Am C5 bleibt alles, wie es ist.
- Beide Boards bekommen Strom über ihr eigenes USB-Kabel. Keine 5-V- oder 3,3-V-Leitung dazwischen legen.
- WM8960 und die vier Tasten bleiben am C5 (Plan: [verkabelung-c5-wm8960.png](../../docs/img/verkabelung-c5-wm8960.png)).
- **Die zwei Drehgeber können am 2,8-Zoll-Board nicht direkt angeschlossen werden**: Es hat keinen freien Pin mehr
  (das Display belegt 21 Pins). Im Testaufbau wird alles über den Touch bedient.
  Auf der Trägerplatine hängen die Drehgeber über den TCA9555 (U16) am I2C-Bus. Die Firmware sucht den Baustein
  beim Start an Adresse 0x27 und schaltet die Drehgeber dann von selbst ein.

### Alle Pins des Display-Boards

Aus dem Schaltplan `ESP32-S3-Touch-LCD-2.8B.pdf` von Waveshare. Fest auf dem Board verdrahtet, nichts davon ist frei wählbar.

| Funktion | Pins |
|---|---|
| Display Bilddaten (RGB565) | Blau GPIO5, 45, 48, 47, 21 · Grün GPIO14, 13, 12, 11, 10, 9 · Rot GPIO46, 3, 8, 18, 17 |
| Display Takt | HSYNC GPIO38, VSYNC GPIO39, DE GPIO40, PCLK GPIO41 |
| Display Einstellbefehle | SDA GPIO1, SCK GPIO2 (geteilt mit der SD-Karte), CS und Reset über den Portbaustein |
| Hintergrundlicht | GPIO6 (PWM) |
| I2C | SCL GPIO7, SDA GPIO15: Touch GT911 (0x5D), Portbaustein TCA9554 (0x20), IMU QMI8658, Uhr PCF85063 (0x51) |
| Touch | INT GPIO16, Reset über den Portbaustein |
| Portbaustein TCA9554 | P0 Display-Reset, P1 Touch-Reset, P2 Display-CS, P3 SD-CS, P4/P5 IMU-INT, P6 Uhr-INT, P7 Summer |
| Akkumessung | GPIO4 (Teiler 200 k / 100 k), nur für einen Akku direkt am Display-Board |
| UART zum C5 | TXD GPIO43, RXD GPIO44 |
| USB | GPIO19 / GPIO20 (Flashen und Konsole) |
| nicht benutzbar | GPIO33–37 (PSRAM im Chip), GPIO0 (BOOT) |

Stiftleiste 2 × 12 (Nummern wie im EasyEDA-Symbol der Trägerplatine):

| Pin | Signal | | Pin | Signal |
|---|---|---|---|---|
| 1 | GND | | 24 | GND |
| 2 | 3V3 | | 23 | 3V3 |
| 3 | **TXD** | | 22 | SDA |
| 4 | **RXD** | | 21 | SCL |
| 5–9 | GP37 … GP33 (PSRAM, frei lassen) | | 20 | GP16 (Touch-INT) |
| 10 | GND | | 19 | GP4 |
| 11 | BAT | | 18 | GP0 (BOOT) |
| 12 | 5V | | 17 / 16 | D+ / D− (USB) |
| | | | 15 | GND |
| | | | 14 / 13 | VCC / 5V |

## Flashen

Die fertigen Programme liegen in `firmware/bin` (`nr-display-28b-*.bin`). Es braucht kein ESP-IDF.

1. Display per USB-C an den PC, `NR-Intercom.bat` doppelklicken.
2. Im Fenster eingeben:

   ```
   lcd flash
   ```

   Beim ersten Mal fragt das Werkzeug nach dem COM-Port (`ports` zeigt alle an).
3. Klappt das nicht (auf dem Board ist noch das Waveshare-Programm): **BOOT** gedrückt halten, kurz **RESET** drücken,
   BOOT loslassen, dann noch einmal `lcd flash`. Danach einmal RESET drücken oder das USB-Kabel kurz abziehen.

Weitere Befehle: `lcd status` (Zustand von Display, Touch, C5-Verbindung), `lcd monitor` (Log mitlesen), `lcd update` (git pull + flashen).
Nach `lcd flash` meinen `update`, `wlan` und `status` automatisch das große Display (umstellen mit `display s3` / `display lcd`).

Update über WLAN (später, im Gehäuse): `lcd wlan`. Das Werkzeug weigert sich, die Firmware des anderen Displays einzuspielen
(es erkennt das 2,8-Zoll-Display an der Version, die mit `28b-` beginnt).

## Erster Start: was prüfen

| Was | Erwartet | Wenn nicht |
|---|---|---|
| Bild | Nach 1–2 s die Kanal- oder Zustandsseite, scharf, Farben richtig | `lcd monitor` öffnen und die Zeilen mit `board` schicken |
| Testbild | **System → Testbild**: 8 Farbbalken (weiß, gelb, cyan, grün, magenta, rot, blau, schwarz), roter Rahmen an allen vier Kanten | Farben vertauscht oder Rand fehlt → Foto schicken |
| Touch | **System → Touch-Test**: das Kreuz liegt unter dem Finger, auch in den Ecken | gespiegelt oder vertauscht → sagen in welche Richtung, das ist eine Einstellung (`menuconfig → NR Display 2.8B → Touch`) |
| Helligkeit | **System → Helligkeit**: Regler dimmt gleichmäßig | dimmt verkehrt herum → Einstellung „Hintergrundlicht invertiert“ |
| Verbindung zum C5 | oben links der WLAN-Name statt „Bodypack?“ | TXD/RXD vertauscht? GND verbunden? `lcd status` zeigt die empfangenen Zeilen |
| Ton | Bei laufendem Intercom kein Pfeifen im Kopfhörer, wenn die Helligkeit unter 100 % steht | PWM-Frequenz des Hintergrundlichts ändern (`menuconfig`, Standard 4 kHz) |

## Bedienung

**Leiste oben:** WLAN (Stärke und Name), Intercom-Zustand, Schloss, Akku.
Das **Schloss** sperrt den Touch (gegen versehentliches Berühren am Gürtel): einmal tippen sperrt, **gedrückt halten** entsperrt.

**Kanäle** (Startseite)

- Jeder Kanal ist eine Kachel. Grüner Rand = wird gehört, roter Rand = du sprichst.
  Spricht jemand anderes, steht oben rechts ein **grüner Sprechpunkt mit dem Namen**.
- Auf **AN / AUS** tippen: Hören an/aus. Regler: Lautstärke dieses Kanals.
- Auf den **Namen des Kanals** tippen: Kanal hervorheben, siehe [Teilnehmerliste](#teilnehmerliste).
- **TALK**: je nach Einstellung *Talk-Taste* (Audio-Seite) **halten** (sprechen, solange gedrückt) oder **umschalten** (jeder Druck wechselt).
  TALK auf einem Kanal, der aus ist, schaltet ihn zuerst ein.
- 1 oder 2 Kanäle: große Kacheln untereinander. 3 und 4: Raster 2 × 2. Mehr: weitere Seiten, oben auf den Kacheln nach links/rechts wischen
  oder unten auf die Punkte tippen.
- Ohne Server-Verbindung zeigt die Seite, was fehlt (kein WLAN, Server wird gesucht, PIN abgelehnt, Bodypack antwortet nicht)
  und bietet den passenden nächsten Schritt an. Darunter die Pegel von Mikrofon und Kopfhörer und eine TALK-Taste für den Test ohne Server.

### Teilnehmerliste

![Teilnehmer](../../docs/img/display-28b-teilnehmer.png)

Ein Tipp auf den Namen eines Kanals hebt ihn hervor (blauer Rand). Oben bleibt die Bedienung des Kanals
(Hören, Lautstärke, TALK), darunter stehen **alle Teilnehmer untereinander**:

| Zeichen | Bedeutung |
|---|---|
| grüner Punkt, Name hell | spricht gerade. Alle Sprecher stehen zusätzlich oben rechts in der Karte |
| Mikrofon grün | Talk offen und spricht |
| Mikrofon weiß | Talk offen, gerade still |
| Mikrofon durchgestrichen | Mikrofon in diesem Kanal zu |
| Kopfhörer durchgestrichen | Headset stumm (hört diesen Kanal nicht) |
| Name blau mit „(du)“ | dieses Bodypack |

Mit den Pfeilen oben rechts oder durch Wischen zum nächsten Kanal, mit **Alle** (oder noch einmal auf „Kanäle“) zurück zur Übersicht.
Mehr Teilnehmer als Platz: die Liste lässt sich rollen.

Die Daten kommen vom NR_Com-Server (`speaker` und `members` im Device-Gateway, siehe
[device-gateway-api.md](../../docs/device-gateway-api.md); was der Server dafür können muss, steht in
[prompt-com-dev-7.md](../../docs/prompt-com-dev-7.md)). Der C5 holt die Liste immer nur für den einen hervorgehobenen
Kanal, das spart Arbeitsspeicher.
Liefert der Server sie noch nicht, steht in der Liste ein Hinweis, und die Kacheln zeigen nur den Sprechpunkt ohne Namen.
Zum Ausprobieren ohne Server: `python tools/mock_gateway.py` lässt zufällig Benutzer sprechen und stumm schalten.

**Audio:** Kopfhörer-Lautstärke und Hörverstärkung, Mikrofonpegel (mit Spitzenwert, Gate-Schwelle und CLIP-Anzeige), Verstärkung, Boost,
Mikrofon-Auswahl, Rausch-Gate, Mithörton, Talk-Taste halten/umschalten.

**Netz:** WLAN wählen (Liste der Netze, Passwort über die Bildschirmtastatur), WLAN-Band, Intercom-Server ein/aus, Server suchen,
Adresse, Port, PIN.

**System:** Helligkeit, Abdunkeln nach Zeit (die erste Berührung weckt nur auf), Bild um 180° drehen, Funk und Codec
(Betriebsart, Antenne, Codec, Bitrate, Paketlänge, Jitterbuffer), Info, Testbild, Touch-Test.

**Drehgeber** (nur mit Trägerplatine): links = Kopfhörer-Lautstärke, drücken = zurück zu den Kanälen.
Rechts = Kanal hervorheben (mit Teilnehmerliste), drücken = Hören an/aus, lang drücken = Talk umschalten. Ein/Aus-Taste kurz = Touch sperren/entsperren.

## Aufbau der Firmware

| Datei | Inhalt |
|---|---|
| `main/board.c` | Portbaustein, Display-Start (ST7701S über 3-Draht-SPI, dann RGB-Ausgang), Touch GT911, Hintergrundlicht |
| `main/gfx.c` | Zeichnen mit geglätteten Kanten und Schriften. Gezeichnet wird in 32 Zeilen hohen Streifen im internen RAM, nur geänderte Bereiche |
| `main/ui.c` | die ganze Oberfläche. Kennt kein ESP-IDF und läuft deshalb auch am PC |
| `main/keys.c` | Drehgeber und Ein/Aus-Taste über den TCA9555 der Trägerplatine |
| `main/fonts.c` | Schrift Inter in fünf Größen, erzeugt mit `tools/gen_font.py --28b` |
| `../display-common/` | UART-Protokoll zum C5 (`link.c`) und Update über WLAN (`ota.c`), gemeinsam mit der AMOLED-Firmware |

### PC-Vorschau

```
sh firmware/display-28b/sim/build.sh
```

baut `ui.c`, `gfx.c` und `fonts.c` mit gcc, stellt Bodypack und Finger nach und schreibt 26 Bilder nach
`firmware/display-28b/sim/out`. So lässt sich jede Änderung an der Oberfläche ohne Board ansehen (braucht gcc und Python mit Pillow).

### Selbst bauen

```
cd firmware/display-28b
idf.py build
sh ../../tools/export_bins.sh display-28b
```

ESP-IDF 5.5. Einstellungen unter `idf.py menuconfig` → **NR Display 2.8B** (Pixeltakt, PWM des Hintergrundlichts, Touch-Achsen, Drehgeber).

## Quellen

- Schaltplan und Maßzeichnung: Waveshare, ESP32-S3-Touch-LCD-2.8B
- Einstellbefehle und Zeiten des ST7701S: Waveshare-Beispiel, übernommen aus den offenen Projekten
  [FatihErtugral/esp32s3-waveshare-2.8-touch-lcd](https://github.com/FatihErtugral/esp32s3-waveshare-2.8-touch-lcd) und
  [EA7JRS/APRS-LoRa-Plus-Display](https://github.com/EA7JRS/APRS-LoRa-Plus-Display) (beide enthalten dieselbe Folge)
- Schrift: Inter, SIL Open Font License 1.1
