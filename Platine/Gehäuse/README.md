# Gehäuse NR Bodypack (Entwurf V2)

Stand 23.12.2026. Passend zur Platine aus `Platine/Gerber/Gerber_PCB1_2026-12-01.zip`. Noch nicht gedruckt.
V1 liegt in der Git-Historie (Commit `b973dd8`).

![Front](bilder/front.png)

Außenmaße **66,0 × 135,7 × 45,8 mm** (B × L × T), an den Schultern 76 mm breit, im Akku-Bereich 40,8 mm tief, dazu der Gürtelclip.

| | |
|---|---|
| ![Von vorne](bilder/gerade.png) | ![Rückseite](bilder/rueck.png) |
| ![Seite rechts](bilder/seite.png) | ![Unterseite](bilder/unten.png) |
| ![Frontschale innen](bilder/innen_front.png) | ![Rückschale innen](bilder/innen_rueck.png) |

![Explosion](bilder/explo.png)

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

Geprüft am Modell: keine Kollision mit der Platine oder zwischen den Teilen, dünnste Wand 1,9 mm (Ecke des Innenraums).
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
| `nr-bodypack-frontschale.step`, `-rueckschale.step`, `-rueckschale-flach.step`, `-tasten.step`, `-s1_kappe.step`, `-clip.step`, `-logo_einlage.step`, `-drehknopf_links/rechts.step` | jedes Teil einzeln |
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
| `rueckschale-flach` | 1 | wie Front | **Empfehlung für den ersten Druck:** überall 45,8 mm tief, druckbar **ohne Stützen** |
| `rueckschale` | – | wie Front | Alternative: im Akku-Bereich 5 mm schlanker, braucht **Stützen vom Druckbett** (den größten Teil der rauen Fläche verdeckt der Clip) |
| `clip` | 1 | PETG, ASA oder PA | liegt auf der Seite, damit die Schichten längs im Bügel laufen. Nicht aufrecht drucken, sonst bricht er. |
| `logo_einlage` | 0–1 | weiß | Logo 0,6 mm tief für Mehrfarbdruck, liegt genau passend zur `frontschale` (beide zusammen in den Slicer laden). Ohne Mehrfarbdruck weglassen, dann ist das Logo vertieft. |
| `tasten` | 1 | **transparent oder weiß** (PETG) | Tastenkappen mit Lichtleitern für die LEDs, Tastenflächen liegen auf dem Druckbett |
| `s1_kappe` | 1 | beliebig | Kappe für den Ein/Aus-Taster |
| `drehknopf` | 2 | beliebig | für die Drehgeber. Laut Datenblatt hat die Achse Ø 4,75 mm mit Abflachung, gekaufte Knöpfe für 6-mm-Achsen passen also nicht. Passung noch nicht getestet. |

Schichthöhe 0,2 mm, **4 Wände, 30 % Füllung** (Gyroid).

## Schrauben

- **Gehäuse, von hinten, Senkkopf:** mit `rueckschale-flach` **2 × M3 × 35 unten und 2 × M3 × 40 oben**,
  mit `rueckschale` (Stufe) **4 × M3 × 35**. Sie greifen in **4 Einschmelzmuttern M3** in der Frontschale (außen Ø 4,2, Länge 4 mm, Loch Ø 4,0).
  Zwei gehen unten durch die Platinenlöcher zwischen den Tasten, zwei oben durch die Gehäusewand.
- **Clip: 4 × M3 × 8 Senkkopf** von innen durch die Rückwand in **4 Einschmelzmuttern M3** in der Clip-Platte.
- Optional 2 × M3 × 8 von oben in die oberen Ecklöcher der Platine (hält die Platine in der Rückschale, bevor die Front drauf ist).

## Zusammenbau

0. Die 8 Messingmuttern mit dem Lötkolben (ca. 220–240 °C) bündig einschmelzen. Clip anschrauben, die Schraubenköpfe innen mit
   Klebeband abdecken (darüber liegen die Akkuhalter).
1. Tastenleiste von innen in die Frontschale legen.
2. Kappe für S1 von innen in ihr Loch in der rechten Wand stecken.
3. Platine von oben in die Rückschale legen. Die Achsen der Drehgeber gleiten in die offenen Schlitze.
4. Frontschale gerade von oben aufsetzen. Das Display geht durch das Fenster, die Zungen der Front schließen die Schlitze der Drehgeber.
5. Vier Schrauben von hinten eindrehen, Drehknöpfe aufstecken.

## Maße, die du am echten Bauteil prüfen musst

Diese Werte stammen **nicht** aus einem Datenblatt. Sie stehen als Parameter oben in `gehaeuse.py`.

| Parameter | Wert | Bedeutung | Woher |
|---|---|---|---|
| `S3_GAP` | 6,6 mm | Abstand Trägerplatine → Unterseite Display-Platine. Daraus folgt: Glas 13,7 mm über der Platine. | Stiftleiste 2,5 mm + Buchse am S3-Board 4,1 mm (aus dem 3D-Modell). **Wichtigstes Maß.** |
| `C5_TOP` | 7,0 mm | Höhe des C5-Moduls über der Platine | gilt nur, wenn das Modul **direkt eingelötet** ist. Mit 8,5-mm-Buchsenleisten wären es ca. 15 mm, das passt nicht unter die Front (innen 11,7 mm, unter den Rippen 9,5 mm). |
| `JACK_AXIS`, `JACK_D` | 8,5 / 12 mm | Achshöhe und Loch der 6,35-mm-Klinkenbuchse | Schätzung, nach dem Einlöten nachmessen |
| `XLR_H`, `XLR_AXIS` | 26 / 13 mm | Höhe und Achse der XLR-Kombibuchse XJ-006-SU | Schätzung nach ähnlichen Buchsen, Breite 25,1 mm aus dem Footprint |
| `BAT_H` | 21 mm | Akkuhalter mit Zelle | Schätzung |
| `S1_AXIS` | 3,0 mm | Stößelmitte des Ein/Aus-Tasters unter der Platine | Schätzung |
| `DOCK_Y`, `DOCK_Z` | 31–55,5 / 0,2–5,4 mm | Öffnung für den Pogo-Kontakt J7 in der rechten Wand | Schätzung. Mit `DOCK = False` entfällt die Öffnung. |

Aus Datenblatt, Zeichnung oder Gerber: Platinenkontur und Löcher, Display (Glas 52,9 × 71,3 mm), Taster TS-1187A (1,5 mm hoch),
Drehgeber (Achse 5,5 mm unter der Platine), USB-C (versenkt), Lage aller Bauteile.

## Offene Punkte

- **Schrauben des Display-Boards:** Die vier M2-Löcher für die Abstandsbolzen des Display-Boards liegen laut Bestückungsdruck
  unter den Rändern der Akkuhalter. Bitte prüfen, ob die Schraubenköpfe dort Platz haben. Ohne diese Schrauben hält das Display nur
  über die Stiftleiste und den Rahmen der Front.
- **Antenne:** Oben im Gehäuse sind zwischen Platinenkante und Wand 3,5 mm frei für eine Folien-Antenne am IPEX-Anschluss des C5.
- **Gürtelclip:** Spalt 5,5 mm, an der Nase 3,6 mm. Klemmkraft nach dem ersten Druck prüfen, Bügeldicke über `CLIP_ARM` ändern.
- **Vibrationsmotor:** Klebeplatz (Ring Ø 10) an der linken Innenwand der Rückschale.
