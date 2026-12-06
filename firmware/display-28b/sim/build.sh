#!/bin/sh
# Baut die PC-Vorschau und erzeugt die Bilder in sim/out (braucht gcc und Python mit Pillow).
set -e
cd "$(dirname "$0")"
mkdir -p out
gcc -O2 -Wall -Wextra -Wno-missing-field-initializers -Istub -I../main -I../../display-common \
    sim.c ../main/ui.c ../main/gfx.c ../main/fonts.c ../main/intro.c ../main/logo_data.c -lm -o out/sim
./out/sim out
python3 - <<'PY'
import glob, os
from PIL import Image
for p in sorted(glob.glob("out/*.ppm")):
    Image.open(p).save(p[:-4] + ".png")
    os.remove(p)
PY
echo "Bilder: $(ls out/*.png | wc -l) in sim/out"
# Startanimation als Video (braucht ffmpeg): sim/out/startanimation.mp4 und .gif
if command -v ffmpeg >/dev/null 2>&1; then
    rm -rf out/intro && mkdir -p out/intro
    ./out/sim out/intro intro
    ffmpeg -loglevel error -y -framerate 30 -i out/intro/f%03d.ppm -c:v libx264 -pix_fmt yuv420p -crf 16 out/startanimation.mp4
    ffmpeg -loglevel error -y -framerate 30 -i out/intro/f%03d.ppm \
        -vf "fps=30,scale=360:-1:flags=lanczos,split[a][b];[a]palettegen=max_colors=200[p];[b][p]paletteuse=dither=sierra2_4a" \
        out/startanimation.gif
    echo "Startanimation: sim/out/startanimation.mp4 (+ .gif)"
fi
