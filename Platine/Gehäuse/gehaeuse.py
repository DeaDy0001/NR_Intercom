#!/usr/bin/env python3
"""NR Bodypack: parametrisches Gehäuse V6 (CadQuery).

Aufruf:  python gehaeuse.py [Ausgabeordner]
Braucht: pip install cadquery

Koordinaten (wie die Platine von der Display-Seite gesehen):
  x = 0 … 59      links → rechts
  y = 0 … 116,7   0 = Kante mit XLR/Klinke/Tasten, 116,7 = Kante am Display
  z = 0           Oberseite der Trägerplatine, +z zeigt zur Front (Display)

Alle Maße in mm. Werte mit "FOTO" sind aus den Fotos der bestückten Platine vom 25.12.2026 ausgemessen (ca. ±0,5 mm).
Werte mit "ANNAHME" stammen nicht aus einem Datenblatt und müssen am Bauteil nachgemessen werden.
"""
import math
import os
import sys
import cadquery as cq

# ============================================================== Parameter
# ---- Platine (aus dem Gerber vom 01.12.2026)
PCB_W, PCB_L, PCB_T = 59.0, 116.7, 1.6
USB_NOTCH = (52.59, 59.0, 57.08, 66.08)            # x0, x1, y0, y1 Kerbe für J1
SCREWS = [(3.05, 113.65), (55.82, 113.65), (29.72, 4.81), (29.72, 17.64)]   # 3,5-mm-Löcher der Platine; durch das letzte geht die untere Deckelschraube

# ---- Display-Board Waveshare ESP32-S3-Touch-LCD-2.8B (aus STEP + Zeichnung)
S3_GAP = 6.6            # ANNAHME: Abstand Trägerplatine → Unterseite S3-Platine (Stiftleiste 2,5 + Buchse 4,1)
S3_STACK = 7.1          # Unterseite S3-Platine → Glas-Vorderseite (Zeichnung)
S3_C = (29.40, 86.13)   # Lage des Nullpunkts der STEP-Datei auf der Trägerplatine
GLASS = (2.95, 55.85, 48.48, 119.78)                # Deckglas 52,9 × 71,3
GLASS_T, GLASS_R = 1.1, 3.0
S3_PCB = (5.44, 53.36, 50.27, 116.99)
GLASS_GAP = 0.35        # Luft um das Glas im Fenster
LIP_T, LIP_W = 1.0, 1.2 # Rahmen 1 mm über dem Glas (Schutz beim Ablegen auf die Front), überlappt es 1,2 mm und hält es fest

# ---- Bauteile Unterseite
BAT_GAP = 4.0           # FOTO: Akkuhalter sitzen mit 3 bis 4 mm Abstand auf der Platine
BAT_H = 21.0 + BAT_GAP  # ANNAHME: Halter + 18650-Zelle 21 mm, dazu der Abstand
BAT = [(8.3, 29.2, 37.7, 114.4), (29.5, 50.4, 37.7, 114.4)]
XLR_X, XLR_W = 14.35, 25.1          # Achse und Breite der Kombibuchse J5 (Footprint)
XLR_SKIRT_Z = -10.0     # so weit hängt die Schürze des Deckels vor der XLR nach unten
XLR_H = 26.0            # FOTO: Höhe der XLR-Buchse über der Platine
XLR_AXIS = 12.8         # FOTO: Achse der XLR-Buchse über der Platine
XLR_RING = 21.8         # Ring der Buchse außen
XLR_D = 22.8            # runde Öffnung, 0,5 mm Luft rundherum (V3: 24). Datenblatt der baugleichen Kombibuchse CT/PJ-13: mindestens 22
JACK_X = 44.77          # Achse der 6,35-mm-Klinkenbuchse J6 (Mitte der beiden Pin-Reihen)
JACK_AXIS = XLR_AXIS    # FOTO: Klinke sitzt auf derselben Höhe wie die XLR
JACK_D = 11.6           # Öffnung (Gewinde der Buchse Ø 10,7, FOTO)
JACK_RECESS = 18.0      # Senke für die Steckerhülse, geht durch die Wand bis zum Ring (V4: 17)
JACK_RING = (1.6, 1.2)  # Ring um das Gewinde: Lage der Außenseite (y), Dicke. V4: y = -3,4, da stieß der Stecker an, bevor er eingerastet ist
JACK_NOSE = -1.4        # FOTO: so weit steht das Gewinde über die Platinenkante (y)
ENC = [(97.14, -1), (97.01, +1)]    # y der Drehgeber-Achsen, Richtung (−1 = nach links, +1 = nach rechts)
ENC_AXIS = 5.5          # Achse unter der Platine (Datenblatt ED089050)
ENC_SLOT = 7.0          # Schlitzbreite für die Buchse Ø 6
USB_Y, USB_Z = 61.58, -1.58         # Mitte der USB-C-Buchse J1 (versenkt, 1,6-mm-Platine)
USB_OPEN = (9.8, 4.0)               # Öffnung
USB_RECESS = (13.0, 7.2, 0.9)       # Senke außen: Breite, Höhe, Restwandstärke
S1_Y = 78.05            # Mitte Ein/Aus-Taster S1
S1_AXIS = 3.6           # FOTO: Stößelmitte unter der Platine
DOCK = False            # Öffnung für den 9-poligen Pogo-Kontakt J7 in der rechten Wand
DOCK_Y, DOCK_Z = (31.0, 55.5), (0.2, 5.4)           # ANNAHME: Lage und Höhe

# ---- Bauteile Oberseite
KEYS_X = [5.21, 20.45, 37.85, 53.72]                # Taster T1–T4
KEY_SW_Y, KEY_LED_Y = 7.35, 3.28                    # Taster / LED
KEY_SW_H = 1.5          # TS-1187A-S16 (Datenblatt)
KEY_W, KEY_H, KEY_R = 8.6, 9.2, 1.8                 # Öffnung in der Front
KEY_CY = 6.2
KEY_PROUD = 1.5         # Überstand der Tastenkappe
KEY_FUNNEL = 0.5        # Fase um jede Taste
KEY_CLR = 0.3           # Luft der Kappe in der Öffnung, je Seite
KEY_GAP = 0.3           # Luft Stößel → Taster: die Kappe drückt nie dauernd auf den Taster
KEY_TRAVEL = 1.5        # so weit lässt sich die Kappe drücken, bevor sie am Halter ansteht
Z_COL = 8.5             # Unterkante der Führungen um die Öffnungen
# Tastenhalter: Platte, die die vier losen Kappen von innen im Deckel hält, 3 Schrauben 3 × 8 bis 3 × 10
HOLD_Z, HOLD_T = 5.8, 2.5           # Oberseite (Auflage auf den Domen), Dicke
HOLD_SCREWS = [(8.0, 15.7, 3.6), (51.0, 15.7, 3.6), (29.15, 5.4, 3.1)]    # x, y, Radius des Doms
C5 = (32.3, 50.5, 22.7, 48.9)       # FOTO
C5_TOP = 7.3            # FOTO: Oberseite der C5-Platine (auf Stiftleisten)
C5_USB = (37.0, 46.6, 18.7, 27.0, 10.2)             # FOTO: USB-Buchse des C5 (x0, x1, y0, y1, Oberkante)
C5_IPEX = (44.3, 49.2, 43.4, 48.2, 9.4)             # FOTO: Antennenstecker auf dem C5
C5_POCKET = [(35.0, 47.2, 17.5, 21.5, 11.0), (31.0, 54.0, 21.0, 49.0, 11.0)]         # hier haben Rippen und Blende der Front eine Aussparung

# ---- Gehäuse
WALL = 3.0              # Seitenwände
WALL_B = 3.0            # Rückwand
WALL_BOT = 3.0          # untere Wand (V3: 3,8): XLR und Klinke sitzen dadurch weniger tief
WALL_TOP = 9.4          # obere Wand: massiv, darin sitzen die zwei oberen Gehäuseschrauben und die Öse
TOP_SCREWS_X = (9.0, 42.5)          # rechts nach innen gerückt, daneben geht die Antenne durch die Wand
T_FRONT = 3.0           # Frontplatte
CLR = 0.5               # Luft Platine → Wand
Y_BOTTOM, Y_TOP = -2.2, 120.3       # Innenkante unten / oben (oben 3,5 mm Platz für eine Folien-Antenne)
R_IN_B, R_IN_T = 3.5, 5.0           # Eckenradius innen unten / oben
CH_F, CH_B = 3.0, 2.2   # breite 45°-Kante vorne / Fase hinten
SHOULDER = 5.0          # Schultern neben den Drehknöpfen: so weit stehen sie seitlich vor (0 = keine)
KNOB_GAP = 9.3          # halbe Breite der Nische für den Drehknopf
Z_SPLIT, LAP, LAP_GAP = 2.0, 2.5, 0.15              # Trennfuge, Überlappung, Spiel
STEP_ON = False         # Rückseite im Akku-Bereich schlanker (braucht Stützen beim Druck, bringt mit BAT_GAP = 3 nur noch 2 mm)
LOGO = True             # NetRock-Logo 0,6 mm tief in der Front (weißes Einlegeteil für Mehrfarbdruck wird mit erzeugt)
LOGO_W, LOGO_Y, LOGO_T = 50.0, 29.0, 0.6
GRIP = True             # Griffrillen an den Seiten
EYE = (14.0, 3.6)       # Öse für ein Sicherungsband in der oberen Wand (Breite, Höhe)
# ---- Schrauben: nur 3er und 4er Senkkopf, direkt im Kunststoff (keine Einschmelzmuttern mehr)
S3_HOLE, S3_PILOT, S3_HEAD = 3.4, 2.7, 6.4          # 3 mm: Durchgang, Kernloch, Kopf
S4_HOLE, S4_PILOT, S4_HEAD = 4.6, 4.0, 8.4          # 4 mm: Durchgang, Kernloch (wie im Clip, am Druckteil bewährt), Kopf Ø 8
LID_L, LID_TIP = 30.0, 10.4         # Deckelschrauben 4 × 30: Länge, Lage der Spitze (z)
Z_HEAD = LID_TIP - LID_L            # Oberkante des Schraubenkopfs, liegt tief versenkt
SINK_D = 8.6                        # Senkung für Kopf und Schraubendreher
# untere Deckelschraube: 3 mm, geht durch das Platinenloch (Ø 3,5, für 4 mm zu klein), 3 × 30 (3 × 25 geht auch)
LID3 = SCREWS[3]
LID3_L, LID3_TIP, LID3_SINK = 30.0, 12.9, 6.8       # Länge, Lage der Spitze (z), Senkung
Z_HEAD3 = LID3_TIP - LID3_L

# ---- Gürtelclip (eigenes Teil, 4 Schrauben 4 × 8 Senkkopf von innen durch die Rückwand)
CLIP = True
CLIP_W, CLIP_T, CLIP_GAP, CLIP_ARM = 30.0, 6.0, 5.5, 4.0    # Breite, Dicke der Platte, Spalt für den Gürtel, Dicke des Bügels
CLIP_SINK = 1.5         # so tief sitzt die Platte in der Rückwand (V5: 0), es bleiben 1,5 mm Wand
CLIP_NOSE = 1.5         # engste Stelle unten an der Nase (V5: 3,6)
CLIP_CLR = 0.3          # Luft der Platte in der Vertiefung, je Seite
CLIP_Y = (35.5, 109.0, 116.5)       # unteres Ende, Ende des Spalts, oberes Ende
# Schrauben an den Enden, wo kein Gürtel sitzt: unten ist die Platte dicker, oben ist der Clip massiv. So kommt 4 × 8 nirgends heraus.
CLIP_SCREWS = [(19.5, 40.5), (39.5, 40.5), (19.5, 111.8), (39.5, 111.8)]

# ---- Antenne: WLAN-Stabantenne, liegt rechts neben dem Akku auf dem Boden, hinter dem Drehgeber vorbei, ragt oben heraus
ANT_D, ANT_DT, ANT_L = 10.2, 8.0, 109.0             # FOTO: Durchmesser unten / oben an der Klemme, Länge ohne Buchse
ANT_OUT = 15.0          # so weit steht sie über die Oberkante (in der Klemme verschiebbar)
ANT_X = 55.75           # Achse
ANT_CLR = 0.25          # Luft rundherum (Radius)
ANT_HOLE = 8.8          # Loch in der oberen Wand (die Antenne wird von innen durchgeschoben)
ANT_POCKET_Y0 = 17.0    # ab hier Mulde in der rechten Wand (auch für die Buchse am unteren Ende)
ANT_SMA = (9.2, 9.7, 5.0)           # FOTO: Buchse mit Mutter am Kabel (Durchmesser, Länge, Knickschutz)
CABLE_Y, CABLE_W, CABLE_DEPTH = 23.0, 8.0, 1.6      # Nut in der Wand für das Kabel Ø 1,13 am Platinenrand
CLAMP_S = ((48.0, 118.3), (61.0, 111.5))            # die zwei Schrauben 3 × 10 der Gegenplatte
CLAMP_R, CLAMP_T, CLAMP_GAP = 3.3, 4.0, 1.0         # Radius der Enden, Dicke, Spannweg

EPS = 0.01
Z_GLASS = S3_GAP + S3_STACK                         # Vorderseite Displayglas
Z_F = Z_GLASS + LIP_T                               # Front (bündig mit dem Glas, wenn LIP_T = 0)
Z_B = -(PCB_T + max(BAT_H, XLR_H) + 0.5 + WALL_B)   # Außenseite Rückwand
XO0, XO1 = -CLR - WALL, PCB_W + CLR + WALL
YO0, YO1 = Y_BOTTOM - WALL_BOT, Y_TOP + WALL_TOP
TOP_SCREW_Y = Y_TOP + 3.3
LID_SCREWS = [(x, TOP_SCREW_Y) for x in TOP_SCREWS_X]
XI0, XI1 = -CLR, PCB_W + CLR
Z_CEIL = Z_F - T_FRONT
Z_FLOOR = Z_B + WALL_B
ANT_R = ANT_D / 2
ANT_Z = Z_FLOOR + 0.4 + ANT_R                       # Achse der Antenne: liegt knapp über dem Boden
CLAMP_Z = ANT_Z + 9.6                       # Oberkante der Schraubdome für die Gegenplatte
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


def cone_z(x, y, d, head, z, up=True):
    """Senkung 90° von Ø head (bei z) auf Ø d. up = True: der Kopf liegt oben, sonst unten."""
    h = (head - d) / 2
    a, b = (d, head) if up else (head, d)
    return cq.Workplane("XY").circle(a / 2).workplane(offset=h).circle(b / 2).loft().translate((x, y, z - h if up else z))


def prism(x0, x1, y0, y1, rb, rt, z0, z1):
    """Rechteck mit runden Ecken (unten rb, oben rt), von z0 bis z1."""
    s = 0.70710678
    w = (cq.Workplane("XY").moveTo(x0 + rb, y0).lineTo(x1 - rb, y0)
         .threePointArc((x1 - rb + rb * s, y0 + rb - rb * s), (x1, y0 + rb)).lineTo(x1, y1 - rt)
         .threePointArc((x1 - rt + rt * s, y1 - rt + rt * s), (x1 - rt, y1)).lineTo(x0 + rt, y1)
         .threePointArc((x0 + rt - rt * s, y1 - rt + rt * s), (x0, y1 - rt)).lineTo(x0, y0 + rb)
         .threePointArc((x0 + rb - rb * s, y0 + rb - rb * s), (x0 + rb, y0)).close())
    return w.extrude(z1 - z0).translate((0, 0, z0))


def rounded(pts):
    """Vieleck aus (x, y, r), jede Ecke mit Radius r verrundet (2D-Kontur für extrude)."""
    n, seg = len(pts), []
    for i in range(n):
        (px, py, _), (x, y, r), (nx, ny, _) = pts[i - 1], pts[i], pts[(i + 1) % n]
        a, b = (px - x, py - y), (nx - x, ny - y)
        la, lb = math.hypot(*a), math.hypot(*b)
        a, b = (a[0] / la, a[1] / la), (b[0] / lb, b[1] / lb)
        half = math.acos(max(-1, min(1, a[0] * b[0] + a[1] * b[1]))) / 2
        t = r / math.tan(half)                       # Abstand Ecke → Beginn des Bogens
        m = (a[0] + b[0], a[1] + b[1]); lm = math.hypot(*m); m = (m[0] / lm, m[1] / lm)
        d = r / math.sin(half) - r                   # Abstand Ecke → Bogenmitte
        seg.append(((x + a[0] * t, y + a[1] * t), (x + m[0] * d, y + m[1] * d), (x + b[0] * t, y + b[1] * t)))
    w = cq.Workplane("XY").moveTo(*seg[0][0])
    for i, (p0, pm, p1) in enumerate(seg):
        if i:
            w = w.lineTo(*p0)
        w = w.threePointArc(pm, p1)
    return w.close()


def outline():
    """Außenkontur: schräge Ecken, Schultern neben den Drehknöpfen (die Nischen werden später ausgeschnitten)."""
    def side(x, s):                                  # rechte (s = +1) bzw. linke Seite, von unten nach oben
        y = ENC[1][0] if s > 0 else ENC[0][0]
        h = SHOULDER
        ramp = [(x, y - KNOB_GAP - 7.0, 2.6), (x + s * h, y - KNOB_GAP - 3.2, 3.3)] if h > 0 else []
        return [(x - s * 5, YO0, 5.0), (x, YO0 + 5, 5.0)] + ramp + [(x + s * h, 111.5, 7.0), (x - s * 9, YO1, 7.0)]
    return rounded(side(XO1, 1) + side(XO0, -1)[::-1])


def niches():
    """Nischen für die Drehknöpfe: über die ganze Tiefe offen, damit man von vorne und hinten an den Knopf kommt."""
    r = []
    for (y, d) in ENC:
        x = XO0 if d < 0 else XO1
        q, h, c = KNOB_GAP, SHOULDER, 1.2                      # c: gebrochene Kanten an der Mündung
        p = [(x, y - q, 2.0), (x + d * (h - c), y - q, 0.3), (x + d * (h + 1), y - q - c - 1, 0.3), (x + d * 30, y - q - c - 1, 0.3),
             (x + d * 30, y + q + c + 1, 0.3), (x + d * (h + 1), y + q + c + 1, 0.3), (x + d * (h - c), y + q, 0.3), (x, y + q, 2.0)]
        r.append(rounded(p).extrude(Z_F - Z_B + 10).translate((0, 0, Z_B - 5)))
    return r


def body(z0, z1):
    return outline().extrude(z1 - z0).translate((0, 0, z0))


def slot_y(xc, zc, w, h, r, y0, y1):
    """Öffnung mit runden Ecken in einer Wand quer zu y (Breite in x, Höhe in z)."""
    s = cq.Workplane("XY").rect(w, h).extrude(y1 - y0).edges("|Z").fillet(r)
    return s.rotate((0, 0, 0), (1, 0, 0), -90).translate((xc, y0, zc))


def slot_x(yc, zc, w, h, r, x0, x1):
    """Öffnung mit runden Ecken in einer Wand quer zu x (Breite in y, Höhe in z)."""
    s = cq.Workplane("XY").rect(h, w).extrude(x1 - x0).edges("|Z").fillet(r)
    return s.rotate((0, 0, 0), (0, 1, 0), 90).translate((x0, yc, zc))


def funnel(w, h, r, c):
    """45°-Trichter: Rechteck w × h (Radius r) wird über die Höhe c um c größer. Liegt in XY, große Seite unten (z = 0)."""
    big_ = cq.Workplane("XY").sketch().rect(w + 2 * c, h + 2 * c).vertices().fillet(r + c).finalize()
    return big_.extrude(c, taper=45)


def funnel_y(xc, zc, w, h, r, c):
    return funnel(w, h, r, c).rotate((0, 0, 0), (1, 0, 0), -90).translate((xc, YO0 - EPS, zc))


def eye(e=0.0):
    """Öse für das Sicherungsband: Durchbruch in der oberen Wand, an Front und Rückseite angefast."""
    w, h = EYE
    y = Y_TOP + 1.9 + h / 2
    c = prism(PCB_W / 2 - w / 2, PCB_W / 2 + w / 2, y - h / 2, y + h / 2, h / 2 - 0.01, h / 2 - 0.01, Z_B - 1, Z_F + 1)
    f = funnel(w, h, h / 2 - 0.01, 0.8)
    return c.union(f.translate((PCB_W / 2, y, Z_B_T - EPS))).union(
        f.rotate((0, 0, 0), (1, 0, 0), 180).translate((PCB_W / 2, y, Z_F + EPS)))


def groove(xw, s, y):
    """Eine schräge V-Rille, 0,8 mm tief, in der Seitenwand bei x = xw."""
    d = 0.8
    v = cq.Workplane("XY").polyline([(xw - s * d, 0), (xw + s * 0.5, -d - 0.5), (xw + s * 0.5, d + 0.5)]).close().extrude(24.0)
    return v.rotate((0, 0, 0), (1, 0, 0), 25).translate((0, y, -25.0))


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


def key_cone(xc, e0, e1, z0):
    """Kegelstumpf zwischen zwei Tastenkonturen (45°): bei z0 um e0 größer als die Öffnung, darüber auf e1 zusammenlaufend."""
    lo = key_rect(xc, e0, 0, 0.01).faces("<Z").wires().val()
    hi = key_rect(xc, e1, 0, 0.01).faces("<Z").wires().val()
    return (cq.Workplane("XY").add(lo).toPending().workplane(offset=abs(e0 - e1)).add(hi).toPending().loft().translate((0, 0, z0)))


def key_rect(xc, e, z0, z1, r=None):
    r = KEY_R if r is None else r
    return prism(xc - KEY_W / 2 - e, xc + KEY_W / 2 + e, KEY_CY - KEY_H / 2 - e, KEY_CY + KEY_H / 2 + e,
                 max(r + e, 0.3), max(r + e, 0.3), z0, z1)


# ============================================================== Grundkörper
def shells():
    outer = body(Z_B, Z_F)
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
    if SHOULDER > 0:
        for n in niches():
            outer = outer.cut(n)
    hollow = outer.cut(cavity())
    big = 400
    back = hollow.intersect(box(-big, big, -big, big, Z_B - 1, Z_SPLIT))
    lap_out = outer.intersect(box(-big, big, -big, big, Z_SPLIT - EPS, Z_SPLIT + LAP)).cut(
        cavity(WALL / 2 + LAP_GAP / 2, Z_SPLIT - 1, Z_SPLIT + LAP + 1))
    back = back.union(lap_out)
    front = hollow.intersect(box(-big, big, -big, big, Z_SPLIT + LAP, Z_F + 1))
    lap_in = cavity(WALL / 2 - LAP_GAP / 2, Z_SPLIT + LAP_GAP, Z_SPLIT + LAP + EPS).cut(cavity(0, Z_SPLIT - 1, Z_SPLIT + LAP + 1))
    front = front.union(lap_in)
    return back, front


# ============================================================== Antennenhalterung
def clamp_seat():
    """Mulde unter der Antenne und zwei Schraubdome (links an der oberen Wand, rechts an der Seitenwand)."""
    (xl, yl), (xr, yr) = CLAMP_S
    z0 = Z_FLOOR - EPS
    return [box(50.7, XI1 + EPS, 110.0, Y_TOP + EPS, z0, ANT_Z),                         # Mulde, neben dem Akku
            box(xl - 3.4, ANT_X - 3.9, BAT[1][3] + 0.5, Y_TOP + EPS, z0, CLAMP_Z),
            box(ANT_X + 1.9, XI1 + EPS, yr - 3.5, yr + 3.5, z0, CLAMP_Z)]


def antenna_cuts():
    c = [cyl_y(ANT_X, ANT_Z, ANT_R + ANT_CLR, ANT_POCKET_Y0, 107.0),                     # Mulde in der Wand für den dicken Teil
         cyl_y(ANT_X, ANT_Z, ANT_HOLE / 2, 106.0, YO1 + 1),                              # Mulde der Klemme und Bohrung durch die obere Wand
         box(ANT_X - 3.9, ANT_X + 3.8, yr_top() + 0.1, 120.2, ANT_Z, Z_SPLIT)]           # Platz für den Sattel
    for (x, y) in CLAMP_S:
        c.append(cyl_z(x, y, S3_PILOT / 2, CLAMP_Z - 6.5, CLAMP_Z + 1))
    c.append(clamp_hull(CLAMP_R + 0.25, CLAMP_Z, Z_SPLIT + LAP + 1))                     # Platz für die Platte und den Schraubendreher
    c.append(box(XI1 - 0.5, XI1 + CABLE_DEPTH, CABLE_Y - CABLE_W / 2, CABLE_Y + CABLE_W / 2, -14.0, Z_SPLIT + EPS))   # Kabelnut
    return c


def clamp_hull(r, z0, z1):
    """Langloch-Form über die beiden Schrauben."""
    (xl, yl), (xr, yr) = CLAMP_S
    L, a = math.hypot(xr - xl, yr - yl), math.degrees(math.atan2(yr - yl, xr - xl))
    return cq.Workplane("XY").slot2D(L + 2 * r, 2 * r, a).extrude(z1 - z0).translate(((xl + xr) / 2, (yl + yr) / 2, z0))


def clamp_plate():
    """Gegenplatte: Sattel drückt die Antenne in die Mulde. 2 Schrauben 3 × 10 Senkkopf von vorne."""
    z0 = CLAMP_Z + CLAMP_GAP
    plate = clamp_hull(CLAMP_R, z0, z0 + CLAMP_T)
    zs, rt = ANT_Z + 2.0, ANT_DT / 2
    t = math.tan(math.radians(22)); top = ANT_Z + rt / math.cos(math.radians(22))         # flache V-Kerbe, passt für Ø 7 bis 9
    pad = box(ANT_X - 3.6, ANT_X + 1.6, 111.5, 119.9, zs, z0 + CLAMP_T).union(
        box(ANT_X, ANT_X + 3.5, yr_top() + 0.3, 119.9, zs, z0 + CLAMP_T))
    p = plate.union(pad)
    vee = cq.Workplane("XZ").polyline([(ANT_X - 9, top - 9 * t), (ANT_X, top), (ANT_X + 9, top - 9 * t), (ANT_X + 9, top - 20), (ANT_X - 9, top - 20)])
    p = p.cut(vee.close().extrude(-40).translate((0, 100, 0)))
    p = p.cut(box(0, BAT[1][1] + 0.4, 0, BAT[1][3] + 0.4, -50, 0))                       # Platz für den Akkuhalter
    for (x, y) in CLAMP_S:
        p = p.cut(cyl_z(x, y, S3_HOLE / 2, z0 - 1, z0 + CLAMP_T + 1))
        p = p.cut(cone_z(x, y, S3_HOLE, S3_HEAD - 0.2, z0 + CLAMP_T + EPS))
    return p


def yr_top():
    return CLAMP_S[1][1] + 3.5                       # Oberkante des rechten Schraubdoms


# ============================================================== Anschlüsse unten
def xlr_collar():
    """Kragen um den Ring der XLR-Buchse: schließt die Luft zwischen Wand und Buchse. Oben offen, die Platine wird von oben eingelegt."""
    zx, r_ = -PCB_T - XLR_AXIS, XLR_D / 2
    b = box(XI0 - EPS, XLR_X + r_ + 1.6, Y_BOTTOM - EPS, 4.8, Z_FLOOR - EPS, -PCB_T - 1.2)
    b = b.cut(box(-5, 40, Y_BOTTOM - 1, -0.25, XLR_SKIRT_Z, 5))                             # hier hängt die Schürze des Deckels
    b = b.cut(cyl_y(XLR_X, zx, r_, Y_BOTTOM - 1, 6.0)).cut(box(XLR_X - r_, XLR_X + r_, Y_BOTTOM - 1, 6.0, zx, 0))
    w = 1.0                                                                                 # Einlaufschräge
    v = cq.Workplane("XZ").polyline([(XLR_X - r_, -PCB_T - 1.2 - w), (XLR_X - r_ - w, -PCB_T - 1.2 + EPS), (XLR_X + r_ + w, -PCB_T - 1.2 + EPS),
                                     (XLR_X + r_, -PCB_T - 1.2 - w)]).close().extrude(-9).translate((0, Y_BOTTOM - 1, 0))
    return b.cut(v)


def jack_collar():
    """Tasse für die Steckerhülse: Der Ring sitzt hinter der Vorderkante des Gewindes, der Stecker geht bis zur Buchse hinein.
    Oben ein Schlitz für das Gewinde, die Platine wird von oben eingelegt."""
    zj, r_, h = -PCB_T - JACK_AXIS, JACK_RECESS / 2, JACK_D / 2
    y1, zt, w = JACK_RING[0] + JACK_RING[1], -PCB_T - 1.2, 1.0
    b = box(JACK_X - r_ - 1.6, JACK_X + r_ + 1.6, Y_BOTTOM - EPS, y1, Z_FLOOR - EPS, zt)
    b = b.cut(box(JACK_X - 20, JACK_X + 20, Y_BOTTOM - 1, -0.25, XLR_SKIRT_Z, 5))            # hier hängt die Schürze des Deckels
    b = b.cut(cyl_y(JACK_X, zj, h, Y_BOTTOM - 1, y1 + 1)).cut(box(JACK_X - h, JACK_X + h, Y_BOTTOM - 1, y1 + 1, zj, 0))
    v = cq.Workplane("XZ").polyline([(JACK_X - h, zt - w), (JACK_X - h - w, zt + EPS), (JACK_X + h + w, zt + EPS),
                                     (JACK_X + h, zt - w)]).close().extrude(-9).translate((0, Y_BOTTOM - 1, 0))
    return b.cut(v)


def skirt(xc, d):
    """Schürze am Deckel: schließt die Öffnung oben, zwischen Wand und Platinenkante (sonst sieht man dort auf die Platine)."""
    x0, x1 = xc - d / 2 - 0.2, xc + d / 2 + 1.0
    b = box(x0, x1, Y_BOTTOM + 0.15, -0.45, XLR_SKIRT_Z + 0.3, Z_CEIL + EPS)
    b = b.union(box(x0, x1, Y_BOTTOM - EPS, -0.45, Z_SPLIT + LAP, Z_CEIL + EPS))
    return b.cut(cyl_y(xc, -PCB_T - XLR_AXIS, d / 2, -6, 1))


# ============================================================== Rückschale
def back_shell(back):
    zp = -PCB_T                                      # Auflage = Unterseite der Platine
    add = []
    # Schraubdome: Ecken oben kräftig und an der Wand, unten in der Mitte schlank zwischen XLR und Klinke
    fl = lambda y: (Z_FLOOR_T if y > Y_STEP_I + STEP else Z_FLOOR) - EPS      # Boden an der Stelle y
    for (x, y) in SCREWS[:1]:                        # rechts oben liegt die Antenne, dort tragen Rippe und Niederhalter die Platine
        t = cyl_z(x, y, 3.5, fl(y), zp)
        wall_x0, wall_x1 = (XI0 - EPS, x) if x < PCB_W / 2 else (x, XI1 + EPS)
        t = t.union(box(wall_x0, wall_x1, y - 3.5, y + 3.5, fl(y), zp))
        t = t.intersect(box(-50, 150, 110.7, 200, -100, 100))        # Platz für C16
        add.append(t)
    for (x, y) in SCREWS[2:]:
        add.append(box(x - 2.3, x + 2.45, y - 3.2, y + 3.2, Z_FLOOR - EPS, zp))             # flach zu XLR / Klinke; hier wird die Platine angeschraubt
    xm = SCREWS[2][0]
    add.append(box(xm - 0.8, xm + 0.8, Y_BOTTOM - EPS, SCREWS[3][1], Z_FLOOR - EPS, zp))     # Steg zwischen den Domen
    # Auflagerippen an den Seitenwänden und oben
    for y in (20.0, 45.0, 70.0, 106.0):
        add.append(box(XI0 - EPS, XI0 + 1.3, y - 0.6, y + 0.6, fl(y), zp))
    for y in (13.0, 45.0, 70.5, 88.5, 106.0):
        add.append(box(XI1 - 1.3, XI1 + EPS, y - 0.6, y + 0.6, fl(y), zp))
    for x in (12.0, 40.0):
        add.append(box(x - 0.75, x + 0.75, PCB_L - 0.7, Y_TOP + EPS, fl(PCB_L), zp))
        add.append(box(x - 0.75, x + 0.75, PCB_L + 0.4, Y_TOP + EPS, zp - EPS, Z_SPLIT))    # Anschlag Platinenkante
    # Ring als Klebeplatz für den Vibrationsmotor (Ø 10) an der linken Innenwand
    ring = cyl_x(58.0, -12.0, 6.0, XI0 - EPS, XI0 + 0.8).cut(cyl_x(58.0, -12.0, 5.3, XI0 - 1, XI0 + 2))
    add.append(ring)
    add += clamp_seat()
    # Deckelschrauben: Material um die tief versenkten Köpfe
    add.append(cyl_z(*LID3, 3.6, Z_FLOOR - EPS, zp))
    add.append(cyl_z(*LID3, LID3_SINK / 2 + 1.6, Z_FLOOR - EPS, Z_HEAD3 + 5.0))
    for x in TOP_SCREWS_X:
        add.append(cyl_z(x, TOP_SCREW_Y, 5.7, Z_FLOOR - EPS, Z_HEAD + 7.0).intersect(box(-50, 150, 100, Y_TOP + 1, -100, 100)))
    add.append(xlr_collar())
    add.append(jack_collar())
    for a in add:
        back = back.union(a)

    cut = []
    cut += antenna_cuts()
    for (x, y) in SCREWS[:1] + SCREWS[2:3]:          # Platine: Kernlöcher für zwei Schrauben 3 × 8 bis 3 × 12 von oben
        cut.append(cyl_z(x, y, S3_PILOT / 2, zp - 12, 1))
    for (x, y) in LID_SCREWS:                        # Deckelschrauben 4 × 30 von hinten, Kopf tief versenkt
        zc = Z_HEAD - (SINK_D - 8.0) / 2             # Kopf Ø 8 liegt mit der Oberkante auf Z_HEAD
        cut.append(cyl_z(x, y, S4_HOLE / 2, Z_B - 1, Z_SPLIT + LAP + 1))
        cut.append(cyl_z(x, y, SINK_D / 2, Z_B - 1, zc + EPS))
        cut.append(cone_z(x, y, S4_HOLE, SINK_D, zc, up=False))
    cut.append(cyl_z(*LID3, S3_HOLE / 2, Z_B - 1, 1))
    cut.append(cyl_z(*LID3, LID3_SINK / 2, Z_B - 1, Z_HEAD3 - (LID3_SINK - 6.0) / 2 + EPS))
    cut.append(cone_z(*LID3, S3_HOLE, LID3_SINK, Z_HEAD3 - (LID3_SINK - 6.0) / 2, up=False))
    if CLIP:                                         # Vertiefung für die Platte des Clips
        cut.append(box(PCB_W / 2 - CLIP_W / 2 - CLIP_CLR, PCB_W / 2 + CLIP_W / 2 + CLIP_CLR, CLIP_Y[0] - CLIP_CLR, CLIP_Y[2] + CLIP_CLR, Z_B_T - 1, Z_B_T + CLIP_SINK))
    if CLIP:                                         # Schrauben für den Clip: gehen frei durch, Senkköpfe innen bündig mit dem Boden
        for (x, y) in CLIP_SCREWS:
            cut.append(cyl_z(x, y, S4_HOLE / 2, Z_B - 1, Z_FLOOR_T + 1))
            cut.append(cone_z(x, y, S4_HOLE, S4_HEAD, Z_FLOOR_T - 0.2))
            cut.append(cyl_z(x, y, S4_HEAD / 2, Z_FLOOR_T - 0.21, Z_FLOOR_T + 1))
    cut.append(eye())
    if GRIP:                                         # schräge Griffrillen (V-förmig), nur links: rechts ist die Wand für die Antenne ausgenommen
        for i in range(15):
            cut.append(groove(XO0, -1, 16.0 + 4.0 * i))
    # XLR-Kombibuchse und Klinke in der unteren Stirnwand
    cut.append(cyl_y(XLR_X, -PCB_T - XLR_AXIS, XLR_D / 2, YO0 - 4, Y_BOTTOM + 0.5))
    cut.append(funnel_y(XLR_X, -PCB_T - XLR_AXIS, XLR_D, XLR_D, XLR_D / 2 - 0.01, 1.0))
    cut.append(cyl_y(JACK_X, -PCB_T - JACK_AXIS, JACK_RECESS / 2, YO0 - 4, JACK_RING[0]))    # Steckerhülse
    cut.append(funnel_y(JACK_X, -PCB_T - JACK_AXIS, JACK_RECESS, JACK_RECESS, JACK_RECESS / 2 - 0.01, 1.0))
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
    # untere Deckelschraube: Dom bis knapp über die Platine
    add.append(cyl_z(*LID3, 3.8, 0.3, Z_CEIL + EPS))
    add.append(skirt(XLR_X, XLR_D))
    add.append(skirt(JACK_X, JACK_RECESS))
    # Führungen um die Tastenöffnungen und Dome für den Tastenhalter
    inner = cavity(0, 0, Z_CEIL + 1)
    for xc in KEYS_X:
        add.append(key_rect(xc, 1.7, Z_COL, Z_CEIL + EPS).intersect(inner))
    for (x, y, rd) in HOLD_SCREWS:
        add.append(cyl_z(x, y, rd, HOLD_Z, Z_CEIL + EPS))
    # Rippen unter der freien Frontfläche
    for x in (4.0, 14.0, 24.0, 35.0, 45.0, 55.0):
        add.append(box(x - 0.8, x + 0.8, 11.5, GLASS[2] - GLASS_GAP - 0.5, Z_CEIL - 2.2, Z_CEIL + EPS))
    add.append(box(XI0 - EPS, XI1 + EPS, 30.2, 31.8, Z_CEIL - 2.2, Z_CEIL + EPS))
    # Zungen, die die Drehgeber-Schlitze der Rückschale schließen
    for (y, d) in ENC:
        x0, x1 = (XO0, XI0) if d < 0 else (XI1, XO1)
        za = -PCB_T - ENC_AXIS
        t = box(x0, x1, y - ENC_SLOT / 2 + 0.2, y + ENC_SLOT / 2 - 0.2, za + 2.5, Z_SPLIT + LAP + EPS)
        add.append(t.cut(cyl_x(y, za, ENC_SLOT / 2, x0 - 1, x1 + 1)))
    for a in add:
        front = front.union(a)

    if LIP_T > 0:                                    # Rahmen hält das Glas: sichtbares Fenster kleiner, Tasche fürs Glas dahinter
        w = GLASS[1] - GLASS[0] + 2 * (GLASS_GAP - LIP_W); h = GLASS[3] - GLASS[2] + 2 * (GLASS_GAP - LIP_W)
        bev = funnel(w, h, GLASS_R + GLASS_GAP - LIP_W, LIP_T).rotate((0, 0, 0), (1, 0, 0), 180).translate(
            ((GLASS[0] + GLASS[1]) / 2, (GLASS[2] + GLASS[3]) / 2, Z_F + EPS))        # Rahmen läuft schräg zum Glas aus
        cut = [window(-LIP_W, Z_CEIL - 1, Z_F + 1), window(0, Z_CEIL - 4, Z_GLASS + 0.1), bev]
    else:
        cut = [window(0, Z_CEIL - 1, Z_F + 1)]
    for xc in KEYS_X:
        cut.append(key_rect(xc, 0, 0, Z_F + 1))
        cut.append(key_cone(xc, 0.9, 0.0, Z_COL - EPS))                                     # Senkung: zentriert die Kappe
        cut.append(key_rect(xc, 1.3, 0, Z_COL + EPS))                                       # Bewegungsraum des Bunds
        cut.append(funnel(KEY_W, KEY_H, KEY_R, KEY_FUNNEL).rotate((0, 0, 0), (1, 0, 0), 180).translate((xc, KEY_CY, Z_F + EPS)))
    for (x, y, rd) in HOLD_SCREWS:
        cut.append(cyl_z(x, y, S3_PILOT / 2, HOLD_Z - 1, 13.6))
    for (x, y) in LID_SCREWS:
        cut.append(cyl_z(x, y, S4_PILOT / 2, Z_SPLIT - 1, LID_TIP + 0.3))
        cut.append(cone_z(x, y, S4_PILOT, S4_PILOT + 1.0, Z_SPLIT + LAP_GAP - EPS, up=False))
    cut.append(cyl_z(*LID3, S3_PILOT / 2, 0, LID3_TIP + 0.4))
    cut.append(cone_z(*LID3, S3_PILOT, S3_PILOT + 1.0, 0.3 - EPS, up=False))
    for q in C5_POCKET:                                   # Platz für USB-Buchse und Antennenstecker des C5
        cut.append(box(*q[:4], 0, q[4]))
    cut.append(eye())
    if DOCK:
        cut.append(box(XI1 - 0.5, XO1 + 1, DOCK_Y[0], DOCK_Y[1], Z_SPLIT - 1, DOCK_Z[1]))
    for c in cut:
        front = front.cut(c)
    if LOGO:
        front = front.cut(logo(0.0))
    return front


# ============================================================== Logo (aus firmware/display-28b/assets, Konturen in logo.json)
def logo(e):
    """Logo als Körper: e = 0 Tasche in der Front, e > 0 Einlegeteil mit Luft nach oben."""
    import json
    here = os.path.dirname(os.path.abspath(__file__))
    data = json.load(open(os.path.join(here, "logo.json")))
    k = LOGO_W / data["w"]
    x0, y0 = PCB_W / 2 - LOGO_W / 2, LOGO_Y - data["h"] * k / 2
    faces = []
    for sh in data["shapes"]:
        wires = [cq.Wire.makePolygon([cq.Vector(x0 + x * k, y0 + y * k, Z_F - LOGO_T) for x, y in ring], close=True) for ring in sh]
        faces.append(cq.Face.makeFromWires(wires[0], wires[1:]))
    sol = [cq.Solid.extrudeLinear(f, cq.Vector(0, 0, LOGO_T + (EPS if e == 0 else 0))) for f in faces]
    return cq.Workplane("XY").newObject([cq.Compound.makeCompound(sol)])


# ============================================================== Kleinteile
def clip():
    """Gürtelclip: Platte + federnder Bügel, Seitenansicht (y, z) gezeichnet und in x ausgezogen. Auf der Seite liegend drucken."""
    y0, y1, y2 = CLIP_Y
    z0 = Z_B_T + CLIP_SINK; z1 = z0 - CLIP_T; z2 = z1 - CLIP_GAP; z3 = z2 - CLIP_ARM
    zp = Z_B_T - 6.0                                 # Platte unten bei den Schrauben: 6 mm vor der Rückwand
    yn = 49.5                                        # Lage der Nase
    pts = [(y0, z0, 1.2), (y2, z0, 1.2), (y2, z3, 6.5), (yn + 8, z3, 8.0), (yn - 9.5, z3 - 3.0, 1.4), (yn - 10.5, z3 + 0.4, 1.4),
           (yn, z1 - CLIP_NOSE + 0.25, 2.0), (yn + 11, z2, 4.0), (y1, z2, 2.6), (y1, z1, 2.6), (yn - 2.5, z1, 1.5), (yn - 4.5, zp, 1.5), (y0, zp, 2.0)]
    c = rounded(pts).extrude(CLIP_W)                 # x → y, y → z, Auszug → x
    c = c.rotate((0, 0, 0), (0, 1, 0), 90).rotate((0, 0, 0), (1, 0, 0), 90)
    bb = c.val().BoundingBox()
    c = c.translate((PCB_W / 2 - (bb.xmin + bb.xmax) / 2, 0, 0))
    c = c.edges("<X or >X").chamfer(0.8)
    for (x, y) in CLIP_SCREWS:
        c = c.cut(cyl_z(x, y, S4_PILOT / 2, Z_B_T - 5.4, z0 + 1)).cut(cone_z(x, y, S4_PILOT, 6.6, z0 + EPS))   # Kegel frei: der Kopf klemmt die Wand
    return c


def key_caps():
    """Vier gleiche, lose Tastenkappen aus transparentem oder weißem Material (Lichtleiter für die LEDs)."""
    z0 = HOLD_Z + KEY_TRAVEL                         # Unterseite des Bunds
    zk = Z_COL - 0.1                                 # ab hier läuft der Bund mit 45° auf die Kappe zu
    parts = None
    for xc in KEYS_X:
        k = key_rect(xc, -KEY_CLR, zk, Z_F + KEY_PROUD).faces(">Z").edges().chamfer(0.7)
        k = k.union(key_rect(xc, 0.9, z0, zk + EPS)).union(key_cone(xc, 0.9, -KEY_CLR, zk))
        k = k.union(cyl_z(xc, KEY_SW_Y, 1.6, KEY_SW_H + KEY_GAP, z0 + EPS))                                             # Stößel
        k = k.union(box(xc - 1.6, xc + 1.6, KEY_LED_Y - 1.4, KEY_LED_Y + 1.6, 0.85 + KEY_TRAVEL + 0.15, z0 + EPS))      # Lichtleiter
        parts = k if parts is None else parts.union(k)
    return parts


def key_holder():
    """Halter: Platte hinter den vier Kappen, wird von innen an den Deckel geschraubt."""
    z0, z1 = HOLD_Z - HOLD_T, HOLD_Z
    p = prism(0.3, PCB_W - 0.3, 0.3, 14.0, 2.0, 2.0, z0, z1)
    for (x, y, rd) in HOLD_SCREWS[:2]:
        p = p.union(cyl_z(x, y, 4.0, z0, z1))
    p = p.cut(cyl_z(*LID3, 4.1, z0 - 1, z1 + 1))                                            # Dom der unteren Deckelschraube
    for xc in KEYS_X:
        p = p.cut(prism(xc - 2.7, xc + 2.7, 1.4, 9.6, 1.0, 1.0, z0 - 1, z1 + 1))
    for (x, y, rd) in HOLD_SCREWS:
        p = p.cut(cyl_z(x, y, S3_HOLE / 2, z0 - 1, z1 + 1)).cut(cone_z(x, y, S3_HOLE, S3_HEAD - 0.2, z0 - EPS, up=False))
    return p


def s1_cap():
    zs = -PCB_T - S1_AXIS
    cap = slot_x(S1_Y, zs, 5.0, 4.0, 0.9, PCB_W + 0.2, XO1 + 0.5)
    flange = slot_x(S1_Y, zs, 7.4, 6.4, 1.0, PCB_W + 0.2, PCB_W + 1.2)
    return cap.union(flange)


# Achse des Drehgebers: Ø 4,75, Fläche auf 3,93 (gemessen). Laut Datenblatt sind nur die vorderen 9 mm abgeflacht, davor ist sie rund.
# V4 (Ø 5,05 / 4,20, vier Schlitze) war viel zu locker: Luft statt Klemmung, und die Schlitze haben die Fläche angeschnitten.
KNOB_H, KNOB_BORE, KNOB_D, KNOB_FLAT = 13.2, 11.3, 4.85, 4.00       # Höhe, Bohrtiefe, Bohrung, Maß über die Fläche
KNOB_ROUND = 3.0                    # so tief ist die Bohrung am Eingang rund
KNOB_AIR = 0.9                      # Abstand des Knopfs zur Wand
KNOB_CLAMP = 0.15                   # so weit stehen die beiden Hälften der Hülse am Eingang nach innen (je Seite): sie klemmen die Achse
KNOB_ROOT = 10.4                    # ab hier ist die Hülse mit dem Knopf verbunden
KNOBS = (("drehknopf_1_eng", -0.10), ("drehknopf_2_mittel", 0.0), ("drehknopf_3_weit", 0.10))       # Zahl = Punkte auf der Unterseite


def knob(more=0.0, clamp=KNOB_CLAMP, dots=0):
    """Drehknopf: Hülse aus zwei federnden Hälften, die die Achse zwischen sich einklemmen. Die eine Hälfte trägt die ganze Fläche
    (Mitnahme), die andere drückt von hinten dagegen. more = Änderung von Bohrung und Fläche."""
    r, h = 8.0, KNOB_H
    k = cq.Workplane("XY").circle(r).extrude(h).faces(">Z").edges().chamfer(1.4).faces("<Z").edges().chamfer(0.5)
    for i in range(18):
        k = k.cut(cyl_z(r + 0.55, 0, 1.15, 2.0, h + 1).rotate((0, 0, 0), (0, 0, 1), i * 20))
    k = k.cut(cq.Workplane("XY").circle(4.6).workplane(offset=0.8).circle(5.4).loft().translate((0, 0, h - 0.8 + EPS)))
    d, f = KNOB_D + more, KNOB_FLAT + more
    k = k.cut(cyl_z(0, 0, 5.5, -1, KNOB_ROOT).cut(cyl_z(0, 0, 3.9, -2, 11)))                 # Ringspalt: die Hälften können federn
    k = k.cut(box(-5.4, 5.4, -0.5, 0.5, -1, KNOB_ROOT))                                      # ein Schlitz quer, die Fläche (oben, +y) bleibt ganz
    k = k.cut(box(-d / 2, d / 2, -0.5, 0.5, -1, KNOB_BORE))
    bore = cyl_z(0, 0, d / 2, -2, KNOB_BORE).intersect(box(-5, 5, -5, f - d / 2, -3, 20)).union(cyl_z(0, 0, d / 2, -2, KNOB_ROUND))
    bore = bore.union(cone_z(0, 0, d, d + 1.4, -EPS, up=False))
    a = math.degrees(math.atan(clamp / KNOB_ROOT))
    for sg in (1, -1):                               # jede Hälfte leicht zur Mitte geneigt, Drehpunkt an der Wurzel
        c = bore.rotate((0, 0, KNOB_ROOT), (1, 0, KNOB_ROOT), -sg * a)
        k = k.cut(c.intersect(box(-5, 5, min(0, 5 * sg), max(0, 5 * sg), -3, 20)))
    for i in range(dots):
        k = k.cut(cyl_z(0, 6.7, 0.65, -1, 0.6).rotate((0, 0, 0), (0, 0, 1), (i - (dots - 1) / 2) * 24))
    return k


def shaft():
    """Achse in den Koordinaten des Knopfs (Knopf liegt mit KNOB_AIR Abstand zur Wand)."""
    end = 18.0 - (3.0 - XO0) - KNOB_AIR              # 18 mm ab dem Gehäuse des Drehgebers (x = 3)
    return cyl_z(0, 0, 2.375, -2, end - 9.0).union(cyl_z(0, 0, 2.375, -2, end).intersect(box(-5, 5, -5, 3.93 - 2.375, -5, 30)))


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
    u, i = C5_USB, C5_IPEX
    d["c5"] = (box(C5[0], C5[1], C5[2], C5[3], C5_TOP - 1.6, C5_TOP).union(box(C5[0], C5[0] + 2.5, C5[2], C5[3], 0, C5_TOP))
               .union(box(C5[1] - 2.5, C5[1], C5[2], C5[3], 0, C5_TOP)).union(box(34.5, 48.5, 28.5, 42.0, C5_TOP, C5_TOP + 1.6))
               .union(box(u[0], u[1], u[2], u[3], C5_TOP - 0.5, u[4])).union(box(i[0], i[1], i[2], i[3], C5_TOP, i[4])))
    d["akku"] = box(*BAT[0], zb - BAT_H, zb).union(box(*BAT[1], zb - BAT_H, zb))
    zx, zj = zb - XLR_AXIS, zb - JACK_AXIS
    ring = cyl_y(XLR_X, zx, 10.9, 1.8, 13.0).cut(cyl_y(XLR_X, zx, 9.5, 0, 9.0)).union(cyl_y(XLR_X, zx, 8.8, 0, 12.0))
    ears = box(1.8, 26.9, 5.4, 12.0, zb - XLR_H, zb).intersect(cyl_y(XLR_X, zx, 15.6, 5, 13))
    d["xlr"] = ring.union(ears).union(box(5.0, 23.5, 12.0, 28.5, zb - 21.5, zb))
    d["klinke"] = box(35.0, 54.7, 7.4, 31.3, zj, zb - 4.6).union(cyl_y(45.0, zj, 7.7, 7.4, 31.3)).union(
        cyl_y(JACK_X, zj, 5.35, JACK_NOSE, 8.3))
    enc = None
    for (y, s) in ENC:
        za = zb - ENC_AXIS
        if s < 0:
            e = box(3.0, 7.8, y - 3.85, y + 3.85, zb - 9.4, zb).union(cyl_x(y, za, 3.0, -2.0, 3.0)).union(cyl_x(y, za, 2.4, -15.0, -2.0))
        else:
            e = box(51.2, 56.0, y - 3.85, y + 3.85, zb - 9.4, zb).union(cyl_x(y, za, 3.0, 56.0, 61.0)).union(cyl_x(y, za, 2.4, 61.0, 74.0))
        enc = e if enc is None else enc.union(e)
    d["drehgeber"] = enc
    d["s1"] = box(51.2, 56.5, 74.2, 81.7, zb - 6.8, zb).union(box(56.5, 59.0, 76.3, 79.8, zb - S1_AXIS - 1.5, zb - S1_AXIS + 1.5))
    d["usb"] = box(52.6, 59.0, USB_Y - 4.47, USB_Y + 4.47, USB_Z - 1.58, USB_Z + 1.58)
    d["elko"] = cyl_z(6.48, 33.64, 3.3, zb - 7.7, zb).union(cyl_z(15.88, 33.64, 3.3, zb - 7.7, zb)).union(cyl_z(54.23, 106.54, 3.3, zb - 7.7, zb))
    sw = None
    for xc in KEYS_X:
        s = box(xc - 2.6, xc + 2.6, KEY_SW_Y - 2.6, KEY_SW_Y + 2.6, 0, 1.2).union(cyl_z(xc, KEY_SW_Y, 1.4, 1.2, KEY_SW_H)).union(
            box(xc - 1.1, xc + 1.1, KEY_LED_Y - 1.0, KEY_LED_Y + 1.0, 0, 0.85))
        sw = s if sw is None else sw.union(s)
    d["taster"] = sw
    if DOCK:
        d["pogo"] = box(53.7, 59.0, 31.5, 55.0, 0, 5.0)
    y1 = YO1 + ANT_OUT; y0 = y1 - ANT_L
    d["antenne"] = (cyl_y(ANT_X, ANT_Z, ANT_R, y0, y1 - 64).union(cq.Workplane("XY").circle(ANT_R).workplane(offset=24).circle(ANT_DT / 2).loft()
                    .rotate((0, 0, 0), (1, 0, 0), -90).translate((ANT_X, y1 - 64, ANT_Z)))
                    .union(cyl_y(ANT_X, ANT_Z, ANT_DT / 2, y1 - 40, y1).faces(">Y").edges().fillet(3.5)))
    ym = y0 - ANT_SMA[1]; ys = ym - ANT_SMA[2]
    d["sma"] = cyl_y(ANT_X, ANT_Z, 3.18, ym, y0).union(cyl_y(ANT_X, ANT_Z, ANT_SMA[0] / 2, ym, ym + 2.5)).union(cyl_y(ANT_X, ANT_Z, 1.4, ys, ym))
    xw = XI1 + 0.85                                  # Kabel: Buchse → Nut am Platinenrand → C5
    pts = [(ANT_X, ys + 0.5, ANT_Z), (ANT_X + 0.3, ys - 5, ANT_Z + 0.5), (57.0, ys - 8.5, ANT_Z + 5), (58.0, 16.5, -12), (xw - 0.5, 20.5, -6),
           (xw, 23.0, -1.5), (xw - 0.6, 24.5, 1.0), (57.0, 28.0, 4.5), (52.5, 36.0, 8.3), (48.5, 43.0, 9.0)]
    path = cq.Workplane("XY").spline([cq.Vector(*q) for q in pts])
    t = cq.Vector(*pts[1]) - cq.Vector(*pts[0])
    d["kabel"] = cq.Workplane(cq.Plane(pts[0], normal=t.toTuple())).circle(0.565).sweep(path)
    return d


def screws():
    """Schrauben als Klötze, um Platine und Akkus zu prüfen (Kopf + Schaft)."""
    s = {}
    for i, (x, y) in enumerate(LID_SCREWS):
        s[f"deckel{i + 1}"] = cyl_z(x, y, 2.0, Z_HEAD, LID_TIP).union(cyl_z(x, y, 4.0, Z_HEAD - 15, Z_HEAD + 0.5))
    s["deckel_unten"] = cyl_z(*LID3, 1.5, Z_HEAD3, LID3_TIP).union(cyl_z(*LID3, 3.0, Z_HEAD3 - 13, Z_HEAD3))
    for i, (x, y) in enumerate(CLIP_SCREWS):
        s[f"clip{i + 1}"] = cyl_z(x, y, 4.0, Z_FLOOR_T - 0.7, Z_FLOOR_T - 0.2)
    for i, (x, y, rd) in enumerate(HOLD_SCREWS):
        s[f"halter{i + 1}"] = cyl_z(x, y, 3.0, HOLD_Z - HOLD_T, HOLD_Z)
    return s


def overlap(a, b):
    A, B = a.val().BoundingBox(), b.val().BoundingBox()
    if A.xmin > B.xmax or B.xmin > A.xmax or A.ymin > B.ymax or B.ymin > A.ymax or A.zmin > B.zmax or B.zmin > A.zmax:
        return None
    q = a.intersect(b)
    return q if q.vals() else None


def check(parts, dm):
    ok = True
    names = list(parts)
    for i, a in enumerate(names):                    # Gehäuseteile untereinander
        for b in names[i + 1:]:
            q = overlap(parts[a], parts[b])
            if q is not None and q.val().Volume() > 0.05:
                ok = False
                print(f"  KOLLISION {a} ↔ {b}: {q.val().Volume():.2f} mm³")
    for pn, p in parts.items():
        for dn, s in dm.items():
            tol = 0.05
            q = overlap(p, s)
            v = q.val().Volume() if q is not None else 0.0
            if v > tol:
                ok = False
                bb = q.val().BoundingBox()
                print(f"  KOLLISION {pn} ↔ {dn}: {v:.1f} mm³ bei x {bb.xmin:.1f}..{bb.xmax:.1f} y {bb.ymin:.1f}..{bb.ymax:.1f} z {bb.zmin:.1f}..{bb.zmax:.1f}")
    return ok


# ============================================================== Ausgabe
def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    out = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
    os.makedirs(out, exist_ok=True)
    back0, front0 = shells()
    parts = {"rueckschale": back_shell(back0), "frontschale": front_shell(front0), "tasten": key_caps(), "tastenhalter": key_holder(), "s1_kappe": s1_cap(),
             "antennenklemme": clamp_plate()}
    if CLIP:
        parts["clip"] = clip()
    dm = dummy()
    print(f"Außenmaße: {XO1 - XO0:.1f} × {YO1 - YO0:.1f} × {Z_F - Z_B:.1f} mm (B × L × T), Front z = {Z_F:.1f}, Rückwand z = {Z_B:.1f}")
    print(f"Deckelschrauben 4 × {LID_L:.0f}: Kopf {Z_HEAD - Z_B:.1f} mm tief versenkt, greifen {LID_TIP - Z_SPLIT - LAP:.1f} mm in den Deckel")
    print(f"Deckelschraube unten 3 × {LID3_L:.0f}: Kopf {Z_HEAD3 - Z_B:.1f} mm tief versenkt, greift {LID3_TIP - 0.3:.1f} mm")
    for n, p in parts.items():
        v = p.val()
        print(f"  {n}: Volumen {v.Volume() / 1000:.1f} cm³, gültig {v.isValid()}, Körper {len(p.solids().vals())}")
    ok = check(parts, dm)
    ok = check({"schraube_" + n: q for n, q in screws().items()}, dm) and ok
    for n, m in KNOBS[1:]:                           # ohne Vorspannung darf nichts klemmen (die enge Variante ist mit Absicht kleiner)
        q = overlap(knob(m, 0.0), shaft()); v = q.val().Volume() if q is not None else 0.0
        if v > 0.05:
            ok = False
            print(f"  KOLLISION {n} ↔ Achse: {v:.2f} mm³")
    print("Kollisionsprüfung:", "keine Kollision" if ok else "siehe oben")

    # Druckrichtung: jede Datei liegt so, wie sie gedruckt wird
    zmin = lambda w: w.val().BoundingBox().zmin
    flip = lambda w: w.rotate((0, 0, 0), (0, 1, 0), 180)
    pr = {
        "rueckschale": parts["rueckschale"],
        "frontschale": flip(parts["frontschale"]),
        "tasten": flip(parts["tasten"]),
        "s1_kappe": parts["s1_kappe"].rotate((0, 0, 0), (0, 1, 0), -90),
        "tastenhalter": flip(parts["tastenhalter"]),
        "antennenklemme": flip(parts["antennenklemme"]),
    }
    for i, (n, m) in enumerate(KNOBS):
        pr[n] = knob(m, dots=i + 1)
    if CLIP:
        pr["clip"] = parts["clip"].rotate((0, 0, 0), (0, 1, 0), 90)
    if LOGO:
        pr["logo_einlage"] = flip(logo(1))           # gleiche Lage wie die Frontschale (Mehrfarbdruck)
    for n, p in pr.items():
        p = p.translate((0, 0, -zmin(p)))
        cq.exporters.export(p, os.path.join(out, f"nr-bodypack-{n}.stl"), tolerance=0.02, angularTolerance=0.15)
        cq.exporters.export(p, os.path.join(out, f"nr-bodypack-{n}.3mf"), tolerance=0.02, angularTolerance=0.15)
    # STEP zum Weiterbearbeiten im CAD: jedes Teil einzeln, alle in Einbaulage (passen beim Import zusammen)
    kn_l = knob(dots=2).rotate((0, 0, 0), (0, 1, 0), -90).translate((XO0 - KNOB_AIR, ENC[0][0], -PCB_T - ENC_AXIS))
    kn_r = knob(dots=2).rotate((0, 0, 0), (0, 1, 0), 90).translate((XO1 + KNOB_AIR, ENC[1][0], -PCB_T - ENC_AXIS))
    cad = dict(parts); cad["drehknopf_links"] = kn_l; cad["drehknopf_rechts"] = kn_r
    if LOGO:
        cad["logo_einlage"] = logo(1)
    board = cq.Compound.makeCompound([o for p in dm.values() for o in p.vals()])
    for n, p in cad.items():
        cq.exporters.export(p, os.path.join(out, f"nr-bodypack-{n}.step"))
    cq.exporters.export(board, os.path.join(out, "nr-bodypack-platine-klotzmodell.step"))
    col = {"rueckschale": (0.14, 0.15, 0.17), "frontschale": (0.14, 0.15, 0.17), "tasten": (0.92, 0.96, 0.96), "tastenhalter": (0.95, 0.45, 0.1),
           "s1_kappe": (0.85, 0.85, 0.87), "drehknopf_links": (0.75, 0.76, 0.78), "drehknopf_rechts": (0.75, 0.76, 0.78),
           "clip": (0.14, 0.15, 0.17), "logo_einlage": (1, 1, 1), "antennenklemme": (0.95, 0.45, 0.1)}
    dcol = {"pcb": (0.05, 0.36, 0.2), "glas": (0.02, 0.02, 0.03), "akku": (0.17, 0.43, 0.7), "pogo": (0.78, 0.64, 0.23)}
    asm = cq.Assembly(name="NR_Bodypack")
    for n, p in cad.items():
        asm.add(p, name=n, color=cq.Color(*col[n]))
    for n, p in dm.items():
        asm.add(p, name="platine_" + n, color=cq.Color(*dcol.get(n, (0.45, 0.46, 0.48))))
    asm.save(os.path.join(out, "nr-bodypack-zusammenbau.step"))
    for n, p in list(cad.items()) + [("platine_" + k, v) for k, v in dm.items()]:
        cq.exporters.export(p, os.path.join(out, "_" + n + ".stl"), tolerance=0.05, angularTolerance=0.2)   # für die Bilder
    print("geschrieben nach", out)


if __name__ == "__main__":
    main()
