"""Renders key animation poses offline, so the animation code can be checked without running Unreal.

This mirrors the pose maths in ADungeonCharacter::UpdateVisuals and ADungeonEnemy::UpdateVisuals /
UpdateDeath (same numbers, same UE rotator conventions), poses the real model library, and renders
contact sheets to Docs/Animation/.
"""
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

from body import build_body, build_wearables
from enemies import build_enemies, PREVIEW_COLOURS
from items import build_items
from meshkit import Model
from render import raster

OUT = os.path.join(os.path.dirname(__file__), "..", "..", "Docs", "Animation")


# ---- UE maths ------------------------------------------------------------------------------
def rot(p=0.0, y=0.0, r=0.0):
    """FRotationMatrix(FRotator(p, y, r)) in UE's row-vector form: v' = v @ M."""
    p, y, r = (math.radians(a) for a in (p, y, r))
    sp, cp, sy, cy, sr, cr = math.sin(p), math.cos(p), math.sin(y), math.cos(y), math.sin(r), math.cos(r)
    return np.array([
        [cp * cy, cp * sy, sp],
        [sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp],
        [-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp],
    ])


def make_from_zx(z, x):
    z = z / np.linalg.norm(z)
    yv = np.cross(z, x); yv /= np.linalg.norm(yv)
    xv = np.cross(yv, z)
    return np.array([xv, yv, z])


class Xf:
    """A component transform relative to its parent: v -> v @ M + t, then the parent's."""
    def __init__(self, m=None, t=(0, 0, 0), parent=None, scale=(1, 1, 1)):
        self.m = np.eye(3) if m is None else m
        self.t = np.array(t, float)
        self.s = np.array(scale, float)
        self.parent = parent

    def apply(self, v):
        v = (v * self.s) @ self.m + self.t
        return self.parent.apply(v) if self.parent else v


def smooth01(x):
    x = min(max(x, 0.0), 1.0)
    return x * x * (3 - 2 * x)


def ease_out(x):
    x = min(max(x, 0.0), 1.0)
    return 1 - (1 - x) ** 2


def kick(t, damp, freq):
    return 0.0 if t < 0 or t > 1.5 else math.exp(-t * damp) * math.sin(t * freq)


def lerp(a, b, t):
    return a + (b - a) * t


def lerp_rot(a, b, t):
    return tuple(lerp(x, y, t) for x, y in zip(a, b))


# ---- Library -------------------------------------------------------------------------------
BODY = build_body()
WEAR = {m.name: m for m in build_wearables()}
ITEMS = {m.name: m for m in build_items()}
ENEMIES = {m.name: m for m in build_enemies()}

ARM_REACH = 57.0
REST_POSE = (55.0, 15.0, 0.0)
LIGHT0 = dict(dur=0.55, a0=0.16, a1=0.32, start=(10, 110, 0), end=(5, -95, 0))
OVERHEAD = dict(dur=0.75, a0=0.28, a1=0.44, start=(130, 0, 0), end=(-40, 0, 0))
SHIELD_REST = np.array([4.0, -30.0, 12.0])


def pivots(model):
    return {p.slot: np.array(p.pivot) for p in model.pieces}


def pose_player(state, t=0.0, gear=(), weapon="Longsword", shield="SmallShield"):
    """Returns a posed Model for one state at time t into it (mirrors UpdateVisuals)."""
    rest = REST_POSE
    pose = rest
    push = 0.0
    body_pitch = body_twist = body_roll = 0.0
    head_pitch = head_yaw = 0.0
    root_pitch = root_roll = 0.0
    root = np.zeros(3)
    stance = 0.0
    leg_l = leg_r = 0.0
    shield_blend = 0.0
    drink_w = 0.0
    roll_tuck = 0.0
    dead = rolling = digging = staggered = False
    stride, sprint, walk_phase = 0.0, 0.0, 0.0
    hurt_local = np.array([-1.0, 0, 0])
    death_t = 0.0

    if state in ("windup", "strike", "follow", "overhead"):
        spec = OVERHEAD if state == "overhead" else LIGHT0
        heavy = 0.0
        overhead = spec["start"][0] > 60
        coil = spec["start"][1] * 0.28
        follow = spec["end"][1] * 0.28
        gather = (8 if overhead else 3) + 4 * heavy
        strike = -16 if overhead else -7 - 5 * heavy
        step_in = 14 + 10 * heavy
        T = {"windup": spec["a0"] * 0.98, "strike": (spec["a0"] + spec["a1"]) / 2, "follow": spec["a1"] + 0.02,
             "overhead": (spec["a0"] + spec["a1"]) * 0.55}[state]
        if T < spec["a0"]:
            a = ease_out(T / spec["a0"])
            pose = lerp_rot(rest, spec["start"], a); body_twist = coil * a; body_pitch = gather * a; root[0] = -6 * a; stance = a
        elif T < spec["a1"]:
            a = smooth01((T - spec["a0"]) / (spec["a1"] - spec["a0"]))
            pose = lerp_rot(spec["start"], spec["end"], a); body_twist = lerp(coil, follow, a)
            body_pitch = lerp(gather, strike, a); root[0] = lerp(-6, step_in, a); stance = 1
        else:
            pose = spec["end"]; body_twist = follow; body_pitch = strike; root[0] = step_in; stance = 1
    if state == "block":
        shield_blend = 1.0
    if state in ("walk", "sprint"):
        stride, sprint = 1.0, 1.0 if state == "sprint" else 0.0
        walk_phase = math.pi / 2
    if state == "roll":
        rolling = True
    if state == "drink":
        drink_w = 1.0
    if state == "dig":
        digging = True
    if state == "stagger":
        staggered = True
    if state.startswith("death"):
        dead = True
        death_t = t
        if state == "death_face":
            hurt_local = np.array([1.0, 0, 0])
    if state == "flinch":
        hurt_local = np.array([-0.3, 1.0, 0]); hurt_local /= np.linalg.norm(hurt_local)

    # shield
    shield_rot = lerp_rot((0, -70, 0), (0, 32, 0), shield_blend)
    shield_loc = SHIELD_REST.copy()
    shield_loc[0] += 10 * shield_blend
    body_pitch += -6 * shield_blend
    root[2] += -6 * shield_blend
    stance = max(stance, shield_blend)

    # locomotion
    leg_swing = math.sin(walk_phase) * (30 + 10 * sprint) * stride
    root[2] += -abs(math.sin(walk_phase)) * (2.5 + 3.5 * sprint) * stride
    body_pitch += -(3 + 9 * sprint) * stride * (1 - 0.5 * stance)
    body_twist += math.sin(walk_phase) * 4 * stride * (1 - stance)
    if state == "sprint":
        root_roll += 7.0   # banking into a right turn
    st = stance * (1 - 0.7 * stride)
    leg_l = lerp(leg_swing, 14, st)
    leg_r = lerp(-leg_swing, -12, st)

    if state == "flinch":
        f = 0.9
        body_pitch += -hurt_local[0] * 14 * f
        body_roll += hurt_local[1] * 12 * f
        head_pitch += 10 * f
    if staggered:
        body_pitch += 12 + 5; body_roll += 7; head_pitch += -12; leg_l = 28; leg_r = -10
    head_pitch += 18 * drink_w
    if drink_w > 0:
        shield_loc = lerp(shield_loc, np.array([-2.0, -34, -12]), drink_w)
        shield_rot = lerp_rot(shield_rot, (-10, -95, 0), drink_w)
    if digging:
        body_pitch += -32; root[2] += -16; leg_l = 30; leg_r = -6; head_pitch += 20
    if rolling:
        a = 0.4
        curve = a - math.sin(2 * math.pi * a) / (2 * math.pi)
        roll_tuck = math.sin(math.pi * a)
        root_pitch = -360 * curve
        root[2] += -30 * roll_tuck; root[0] = 0
        body_pitch = -25 * roll_tuck; body_twist = 0
        leg_l = leg_r = 80 * roll_tuck
        head_pitch = -25 * roll_tuck
    if dead:
        T = death_t
        fall_sign = -1.0 if hurt_local[0] > 0.2 else 1.0
        buckle = smooth01(T / 0.3)
        fr = min(max((T - 0.2) / 0.55, 0), 1)
        fall = fr * fr
        bounce = math.sin(min((T - 0.75) / 0.4, 1) * math.pi) * math.exp(-(T - 0.75) * 3) * 7 if T > 0.75 else 0
        root_pitch = fall_sign * (86 * fall - bounce)
        root_roll = 0
        root = np.array([0, 0, -16 * buckle * (1 - fall)])
        body_pitch = -16 * buckle * (1 - fall); body_twist = 6 * fall; body_roll = 0
        head_pitch = -20 * buckle + 10 * fall; head_yaw = 25 * fall
        leg_l = 22 * buckle * (1 - 0.6 * fall); leg_r = 8 * buckle
        pose = lerp_rot(rest, (-30, 40, 0), buckle)
    if not dead and not rolling:
        head_pitch -= body_pitch * 0.5

    root_m = rot(root_pitch, 0, root_roll)
    if not rolling:
        feet = np.array([0, 0, -92.0])
        root = root + feet - feet @ root_m
        if dead:
            root[2] += 14 * min(max((death_t - 0.2) / 0.55, 0), 1)
    visual = Xf(root_m, root)
    upper = Xf(rot(body_pitch, body_twist, body_roll), (0, 0, 0), visual)

    piv = pivots(BODY)
    xf = {}
    for slot in ("LegL", "LegR"):
        xf[slot] = Xf(rot(leg_l if slot == "LegL" else leg_r, 0, 0), piv[slot], visual)
    xf["Torso"] = Xf(None, piv["Torso"], upper)
    xf["Head"] = Xf(rot(head_pitch, head_yaw, -body_roll * 0.5), piv["Head"], upper)

    def aim(slot, target):
        shoulder = piv[slot]
        d = target - shoulder
        n = np.linalg.norm(d)
        d = d / n if n > 1e-6 else np.array([0, 0, -1.0])
        front = np.array([0, 0, 1.0]) if abs(d[0]) > 0.95 else np.array([1.0, 0, 0])
        xf[slot] = Xf(make_from_zx(-d, front), shoulder, upper)
        return shoulder + d * ARM_REACH

    weapon_base = np.array([16.0, 30.0, 0.0])
    arc = np.array([22.0, 0, 0]) @ rot(*pose) - np.array([22.0, 0, 0]) @ rot(*rest)
    hand_target = weapon_base + np.array([push, 0, 0]) + arc * 0.6
    if digging:
        hand_target = np.array([40.0, 12, -28 + 22 * 0.3])
    if rolling:
        hand_target = lerp(hand_target, np.array([22.0, 18, 8]), roll_tuck)
    hand = aim("ArmR", hand_target)
    weapon_xf = Xf(rot(*pose), hand, upper)
    shield_xf = Xf(rot(*shield_rot), shield_loc, upper)

    sh_l = piv["ArmL"]
    left = sh_l + np.array([1.5, -5, -57.0]) @ rot(-leg_swing * 0.8, 0, 0)
    if shield:
        left = shield_loc + np.array([13.0, 0, 0]) @ rot(*shield_rot)
    if staggered:
        left = sh_l + np.array([0, -40, -20.0])
    if digging:
        left = np.array([40.0, -12, -28 + 22 * 0.3])
    if rolling:
        left = lerp(left, np.array([22.0, -18, 8]), roll_tuck)
    if dead:
        left = lerp(left, sh_l + np.array([-10.0, -45, -30]), smooth01(death_t / 0.6))
    left = lerp(left, np.array([16.0, -6, 50]), drink_w)
    left_hand = aim("ArmL", left)

    out = Model("Pose", category="enemy")
    p_out = out.piece("All", (0, 0, 0))

    def add(model, slot_xf_for, extra_offset=(0, 0, 0), scale=1.0):
        for p in model.pieces:
            x = slot_xf_for(p)
            if x is None:
                continue
            for role, tris in p.sections.items():
                for tri in tris:
                    v = np.array(tri, float) * scale
                    p_out.sections.setdefault(role, []).append(tuple(map(tuple, x.apply(v))))

    add(BODY, lambda p: xf.get(p.slot))
    for g in gear:
        add(WEAR[g], lambda p: xf.get(p.slot))
    if weapon:
        add(ITEMS[weapon], lambda p: Xf(None, np.array(p.pivot), weapon_xf))
    if shield:
        add(ITEMS[shield], lambda p: Xf(None, np.array(p.pivot) + np.array([16.0, 0, 0]), shield_xf))
    if drink_w > 0:
        draught = next(m for m in __import__("items").build_misc() if m.name == "Draught")
        add(draught, lambda p: Xf(rot(-50, 0, 0), np.array(p.pivot) * 0.9, Xf(None, left_hand + np.array([0, 0, 4.0]), upper)), scale=0.9)
    return out


def pose_enemy(name, state, t=0.0, half_height=None):
    """A biped enemy in a windup / strike / stagger / death pose (mirrors ADungeonEnemy)."""
    src = ENEMIES[name]
    h = half_height or 92.0
    lean_pitch = lean_roll = 0.0
    squat = 0.0
    rot_m = np.eye(3)
    off = np.zeros(3)
    scale = np.ones(3)
    arm = 0.0
    if state == "windup":
        lean_pitch, squat, arm = 11.0, 0.08, 120.0
    elif state == "strike":
        lean_pitch, squat, arm = -12.0, -0.09, 20.0
    elif state == "stagger":
        lean_pitch, lean_roll = 14.0, 9.0
    elif state == "flinch":
        lean_pitch, lean_roll = -(-0.9) * 14 * 0.9 * -1, 0.0   # pushed back by a blow from the front
        lean_pitch = 14 * 0.9 * 0.9                            # top goes back (positive pitch)
    if state.startswith("death"):
        T = t
        fall_sign = 1.0
        buckle = min(max((T - 0.0) / 0.25, 0), 1)
        fr = min(max((T - 0.15) / 0.5, 0), 1)
        fall = fr * fr
        p, r = fall_sign * 84 * fall, fall_sign * 8 * fall
        rot_m = rot(p, 0, r)
        feet = np.array([0, 0, -h])
        off = feet - feet @ rot_m
        off[2] += 40 * 0.45 * fall - h * 0.08 * buckle * (1 - fall)
        arm = 178 * min(1.0, T * 2)
    else:
        rot_m = rot(lean_pitch, 0, lean_roll)
        feet = np.array([0, 0, -h])
        off = feet - feet @ rot_m
        sz = 1 - squat
        sxy = 1 + squat * 0.6
        off[2] -= h * (1 - sz)
        scale = np.array([sxy, sxy, sz])
    visual = Xf(rot_m, off, None, scale)
    out = Model("Pose", category="enemy")
    p_out = out.piece("All", (0, 0, 0))
    for p in src.pieces:
        m = rot(arm, 0, 0) if p.slot in ("ArmL", "ArmR") else None
        x = Xf(m, np.array(p.pivot), visual)
        for role, tris in p.sections.items():
            for tri in tris:
                p_out.sections.setdefault(role, []).append(tuple(map(tuple, x.apply(np.array(tri, float)))))
    return out


# ---- Sheets --------------------------------------------------------------------------------
def sheet(entries, path, title, height=360, per_row=4, palette=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    panels = []
    for label, model, view in entries:
        img = raster(model, palette, view[0], view[1], height)
        panels.append((label, img))
    pw = max(im.width for _, im in panels)
    ph = max(im.height for _, im in panels) + 34
    rows = (len(panels) + per_row - 1) // per_row
    W, H = pw * per_row, ph * rows + 60
    canvas = Image.new("RGB", (W, H), (33, 31, 36))
    d = ImageDraw.Draw(canvas)
    try:
        font = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 20)
        tfont = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 28)
    except OSError:
        font = tfont = ImageFont.load_default()
    d.text((20, 14), title, fill=(255, 220, 150), font=tfont)
    for i, (label, im) in enumerate(panels):
        x, y = (i % per_row) * pw, 60 + (i // per_row) * ph
        canvas.paste(im, (x + (pw - im.width) // 2, y))
        tw = d.textlength(label, font=font)
        d.text((x + (pw - tw) / 2, y + ph - 30), label, fill=(225, 220, 210), font=font)
    canvas.save(path)
    print("wrote", path)


def main():
    side = (8, -90)     # from the left side: forward (+X) points right on screen
    three = (14, -40)
    player = [
        ("Idle", pose_player("idle"), three),
        ("Sprinting, banking right", pose_player("sprint"), (8, -160)),
        ("Slash: windup (coiled)", pose_player("windup"), three),
        ("Slash: mid-swing", pose_player("strike"), three),
        ("Overhead: strike", pose_player("overhead"), side),
        ("Blocking", pose_player("block"), three),
        ("Dodge roll (40%)", pose_player("roll"), side),
        ("Drinking a draught", pose_player("drink"), three),
        ("Flinch (hit from the left)", pose_player("flinch"), (8, -180)),
        ("Staggered", pose_player("stagger"), three),
        ("Digging a cache", pose_player("dig"), side),
        ("Death: buckling (0.25 s)", pose_player("death", 0.25), side),
        ("Death: on its back", pose_player("death", 1.4), side),
        ("Death: face down", pose_player("death_face", 1.4), side),
    ]
    sheet(player, os.path.join(OUT, "player_poses.png"), "Adventurer animation poses (rendered from the in-game pose maths)", per_row=4)

    pal = PREVIEW_COLOURS.get("Skeleton")
    enemy = [
        ("Windup: gathers back", pose_enemy("Skeleton", "windup"), side),
        ("Strike: lunges in", pose_enemy("Skeleton", "strike"), side),
        ("Flinch from a hit", pose_enemy("Skeleton", "flinch"), side),
        ("Staggered", pose_enemy("Skeleton", "stagger"), three),
        ("Death: toppling", pose_enemy("Skeleton", "death", 0.45), side),
        ("Death: down", pose_enemy("Skeleton", "death", 1.0), side),
    ]
    sheet(enemy, os.path.join(OUT, "enemy_poses.png"), "Monster body language and deaths", per_row=3, palette=pal)


if __name__ == "__main__":
    main()
