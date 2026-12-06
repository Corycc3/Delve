"""Preview of a fallen delver's remains: close up before and after searching (with the adventurer standing by, for
scale), and lying in rooms of four themes.
    ./build/delve_tests --fallen fallen.json && python3 render_fallen.py fallen.json out.png
(DELVE_SURFACES points at a folder from --surfaces, as for render_rooms.py.) Rough, like every offline preview."""
import json, math, sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render_rooms import render
from PIL import Image, ImageDraw, ImageFont

ROOMS = json.load(open(sys.argv[1]))["rooms"]
R = json.load(open(sys.argv[1] + ".remains.json"))
FONT = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 17)

def place(parts, x0, y0, yaw):
    """The remains' parts (their own space: back to the wall, facing +X) set down at (x0, y0) turned to yaw."""
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    out = []
    for (sh, x, y, z, p, yw, r, sx, sy, sz, cr, cg, cb, su) in parts:
        out.append([sh, x0 + x * c - y * s, y0 + x * s + y * c, z, p, yw + yaw, r, sx, sy, sz, cr, cg, cb, su])
    return out

def local(x0, y0, yaw, x, y, z):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    return (x0 + x * c - y * s, y0 + x * s + y * c, z)

# The adventurer (Tools/ModelBuilder/body.py), standing on the floor, for scale.
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "ModelBuilder"))
from body import build_body
ROLE = {0: (0.55, 0.56, 0.6), 1: (0.3, 0.2, 0.12), 2: (0.6, 0.5, 0.25), 4: (0.75, 0.55, 0.42), 5: (0.25, 0.32, 0.5), 6: (0.2, 0.25, 0.38),
        7: (0.35, 0.22, 0.12), 8: (0.25, 0.16, 0.1), 11: (0.1, 0.1, 0.1), 12: (0.1, 0.1, 0.1)}
SURF = {0: 3, 1: 5, 2: 3, 4: 6, 5: 4, 6: 4, 7: 5, 8: 7}   # model role -> surface
HERO = [(np.array(t, float), r) for r, t in build_body().assembled()]
FOOT = min(t[:, 2].min() for t, _ in HERO)

def hero(x0, y0, yaw):
    c, s = math.cos(math.radians(yaw)), math.sin(math.radians(yaw))
    M = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
    out = []
    for t, r in HERO:
        v = (t - [0, 0, FOOT]) @ M.T + [x0, y0, 0]
        col = ROLE.get(r, (0.4, 0.35, 0.3))
        out.append([v.tolist(), col[0], col[1], col[2], SURF.get(r, 0)])
    return out

def scene(room, spot, searched, with_hero=False):
    x0, y0, yaw = spot
    r = dict(room)
    if with_hero:
        hx, hy, _ = local(x0, y0, yaw, 75, -185, 0)
        r["tris"] = hero(hx, hy, yaw + 100)   # facing the remains
    r["parts"] = list(room["parts"]) + place(R["bones"], x0, y0, yaw) + ([] if searched else place(R["gear"], x0, y0, yaw))
    r["lights"] = list(room["lights"]) + [list(local(x0, y0, yaw, 260, 140, 260))]   # (a torch's worth of light nearby)
    return r

def clear_view(room, eye, tgt):
    """The room without whatever stands between the eye and the remains (a column, a rack), for the close-ups."""
    e, t = np.array(eye[:2]), np.array(tgt[:2]); d = t - e; L = np.linalg.norm(d); d = d / L
    keep = []
    for a in room["parts"]:
        p = np.array(a[1:3]) - e; along = p @ d; off = abs(p[0] * d[1] - p[1] * d[0])
        if 30 < along < L - 160 and off < 140 + 50 * max(a[7], a[8]): continue
        keep.append(a)
    r = dict(room); r["parts"] = keep
    return r

def label(im, text):
    ImageDraw.Draw(im).text((12, 8), text, fill=(240, 225, 190), font=FONT)
    return im

W, H = 640, 440
views = []
# Close up, before and after, in the first room.
room, spot = ROOMS[0], R["spots"][0]
x0, y0, yaw = spot
eye = local(x0, y0, yaw, 360, 60, 210); tgt = local(x0, y0, yaw, 10, -60, 60)
views.append(label(render(clear_view(scene(room, spot, False, True), eye, tgt), eye, tgt, W, H, fov=38, exposure=1.5, falloff=1400, near=120), "Close up, with the adventurer for scale (" + room["theme"] + ")"))
views.append(label(render(clear_view(scene(room, spot, True, True), eye, tgt), eye, tgt, W, H, fov=38, exposure=1.5, falloff=1400, near=120), "After searching: the kit is taken"))
# A low view from the side, then each room from a few steps away.
eye = local(x0, y0, yaw, 170, 260, 130); tgt = local(x0, y0, yaw, 10, -70, 70)
views.append(label(render(clear_view(scene(room, spot, False, True), eye, tgt), eye, tgt, W, H, fov=55, exposure=1.5, falloff=1400, near=120), "From the other side"))
from matplotlib.path import Path as MPath
for room, spot in list(zip(ROOMS, R["spots"]))[1:]:
    x0, y0, yaw = spot
    inside = MPath(np.array(room["outline"]))
    for d in (620, 540, 460, 380, 300):   # step in until the eye is inside the room (not out behind a door)
        eye = local(x0, y0, yaw, d, d * 0.42, 260)
        if inside.contains_point(eye[:2], radius=-80): break
    tgt = local(x0, y0, yaw, 0, 0, 40)
    views.append(label(render(scene(room, spot, False), eye, tgt, W, H, fov=60, exposure=1.3, falloff=1800, near=250), "In the room (" + room["theme"] + ")"))

cols = 2; rows = (len(views) + 1) // 2
sheet = Image.new('RGB', (W * cols, H * rows))
for k, im in enumerate(views):
    sheet.paste(im, ((k % cols) * W, (k // cols) * H))
sheet.save(sys.argv[2]); print('ok')
