"""Zeichnet einen Schnappschuss von tests/sim_test.c (build-test/snap_*.txt) als PNG."""
import sys
from PIL import Image, ImageDraw
COLS = [(0x36,0xD6,0xFF),(0x3C,0x7B,0xFF),(0x9B,0x5C,0xFF),(0xFF,0x5C,0xD1),(0xFF,0x3B,0x3B),(0xFF,0x8A,0x1F),
        (0xFF,0xD2,0x1F),(0x7C,0xFF,0x4F),(0xF0,0xF0,0xFF),(0xFF,0xC6,0x40),(0xFF,0xFF,0xFF)]
def render(src, dst):
    im = Image.new("RGB", (1920, 1080), (10, 10, 30)); d = ImageDraw.Draw(im)
    for line in open(src):
        p = line.split()
        if p[0] == "B":
            lt, rt, lb, rb, rim, fl, dg, ax = map(float, p[1:])
            d.line([(lt, rim), (lb, fl), (rb, fl), (rt, rim)], fill=(80, 220, 255), width=6)
            d.line([(lt, dg), (rt, dg)], fill=(255, 60, 60), width=2)
        elif p[0] == "P":
            x, y, r = map(float, p[1:]); d.ellipse([x-r, y-r, x+r, y+r], fill=(120, 120, 140))
        else:
            lv = int(p[0]); x, y, r = map(float, p[1:])
            d.ellipse([x-r, y-r, x+r, y+r], fill=COLS[lv], outline=(0, 0, 0), width=3)
            d.text((x-4, y-6), str(lv), fill=(0, 0, 0))
    im.resize((960, 540)).save(dst)
render(sys.argv[1], sys.argv[2])
