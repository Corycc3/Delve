"""Preview sheets for the five deep-theme native monsters (Engine Halls, The Gloam, Petrified Court,
Heartstone Deep, Unmade Deep), with the Gloam Stalker also shown as it looks out of the light (head only).
   python3 preview_deep_natives.py   writes Docs/Models/deep_natives.png and deep_natives_side.png."""
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from meshkit import *
from enemies import arc_sentry, gloam_stalker, stonewatch, vein_leech, echo, PREVIEW_COLOURS
import render


def renamed(m, name, keep=None):
    c = Model(name, m.ref_radius, m.ref_half_height, category="enemy")
    c.pieces = [p for p in m.pieces if keep is None or p.slot in keep]
    return c


a, g, s, v, e = arc_sentry(), gloam_stalker(), stonewatch(), vein_leech(), echo()
# Out of the light the game hides every mesh except the one on the Head pivot.
models = [renamed(a, "Arc Sentry"), renamed(g, "Gloam Stalker"), renamed(g, "Gloam Stalker - in the dark", keep=("Head",)),
          renamed(s, "Stonewatch"), renamed(v, "Vein Leech"), renamed(e, "Echo")]
pal = {m.name: PREVIEW_COLOURS[m.name.split(" -")[0].replace(" ", "")] for m in models}
views = {m.name: (14, -38) for m in models}
out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "..", "Docs", "Models", "deep_natives.png")
render.raster_sheet(models, out, "Delve - deep native monsters: Engine Halls, The Gloam, Petrified Court, Heartstone Deep, Unmade Deep",
                    palettes=pal, views=views, height=420, per_row=6)
side = [renamed(m, n + " (side)") for m, n in ((a, "Arc Sentry"), (g, "Gloam Stalker"), (s, "Stonewatch"), (v, "Vein Leech"), (e, "Echo"))]
pal2 = {m.name: PREVIEW_COLOURS[m.name.split(" (")[0].replace(" ", "")] for m in side}
render.raster_sheet(side, out.replace(".png", "_side.png"), "Side views", palettes=pal2, views={m.name: (5, -90) for m in side}, height=420, per_row=5)
