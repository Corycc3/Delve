"""Draws the eight key designs (keys.json, from `run_tests.py --dump`) into Docs/Keys/keys.png."""
import json
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "Docs", "Keys")
COLOURS = [(230, 20, 20), (26, 77, 255), (26, 204, 51), (255, 204, 26), (153, 51, 230), (255, 128, 13), (26, 230, 230), (235, 230, 204)]


def font(size, bold=False):
    try:
        return ImageFont.truetype(f"/usr/share/fonts/truetype/dejavu/DejaVuSans{'-Bold' if bold else ''}.ttf", size)
    except OSError:
        return ImageFont.load_default()


def main():
    keys = json.load(open(os.path.join(HERE, "keys.json")))
    os.makedirs(OUT, exist_ok=True)
    cell_w, cell_h, scale = 700, 330, 15
    W, H = cell_w * 2 + 80, cell_h * 4 + 150
    img = Image.new("RGB", (W, H), (22, 19, 17))
    d = ImageDraw.Draw(img)
    d.text((40, 30), "The eight floor keys", fill=(255, 220, 150), font=font(34, True))
    d.text((40, 76), "Each key has its own bow and its own wards; its gate wears the same design, and the map shows it.", fill=(170, 160, 145), font=font(16))
    for k, key in enumerate(keys):
        ox, oy = 40 + (k % 2) * cell_w, 130 + (k // 2) * cell_h
        d.rounded_rectangle([ox, oy, ox + cell_w - 20, oy + cell_h - 20], radius=14, fill=(34, 30, 27))
        cx, cy = ox + (cell_w - 20) / 2, oy + 150
        iron = tuple(int(c * 0.55 + 70) for c in COLOURS[k])   # tinted dark iron, as in the game
        for piece in key["pieces"]:
            d.polygon([(cx + x * scale, cy - y * scale) for x, y in piece], fill=iron)
        # Small versions, as the HUD draws them.
        for size, sx in ((1.2, ox + 30), (0.6, ox + 120)):
            for piece in key["pieces"]:
                d.polygon([(sx + 25 * size + x * size, oy + 270 + -y * size) for x, y in piece], fill=COLOURS[k])
        d.text((ox + 220, oy + 255), f"{key['colour']} {key['name']} key", fill=(235, 225, 205), font=font(20, True))
    img.save(os.path.join(OUT, "keys.png"))
    print("wrote", os.path.join(OUT, "keys.png"))


if __name__ == "__main__":
    main()
