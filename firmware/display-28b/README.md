# Display-Firmware für das große Display (Waveshare ESP32-S3-Touch-LCD-2.8B)

Diese Firmware läuft auf dem **Waveshare ESP32-S3-Touch-LCD-2.8B** (ST7701S, 480 × 640, kapazitiver Touch GT911).
Sie ist das Bedienteil des Bodypacks: Kanäle hören und sprechen, Lautstärken, Mikrofon, WLAN und Server einstellen.
Funk und Audio macht weiterhin der ESP32-C5; beide reden über drei Drähte (UART) miteinander.

![Oberfläche](../../docs/img/display-28b-oberflaeche.png)

*Am PC aus genau diesem Code gerendert (siehe [PC-Vorschau](#pc-vorschau)).*

> **Stand:** Die Firmware baut fehlerfrei und die Oberfläche ist in der PC-Vorschau geprüft.
> **Auf dem echten Board ist sie noch nicht gelaufen** (das Board hängt am PC des Entwicklers, nicht am Build-Rechner).
> Pins stammen aus dem Waveshare-Schaltplan, Einstellbefehle und Zeiten des Displays aus dem Waveshare-Beispiel.
> Was beim ersten Start zu prüfen ist, steht unter [Erster Start](#erster-start-was-prüfen).

## Verkabelung im Testaufbau

![Verkabelung](../../docs/img/verkabelung-lcd28-c5.png)

Es sind nur **drei Drähte** zwischen Display und C5. Die Namen stehen auf der Rückseite des Display-Boards an der Stiftleiste.

| Display 2.8B (Stiftleiste) | ESP32-C5-Zero | Bedeutung |
|---|---|---|
| **TXD** (Pin 4, GPIO43) | **GP3** | Display sendet Befehle |
| **RXD** (Pin 3, GPIO44) | **GP2** | Display empfängt Status, Kanäle, Pegel |
| **GND** (Pin 1) | **GND** | gemeinsame Masse |

- **Es zählt die Beschriftung am Display.** Laut Waveshare-Schaltplan (J7) ist die Reihenfolge GND, 3V3, **RXD, TXD**. In den Zeichnungen
  und auf der Trägerplatine V1 sind RXD und TXD vertauscht, die Firmware des C5 gleicht das auf der Platine selbst aus.
- Vom alten AMOLED-Display umstecken: GPIO4 → **TXD**, GPIO10 → **RXD**, GND → **GND**. Am C5 bleibt alles, wie es ist.
- Beide Boards bekommen Strom über ihr eigenes USB-Kabel. Keine 5-V- oder 3,3-V-Leitung dazwischen legen.
- WM8960 und die vier Tasten bleiben am C5 (Plan: [verkabelung-c5-wm8960.png](../../docs/img/verkabelung-c5-wm8960.png)).
- **Ein Drehgeber (Testaufbau):** Am 2,8-Zoll-Board sind nur noch Pin 18 (GP0) und Pin 19 (GP4) frei. Das reicht
  zum Drehen eines Drehgebers. Sein Taster geht an den letzten freien Pin des C5 (GP7), der C5 meldet ihn über die UART
  ans Display (Plan: [schaltplan-testaufbau.svg](../../docs/img/schaltplan-testaufbau.svg)):

  | KY-040 | Anschluss |
  |---|---|
  | CLK | Display Pin 19 (GP4) |
  | DT | Display Pin 18 (GP0) |
  | + | Display Pin 23 (3V3), **nicht 5 V** |
  | GND | Display Pin 24 (GND) |
  | SW | C5 **GP7** |

  - Die Firmware erkennt den Drehgeber beim Start von selbst: Der 10-kΩ-Pull-up des KY-040 hebt GP4 auf etwa 3 V,
    ohne Drehgeber liegt dort höchstens 1,4 V (Akku-Teiler). Die Akkumessung am Display ist dann aus.
  - Er arbeitet wie der **rechte** Drehgeber (siehe [Bedienung](#bedienung-mit-den-drehgebern)).
  - Beim Einschalten in einer Rastung lassen: GP0 ist der BOOT-Pin und muss beim Start hoch sein. In der Rastung hält
    ihn der KY-040 hoch.
  - Der C5 braucht dafür auch die neue Firmware (`c5 flash`).
  - Ob er erkannt wurde: **System → Info und Status → Drehgeber** zeigt „1 direkt (GP4/GP0)“, ebenso `lcd status`.

- **Zwei Drehgeber (optional, mit TCA9555-Modul):** genau wie U16 auf der Trägerplatine, am I2C-Bus des Displays.
  Dann den direkten Drehgeber von GP4/GP0 und GP7 abziehen.

  | TCA9555-Modul | Anschluss |
  |---|---|
  | GND / VCC | Display Pin 24 GND / Pin 23 3V3 |
  | SDA / SCL | Display Pin 22 (GP15) / Pin 21 (GP7) |
  | INT | Display Pin 19 (GP4), dazu **10 kΩ nach 3V3**, falls das Modul keinen Pull-up hat |
  | A0, A1, A2 | 3V3 → Adresse **0x27** |
  | P00 / P01 / P02 | Drehgeber 1 (links) CLK / DT / SW |
  | P03 / P04 / P05 | Drehgeber 2 (rechts) CLK / DT / SW |
  | P06 | optional Taster nach GND (wie die Ein/Aus-Taste: Touch sperren) |
  | Drehgeber + / GND | 3V3 / GND |

  - **Adresse nie 0x20**: Dort sitzt der Portbaustein des Displays, das Display startet dann nicht. Viele Module stehen
    ab Werk auf 0x20 (Lötbrücken oder Jumper A0–A2). Die Firmware sucht 0x21–0x27.
  - Der Pull-up an INT ist nötig, weil GP4 auf dem Display-Board 100 kΩ nach GND hat (Akkumessung).
    Die Trägerplatine hat dafür R60.
- Ohne Drehgeber läuft alles per Touch.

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
| 3 | **RXD** | | 22 | SDA |
| 4 | **TXD** | | 21 | SCL |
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

**Leiste oben:** WLAN-Empfang, daneben **dein Name** (angemeldeter Benutzer), Intercom-Zustand, Schloss, Akku.
Den WLAN-Namen zeigt das Profil bzw. System → Netzwerk.

**Leiste unten:** Kanäle, (I/O), Audio, **Buttons**, System. Die Netzwerk-Einstellungen sind unter **System → Netzwerk**.
Das **Schloss** sperrt den Touch (gegen versehentliches Berühren am Gürtel): einmal tippen sperrt, **gedrückt halten** entsperrt.

**Kanäle** (Startseite)

- Jeder Kanal ist eine **flache Zeile**, alle untereinander in einer Spalte: **6 Kanäle je Bildschirm**, ab dem 7.
  nach unten rollen. Von links: **ÖFFNEN** (Kanal mit Teilnehmerliste), Name mit **Lautstärke** und **Teilnehmerzahl**,
  dann drei gleich breite Tasten **Hören (AN/AUS)**, **TALK**, **DAUER**.
  Grüner Rand = wird gehört, roter Rand = du sprichst.
  Spricht jemand anderes, steht unter dem Kanalnamen ein **grüner Sprechpunkt mit dem Namen**.
- Auf **AN / AUS** tippen: Hören an/aus.
- Die **Lautstärke** ist in der Übersicht nur eine Zahl. Verstellt wird sie im geöffneten Kanal (ÖFFNEN), dort ist der Regler.
- Die **Teilnehmerzahl** zählt dich mit. Sie erscheint nur, wenn der Server sie liefert (`count`, siehe
  [Device-Gateway](../../docs/device-gateway-api.md)); mit einem älteren Server fehlt sie einfach.
- **TALK** = sprechen, solange gedrückt (Push-to-Talk).
- **∞ DAUER** = Dauersenden: einmal tippen schaltet ein (Taste wird weiß, TALK rot), noch einmal tippen aus.
  Solange DAUER an ist, ändert TALK nichts. Beide schalten einen Kanal, der aus ist, zuerst ein.
- **ÖFFNEN**, den **Namen des Kanals** oder die Zahlen tippen: Kanal hervorheben, siehe [Teilnehmerliste](#teilnehmerliste).
- Ohne Server-Verbindung zeigt die Seite, was fehlt (kein WLAN, Server wird gesucht, Bodypack antwortet nicht); ohne PIN den Ziffernblock zum Anmelden
  und bietet den passenden nächsten Schritt an. Darunter die Pegel von Mikrofon und Kopfhörer und eine TALK-Taste für den Test ohne Server.

### Startanimation

Beim Einschalten läuft eine Animation mit dem NetRock-Logo (ca. 4,1 s, Ein- und Ausblenden über die Hintergrundbeleuchtung):
Ein Lichtpunkt pulsiert, schießt zu einem Lichtstreifen auseinander und wird zur Audio-Welle mit Funkwellen. Die Welle
implodiert – Blitz, Schockwelle und Funken-Explosion –, das Symbol wirbelt in einer 3D-Drehung herein. Ein Laser graviert
„NETROCK“ und „ENTERTAINMENT“ (Funken an der Schnittkante), „INTERCOM“ erscheint, Sternglitzer blitzen auf, dann zoomt
das Logo heran und die Oberfläche blendet ein. **Das Logo ist immer weiß** (Zeichen im Kasten Navy #023a52); Blau und Grün
gibt es nur in den Effekten.
Tippen oder eine Taste überspringt sie. **System → Startanimation** schaltet sie ab, **Startanimation zeigen** spielt sie erneut.

![Startanimation](../../docs/img/startanimation.gif)

- Video in voller Größe: [`docs/img/startanimation.mp4`](../../docs/img/startanimation.mp4) (aus der PC-Vorschau, 30 Bilder/s)
- Code: `main/intro.c` (zeitgesteuert, höchstens ca. 30 Bilder/s, Farben #023a52, #00A9F2, #00fd83). Pro Bild wird nur
  der Bereich neu gezeichnet, in dem sich etwas bewegt. `lcd status` zeigt, wie viele Bilder/s das Display geschafft hat.
- Logo: `assets/netrock-icon.png` und `assets/netrock-logo.png`. Nach einer Änderung: `python3 tools/mk_logo.py`
  (erzeugt `main/logo_data.c`, 8-Bit-Masken mit weichen Kanten und Leuchtschein, ca. 210 KB)

### Profil, Anmelden und Abmelden

- **Name oben links antippen** → „Mein Profil“: Name, Rolle, Server, WLAN (Name und Stärke).
- **Name**, **PIN** (4 bis 8 Ziffern) und **Passwort** ändern, **Passwort entfernen** (nur wenn eines hinterlegt ist).
  Der Bodypack merkt sich neue PIN bzw. neues Passwort selbst. Braucht den Server mit `POST /device/v1/profile`
  (siehe `docs/prompt-com-dev-9.md`); ältere Server melden „Der Server kann das noch nicht (Update nötig)“.
- **Abmelden**: zweimal tippen (zur Sicherheit). Der Bodypack meldet sich ab und vergisst PIN und Passwort.
- **Anmelden**: Die Startseite zeigt dann einen **Ziffernblock**. PIN tippen (mindestens 4 Ziffern, auch länger),
  dann **OK**. Falsche PIN → „PIN falsch – bitte nochmal“.
- **PIN mit Passwort** (optional in NR_Com): Nach der PIN erscheint „Passwort eingeben“ (Tastatur, Zeichen werden als
  `*` angezeigt, das zuletzt getippte ist kurz lesbar). „Andere PIN“ geht zurück zum Ziffernblock.
  Braucht den Server mit Passwort-Login (Prompt 9); bis dahin klappt die Anmeldung nur für Benutzer ohne Passwort.
- Rechts oben: **Netz** (Server-Adresse, WLAN), falls der falsche Server gefunden wurde.
- **Ein Bodypack je Benutzer:** Ist mit der PIN schon ein anderes Bodypack angemeldet, fragt das Display
  „Bodypack 1 nutzt schon deine PIN. Dort abmelden und hier weitermachen?“ (**Ja** übernimmt, **Nein** führt zurück
  zum Ziffernblock). Das abgelöste Bodypack zeigt „Abgemeldet – Angemeldet auf Bodypack 2“ mit
  **Hier wieder anmelden** und **Abmelden**. Es meldet sich nie von selbst wieder an, damit sich zwei Geräte
  nicht gegenseitig hinauswerfen. Ein PC mit derselben PIN steuert dann nur noch das Bodypack (Kanäle, Lautstärke).

![Profil, Ziffernblock, PIN falsch, Passwort, Passwort-Eingabe, Profil mit Passwort](../../docs/img/display-28b-profil.png)

### Tasten und Direkt-Knöpfe (Bereich „Buttons“)

Ein **Direkt-Knopf** (NR_Com „Direktverbindungen“) verbindet dich mit einer Person oder Gruppe (1–8), solange du ihn
hältst (**Halten**) bzw. bis du ihn wieder ausschaltest (**Umschalten**). Dieselben Knöpfe sind im Browser im Widget
„Direktverbindungen“; Änderungen auf einer Seite erscheinen sofort auf der anderen.

- **Tasten am Bodypack** (Trägerplatine v1: 4, v2: 8): Eine Taste macht **nur, was du darauf legst**. Unbelegt bleibt sie
  leer und ohne Wirkung, auch Taste 1. Darauf passt entweder
  - **ein oder mehrere Kanäle** (blau, höchstens 8): drücken = in alle diese Kanäle gleichzeitig sprechen, oder
  - **ein Direkt-Knopf** (lila): drücken = die Personen darin direkt rufen.

  Unter dem Namen steht, **was drin ist** (höchstens zwei Zeilen, der Rest als „+2“). Rechts **TALK** bzw. **RUFEN** (halten)
  oder **EIN/AUS** (umschalten): wirkt wie die Taste. Die Personen kommen vom Server; bis sie da sind, steht nur die Anzahl dort.
- Zeile antippen → **Taste belegen**: Kanäle an- und abhaken (zur Wahl stehen die, in denen du bist; gilt sofort),
  darunter Halten/Umschalten, oder einen Direkt-Knopf wählen. Das eine ersetzt das andere, **Taste leeren** nimmt alles weg.
- **LED der Taste** (Trägerplatine): nicht belegt = **aus**, Kanäle = **blau**, Direkt-Knopf = **violett**. Unter
  „Taste belegen“ → **LED-Farbe** lässt sich je Taste eine eigene Farbe wählen (9 Farben oder „Auto“), der Kreis in der Liste
  zeigt sie. Gedrückt leuchtet sie heller, beim Sprechen immer **rot**, ohne WLAN blinkt sie. „Taste leeren“ setzt die Farbe
  zurück auf „Auto“.
- Kanaltasten: Verlässt du einen Kanal, bleibt er auf der Taste („aus“), dort wird aber nicht gesprochen, bis du ihn wieder
  betrittst. Ein Kanal, der schon auf DAUER steht, bleibt nach dem Loslassen an. Die Belegung speichert das Bodypack selbst,
  je angemeldetem Benutzer; am Server und im Browser ist sie nicht zu sehen.
- **Direkt-Knöpfe**: alle eigenen Knöpfe, ebenfalls mit den Personen; antippen zum Ändern, **Neuer Direkt-Knopf** zum Anlegen:
  Name (≤ 24 Zeichen), Personen (1–8, aus der Personenliste des Projekts), Modus (Halten/Umschalten), Taste,
  „Gerufene dürfen antworten“, „Ich höre nur die Verbindung“, Lautstärke der anderen Kanäle beim Gerufenen, Löschen (zweimal tippen).
- **Laufende Direktverbindung** in der Kanalliste: lila Zeile „DIREKT“. Eigener Knopf: „mit Anna, Tom“. Wirst du gerufen:
  kurze Einblendung „Michael ruft dich“, Zeile „Direkt: Michael“; mit **TALK** antwortest du (wenn erlaubt). 
  Hören/Regler gibt es dort nicht (macht der Server).
- Braucht NR_Com ab `f4857522` (Knopfdaten in `/state`, Ändern einzelner Felder). Mit älteren Servern lassen sich
  bestehende Knöpfe am Bodypack nicht ändern (Hinweis „Ändern nur am PC“).

![Buttons](../../docs/img/display-28b-buttons.png)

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
Liefert der Server sie noch nicht, steht in der Liste ein Hinweis, und die Zeilen zeigen nur den Sprechpunkt ohne Namen.
Zum Ausprobieren ohne Server: `python tools/mock_gateway.py` lässt zufällig Benutzer sprechen und stumm schalten.

### Externe Ein- und Ausgänge (Bereich „I/O“)

![I/O](../../docs/img/display-28b-io.png)

NR_Com kann Tonquellen und -ziele am Server-PC einbinden (Dante Virtual Soundcard, USB-Interface, Line-In, Lautsprecher).
Gibt es welche, erscheint in der Leiste unten ein fünfter Bereich **I/O**:

- **Eingänge:** AN/AUS = hören, Regler = Lautstärke (0–100). Der Ton kommt im selben Mix wie die Kanäle.
  Beim ersten Einschalten eines Eingangs ist der Mix kurz (unter 1 s) still.
- **Ausgänge:** **TALK** = sprechen, solange gehalten. **DAUER** = bleibt an, bis man noch einmal darauf tippt.
  Regler = eigene Lautstärke auf diesem Ausgang (0–200 %, 100 = normal). Spricht ein anderer gerade darauf,
  steht sein Name mit grünem Punkt oben rechts.
- „Gerät fehlt“ (gelb) = das Gerät ist am Server nicht da, „deaktiviert“ = vom Admin abgeschaltet. Beides ist nicht bedienbar.
- Lehnt der Server einen Befehl ab (kein Recht, deaktiviert, Tonweg nicht bereit), erscheint eine Meldung, und die Anzeige springt zurück.
- Hören und Lautstärken merkt sich der Server je Benutzer. **Sprechen wird nie gemerkt**: nach jedem Anmelden ist es aus.
- Mit dem Drehgeber: AN/AUS, Regler und DAUER sind erreichbar; TALK (halten) geht nur per Touch.

**Audio:** Kopfhörer-Lautstärke und Hörverstärkung, Mikrofonpegel (mit Spitzenwert, Gate-Schwelle und CLIP-Anzeige), Verstärkung, Boost,
Mikrofon-Auswahl, Rausch-Gate, Mithörton.

**Buttons:** siehe [Tasten und Direkt-Knöpfe](#tasten-und-direkt-knöpfe-bereich-buttons).

**System → Netzwerk:** WLAN wählen (Liste der Netze, Passwort über die Bildschirmtastatur), WLAN-Band, An der Box anlernen,
Intercom-Server ein/aus, Server suchen, Adresse, Port, PIN.

**Anlernen:** Ohne gespeichertes WLAN sucht das Bodypack von selbst nach der Box. Dort „Bodypacks anlernen“ antippen, den vierstelligen
Code vergleichen und zulassen. Danach verbindet es sich bei jeder Box mit diesem WLAN von selbst. Braucht NR Connect mit `/device/v1/pair`.

**System:** Netzwerk (siehe oben), Helligkeit, Abdunkeln nach Zeit (die erste Berührung weckt nur auf), Bild um 180° drehen, Funk und Codec
(Betriebsart, Antenne, Codec, Bitrate, Paketlänge, Jitterbuffer), Info, Testbild, Touch-Test.

### Bedienung mit den Drehgebern

Alles, was per Touch geht, geht auch mit den Drehgebern. Mit **einem** Drehgeber (Testaufbau) arbeitet er wie der
rechte: Zurück geht dann mit langem Drücken oder über die Zurück-Taste oben links, die Lautstärke über die Seite Audio.
Die Touch-Sperre gilt nur für den Touch, die Drehgeber bleiben bedienbar.

| | drehen | drücken | lang drücken |
|---|---|---|---|
| **links** | Kopfhörer-Lautstärke (überall) | eine Ebene zurück (bis zur Kanalübersicht) | nächster Bereich: Kanäle → Audio → Buttons → System |
| **rechts**, Kanäle | Kanal hervorheben (mit Teilnehmerliste), nach dem letzten Kanal weiter auf die Leiste unten (Audio, Buttons, System) | Hören an/aus bzw. Bereich öffnen | Dauersenden an/aus |
| **rechts**, sonst | blauer Rahmen wandert über Knöpfe, Regler und Zeilen, die Liste rollt mit | antippen | zurück |
| **rechts**, Regler | (nach dem Drücken, gelber Rahmen) Wert ändern | fertig | |
| **rechts**, Tastatur | Taste wählen | Taste tippen | OK |
| **Ein/Aus** kurz | | Touch sperren / entsperren | |

Der Rahmen erscheint beim ersten Drehen und verschwindet, sobald man das Display berührt.

![Drehgeber](../../docs/img/display-28b-drehgeber.png)

## Aufbau der Firmware

| Datei | Inhalt |
|---|---|
| `main/board.c` | Portbaustein, Display-Start (ST7701S über 3-Draht-SPI, dann RGB-Ausgang), Touch GT911, Hintergrundlicht. Pixeltakt 16 MHz, Zwischenpuffer 2 × 16 Zeilen, ein Bildspeicher im PSRAM (zwei als Option, brauchen aber doppelte PSRAM-Bandbreite) |
| `main/gfx.c` | Zeichnen mit geglätteten Kanten und Schriften. Gezeichnet wird in 64 Zeilen hohen Streifen im internen RAM, nur geänderte Bereiche |
| `main/ui.c` | die ganze Oberfläche. Kennt kein ESP-IDF und läuft deshalb auch am PC |
| `main/keys.c` | Drehgeber und Ein/Aus-Taste: TCA9555 (Trägerplatine U16 bzw. Modul) oder ein Drehgeber direkt an GP4/GP0 mit Taster über den C5 |
| `main/fonts.c` | Schrift Inter in fünf Größen, erzeugt mit `tools/gen_font.py --28b` |
| `../display-common/` | UART-Protokoll zum C5 (`link.c`) und Update über WLAN (`ota.c`), gemeinsam mit der AMOLED-Firmware |

### PC-Vorschau

```
sh firmware/display-28b/sim/build.sh
```

baut `ui.c`, `gfx.c` und `fonts.c` mit gcc, stellt Bodypack und Finger nach und schreibt 44 Bilder nach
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

## Start

Nach der Animation bleibt das Logo stehen und zeigt „Verbinde …“, bis der Bodypack am Server angemeldet ist. Dann blendet es in die
Oberfläche über. Ohne Server: **10 Sekunden irgendwo berühren** öffnet System mit den Einstellungen (steht nicht am Bildschirm). Fehlt PIN, Passwort oder WLAN, geht es
gleich zur Eingabe. Tasten überspringen den Start nicht (der Einschaltknopf wird beim Hochfahren ja gerade losgelassen).
System → Info zeigt den Grund des letzten Starts, `lcd status` zusätzlich die Bildrate der Animation.

## USB anstecken

Beginnt der Akku zu laden, schießen grüne Lichtstrahlen von rechts unten über den ganzen Bildschirm (1,2 s, bewusst dezent, die Bedienung geht dabei weiter).
Steckt USB, aber der Akku lädt nach 3 s nicht (z. B. RT1), sind die Strahlen gelb und der Grund steht dabei. Sie kommen nur beim Anstecken, nicht
nach einem Neustart am Kabel. Code: `cbeam_…` in `main/intro.c`, Auslöser `cbeam_watch()` in `main/ui.c`. `lcd status` zeigt danach die
Bildrate. PC-Vorschau und Test: `sim <ordner> usb`.

## Ausschalten

Ein/Aus-Taste 5 s halten: Ring und Zahl zählen herunter (sichtbar ab 0,5 s, Loslassen bricht ab), dann fällt das Logo zu einer Lichtlinie
zusammen und das Bild wird dunkel. Liegt USB oder die Station an, blendet danach der Ladebildschirm ein: kleines Logo, Ladestand, Restzeit.
Nach 20 s wird er schwächer beleuchtet, Berühren macht ihn wieder hell. 1 s halten schaltet ein. Während eines Updates ist Ausschalten gesperrt.
Code: `off_step()` in `main/ui.c`, Animation `outro_draw()` in `main/intro.c`. PC-Vorschau und Test: `sim <ordner> off`.
