import sys, glob
from PIL import Image
files = sorted(glob.glob(sys.argv[1] + "/*.png"))
sel = [f for f in files if any(f.split("/")[-1].startswith(p) for p in sys.argv[3].split(","))] if len(sys.argv) > 3 else files
n = len(sel); cols = min(n, 4); rows = (n + cols - 1) // cols
sheet = Image.new("RGB", (cols * 500 + 20, rows * 660 + 20), (60, 60, 60))
for i, f in enumerate(sel):
    sheet.paste(Image.open(f), (20 + (i % cols) * 500, 20 + (i // cols) * 660))
sheet.save(sys.argv[2])
