"""Preview of choose-your-stairs: boss rooms with their two stairways (each in the next floor's stone, under an
arch with its banner and a lantern in the colour of the boss below), seen from the hoard, with the names and
omens the HUD floats over them, and one stairway close up.
   ./build/delve_tests --stairs stairs.json && python3 render_stairs.py stairs.json out.png
Rough, like every offline preview: one light colour per view, no shadows."""
import json, math, sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render_rooms import render
from PIL import Image, ImageDraw, ImageFont

D = json.load(open(sys.argv[1]))["scenes"]
FONT = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 16)
SMALL = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 13)

def place(st, x, y, z=0.0):
    c, s = math.cos(math.radians(st["yaw"])), math.sin(math.radians(st["yaw"]))
    return (st["at"][0] + x * c - y * s, st["at"][1] + x * s + y * c, z)

def scene(sc):
    room = dict(sc["room"])
    # The floor exactly as built, holes and all, split small (the renderer can't draw big triangles that pass
    # behind the camera).
    small = []
    def split(t):
        (ax, ay, bx, by, cx, cy) = t
        e = [math.hypot(bx - ax, by - ay), math.hypot(cx - bx, cy - by), math.hypot(ax - cx, ay - cy)]
        if max(e) < 120: small.append(t); return
        k = e.index(max(e))
        if k == 0: mx, my = (ax + bx) / 2, (ay + by) / 2; split((ax, ay, mx, my, cx, cy)); split((mx, my, bx, by, cx, cy))
        elif k == 1: mx, my = (bx + cx) / 2, (by + cy) / 2; split((ax, ay, bx, by, mx, my)); split((ax, ay, mx, my, cx, cy))
        else: mx, my = (cx + ax) / 2, (cy + ay) / 2; split((ax, ay, bx, by, mx, my)); split((mx, my, bx, by, cx, cy))
    for t in sc["floorTris"]: split(tuple(t))
    room["floorTris"] = small
    parts = [list(p) for p in room["parts"]]
    lights = [list(l) for l in room["lights"]]
    for st in sc["stairs"]:
        for (sh, x, y, z, p, yw, r, sx, sy, sz, cr, cg, cb, su) in st["parts"]:
            X, Y, Z = place(st, x, y, z)
            parts.append([sh, X, Y, Z, p, yw + st["yaw"], r, sx, sy, sz, cr, cg, cb, su])
        for (x, y, z) in st["lights"]:
            lights.append(list(place(st, x, y, z)))
    # The hoard in the middle, for scale.
    for k in range(18):
        a = k * 2.4
        parts.append([1, math.cos(a) * (20 + k * 4), math.sin(a) * (20 + k * 4), 6 + (18 - k) * 1.5, 0, 0, 0, 0.3, 0.3, 0.06, 1.0, 0.75, 0.2, 3])
    room["parts"] = parts
    room["lights"] = lights
    return room

def project(eye, tgt, fov, W, H, p):
    e, t, p = np.array(eye, float), np.array(tgt, float), np.array(p, float)
    f = t - e; f /= np.linalg.norm(f)
    r = np.cross([0, 0, 1.0], f); r /= np.linalg.norm(r)   # (left-handed, as Unreal and render_rooms)
    u = np.cross(f, r)
    d = p - e
    z = d @ f
    if z <= 1: return None
    k = (W / 2) / math.tan(math.radians(fov) / 2)
    return (W / 2 + (d @ r) / z * k, H / 2 - (d @ u) / z * k)

def labels(im, sc, eye, tgt, fov):
    dr = ImageDraw.Draw(im)
    W, H = im.size
    for st in sc["stairs"]:
        q = project(eye, tgt, fov, W, H, place(st, 0, 0, 430))
        if not q: continue
        omen = tuple(int(255 * (0.55 * c + 0.45 * w)) for c, w in zip(st["omenColor"], (1, 0.92, 0.75)))
        for txt, font, col, dy in ((st["name"], FONT, (255, 235, 190), 0), (st["omen"][0], SMALL, omen, 21), (st["omen"][1], SMALL, omen, 37)):
            w = dr.textlength(txt, font=font)
            dr.text((q[0] - w / 2 + 1, q[1] + dy + 1), txt, fill=(0, 0, 0), font=font)
            dr.text((q[0] - w / 2, q[1] + dy), txt, fill=col, font=font)

W, H = 760, 480
views = []
for sc in D:
    room = scene(sc)
    mid = np.mean([st["at"] for st in sc["stairs"]], axis=0)
    back = -mid / max(1.0, np.linalg.norm(mid))
    eye = (back[0] * 300, back[1] * 300, 330.0)
    tgt = (mid[0], mid[1], 150.0)
    im = render(room, eye, tgt, W, H, fov=62, exposure=1.5, falloff=2200, near=450)
    labels(im, sc, eye, tgt, 62)
    cap = "%s boss room: %s / %s" % (sc["room"]["theme"], sc["stairs"][0]["boss"], sc["stairs"][1]["boss"])
    ImageDraw.Draw(im).text((10, H - 24), cap, fill=(170, 160, 140), font=SMALL)
    views.append(im)

# Close up on the first scene's left stairway.
sc = D[0]; st = sc["stairs"][0]; room = scene(sc)
eye = place(st, 420, 60, 260); tgt = place(st, -250, 0, -250)
im = render(room, eye, tgt, W, H, fov=55, exposure=1.6, falloff=1400, near=300)
ImageDraw.Draw(im).text((10, 8), "Close up: " + st["name"] + " (lantern in the boss's colour)", fill=(240, 225, 190), font=FONT)
views.append(im)

sheet = Image.new("RGB", (W * 2, H * 2), (8, 8, 9))
for k, im in enumerate(views):
    sheet.paste(im, ((k % 2) * W, (k // 2) * H))
sheet.save(sys.argv[2])
print("ok")
