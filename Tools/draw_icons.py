"""Sheets of the painted item icons, from LogicTests/icons.json + icons.json.bin (run_tests.py --dump):
exactly the pixels the HUD paints. Docs/Icons/icons.png (each large in steel, then in the pack at cell
size in other tiers) and Docs/Icons/cells.png (a pack row and worn-gear boxes)."""
import json, os
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__))
idx = json.load(open(os.path.join(HERE, "LogicTests", "icons.json")))
raw = open(os.path.join(HERE, "LogicTests", "icons.json.bin"), "rb").read()
def font(n): return ImageFont.truetype("DejaVuSans.ttf", n)
def image(entry):
    n = entry["size"]; b = raw[entry["offset"]: entry["offset"] + n * n * 4]
    im = Image.frombytes("RGBA", (n, n), b, "raw", "BGRA"); return im
def find(icon, tier, size): return next(e for e in icon["images"] if e["tier"] == tier and e["size"] == size)
cols_n, big = 7, 160
rowh = big + 30 + 44 + 24
W = cols_n * (big + 22) + 20; H = ((len(idx) + cols_n - 1) // cols_n) * rowh + 20
img = Image.new("RGBA", (W, H), (15, 13, 10, 255)); d = ImageDraw.Draw(img)
for i, icon in enumerate(idx):
    cx = 20 + (i % cols_n) * (big + 22); cy = 20 + (i // cols_n) * rowh
    d.rectangle([cx - 2, cy - 2, cx + big + 1, cy + big + 1], fill=(23, 18, 13), outline=(64, 51, 38), width=2)
    img.alpha_composite(image(find(icon, 4, 160)), (cx, cy))
    d.text((cx, cy + big + 6), icon["name"], fill=(230, 224, 200), font=font(14))
    for k, tier in enumerate([0, 3, 6, 7]):
        px = cx + k * 40; py = cy + big + 28
        d.rectangle([px, py, px + 39, py + 39], fill=(23, 18, 13), outline=(64, 51, 38))
        img.alpha_composite(image(find(icon, tier, 40)), (px, py))
out = os.path.join(HERE, "..", "Docs", "Icons"); os.makedirs(out, exist_ok=True)
img.convert("RGB").save(os.path.join(out, "icons.png")); print("wrote", os.path.join(out, "icons.png"))

by = {i["name"]: i for i in idx}
def cell(img, d, x, y, w, h, name=None, tier=4, rating=1, haul=False, sel=False, empty=""):
    b = 3 if sel else 2
    d.rectangle([x - b, y - b, x + w + b - 1, y + h + b - 1], fill=(255, 217, 89) if sel else (64, 51, 38))
    d.rectangle([x, y, x + w - 1, y + h - 1], fill=(23, 18, 13))
    if name is None:
        size = 11; f = font(size); tw = d.textlength(empty, font=f)
        while tw > w - 8 and size > 6: size -= 1; f = font(size); tw = d.textlength(empty, font=f)
        d.text((x + (w - tw) / 2, y + h / 2 - size / 2 - 1), empty, fill=(89, 82, 71), font=f); return
    icon = by[name]; e = next(e for e in icon["images"] if e["tier"] == tier)
    d.rectangle([x + 4, y + 4, x + w - 5, y + 8], fill=tuple(int(c * 255) for c in e["rgb"]))
    f = font(10); rw = d.textlength(str(rating), font=f); bottom = y + h - 13
    isz = int(min(w - 8, bottom - (y + 11)))
    sizes = sorted(x["size"] for x in icon["images"] if x["tier"] == tier and x["size"] != 160)
    best = min(sizes, key=lambda z: abs(z - isz))
    im = image(find(icon, tier, best))
    im = im.resize((isz, isz), Image.LANCZOS)
    img.alpha_composite(im, (int(x + (w - isz) / 2), int(y + 11)))
    d.text((x + w - rw - 4, bottom), str(rating), fill=(217, 217, 217), font=f)
    room = w - rw - 12; size = 10; fs = f; tw = d.textlength(icon["short"], font=fs)
    while tw > room and size > 5: size -= 1; fs = font(size); tw = d.textlength(icon["short"], font=fs)
    d.text((x + 4, bottom + (10 - size)), icon["short"], fill=(230, 230, 230), font=fs)
    if haul: d.rectangle([x + w - 11, y + 11, x + w - 6, y + 16], fill=(255, 191, 51))
img2 = Image.new("RGBA", (640, 300), (15, 13, 10, 255)); d2 = ImageDraw.Draw(img2)
d2.text((20, 12), "Pack (62 px cells)", fill=(255, 217, 102), font=font(14))
row = [("Battle Axe", 3, 7, False), ("Mace", 0, 1, True), ("Necklace", 4, 2, False), ("Short Sword", 4, 9, False),
       ("Two-Handed Warhammer", 3, 4, True), ("Large Shield", 3, 3, False), ("Trident", 6, 6, False), ("Ring", 4, 1, False)]
for k, (n, t, r, h) in enumerate(row):
    cell(img2, d2, 20 + k * 68, 40, 62, 62, n, t, r, h, sel=(k == 4))
d2.text((20, 130), "Worn gear (96 x 72 cells)", fill=(255, 217, 102), font=font(14))
doll = [("Helmet", 4, 3), ("Longsword", 4, 4), ("Plate Armour", 7, 7), ("Gloves", 0, 3)]
for k, (n, t, r) in enumerate(doll):
    cell(img2, d2, 20 + k * 110, 160, 96, 72, n, t, r)
cell(img2, d2, 20 + 4 * 110, 160, 96, 72, empty="(2-handed)")
img2.convert("RGB").save(os.path.join(out, "cells.png")); print("wrote", os.path.join(out, "cells.png"))

# ---- Armour: each piece large in steel and in leather (the Leather tier has its own designs) ----
armour = [i for i in idx if any(e["tier"] == 0 and e["size"] == 160 for e in i["images"])]
img3 = Image.new("RGBA", (len(armour) * 182 + 20, 2 * 190 + 40), (15, 13, 10, 255)); d3 = ImageDraw.Draw(img3)
for i, icon in enumerate(armour):
    x = 20 + i * 182
    for row, tier in enumerate([4, 0]):
        y = 20 + row * 200
        d3.rectangle([x - 2, y - 2, x + 161, y + 161], fill=(23, 18, 13), outline=(64, 51, 38), width=2)
        img3.alpha_composite(image(find(icon, tier, 160)), (x, y))
        d3.text((x, y + 166), ("Steel " if tier == 4 else "Leather ") + icon["name"], fill=(230, 224, 200), font=font(13))
img3.convert("RGB").save(os.path.join(out, "armour.png")); print("wrote", os.path.join(out, "armour.png"))
