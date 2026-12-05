"""Preview of the Enchanter's Bench: the pavilion in town, the bench with a few tools, the bench whole at dusk,
and the eight tools close up.   ./build/delve_tests --bench bench.json && python3 render_bench.py bench.json out.png
(DELVE_SURFACES points at a folder from --surfaces, as for render_rooms.py.) Rough, like every offline preview."""
import json, math, sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from render_rooms import render
from PIL import Image, ImageDraw, ImageFont

D = json.load(open(sys.argv[1]))
AX, AY = D["at"]; YAW = math.radians(D["yaw"])
FONT = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 17)
GRASS = [0.18, 0.36, 0.12]
VIOLET = [0.62, 0.38, 1.0]

def local(x, y, z=0.0):
    """A point in the pavilion's own space (front +X) in the town's."""
    c, s = math.cos(YAW), math.sin(YAW)
    return (AX + x * c - y * s, AY + x * s + y * c, z)

def bench_parts(mask, whole):
    out = []
    for (tag, _, x, y, z, p, yw, r, sx, sy, sz), (sh, cr, cg, cb, su) in zip(D["bench"], D["benchlook"]):
        if (tag < 0 and whole) or (tag >= 0 and mask >> tag & 1):
            out.append([sh, x, y, z, p, yw, r, sx, sy, sz, cr, cg, cb, su])
    return out

def scene(mask, whole):
    parts = [list(a) for a in D["scenery"]] + bench_parts(mask, whole)
    S = 3000
    return {"parts": parts, "outline": [[AX - S, AY - S], [AX + S, AY - S], [AX + S, AY + S], [AX - S, AY + S]],
            "floor": GRASS, "floorStep": 200.0, "torch": VIOLET, "lights": []}

def label(im, text):
    ImageDraw.Draw(im).text((12, 8), text, fill=(240, 225, 190), font=FONT)
    return im

W, H = 640, 420
day_sun = ([0.45, -0.35, 0.82], [1.0, 0.95, 0.85], 2.2)
day_sky = [0.32, 0.36, 0.42]
views = []

# 1. From the plaza, before any tools are found: an empty pavilion.
room = scene(0, False)
eye = local(1150, 420, 330); tgt = local(-40, 0, 170)
views.append(label(render(room, eye, tgt, W, H, fov=55, exposure=1.0, sun=day_sun, sky=day_sky, bg=(0.35, 0.45, 0.6)), "From the plaza (no tools yet)"))

# 2. Close, with three tools on the bench.
room = scene(0b10010010, False)
eye = local(210, 70, 175); tgt = local(-60, 0, 100)
views.append(label(render(room, eye, tgt, W, H, fov=50, exposure=1.0, sun=day_sun, sky=day_sky, bg=(0.35, 0.45, 0.6), near=150), "Three of the eight tools found"))

# 3. Whole, at dusk: every tool home, the rune ring, the lamp and the crystal lit.
room = scene(255, True)
room["lights"] = [list(local(-60, 0, 240))]
dusk_sun = ([-0.6, 0.3, 0.2], [1.0, 0.55, 0.3], 0.9)
eye = local(520, -260, 260); tgt = local(-50, 0, 130)
views.append(label(render(room, eye, tgt, W, H, fov=55, exposure=1.3, falloff=1200, near=500, sun=dusk_sun, sky=[0.1, 0.1, 0.16], bg=(0.12, 0.1, 0.16)), "All eight home, at dusk: the bench wakes"))

# 4. The bench top, whole.
eye = local(170, -40, 190); tgt = local(-60, 0, 98)
views.append(label(render(room, eye, tgt, W, H, fov=48, exposure=1.3, falloff=900, near=400, sun=dusk_sun, sky=[0.12, 0.12, 0.18], bg=(0.12, 0.1, 0.16)), "The bench top, whole"))

# 5. The tools close up.
C = 320
tools = []
for p in D["pieces"]:
    parts = [list(a) for a in p["parts"]]
    zs = [a[3] for a in parts]; zc = (min(zs) + max(zs)) / 2
    room = {"parts": parts, "outline": [[-40, -40], [40, -40], [40, 40], [-40, 40]], "floor": [0.18, 0.11, 0.06], "floorStep": 10.0,
            "torch": [1.0, 0.9, 0.8], "lights": [[30, -25, 45]]}
    im = render(room, (30, -22, 24), (0, 0, zc), C, C, fov=40, exposure=1.6, falloff=200, near=60, sky=[0.2, 0.2, 0.22], bg=(0.05, 0.05, 0.06))
    tools.append(label(im, "The " + p["name"]))

sheet = Image.new("RGB", (W * 2, H * 2 + C * 2), (8, 8, 9))
for k, im in enumerate(views):
    sheet.paste(im, ((k % 2) * W, (k // 2) * H))
for k, im in enumerate(tools):
    sheet.paste(im, ((k % 4) * C, H * 2 + (k // 4) * C))
sheet.save(sys.argv[2])
print("ok")
