#!/usr/bin/env python3
"""Zeichnet die Konturen des NetRock-Logos nach (firmware/display-28b/assets/netrock-logo.png -> logo.json).
Nur nötig, wenn sich das Logo ändert. Braucht: pip install opencv-python-headless pillow numpy"""
import json, os
import cv2
import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
A = np.array(Image.open(os.path.join(HERE, "../../firmware/display-28b/assets/netrock-logo.png")).convert("RGBA")).astype(float)
m = A[:, :, 3] * (1 - np.clip((A[:, :, :3].min(axis=2) - 2) / 253, 0, 1))      # dunkle Flächen; Weiß zählt als Loch
m = cv2.resize(np.pad(m, 4), None, fx=4, fy=4, interpolation=cv2.INTER_CUBIC)
b = (cv2.GaussianBlur(m, (0, 0), 3) > 127).astype(np.uint8)
cs, h = cv2.findContours(b, cv2.RETR_CCOMP, cv2.CHAIN_APPROX_NONE)
ys, xs = np.where(b)
x0, x1, y0, y1 = xs.min(), xs.max(), ys.min(), ys.max()
ring = lambda c: [[round((float(p[0][0]) - x0) / 4, 2), round((y1 - float(p[0][1])) / 4, 2)] for p in cv2.approxPolyDP(c, 1.6, True)]
shapes = []
for i, c in enumerate(cs):
    if h[0][i][3] < 0 and cv2.contourArea(c) > 400:
        shapes.append([ring(c)] + [ring(cs[j]) for j in range(len(cs)) if h[0][j][3] == i and cv2.contourArea(cs[j]) > 400])
json.dump({"w": (x1 - x0) / 4, "h": (y1 - y0) / 4, "shapes": shapes}, open(os.path.join(HERE, "logo.json"), "w"))
print(len(shapes), "Flächen,", sum(len(r) for s in shapes for r in s), "Punkte")
