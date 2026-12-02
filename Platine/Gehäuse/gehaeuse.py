#!/usr/bin/env python3
"""NR Bodypack: parametrisches Gehäuse (CadQuery).

Aufruf:  python gehaeuse.py [Ausgabeordner]
         python gehaeuse.py --flach [Ausgabeordner]   nur die Rückschale ohne Stufe (druckbar ohne Stützen)
Braucht: pip install cadquery

Koordinaten (wie die Platine von der Display-Seite gesehen):
  x = 0 … 59      links → rechts
  y = 0 … 116,7   0 = Kante mit XLR/Klinke/Tasten, 116,7 = Kante am Display
  z = 0           Oberseite der Trägerplatine, +z zeigt zur Front (Display)

Alle Maße in mm. Werte mit "ANNAHME" stammen nicht aus einem Datenblatt und müssen am Bauteil nachgemessen werden.
"""
import os
import sys
import cadquery as cq

# ============================================================== Parameter
# ---- Platine (aus dem Gerber vom 01.12.2026)
PCB_W, PCB_L, PCB_T = 59.0, 116.7, 1.6
USB_NOTCH = (52.59, 59.0, 57.08, 66.08)            # x0, x1, y0, y1 Kerbe für J1
SCREWS = [(3.05, 113.65), (55.82, 113.65), (29.72, 4.81), (29.72, 17.64)]   # 3,5-mm-Löcher für das Gehäuse

# ---- Display-Board Waveshare ESP32-S3-Touch-LCD-2.8B (aus STEP + Zeichnung)
S3_GAP = 6.6            # ANNAHME: Abstand Trägerplatine → Unterseite S3-Platine (Stiftleiste 2,5 + Buchse 4,1)
S3_STACK = 7.1          # Unterseite S3-Platine → Glas-Vorderseite (Zeichnung)
S3_C = (29.40, 86.13)   # Lage des Nullpunkts der STEP-Datei auf der Trägerplatine
GLASS = (2.95, 55.85, 48.48, 119.78)                # Deckglas 52,9 × 71,3
GLASS_T, GLASS_R = 1.1, 3.0
S3_PCB = (5.44, 53.36, 50.27, 116.99)
GLASS_GAP = 0.35        # Luft um das Glas im Fenster
LIP_T, LIP_W = 0.0, 1.0 # 0 = Glas bündig mit der Front. z. B. 0.8 = Rahmen 0,8 mm über dem Glas, der es 1 mm überlappt und festhält

# ---- Bauteile Unterseite
BAT_H = 21.0            # ANNAHME: Halter + 18650-Zelle über der Platine
BAT = [(8.3, 29.2, 37.7, 114.4), (29.5, 50.4, 37.7, 114.4)]
XLR_X, XLR_W = 14.35, 25.1          # Achse und Breite der Kombibuchse J5 (Footprint)
XLR_H = 26.0            # ANNAHME: Höhe der XLR-Buchse über der Platine
XLR_AXIS = 13.0         # ANNAHME: Achse der XLR-Buchse über der Platine
XLR_OPEN = (23.6, 24.0, 6.0)        # Öffnung Breite, Höhe, Eckenradius
JACK_X = 44.77          # Achse der 6,35-mm-Klinkenbuchse J6 (Mitte der beiden Pin-Reihen)
JACK_AXIS = 8.5         # ANNAHME: Achse der Klinkenbuchse über der Platine  ← nach dem Einlöten nachmessen
JACK_D = 12.0           # ANNAHME: Durchmesser der Öffnung
JACK_H = 16.0           # ANNAHME: Höhe des Buchsenkörpers (nur für die Kollisionsprüfung)
ENC = [(97.14, -1), (97.01, +1)]    # y der Drehgeber-Achsen, Richtung (−1 = nach links, +1 = nach rechts)
ENC_AXIS = 5.5          # Achse unter der Platine (Datenblatt ED089050)
ENC_SLOT = 7.0          # Schlitzbreite für die Buchse Ø 6
USB_Y, USB_Z = 61.58, -1.58         # Mitte der USB-C-Buchse J1 (versenkt, 1,6-mm-Platine)
USB_OPEN = (9.8, 4.0)               # Öffnung
USB_RECESS = (13.0, 7.2, 0.9)       # Senke außen: Breite, Höhe, Restwandstärke
S1_Y = 78.05            # Mitte Ein/Aus-Taster S1
S1_AXIS = 3.0           # ANNAHME: Stößelmitte unter der Platine
DOCK = True             # Öffnung für den 9-poligen Pogo-Kontakt J7 in der rechten Wand
DOCK_Y, DOCK_Z = (31.0, 55.5), (0.2, 5.4)           # ANNAHME: Lage und Höhe

# ---- Bauteile Oberseite
KEYS_X = [5.21, 20.45, 37.85, 53.72]                # Taster T1–T4
KEY_SW_Y, KEY_LED_Y = 7.35, 3.28                    # Taster / LED
KEY_SW_H = 1.5          # TS-1187A-S16 (Datenblatt)
KEY_W, KEY_H, KEY_R = 8.6, 9.2, 1.8                 # Öffnung in der Front
KEY_CY = 5.3
KEY_PROUD = 0.5         # Überstand der Tastenkappe
C5 = (29.5, 52.5, 20.7, 48.7)
C5_TOP = 7.0            # ANNAHME: C5-Modul direkt eingelötet. Mit 8,5-mm-Buchsenleisten wären es ca. 15 mm (passt dann nicht)

# ---- Gehäuse
WALL = 2.4              # Seitenwände
WALL_B = 2.4            # Rückwand
WALL_TOP = 7.4          # obere Wand: massiv, darin sitzen die zwei oberen Gehäuseschrauben (außerhalb vom Displayglas)
TOP_SCREWS_X = (9.0, 50.0)
T_FRONT = 2.0           # Frontplatte
CLR = 0.5               # Luft Platine → Wand
Y_BOTTOM, Y_TOP = -1.0, 120.3       # Innenkante unten / oben (oben 3,5 mm Platz für eine Folien-Antenne)
R_OUT = 6.0             # Eckenradius außen
R_IN_B, R_IN_T = 2.0, 5.0           # Eckenradius innen unten / oben
CH_F, CH_B = 1.2, 2.0   # Fase Frontkante / Rückkante
Z_SPLIT, LAP, LAP_GAP = 2.0, 1.5, 0.15              # Trennfuge, Überlappung, Spiel
FLACH = "--flach" in sys.argv
STEP_ON = not FLACH     # Rückseite im Akku-Bereich schlanker als unten an der XLR-Buchse (braucht Stützen beim Druck)
LABEL = "NR INTERCOM"   # vertiefter Schriftzug auf der Front ("" = keiner)
PILOT = 2.6             # Kernloch für M3 direkt in Kunststoff (für Einschmelzmuttern M3: 4,0)
SCREW_D, SCREW_HEAD = 3.4, 6.4                      # Durchgang und Senkkopf M3

EPS = 0.01
Z_GLASS = S3_GAP + S3_STACK                         # Vorderseite Displayglas
Z_F = Z_GLASS + LIP_T                               # Front (bündig mit dem Glas, wenn LIP_T = 0)
Z_B = -(PCB_T + max(BAT_H, XLR_H) + 0.5 + WALL_B)   # Außenseite Rückwand
XO0, XO1 = -CLR - WALL, PCB_W + CLR + WALL
YO0, YO1 = Y_BOTTOM - WALL, Y_TOP + WALL_TOP
TOP_SCREW_Y = Y_TOP + 2.2
XI0, XI1 = -CLR, PCB_W + CLR
Z_CEIL = Z_F - T_FRONT
Z_FLOOR = Z_B + WALL_B
# Stufe in der Rückseite: unten (XLR, Klinke) volle Tiefe, darüber (Akkus) schlanker
STEP = max(0.0, XLR_H - BAT_H) if STEP_ON else 0.0
Y_STEP_I = 31.8                                     # innen: Beginn der Schräge (hinter XLR- und Klinkenkörper)
Y_STEP_O = Y_STEP_I + WALL_B * 0.414                # außen: so versetzt, dass die Schräge die volle Wandstärke hat
Z_B_T, Z_FLOOR_T = Z_B + STEP, Z_FLOOR + STEP       # Rückwand / Boden im schlanken Teil


# ============================================================== Helfer
def box(x0, x1, y0, y1, z0, z1):
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def cyl_z(x, y, r, z0, z1):
    return cq.Workplane("XY").circle(r).extrude(z1 - z0).translate((x, y, z0))


def cyl_x(y, z, r, x0, x1):
    return cq.Workplane("XY").circle(r).extrude(x1 - x0).rotate((0, 0, 0), (0, 1, 0), 90).translate((x0, y, z))


def cyl_y(x, z, r, y0, y1):
    return cq.Workplane("XY").circle(r).extrude(y1 - y0).rotate((0, 0, 0), (1, 0, 0), -90).translate((x, y0, z))


def prism(x0, x1, y0, y1, rb, rt, z0, z1):
    """Rechteck mit runden Ecken (unten rb, oben rt), von z0 bis z1."""
    s = 0.70710678
    w = (cq.Workplane("XY").moveTo(x0 + rb, y0).lineTo(x1 - rb, y0)
         .threePointArc((x1 - rb + rb * s, y0 + rb - rb * s), (x1, y0 + rb)).lineTo(x1, y1 - rt)
         .threePointArc((x1 - rt + rt * s, y1 - rt + rt * s), (x1 - rt, y1)).lineTo(x0 + rt, y1)
         .threePointArc((x0 + rt - rt * s, y1 - rt + rt * s), (x0, y1 - rt)).lineTo(x0, y0 + rb)
         .threePointArc((x0 + rb - rb * s, y0 + rb - rb * s), (x0 + rb, y0)).close())
    return w.extrude(z1 - z0).translate((0, 0, z0))


def slot_y(xc, zc, w, h, r, y0, y1):
    """Öffnung mit runden Ecken in einer Wand quer zu y (Breite in x, Höhe in z)."""
    s = cq.Workplane("XY").rect(w, h).extrude(y1 - y0).edges("|Z").fillet(r)
    return s.rotate((0, 0, 0), (1, 0, 0), -90).translate((xc, y0, zc))


def slot_x(yc, zc, w, h, r, x0, x1):
    """Öffnung mit runden Ecken in einer Wand quer zu x (Breite in y, Höhe in z)."""
    s = cq.Workplane("XY").rect(h, w).extrude(x1 - x0).edges("|Z").fillet(r)
    return s.rotate((0, 0, 0), (0, 1, 0), 90).translate((x0, yc, zc))


def step_block(y0, z0):
    """Keil + Block, der ab y0 die Rückseite um STEP anhebt (45°-Schräge)."""
    pts = [(y0, z0 - 60), (y0, z0), (y0 + STEP, z0 + STEP), (400, z0 + STEP), (400, z0 - 60)]
    return cq.Workplane("YZ").polyline(pts).close().extrude(400).translate((-150, 0, 0))


def cavity(e=0.0, z0=None, z1=None):
    c = prism(XI0 - e, XI1 + e, Y_BOTTOM - e, Y_TOP + e, R_IN_B + e, R_IN_T + e,
              Z_FLOOR if z0 is None else z0, Z_CEIL if z1 is None else z1)
    if STEP > 0 and z0 is None:
        c = c.cut(step_block(Y_STEP_I, Z_FLOOR))
    return c


def window(e=0.0, z0=0.0, z1=1.0):
    g = GLASS_GAP + e
    return prism(GLASS[0] - g, GLASS[1] + g, GLASS[2] - g, GLASS[3] + g, GLASS_R + g, GLASS_R + g, z0, z1)


def key_rect(xc, e, z0, z1, r=None):
    r = KEY_R if r is None else r
    return prism(xc - KEY_W / 2 - e, xc + KEY_W / 2 + e, KEY_CY - KEY_H / 2 - e, KEY_CY + KEY_H / 2 + e,
                 max(r + e, 0.3), max(r + e, 0.3), z0, z1)


# ============================================================== Grundkörper
def shells():
    outer = prism(XO0, XO1, YO0, YO1, R_OUT, R_OUT, Z_B, Z_F)
    outer = outer.faces(">Z").edges().chamfer(CH_F)
    if STEP > 0:
        outer = outer.cut(step_block(Y_STEP_O, Z_B))
        xm = (XO0 + XO1) / 2

        def back_edge(e):
            c = e.Center(); bb = e.BoundingBox()
            if bb.zmax > Z_B_T + 0.01:
                return False                                  # senkrechte Kanten und Front
            inner_line = abs(c.x - xm) < 10 and Y_STEP_O - 0.1 < c.y < Y_STEP_O + STEP + 0.1
            return not inner_line                             # die beiden Knicklinien der Schräge bleiben scharf
        outer = outer.newObject([e for e in outer.edges().vals() if back_edge(e)]).chamfer(CH_B)
    else:
        outer = outer.faces("<Z").edges().chamfer(CH_B)
    body = outer.cut(cavity())
    big = 400
    back = body.intersect(box(-big, big, -big, big, Z_B - 1, Z_SPLIT))
    lap_out = prism(XO0, XO1, YO0, YO1, R_OUT, R_OUT, Z_SPLIT - EPS, Z_SPLIT + LAP).cut(
        cavity(WALL / 2 + LAP_GAP / 2, Z_SPLIT - 1, Z_SPLIT + LAP + 1))
    back = back.union(lap_out)
    front = body.intersect(box(-big, big, -big, big, Z_SPLIT + LAP, Z_F + 1))
    lap_in = cavity(WALL / 2 - LAP_GAP / 2, Z_SPLIT + LAP_GAP, Z_SPLIT + LAP + EPS).cut(cavity(0, Z_SPLIT - 1, Z_SPLIT + LAP + 1))
    front = front.union(lap_in)
    return back, front


# ============================================================== Rückschale
def back_shell(back):
    zp = -PCB_T                                      # Auflage = Unterseite der Platine
    add = []
    # Schraubdome: Ecken oben kräftig und an der Wand, unten in der Mitte schlank zwischen XLR und Klinke
    fl = lambda y: (Z_FLOOR_T if y > Y_STEP_I + STEP else Z_FLOOR) - EPS      # Boden an der Stelle y
    for (x, y) in SCREWS[:2]:
        t = cyl_z(x, y, 3.5, fl(y), zp)
        wall_x0, wall_x1 = (XI0 - EPS, x) if x < PCB_W / 2 else (x, XI1 + EPS)
        t = t.union(box(wall_x0, wall_x1, y - 3.5, y + 3.5, fl(y), zp))
        t = t.intersect(box(-50, 150, 110.7, 200, -100, 100))        # Platz für C16
        add.append(t)
    for (x, y) in SCREWS[2:]:
        add.append(cyl_z(x, y, 2.7, Z_FLOOR - EPS, zp).intersect(box(x - 2.3, x + 2.45, y - 5, y + 5, -100, 100)))   # flach zu XLR / Klinke
    xm = SCREWS[2][0]
    add.append(box(xm - 0.8, xm + 0.8, Y_BOTTOM - EPS, SCREWS[3][1], Z_FLOOR - EPS, zp))     # Steg zwischen den Domen
    # Auflagerippen an den Seitenwänden und oben
    for y in (20.0, 45.0, 70.0, 106.0):
        add.append(box(XI0 - EPS, XI0 + 1.3, y - 0.6, y + 0.6, fl(y), zp))
    for y in (20.0, 45.0, 70.5, 88.5, 106.0):
        add.append(box(XI1 - 1.3, XI1 + EPS, y - 0.6, y + 0.6, fl(y), zp))
    for x in (12.0, 47.0):
        add.append(box(x - 0.75, x + 0.75, PCB_L - 0.7, Y_TOP + EPS, fl(PCB_L), zp))
        add.append(box(x - 0.75, x + 0.75, PCB_L + 0.4, Y_TOP + EPS, zp - EPS, Z_SPLIT))    # Anschlag Platinenkante
    # Ring als Klebeplatz für den Vibrationsmotor (Ø 10) an der linken Innenwand
    ring = cyl_x(58.0, -12.0, 6.0, XI0 - EPS, XI0 + 0.8).cut(cyl_x(58.0, -12.0, 5.3, XI0 - 1, XI0 + 2))
    add.append(ring)
    for a in add:
        back = back.union(a)

    cut = []
    for (x, y) in SCREWS[:2]:                        # Auflage oben: Kernloch für eine optionale Schraube M3 × 8 von oben
        cut.append(cyl_z(x, y, PILOT / 2, zp - 10, 1))
    for (x, y) in SCREWS[2:] + [(tx, TOP_SCREW_Y) for tx in TOP_SCREWS_X]:      # die vier Gehäuseschrauben von hinten
        zb = Z_B_T if y > Y_STEP_O + STEP else Z_B
        cut.append(cyl_z(x, y, SCREW_D / 2, Z_B - 1, Z_SPLIT + LAP + 1))
        cone = (cq.Workplane("XY").circle(SCREW_HEAD / 2).workplane(offset=(SCREW_HEAD - SCREW_D) / 2)
                .circle(SCREW_D / 2).loft().translate((x, y, zb)))
        cut.append(cone)
    # XLR-Kombibuchse und Klinke in der unteren Stirnwand
    cut.append(slot_y(XLR_X, -PCB_T - XLR_AXIS, XLR_OPEN[0], XLR_OPEN[1], XLR_OPEN[2], YO0 - 1, Y_BOTTOM + 0.5))
    cut.append(cyl_y(JACK_X, -PCB_T - JACK_AXIS, JACK_D / 2, YO0 - 1, Y_BOTTOM + 0.5))
    # Drehgeber: nach oben offene Schlitze (die Platine wird von oben eingelegt)
    for (y, d) in ENC:
        x0, x1 = (XO0 - 1, XI0 + 0.5) if d < 0 else (XI1 - 0.5, XO1 + 1)
        za = -PCB_T - ENC_AXIS
        cut.append(cyl_x(y, za, ENC_SLOT / 2, x0, x1))
        cut.append(box(x0, x1, y - ENC_SLOT / 2, y + ENC_SLOT / 2, za, Z_SPLIT + LAP + 1))
    # USB-C: Öffnung + Senke außen, damit der Stecker ganz hineingeht
    cut.append(slot_x(USB_Y, USB_Z, USB_OPEN[0], USB_OPEN[1], USB_OPEN[1] / 2 - 0.05, XI1 - 0.5, XO1 + 1))
    cut.append(slot_x(USB_Y, USB_Z, USB_RECESS[0], USB_RECESS[1], 2.5, XI1 + USB_RECESS[2], XO1 + 1))
    # Ein/Aus-Taster S1: Loch für die Tastenkappe + Tasche innen für ihren Bund
    zs = -PCB_T - S1_AXIS
    cut.append(slot_x(S1_Y, zs, 5.4, 4.4, 1.0, XI1 - 0.5, XO1 + 1))
    cut.append(box(XI1 - 0.5, XI1 + 1.2, S1_Y - 4.0, S1_Y + 4.0, zs - 3.5, zs + 3.5))
    if DOCK:
        cut.append(box(XI1 - 0.5, XO1 + 1, DOCK_Y[0], DOCK_Y[1], DOCK_Z[0], Z_SPLIT + LAP + 1))
    for c in cut:
        back = back.cut(c)
    return back


# ============================================================== Frontschale
def front_shell(front):
    add = []
    # Blende um das Displayfenster (versteift die Front, schirmt Streulicht ab)
    add.append(window(1.0, Z_CEIL - 3.1, Z_CEIL + EPS).cut(window(0, Z_CEIL - 4, Z_CEIL + 1)))
    # Niederhalter: drücken die Platine oben links und rechts am Rand auf die Auflagen der Rückschale
    for (x0, x1, g0, g1) in ((XI0 - EPS, 1.0, 0.15, 0.0), (PCB_W - 1.0, XI1 + EPS, 0.0, 0.15)):
        add.append(box(x0, x1, 104.0, 108.0, Z_SPLIT + LAP_GAP, Z_CEIL + EPS))
        add.append(box(x0 + EPS + g0, x1 - EPS - g1, 104.0, 108.0, 0, Z_SPLIT + LAP_GAP + EPS))   # unterhalb der Fuge mit Luft zur Rückschale
    # Schraubdome unten (durch die Platinenlöcher zwischen den Tasten)
    for (x, y) in SCREWS[2:]:
        b = cyl_z(x, y, 3.0, 0, Z_CEIL + EPS)
        add.append(b.intersect(box(x - 5, x + 2.6, y - 5, y + 5, -1, 50)))       # abgeflacht zur Taste T3 hin
    # Zungen, die die Drehgeber-Schlitze der Rückschale schließen
    for (y, d) in ENC:
        x0, x1 = (XO0, XI0) if d < 0 else (XI1, XO1)
        za = -PCB_T - ENC_AXIS
        t = box(x0, x1, y - ENC_SLOT / 2 + 0.2, y + ENC_SLOT / 2 - 0.2, za + 2.5, Z_SPLIT + LAP + EPS)
        add.append(t.cut(cyl_x(y, za, ENC_SLOT / 2, x0 - 1, x1 + 1)))
    for a in add:
        front = front.union(a)

    if LIP_T > 0:                                    # Rahmen hält das Glas: sichtbares Fenster kleiner, Tasche fürs Glas dahinter
        cut = [window(-LIP_W, Z_CEIL - 1, Z_F + 1), window(0, Z_CEIL - 1, Z_GLASS + 0.1)]
    else:
        cut = [window(0, Z_CEIL - 1, Z_F + 1)]
    for xc in KEYS_X:
        cut.append(key_rect(xc, 0, Z_CEIL - 1, Z_F + 1))
    for (x, y) in SCREWS[2:]:
        cut.append(cyl_z(x, y, PILOT / 2, -1, 8.5))
    for tx in TOP_SCREWS_X:
        cut.append(cyl_z(tx, TOP_SCREW_Y, PILOT / 2, Z_SPLIT - 1, Z_F - 3.0))
    if DOCK:
        cut.append(box(XI1 - 0.5, XO1 + 1, DOCK_Y[0], DOCK_Y[1], Z_SPLIT - 1, DOCK_Z[1]))
    for c in cut:
        front = front.cut(c)
    if LABEL:
        try:
            txt = (cq.Workplane("XY").workplane(offset=Z_F - 0.4)
                   .text(LABEL, 3.4, 0.6, halign="left", valign="center", kind="bold", combine=False)
                   .translate((XI0 + 4.0, GLASS[2] - GLASS_GAP - 5.2, 0)))
            front = front.cut(txt)
        except Exception as e:                               # Schrift ist nur Zierde
            print("  Schriftzug übersprungen:", e)
    return front


# ============================================================== Kleinteile
def key_strip():
    """Vier Tastenkappen an einem Steg, aus transparentem oder weißem Material drucken (Lichtleiter für die LEDs)."""
    z_fl0, z_fl1 = Z_CEIL - 1.3, Z_CEIL - 0.2
    parts = None
    for xc in KEYS_X:
        cap = key_rect(xc, -0.2, z_fl0, Z_F + KEY_PROUD).faces(">Z").edges().chamfer(0.5)
        fl = key_rect(xc, 0.8, z_fl0, z_fl0 + 0.3)
        fl2 = (cq.Workplane("XY").add(key_rect(xc, 0.8, 0, 0.01).faces("<Z").wires().val()).toPending()
               .workplane(offset=z_fl1 - z_fl0 - 0.3).add(key_rect(xc, -0.2, 0, 0.01).faces("<Z").wires().val()).toPending()
               .loft().translate((0, 0, z_fl0 + 0.3)))
        plunger = cyl_z(xc, KEY_SW_Y, 1.6, KEY_SW_H + 0.05, z_fl0 + EPS)
        pipe = box(xc - 1.6, xc + 1.6, KEY_LED_Y - 1.6, KEY_LED_Y + 1.6, 1.4, z_fl0 + EPS)
        k = cap.union(fl).union(fl2).union(plunger).union(pipe)
        parts = k if parts is None else parts.union(k)
    y1 = KEY_CY + KEY_H / 2 + 0.8
    bar = box(KEYS_X[0], KEYS_X[-1], y1 - 1.2, y1, z_fl0, z_fl0 + 0.8)
    return parts.union(bar)


def s1_cap():
    zs = -PCB_T - S1_AXIS
    body = slot_x(S1_Y, zs, 5.0, 4.0, 0.9, PCB_W + 0.2, XO1 + 0.6)
    flange = slot_x(S1_Y, zs, 7.4, 6.4, 1.0, PCB_W + 0.2, PCB_W + 1.2)
    return body.union(flange)


def knob():
    """Drehknopf für die Drehgeber (D-Achse Ø 4,75, Fläche auf 4,0)."""
    k = cq.Workplane("XY").circle(7.5).extrude(12.0).faces(">Z").edges().chamfer(1.2).faces("<Z").edges().chamfer(0.5)
    bore = cq.Workplane("XY").circle(2.45).extrude(9.5).intersect(box(-5, 1.65, -5, 5, -1, 20))
    k = k.cut(bore)
    for i in range(24):                              # feine Rillen am Umfang
        k = k.cut(box(7.2, 8.0, -0.35, 0.35, 1.5, 10.0).rotate((0, 0, 0), (0, 0, 1), i * 15))
    return k


# ============================================================== Platine als Klotzmodell (Kollisionsprüfung, Bilder)
def dummy():
    zb = -PCB_T
    d = {}
    pcb = box(0, PCB_W, 0, PCB_L, zb, 0).cut(box(USB_NOTCH[0], USB_NOTCH[1] + 1, USB_NOTCH[2], USB_NOTCH[3], zb - 1, 1))
    for (x, y) in SCREWS:
        pcb = pcb.cut(cyl_z(x, y, 1.75, zb - 1, 1))
    d["pcb"] = pcb
    g = S3_GAP
    d["glas"] = prism(*GLASS, GLASS_R, GLASS_R, Z_GLASS - GLASS_T, Z_GLASS)
    d["s3"] = (box(S3_PCB[0], S3_PCB[1], S3_PCB[2], S3_PCB[3], g, Z_GLASS - GLASS_T)
               .union(box(8.45, 15.05, 77.77, 108.27, g - 4.1, g))                      # Buchsenleiste
               .union(box(24.61, 34.19, 49.39, 56.92, g - 3.25, g)))                    # USB-C des S3-Boards
    for i, (sx, sy) in enumerate([(8.94, 113.47), (49.86, 113.47), (8.94, 53.79), (49.86, 53.79)]):
        d["s3"] = d["s3"].union(box(sx - 2.75, sx + 2.75, sy - 2.75, sy + 2.75, g - 4.0, g))
    d["c5"] = box(C5[0], C5[1], C5[2], C5[3], 0, C5_TOP)
    d["akku"] = box(*BAT[0], zb - BAT_H, zb).union(box(*BAT[1], zb - BAT_H, zb))
    d["xlr"] = box(XLR_X - XLR_W / 2, XLR_X + XLR_W / 2, -0.4, 29.5, zb - XLR_H, zb)
    d["klinke"] = box(32.7, 56.8, 7.4, 31.3, zb - JACK_H, zb).union(
        cyl_y(JACK_X, zb - JACK_AXIS, 5.0, -0.6, 8.3))
    enc = None
    for (y, s) in ENC:
        za = zb - ENC_AXIS
        if s < 0:
            e = box(3.0, 7.8, y - 3.85, y + 3.85, zb - 9.4, zb).union(cyl_x(y, za, 3.0, -2.0, 3.0)).union(cyl_x(y, za, 2.4, -15.0, -2.0))
        else:
            e = box(51.2, 56.0, y - 3.85, y + 3.85, zb - 9.4, zb).union(cyl_x(y, za, 3.0, 56.0, 61.0)).union(cyl_x(y, za, 2.4, 61.0, 74.0))
        enc = e if enc is None else enc.union(e)
    d["drehgeber"] = enc
    d["s1"] = box(51.2, 56.5, 74.2, 81.7, zb - 5.0, zb).union(box(56.5, 59.0, 76.3, 79.8, zb - S1_AXIS - 1.5, zb - S1_AXIS + 1.5))
    d["usb"] = box(52.6, 59.0, USB_Y - 4.47, USB_Y + 4.47, USB_Z - 1.58, USB_Z + 1.58)
    d["elko"] = cyl_z(6.48, 33.64, 3.3, zb - 7.7, zb).union(cyl_z(15.88, 33.64, 3.3, zb - 7.7, zb)).union(cyl_z(54.23, 106.54, 3.3, zb - 7.7, zb))
    sw = None
    for xc in KEYS_X:
        s = box(xc - 2.6, xc + 2.6, KEY_SW_Y - 2.6, KEY_SW_Y + 2.6, 0, 1.2).union(cyl_z(xc, KEY_SW_Y, 1.4, 1.2, KEY_SW_H)).union(
            box(xc - 1.1, xc + 1.1, KEY_LED_Y - 1.0, KEY_LED_Y + 1.0, 0, 0.85))
        sw = s if sw is None else sw.union(s)
    d["taster"] = sw
    d["pogo"] = box(53.7, 59.0, 31.5, 55.0, 0, 5.0)
    return d


def check(parts, dm):
    ok = True
    for pn, p in parts.items():
        for dn, s in dm.items():
            if pn == "tasten" and dn == "taster":
                tol = 0.2
            else:
                tol = 0.05
            v = p.intersect(s).val().Volume() if p.intersect(s).vals() else 0.0
            if v > tol:
                ok = False
                bb = p.intersect(s).val().BoundingBox()
                print(f"  KOLLISION {pn} ↔ {dn}: {v:.1f} mm³ bei x {bb.xmin:.1f}..{bb.xmax:.1f} y {bb.ymin:.1f}..{bb.ymax:.1f} z {bb.zmin:.1f}..{bb.zmax:.1f}")
    return ok


# ============================================================== Ausgabe
def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
    os.makedirs(out, exist_ok=True)
    back0, front0 = shells()
    if FLACH:
        b = back_shell(back0)
        print(f"Rückschale flach: {Z_F - Z_B:.1f} mm tief, gültig {b.val().isValid()},",
              "keine Kollision" if check({"rueckschale-flach": b}, dummy()) else "KOLLISION")
        cq.exporters.export(b, os.path.join(out, "nr-bodypack-rueckschale-flach.step"))        # Einbaulage
        b = b.translate((0, 0, -b.val().BoundingBox().zmin))
        for ext in ("stl", "3mf"):
            cq.exporters.export(b, os.path.join(out, f"nr-bodypack-rueckschale-flach.{ext}"), tolerance=0.02, angularTolerance=0.15)
        return
    parts = {"rueckschale": back_shell(back0), "frontschale": front_shell(front0), "tasten": key_strip(), "s1_kappe": s1_cap()}
    dm = dummy()
    print(f"Außenmaße: {XO1 - XO0:.1f} × {YO1 - YO0:.1f} × {Z_F - Z_B:.1f} mm (B × L × T), Front z = {Z_F:.1f}, Rückwand z = {Z_B:.1f}")
    print(f"Schrauben von hinten, M3 Senkkopf: unten 2 × M3 × {5 * round(((-Z_B) + 5.5) / 5):.0f} (Spitze bis z = +8), "
          f"oben 2 × M3 × {5 * round(((-Z_B_T) + 8.5) / 5):.0f} (Spitze bis z = +{Z_F - 3.0:.1f})")
    for n, p in parts.items():
        v = p.val()
        print(f"  {n}: Volumen {v.Volume() / 1000:.1f} cm³, gültig {v.isValid()}, Körper {len(p.solids().vals())}")
    print("Kollisionsprüfung:", "keine Kollision" if check(parts, dm) else "siehe oben")

    # Druckrichtung: jede Datei liegt so, wie sie gedruckt wird
    zmin = lambda w: w.val().BoundingBox().zmin
    flip = lambda w: w.rotate((0, 0, 0), (0, 1, 0), 180)
    pr = {
        "rueckschale": parts["rueckschale"],
        "frontschale": flip(parts["frontschale"]),
        "tasten": flip(parts["tasten"]),
        "s1_kappe": parts["s1_kappe"].rotate((0, 0, 0), (0, 1, 0), -90),
        "drehknopf": knob(),
    }
    for n, p in pr.items():
        p = p.translate((0, 0, -zmin(p)))
        cq.exporters.export(p, os.path.join(out, f"nr-bodypack-{n}.stl"), tolerance=0.02, angularTolerance=0.15)
        cq.exporters.export(p, os.path.join(out, f"nr-bodypack-{n}.3mf"), tolerance=0.02, angularTolerance=0.15)
    # STEP zum Weiterbearbeiten im CAD: jedes Teil einzeln, alle in Einbaulage (passen beim Import zusammen)
    kn_l = knob().rotate((0, 0, 0), (0, 1, 0), -90).translate((XO0 - 1.0, ENC[0][0], -PCB_T - ENC_AXIS))
    kn_r = knob().rotate((0, 0, 0), (0, 1, 0), 90).translate((XO1 + 1.0, ENC[1][0], -PCB_T - ENC_AXIS))
    cad = dict(parts); cad["drehknopf_links"] = kn_l; cad["drehknopf_rechts"] = kn_r
    board = cq.Compound.makeCompound([o for p in dm.values() for o in p.vals()])
    for n, p in cad.items():
        cq.exporters.export(p, os.path.join(out, f"nr-bodypack-{n}.step"))
    cq.exporters.export(board, os.path.join(out, "nr-bodypack-platine-klotzmodell.step"))
    col = {"rueckschale": (0.14, 0.15, 0.17), "frontschale": (0.14, 0.15, 0.17), "tasten": (0.92, 0.96, 0.96),
           "s1_kappe": (0.85, 0.85, 0.87), "drehknopf_links": (0.75, 0.76, 0.78), "drehknopf_rechts": (0.75, 0.76, 0.78)}
    dcol = {"pcb": (0.05, 0.36, 0.2), "glas": (0.02, 0.02, 0.03), "akku": (0.17, 0.43, 0.7), "pogo": (0.78, 0.64, 0.23)}
    asm = cq.Assembly(name="NR_Bodypack")
    for n, p in cad.items():
        asm.add(p, name=n, color=cq.Color(*col[n]))
    for n, p in dm.items():
        asm.add(p, name="platine_" + n, color=cq.Color(*dcol.get(n, (0.45, 0.46, 0.48))))
    asm.save(os.path.join(out, "nr-bodypack-zusammenbau.step"))
    for n, p in list(parts.items()) + [("platine_" + k, v) for k, v in dm.items()]:
        cq.exporters.export(p, os.path.join(out, "_" + n + ".stl"), tolerance=0.05, angularTolerance=0.2)   # für die Bilder
    print("geschrieben nach", out)
    import subprocess
    subprocess.run([sys.executable, os.path.abspath(__file__), "--flach", out], check=False)


if __name__ == "__main__":
    main()
