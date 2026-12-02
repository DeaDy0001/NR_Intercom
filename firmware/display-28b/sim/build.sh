#!/bin/sh
# Baut die PC-Vorschau und erzeugt die Bilder in sim/out (braucht gcc und Python mit Pillow).
set -e
cd "$(dirname "$0")"
mkdir -p out
gcc -O2 -Wall -Wextra -Wno-missing-field-initializers -Istub -I../main -I../../display-common \
    sim.c ../main/ui.c ../main/gfx.c ../main/fonts.c -lm -o out/sim
./out/sim out
python3 - <<'PY'
import glob, os
from PIL import Image
for p in sorted(glob.glob("out/*.ppm")):
    Image.open(p).save(p[:-4] + ".png")
    os.remove(p)
PY
echo "Bilder: $(ls out/*.png | wc -l) in sim/out"
