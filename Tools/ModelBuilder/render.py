"""Renders model preview sheets with matplotlib (flat-shaded, like the game)."""
import math
import numpy as np
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection
from meshkit import *

PALETTE = {
    METAL: (0.62, 0.64, 0.70), GRIP: (0.420, 0.290, 0.180), TRIM: (0.357, 0.373, 0.40), GEM: (0.35, 0.65, 1.0),
    SKIN: (0.851, 0.659, 0.533), CLOTH: (0.561, 0.184, 0.184), CLOTH2: (0.294, 0.290, 0.235), LEATHER: (0.290, 0.196, 0.125),
    HAIR: (0.231, 0.165, 0.114), BODY: (0.431, 0.137, 0.137), ACCENT: (0.180, 0.290, 0.212), EYE: (1.0, 0.85, 0.3),
    DARK: (0.11, 0.09, 0.10), BONE: (0.88, 0.85, 0.74), FLESH: (0.75, 0.25, 0.30), WOOD: (0.45, 0.30, 0.16),
}
LIGHT = np.array([0.45, -0.35, 0.82]); LIGHT /= np.linalg.norm(LIGHT)


SHINY = {METAL: 0.9, TRIM: 0.6, GEM: 1.0, EYE: 0.4}


def smooth_normals(T, crease_deg=60.0):
    """Per-corner normals: welded vertices average their faces, except across sharp creases.
    Mirrors what the game does at runtime (DelveModels.cpp)."""
    fn = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    area = np.linalg.norm(fn, axis=1, keepdims=True)
    fnu = fn / np.maximum(area, 1e-12)
    keys = np.round(T.reshape(-1, 3) * 10).astype(np.int64)
    _, inv = np.unique(keys, axis=0, return_inverse=True)
    inv = inv.ravel()
    vn = np.zeros((inv.max() + 1, 3))
    np.add.at(vn, inv, np.repeat(fn, 3, axis=0))
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
    corner = vn[inv].reshape(-1, 3, 3)
    cos_c = np.cos(np.radians(np.broadcast_to(np.asarray(crease_deg, float), (len(T),))))[:, None]
    sharp = np.einsum("ijk,ik->ij", corner, fnu) < cos_c
    corner[sharp] = np.repeat(fnu[:, None, :], 3, axis=1)[sharp]
    return fnu, corner


def draw_model(ax, model, palette=None, elev=18, azim=-55):
    pal = dict(PALETTE)
    if palette:
        pal.update(palette)
    items = model.assembled()
    if not items:
        return
    roles = np.array([r for r, _ in items])
    T = np.array([t for _, t in items], float)
    T[:, :, 1] *= -1                                  # Unreal is left-handed; flip Y for matplotlib
    fnu, corner = smooth_normals(T)
    fnu, corner = -fnu, -corner                        # the flip reversed the winding
    e, a = math.radians(elev), math.radians(azim)
    V = np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])
    Lp = np.array([LIGHT[0], -LIGHT[1], LIGHT[2]])
    H = (Lp + V) / np.linalg.norm(Lp + V)
    front = fnu @ V > 0
    base = np.array([pal[r] for r in roles])[:, None, :]
    shine = np.array([SHINY.get(r, 0.05) for r in roles])[:, None, None]
    d = np.clip(corner @ Lp, 0, None)[..., None]
    rim = ((1 - np.abs(corner @ V)) ** 3 * 0.2)[..., None]
    spec = 0.6 * shine * np.clip(corner @ H, 0, None)[..., None] ** 50
    col = np.clip(base * (0.42 + 0.68 * d) + rim + spec, 0, 1).mean(axis=1)
    glow = np.isin(roles, [EYE, GEM])
    if glow.any():
        col[glow] = np.maximum(col[glow], np.array([pal[r] for r in roles[glow]]) * 0.9)
    polys = T[front]
    cols = col[front]
    pc = Poly3DCollection(list(polys), facecolors=cols, edgecolors=cols, linewidths=0.2)
    ax.add_collection3d(pc)
    P = T.reshape(-1, 3)
    lo, hi = P.min(axis=0), P.max(axis=0)
    c = (lo + hi) / 2
    ext = np.maximum((hi - lo) / 2 * 1.05, (hi - lo).max() * 0.08)
    ax.set_xlim(c[0] - ext[0], c[0] + ext[0]); ax.set_ylim(c[1] - ext[1], c[1] + ext[1]); ax.set_zlim(c[2] - ext[2], c[2] + ext[2])
    ax.set_box_aspect(tuple(ext))
    ax.view_init(elev=elev, azim=azim)
    ax.set_axis_off()


def sheet(models, path, cols=6, title=None, palettes=None, views=None, size=3.0):
    rows = math.ceil(len(models) / cols)
    fig = plt.figure(figsize=(cols * size, rows * size + (0.6 if title else 0)), facecolor=(0.13, 0.12, 0.14))
    for i, m in enumerate(models):
        ax = fig.add_subplot(rows, cols, i + 1, projection="3d")
        ax.set_facecolor((0.13, 0.12, 0.14))
        elev, azim = (views or {}).get(m.name, (18, -55))
        draw_model(ax, m, (palettes or {}).get(m.name), elev, azim)
        ax.set_title(f"{m.name}  ({m.tri_count()} tris)", color=(0.92, 0.88, 0.8), fontsize=9)
    if title:
        fig.suptitle(title, color=(1, 0.9, 0.7), fontsize=15)
    fig.tight_layout(rect=(0, 0, 1, 0.95 if title else 1))
    fig.savefig(path, dpi=110, facecolor=fig.get_facecolor())
    plt.close(fig)


# =================================================================================================
# A tiny depth-buffered rasteriser with smooth (Gouraud) shading, so previews show what the engine
# would: no painter's-algorithm artefacts where armour sits close over cloth.
def raster(model, palette=None, elev=12, azim=-35, height=520, ss=2, bg=(0.13, 0.12, 0.14), upright=False, baked=False):
    pal = dict(PALETTE)
    if palette:
        pal.update(palette)
    items = model.assembled(with_crease=True)
    roles = np.array([r for r, _, _ in items])
    T = np.array([t for _, t, _ in items], float)
    creases = np.array([c for _, _, c in items], float)
    if upright:
        T = T[:, :, [2, 1, 0]] * np.array([-1, 1, 1])   # stand weapons on end (blade up)
    T[:, :, 1] *= -1
    fnu, corner = smooth_normals(T, creases)
    fnu, corner = -fnu, -corner
    e, a = math.radians(elev), math.radians(azim)
    V = np.array([math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e)])
    fwd = -V
    right = np.cross(fwd, [0, 0, 1.0]); right /= np.linalg.norm(right)
    up = np.cross(right, fwd)
    Lp = np.array([LIGHT[0], -LIGHT[1], LIGHT[2]])
    H = (Lp + V) / np.linalg.norm(Lp + V)
    base = np.repeat(np.array([pal[r] for r in roles])[:, None, :], 3, axis=1)
    if baked:
        import bake as _bake
        shade = np.array(_bake.bake(model))
        for r in np.unique(roles):
            sel = roles == r
            base[sel] = _bake.apply(base[sel], int(r), shade[sel])
    shine = np.array([SHINY.get(r, 0.05) for r in roles])[:, None, None]
    occl = (shade[..., 0:1] / 255.0) if baked else 1.0
    d = np.clip(corner @ Lp, 0, None)[..., None]
    rim = ((1 - np.abs(corner @ V)) ** 3 * 0.2)[..., None] * occl
    spec = 0.6 * shine * np.clip(corner @ H, 0, None)[..., None] ** 50 * occl
    col = np.clip(base * (0.42 + 0.68 * d) + rim + spec, 0, 1)
    glow = np.isin(roles, [EYE, GEM])
    if glow.any():
        col[glow] = np.maximum(col[glow], np.array([pal[r] for r in roles[glow]])[:, None, :] * 0.9)

    P = T.reshape(-1, 3)
    sx, sy, sz = P @ right, P @ up, P @ V
    lo_x, hi_x, lo_y, hi_y = sx.min(), sx.max(), sy.min(), sy.max()
    H_px = height * ss
    scale = (H_px * 0.94) / max(hi_y - lo_y, 1e-6)
    W_px = int((hi_x - lo_x) * scale + H_px * 0.06) + 2
    X = ((sx - lo_x) * scale + H_px * 0.03).reshape(-1, 3)
    Y = ((hi_y - sy) * scale + H_px * 0.03).reshape(-1, 3)
    Z = sz.reshape(-1, 3)
    img = np.empty((H_px, W_px, 3)); img[:] = bg
    zbuf = np.full((H_px, W_px), -np.inf)
    front = np.where(fnu @ V > 0)[0]
    for i in front:
        x, y, z = X[i], Y[i], Z[i]
        x0, x1 = max(int(x.min()), 0), min(int(x.max()) + 1, W_px - 1)
        y0, y1 = max(int(y.min()), 0), min(int(y.max()) + 1, H_px - 1)
        if x1 < x0 or y1 < y0:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        den = (y[1] - y[2]) * (x[0] - x[2]) + (x[2] - x[1]) * (y[0] - y[2])
        if abs(den) < 1e-9:
            continue
        w0 = ((y[1] - y[2]) * (gx - x[2]) + (x[2] - x[1]) * (gy - y[2])) / den
        w1 = ((y[2] - y[0]) * (gx - x[2]) + (x[0] - x[2]) * (gy - y[2])) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
        if not inside.any():
            continue
        depth = w0 * z[0] + w1 * z[1] + w2 * z[2]
        sub = zbuf[y0:y1 + 1, x0:x1 + 1]
        win = inside & (depth > sub)
        if not win.any():
            continue
        sub[win] = depth[win]
        c = col[i]
        pix = w0[..., None] * c[0] + w1[..., None] * c[1] + w2[..., None] * c[2]
        img[y0:y1 + 1, x0:x1 + 1][win] = pix[win]
    from PIL import Image
    im = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8))
    return im.resize((max(1, W_px // ss), height), Image.LANCZOS)


def raster_sheet(models, path, title, palettes=None, views=None, height=420, per_row=6, label_tris=True, upright=(), baked=True):
    from PIL import Image, ImageDraw, ImageFont
    bg = (33, 31, 36)
    shots = []
    for m in models:
        elev, azim = (views or {}).get(m.name, (12, -35))
        im = raster(m, (palettes or {}).get(m.name), elev, azim, height, upright=m.name in upright, baked=baked)
        shots.append((im, f"{m.name}  ({m.tri_count()} tris)" if label_tris else m.name))
    try:
        ft, fl = ImageFont.truetype("DejaVuSans.ttf", 30), ImageFont.truetype("DejaVuSans.ttf", 17)
    except OSError:
        ft = fl = ImageFont.load_default()
    # Pad narrow pictures so labels never overlap.
    padded = []
    for im, label in shots:
        need = int(fl.getlength(label)) + 16 if hasattr(fl, "getlength") else im.width
        if need > im.width:
            canvas = Image.new("RGB", (need, im.height), bg)
            canvas.paste(im, ((need - im.width) // 2, 0))
            im = canvas
        padded.append((im, label))
    shots = padded
    rows = [shots[i:i + per_row] for i in range(0, len(shots), per_row)]
    gap = 24
    row_w = [sum(im.width for im, _ in r) + gap * (len(r) + 1) for r in rows]
    W = max(row_w + [900])
    Hh = 70 + len(rows) * (height + 50)
    sheet = Image.new("RGB", (W, Hh), bg)
    d = ImageDraw.Draw(sheet)
    d.text((W / 2, 34), title, fill=(255, 224, 158), font=ft, anchor="mm")
    y = 70
    for r, rw in zip(rows, row_w):
        x = (W - rw) // 2 + gap
        for im, label in r:
            d.text((x + im.width / 2, y + 16), label, fill=(225, 215, 195), font=fl, anchor="mm")
            sheet.paste(im, (x, y + 34))
            x += im.width + gap
        y += height + 50
    sheet.save(path)
