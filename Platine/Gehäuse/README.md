# Gehäuse NR Bodypack (Entwurf V1)

Stand 02.12.2026. Passend zur Platine aus `Platine/Gerber/Gerber_PCB1_2026-12-01.zip`.

![Front](bilder/front.png)

Außenmaße **64,8 × 131,1 × 44,2 mm** (B × L × T), im Akku-Bereich 39,2 mm tief.
Display bündig in der Front, vier beleuchtete Tasten unten, Drehgeber links und rechts, XLR und Klinke an der Unterseite.

| | |
|---|---|
| ![Rückseite](bilder/rueck.png) | ![Unterseite](bilder/unten.png) |
| ![Seite rechts](bilder/seite.png) | ![Explosion](bilder/explo.png) |
| ![Frontschale innen](bilder/innen_front.png) | ![Rückschale innen](bilder/innen_rueck.png) |

## Dateien

| Datei | Inhalt |
|---|---|
| `stl/`, `3mf/` | Druckteile, jedes liegt schon in Druckrichtung |
| `step/` | alle Teile als STEP zum Bearbeiten im CAD, siehe unten |
| `gehaeuse.py` | parametrisches CAD-Skript (CadQuery). Alle Maße stehen oben als Parameter. |

Neu erzeugen: `pip install cadquery`, dann `python gehaeuse.py`. Das Skript prüft dabei, ob das Gehäuse mit der Platine kollidiert.

## Im CAD bearbeiten (STEP)

STEP enthält die exakte Geometrie (keine Dreiecke wie STL) und lässt sich in jedem CAD-Programm öffnen,
z. B. SolidWorks, Solid Edge, Fusion 360, FreeCAD, Onshape.

| Datei in `step/` | Inhalt |
|---|---|
| `nr-bodypack-zusammenbau.step` | alles zusammen, jedes Teil mit Namen und Farbe, mit der Platine als Klotzmodell |
| `nr-bodypack-frontschale.step`, `-rueckschale.step`, `-rueckschale-flach.step`, `-tasten.step`, `-s1_kappe.step`, `-drehknopf_links/rechts.step` | jedes Teil einzeln |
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
| `rueckschale` | 1 | wie Front | Stufe in der Rückseite: **Stützen vom Druckbett** unter dem schlanken Teil |
| `rueckschale-flach` | – | wie Front | Alternative ohne Stufe (überall 44,2 mm tief), druckbar **ohne Stützen** |
| `tasten` | 1 | **transparent oder weiß** (PETG) | Tastenkappen mit Lichtleitern für die LEDs, Tastenflächen liegen auf dem Druckbett |
| `s1_kappe` | 1 | beliebig | Kappe für den Ein/Aus-Taster |
| `drehknopf` | 2 | beliebig | für die Drehgeber. Laut Datenblatt hat die Achse Ø 4,75 mm mit Abflachung, gekaufte Knöpfe für 6-mm-Achsen passen also nicht. Passung noch nicht getestet. |

Schichthöhe 0,2 mm, 3 Wände, 20 % Füllung.

## Schrauben

- **4 × M3 × 35 Senkkopf** von hinten. Sie schneiden sich ihr Gewinde direkt in die Frontschale (Kernloch 2,6 mm).
  Zwei gehen unten durch die Platinenlöcher zwischen den Tasten, zwei oben durch die Gehäusewand.
- Optional 2 × M3 × 8 von oben in die oberen Ecklöcher der Platine (hält die Platine in der Rückschale, bevor die Front drauf ist).

## Zusammenbau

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
| `C5_TOP` | 7,0 mm | Höhe des C5-Moduls über der Platine | gilt nur, wenn das Modul **direkt eingelötet** ist. Mit 8,5-mm-Buchsenleisten wären es ca. 15 mm, das passt nicht unter die Front (innen 11,7 mm). |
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
  über die Stiftleiste. Mit `LIP_T = 0.8` bekommt die Front einen Rahmen, der das Glas 1 mm überlappt und festhält (dann nicht mehr ganz bündig).
- **Antenne:** Oben im Gehäuse sind zwischen Platinenkante und Wand 3,5 mm frei für eine Folien-Antenne am IPEX-Anschluss des C5.
- **Gürtelclip:** noch nicht vorgesehen.
- **Vibrationsmotor:** Klebeplatz (Ring Ø 10) an der linken Innenwand der Rückschale.
