"""Draws a floor from above as the game builds it (rooms.json, from `run_tests.py --dump`).

Everything here comes from the rooms' own C++ running in the test build: the wall pieces each room put
up (each room builds its half of a shared wall), the lintels over doorways, secret walls and alcoves,
torches and fill lights, and the pillars and props its layout placed.
"""
import json
import math
import os

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "Docs", "Floors")
START, NORMAL, TREASURE, SHRINE, BOSS, HIDDEN = range(6)
FLOOR = {START: (64, 92, 70), NORMAL: (70, 63, 56), TREASURE: (110, 90, 40), SHRINE: (95, 100, 115), BOSS: (100, 40, 34), HIDDEN: (80, 56, 105)}
KEY_COLOURS = [(230, 20, 20), (26, 77, 255), (26, 204, 51), (255, 204, 26), (153, 51, 230), (255, 128, 13), (26, 230, 230), (235, 230, 204)]


def font(size, bold=False):
    try:
        return ImageFont.truetype(f"/usr/share/fonts/truetype/dejavu/DejaVuSans{'-Bold' if bold else ''}.ttf", size)
    except OSError:
        return ImageFont.load_default()


def draw(rooms, path, title, focus=None, size=1500):
    pts = [p for r in rooms for p in r["outline"]]
    if focus:
        pts = [p for i in focus for p in rooms[i]["outline"]]
    min_e, max_e = min(p[1] for p in pts) - 300, max(p[1] for p in pts) + 300
    min_n, max_n = min(p[0] for p in pts) - 300, max(p[0] for p in pts) + 300
    scale = (size - 120) / max(max_e - min_e, max_n - min_n)
    W, H = int((max_e - min_e) * scale) + 120, int((max_n - min_n) * scale) + 190
    img = Image.new("RGB", (W, H), (16, 14, 13))
    d = ImageDraw.Draw(img, "RGBA")

    def tx(x, y):
        return (60 + (y - min_e) * scale, 130 + (max_n - x) * scale)

    def rect(cx, cy, yaw, sx, sy):
        u = (math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
        v = (-u[1], u[0])
        return [tx(cx + u[0] * a * sx / 2 + v[0] * b * sy / 2, cy + u[1] * a * sx / 2 + v[1] * b * sy / 2) for a, b in ((1, 1), (-1, 1), (-1, -1), (1, -1))]

    for r in rooms:
        d.polygon([tx(*p) for p in r["outline"]], fill=FLOOR[r["type"]])
    def slabs(r):
        for x, y, z, yaw, sx, sy, sz, collide, cr, cg, cb in r["slabs"]:
            yield x, y, z, yaw, sx, sy, sz, collide, (cr, cg, cb)

    # Floor-level things first (alcove floors, flagstones), then walls, then the dressing on top.
    for r in rooms:
        base = FLOOR[r["type"]]
        for k, (x, y, z, yaw, sx, sy, sz, collide, col) in enumerate(slabs(r)):
            if z < 0:
                d.polygon(rect(x, y, yaw, sx, sy), fill=col)
            elif sz < 2:   # flagstones: a shade lighter or darker than the floor
                tone = 1.12 if k % 2 else 0.88
                d.polygon(rect(x, y, yaw, sx, sy), fill=tuple(min(255, int(c * tone)) for c in base), outline=tuple(int(c * 0.8) for c in base))
    for r in rooms:
        for x, y, z, yaw, sx, sy, sz, collide, col in slabs(r):
            if collide and sz >= 300 and abs(sx - 76) > 1:
                d.polygon(rect(x, y, yaw, sx, sy), fill=(196, 188, 172))
            elif collide and sz < 300 and z > 300:      # a lintel over a doorway: you walk under it
                d.polygon(rect(x, y, yaw, sx, sy), fill=(150, 140, 125, 140), outline=(120, 110, 100))
            elif not collide and abs(sz - 520) < 1 and abs(sy - 60) < 1:   # an illusory wall
                d.polygon(rect(x, y, yaw, sx, sy), fill=(150, 110, 210))
    for r in rooms:
        for x, y, z, yaw, sx, sy, sz, collide, col in slabs(r):
            if z > 470 or z < 0 or sz < 2:
                continue   # cornices (under the ceiling) and floor-level things are drawn already
            if abs(sz - 28) < 1:                                # plinth along the foot of the walls
                d.polygon(rect(x, y, yaw, sx, sy), fill=(110, 100, 90))
            elif abs(sx - 76) < 1 or abs(sx - 44) < 1 and abs(sy - 44) < 1:   # corner pillars and half-columns
                d.polygon(rect(x, y, yaw, sx, sy), fill=(225, 215, 195), outline=(60, 55, 50))
            elif abs(sx - 44) < 1 and abs(sz - 360) < 1:        # door jambs
                d.polygon(rect(x, y, yaw, sx, sy), fill=(235, 225, 205))
            elif abs(sy - 4) < 1:                               # banners
                d.polygon(rect(x, y, yaw, sx, 24), fill=col)
            elif sz < 50 and not collide:                       # rubble
                d.polygon(rect(x, y, yaw, sx, sy), fill=(120, 112, 104))
    for r in rooms:
        for poly in r["props"]:
            d.polygon([tx(*p) for p in poly], fill=(135, 130, 122), outline=(40, 36, 32))
        for x, y in r["spots"]:
            c = tx(x, y)
            d.rectangle([c[0] - 3, c[1] - 3, c[0] + 3, c[1] + 3], fill=(230, 180, 60))
        for x, y, z, torch in r["lights"]:
            c = tx(x, y)
            if torch:
                d.ellipse([c[0] - 4, c[1] - 4, c[0] + 4, c[1] + 4], fill=(255, 140, 40))
            else:
                rr = 14
                d.ellipse([c[0] - rr, c[1] - rr, c[0] + rr, c[1] + rr], outline=(255, 230, 120), width=2)
    for r in rooms:
        if r["parent"] < 0 or r["type"] == HIDDEN:
            continue
        mx, my, nx, ny = r["door"]
        ux, uy = -ny, nx
        col = KEY_COLOURS[r["lock"] % 8] if r["locked"] else (90, 60, 35)
        d.line([tx(mx - ux * 210, my - uy * 210), tx(mx + ux * 210, my + uy * 210)], fill=col, width=max(2, int(60 * scale)))
    # Title over a band of its own (rooms can run under it in a close-up).
    d.rectangle([0, 0, W, 118], fill=(16, 14, 13))
    d.text((60, 26), title, fill=(255, 220, 150), font=font(32, True))
    d.text((60, 72), "Each room builds its own half of a shared wall. Orange dots: torches. Yellow rings: fill lights.", fill=(170, 160, 145), font=font(15))
    d.text((60, 92), "Grey: pillars and props. Gold: chests, pots, secrets. Bars: gates (key colour if locked).", fill=(170, 160, 145), font=font(15))
    # Scale bar.
    bx, by = 60, H - 40
    d.line([(bx, by), (bx + 1000 * scale, by)], fill=(230, 220, 200), width=3)
    d.text((bx, by + 6), "10 m", fill=(230, 220, 200), font=font(13))
    img.save(path)
    print("wrote", path)


def main():
    data = json.load(open(os.path.join(HERE, "rooms.json")))
    rooms = data["rooms"]
    os.makedirs(OUT, exist_ok=True)
    draw(rooms, os.path.join(OUT, "floor_08_built.png"), "Floor 8 as the rooms build it")
    boss = next(i for i, r in enumerate(rooms) if r["type"] == BOSS)
    near = {boss, rooms[boss]["parent"]}
    near |= {i for i, r in enumerate(rooms) if r["parent"] in near or i == rooms[rooms[boss]["parent"]]["parent"]}
    draw(rooms, os.path.join(OUT, "floor_08_built_closeup.png"), "Close-up: the way to the boss", focus=sorted(near), size=1300)


if __name__ == "__main__":
    main()
