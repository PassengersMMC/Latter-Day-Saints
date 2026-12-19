"""Montage PNGs into one image (3 columns): python contact_sheet.py out.png in1.png in2.png ..."""
import sys
from PIL import Image, ImageDraw
out, ins = sys.argv[1], sys.argv[2:]
W, H, C = 640, 360, 2
rows = (len(ins) + C - 1) // C
sheet = Image.new("RGB", (W * C, H * rows))
d = ImageDraw.Draw(sheet)
for i, p in enumerate(ins):
    im = Image.open(p).convert("RGB").resize((W, H))
    sheet.paste(im, ((i % C) * W, (i // C) * H))
    d.text(((i % C) * W + 6, (i // C) * H + 6), p.split("LDS_tune_")[-1], fill=(255, 255, 0))
sheet.save(out)
