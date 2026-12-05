"""Preview of a fallen delver's remains: close up before and after searching, and lying in rooms of four themes.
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

def scene(room, spot, searched):
    x0, y0, yaw = spot
    r = dict(room)
    r["parts"] = list(room["parts"]) + place(R["bones"], x0, y0, yaw) + ([] if searched else place(R["gear"], x0, y0, yaw))
    r["lights"] = list(room["lights"]) + [list(local(x0, y0, yaw, 260, 140, 260))]   # (a torch's worth of light nearby)
    return r

def label(im, text):
    ImageDraw.Draw(im).text((12, 8), text, fill=(240, 225, 190), font=FONT)
    return im

W, H = 640, 440
views = []
# Close up, before and after, in the first room.
room, spot = ROOMS[0], R["spots"][0]
x0, y0, yaw = spot
eye = local(x0, y0, yaw, 300, 140, 190); tgt = local(x0, y0, yaw, -5, 0, 28)
views.append(label(render(scene(room, spot, False), eye, tgt, W, H, fov=38, exposure=1.5, falloff=1400, near=120), "Close up (" + room["theme"] + ")"))
views.append(label(render(scene(room, spot, True), eye, tgt, W, H, fov=38, exposure=1.5, falloff=1400, near=120), "After searching: the kit is taken"))
# A low view from the side, then each room from a few steps away.
eye = local(x0, y0, yaw, 120, -170, 90); tgt = local(x0, y0, yaw, 0, 10, 30)
views.append(label(render(scene(room, spot, False), eye, tgt, W, H, fov=55, exposure=1.5, falloff=1400, near=120), "From the side"))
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
