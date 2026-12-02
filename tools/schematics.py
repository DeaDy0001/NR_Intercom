#!/usr/bin/env python3
"""Erzeugt die Gesamt-Schaltplaene des NR Bodypacks als SVG.

  docs/img/schaltplan-testaufbau.svg   Variante A: Testaufbau mit Modulen (WM8960-Board, C5-Zero, Display 2,8" 2.8B, Tasten)
  docs/img/schaltplan-platine-v1.svg   Variante B: eigene Traegerplatine (Entwurf V0.1)

Aufruf: python tools/schematics.py docs/img
Nur Python-Standardbibliothek.
"""
import os
import sys
from xml.sax.saxutils import escape

# ---------------------------------------------------------------- Farben / Stil
INK = "#1d1d1f"
BOX = "#9b1c1c"
BOXFILL = "#fffdf3"
ICFILL = "#fff8dc"
GRID = "#eeeee6"
C = {"pwr": "#d11a1a", "gnd": "#1d1d1f", "i2c": "#7a3fc8", "i2s": "#0a6fd6", "i2sd": "#e07400",
     "btn": "#0f8a46", "enc": "#0f8a46", "enc2": "#0b9aa6", "uart": "#c2185b", "usb": "#5b6b7a",
     "ana": "#8a5a00", "p48": "#b00068", "dim": "#8a8a8a", "led": "#2e7d32"}
MONO = "DejaVu Sans Mono, Consolas, Menlo, monospace"
SANS = "DejaVu Sans, Segoe UI, Helvetica, Arial, sans-serif"


class Svg:
    def __init__(self, w, h, title, subtitle):
        self.w, self.h = w, h
        self.el = []
        self.pins = {}
        self.el.append(f'<rect x="0" y="0" width="{w}" height="{h}" fill="#ffffff"/>')
        g = []
        for x in range(0, w, 20):
            g.append(f"M{x} 0V{h}")
        for y in range(0, h, 20):
            g.append(f"M0 {y}H{w}")
        self.el.append(f'<path d="{" ".join(g)}" stroke="{GRID}" stroke-width="1"/>')
        self.text(30, 38, title, 30, INK, weight="bold", family=SANS, base="auto")
        self.text(30, 66, subtitle, 16, "#555", family=SANS, base="auto")

    # ------------------------------------------------------------ Grundformen
    def line(self, pts, color=INK, w=3, dash=None):
        d = "M" + " L".join(f"{x:.1f} {y:.1f}" for x, y in pts)
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.el.append(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{w}" '
                       f'stroke-linejoin="round" stroke-linecap="round"{da}/>')

    def rect(self, x, y, w, h, stroke=BOX, fill="none", sw=3, dash=None, rx=0):
        da = f' stroke-dasharray="{dash}"' if dash else ""
        self.el.append(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{rx}" fill="{fill}" '
                       f'stroke="{stroke}" stroke-width="{sw}"{da}/>')

    def text(self, x, y, s, size=15, color=INK, anchor="start", weight="normal", family=MONO, base="middle",
             bg=False):
        if bg:
            wpx = len(s) * size * 0.62 + 8
            ox = {"start": -4, "middle": -wpx / 2, "end": -wpx + 4}[anchor]
            oy = -size * 0.62 if base == "middle" else -size
            self.el.append(f'<rect x="{x + ox:.1f}" y="{y + oy:.1f}" width="{wpx:.1f}" height="{size * 1.25:.1f}" '
                           f'fill="#ffffff" opacity="0.92"/>')
        self.el.append(f'<text x="{x:.1f}" y="{y:.1f}" font-family="{family}" font-size="{size}" '
                       f'font-weight="{weight}" fill="{color}" text-anchor="{anchor}" '
                       f'dominant-baseline="{base}">{escape(s)}</text>')

    def dot(self, x, y, color="#cc0000"):
        self.el.append(f'<circle cx="{x}" cy="{y}" r="6" fill="{color}"/>')

    def cross(self, x, y, s=8):
        self.line([(x - s, y - s), (x + s, y + s)], "#14a014", 3)
        self.line([(x - s, y + s), (x + s, y - s)], "#14a014", 3)

    def svg(self):
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {self.w} {self.h}" '
                f'width="{self.w}" height="{self.h}" role="img">' + "".join(self.el) + "</svg>")

    # ------------------------------------------------------------ Bauteile
    def block(self, x, y, w, h, title):
        self.rect(x, y, w, h, stroke="#9a9a9a", sw=2, dash="10 6")
        self.text(x + 14, y + 20, title, 17, INK, weight="bold", family=SANS)

    def module(self, key, x, y, w, title, sub, left=(), right=(), pitch=40, top=64, fill=BOXFILL, nums=True):
        """left/right: (pin_id, nummer, text, status) status: used | nc | free | bad | gap"""
        n = max(len(left), len(right), 1)
        h = top + (n - 1) * pitch + 36
        self.rect(x, y, w, h, stroke=BOX, fill=fill, sw=3)
        self.text(x + w / 2, y + 20, title, 19, BOX, anchor="middle", weight="bold", family=SANS)
        if sub:
            self.text(x + w / 2, y + 42, sub, 13, "#7a3a3a", anchor="middle", family=SANS)
        for side, lst in (("L", left), ("R", right)):
            for i, (pid, num, label, st) in enumerate(lst):
                if st == "gap":
                    continue
                py = y + top + i * pitch
                tc = {"used": INK, "nc": "#9a9a9a", "free": "#9a9a9a", "bad": "#c81414"}[st]
                if side == "L":
                    self.line([(x - 30, py), (x, py)], BOX, 3)
                    self.text(x + 8, py, label, 15, tc, weight="bold" if st == "used" else "normal")
                    if nums and num != "":
                        self.text(x - 5, py - 9, str(num), 12, "#666", anchor="end")
                    end = (x - 30, py)
                else:
                    self.line([(x + w, py), (x + w + 30, py)], BOX, 3)
                    self.text(x + w - 8, py, label, 15, tc, anchor="end", weight="bold" if st == "used" else "normal")
                    if nums and num != "":
                        self.text(x + w + 5, py - 9, str(num), 12, "#666")
                    end = (x + w + 30, py)
                self.pins[f"{key}.{pid}"] = (end[0], end[1], side)
                if st == "nc":
                    self.cross(*end)
        return h

    def p(self, name):
        x, y, _ = self.pins[name]
        return (x, y)

    def wire(self, a, b, via=(), color=INK, w=3, label=None, at=None, dash=None):
        pa = self.p(a) if isinstance(a, str) else a
        pb = self.p(b) if isinstance(b, str) else b
        pts = [pa] + list(via) + [pb]
        self.line(pts, color, w, dash)
        if label:
            lx, ly = at if at else ((pts[0][0] + pts[1][0]) / 2, pts[0][1])
            self.text(lx, ly - 10, label, 13, color, anchor="middle", weight="bold", family=SANS, bg=True)

    def gnd(self, x, y):
        self.line([(x, y), (x, y + 12)], INK, 3)
        self.line([(x - 14, y + 12), (x + 14, y + 12)], INK, 3)
        self.line([(x - 9, y + 18), (x + 9, y + 18)], INK, 3)
        self.line([(x - 4, y + 24), (x + 4, y + 24)], INK, 3)

    def pwr(self, x, y, name, color=C["pwr"], up=True):
        d = -1 if up else 1
        self.line([(x, y), (x, y + d * 14)], color, 3)
        self.line([(x - 12, y + d * 14), (x + 12, y + d * 14)], color, 3)
        self.text(x, y + d * 26, name, 13, color, anchor="middle", weight="bold", family=SANS)

    def flag(self, x, y, name, color=INK, side="R"):
        """Netzname am Leitungsende. side = Richtung, in die die Leitung zeigt."""
        wpx = len(name) * 8.4 + 14
        if side == "R":
            pts = f"{x},{y} {x + 8},{y - 10} {x + 8 + wpx},{y - 10} {x + 8 + wpx},{y + 10} {x + 8},{y + 10}"
            tx, anc = x + 12, "start"
        else:
            pts = f"{x},{y} {x - 8},{y - 10} {x - 8 - wpx},{y - 10} {x - 8 - wpx},{y + 10} {x - 8},{y + 10}"
            tx, anc = x - 12, "end"
        self.el.append(f'<polygon points="{pts}" fill="#ffffff" stroke="{color}" stroke-width="2"/>')
        self.text(tx, y, name, 13, color, anchor=anc, weight="bold")

    # passive Bauteile, horizontal (Start links, Ende rechts) oder vertikal (Start oben)
    def resistor(self, x, y, ref, val, vertical=False, color=INK):
        if not vertical:
            self.line([(x, y), (x + 14, y)], color)
            self.rect(x + 14, y - 7, 32, 14, stroke=color, fill="#ffffff", sw=2.5)
            self.line([(x + 46, y), (x + 60, y)], color)
            self.text(x + 30, y - 16, ref, 12, "#444", anchor="middle")
            self.text(x + 30, y + 18, val, 12, INK, anchor="middle", weight="bold")
            return (x + 60, y)
        self.line([(x, y), (x, y + 14)], color)
        self.rect(x - 7, y + 14, 14, 32, stroke=color, fill="#ffffff", sw=2.5)
        self.line([(x, y + 46), (x, y + 60)], color)
        self.text(x + 12, y + 24, ref, 12, "#444")
        self.text(x + 12, y + 38, val, 12, INK, weight="bold")
        return (x, y + 60)

    def cap(self, x, y, ref, val, vertical=True, polar=False, color=INK):
        if vertical:
            self.line([(x, y), (x, y + 22)], color)
            self.line([(x - 13, y + 22), (x + 13, y + 22)], color, 3)
            self.line([(x - 13, y + 30), (x + 13, y + 30)], color, 3)
            self.line([(x, y + 30), (x, y + 52)], color)
            if polar:
                self.text(x - 18, y + 16, "+", 13, color)
            self.text(x + 18, y + 18, ref, 12, "#444")
            self.text(x + 18, y + 34, val, 12, INK, weight="bold")
            return (x, y + 52)
        self.line([(x, y), (x + 22, y)], color)
        self.line([(x + 22, y - 13), (x + 22, y + 13)], color, 3)
        self.line([(x + 30, y - 13), (x + 30, y + 13)], color, 3)
        self.line([(x + 30, y), (x + 52, y)], color)
        if polar:
            self.text(x + 4, y - 6, "+", 13, color)
        self.text(x + 26, y - 22, ref, 12, "#444", anchor="middle")
        self.text(x + 26, y + 26, val, 12, INK, anchor="middle", weight="bold")
        return (x + 52, y)

    def cap_gnd(self, x, y, ref, val, polar=False, color=INK):
        self.dot(x, y, INK)
        e = self.cap(x, y, ref, val, True, polar, color)
        self.gnd(*e)

    def inductor(self, x, y, ref, val):
        self.line([(x, y), (x + 10, y)])
        d = f"M{x + 10} {y}"
        for i in range(4):
            d += f" a 10 10 0 0 1 20 0"
        self.el.append(f'<path d="{d}" fill="none" stroke="{INK}" stroke-width="3"/>')
        self.line([(x + 90, y), (x + 100, y)])
        self.text(x + 50, y - 20, ref, 12, "#444", anchor="middle")
        self.text(x + 50, y + 18, val, 12, INK, anchor="middle", weight="bold")
        return (x + 100, y)

    def diode(self, x, y, ref, val, vertical=False, color=INK, kind="d"):
        """Anode am Start, Kathode am Ende. kind: d | z | led | schottky"""
        if not vertical:
            self.line([(x, y), (x + 14, y)], color)
            self.el.append(f'<polygon points="{x + 14},{y - 11} {x + 14},{y + 11} {x + 34},{y}" fill="#ffffff" '
                           f'stroke="{color}" stroke-width="2.5"/>')
            self.line([(x + 34, y - 11), (x + 34, y + 11)], color, 3)
            self.line([(x + 34, y), (x + 48, y)], color)
            self.text(x + 24, y - 20, ref, 12, "#444", anchor="middle")
            self.text(x + 24, y + 22, val, 12, INK, anchor="middle", weight="bold")
            return (x + 48, y)
        self.line([(x, y), (x, y + 14)], color)
        self.el.append(f'<polygon points="{x - 11},{y + 14} {x + 11},{y + 14} {x},{y + 34}" fill="#ffffff" '
                       f'stroke="{color}" stroke-width="2.5"/>')
        self.line([(x - 11, y + 34), (x + 11, y + 34)], color, 3)
        if kind == "led":
            self.line([(x + 14, y + 18), (x + 24, y + 10)], color, 2)
            self.line([(x + 14, y + 26), (x + 24, y + 18)], color, 2)
        self.line([(x, y + 34), (x, y + 48)], color)
        self.text(x + 16, y + 30, ref, 12, "#444")
        self.text(x + 16, y + 44, val, 12, INK, weight="bold")
        return (x, y + 48)

    def button(self, x, y, name, label_pos="above"):
        """Taster horizontal: Anschluss a = (x, y), b = (x + 110, y)"""
        self.line([(x, y), (x + 32, y)], BOX, 3)
        self.line([(x + 78, y), (x + 110, y)], BOX, 3)
        for cx in (x + 36, x + 74):
            self.el.append(f'<circle cx="{cx}" cy="{y}" r="4" fill="#ffffff" stroke="{BOX}" stroke-width="2"/>')
        self.line([(x + 28, y - 14), (x + 82, y - 14)], BOX, 3)
        self.line([(x + 55, y - 14), (x + 55, y - 26)], BOX, 3)
        if label_pos == "above":
            self.text(x + 55, y - 38, name, 16, "#1f2f9f", anchor="middle", weight="bold", family=SANS)
        else:
            self.text(x + 55, y + 20, name, 16, "#1f2f9f", anchor="middle", weight="bold", family=SANS)
        return (x, y), (x + 110, y)

    def note(self, x, y, lines, title=None, size=16, width=None):
        if title:
            self.text(x, y, title, size + 1, INK, weight="bold", family=SANS)
            y += size + 12
        for ln in lines:
            self.text(x, y, ln, size, "#333", family=SANS)
            y += size + 8
        return y

    def legend(self, x, y, items, size=15):
        for color, txt in items:
            self.line([(x, y), (x + 44, y)], color, 5)
            self.text(x + 56, y, txt, size, "#333", family=SANS)
            y += size + 12
        return y


# =====================================================================================
# Variante A: Testaufbau
# =====================================================================================
def testaufbau():
    s = Svg(2620, 1680, "NR Bodypack · Variante A: Testaufbau mit Modulen",
            "Jede Linie = ein Steckkabel. Pin-Nummern wie auf den Platinen (Display: Stiftleiste 2 × 12 wie im "
            "EasyEDA-Symbol, C5-Zero: Draufsicht, USB oben). Standard-Pins der Firmware.")
    U = "used"
    # ---------------- Display: Waveshare ESP32-S3-Touch-LCD-2.8B, Stiftleiste 2 x 12 auf der Rueckseite
    inner = [("24", "GND", U), ("23", "3V3", U), ("22", "SDA (GP15)", U), ("21", "SCL (GP7)", U),
             ("20", "GP16 Touch-INT", "bad"), ("19", "GP4 ← INT", U), ("18", "GP0 BOOT", "bad"),
             ("17", "D+ USB", "bad"), ("16", "D− USB", "bad"), ("15", "GND", "free"), ("14", "VCC", "free"),
             ("13", "5V", "free")]
    outer = [("1", "GND", U), ("2", "3V3", "free"), ("3", "TXD (GP43)", U), ("4", "RXD (GP44)", U),
             ("5", "GP37 PSRAM", "bad"), ("6", "GP36 PSRAM", "bad"), ("7", "GP35 PSRAM", "bad"),
             ("8", "GP34 PSRAM", "bad"), ("9", "GP33 PSRAM", "bad"), ("10", "GND", "free"), ("11", "BAT", "free"),
             ("12", "5V", "free")]
    s.module("S3", 430, 200, 360, "ESP32-S3-Touch-LCD-2.8B", "Waveshare · Display 2,8″ Touch · Stiftleiste 2 × 12",
             [(f"P{n}", n, t, st) for n, t, st in inner], [(f"P{n}", n, t, st) for n, t, st in outer],
             pitch=50, top=70)
    s.note(40, 300, [
        "Auf dem Display-Board fest belegt:",
        "• Display ST7701S 480 × 640,",
        "\u00a0\u00a0RGB-Bus mit 21 GPIOs",
        "• Touch GT911 und Portbaustein",
        "\u00a0\u00a0TCA9554 (0x20) an SDA / SCL",
        "• Hintergrundlicht GPIO6",
        "• PSRAM GP33–37 (im Chip)",
        "",
        "→ Kein GPIO frei für die Drehgeber.",
        "\u00a0\u00a0Sie hängen deshalb wie auf der",
        "\u00a0\u00a0Trägerplatine an einem TCA9555",
        "\u00a0\u00a0am I2C-Bus (unten).",
    ], "Display-Board", size=14)

    # ---------------- Drehgeber ueber TCA9555-Modul (wie U16 auf der Traegerplatine)
    tca = [("GND", "", "GND", U), ("VCC", "", "VCC 3V3", U), ("SDA", "", "SDA", U), ("SCL", "", "SCL", U),
           ("INT", "", "INT", U), ("g1", "", "", "gap"),
           ("P00", "", "P00", U), ("P01", "", "P01", U), ("P02", "", "P02", U), ("g2", "", "", "gap"), ("g3", "", "", "gap"),
           ("P03", "", "P03", U), ("P04", "", "P04", U), ("P05", "", "P05", U), ("g4", "", "", "gap"), ("P06", "", "P06", U)]
    s.module("T", 40, 930, 250, "TCA9555-Modul", "I2C-Portbaustein · wie U16", [], tca, pitch=40, top=64)
    s.note(55, 1225, ["A0, A1, A2 auf 3V3", "→ Adresse 0x27", "(nie 0x20!)", "",
                      "INT: 10 kΩ nach", "3V3, falls auf dem", "Modul keiner ist", "(wie R60)"], size=13)
    for pin, tp, lane, col in (("S3.P24", "T.GND", 330, C["gnd"]), ("S3.P23", "T.VCC", 345, C["pwr"]),
                               ("S3.P22", "T.SDA", 360, C["i2c"]), ("S3.P21", "T.SCL", 375, C["i2c"]),
                               ("S3.P19", "T.INT", 390, C["i2c"])):
        s.wire(pin, tp, [(lane, s.p(pin)[1]), (lane, s.p(tp)[1])], col)
    for key, y, lab, col in (("E1", 1170, "Drehgeber 1 · links", C["enc"]), ("E2", 1370, "Drehgeber 2 · rechts", C["enc2"])):
        s.module(key, 600, y, 220, "KY-040", lab, [("CLK", "", "CLK", U), ("DT", "", "DT", U), ("SW", "", "SW", U)],
                 [("+", "", "+", U), ("GND", "", "GND", U)], pitch=40, top=64)
        s.pwr(*s.p(f"{key}.+"), "3V3")
        s.gnd(*s.p(f"{key}.GND"))
    n = 1
    for key, pins, col in (("E1", ("P00", "P01", "P02"), C["enc"]), ("E2", ("P03", "P04", "P05"), C["enc2"])):
        for pin, sig, txt in zip(pins, ("CLK", "DT", "SW"), ("A", "B", "Taster")):
            s.wire(f"T.{pin}", f"{key}.{sig}", [], col, label=f"ENC{n} {txt}", at=(445, s.p(f"T.{pin}")[1]))
        n += 1
    a, b = s.button(400, s.p("T.P06")[1], "Ein/Aus (optional)", "below")
    s.wire("T.P06", a, [], C["btn"], label="PWR", at=(360, s.p("T.P06")[1]))
    s.wire(b, (560, b[1]), [], C["gnd"])
    s.gnd(560, b[1])

    # ---------------- ESP32-C5-Zero
    c5l = [("5V", "", "5V", "free"), ("GND", "", "GND", U), ("3V3", "", "3V3", U), ("GP0", "", "GP0", U),
           ("GP1", "", "GP1", U), ("GP2", "", "GP2", U), ("GP3", "", "GP3", U), ("GP4", "", "GP4", U),
           ("GP5", "", "GP5", U)]
    c5r = [("GP11", "", "GP11", U), ("GP12", "", "GP12", U), ("GP13", "", "GP13 USB", "free"),
           ("GP14", "", "GP14 USB", "free"), ("GP10", "", "GP10", U), ("GP9", "", "GP9", U), ("GP8", "", "GP8", U),
           ("GP7", "", "GP7", "free"), ("GP6", "", "GP6", U)]
    s.module("C5", 1250, 330, 220, "ESP32-C5-Zero", "Funk + Audio · IPEX-Antenne", c5l, c5r, pitch=50, top=60)
    # ---------------- WM8960
    wm = [(1, "VCC 3V3", U), (2, "GND", U), (3, "SDA", U), (4, "SCL", U), (5, "CLK", U), (6, "WS", U),
          (7, "RXSDA", U), (8, "RXMCLK", "nc"), (9, "VCC 3V3", "free"), (10, "GND", "free"), (11, "NC", "nc"),
          (12, "NC", "nc"), (13, "CLK", "free"), (14, "WS", "free"), (15, "TXSDA", U), (16, "TXMCLK", "nc")]
    s.module("WM", 1950, 150, 260, "WM8960", "Waveshare Audio Board",
             [(str(n), n, t, sta) for n, t, sta in wm], [], pitch=40, top=60)
    p = s.p

    # ---------------- USB-Versorgung (beide Boards einzeln am PC / USB-Netzteil)
    for x, y, name in ((610, 200, "USB-C → PC (Strom + Flashen)"), (1360, 330, "USB-C → PC (Strom + Konsole)")):
        s.rect(x - 34, y - 34, 68, 22, stroke=C["usb"], fill="#eef1f4", sw=2, rx=6)
        s.line([(x, y - 12), (x, y)], C["usb"], 3)
        s.text(x, y - 46, name, 13, C["usb"], anchor="middle", weight="bold", family=SANS)

    # ---------------- C5 <-> WM8960
    s.wire("C5.3V3", "WM.1", [(1185, p("C5.3V3")[1]), (1185, 180), (1880, 180), (1880, p("WM.1")[1])],
           C["pwr"], label="3V3 (vom C5)", at=(1330, 180))
    s.wire((1200, p("C5.GND")[1]), "WM.2", [(1200, 220), (1860, 220), (1860, p("WM.2")[1])], C["gnd"],
           label="GND", at=(1330, 220))
    s.wire("C5.GP10", "WM.4", [(1650, p("C5.GP10")[1]), (1650, p("WM.4")[1])], C["i2c"], label="SCL",
           at=(1800, p("WM.4")[1]))
    s.wire("C5.GP9", "WM.3", [(1680, p("C5.GP9")[1]), (1680, p("WM.3")[1])], C["i2c"], label="SDA",
           at=(1800, p("WM.3")[1]))
    s.wire("C5.GP8", "WM.7", [(1710, p("C5.GP8")[1]), (1710, p("WM.7")[1])], C["i2sd"], label="DOUT → RXSDA",
           at=(1600, p("C5.GP8")[1]))
    s.wire("C5.GP6", "WM.15", [(1740, p("C5.GP6")[1]), (1740, p("WM.15")[1])], C["i2sd"], label="TXSDA → DIN",
           at=(1600, p("C5.GP6")[1]))
    s.wire("C5.GP4", "WM.5", [(1140, p("C5.GP4")[1]), (1140, 1030), (1830, 1030), (1830, p("WM.5")[1])],
           C["i2s"], label="BCLK (Takt kommt vom WM8960)", at=(1480, 1030))
    s.wire("C5.GP5", "WM.6", [(1160, p("C5.GP5")[1]), (1160, 1000), (1800, 1000), (1800, p("WM.6")[1])],
           C["i2s"], label="WS / LRCLK (vom WM8960)", at=(1480, 1000))

    # ---------------- Tasten am C5
    gx = 1040
    for name, pin in (("T1", "C5.GP0"), ("T2", "C5.GP1")):
        y = p(pin)[1]
        a, b = s.button(1070, y, name, "above" if name == "T1" else "below")
        s.wire(b, pin, color=C["btn"])
        s.wire(a, (gx, y), color=C["gnd"])
        s.dot(gx, y, "#cc0000")
    s.wire((gx, p("C5.GND")[1]), (gx, p("C5.GP1")[1]), color=C["gnd"])
    s.dot(gx, p("C5.GND")[1])
    for name, pin, lane, by in (("T4", "C5.GP11", 1530, 90), ("T3", "C5.GP12", 1560, 140)):
        a, b = s.button(1590, by, name, "above" if name == "T4" else "below")
        s.wire(pin, a, [(lane, p(pin)[1]), (lane, by)], C["btn"], label=pin.split(".")[1],
               at=(lane - 2 + 0, p(pin)[1] - 2))
        s.wire(b, (1740, by), color=C["gnd"])
    s.wire((1740, 90), (1740, 220), color=C["gnd"])
    s.dot(1740, 140)
    s.dot(1740, 220)
    s.dot(1200, p("C5.GND")[1])

    # ---------------- Display <-> C5: GND + UART (ueber Kreuz)
    g, tx, rx = s.p("S3.P1"), s.p("S3.P3"), s.p("S3.P4")
    s.wire("S3.P1", "C5.GND", [(960, g[1]), (960, p("C5.GND")[1])], C["gnd"], label="GND gemeinsam",
           at=(890, g[1]))
    s.wire("S3.P3", "C5.GP3", [(900, tx[1]), (900, p("C5.GP3")[1])], C["uart"],
           label="TXD (GP43) → C5 GP3 (RX)", at=(1070, p("C5.GP3")[1]))
    s.wire("S3.P4", "C5.GP2", [(930, rx[1]), (930, p("C5.GP2")[1])], C["uart"],
           label="RXD (GP44) ← C5 GP2 (TX)", at=(1070, p("C5.GP2")[1]))
    s.text(858, 470, "über", 13, C["uart"], anchor="middle", weight="bold", family=SANS)
    s.text(858, 487, "Kreuz", 13, C["uart"], anchor="middle", weight="bold", family=SANS)

    # ---------------- Headset
    s.rect(2270, 270, 300, 230, stroke=BOX, fill=BOXFILL, sw=3)
    s.text(2420, 292, "Headset-Adapter", 18, BOX, anchor="middle", weight="bold", family=SANS)
    s.note(2290, 330, ["XLR-Buchse (Mikrofon) +", "6,35-mm-Buchse (Kopfhörer)", "→ 3,5-mm-Stecker 4-pol. (CTIA)"],
           size=14)
    s.text(2420, 450, "Audio-Technica BPHS1", 15, INK, anchor="middle", weight="bold", family=SANS)
    s.text(2420, 474, "Mic dynamisch: mic jack 30 3", 13, "#555", anchor="middle", family=SANS)
    s.line([(2210, 385), (2270, 385)], C["ana"], 5)
    s.text(2240, 365, "3,5 mm", 13, C["ana"], anchor="middle", weight="bold", family=SANS)
    s.text(2240, 410, "Buchse am", 12, "#555", anchor="middle", family=SANS)
    s.text(2240, 425, "WM8960", 12, "#555", anchor="middle", family=SANS)

    # ---------------- Hinweise / Legende
    s.note(960, 1180, [
        "• Beide Boards einzeln per USB-C versorgen (PC oder USB-Netzteil).",
        "\u00a0\u00a0GND zwischen Display und C5 trotzdem verbinden (wegen UART).",
        "• WM8960: CLK/WS gibt es doppelt (Pin 5/13, 6/14), je ein Draht genügt.",
        "\u00a0\u00a0RXMCLK/TXMCLK NICHT anschließen.",
        "• UART über Kreuz, 115200 Baud: Display TXD (Pin 3) → C5 GP3,",
        "\u00a0\u00a0C5 GP2 → Display RXD (Pin 4).",
        "• Drehgeber über ein TCA9555-Modul, genau wie U16 auf der Trägerplatine:",
        "\u00a0\u00a0GND / VCC / SDA / SCL an Display-Pin 24 / 23 / 22 / 21, INT an Pin 19 (GP4).",
        "• Adresse am Modul auf 0x27 (A0–A2 auf 3V3). Nie 0x20, dort sitzt der",
        "\u00a0\u00a0Portbaustein des Displays. Die Firmware sucht 0x21–0x27.",
        "• INT braucht 10 kΩ nach 3V3: GP4 hat auf dem Display-Board 100 kΩ nach GND",
        "\u00a0\u00a0(Akkumessung), der interne Pull-up allein reicht nicht.",
        "• 3V3- und GND-Symbole: Steckbrett-Schienen, gespeist von Display-Pin 23 / 24.",
        "\u00a0\u00a0KY-040 an 3,3 V, nicht an 5 V.",
        "• Ohne TCA9555 läuft alles per Touch, die Firmware erkennt das Modul von selbst.",
        "• Rot beschriftete Display-Pins frei lassen (PSRAM, Touch-INT, BOOT, USB).",
        "• Firmware: firmware/display-28b (lcd flash), firmware/bodypack-c5 (c5 flash).",
    ], "Hinweise", size=15)
    s.legend(1950, 940, [(C["pwr"], "3,3 V"), (C["gnd"], "GND"), (C["i2c"], "I2C (Codec bzw. TCA9555) + INT"),
                         (C["i2s"], "I2S-Takte (WM8960 → C5)"), (C["i2sd"], "I2S-Daten"), (C["btn"], "Tasten"),
                         (C["enc"], "Drehgeber 1"), (C["enc2"], "Drehgeber 2"), (C["uart"], "UART Display ↔ C5")], size=14)
    s.cross(2330, 1260)
    s.text(2350, 1260, "= nicht anschließen", 14, "#333", family=SANS)
    s.dot(2330, 1290)
    s.text(2350, 1290, "= Verbindung", 14, "#333", family=SANS)
    return s.svg()


# =====================================================================================
# Variante B: eigene Traegerplatine (Entwurf V0.1)
# =====================================================================================
def platine():
    s = Svg(3900, 3080, "NR Bodypack · Variante B: Trägerplatine V0.3 (Entwurf, S3 2,8″ + Basisstation, nicht für die Fertigung freigegeben)",
            "IC-Pins mit Namen (Pin-Nummern aus dem EasyEDA/LCSC-Symbol übernehmen). Gleiche Netznamen in Fähnchen = "
            "gleiche Leitung. Werte mit * vor dem Layout gegen das Datenblatt prüfen.")
    U = "used"
    p = s.p

    def to_flag(pin, name, col=INK, length=60):
        x, y, side = s.pins[pin]
        d = -1 if side == "L" else 1
        s.line([(x, y), (x + d * length, y)], col)
        s.flag(x + d * length, y, name, col, "L" if side == "L" else "R")

    def to_gnd(pin, length=30):
        x, y, side = s.pins[pin]
        d = -1 if side == "L" else 1
        s.line([(x, y), (x + d * length, y)])
        s.gnd(x + d * length, y)

    def to_text(pin, txt, col=INK, length=24):
        x, y, side = s.pins[pin]
        d = -1 if side == "L" else 1
        s.line([(x, y), (x + d * length, y)], col)
        s.text(x + d * (length + 6), y, txt, 12, col, anchor="end" if side == "L" else "start", weight="bold")

    def cap_row(pin, ref, val, length=20):
        """Kondensator vom Pin waagerecht nach GND (bleibt in der eigenen Zeile)"""
        x, y, side = s.pins[pin]
        if side == "R":
            s.line([(x, y), (x + length, y)])
            e = s.cap(x + length, y, ref, val, vertical=False)
            s.line([e, (e[0] + 14, y)]); s.gnd(e[0] + 14, y)
        else:
            s.line([(x, y), (x - length - 66, y)])
            s.cap(x - length - 66, y, ref, val, vertical=False)
            s.gnd(x - length - 80, y); s.line([(x - length - 66, y), (x - length - 80, y)])

    def small(x, y, txt, col="#444", anchor="start"):
        s.text(x, y, txt, 12, col, anchor=anchor, family=SANS)

    def under(pin, txt, off=40):
        """kleine Bauteil-Angabe unter der Leitung am Pin"""
        x, y, side = s.pins[pin]
        if side == "L":
            small(x - off, y + 18, txt, anchor="end")
        else:
            small(x + off, y + 18, txt)

    # ======================================================================= A · USB
    s.block(30, 100, 1080, 840, "A · USB-C (Laden + Daten), ESD-Schutz, USB-Hub")
    s.module("J1", 90, 170, 190, "J1 USB-C", "16-Pin, USB 2.0", [],
             [("VBUS", "", "VBUS", U), ("CC1", "", "CC1", U), ("CC2", "", "CC2", U), ("DP", "", "D+", U),
              ("DM", "", "D−", U), ("GND", "", "GND / Schirm", U)], pitch=46, top=70, nums=False)
    x, y = p("J1.VBUS")
    s.line([(x, y), (x + 30, y)], C["pwr"])
    e = s.resistor(x + 30, y, "F1", "PTC 3 A", color=C["pwr"])
    s.line([e, (e[0] + 40, y)], C["pwr"]); s.flag(e[0] + 40, y, "VBUS", C["pwr"])
    for pin, ref in (("J1.CC1", "R1"), ("J1.CC2", "R2")):
        x, y = p(pin)
        e = s.resistor(x, y, ref, "5,1 k")
        s.line([e, (e[0] + 20, y), (e[0] + 20, y + 10)]); s.gnd(e[0] + 20, y + 10)
    to_flag("J1.DP", "USB_DP", C["usb"], 130); to_flag("J1.DM", "USB_DM", C["usb"], 130); to_gnd("J1.GND")

    s.module("U1", 680, 170, 220, "U1 USBLC6-2SC6", "ESD-Schutz USB",
             [("I1", "", "I/O1", U), ("I2", "", "I/O2", U), ("GND", "", "GND", U)],
             [("O1", "", "I/O1", U), ("O2", "", "I/O2", U), ("VBUS", "", "VBUS", U)], pitch=46, top=70, nums=False)
    to_flag("U1.I1", "USB_DP", C["usb"], 40); to_flag("U1.I2", "USB_DM", C["usb"], 40); to_gnd("U1.GND")
    to_flag("U1.O1", "USB_DP", C["usb"], 30); to_flag("U1.O2", "USB_DM", C["usb"], 30)
    to_flag("U1.VBUS", "VBUS", C["pwr"], 30)
    small(690, 360, "liegt direkt hinter J1 auf D+/D− und VBUS")

    s.module("U2", 400, 520, 260, "U2 CH334F", "USB-Hub 2.0, QFN-24",
             [("VBUS", "", "19 V5", U), ("V33", "", "20 VDD33", U), ("DP", "", "15 DPU", U),
              ("DM", "", "14 DMU", U), ("PSELF", "", "18 PSELF", U), ("GND", "", "GND (Pad)", U)],
             [("D1P", "", "12 DP1", U), ("D1M", "", "11 DM1", U), ("D2P", "", "10 DP2", U), ("D2M", "", "9 DM2", U),
              ("XT", "", "4/3 XI/XO", U)], pitch=46, top=70, nums=False)
    to_text("U2.PSELF", "R63 10 k → GND (busversorgt)")
    to_text("U2.XT", "Y2 12 MHz (Last-C intern)")
    to_flag("U2.VBUS", "VBUS", C["pwr"], 150); under("U2.VBUS", "C1 10 µF → GND", 20)
    to_text("U2.V33", "C2 1 µF → GND")
    to_flag("U2.DP", "USB_DP", C["usb"], 150); to_flag("U2.DM", "USB_DM", C["usb"], 150); to_gnd("U2.GND")
    for pin, name in (("U2.D1P", "C5_USB_DP"), ("U2.D1M", "C5_USB_DM"), ("U2.D2P", "S3_USB_DP"),
                      ("U2.D2M", "S3_USB_DM")):
        to_flag(pin, name, C["usb"], 40)
    s.module("U15", 840, 360, 180, "U15 TPS2116", "Vorrang Station",
             [("IN1", "", "3 VIN1", U), ("IN2", "", "6 VIN2", U), ("PR1", "", "4 PR1", U), ("GND", "", "1 GND", U)],
             [("OUT", "", "2+7 VOUT", U), ("ST", "", "8 ST", "nc"), ("MODE", "", "5 MODE", U)], pitch=40, top=64,
             nums=False)
    to_flag("U15.IN1", "DOCK_5V", C["pwr"], 40); to_flag("U15.IN2", "VBUS", C["pwr"], 40); to_gnd("U15.GND")
    to_text("U15.PR1", "R61/R62", INK, 16)
    to_text("U15.MODE", "→ DOCK_5V", C["pwr"], 16)
    to_flag("U15.OUT", "VBUS_CHG", C["pwr"], 10)
    s.note(60, 868, ["Ein USB-C für alles: Laden (über U15 → U3) und Flashen/Konsole beider ESP32 über den Hub.",
                     "In der Basisstation lädt U15 aus deren 5 V (DOCK_5V). Die USB-C-Buchsen der Module bleiben unbenutzt.",
                     "U15: Vorrang Station (MODE → VIN1, PR1 über R61 100 k von DOCK_5V und R62 33 k → GND, schaltet ab ca. 4 V).",
                     "C89 1 µF an VIN2 (Pin 6) und C90 1 µF an VIN1 (Pin 3), je direkt am Pin nach GND: dämpft Spitzen beim Einstecken."],
           size=12)

    # ======================================================================= B · Laden + Akku
    s.block(1130, 100, 1300, 840, "B · Laderegler mit Power-Path, 2× 18650 parallel, Schutz, Ladezustand")
    s.module("U3", 1400, 170, 260, "U3 BQ25895", "Lader 2 A, Power-Path, I2C 0x6A (Bus C5)",
             [("VBUS", "", "VBUS", U), ("PMID", "", "PMID", U), ("REGN", "", "REGN", U), ("ILIM", "", "ILIM", U),
              ("TS", "", "TS", U), ("DP", "", "D+", U), ("DM", "", "D−", U), ("OTG", "", "OTG", U), ("CE", "", "/CE", U),
              ("PGND", "", "PGND / GND", U)],
             [("SW", "", "SW", U), ("BTST", "", "BTST", U), ("SYS", "", "SYS", U), ("BAT", "", "BAT", U),
              ("SDA", "", "SDA", U), ("SCL", "", "SCL", U), ("INT", "", "/INT", U), ("STAT", "", "STAT", U),
              ("QON", "", "/QON", U), ("DSEL", "", "DSEL", U)], pitch=50, top=70, nums=False)
    to_flag("U3.VBUS", "VBUS_CHG", C["pwr"], 120); under("U3.VBUS", "C3 1 µF → GND", 10)
    to_text("U3.PMID", "C4 22 µF → GND")
    to_flag("U3.REGN", "REGN", C["pwr"], 120); under("U3.REGN", "C5 4,7 µF → GND", 10)
    to_text("U3.ILIM", "R3 160 Ω → GND (2,2 A)")
    to_flag("U3.TS", "TS", C["ana"], 120)
    to_flag("U3.DP", "USB_DP", C["usb"], 120); to_flag("U3.DM", "USB_DM", C["usb"], 120)
    for pin in ("U3.OTG", "U3.CE", "U3.PGND"):
        to_gnd(pin)
    x, y = p("U3.SW"); s.line([(x, y), (x + 20, y)])
    e = s.inductor(x + 20, y, "L1", "2,2 µH / 5 A")
    ys = p("U3.SYS")[1]
    s.line([e, (e[0] + 20, y), (e[0] + 20, ys)], C["pwr"]); s.dot(e[0] + 20, ys, INK)
    xb, yb = p("U3.BTST"); s.line([(xb, yb), (xb + 10, yb)])
    e2 = s.cap(xb + 10, yb, "", "", vertical=False); small(xb + 14, yb + 28, "C6 47 nF")
    s.line([e2, (xb + 80, yb), (xb + 80, y)]); s.dot(xb + 80, y, INK)
    x, y = p("U3.SYS"); s.line([(x, y), (x + 170, y)], C["pwr"]); s.flag(x + 170, y, "VSYS", C["pwr"])
    small(x + 70, y + 18, "C7 2× 10 µF → GND")
    x, y = p("U3.BAT"); s.line([(x, y), (x + 170, y)], C["pwr"]); s.flag(x + 170, y, "BAT+", C["pwr"])
    small(x + 70, y + 18, "C8 10 µF → GND")
    for pin, name in (("U3.SDA", "SDA_A"), ("U3.SCL", "SCL_A"), ("U3.INT", "BQ_INT")):
        to_flag(pin, name, C["i2c"], 170)
    small(p("U3.INT")[0] + 40, p("U3.INT")[1] + 16, "R4 10 k → +3V3 (Pull-up)")
    to_text("U3.STAT", "offen (Ladeanzeige am Display)")
    x, y = p("U3.QON"); s.line([(x, y), (x + 20, y)])
    a, b = s.button(x + 20, y, "S1 EIN/AUS", "below")
    s.line([b, (b[0] + 16, y), (b[0] + 16, y + 6)]); s.gnd(b[0] + 16, y + 6)
    s.dot(x + 10, y, INK); s.line([(x + 10, y), (x + 10, y + 56), (x + 30, y + 56)], C["btn"])
    e = s.diode(x + 30, y + 56, "D2", "BAT54", color=C["btn"])
    s.line([e, (e[0] + 20, y + 56)], C["btn"]); s.flag(e[0] + 20, y + 56, "PWR_KEY", C["btn"])
    small(1690, 880, "S1 kurz: Ein (verlässt den Ship-Mode)")
    small(1690, 900, "S1 lang: S3 meldet ab → Ship-Mode (Aus)")
    small(1690, 920, "DSEL: R64 10 k → +3V3")

    # TS-Netzwerk
    bx, by = 1180, 790
    s.text(bx, by - 34, "TS-Netzwerk (Akku-Temperatur)", 13, INK, weight="bold", family=SANS)
    s.flag(bx + 20, by, "REGN", C["pwr"], "L")
    e = s.resistor(bx + 20, by, "R6", "5,23 k*")
    s.line([e, (e[0] + 40, by)], C["ana"]); s.dot(e[0] + 40, by, INK)
    s.line([(e[0] + 40, by), (e[0] + 40, by - 18), (e[0] + 60, by - 18)], C["ana"]); s.flag(e[0] + 60, by - 18, "TS", C["ana"])
    s.gnd(*s.resistor(e[0] + 40, by, "R7", "30,1 k*", vertical=True))
    s.line([(e[0] + 40, by), (e[0] + 130, by)])
    s.gnd(*s.resistor(e[0] + 130, by, "RT1", "NTC 10 k", vertical=True))

    # Akkus
    ax, ay = 2060, 190
    s.text(ax, ay - 16, "BT1, BT2: 2× 18650 parallel (gleiche Zellen!)", 13, INK, weight="bold", family=SANS)
    for i in range(2):
        cx = ax + 40 + i * 130
        s.line([(cx, ay + 10), (cx, ay + 40)], C["pwr"])
        s.line([(cx - 22, ay + 40), (cx + 22, ay + 40)], INK, 4)
        s.line([(cx - 12, ay + 50), (cx + 12, ay + 50)], INK, 4)
        s.line([(cx, ay + 50), (cx, ay + 90)])
        s.text(cx + 28, ay + 45, f"BT{i + 1}", 13, INK, weight="bold")
    s.line([(ax + 40, ay + 10), (ax + 220, ay + 10)], C["pwr"]); s.flag(ax + 220, ay + 10, "BAT+", C["pwr"])
    s.line([(ax + 40, ay + 90), (ax + 220, ay + 90)]); s.flag(ax + 220, ay + 90, "BAT−", INK)
    s.dot(ax + 170, ay + 10, INK); s.dot(ax + 170, ay + 90, INK)

    s.module("U4", 2170, 360, 160, "U4 DW01A", "Schutz · C9 100 nF an VCC",
             [("VCC", "", "VCC", U), ("GND", "", "GND", U), ("CS", "", "CS", U)],
             [("OD", "", "OD", U), ("OC", "", "OC", U), ("TD", "", "TD", "nc")], pitch=40, top=64, nums=False)
    x, y = p("U4.VCC"); s.line([(x, y), (x - 10, y)])
    s.resistor(x - 70, y, "R8", "100 Ω"); s.flag(x - 70, y, "BAT+", C["pwr"], "L")
    to_flag("U4.GND", "BAT−", INK, 90)
    x, y = p("U4.CS"); s.line([(x, y), (x - 10, y)]); s.resistor(x - 70, y, "R9", "1 k"); s.flag(x - 70, y, "P−", INK, "L")
    s.module("Q1", 2170, 560, 160, "Q1 FS8205A", "2× N-MOSFET", [("G1", "", "G1", U), ("S1", "", "S1", U)],
             [("G2", "", "G2", U), ("S2", "", "S2", U)], pitch=40, top=64, nums=False)
    xo, yo = p("U4.OD"); xg, yg = p("Q1.G1")
    s.line([(xo, yo), (xo + 20, yo), (xo + 20, 530), (xg - 20, 530), (xg - 20, yg), (xg, yg)])
    xc, yc = p("U4.OC"); x2_, y2_ = p("Q1.G2")
    s.line([(xc, yc), (xc + 50, yc), (xc + 50, y2_), (x2_, y2_)])
    to_flag("Q1.S1", "BAT−", INK, 40); to_flag("Q1.S2", "P− = GND", INK, 30)
    s.text(2250, 700, "Drains intern verbunden", 12, "#555", anchor="middle", family=SANS)

    s.module("U5", 2170, 740, 180, "U5 MAX17048", "Ladezustand %, I2C 0x36",
             [("CELL", "", "2 CELL", U), ("VDD", "", "3 VDD", U), ("GND", "", "4 GND", U)],
             [("SDA", "", "8 SDA", U), ("SCL", "", "7 SCL", U), ("ALRT", "", "5 ALRT", U)], pitch=34, top=60,
             nums=False)
    to_flag("U5.CELL", "BAT+", C["pwr"], 60)
    to_text("U5.VDD", "= CELL, C10 1 µF → GND", C["pwr"])
    to_gnd("U5.GND", 20)
    small(2175, 922, "CTG (1) + QSTRT (6) → GND")
    for pin, name in (("U5.SDA", "SDA_S3"), ("U5.SCL", "SCL_S3"), ("U5.ALRT", "BAT_ALRT")):
        to_flag(pin, name, C["i2c"], 30)

    # ======================================================================= C · Spannungen
    s.block(2450, 100, 1420, 840, "C · Spannungen: 3,3 V (Logik), ±5 V (Analog), 48 V (Phantom)")
    s.module("U6", 2680, 170, 230, "U6 TPS63020", "Buck-Boost 3,3 V / 2 A",
             [("VIN", "", "VIN", U), ("VINA", "", "VINA", U), ("EN", "", "EN", U), ("PS", "", "PS/SYNC", U),
              ("GND", "", "GND/PGND", U)],
             [("L1", "", "L1", U), ("L2", "", "L2", U), ("VOUT", "", "VOUT", U), ("FB", "", "FB", U),
              ("PG", "", "PG", "nc")], pitch=46, top=70, nums=False)
    to_flag("U6.VIN", "VSYS", C["pwr"], 160); under("U6.VIN", "C11 2× 10 µF → GND", 96)
    x2, y2 = p("U6.VINA"); s.line([(x2, y2), (x2 - 10, y2)]); s.resistor(x2 - 70, y2, "R10", "100 Ω"); small(x2 - 4, y2 + 31, "C13 100 nF → GND", anchor="end")
    s.line([(x2 - 70, y2), (x2 - 80, y2), (x2 - 80, p("U6.VIN")[1])], C["pwr"]); s.dot(x2 - 80, p("U6.VIN")[1], INK)
    to_text("U6.EN", "→ VSYS", C["pwr"]); to_text("U6.PS", "→ VSYS (PWM)", C["pwr"])
    to_gnd("U6.GND")
    xa, ya = p("U6.L1"); xb_, yb_ = p("U6.L2")
    s.line([(xa, ya), (xa + 10, ya)]); s.inductor(xa + 10, ya, "L2", "1,5 µH / 4 A")
    s.line([(xa + 110, ya), (xa + 124, ya), (xa + 124, yb_), (xb_, yb_)])
    x, y = p("U6.VOUT"); s.line([(x, y), (x + 130, y)], C["pwr"]); s.flag(x + 130, y, "+3V3", C["pwr"])
    small(x + 40, y + 18, "C12 3× 22 µF → GND")
    to_text("U6.FB", "R96 1 M → VOUT, R97 180 k → GND (3,28 V)")

    s.module("U7", 2720, 540, 230, "U7 TPS65130", "±6 V Doppelwandler, PWM",
             [("EN", "", "8+10 ENP/ENN", U), ("VIN", "", "4 VIN", U), ("INN", "", "5+6 INN", U), ("INP", "", "1+24 INP", U),
              ("PS", "", "9+11 PSP/PSN", U), ("GND", "", "2,3,19 GND", U)],
             [("VPOS", "", "23 VPOS", U), ("FBP", "", "22 FBP", U), ("VREF", "", "17 VREF", U), ("FBN", "", "16 FBN", U),
              ("VNEG", "", "15 VNEG", U), ("OUTN", "", "13+14 OUTN", U), ("CP", "", "21 CP", U), ("CN", "", "18 CN", U)],
             pitch=34, top=64, nums=False)
    to_flag("U7.EN", "ANA_EN", C["i2c"], 40)
    to_text("U7.VIN", "R74 ← VSYS")
    to_flag("U7.INN", "VSYS", C["pwr"], 40); under("U7.INN", "C61 4,7 µF", 10)
    to_text("U7.INP", "L3 ← VSYS")
    to_gnd("U7.PS"); to_gnd("U7.GND")
    to_flag("U7.VPOS", "V6P", C["pwr"], 20)
    to_text("U7.FBP", "R70 / R71")
    to_text("U7.VREF", "C63 220 nF")
    to_text("U7.FBN", "R72 / R73")
    to_flag("U7.VNEG", "V6N", C["pwr"], 20)
    to_text("U7.OUTN", "L4 → GND, D6")
    to_text("U7.CP", "C66 10 nF"); to_text("U7.CN", "C67 4,7 nF")
    small(2470, 896, "R70 523 k V6P→FBP, R71 120 k FBP→GND, R72 649 k V6N→FBN, R73 120 k FBN→VREF, C60 100 nF, C61 4,7 µF,")
    small(2470, 914, "L3/L4 4,7 µH, D5 INP→V6P und D6 V6N→OUTN Schottky 1 A, C62/C64 22 µF. Ergibt ±5,96 V vor den LDOs.")
    s.module("U17", 3300, 540, 190, "U17 TPS7A4901", "LDO +5 V rauscharm",
             [("IN", "", "IN + EN", U), ("GND", "", "GND", U)], [("OUT", "", "OUT", U), ("FB", "", "FB", U)],
             pitch=34, top=64, nums=False)
    to_flag("U17.IN", "V6P", C["pwr"], 30); to_gnd("U17.GND")
    to_flag("U17.OUT", "+5VA", C["pwr"], 40); under("U17.OUT", "C76 10 µF", 10)
    to_text("U17.FB", "R75 32,4 k ∥ C83 10 n / R76 10 k")
    small(3300, 692, "NR/SS (6): C81 10 nF · Pin 3 NC, 7 DNC frei")
    s.module("U18", 3300, 720, 190, "U18 TPS7A3001", "LDO −5 V rauscharm",
             [("IN", "", "IN + EN", U), ("GND", "", "GND", U)],
             [("OUT", "", "OUT", U), ("FB", "", "FB", U)], pitch=34, top=64, nums=False)
    to_flag("U18.IN", "V6N", C["pwr"], 30); to_gnd("U18.GND")
    to_flag("U18.OUT", "−5VA", C["pwr"], 40); under("U18.OUT", "C77 10 µF", 10)
    to_text("U18.FB", "R77 32,4 k ∥ C84 10 n / R78 10 k")
    small(3300, 872, "NR/SS (6): C82 10 nF · Pin 3 NC, 7 DNC frei")

    s.module("U8", 3270, 150, 200, "U8 LM5155", "Boost ≈ 24 V, ca. 500 kHz",
             [("BIAS", "", "1+2 BIAS/VCC", U), ("UVLO", "", "12 UVLO", U), ("RT", "", "10 RT", U), ("SS", "", "9 SS", U),
              ("COMP", "", "6 COMP", U), ("GND", "", "4+7 GND", U)],
             [("GATE", "", "3 GATE", U), ("CS", "", "5 CS", U), ("FB", "", "8 FB", U)], pitch=30, top=60, nums=False)
    to_flag("U8.BIAS", "VSYS", C["pwr"], 40); to_flag("U8.UVLO", "P48_EN", C["p48"], 40)
    to_text("U8.RT", "R80 44,2 k"); to_text("U8.SS", "C74 47 nF"); to_text("U8.COMP", "R85/C75/C87")
    to_gnd("U8.GND")
    to_text("U8.GATE", "Q4 Gate"); to_text("U8.CS", "R86 → R81"); to_text("U8.FB", "R11/R12")
    s.note(3600, 150, ["Leistungsteil 48 V:",
                       "VSYS → L5 22 µH → Q4 Drain",
                       "Q4 AO3422 (55 V, Gate ab 2,5 V)",
                       "R81 68 mΩ, R86 2 k, R11 470 k, R12 10 k",
                       "R85 1 k + C75 150 nF, C87 1 nF",
                       "D7 → P24 ≈ 24 V (C71 1 µF/100 V)",
                       "Verdoppler: C72 1 µF/100 V,",
                       "D8, D9 → P48_RAW (C73)",
                       "Dioden Schottky 100 V",
                       "",
                       "P48-Schalter:",
                       "Q2 ZXMP10A13F (S = P48_RAW)",
                       "D → R13 100 Ω → P48",
                       "C16 47 µF/63 V an P48",
                       "G–S: R82 100 k + DZ1 15 V",
                       "R83 47 k Gate → Q3 C",
                       "Q3 MMBTA42, E = GND",
                       "B ← R84 10 k ← P48_SW",
                       "R90 10 k: P48_SW → GND",
                       "R91 10 k: P48_EN → GND"], size=12)

    # ======================================================================= D · C5
    s.block(30, 960, 1000, 820, "D · ESP32-C5-Zero (gesteckt): Funk, Audio, Tasten")
    c5l = [("5V", "", "5V", "nc"), ("GND", "", "GND", U), ("3V3", "", "3V3", U), ("GP0", "", "GP0", U),
           ("GP1", "", "GP1", U), ("GP2", "", "GP2", U), ("GP3", "", "GP3", U), ("GP4", "", "GP4", U),
           ("GP5", "", "GP5", U)]
    c5r = [("GP11", "", "GP11", U), ("GP12", "", "GP12", U), ("GP13", "", "GP13 D−", U), ("GP14", "", "GP14 D+", U),
           ("GP10", "", "GP10", U), ("GP9", "", "GP9", U), ("GP8", "", "GP8", U), ("GP7", "", "GP7", U),
           ("GP6", "", "GP6", U)]
    s.module("C5", 420, 1040, 220, "J2 ESP32-C5-Zero", "2× 9 Buchsenleiste", c5l, c5r, pitch=60, top=70)
    to_gnd("C5.GND")
    to_flag("C5.3V3", "+3V3", C["pwr"], 140); under("C5.3V3", "C44 10 µF → GND", 20)
    for k, (name, col) in {"GP0": ("DOCK_CS", C["btn"]), "GP1": ("DOCK_MISO", C["btn"]),
                           "GP2": ("UART_C5_TX", C["uart"]), "GP3": ("UART_S3_TX", C["uart"]), "GP4": ("I2S_BCLK", C["i2s"]),
                           "GP5": ("I2S_WS", C["i2s"])}.items():
        to_flag(f"C5.{k}", name, col, 60)
    for k, (name, col) in {"GP11": ("DOCK_SCK", C["btn"]), "GP12": ("DOCK_MOSI", C["btn"]), "GP13": ("C5_USB_DM", C["usb"]),
                           "GP14": ("C5_USB_DP", C["usb"]), "GP10": ("SCL_A", C["i2c"]), "GP9": ("SDA_A", C["i2c"]),
                           "GP8": ("I2S_DOUT", C["i2sd"]), "GP7": ("LED_DATA", C["led"]),
                           "GP6": ("I2S_DIN", C["i2sd"])}.items():
        to_flag(f"C5.{k}", name, col, 60)
    s.note(60, 1660, ["C5 ist I2S-Master (BCLK/WS zum Codec). Codec-PLL nutzt BCLK, kein MCLK nötig.",
                      "I2C-A (GP9/GP10): Codec U9 (0x18) + I/O-Expander U10 (0x20, auch Tasten T1–T4), Pull-ups R14/R15 4,7 k.",
                      "GP0/GP1/GP11/GP12: SPI zur Basisstation (W5500 dort), über R50–R53 33 Ω und ESD U14 an J7.",
                      "IPEX-Antenne nach oben aus dem Gehäuse führen. Modul-USB-C nicht benutzen."], size=13)

    # ======================================================================= E · S3
    s.block(1050, 960, 1000, 820, "E · ESP32-S3-Touch-LCD-2.8B (gesteckt): Display + Touch, Drehgeber, Akku")
    ln = {3: ("SDA_S3", C["i2c"]), 4: ("SCL_S3", C["i2c"]), 6: ("S3_EXP_INT", C["i2c"]), 8: ("S3_USB_DP", C["usb"]),
          9: ("S3_USB_DM", C["usb"]), 11: ("VSYS", C["pwr"])}
    rn = {3: ("UART_S3_TX", C["uart"]), 4: ("UART_C5_TX", C["uart"])}
    lp = ["GND", "3V3", "GP15 SDA", "GP7 SCL", "GP16 TP_INT", "GP4", "GP0 BOOT", "GP20 D+", "GP19 D−", "GND", "VCC",
          "5V (frei)"]
    rp = ["GND", "3V3", "GP43 TX", "GP44 RX", "GP37 PSRAM", "GP36 PSRAM", "GP35 PSRAM", "GP34 PSRAM", "GP33 PSRAM",
          "GND", "BAT (frei)", "5V (frei)"]

    def st3(n, lab, used):
        return U if (n in used or lab == "GND") else "nc"

    s.module("S3", 1400, 1000, 300, "J3/J4 ESP32-S3-Touch-LCD-2.8B", "2× 12 Buchsenleiste",
             [(f"L{i + 1}", f"L{i + 1}", t, st3(i + 1, t, ln)) for i, t in enumerate(lp)],
             [(f"R{i + 1}", f"R{i + 1}", t, st3(i + 1, t, rn)) for i, t in enumerate(rp)], pitch=30, top=64)
    for i, t in enumerate(lp):
        if t == "GND":
            to_gnd(f"S3.L{i + 1}", 24)
    for i, t in enumerate(rp):
        if t == "GND":
            to_gnd(f"S3.R{i + 1}", 24)
    for n, (name, col) in ln.items():
        to_flag(f"S3.L{n}", name, col, 50)
    for n, (name, col) in rn.items():
        to_flag(f"S3.R{n}", name, col, 50)
    s.module("U16", 1500, 1450, 260, "U16 TCA9555", "I/O-Expander S3, I2C 0x27",
             [("VCC", "", "VCC", U), ("SDA", "", "SDA", U), ("SCL", "", "SCL", U), ("ADDR", "", "A0–A2", U),
              ("INT", "", "/INT", U), ("GND", "", "GND", U)],
             [("P00", "", "P00", U), ("P01", "", "P01", U), ("P02", "", "P02", U), ("P03", "", "P03", U),
              ("P04", "", "P04", U), ("P05", "", "P05", U), ("P06", "", "P06", U), ("P07", "", "P07 frei", "nc"),
              ("P10", "", "P10", U), ("P11", "", "P11", U)], pitch=26, top=60, nums=False)
    to_flag("U16.VCC", "+3V3", C["pwr"], 50); to_flag("U16.SDA", "SDA_S3", C["i2c"], 50)
    to_flag("U16.SCL", "SCL_S3", C["i2c"], 50); to_flag("U16.ADDR", "+3V3", C["pwr"], 50)
    to_flag("U16.INT", "S3_EXP_INT", C["i2c"], 50); to_gnd("U16.GND")
    for pin, name, col in (("U16.P00", "ENC1_A", C["enc"]), ("U16.P01", "ENC1_B", C["enc"]),
                           ("U16.P02", "ENC1_SW", C["enc"]), ("U16.P03", "ENC2_A", C["enc2"]),
                           ("U16.P04", "ENC2_B", C["enc2"]), ("U16.P05", "ENC2_SW", C["enc2"]),
                           ("U16.P06", "PWR_KEY", C["btn"]),
                           ("U16.P10", "BAT_ALRT", C["i2c"]), ("U16.P11", "DOCK_DET", C["btn"])):
        to_flag(pin, name, col, 20)
    s.note(1070, 1470, ["S3_EXP_INT: R60 10 k → +3V3, C45 100 nF an VCC.",
                        "VSYS → Pin 14 VCC (= Eingang 3,3-V-Wandler",
                        "MP1605 am Board). 5V, BAT, 3V3 offen lassen.",
                        "USB-C am S3-Board im Gerät nicht anstecken.",
                        "I2C-S3: U5 0x36, U16 0x27, am Board:",
                        "TCA9554 0x20, GT911 0x5D,",
                        "PCF85063 0x51, QMI8658 0x6A.",
                        "GP16 = Touch-INT, nicht benutzen."], size=12)

    # ======================================================================= F · Codec
    s.block(2070, 960, 1560, 820, "F · Audio-Codec TLV320AIC3204 + I/O-Expander")
    s.module("U9", 2470, 1020, 280, "U9 TLV320AIC3204", "Codec 48 kHz, I2C 0x18",
             [("BCLK", "", "BCLK", U), ("WCLK", "", "WCLK", U), ("DIN", "", "DIN", U), ("DOUT", "", "DOUT", U),
              ("MCLK", "", "MCLK", U), ("SCL", "", "SCL", U), ("SDA", "", "SDA", U), ("RST", "", "RESET", U),
              ("SPI", "", "SPI_SELECT", U), ("IOVDD", "", "IOVDD", U), ("LDOIN", "", "LDOIN", U),
              ("LDOSEL", "", "LDO_SELECT", U), ("GND", "", "AVSS/DVSS/IOVSS", U)],
             [("IN1L", "", "IN1_L", U), ("IN1R", "", "IN1_R", "nc"), ("IN2L", "", "IN2_L", "nc"),
              ("IN2R", "", "IN2_R", "nc"), ("MICB", "", "MICBIAS", "nc"), ("REF", "", "REF", U),
              ("AVDD", "", "AVDD (1,8 V)", U), ("DVDD", "", "DVDD (1,8 V)", U), ("LOL", "", "LOL", U),
              ("LOR", "", "LOR", U), ("HPL", "", "HPL", "nc"), ("HPR", "", "HPR", "nc"), ("MFP", "", "MFP3/4/5", "nc")],
             pitch=48, top=70, nums=False)
    for pin, (name, col) in {"U9.BCLK": ("I2S_BCLK", C["i2s"]), "U9.WCLK": ("I2S_WS", C["i2s"]),
                             "U9.DIN": ("I2S_DOUT", C["i2sd"]), "U9.DOUT": ("I2S_DIN", C["i2sd"]),
                             "U9.SCL": ("SCL_A", C["i2c"]), "U9.SDA": ("SDA_A", C["i2c"]),
                             "U9.RST": ("CODEC_RST", C["i2c"]), "U9.IOVDD": ("+3V3", C["pwr"]),
                             "U9.LDOIN": ("3V3A", C["pwr"]), "U9.LDOSEL": ("+3V3", C["pwr"])}.items():
        to_flag(pin, name, col, 90)
    for pin in ("U9.MCLK", "U9.SPI", "U9.GND"):
        to_gnd(pin)
    small(p("U9.RST")[0] - 90, p("U9.RST")[1] + 18, "R16 10 k → +3V3", anchor="end")
    small(p("U9.IOVDD")[0] - 90, p("U9.IOVDD")[1] + 18, "C17 10 µF → GND", anchor="end")
    small(p("U9.LDOIN")[0] - 90, p("U9.LDOIN")[1] + 18, "C18 100 nF + C86 1 µF · 3V3A aus U19 LP5907-3.3 (+5VA)", anchor="end")
    small(p("U9.LDOSEL")[0] - 90, p("U9.LDOSEL")[1] + 18, "interne LDOs an → AVDD/DVDD 1,8 V", anchor="end")
    to_text("U9.REF", "C19 10 µF → GND"); to_text("U9.AVDD", "C20 10 µF → GND")
    to_text("U9.DVDD", "C21 10 µF → GND")
    to_flag("U9.IN1L", "MIC_TO_CODEC", C["ana"], 50)
    to_flag("U9.LOL", "LINE_L", C["ana"], 50); to_flag("U9.LOR", "LINE_R", C["ana"], 50)

    s.module("U10", 3230, 1200, 240, "U10 TCA9555", "I/O-Expander C5, I2C 0x20",
             [("VCC", "", "VCC", U), ("SDA", "", "SDA", U), ("SCL", "", "SCL", U), ("ADDR", "", "A0–A2", U),
              ("GND", "", "GND", U)],
             [("P0", "", "P00", U), ("P1", "", "P01", U), ("P2", "", "P02", U), ("P3", "", "P03", U), ("P4", "", "P04", U),
              ("P5", "", "P05", U), ("P10", "", "P10", U), ("P11", "", "P11", U), ("P12", "", "P12", U),
              ("P13", "", "P13", U), ("P17", "", "P17", U)], pitch=34, top=64, nums=False)
    to_flag("U10.VCC", "+3V3", C["pwr"], 70); small(p("U10.VCC")[0] - 70, p("U10.VCC")[1] + 18, "C22 100 nF", anchor="end")
    to_flag("U10.SDA", "SDA_A", C["i2c"], 70); to_flag("U10.SCL", "SCL_A", C["i2c"], 70)
    to_gnd("U10.ADDR"); to_gnd("U10.GND")
    for pin, name, col in (("U10.P0", "P48_SW", C["p48"]), ("U10.P1", "BQ_INT", C["i2c"]),
                           ("U10.P2", "HP_EN", C["ana"]), ("U10.P3", "CODEC_RST", C["i2c"]),
                           ("U10.P4", "ANA_EN", C["i2c"]), ("U10.P5", "P48_EN", C["p48"]),
                           ("U10.P10", "T1", C["btn"]), ("U10.P11", "T2", C["btn"]), ("U10.P12", "T3", C["btn"]),
                           ("U10.P13", "T4", C["btn"]), ("U10.P17", "VIB", INK)):
        to_flag(pin, name, col, 20)
    for i, t in enumerate(("Vibrationsalarm: VIB → R93 100 Ω → Q5 AO3400A (Gate), R94 10 k → GND (Start = aus).",
                           "Q5 schaltet Münzmotor J8 (1020, 3 V / 80 mA, ins Gehäuse geklebt) gegen GND,",
                           "Motor-Plus über R95 10 Ω an VSYS. D10 1N4148W + C88 100 nF parallel zum Motor.")):
        s.text(3060, 1668 + i * 18, t, 12, "#555", family=SANS)

    # ======================================================================= G · Mikrofon
    s.block(30, 1800, 1940, 780, "G · Mikrofon-Eingang: Kombibuchse XLR / 6,35 mm, Phantom 48 V, Vorverstärker")
    s.module("J5", 90, 1880, 240, "J5 Neutrik Kombi", "NCJ6FI-H (XLR + 6,35 TRS)", [],
             [("X2", "", "XLR 2 (+)", U), ("X3", "", "XLR 3 (−)", U), ("X1", "", "XLR 1 (GND)", U),
              ("TT", "", "Klinke T (+)", U), ("TR", "", "Klinke R (−)", U), ("TS", "", "Klinke S", U)], pitch=50,
             top=70, nums=False)
    x2, y2 = p("J5.X2"); x3, y3 = p("J5.X3"); xt, yt = p("J5.TT"); xr, yr = p("J5.TR")
    s.line([(xt, yt), (xt + 30, yt), (xt + 30, y2)], C["ana"]); s.dot(xt + 30, y2, INK)
    s.line([(xr, yr), (xr + 55, yr), (xr + 55, y3)], C["ana"]); s.dot(xr + 55, y3, INK)
    to_gnd("J5.X1", 20); to_gnd("J5.TS", 20)
    # Leitungen zur Vorstufe mit Phantom, DC-Block, Schutz
    s.line([(x2, y2), (480, y2)], C["ana"]); s.line([(x3, y3), (560, y3)], C["ana"])
    s.dot(480, y2, INK); s.dot(560, y3, INK)
    e = s.resistor(480, y2 - 100, "R17", "6,81 k 0,1 %", vertical=True, color=C["p48"])
    s.line([e, (480, y2)], C["p48"])
    s.line([(480, y2 - 100), (480, y2 - 112), (520, y2 - 112)], C["p48"]); s.flag(520, y2 - 112, "P48", C["p48"])
    e = s.resistor(560, y3, "R18", "6,81 k 0,1 %", vertical=True, color=C["p48"])
    s.line([e, (560, e[1] + 12), (600, e[1] + 12)], C["p48"]); s.flag(600, e[1] + 12, "P48", C["p48"])
    s.line([(480, y2), (600, y2)], C["ana"]); s.line([(560, y3), (600, y3)], C["ana"])
    for (yy, rc, rr) in ((y2, "C23", "R19"), (y3, "C24", "R20")):
        e = s.cap(600, yy, rc + " 47 µF", "", vertical=False, polar=True, color=C["ana"])
        s.line([e, (680, yy)], C["ana"])
        e = s.resistor(680, yy, rr, "47 Ω", color=C["ana"])
        s.line([e, (870, yy)], C["ana"])
        s.dot(780, yy, INK)
    s.module("U11", 900, 1880, 220, "U11 INA163", "Mic-Vorverstärker ±5 V",
             [("INP", "", "V+IN", U), ("INN", "", "V−IN", U), ("RG1", "", "RG", U), ("RG2", "", "RG", U)],
             [("VP", "", "V+", U), ("VN", "", "V−", U), ("REF", "", "REF", U), ("OUT", "", "VO + SENSE", U)], pitch=50,
             top=70, nums=False)
    xg, yg1 = p("U11.RG1"); _, yg2 = p("U11.RG2")
    s.line([(xg, yg1), (830, yg1)]); e = s.resistor(830, yg1, "RG1", "200 Ω", vertical=True)
    s.line([e, (830, e[1] + 10), (850, e[1] + 10), (850, yg2), (xg, yg2)])
    to_flag("U11.VP", "+5VA", C["pwr"], 70); to_flag("U11.VN", "−5VA", C["pwr"], 70); to_gnd("U11.REF", 20)
    x, y = p("U11.OUT"); s.line([(x, y), (x + 20, y)], C["ana"])
    e = s.resistor(x + 20, y, "R23", "4,7 k", color=C["ana"])
    s.line([e, (e[0] + 20, y)], C["ana"]); s.dot(e[0] + 20, y, INK)
    s.gnd(*s.resistor(e[0] + 20, y, "R24", "1,2 k", vertical=True))
    e3 = s.cap(e[0] + 20, y, "C29 1 µF", "", vertical=False, color=C["ana"])
    s.line([e3, (e3[0] + 20, y)], C["ana"]); s.flag(e3[0] + 20, y, "MIC_TO_CODEC", C["ana"])
    s.note(60, 2290, [
        "Schutz/Filter je Ader (am Knoten hinter R19/R20): BAV99 (D3/D4) mit beiden äußeren Pins nach GND (Klemme ±0,6 V), R21/R22 10 k nach GND,",
        "C25 470 pF zwischen den Adern, C26/C27 100 pF nach GND. Entkopplung U11: C28 10 µF + C78 100 nF an V+, C79 10 µF + C80 100 nF an V−.",
        "Verstärkung fest: RG1 200 Ω → G = 1 + 6 kΩ/200 Ω = 31 (+30 dB). Feinanpassung über die Codec-PGA (V1 ohne Umschaltung).",
        "Klinke (T/R) liegt parallel zu XLR 2/3. Phantom per Software nur einschalten, wenn ein XLR-Kondensatormikro steckt.",
    ], size=13)
    s.note(1350, 1880, [
        "Pegelplan Mikrofon:",
        "Vorverstärker fest +30 dB",
        "→ Teiler R23/R24 −14 dB",
        "→ Codec-PGA 0 … +47,5 dB",
        "= gesamt ca. +16 … +63 dB",
        "",
        "BPHS1 (dynamisch):",
        "PGA ca. +30…40 dB, Phantom AUS.",
        "Umschalten: Codec stumm → P48 →",
        "500 ms warten → Ton an.",
    ], size=13)

    # ======================================================================= H · Kopfhoerer
    s.block(1990, 1800, 780, 780, "H · Kopfhörer-Verstärker + 6,35-mm-Stereo")
    s.module("U13", 2230, 1880, 220, "U13 OPA1622", "Kopfhörer-Verstärker ±5 V",
             [("IN1", "", "IN1+", U), ("IN2", "", "IN2+", U), ("EN", "", "EN", U), ("VP", "", "V+", U),
              ("VN", "", "V−", U)],
             [("O1", "", "OUT1", U), ("O2", "", "OUT2", U), ("FB", "", "IN1−/IN2−", U)], pitch=60, top=70, nums=False)
    for pin, name, rc in (("U13.IN1", "LINE_L", "C30"), ("U13.IN2", "LINE_R", "C31")):
        x, y = p(pin); s.line([(x, y), (x - 20, y)], C["ana"])
        s.cap(x - 72, y, rc, "2,2 µF", vertical=False, color=C["ana"]); s.flag(x - 72, y, name, C["ana"], "L")
    to_flag("U13.EN", "HP_EN", C["ana"], 80); to_flag("U13.VP", "+5VA", C["pwr"], 80); to_flag("U13.VN", "−5VA", C["pwr"], 80)
    small(p("U13.VN")[0] - 80, p("U13.VN")[1] + 18, "Pad (11) an V−, GND (3) an GND", anchor="end")
    to_text("U13.FB", "siehe unten", INK, 16)
    s.module("J6", 2620, 1900, 150, "J6", "6,35 Stereo 6-pol.", [("T", "", "1 Tip (L)", U), ("R", "", "3 Ring (R)", U),
                                                       ("S", "", "5 Sleeve GND", U), ("NC", "", "2,4,6 frei", "nc")],
             [], pitch=60, top=70, nums=False)
    for po, pj, ref in (("U13.O1", "J6.T", "R31"), ("U13.O2", "J6.R", "R32")):
        x, y = p(po); s.line([(x, y), (x + 10, y)], C["ana"])
        e = s.resistor(x + 10, y, ref, "10 Ω", color=C["ana"])
        s.line([e, (e[0] + 30, y), (e[0] + 30, p(pj)[1]), p(pj)], C["ana"])
    to_gnd("J6.S", 20)
    s.note(2020, 2240, ["R25/R26 47 k: IN1+/IN2+ nach GND (Ruhepunkt).",
                        "Verstärkung ×2: R27/R28 1 k OUT → IN−, R29/R30 1 k IN− → GND.",
                        "Entkopplung: C32 10 µF + C33 100 nF an V+, C34 10 µF + C35 100 nF an V−.",
                        "HP_EN erst nach dem Hochfahren einschalten (kein Knacken). R92 10 k: HP_EN → GND.",
                        "Stereo: Mono-Mix oder Kanal A links / B rechts (Firmware)."], size=13)

    # ======================================================================= I · Bedienung
    s.block(2790, 1800, 840, 780, "I · Bedienung: 4 Tasten + LEDs, 2 Drehgeber")
    for i, net in enumerate(("T1", "T2", "T3", "T4")):
        y = 1900 + i * 80
        s.flag(2870, y, net, C["btn"], "L")
        e = s.resistor(2870, y, f"R{33 + i}", "1 k", color=C["btn"])
        s.line([e, (e[0] + 30, y)], C["btn"]); s.dot(e[0] + 30, y, INK)
        a, b = s.button(e[0] + 30, y, net, "above")
        s.line([b, (b[0] + 16, y), (b[0] + 16, y + 6)]); s.gnd(b[0] + 16, y + 6)
        small(b[0] + 50, y, f"C{36 + i} 100 nF vom Knoten nach GND")
    yl = 2250
    s.text(2810, yl - 24, "LED-Kette (je Taste eine RGB-LED)", 13, INK, weight="bold", family=SANS)
    s.flag(2870, yl + 20, "LED_DATA", C["led"], "L")
    e = s.resistor(2870, yl + 20, "R37", "33 Ω", color=C["led"]); xx = e[0]
    for i in range(4):
        s.line([(xx, yl + 20), (xx + 12, yl + 20)], C["led"])
        s.rect(xx + 12, yl, 90, 40, stroke=C["led"], fill="#ffffff", sw=2.5)
        s.text(xx + 57, yl + 13, f"LED{i + 1}", 11, C["led"], anchor="middle", weight="bold")
        s.text(xx + 57, yl + 29, "WS2812B-2020", 10, INK, anchor="middle")
        xx += 102
    small(2810, yl + 64, "DI (3) → DO (1) → DI … · VDD (4) = VSYS, GND (2), je 100 nF (C40–C43)")
    ye = 2370
    s.text(2810, ye, "Drehgeber EC11 (direkt auf der Platine)", 13, INK, weight="bold", family=SANS)
    for i, nets in enumerate((("ENC1_A", "ENC1_B", "ENC1_SW"), ("ENC2_A", "ENC2_B", "ENC2_SW"))):
        yy = ye + 40 + i * 76
        col = C["enc"] if i == 0 else C["enc2"]
        for j, n in enumerate(nets):
            s.flag(2830 + j * 200, yy, n, col)
        small(2810, yy + 26, f"ENC{i + 1}: A, B, Taster je 10 k → +3V3, 10 nF → GND, an U16 (S3) · C-Pin/Taster-Pin 2 → GND")

    # ======================================================================= J · Andock-Kontakte
    s.block(30, 2600, 1940, 440, "J · Andock-Kontakte zur Basisstation (W5500 + RJ45 + 5 V-Netzteil in der Station)")
    s.module("J7", 90, 2650, 230, "J7 Pogo Kontakt", "9-polig, magnetisch", [],
             [("G1", "", "1 GND", U), ("V5", "", "2 + 8 5V", U), ("SCK", "", "3 SCK", U), ("MOSI", "", "4 MOSI", U),
              ("DET", "", "5 DET", U), ("MISO", "", "6 MISO", U), ("CS", "", "7 CS", U), ("GND", "", "9 GND", U)],
             pitch=40, top=60, nums=False)
    to_gnd("J7.G1", 20)
    for pin, net in (("J7.SCK", "DOCK_SCK"), ("J7.MOSI", "DOCK_MOSI"), ("J7.MISO", "DOCK_MISO"), ("J7.CS", "DOCK_CS")):
        x, y = p(pin)
        s.line([(x, y), (x + 40, y)], C["btn"])
        e = s.resistor(x + 120, y, "R" + str(50 + ("SCK", "MOSI", "MISO", "CS").index(pin.split(".")[1])) + " 33 Ω", "",
                       color=C["btn"])
        s.line([(x + 40, y), (x + 120, y)], C["btn"]); s.line([e, (e[0] + 30, y)], C["btn"])
        s.flag(e[0] + 30, y, net, C["btn"])
    to_flag("J7.V5", "DOCK_5V", C["pwr"], 60); small(p("J7.V5")[0] + 10, p("J7.V5")[1] + 18, "C46 10 µF → GND")
    to_flag("J7.DET", "DOCK_DET", C["btn"], 60); small(p("J7.DET")[0] + 10, p("J7.DET")[1] + 18, "über R79 1 k"); to_gnd("J7.GND", 20)
    s.note(900, 2660, ["U14 TPD4E05U06 (ESD, 4-fach) direkt an J7 auf SCK/MOSI/MISO/CS,",
                       "dahinter R50–R53 33 Ω zum C5. DOCK_DET: Pull-up im TCA9555, Station zieht auf GND.",
                       "Station: W5500 (SPI → 100-Mbit-LAN) + RJ45 mit Übertrager + 5 V/3 A, Federstifte geführt.",
                       "Firmware: Station erkannt → LAN starten, Sitzung beim Gateway FORTSETZEN (kein Ab-/Anmelden),",
                       "WLAN optional aus. Herausgenommen → zurück auf WLAN, wieder fortsetzen."], size=13)

    s.legend(1350, 2420, [(C["pwr"], "Versorgung"), (C["i2c"], "I2C / Steuerung"), (C["i2s"], "I2S-Takte"),
                          (C["i2sd"], "I2S-Daten")], size=13)
    s.legend(1600, 2420, [(C["ana"], "Analog-Audio"), (C["p48"], "Phantom 48 V"), (C["usb"], "USB"),
                          (C["uart"], "UART C5 ↔ S3")], size=13)
    return s.svg()


if __name__ == "__main__":
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    for name, fn in (("schaltplan-testaufbau.svg", testaufbau), ("schaltplan-platine-v1.svg", platine)):
        path = os.path.join(out, name)
        with open(path, "w", encoding="utf-8") as f:
            f.write(fn())
        print("geschrieben:", path)
