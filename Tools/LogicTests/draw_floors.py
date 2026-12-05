"""Draws floor maps from floors.json (written by `run_tests.py --dump`, straight from the game's generator).

Rooms, doors, locks and keys, the key route in order, special rooms, secrets and the hidden chamber come
from the real C++. Monster counts per room are one sample of the game's own formula (rooms roll them
when you walk in, so every visit differs).
"""
import json
import os
import random

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "Docs", "Floors")

KEY_NAMES = ["Crimson", "Azure", "Emerald", "Gold", "Violet", "Orange", "Cyan", "Ivory"]
KEY_COLOURS = [(230, 20, 20), (26, 77, 255), (26, 204, 51), (255, 204, 26), (153, 51, 230), (255, 128, 13), (26, 230, 230), (235, 230, 204)]
START, NORMAL, TREASURE, SHRINE, BOSS, HIDDEN = range(6)
SECRETS = {1: ("Cracked wall", "C"), 2: ("Hidden entrance", "H"), 3: ("Lever torch", "L"), 4: ("Rune plates", "R"),
           5: ("Mimic", "M"), 6: ("Buried cache", "B"), 7: ("Trial plinth", "T")}

BG = (24, 21, 19)
PANEL = (34, 30, 27)
INK = (232, 222, 205)
MUTED = (160, 150, 135)
FILL = {START: (70, 110, 75), NORMAL: (78, 70, 62), TREASURE: (150, 118, 40), SHRINE: (120, 130, 150), BOSS: (140, 36, 30), HIDDEN: (95, 60, 130)}


def font(size, bold=False):
    name = "DejaVuSans-Bold.ttf" if bold else "DejaVuSans.ttf"
    try:
        return ImageFont.truetype(f"/usr/share/fonts/truetype/dejavu/{name}", size)
    except OSError:
        return ImageFont.load_default()


def key_route(rooms):
    """Plays the floor: which doors open in which order, as a player collecting keys would."""
    n = len(rooms)
    children = {i: [] for i in range(n)}
    for r in rooms:
        if r["parent"] >= 0 and r["type"] != HIDDEN:
            children[r["parent"]].append(r["i"])
    opened, order, used = set(), [], set()
    while True:
        reached, held, stack = set(), set(), [0]
        while stack:
            c = stack.pop()
            if c in reached:
                continue
            reached.add(c)
            held |= {k for k in rooms[c]["keys"] if k not in used}
            stack += [ch for ch in children[c] if not rooms[ch]["locked"] or ch in opened]
        nxt = [r["i"] for r in rooms if r["locked"] and r["i"] not in opened and r["parent"] in reached and r["lock"] in held]
        if not nxt:
            return order
        # The generator saves the boss for last; open non-boss doors first, lowest key first.
        nxt.sort(key=lambda i: (rooms[i]["type"] == BOSS, rooms[i]["lock"]))
        d = nxt[0]
        opened.add(d)
        used.add(rooms[d]["lock"])
        order.append(d)


def draw_floor(floor, path):
    rooms = floor["rooms"]
    rng = random.Random(floor["seed"])
    # Plan X is world X (north on the map), plan Y is world Y (east).
    pts = [p for r in rooms for p in r["outline"]] + [p for r in rooms for p in r["behind"]]
    min_e, max_e = min(p[1] for p in pts), max(p[1] for p in pts)
    min_n, max_n = min(p[0] for p in pts), max(p[0] for p in pts)
    margin = 60
    scale = min(1250 / (max_e - min_e), 1150 / (max_n - min_n))
    map_w, map_h = (max_e - min_e) * scale, (max_n - min_n) * scale
    side_w = 470
    W = int(margin * 2 + map_w + side_w)
    H = int(max(margin * 2 + map_h + 150, 1180))
    img = Image.new("RGB", (W, H), BG)
    d = ImageDraw.Draw(img)

    def tx(p):
        return (margin + (p[1] - min_e) * scale, 150 + (max_n - p[0]) * scale)

    # Heading.
    d.text((margin, 30), f"Floor {floor['floor']}  -  {floor['theme']}", fill=(255, 220, 150), font=font(40, True))
    d.text((margin, 84), f"Boss: {floor['boss']}  ({floor['boss_health']:,.0f} health)    Gear on this floor: level {floor['item_level']}    "
           f"Monster strength x{floor['power']:.2f}", fill=MUTED, font=font(20))

    route = key_route(rooms)
    route_step = {room: k + 1 for k, room in enumerate(route)}
    key_step = {}
    for k, room in enumerate(route):
        key_step[rooms[room]["lock"]] = k + 1

    # Rooms, in their shapes, and the alcoves behind cracked walls.
    for r in rooms:
        if r["behind"] and r["secret"] == 1:
            d.polygon([tx(p) for p in r["behind"]], fill=(70, 55, 90), outline=(170, 130, 220))
    for r in rooms:
        poly = [tx(p) for p in r["outline"]]
        outline = (255, 120, 100) if r["type"] == BOSS else (170, 130, 220) if r["type"] == HIDDEN else (14, 12, 10)
        d.polygon(poly, fill=FILL[r["type"]])
        d.line(poly + [poly[0]], fill=outline, width=4 if r["type"] in (BOSS, HIDDEN) else 3)

    # Doorways, and secret walls (dashed).
    for r in rooms:
        if r["secret"] in (1, 2):
            ax, ay, bx, by = r["secret_gap"]
            a, b = tx((ax, ay)), tx((bx, by))
            for s_ in range(5):
                if s_ % 2 == 0:
                    t0, t1 = s_ / 5, (s_ + 1) / 5
                    d.line([(a[0] + (b[0] - a[0]) * t0, a[1] + (b[1] - a[1]) * t0), (a[0] + (b[0] - a[0]) * t1, a[1] + (b[1] - a[1]) * t1)],
                           fill=(200, 160, 255), width=7)
        if r["parent"] < 0 or r["type"] == HIDDEN:
            continue
        mx, my, nx, ny = r["door"]
        ux, uy = -ny, nx
        a, b = tx((mx - ux * 230, my - uy * 230)), tx((mx + ux * 230, my + uy * 230))
        colour = KEY_COLOURS[r["lock"] % 8] if r["locked"] else (215, 195, 150)
        d.line([a, b], fill=colour, width=9 if r["locked"] else 7)
        if r["locked"]:
            c = tx((mx, my))
            d.rounded_rectangle([c[0] - 15, c[1] - 15, c[0] + 15, c[1] + 15], radius=6, fill=colour, outline=(20, 18, 16), width=3)
            label = str(route_step.get(r["i"], "?"))
            tw = d.textlength(label, font=font(16, True))
            d.text((c[0] - tw / 2, c[1] - 10), label, fill=(15, 12, 10), font=font(16, True))

    # Labels at each room's roomiest spot.
    for r in rooms:
        cx, cy = tx(r["heart"])
        title = {START: "START", TREASURE: "TREASURE", SHRINE: "SHRINE", BOSS: "BOSS", HIDDEN: "HIDDEN"}.get(r["type"])
        f_small = font(13)
        lines = []
        if title:
            lines.append((title, font(14, True), INK))
        if r["type"] == NORMAL:
            depth = r["depth"]
            count = max(3, min(9, 3 + rng.randint(0, 2) + floor["floor"] // 3 + depth // 6))
            lines.append((f"{count} foes", font(14, True), INK))
            if rng.random() < 0.12 + 0.01 * floor["floor"]:
                lines.append(("champion", f_small, (255, 190, 110)))
            if rng.random() < 0.15:
                lines.append(("ambush", f_small, (255, 190, 110)))
        lines.append((f"{r['walls']} walls  d{r['depth']}", font(11), (185, 175, 160)))
        y = cy - len(lines) * 8
        for text, f, colour in lines:
            tw = d.textlength(text, font=f)
            d.text((cx - tw / 2, y), text, fill=colour, font=f)
            y += 17
        # Keys that drop here, and the secret, beside the label.
        for k, key in enumerate(r["keys"]):
            kx, ky = cx + 30 + k * 24, cy - 26
            colour = KEY_COLOURS[key % 8]
            d.ellipse([kx, ky, kx + 12, ky + 12], fill=colour, outline=(15, 12, 10), width=2)
            d.rectangle([kx + 11, ky + 4, kx + 20, ky + 8], fill=colour, outline=(15, 12, 10))
            step = key_step.get(key)
            if step:
                d.text((kx - 2, ky - 17), str(step), fill=colour, font=font(13, True))
        if r["secret"] in SECRETS:
            name, letter = SECRETS[r["secret"]]
            sx, sy = cx - 46, cy - 28
            d.ellipse([sx, sy, sx + 20, sy + 20], fill=(60, 40, 85), outline=(190, 150, 240), width=2)
            tw = d.textlength(letter, font=font(12, True))
            d.text((sx + 10 - tw / 2, sy + 3), letter, fill=(235, 220, 255), font=font(12, True))

    # Side panel: what's on this floor, the key route, and the legend.
    px = int(margin + map_w + 40)
    py = 150
    d.rounded_rectangle([px - 20, py - 20, W - 30, H - 40], radius=12, fill=PANEL)
    regular = [r for r in rooms if r["type"] != HIDDEN]
    fights = sum(1 for r in rooms if r["type"] == NORMAL)
    d.text((px, py), "This floor", fill=(255, 220, 150), font=font(22, True)); py += 34
    for line in [f"{len(regular)} rooms ({fights} fights)",
                 f"{sum(1 for r in rooms if r['locked'])} locked doors",
                 f"{sum(1 for r in rooms if r['secret'] in SECRETS)} secrets"
                 + (", 1 hidden chamber" if any(r["type"] == HIDDEN for r in rooms) else ""),
                 "Monsters: " + ", ".join(floor["monsters"])]:
        for chunk in wrap(line, 38):
            d.text((px, py), chunk, fill=INK, font=font(17)); py += 24
    py += 14
    d.text((px, py), "Key route", fill=(255, 220, 150), font=font(22, True)); py += 34
    for k, room in enumerate(route):
        lock = rooms[room]["lock"]
        key_room = next(r for r in rooms if lock in r["keys"])
        colour = KEY_COLOURS[lock % 8]
        d.rounded_rectangle([px, py + 2, px + 18, py + 20], radius=4, fill=colour)
        where = "start room" if key_room["type"] == START else f"a d{key_room['depth']} room"
        target = "the BOSS door" if rooms[room]["type"] == BOSS else f"a d{rooms[room]['depth']} door"
        d.text((px + 28, py), f"{k + 1}. {KEY_NAMES[lock % 8]} key ({where}) opens {target}", fill=INK, font=font(15)); py += 24
    py += 14
    d.text((px, py), "Legend", fill=(255, 220, 150), font=font(22, True)); py += 34
    legend = [(FILL[START], "Start"), (FILL[NORMAL], "Fight room (sampled foes)"), (FILL[TREASURE], "Treasure room"),
              (FILL[SHRINE], "Shrine"), (FILL[BOSS], "Boss chamber"), (FILL[HIDDEN], "Hidden chamber (secret wall)")]
    for colour, label in legend:
        d.rounded_rectangle([px, py + 2, px + 22, py + 22], radius=5, fill=colour)
        d.text((px + 32, py + 1), label, fill=INK, font=font(16)); py += 28
    d.text((px, py + 2), "Numbered square on a door: lock, in route order", fill=MUTED, font=font(14)); py += 22
    d.text((px, py + 2), "Coloured key in a room: drops when it's cleared", fill=MUTED, font=font(14)); py += 22
    d.text((px, py + 2), "d3 = doorways from the start", fill=MUTED, font=font(14)); py += 22
    d.text((px, py + 2), "Dashed purple: a secret wall", fill=MUTED, font=font(14)); py += 28
    d.text((px, py), "Secrets", fill=(220, 200, 255), font=font(17, True)); py += 26
    for k, (name, letter) in SECRETS.items():
        d.text((px, py), f"{letter}  {name}", fill=MUTED, font=font(14)); py += 20
    img.save(path)
    print("wrote", path)


def wrap(text, width):
    words, lines, cur = text.split(), [], ""
    for w in words:
        if len(cur) + len(w) + 1 > width:
            lines.append(cur)
            cur = w
        else:
            cur = (cur + " " + w).strip()
    if cur:
        lines.append(cur)
    return lines


def main():
    os.makedirs(OUT, exist_ok=True)
    floors = json.load(open(os.path.join(HERE, "floors.json")))
    for f in floors:
        draw_floor(f, os.path.join(OUT, f"floor_{f['floor']:02d}.png"))


if __name__ == "__main__":
    main()
