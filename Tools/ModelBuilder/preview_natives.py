"""Preview sheets for the native monsters in each of their states (shell on and off, standing and buried,
ward down and up).   python3 preview_natives.py   writes Docs/Models/natives.png and natives_side.png."""
import sys, os, copy
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from meshkit import *
from enemies import slagback, rime_lurker, prism_warden, PREVIEW_COLOURS
import render

def without(m, slot, name):
    c = Model(name, m.ref_radius, m.ref_half_height, category="enemy")
    c.pieces = [p for p in m.pieces if p.slot != slot]
    return c

def renamed(m, name):
    c = Model(name, m.ref_radius, m.ref_half_height, category="enemy"); c.pieces = list(m.pieces); return c

def sunk(m, name, dz):
    c = Model(name, m.ref_radius, m.ref_half_height, category="enemy")
    for p in m.pieces:
        q = copy.copy(p); q.pivot = (p.pivot[0], p.pivot[1], p.pivot[2] - dz)
        # keep only what pokes above the floor (z > -ref_half_height)
        q.sections = {r: [t for t in ts if max(v[2] + q.pivot[2] for v in t) > -m.ref_half_height] for r, ts in p.sections.items() if r == ACCENT and p.slot == 'Body'}
        c.pieces.append(q)
    return c

s, r, w = slagback(), rime_lurker(), prism_warden()
# Buried as deep as the game sinks it (DelveNatives::AmbushSink of its height).
models = [renamed(s, "Slagback"), without(s, "Shell", "Slagback - shell broken"), renamed(r, "Rime Lurker"),
          sunk(r, "Rime Lurker - buried", r.ref_half_height * 2 * 0.75), without(w, "Ward", "Prism Warden"), renamed(w, "Prism Warden - ward up")]
pal = {}
for m in models:
    key = m.name.split(" -")[0].replace(" ", "")
    pal[m.name] = PREVIEW_COLOURS[key]
views = {m.name: (14, -38) for m in models}
views["Rime Lurker - buried"] = (30, -38)
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "Docs", "Models", "natives.png")
render.raster_sheet(models, out, "Delve - native monsters: Ember Forge, Frost Hollows, Crystal Grotto",
                    palettes=pal, views=views, height=420, per_row=6)
side = [renamed(s, "Slagback (side)"), renamed(r, "Rime Lurker (side)"), without(w, "Ward", "Prism Warden (side)")]
pal2 = {m.name: PREVIEW_COLOURS[m.name.split(" (")[0].replace(" ", "")] for m in side}
render.raster_sheet(side, out.replace(".png", "_side.png"), "Side views", palettes=pal2, views={m.name: (5, -90) for m in side}, height=420, per_row=3)
