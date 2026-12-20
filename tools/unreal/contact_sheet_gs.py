"""Crop and tile the LDS_gs_* shots into sheets in %TEMP%: python contact_sheet_gs.py [glob-prefix]"""
import glob, os, sys
from PIL import Image, ImageDraw
pre = sys.argv[1] if len(sys.argv) > 1 else "LDS_gs_"
fs = sorted(glob.glob(f"Saved/Screenshots/WindowsEditor/{pre}*.png"), key=os.path.getmtime)
W, H, cols = 480, 270, 4
for part in range(0, len(fs), 12):
    sub = fs[part:part + 12]
    sheet = Image.new("RGB", (cols * W, ((len(sub) + cols - 1) // cols) * H))
    for i, f in enumerate(sub):
        im = Image.open(f).convert("RGB")
        w, h = im.size
        im = im.crop((w // 4, h // 8, w * 3 // 4, h * 7 // 8)).resize((W, H))
        ImageDraw.Draw(im).text((6, 6), os.path.basename(f)[len(pre):-4], fill=(255, 255, 0))
        sheet.paste(im, ((i % cols) * W, (i // cols) * H))
    sheet.save(os.path.join(os.environ["TEMP"], f"{pre}sheet{part // 12}.png"))
