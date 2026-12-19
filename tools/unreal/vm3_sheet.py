"""vm3_sheet.py <out.png> <cols> <crop x0,y0,x1,y1 or 'full'> img1 img2 ... : tile screenshots into one sheet."""
import sys
from PIL import Image
out, cols, crop = sys.argv[1], int(sys.argv[2]), sys.argv[3]
imgs = []
for p in sys.argv[4:]:
    im = Image.open(p).convert("RGB")
    if crop != "full":
        x0, y0, x1, y1 = map(int, crop.split(","))
        im = im.crop((x0, y0, x1, y1))
    imgs.append(im)
w, h = imgs[0].size
rows = (len(imgs) + cols - 1) // cols
sheet = Image.new("RGB", (w * cols, h * rows))
for i, im in enumerate(imgs):
    sheet.paste(im, ((i % cols) * w, (i // cols) * h))
sheet.save(out)
