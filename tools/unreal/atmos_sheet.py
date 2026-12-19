"""python atmos_sheet.py <out.png> <glob-or-files...>  : 2-column contact sheet of 640x360 tiles labelled with the file stem."""
import glob, os, sys
from PIL import Image, ImageDraw
out, ins = sys.argv[1], []
for a in sys.argv[2:]:
    ins += sorted(glob.glob(a)) or [a]
W, H, C = 640, 360, 2
rows = (len(ins) + C - 1) // C
sheet = Image.new("RGB", (W * C, H * rows))
d = ImageDraw.Draw(sheet)
for i, p in enumerate(ins):
    im = Image.open(p).convert("RGB").resize((W, H), Image.LANCZOS)
    x, y = (i % C) * W, (i // C) * H
    sheet.paste(im, (x, y))
    d.rectangle([x, y, x + 230, y + 14], fill=(0, 0, 0))
    d.text((x + 4, y + 2), os.path.splitext(os.path.basename(p))[0].replace("atmos_", ""), fill=(255, 255, 0))
sheet.save(out)
print(out)
