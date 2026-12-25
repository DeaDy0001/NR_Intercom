# Gehäuse NR Bodypack (Entwurf V3)

Stand 25.12.2026. Passend zur Platine aus `Platine/Gerber/Gerber_PCB1_2026-12-01.zip` und zu den Fotos der bestückten Platine. Noch nicht gedruckt.
V2 liegt in der Git-Historie (Commit vor dieser Version), V1 in `b973dd8`.

![Front](bilder/front.png)

Außenmaße **66,0 × 135,7 × 45,8 mm** (B × L × T), an den Schultern 76 mm breit, dazu der Gürtelclip und oben rechts 15 mm Antenne.

| | |
|---|---|
| ![Von vorne](bilder/gerade.png) | ![Rückseite](bilder/rueck.png) |
| ![Seite rechts](bilder/seite.png) | ![Unterseite](bilder/unten.png) |
| ![Frontschale innen](bilder/innen_front.png) | ![Rückschale innen](bilder/innen_rueck.png) |

![Explosion](bilder/explo.png)

## Was V3 gegenüber V2 ändert (Außenmaße gleich)

| | V2 | V3 |
|---|---|---|
| Antenne | nur Platz für eine Folie | **WLAN-Stabantenne** rechts neben dem Akku, mit Gegenplatte festgeschraubt, steht oben 15 mm heraus |
| Akkuhalter | direkt auf der Platine | mit 3 bis 4 mm Abstand. Die Stufe in der Rückwand entfällt, es gibt nur noch **eine** Rückschale, druckbar ohne Stützen. |
| XLR | eckige Öffnung | **rund, Ø 24 mm** |
| Klinke | Achse 8,5 mm unter der Platine | **gleiche Höhe wie die XLR** (12,8 mm) |
| C5 | bis 7 mm hoch | USB-Buchse des C5 reicht bis 10,2 mm. Die Rippen und die Blende der Front sind dort ausgespart. |
| Öffnung für die Ladeschale (J7) | offen | **zu** (`DOCK = True` öffnet sie wieder) |
| Gehäuseschraube oben rechts, Griffrillen rechts | bei x = 50, vorhanden | nach innen gerückt, entfallen (Platz für die Antenne) |

## Antenne

| | |
|---|---|
| ![Antenne in der Rückschale](bilder/antenne_akku.png) | ![Gegenplatte](bilder/antenne_klemme.png) |

- Gedacht für die übliche Stabantenne mit SMA-Anschluss: 109 mm lang, unten Ø 10, oben Ø 8 mm (aus dem Foto gemessen).
- Sie liegt in einer Mulde der rechten Wand, hinter dem Drehgeber. Die Gegenplatte (`antennenklemme`) drückt sie mit **2 × M3 × 10** in die Mulde.
- Schrauben lösen, Antenne verschieben, wieder festziehen: 15 mm Überstand sind vorgesehen, bis ca. 25 mm gehen.
  Mehr Überstand bringt voraussichtlich mehr Reichweite, weil der Teil neben den Akkus abgeschirmt ist (nicht gemessen).
- Rutscht sie, einen Streifen Schrumpfschlauch über die Stelle in der Klemme ziehen.
- Das Kabel läuft vom C5 rechts um den Platinenrand. Dort hat die Wand bei y 19 bis 27 eine 1,6 mm tiefe Nut.

## Was V2 gegenüber V1 ändert

| | V1 | V2 |
|---|---|---|
| Wände / Front / Rückwand | 2,4 / 2,0 / 2,4 mm | **3,0 / 3,0 / 3,0 mm**, unten bei XLR und Klinke 5 mm |
| Display | bündig, frei | **1 mm vertieft**, Rahmen überlappt das Glas 1,2 mm und hält es fest |
| Drehknöpfe | stehen frei ab | sitzen in Nischen zwischen zwei 5 mm hohen **Schultern** |
| Verschraubung | Schraube direkt im Kunststoff | **Einschmelzmuttern M3** aus Messing |
| Front innen | glatt | Rippen unter der freien Fläche und zwischen den Schraubdomen |
| Trennfuge | 1,5 mm überlappt | 2,5 mm überlappt |
| Tasten | 0,5 mm Überstand | fast bündig (0,2 mm) mit Fase, weniger versehentliches Drücken |
| Klinke | Hülse stößt an die Außenwand | Senke Ø 17 mm, der Stecker geht 1,2 mm tiefer hinein |
| Gürtelclip, Öse | – | **Clip** (4 × M3) und **Öse 14 × 3,6 mm** für ein Sicherungsband |
| Aussehen | Kasten mit Schriftzug | breite 45°-Kanten, schräge Ecken, Griffrillen, NetRock-Logo |

Geprüft am Modell: keine Kollision mit der Platine oder zwischen den Teilen, dünnste Außenwand 1,45 mm (hinter der Antenne und an der Kabelnut; in der Senke am USB-C 0,9 mm),
Antenne und Platine lassen sich in dieser Reihenfolge einsetzen.
Festigkeit und Sturz sind **nicht** getestet.

## Dateien

| Datei | Inhalt |
|---|---|
| `stl/`, `3mf/` | Druckteile, jedes liegt schon in Druckrichtung |
| `step/` | alle Teile als STEP zum Bearbeiten im CAD, siehe unten |
| `gehaeuse.py` | parametrisches CAD-Skript (CadQuery). Alle Maße stehen oben als Parameter. |
| `bilder.py` | rendert die Bilder aus dem Ausgabeordner von `gehaeuse.py` |
| `logo.json`, `logo_konturen.py` | Konturen des NetRock-Logos und das Skript, das sie aus dem PNG erzeugt |

Neu erzeugen: `pip install cadquery`, dann `python gehaeuse.py`. Das Skript prüft dabei, ob das Gehäuse mit der Platine kollidiert.

## Im CAD bearbeiten (STEP)

STEP enthält die exakte Geometrie (keine Dreiecke wie STL) und lässt sich in jedem CAD-Programm öffnen,
z. B. SolidWorks, Solid Edge, Fusion 360, FreeCAD, Onshape.

| Datei in `step/` | Inhalt |
|---|---|
| `nr-bodypack-zusammenbau.step` | alles zusammen, jedes Teil mit Namen und Farbe, mit der Platine als Klotzmodell |
| `nr-bodypack-frontschale.step`, `-rueckschale.step`, `-antennenklemme.step`, `-tasten.step`, `-s1_kappe.step`, `-clip.step`, `-logo_einlage.step`, `-drehknopf_links/rechts.step` | jedes Teil einzeln |
| `nr-bodypack-platine-klotzmodell.step` | Platine mit Display, Akkus, Buchsen als Klötze, zum Prüfen von Abständen |

- Alle Dateien liegen in **Einbaulage** mit demselben Nullpunkt (linke untere Ecke der Platine, Oberseite der Platine = z 0).
  Importierst du mehrere Dateien in eine Baugruppe, passen sie ohne Verschieben zusammen.
- STEP hat keinen Konstruktionsbaum. Änderungen machst du mit der direkten Bearbeitung des Programms:
  Fläche verschieben, Bohrung im Durchmesser ändern, Ausschnitt hinzufügen. Beispiel Klinkenbuchse:
  die zylindrische Fläche der Öffnung in der Rückschale anwählen und Durchmesser oder Lage ändern.
- Für den Druck danach aus dem CAD als STL oder 3MF exportieren. Die Frontschale mit der Front nach unten drucken,
  die Rückschale mit der Rückwand nach unten.
- Größere Änderungen (Wandstärke, Höhe des Displays, andere Bauteilhöhen) gehen einfacher über die Parameter in `gehaeuse.py`.

## Druckteile

| Teil | Stück | Material | Hinweis |
|---|---|---|---|
| `frontschale` | 1 | PETG oder ASA, dunkel | Front liegt auf dem Druckbett, keine Stützen |
| `rueckschale` | 1 | wie Front | Rückwand liegt auf dem Druckbett, keine Stützen |
| `antennenklemme` | 1 | wie Front | Gegenplatte für die Antenne, flache Seite auf dem Druckbett |
| `clip` | 1 | PETG, ASA oder PA | liegt auf der Seite, damit die Schichten längs im Bügel laufen. Nicht aufrecht drucken, sonst bricht er. |
| `logo_einlage` | 0–1 | weiß | Logo 0,6 mm tief für Mehrfarbdruck, liegt genau passend zur `frontschale` (beide zusammen in den Slicer laden). Ohne Mehrfarbdruck weglassen, dann ist das Logo vertieft. |
| `tasten` | 1 | **transparent oder weiß** (PETG) | Tastenkappen mit Lichtleitern für die LEDs, Tastenflächen liegen auf dem Druckbett |
| `s1_kappe` | 1 | beliebig | Kappe für den Ein/Aus-Taster |
| `drehknopf` | 2 | beliebig | für die Drehgeber. Laut Datenblatt hat die Achse Ø 4,75 mm mit Abflachung, gekaufte Knöpfe für 6-mm-Achsen passen also nicht. Passung noch nicht getestet. |

Schichthöhe 0,2 mm, **4 Wände, 30 % Füllung** (Gyroid).

## Schrauben

- **Gehäuse, von hinten, Senkkopf: 2 × M3 × 35 unten und 2 × M3 × 40 oben.** Sie greifen in **4 Einschmelzmuttern M3** in der Frontschale
  (außen Ø 4,2, Länge 4 mm, Loch Ø 4,0). Zwei gehen unten durch die Platinenlöcher zwischen den Tasten, zwei oben durch die Gehäusewand.
- **Clip: 4 × M3 × 8 Senkkopf** von innen durch die Rückwand in **4 Einschmelzmuttern M3** in der Clip-Platte.
- **Antenne: 2 × M3 × 10 Senkkopf** in **2 Einschmelzmuttern M3** in der Rückschale.
- Optional 1 × M3 × 8 von oben in das linke obere Eckloch der Platine (hält die Platine in der Rückschale, bevor die Front drauf ist).

## Zusammenbau

0. Die 10 Messingmuttern mit dem Lötkolben (ca. 220–240 °C) bündig einschmelzen. Clip anschrauben, die Schraubenköpfe innen mit
   Klebeband abdecken (darüber liegen die Akkuhalter).
1. Tastenleiste von innen in die Frontschale legen.
2. Kappe für S1 von innen in ihr Loch in der rechten Wand stecken.
3. **Mutter und Scheibe von beiden Drehgebern abschrauben**, sonst passt die Platine nicht zwischen die Wände.
4. Antenne einsetzen, bevor die Platine drin ist: schräg von innen durch das Loch oben rechts schieben, in die Mulde legen, Gegenplatte
   anschrauben. Danach das Kabel an die SMA-Buchse schrauben.
5. Antennenkabel am C5 einstecken und am rechten Rand nach unten führen (in die Nut der Wand).
   Platine von oben in die Rückschale legen. Die Achsen der Drehgeber gleiten in die offenen Schlitze.
6. Frontschale gerade von oben aufsetzen. Das Display geht durch das Fenster, die Zungen der Front schließen die Schlitze der Drehgeber.
7. Vier Schrauben von hinten eindrehen, Drehknöpfe aufstecken.

## Maße, die du am echten Bauteil prüfen musst

Diese Werte stammen **nicht** aus einem Datenblatt. „Foto“ heißt: aus den Fotos vom 25.12.2026 ausgemessen, ca. ±0,5 mm. Sie stehen als Parameter oben in `gehaeuse.py`.

| Parameter | Wert | Bedeutung | Woher |
|---|---|---|---|
| `S3_GAP` | 6,6 mm | Abstand Trägerplatine → Unterseite Display-Platine. Daraus folgt: Glas 13,7 mm über der Platine. | Stiftleiste 2,5 mm + Buchse am S3-Board 4,1 mm (aus dem 3D-Modell). **Wichtigstes Maß.** |
| `C5_TOP`, `C5_USB` | 7,3 / 10,2 mm | Oberseite der C5-Platine / Oberkante seiner USB-Buchse über der Platine | Foto. Die Front hat dort innen 11,0 mm Platz. |
| `XLR_AXIS`, `JACK_AXIS` | 12,8 mm | Achse von XLR und Klinke unter der Platine | Foto |
| `XLR_H` | 26 mm | Höhe der XLR-Buchse mit Lasche | Foto |
| `BAT_H` | 25 mm | Akkuhalter mit Zelle und Abstand zur Platine | Foto, bis zur Rückwand bleiben ca. 1,5 mm |
| `ANT_D`, `ANT_DT`, `ANT_L` | 10,2 / 8,0 / 109 mm | Antenne unten, oben, Länge | Foto, **bitte mit dem Messschieber prüfen** |
| `S1_AXIS` | 3,6 mm | Stößelmitte des Ein/Aus-Tasters unter der Platine | Foto |
| `DOCK_Y`, `DOCK_Z` | 31–55,5 / 0,2–5,4 mm | Öffnung für den Pogo-Kontakt J7, derzeit zu (`DOCK = False`) | Schätzung |

Aus Datenblatt, Zeichnung oder Gerber: Platinenkontur und Löcher, Display (Glas 52,9 × 71,3 mm), Taster TS-1187A (1,5 mm hoch),
Drehgeber (Achse 5,5 mm unter der Platine), USB-C (versenkt), Lage aller Bauteile.

## Offene Punkte

- **Schrauben des Display-Boards:** Die vier M2-Löcher für die Abstandsbolzen des Display-Boards liegen laut Bestückungsdruck
  unter den Rändern der Akkuhalter. Bitte prüfen, ob die Schraubenköpfe dort Platz haben. Ohne diese Schrauben hält das Display nur
  über die Stiftleiste und den Rahmen der Front.
- **Funk:** Der größte Teil der Antenne liegt neben den Akkus. Nach dem Zusammenbau mit `c5 status` den RSSI bei 15 und 25 mm Überstand vergleichen.
- **Gürtelclip:** Spalt 5,5 mm, an der Nase 3,6 mm. Klemmkraft nach dem ersten Druck prüfen, Bügeldicke über `CLIP_ARM` ändern.
- **Vibrationsmotor:** Klebeplatz (Ring Ø 10) an der linken Innenwand der Rückschale.
