"""Delve boss balance sim: every one of the 250 bosses (25 archetypes x 10 variants), duelled one at a time.

The career sim (balance_sim.py) fights one "average" boss. This one fights each real boss, built from the
game's own tables: data/bosses.json is written by the logic-test binary straight from EnemyCatalog
(`Tools/LogicTests/build/delve_tests --bosses Tools/BalanceSim/data/bosses.json`), so the sim can't drift
from the C++. test_boss_sim.py checks that the committed file still matches a fresh dump.

Each duel is a small time-stepped fight against a par-geared player (gear exactly at the floor's level,
balance_sim.par_gear) using one of balance_sim's skill profiles. What it models, with the C++ it mirrors:

  Boss    ADungeonEnemy::TryChooseAttack picks attacks by weight among those whose range fits;
          BeginAttack / FinishAttack: windup, recover, then 0.1-0.5 s before the next choice;
          enrage under half health (windups x0.8); summons only while fewer than 8 are alive.
  Stagger the player's light combo fills the stagger meter (DelveMoves), which drains at 15% of the
          threshold per second; a boss stagger lasts 1.5 x 0.7 s, cancels the windup, and doubles damage
          taken (ADungeonEnemy::Stagger, TakeHit). Parries stagger for 2 x 0.7 s.
  Player  block soaks up to block power, then armour (Dungeon::ApplyArmor); 0.3 s of invulnerability after
          each hit, so a fan or ring of shots lands once (ADungeonCharacter::ReceiveAttack).
          Element statuses as ApplyElement: burn / poison / bleed tick unarmoured damage, withered halves
          healing, chill and shock cost stamina (modelled as less damage dealt).
          Draughts as in the career sim: 45% of max health over 3 s, drunk under 35%.

Made-up numbers (the "feel" of a player, not the game) are all in MODEL below. Absolute numbers are rough;
what to read is how each boss compares with the other 249.

Run:  python3 boss_sim.py                    (writes boss_results.json and prints the outliers)
      python3 boss_sim.py --duels 300 --floor 20 --profile Average --seed 3
"""
import argparse
import json
import math
import multiprocessing
import os
import random
import statistics

import balance_sim as bs

HERE = os.path.dirname(os.path.abspath(__file__))
DATA = os.path.join(HERE, "data", "bosses.json")

KINDS = ["Melee", "Sweep", "Slam", "Shot", "Volley", "Nova", "Charge", "Leap", "Blink", "Summon", "Barrage", "Spiral"]
ELEMENTS = ["None", "Fire", "Ice", "Lightning", "Poison", "Blood", "Shadow"]
VARIANTS = ["Smouldering", "Frostbound", "Stormcalled", "Venomous", "Bloodsoaked", "Gloomwreathed",
            "Ancient", "Frenzied", "Gilded", "Unyielding"]
BOSS_ROOM_DEPTH = 12                 # boss rooms are the deepest room on a floor (tests use EnemyPower(floor, 12))

# Player-behaviour assumptions. Change these to see how sensitive a finding is.
MODEL = dict(
    far_share=0.25,         # share of the boss's attack choices made while you're at range (healing, rolling away)
    close_distance=80.0,    # surface distance when you're trading blows
    far_distance=600.0,     # ... and when you've backed off
    boss_telegraph=0.10,    # bosses telegraph harder than regulars: extra avoid chance (as the career sim)
    parry_share=0.25,       # of avoided close-quarters attacks, how many were parries (they stagger the boss)
    barrage_hit=0.35,       # share of a barrage's shots that would find you, before the 0.3 s invulnerability
    minion_share=0.35,      # share of your damage that goes to summoned minions while any are alive
    minion_pressing=2,      # how many minions attack at once (the rest circle)
    chill_dps=0.9, shock_dps=0.85,   # your damage while chilled / shocked (stamina regen halved / stopped)
    draughts=3,
    max_seconds=300.0,
)
CLOSE_KINDS = {"Melee", "Sweep", "Slam", "Charge", "Leap"}
DT = 0.05


def load_bosses(path=DATA):
    with open(path) as f:
        data = json.load(f)
    for b in data["bosses"]:
        b["archetype"] = b["id"] // 10
        b["variant"] = b["id"] % 10
        for a in b["attacks"]:
            a["kind_name"] = KINDS[a["kind"]]
    return data


def apply_tuning(data, tuning):
    """What-if tuning without touching the C++: scales bosses' health, damage and stagger threshold by
    archetype (by title) and by variant (by epithet without "the"), e.g.
        {"archetypes": {"Headsman": {"health": 0.8}}, "variants": {"Ancient": {"health": 0.87, "stagger": 0.92}}}
    A boss's numbers are archetype x variant products in BuildBosses, so scaling either side is exact.
    Calibration (gear above par) uses the Gilded variant, so tune it knowing that moves the baseline."""
    for b in data["bosses"]:
        for scale in (tuning.get("archetypes", {}).get(b["title"], {}),
                      tuning.get("variants", {}).get(VARIANTS[b["variant"]], {})):
            b["health"] *= scale.get("health", 1.0)
            b["damage"] *= scale.get("damage", 1.0)
            b["stagger"] *= scale.get("stagger", 1.0)
    return data


def player_rates(stats, profile):
    """(hits per second, damage per hit, stagger per hit) for the longsword light combo, gated by stamina
    exactly as balance_sim.player_dps (without its crowd and stagger fudge factors: this sim models both)."""
    per_hit = stats["damage"] * (1 + 1 + 1.6) / 3
    stagger_per_hit = (12 + 12 + 25) / 3                         # DelveMoves Longsword: Slash, Backslash, Overhead Cut
    swing_time = (0.55 + 0.55 + 0.75) / 3 / stats["speed_mult"]
    u = profile["uptime"]
    burn = 11.33 * stats["stamina_mult"] / swing_time * u
    regen = 32 * stats["regen_mult"] * 0.75 * (1 - u)
    gate = min(1.0, (regen + stats["max_stamina"] / 30) / max(burn, 1e-6))
    return u * gate / swing_time, per_hit, stagger_per_hit


def landed_hits(attack):
    """How many times an attack that isn't avoided hits you, given 0.3 s of invulnerability after each hit."""
    kind = attack["kind_name"]
    if kind == "Barrage":
        return min(attack["count"] * MODEL["barrage_hit"], attack["duration"] / 0.3)
    if kind == "Spiral":
        # Streams turn 17 degrees every 0.1 s: each stream sweeps past you every 360/170 s.
        return max(1.0, 170.0 * attack["duration"] * max(1, attack["count"]) / 360.0)
    if kind in ("Blink", "Summon"):
        return 0.0
    return 1.0


class Duel:
    def __init__(self, boss, regulars, floor, profile_name, rng, gear_ahead=0):
        self.boss = boss
        self.regs = regulars
        self.rng = rng
        self.p = bs.PROFILES[profile_name]
        level = max(0, bs.floor_item_level(floor) + gear_ahead)
        self.stats = bs.compute_stats(bs.par_gear(level))
        self.power = bs.enemy_power(floor, BOSS_ROOM_DEPTH)
        self.hit_rate, self.per_hit, self.stagger_per_hit = player_rates(self.stats, self.p)

    def incoming(self, raw, element, status, t):
        """One landed hit: block, armour, then the element's status. Returns damage dealt now."""
        if self.stats["block"] > 0 and self.rng.random() < self.p["block"]:
            raw = max(0.0, raw - self.stats["block"])
            if raw <= 0.5:
                return 0.0
        e = ELEMENTS[element]
        if e == "Fire":
            status["burn"] = (max(status["burn"][0] if status["burn"][1] > t else 0.0, raw * 0.15), t + 4.0)
        elif e == "Poison":
            dps = status["poison"][0] if status["poison"][1] > t else 0.0
            status["poison"] = (min(dps + raw * 0.06, raw * 0.18), t + 8.0)
        elif e == "Blood":
            status["bleed"] = (max(status["bleed"][0] if status["bleed"][1] > t else 0.0, raw * 0.1), t + 5.0)
        elif e == "Shadow":
            status["wither"] = t + 6.0
        elif e == "Ice":
            status["chill"] = t + 3.0
        elif e == "Lightning":
            status["shock"] = t + 1.5
        return bs.apply_armor(raw, self.stats["armor"])

    def run(self, immortal=False):
        """One fight. immortal: you can't die and don't drink, so the fight always runs to the end and
        `taken` measures the whole fight's damage (the threat measure)."""
        rng, boss, st, M = self.rng, self.boss, self.stats, MODEL
        max_hp = st["max_health"]
        hp = max_hp
        boss_max = boss["health"] * self.power
        boss_hp = boss_max
        base_damage = boss["damage"] * self.power
        threshold = boss["stagger"]
        meter = 0.0
        t = 0.0
        # Boss state: "recover" until state_end, "windup" with an attack, "channel" (barrage/spiral), "stagger".
        state, state_end = "recover", 0.9
        next_attack = 0.9 + rng.uniform(0.0, 0.8)
        attack, close = None, True
        minions = []                                  # [hp, damage per hit, cycle seconds, next attack time]
        status = {"burn": (0.0, 0.0), "poison": (0.0, 0.0), "bleed": (0.0, 0.0), "wither": 0.0, "chill": 0.0, "shock": 0.0}
        draughts, heal_pool, drink_ready = M["draughts"], 0.0, 0.0
        taken, staggers, used = 0.0, 0, 0
        avoid = self.p["avoid"] + M["boss_telegraph"]

        def land(att, t_now):
            nonlocal taken
            hits = landed_hits(att)
            whole, frac = int(hits), hits - int(hits)
            n = whole + (1 if rng.random() < frac else 0)
            dealt = 0.0
            for _ in range(n):
                if rng.random() < avoid:
                    if att["kind_name"] in CLOSE_KINDS and rng.random() < M["parry_share"]:
                        return dealt, True             # parried: the boss is left wide open
                    continue
                dealt += self.incoming(base_damage * att["damage"], att["element"], status, t_now)
            return dealt, False

        def begin_stagger(seconds):
            nonlocal state, state_end, next_attack, meter, staggers
            state, state_end = "stagger", t + seconds
            next_attack = state_end + 0.3
            meter = 0.0
            staggers += 1

        while boss_hp > 0:
            t += DT
            if t > M["max_seconds"]:
                return dict(won=False, seconds=t, taken=taken / max_hp, draughts=used, staggers=staggers, timeout=True)
            # --- You hit back.
            mult = (M["chill_dps"] if status["chill"] > t else 1.0) * (M["shock_dps"] if status["shock"] > t else 1.0)
            dmg = self.hit_rate * self.per_hit * mult * DT
            if minions:
                to_minion = dmg * M["minion_share"]
                dmg -= to_minion
                minions[0][0] -= to_minion * 1.25        # sweeps catch a second one sometimes
                minions = [m for m in minions if m[0] > 0]
            staggered = state == "stagger"
            boss_hp -= dmg * (2.0 if staggered else 1.0)
            if not staggered:
                meter += self.hit_rate * mult * self.stagger_per_hit * DT
            meter = max(0.0, meter - threshold * 0.15 * DT)
            if not staggered and meter >= threshold:
                begin_stagger(1.5 * 0.7)
            if boss_hp <= 0:
                break
            enraged = boss_hp < boss_max * 0.5
            # --- The boss.
            if state == "stagger" and t >= state_end:
                state = "recover"
            if state == "recover" and t >= next_attack:
                close = rng.random() >= M["far_share"]
                dist = M["close_distance"] if close else M["far_distance"]
                cands = [a for a in boss["attacks"] if a["min_range"] <= dist <= a["max_range"]
                         and not (a["kind_name"] == "Summon" and (not boss["summons"] or len(minions) + 1 >= 8))]
                if not cands:
                    next_attack = t + 1.0                   # walks in to reach you
                else:
                    total = sum(a["weight"] for a in cands)
                    roll = rng.random() * total
                    attack = cands[-1]
                    for a in cands:
                        roll -= a["weight"]
                        if roll <= 0:
                            attack = a
                            break
                    state, state_end = "windup", t + attack["windup"] * (0.8 if enraged else 1.0)
            elif state == "windup" and t >= state_end:
                kind = attack["kind_name"]
                if kind == "Summon":
                    for _ in range(attack["count"]):
                        if len(minions) + 1 >= 8:
                            break
                        r = self.regs[rng.choice(boss["summons"])]
                        a0 = r["attacks"][0]
                        minions.append([r["health"] * self.power, r["damage"] * self.power * a0["damage"],
                                        a0["windup"] + a0["recover"] + 0.65, t + 0.9 + rng.uniform(0.3, 1.0)])
                dealt, parried = land(attack, t)
                hp -= dealt
                taken += dealt
                if parried:
                    begin_stagger(2.0 * 0.7)
                else:
                    channel = attack["duration"] if kind in ("Barrage", "Spiral") else 0.0
                    if kind == "Charge":
                        channel = attack["duration"] * 0.5
                    state, state_end = "recover", t + channel + attack["recover"]
                    next_attack = state_end + rng.uniform(0.1, 0.5)
            # --- Minions.
            for i, m in enumerate(minions[: M["minion_pressing"]]):
                if t >= m[3]:
                    m[3] = t + m[2] * rng.uniform(0.8, 1.25)
                    if rng.random() >= self.p["avoid"]:
                        d = self.incoming(m[1], 0, status, t)
                        hp -= d
                        taken += d
            # --- Statuses tick, unarmoured.
            dot = sum(v[0] for k, v in status.items() if k in ("burn", "poison", "bleed") and v[1] > t) * DT
            hp -= dot
            taken += dot
            # --- Draughts.
            if heal_pool > 0:
                step = min(heal_pool, max_hp * 0.15 * DT)
                heal_pool -= step
                hp = min(max_hp, hp + step * (0.5 if status["wither"] > t else 1.0))
            if immortal:
                continue
            if hp < max_hp * 0.35 and draughts > 0 and t >= drink_ready and heal_pool <= 0:
                draughts -= 1
                used += 1
                heal_pool = max_hp * 0.45
                drink_ready = t + 3.0
            if hp <= 0:
                return dict(won=False, seconds=t, taken=taken / max_hp, draughts=used, staggers=staggers, timeout=False)
        return dict(won=True, seconds=t, taken=taken / max_hp, draughts=used, staggers=staggers, timeout=False)


def sim_boss(args):
    boss, regulars, floor, profile, duels, seed, gear_ahead = args
    rng = random.Random(seed * 1000003 + boss["id"])
    duel = Duel(boss, regulars, floor, profile, rng, gear_ahead)
    full = [duel.run(immortal=True) for _ in range(duels)]       # the whole fight, however it goes
    runs = [duel.run() for _ in range(duels)]                    # a real attempt: three draughts, and you can die
    wins = [r for r in runs if r["won"]]
    return {
        "id": boss["id"], "name": boss["name"], "title": boss["title"],
        "archetype": boss["archetype"], "variant": boss["variant"],
        "win_rate": len(wins) / duels,
        "seconds": statistics.median(r["seconds"] for r in full),
        "taken": statistics.mean(r["taken"] for r in full),          # damage over the whole fight, in max-health units
        "draughts": statistics.mean(r["draughts"] for r in runs),
        "staggers_per_min": statistics.mean(60 * r["staggers"] / r["seconds"] for r in runs),
        "timeouts": sum(r["timeout"] for r in runs) / duels,
    }


def threat(row):
    """One number per boss: the damage it deals you over a whole fight, in units of your max health
    (fought to the end without dying or drinking). Higher = harder. Win rate depends heavily on the
    made-up skill numbers; this ratio between bosses much less so."""
    return row["taken"]


def flag_outliers(rows, high=1.4, low=0.7):
    """Bosses whose threat is more than `high` x, or less than `low` x, the median of all 250."""
    med = statistics.median(threat(r) for r in rows)
    out = []
    for r in rows:
        ratio = threat(r) / med
        r["threat"] = threat(r)
        r["threat_ratio"] = ratio
        if ratio > high or ratio < low:
            out.append(r)
    return med, sorted(out, key=lambda r: -r["threat_ratio"])


def calibrate(floor, data, seed=1, target=0.75, duels=40):
    """Gear levels above par at which an Average player beats the plain archetypes (the Gilded variant,
    whose health, damage and timing multipliers are all 1.0) `target` of the time with three draughts. At bare par gear almost
    every boss wins past the first few floors, which would hide the differences this sim is after;
    normalising to a fair fight first keeps the comparison about the bosses, not the gear curve."""
    plain = [b for b in data["bosses"] if b["variant"] == VARIANTS.index("Gilded")]
    for ahead in range(0, 61):
        wins = 0
        for b in plain:
            duel = Duel(b, data["regulars"], floor, "Average", random.Random(seed * 7919 + b["id"]), ahead)
            wins += sum(duel.run()["won"] for _ in range(duels))
        if wins / (duels * len(plain)) >= target:
            return ahead
    return 60


def run_all(floor, profile, duels, seed, data=None, processes=None, gear_ahead=0):
    data = data or load_bosses()
    jobs = [(b, data["regulars"], floor, profile, duels, seed, gear_ahead) for b in data["bosses"]]
    if processes == 1:
        return [sim_boss(j) for j in jobs]
    with multiprocessing.Pool(processes) as pool:
        return pool.map(sim_boss, jobs, chunksize=4)


def group_means(rows, key, names):
    out = {}
    for i, n in enumerate(names):
        sel = [r for r in rows if r[key] == i]
        out[n] = {"threat_ratio": statistics.mean(r["threat_ratio"] for r in sel),
                  "win_rate": statistics.mean(r["win_rate"] for r in sel),
                  "seconds": statistics.mean(r["seconds"] for r in sel)}
    return out


def pairing_residuals(rows, threshold=0.2):
    """How much harder or easier each pairing is than its archetype and its variant predict on their own
    (threat ~ archetype x variant, fitted in log space). Pairings more than e^threshold (about 22%) off are
    where the two halves combine badly, e.g. a variant's element replacing the archetype's own."""
    logs = {(r["archetype"], r["variant"]): math.log(r["threat_ratio"]) for r in rows}
    arch = {a: statistics.mean(v for (aa, _), v in logs.items() if aa == a) for a in range(25)}
    var = {v: statistics.mean(x - arch[a] for (a, vv), x in logs.items() if vv == v) for v in range(10)}
    flagged = []
    for r in rows:
        res = logs[(r["archetype"], r["variant"])] - arch[r["archetype"]] - var[r["variant"]]
        r["pairing_residual"] = math.exp(res)
        if abs(res) > threshold:
            flagged.append(r)
    return sorted(flagged, key=lambda r: -abs(math.log(r["pairing_residual"])))


def rank_correlation(xs, ys):
    """Spearman's rank correlation (no ties expected in continuous sim output)."""
    def ranks(v):
        order = sorted(range(len(v)), key=lambda i: v[i])
        r = [0] * len(v)
        for k, i in enumerate(order):
            r[i] = k
        return r
    rx, ry = ranks(xs), ranks(ys)
    n = len(xs)
    mx, my = (n - 1) / 2, (n - 1) / 2
    cov = sum((a - mx) * (b - my) for a, b in zip(rx, ry))
    return cov / math.sqrt(sum((a - mx) ** 2 for a in rx) * sum((b - my) ** 2 for b in ry))


# Each line changes one player assumption, to see whether a finding survives it.
SENSITIVITY = [
    ("baseline", {}),
    ("rarely at range", {"far_share": 0.10}),
    ("often at range", {"far_share": 0.45}),
    ("never parries", {"parry_share": 0.0}),
    ("parries a lot", {"parry_share": 0.5}),
    ("ignores minions", {"minion_share": 0.0}),
    ("kills minions first", {"minion_share": 0.6}),
    ("barrages land twice as often", {"barrage_hit": 0.7}),
    ("dodges less", {"boss_telegraph": 0.0}),
]


def sensitivity(floor, duels, seed, data, gear_ahead):
    base_model = dict(MODEL)
    archetypes = [data["bosses"][a * 10]["title"] for a in range(25)]
    out, base = {}, None
    try:
        for label, change in SENSITIVITY:
            MODEL.clear()
            MODEL.update(base_model, **change)
            rows = run_all(floor, "Average", duels, seed, data, processes=1 if multiprocessing.current_process().daemon else None,
                           gear_ahead=gear_ahead)
            flag_outliers(rows)
            threats = [r["threat_ratio"] for r in rows]
            base = base or threats
            out[label] = {"rank_correlation": rank_correlation(base, threats),
                          "by_variant": group_means(rows, "variant", VARIANTS),
                          "by_archetype": group_means(rows, "archetype", archetypes)}
            print(f"   {label:30s} rank correlation with baseline {out[label]['rank_correlation']:.3f}")
    finally:
        MODEL.clear()
        MODEL.update(base_model)
    return out


def rounded(x, places=4):
    """Results rounded for a smaller file (the sim's own noise is far bigger than 4 places)."""
    if isinstance(x, float):
        return round(x, places)
    if isinstance(x, dict):
        return {k: rounded(v, places) for k, v in x.items()}
    if isinstance(x, list):
        return [rounded(v, places) for v in x]
    return x


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--duels", type=int, default=200)
    ap.add_argument("--floor", type=int, nargs="+", default=[5, 20, 60])
    ap.add_argument("--profile", nargs="+", default=["Novice", "Average", "Skilled"])
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--gear-ahead", type=int, default=None,
                    help="gear levels above par (default: calibrated per floor, see calibrate())")
    ap.add_argument("--sensitivity", action="store_true", help="also rerun Average at the middle floor under each SENSITIVITY change")
    ap.add_argument("--tuning", help="JSON of what-if scale factors (see apply_tuning), e.g. proposed_tuning.json")
    ap.add_argument("--out", default=os.path.join(HERE, "boss_results.json"))
    args = ap.parse_args()
    data = load_bosses()
    if args.tuning:
        with open(args.tuning) as f:
            apply_tuning(data, json.load(f))
    archetypes = [data["bosses"][a * 10]["title"] for a in range(25)]
    results = {"settings": vars(args), "model": dict(MODEL), "runs": {}}
    aheads = {}
    for floor in args.floor:
        ahead = calibrate(floor, data) if args.gear_ahead is None else args.gear_ahead
        aheads[floor] = ahead
        print(f"floor {floor}: gear {ahead} levels above par (par is item level {bs.floor_item_level(floor)})")
        for profile in args.profile:
            rows = run_all(floor, profile, args.duels, args.seed, data, gear_ahead=ahead)
            med, outliers = flag_outliers(rows)
            pairings = pairing_residuals(rows)
            key = f"{profile}@{floor}"
            results["runs"][key] = {
                "gear_ahead": ahead, "median_threat": med, "rows": rows,
                "outliers": [r["id"] for r in outliers], "odd_pairings": [r["id"] for r in pairings],
                "by_variant": group_means(rows, "variant", VARIANTS),
                "by_archetype": group_means(rows, "archetype", archetypes),
            }
            wr = [r["win_rate"] for r in rows]
            ranked = sorted(rows, key=lambda r: -r["threat_ratio"])
            print(f"== {key}: median threat {med:.2f} max HP, win rate {min(wr):.0%}-{max(wr):.0%} (median {statistics.median(wr):.0%}); "
                  f"{len(outliers)} bosses beyond 1.4x / 0.7x the median, {len(pairings)} odd pairings")
            for label, sel in (("hardest", ranked[:5]), ("easiest", ranked[-5:])):
                print(f"   {label}: " + "; ".join(f"{r['name']} ({r['title']}) {r['threat_ratio']:.2f}x" for r in sel))
    if args.sensitivity:
        mid = args.floor[len(args.floor) // 2]
        print(f"sensitivity, Average@{mid}:")
        results["sensitivity"] = sensitivity(mid, max(40, args.duels // 3), args.seed, data, aheads[mid])
    with open(args.out, "w") as f:
        json.dump(rounded(results), f, separators=(",", ":"))


if __name__ == "__main__":
    main()
