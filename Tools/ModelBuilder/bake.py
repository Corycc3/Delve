"""Baked per-vertex shading for the generated models.

For every triangle corner of a model this works out three values, each 0..255, that the game stores
as the vertex colour (R, G, B) and its material reads:

    R  occlusion   how much of the sky a point sees: dark in creases, under rims, between fingers and
                   where limbs meet the body (plus a soft darkening toward the feet for creatures)
    G  edge        128 on flat surfaces, higher on convex edges (where metal is rubbed bright and wood
                   and leather wear pale), lower in grooves and cracks (where grime collects)
    B  variation   slow, blotchy colour variation so large surfaces aren't one flat tint

Everything is purely visual and computed from the geometry alone (no textures). Occlusion uses a voxel
grid of the whole assembled model, so parts shade each other (a pauldron darkens the arm under it).
Pieces that open or come away (a mimic's lid, a slagback's shell, a prism warden's ward) don't shade
the rest, and are shaded only by themselves, so nothing is left dark when they move.
Needs only numpy and scipy.
"""
import math
import numpy as np
from scipy import ndimage
from meshkit import METAL, TRIM, GEM, EYE

GRID = 112            # voxels along the model's longest side
RAYS = 40             # hemisphere directions per vertex
STEPS = (1.2, 2.2, 3.5, 5.5, 8.5, 13.0, 20.0)   # sample distances along each ray, in voxels


def _directions(n):
    """Evenly spread unit vectors over the sphere (Fibonacci lattice)."""
    i = np.arange(n) + 0.5
    phi = np.arccos(1 - 2 * i / n)
    th = math.pi * (1 + 5 ** 0.5) * i
    return np.stack([np.cos(th) * np.sin(phi), np.sin(th) * np.sin(phi), np.cos(phi)], axis=1)


def _voxelise(T, lo, cell, shape):
    """Marks every voxel a triangle passes through, then fills closed interiors."""
    occ = np.zeros(shape, bool)
    A, B, C = T[:, 0], T[:, 1], T[:, 2]
    longest = np.maximum.reduce([np.linalg.norm(B - A, axis=1), np.linalg.norm(C - B, axis=1), np.linalg.norm(A - C, axis=1)])
    k_all = np.clip(np.ceil(longest / (cell * 0.5)).astype(int), 1, 200)
    for k in np.unique(k_all):
        sel = np.where(k_all == k)[0]
        u, v = np.meshgrid(np.arange(k + 1), np.arange(k + 1))
        m = (u + v) <= k
        u, v = u[m] / k, v[m] / k
        P = A[sel, None, :] + (B - A)[sel, None, :] * u[None, :, None] + (C - A)[sel, None, :] * v[None, :, None]
        idx = np.floor((P.reshape(-1, 3) - lo) / cell).astype(int)
        idx = np.clip(idx, 0, np.array(shape) - 1)
        occ[idx[:, 0], idx[:, 1], idx[:, 2]] = True
    return ndimage.binary_fill_holes(occ)


def _noise(P, scale):
    """Smooth 3D value-like noise from summed sines (deterministic, no tables), in 0..1."""
    rng = np.random.default_rng(1234)
    acc = np.zeros(len(P))
    amp, tot = 1.0, 0.0
    for octave in range(3):
        f = (2 ** octave) / scale
        for _ in range(3):
            d = rng.normal(size=3); d /= np.linalg.norm(d)
            acc += amp * np.sin(P @ d * f * 2 * math.pi + rng.uniform(0, 2 * math.pi))
            tot += amp
        amp *= 0.5
    return np.clip(0.5 + 0.5 * acc / tot * 1.6, 0, 1)


MOVING = ("Lid", "Shell", "Ward")


def bake(model, creature=None):
    """Bakes each group of pieces that stay together (everything, then each moving piece on its own)."""
    items = model.assembled()
    if not items:
        return []
    owner = []
    for p in model.pieces:
        owner += [p.slot if p.slot in MOVING else ""] * sum(len(t) for t in p.sections.values())
    owner = np.array(owner)
    if creature is None:
        creature = getattr(model, "category", "") in ("enemy", "body")
    P = np.array([t for _, t in items], float).reshape(-1, 3)
    out = [None] * len(items)
    for g in np.unique(owner):
        sel = np.where(owner == g)[0]
        res = _bake([items[i] for i in sel], creature, P.min(axis=0), P.max(axis=0))
        for i, r in zip(sel, res):
            out[i] = r
    return out


def _bake(items, creature, model_lo, model_hi):
    """Returns a list parallel to items: an (3, 3) uint8 array per triangle (corner x RGB).

    creature: darken toward the feet of the whole model (model_lo/model_hi: its bounds)."""
    roles = np.array([r for r, _ in items])
    T = np.array([t for _, t in items], float)
    P = T.reshape(-1, 3)
    lo, hi = P.min(axis=0), P.max(axis=0)
    size = float((hi - lo).max())
    cell = size / GRID
    pad = int(STEPS[-1]) + 3
    lo_g = lo - cell * pad
    shape = tuple(np.ceil((hi - lo_g) / cell).astype(int) + pad)
    occ = _voxelise(T, lo_g, cell, shape)

    # Weld corners by position; area-weighted normals per welded vertex.
    keys = np.round(P * 10).astype(np.int64)
    uniq, inv = np.unique(keys, axis=0, return_inverse=True)
    inv = inv.ravel()
    nv = len(uniq)
    fn = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0])
    vn = np.zeros((nv, 3))
    np.add.at(vn, inv, np.repeat(fn, 3, axis=0))
    vn /= np.maximum(np.linalg.norm(vn, axis=1, keepdims=True), 1e-12)
    vp = np.zeros((nv, 3))
    vp[inv] = P

    # Occlusion: rays over the hemisphere around each vertex normal, cosine weighted, stepping through
    # the voxel grid; a ray is blocked at the first filled voxel, nearer blockers count more.
    D = _directions(RAYS)
    start = vp + vn * cell * 1.0
    ao = np.zeros(nv)
    wsum = np.zeros(nv)
    shape_a = np.array(shape) - 1
    for d in D:
        cosw = vn @ d
        ok = cosw > 0.05
        if not ok.any():
            continue
        blocked = np.zeros(nv)
        for s in STEPS:
            q = np.floor((start + d * s * cell - lo_g) / cell).astype(int)
            q = np.clip(q, 0, shape_a)
            hit = occ[q[:, 0], q[:, 1], q[:, 2]]
            blocked = np.maximum(blocked, hit * (1.0 - 0.45 * (s / STEPS[-1])))
        ao += np.where(ok, cosw * blocked, 0)
        wsum += np.where(ok, cosw, 0)
    occl = ao / np.maximum(wsum, 1e-9)
    sky = 1.0 - occl
    if creature:
        h = (vp[:, 2] - model_lo[2]) / max(model_hi[2] - model_lo[2], 1e-6)
        sky *= 0.78 + 0.22 * np.clip(h * 2.2, 0, 1)

    # Edge: how sharply the faces around a vertex turn away from its normal (0 on flat or finely curved
    # surfaces, large on real edges), signed by whether the neighbours fall below it (convex) or rise
    # above it (a groove).
    fnu = fn / np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    tri_of = np.repeat(np.arange(len(T)), 3)
    bend = np.zeros(nv); cnt = np.zeros(nv)
    np.add.at(bend, inv, 1.0 - np.einsum("ij,ij->i", vn[inv], fnu[tri_of]))
    np.add.at(cnt, inv, 1)
    bend /= np.maximum(cnt, 1)
    I3 = inv.reshape(-1, 3)
    E = np.concatenate([I3[:, [0, 1]], I3[:, [1, 2]], I3[:, [2, 0]]])
    E = np.concatenate([E, E[:, ::-1]])
    E = E[E[:, 0] != E[:, 1]]
    diff = vp[E[:, 0]] - vp[E[:, 1]]
    side = np.zeros(nv)
    np.add.at(side, E[:, 0], np.einsum("ij,ij->i", vn[E[:, 0]], diff) / np.maximum(np.linalg.norm(diff, axis=1), 1e-6))
    edge = np.clip(0.5 + np.sign(side) * np.sqrt(np.maximum(bend, 0)) * 0.9, 0, 1)

    var = _noise(vp, max(float((model_hi - model_lo).max()) * 0.35, 6.0))

    out = np.stack([sky, edge, var], axis=1)
    corner = np.clip(np.round(out[inv] * 255), 0, 255).astype(np.uint8).reshape(-1, 3, 3)
    # Glowing parts (eyes, gems) are left clean.
    corner[np.isin(roles, [GEM, EYE])] = (255, 128, 128)
    return list(corner)


# How the game's material uses the three values; the previews call this so they match.
WEAR = {METAL: 1.0, TRIM: 0.8}


def apply(base, role, shade):
    """base: (..., 3) colours in 0..1; shade: (..., 3) uint8. Returns the shaded colour."""
    s = shade.astype(float) / 255.0
    sky, edge, var = s[..., 0:1], s[..., 1:2], s[..., 2:3]
    c = base * (0.22 + 0.78 * sky ** 1.5)
    c = c * (1.0 + 0.26 * (var - 0.5))
    rub = np.clip((edge - 0.56) * 3.2, 0, 1)
    grime = np.clip((0.44 - edge) * 3.2, 0, 1)
    wear = WEAR.get(role, 0.35)
    c = c + (np.minimum(base * 1.5 + 0.12, 1) - c) * rub * wear * 0.65
    c = c * (1 - 0.35 * grime)
    return np.clip(c, 0, 1)
