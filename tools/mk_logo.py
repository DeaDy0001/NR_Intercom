#!/usr/bin/env python3
"""
Erzeugt die Logo-Masken fuer die Startanimation des 2,8"-Displays (firmware/display-28b/main/logo_data.c).

Quellen (mit Transparenz): firmware/display-28b/assets/netrock-icon.png (Symbol) und netrock-logo.png (ganzes Logo,
daraus die beiden Schriftzeilen). Jede Maske ist 8 Bit Deckkraft je Pixel (0..255), die Farbe setzt die Firmware.
Aufruf aus dem Repository-Wurzelordner:  python3 tools/mk_logo.py
"""
import os
import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
ASSETS = os.path.join(ROOT, "firmware", "display-28b", "assets")
OUT = os.path.join(ROOT, "firmware", "display-28b", "main")

ICON_W = 220                  # Symbol (abgerundetes Rechteck mit Pause/Play)
TEXT_W = 420                  # Schriftzug NETROCK / ENTERTAINMENT
GLOW = 22                     # Rand fuer den Leuchtschein


def fit(img, w):
    h = round(img.height * w / img.width)
    return img.resize((w, h), Image.LANCZOS)


def mask_of(img):
    return np.array(img.split()[3], dtype=np.uint8)


def glow(mask, radius):
    m = Image.fromarray(mask)
    big = Image.new("L", (m.width + 2 * GLOW, m.height + 2 * GLOW), 0)
    big.paste(m, (GLOW, GLOW))
    g = big.filter(ImageFilter.GaussianBlur(radius))
    a = np.array(g, dtype=np.float32)
    a = np.clip(a * 1.8, 0, 255)                  # kraeftiger, damit der Schein auch weiter aussen sichtbar ist
    # halbe Aufloesung: der Schein ist ohnehin weich, so ist er viermal kleiner (passt ins schnelle interne RAM)
    h, w = a.shape
    half = Image.fromarray(a.astype(np.uint8)).resize(((w + 1) // 2, (h + 1) // 2), Image.LANCZOS)
    return np.array(half, dtype=np.uint8)


def c_array(name, a):
    h, w = a.shape
    data = a.flatten()
    lines = [", ".join(str(v) for v in data[i:i + 32]) for i in range(0, len(data), 32)]
    body = ",\n    ".join(lines)
    return (f"const uint8_t {name}_px[{w * h}] = {{\n    {body}\n}};\n"
            f"const logo_mask_t {name} = {{ {w}, {h}, {name}_px }};\n\n")


def main():
    icon = Image.open(os.path.join(ASSETS, "netrock-icon.png")).convert("RGBA")
    logo = Image.open(os.path.join(ASSETS, "netrock-logo.png")).convert("RGBA")

    # Symbol: Kasten = Deckkraft, Zeichen (weiss) = Helligkeit innerhalb des Kastens
    ic = fit(icon, ICON_W)
    a = np.array(ic, dtype=np.float32)
    box = a[:, :, 3].astype(np.uint8)
    white = np.clip((a[:, :, :3].min(axis=2) - 2.0) / 253.0, 0, 1) * a[:, :, 3]
    sym = np.clip(white, 0, 255).astype(np.uint8)

    # Schriftzug: rechts vom Symbol, zwei Zeilen (aus dem ganzen Logo ausgeschnitten)
    A = mask_of(logo)
    cols = np.where(A.max(axis=0) > 40)[0]
    x0, run = None, 0                                       # erste breite Luecke (> 15 px) = zwischen Symbol und Text
    for x in range(cols.min(), cols.max()):
        run = run + 1 if A[:, x].max() <= 40 else 0
        if run > 15:
            x0 = x
        elif x0 is not None and run == 0:
            break
    sub = A[:, x0:]
    rows = sub.max(axis=1) > 40
    seg, start = [], None
    for y, r in enumerate(rows):
        if r and start is None:
            start = y
        if not r and start is not None:
            seg.append((start, y))
            start = None
    if start is not None:
        seg.append((start, len(rows)))
    (l1a, l1b), (l2a, l2b) = seg[0], seg[1]
    xs = np.where(sub.max(axis=0) > 40)[0]
    xa, xb = xs.min(), xs.max() + 1
    scale = TEXT_W / (xb - xa)
    def line(ya, yb):
        crop = logo.crop((x0 + xa, ya, x0 + xb, yb))
        return mask_of(crop.resize((TEXT_W, max(1, round((yb - ya) * scale))), Image.LANCZOS))
    t1, t2 = line(l1a, l1b), line(l2a, l2b)
    gap12 = max(4, round((l2a - l1b) * scale))

    # Leuchtschein: Symbol und Schriftzug (beide Zeilen zusammen)
    both = np.zeros((t1.shape[0] + gap12 + t2.shape[0], TEXT_W), dtype=np.uint8)
    both[:t1.shape[0]] = t1
    both[t1.shape[0] + gap12:] = t2

    src = ["// Erzeugt von tools/mk_logo.py aus firmware/display-28b/assets - nicht von Hand aendern\n",
           '#include "logo_data.h"\n\n']
    for name, arr in (("logo_box", box), ("logo_sym", sym), ("logo_box_glow", glow(box, 10)),
                      ("logo_txt1", t1), ("logo_txt2", t2), ("logo_txt_glow", glow(both, 7))):
        src.append(c_array(name, arr))
    src.append(f"const int logo_txt_gap = {gap12};\n")
    open(os.path.join(OUT, "logo_data.c"), "w").write("".join(src))
    open(os.path.join(OUT, "logo_data.h"), "w").write(
        "#pragma once\n#include <stdint.h>\n\n"
        "// Masken der Startanimation (8 Bit Deckkraft je Pixel), erzeugt von tools/mk_logo.py\n"
        "typedef struct { int w, h; const uint8_t *px; } logo_mask_t;\n\n"
        "extern const logo_mask_t logo_box;       // Kasten des Symbols\n"
        "extern const logo_mask_t logo_sym;       // Pause/Play-Zeichen im Kasten\n"
        f"extern const logo_mask_t logo_box_glow;  // weicher Schein um den Kasten (Rand {GLOW} px, halbe Aufloesung)\n"
        "extern const logo_mask_t logo_txt1;      // NETROCK\n"
        "extern const logo_mask_t logo_txt2;      // ENTERTAINMENT\n"
        f"extern const logo_mask_t logo_txt_glow; // Schein um beide Zeilen (Rand {GLOW} px, halbe Aufloesung)\n"
        "extern const int logo_txt_gap;           // Abstand zwischen den Zeilen\n"
        f"#define LOGO_GLOW {GLOW}\n")
    total = sum(x.size for x in (box, sym, t1, t2)) + glow(box, 10).size + glow(both, 7).size
    print(f"Symbol {box.shape[1]}x{box.shape[0]}, NETROCK {t1.shape[1]}x{t1.shape[0]}, "
          f"ENTERTAINMENT {t2.shape[1]}x{t2.shape[0]}, Abstand {gap12}, zusammen {total // 1024} KB")
    # Kontrollbild
    prev = np.zeros((box.shape[0] + both.shape[0] + 20, max(ICON_W, TEXT_W)), dtype=np.uint8)
    prev[:box.shape[0], :ICON_W] = np.maximum(box // 3, sym)
    prev[box.shape[0] + 20:, :TEXT_W] = both
    Image.fromarray(prev).save(os.path.join(ASSETS, "masken-kontrolle.png"))


if __name__ == "__main__":
    main()
