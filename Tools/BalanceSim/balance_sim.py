"""Delve balance simulator.

Ports the game's balance formulas (Source/Delve/DungeonTypes.cpp, EnemyCatalog.cpp, DungeonRoom.cpp)
to Python and answers two questions without anyone playing:

  1. "Par" curves: if your gear is exactly what a floor expects, how many hits does a monster take,
     how long does a boss take, and how many hits can you survive? (Analytical, floors 1-100.)
  2. Careers: thousands of simulated adventurers (novice / average / skilled) run expedition after
     expedition with the real drop tables, gear upgrades, selling, tempering and death penalty.
     Where do they die, how deep do they get, does their gear keep up?

Run:  python3 balance_sim.py              (writes results.json and report.html next to this file)
      python3 balance_sim.py --careers 200 --expeditions 40 --seed 1

The combat model is deliberately simple (no positioning, no individual attacks): each skill profile is
a handful of numbers - how much of the time you're swinging, how many attacks you dodge or parry,
how many you block. Treat absolute numbers as rough; the *shape* of the curves is what to read.
When you change a formula in the C++, change it here too (every function names its C++ source).
"""
import argparse
import json
import math
import os
import random
import statistics

HERE = os.path.dirname(os.path.abspath(__file__))
TEMPERING = True        # the blacksmith; --no-temper turns it off to see what drops alone do

# ============================================================================================
# Game formulas (mirrors of the C++)

RATINGS_PER_TIER = 9
NUM_TIERS = 14
ENCHANT_CHANCE = 0.01


def level_power(level):                       # Dungeon::LevelPower
    return 1.045 ** max(level, 0)


def tier_of(level):                           # Dungeon::TierOf
    return min(max(level // RATINGS_PER_TIER, 0), NUM_TIERS - 1)


def rating_of(level):                         # Dungeon::RatingOf (last tier keeps counting)
    last = (NUM_TIERS - 1) * RATINGS_PER_TIER
    return level - last if level >= last else level % RATINGS_PER_TIER


def apply_armor(damage, armor):               # Dungeon::ApplyArmor
    if armor <= 0:
        return damage
    return damage - armor if armor < damage * 0.5 else damage * damage / (4 * armor)


def floor_item_level(floor):                  # Dungeon::FloorItemLevel
    return math.floor((max(floor, 1) - 1) * 1.5)


def enemy_power(floor, depth):                # Dungeon::EnemyPower
    f = max(floor, 1)
    return level_power(floor_item_level(f)) * (1 + 0.02 * (f - 1)) * (1 + 0.01 * depth)


UPGRADE_CAP_ABOVE_FLOOR = 2                   # Dungeon::UpgradeCapAboveFloor
# Echo drops (Dungeon::EchoChance and its constants).
ECHO_TARGET, ECHO_MAX_PER_FLOOR, ECHO_GAP = 10.0, 4.0, 2
ECHO_SHARE = {"kill": 0.5, "chest": 0.2, "boss": 0.3}
ECHO_PER_FLOOR = {"kill": 70.0, "chest": 2.5, "boss": 1.0}


def echo_chance(source, deepest):             # Dungeon::EchoChance
    floors = max(1, deepest - ECHO_GAP)
    per_floor = min(ECHO_TARGET / floors, ECHO_MAX_PER_FLOOR)
    return min(1.0, per_floor * ECHO_SHARE[source] / ECHO_PER_FLOOR[source])


# Every gear slot, and the item types that fit each (FitsSlot).
SLOTS = ["Main", "Off", "Head", "Body", "Legs", "Feet", "Hands", "Ring1", "Ring2", "Neck", "Wrist", "Back"]
SLOT_TYPES = {
    "Main": ["ShortSword", "Longsword", "Mace", "Warhammer", "Trident"],   # the sim sticks to one-handers
    "Off": ["SmallShield", "LargeShield"], "Head": ["Helmet"], "Body": ["PlateArmour", "ChainArmour"],
    "Legs": ["PlateLegs"], "Feet": ["Boots"], "Hands": ["Gloves"], "Ring1": ["Ring"], "Ring2": ["Ring"],
    "Neck": ["Necklace"], "Wrist": ["Bracelet"], "Back": ["Backpack"],
}


def temper_cap(deepest):                      # Dungeon::TemperCap
    return floor_item_level(max(deepest, 1)) + 3


# Item types: slot, drop weight, sell value multiplier (TypeTable).
TYPES = {
    "ShortSword": ("Main", 1.0, 0.9), "Longsword": ("Main", 1.0, 1.0), "TwoHandedSword": ("Main", 1.0, 1.3),
    "BattleAxe": ("Main", 1.0, 1.25), "Halberd": ("Main", 1.0, 1.25), "Mace": ("Main", 1.0, 0.95),
    "Warhammer": ("Main", 1.0, 1.05), "TwoHandedWarhammer": ("Main", 1.0, 1.35), "Trident": ("Main", 1.0, 1.1),
    "SmallShield": ("Off", 1.2, 0.9), "LargeShield": ("Off", 1.2, 1.2),
    "Helmet": ("Head", 1.5, 1.0), "PlateArmour": ("Body", 1.2, 1.5), "ChainArmour": ("Body", 1.2, 1.3),
    "PlateLegs": ("Legs", 1.3, 1.2), "Boots": ("Feet", 1.3, 0.8), "Gloves": ("Hands", 1.3, 0.8),
    "Ring": ("Ring", 1.2, 1.4), "Necklace": ("Neck", 0.8, 1.5), "Bracelet": ("Wrist", 0.8, 1.3),
    "Backpack": ("Back", 0.8, 1.0),
}
TYPE_NAMES = list(TYPES)
TYPE_WEIGHTS = [TYPES[t][1] for t in TYPE_NAMES]

# Weapon profiles (Dungeon::WeaponProfile): damage, speed, stamina, two-handed.
WEAPONS = {
    "ShortSword": (0.8, 1.3, 0.7, False), "Longsword": (1.0, 1.0, 1.0, False),
    "TwoHandedSword": (1.55, 0.8, 1.4, True), "BattleAxe": (1.45, 0.85, 1.3, True),
    "Halberd": (1.35, 0.8, 1.3, True), "Mace": (0.95, 1.0, 1.0, False),
    "Warhammer": (1.05, 0.9, 1.1, False), "TwoHandedWarhammer": (1.65, 0.7, 1.6, True),
    "Trident": (0.95, 1.0, 0.95, False),
}
ARMOR_MULT = {"Helmet": 1.0, "PlateArmour": 2.5, "ChainArmour": 1.6, "PlateLegs": 1.6, "Boots": 0.6, "Gloves": 0.5}
HEALTH_BASE = {"Helmet": 15, "PlateArmour": 40, "ChainArmour": 30, "PlateLegs": 25}
ARMOR_UNIT = 1.5


def item_value(itype, level):                 # Dungeon::ItemValue (no properties / rarity)
    return max(1, round((6 * level_power(level) + 0.5 * level) * TYPES[itype][2]))


def temper_cost(itype, level):                # Dungeon::TemperCost
    return max(10, round(60 * level_power(level + 1) * TYPES[itype][2]))


def backpack_slots(level):                    # BackpackSlots
    return min(4 + 3 * tier_of(level) + rating_of(level) // 2, 60)


def compute_stats(gear):                      # Dungeon::ComputeStats (jewellery ignored)
    s = dict(max_health=70.0, max_stamina=80.0, armor=0.0, damage=5.0, block=0.0,
             speed_mult=1.0, stamina_mult=1.0, regen_mult=1.0, pack=10, two_handed=False)
    main = gear.get("Main")
    if main:
        dmg, spd, stam, two = WEAPONS[main[0]]
        s["damage"] = 12 * level_power(main[1]) * dmg
        s["speed_mult"], s["stamina_mult"], s["two_handed"] = spd, stam, two
        s["block"] = 15 * level_power(main[1]) * (0.7 if two else 0.4)
    off = gear.get("Off")
    if off and not s["two_handed"]:
        s["block"] = 15 * level_power(off[1]) * (1.5 if off[0] == "LargeShield" else 0.7)
    for slot in ("Head", "Body", "Legs", "Feet", "Hands"):
        piece = gear.get(slot)
        if piece:
            s["armor"] += ARMOR_UNIT * ARMOR_MULT.get(piece[0], 0) * level_power(piece[1])
            s["max_health"] += HEALTH_BASE.get(piece[0], 0) * level_power(piece[1])
    body = gear.get("Body")
    if body:
        if body[0] == "PlateArmour":
            s["regen_mult"] *= 0.85
        else:
            s["max_stamina"] += 10
    feet = gear.get("Feet")
    if feet:
        s["max_stamina"] += 20 + 0.4 * min(feet[1], 150)
    hands = gear.get("Hands")
    if hands:
        s["damage"] += level_power(hands[1])
    back = gear.get("Back")
    if back:
        s["pack"] += backpack_slots(back[1])
        s["max_stamina"] += 10 + 0.2 * min(back[1], 150)
    return s


# Regular monsters (EnemyCatalog BuildRegulars): health, damage, average windup, heavy (kept off early floors).
REGULARS = {
    "Zombie": (55, 12, 0.85, False), "Skeleton": (34, 11, 0.65, False), "Skeleton Archer": (28, 9, 0.95, False),
    "Slime": (45 + 2 * 14, 10, 0.6, False), "Giant Rat": (18, 7, 0.4, False), "Cave Bat": (13, 6, 0.45, False),
    "Giant Spider": (38, 11, 0.6, False), "Goblin Raider": (26, 9, 0.5, False), "Cultist": (30, 10, 0.9, False),
    "Stone Golem": (170, 28, 1.1, True), "Wraith": (26, 10, 0.8, False), "Mushroom Brute": (85, 14, 0.9, True),
    "Imp": (20, 8, 0.6, False), "Bog Corpse": (60, 12, 0.8, False),
    # Native monsters, health adjusted for their ability (DelveNatives): the slag shell halves damage
    # for much of the fight, the prism ward soaks the blows you can't hold back, a buried lurker gets hit first.
    "Slagback": (70 * 1.6, 13, 0.75, True), "Rime Lurker": (42 / 1.15, 12, 0.65, False), "Prism Warden": (40 * 1.25, 11, 0.9, False),
    # Deep natives: arcs add shocks between a pair, the gloam can only be hurt near a flame, a watched
    # stonewatch freezes (so it costs no extra), a latched leech drinks and heals, an echo blinks away when hit.
    "Arc Sentry": (55, 12 * 1.25, 0.8, True), "Gloam Stalker": (48 * 1.4, 14, 0.6, False), "Stonewatch": (90, 18, 0.9, True),
    "Vein Leech": (40 * 1.3, 8 * 1.5, 0.55, False), "Echo": (45 * 1.2, 15, 0.75, False),
}
# Themes and their spawn weights (BuildThemes).
THEMES = [
    {"Zombie": 3, "Skeleton": 3, "Skeleton Archer": 2, "Wraith": 1.5, "Cave Bat": 1},
    {"Slime": 3, "Giant Spider": 2, "Mushroom Brute": 2, "Cave Bat": 1.5},
    {"Giant Rat": 4, "Goblin Raider": 3, "Cave Bat": 1.5, "Slime": 1},
    {"Imp": 3, "Stone Golem": 1.5, "Cultist": 2, "Skeleton": 1.5, "Slagback": 2},
    {"Skeleton": 2.5, "Wraith": 2, "Stone Golem": 1, "Giant Spider": 1.5, "Skeleton Archer": 1.5, "Rime Lurker": 2},
    {"Bog Corpse": 3, "Slime": 2.5, "Zombie": 1.5, "Cultist": 1.5},
    {"Skeleton": 3, "Skeleton Archer": 2.5, "Zombie": 2, "Cultist": 1},
    {"Stone Golem": 1.5, "Wraith": 2, "Giant Spider": 2, "Imp": 2, "Slime": 1, "Prism Warden": 2},
    {"Cultist": 3, "Imp": 2, "Skeleton": 1.5, "Goblin Raider": 1},
    {"Giant Spider": 2, "Giant Rat": 2, "Mushroom Brute": 1.5, "Goblin Raider": 2},
    # Deep themes (open from THEME_MIN_FLOOR, see EnemyCatalog::PickTheme)
    {"Arc Sentry": 2.5, "Stone Golem": 2, "Skeleton Archer": 1.5, "Goblin Raider": 1.5, "Imp": 1, "Slime": 1},
    {"Gloam Stalker": 2.5, "Wraith": 2.5, "Giant Spider": 2, "Skeleton": 1.5, "Cave Bat": 1},
    {"Stonewatch": 2, "Stone Golem": 2, "Skeleton": 2, "Skeleton Archer": 1.5, "Cultist": 1},
    {"Vein Leech": 3, "Slime": 2, "Zombie": 1.5, "Giant Spider": 1.5, "Mushroom Brute": 1, "Bog Corpse": 1},
    {"Echo": 2.5, "Wraith": 2, "Imp": 1.5, "Stone Golem": 1.5, "Cultist": 1, "Giant Spider": 1},
]
THEME_MIN_FLOOR = [1] * 10 + [25, 50, 75, 100, 150]
DEEP_RAMP, DEEP_MAX_WEIGHT = 50, 3.0


def theme_weight(t, floor):
    """EnemyCatalog::ThemeWeight."""
    m = THEME_MIN_FLOOR[t]
    if floor < m:
        return 0.0
    return 1.0 if m <= 1 else min(DEEP_MAX_WEIGHT, 1.0 + (floor - m) / DEEP_RAMP)


def pick_theme(floor, avoid, u):
    """EnemyCatalog::PickTheme: a deep theme always shows on its first floor; never last floor's theme."""
    for t, m in enumerate(THEME_MIN_FLOOR):
        if m > 1 and m == floor and t != avoid:
            return t
    ws = [0.0 if t == avoid else theme_weight(t, floor) for t in range(len(THEMES))]
    roll = min(u, 0.99999) * sum(ws)
    last = 0
    for t, w in enumerate(ws):
        if w <= 0:
            continue
        last = t
        if roll < w:
            return t
        roll -= w
    return last
BOSS_HEALTH = 900 * 1.08      # average archetype x variant health multiplier
BOSS_DAMAGE = 20 * 1.03


# ============================================================================================
# Skill profiles: the only made-up numbers in the career sim.

PROFILES = {
    # uptime: share of fight time spent swinging; avoid: attacks dodged or parried outright;
    # block: of the rest, how many land on the shield; push: how bold they are about descending.
    "Novice":  dict(uptime=0.45, avoid=0.35, block=0.30, push=0.55),
    "Average": dict(uptime=0.60, avoid=0.55, block=0.35, push=0.50),
    "Skilled": dict(uptime=0.72, avoid=0.72, block=0.40, push=0.40),
}


def player_dps(stats, profile, staggered_bonus=1.15):
    """Damage per second over a fight: the three-hit light combo, gated by stamina and uptime."""
    per_hit = stats["damage"] * (1 + 1 + 1.6) / 3
    swing_time = (0.55 + 0.55 + 0.75) / 3 / stats["speed_mult"]
    u = profile["uptime"]
    burn = 11.33 * stats["stamina_mult"] / swing_time * u              # stamina spent per second
    regen = 32 * stats["regen_mult"] * 0.75 * (1 - u)                  # regenerated in the gaps
    stamina_gate = min(1.0, (regen + stats["max_stamina"] / 30) / max(burn, 1e-6))
    targets = 1.25                                                     # sweeps catch a second foe sometimes
    return per_hit / swing_time * u * stamina_gate * targets * staggered_bonus


def damage_taken(hit, stats, profile, rng, extra_avoid=0.0):
    """One incoming attack: dodged/parried, blocked (shield soaks up to its block power), then armour.
    Bosses telegraph harder, so they're a little easier to avoid (extra_avoid)."""
    if rng.random() < profile["avoid"] + extra_avoid:
        return 0.0
    if stats["block"] > 0 and rng.random() < profile["block"]:
        hit = max(0.0, hit - stats["block"])
        if hit <= 0.5:
            return 0.0
    return apply_armor(hit * 1.1, stats["armor"])                      # +10% for burns, poison, bleeds


# ============================================================================================
# 1. Par curves

def par_gear(level):
    return {"Main": ("Longsword", level), "Off": ("SmallShield", level), "Head": ("Helmet", level),
            "Body": ("ChainArmour", level), "Legs": ("PlateLegs", level), "Feet": ("Boots", level),
            "Hands": ("Gloves", level), "Back": ("Backpack", level)}


def par_curves(max_floor=100):
    rows = []
    prof = PROFILES["Average"]
    for floor in range(1, max_floor + 1):
        row = {"floor": floor, "par_level": floor_item_level(floor), "power": enemy_power(floor, 6)}
        for label, delta in (("par", 0), ("behind3", -3), ("ahead3", 3)):
            st = compute_stats(par_gear(max(0, floor_item_level(floor) + delta)))
            p = enemy_power(floor, 6)
            skeleton_hp = REGULARS["Skeleton"][0] * p
            boss_hp = BOSS_HEALTH * p
            per_hit = st["damage"] * 1.2
            hit_regular = apply_armor(REGULARS["Skeleton"][1] * p, st["armor"])
            hit_boss = apply_armor(BOSS_DAMAGE * 1.3 * p, st["armor"])
            row[label] = {
                "hits_to_kill": skeleton_hp / per_hit,
                "boss_seconds": boss_hp / player_dps(st, prof, 1.2),
                "hits_to_die": st["max_health"] / max(hit_regular, 1e-6),
                "boss_hits_to_die": st["max_health"] / max(hit_boss, 1e-6),
                "armor_soak": 1 - hit_regular / (REGULARS["Skeleton"][1] * p),
            }
        rows.append(row)
    return rows


# ============================================================================================
# 2. Careers

STARTER = {"Main": ("Longsword", 0), "Off": ("SmallShield", 0), "Body": ("ChainArmour", 0),
           "Feet": ("Boots", 0), "Back": ("Backpack", 0)}
ONE_HANDED = {"ShortSword", "Longsword", "Mace", "Warhammer", "Trident"}


def gear_score(itype, level):
    """How the simulated player compares two items for a slot (the primary stat, roughly)."""
    lp = level_power(level)
    if itype in WEAPONS:
        d, spd, _, two = WEAPONS[itype]
        return 12 * lp * d * spd if itype in ONE_HANDED else -1    # sticks to sword-and-board
    if itype in ("SmallShield", "LargeShield"):
        return lp * (1.0 if itype == "SmallShield" else 1.1)
    if itype in ARMOR_MULT:
        return ARMOR_UNIT * ARMOR_MULT[itype] * lp + HEALTH_BASE.get(itype, 0) * lp * 0.3
    if itype in ("Backpack", "Ring", "Necklace", "Bracelet"):
        return level                                               # jewellery worn by level (properties not modelled)
    return -1


def roll_item(level, rng):                    # Dungeon::RollItem
    t = rng.choices(TYPE_NAMES, TYPE_WEIGHTS)[0]
    return (t, max(0, level))


class Adventurer:
    def __init__(self, profile, rng, cap_upgrades=False, echoes=False):
        self.p = PROFILES[profile]
        self.cap_upgrades = cap_upgrades
        self.echoes = echoes
        self.echo_count = 0
        self.new_record = False          # did the last trip set a new deepest floor?
        self.rng = rng
        self.gear = dict(STARTER)
        self.gold = 25
        self.draughts = 3
        self.deepest = 0
        self.stats = compute_stats(self.gear)

    def consider(self, item, haul):
        itype, level = item
        slot = TYPES[itype][0]
        if slot == "Ring":
            # Two ring slots: replace the empty or weaker one.
            r1, r2 = self.gear.get("Ring1"), self.gear.get("Ring2")
            slot = "Ring1" if r1 is None or (r2 is not None and r1[1] <= r2[1]) else "Ring2"
        cur = self.gear.get(slot)
        if gear_score(itype, level) > (gear_score(*cur) if cur else -0.5):
            if cur:
                haul.append(cur)                                       # old piece goes in the pack to sell
            self.gear[slot] = item
            self.stats = compute_stats(self.gear)
        else:
            haul.append(item)

    def upgrade_level(self, current, bonus, floor):
        """Boss "next level" pieces and treasure-room upgrades are relative to what you wear.
        With cap_upgrades (the game's rule now) they stop at the floor's expected level + 2
        (ADungeonRoom::CappedUpgradeLevel); without it, the old uncapped rule."""
        if not self.cap_upgrades:
            return current + bonus
        ceiling = floor_item_level(floor) + UPGRADE_CAP_ABOVE_FLOOR
        return ceiling if current >= ceiling else min(current + bonus, ceiling)

    def echo(self, source, floor):
        """ADungeonRoom::RollEcho: on floors well above your deepest, a drop at your deepest floor's level,
        for a slot you're behind in (weighted by how far behind)."""
        if not self.echoes or floor > self.deepest - ECHO_GAP or self.rng.random() >= echo_chance(source, self.deepest):
            return None
        self.echo_count += 1
        level = max(0, floor_item_level(self.deepest) + self.rng.randint(0, 1))
        behind, weights = [], []
        for slot in SLOTS:
            worn = self.gear.get(slot)
            gap = level + 2 if worn is None else level - worn[1]
            if gap > 1:
                behind.append(slot)
                weights.append(min(gap, 10))
        slot = self.rng.choices(behind, weights)[0] if behind else self.rng.choice(SLOTS)
        return (self.rng.choice(SLOT_TYPES[slot]), level)

    def caught_up(self, target_floor):
        """Share of the 12 slots at (or above) the target floor's item level."""
        need = floor_item_level(target_floor)
        return sum(1 for s in SLOTS if self.gear.get(s) and self.gear[s][1] >= need) / len(SLOTS)

    def drop_level(self, floor, depth):       # ADungeonRoom::DropLevel
        return max(0, floor_item_level(floor) + depth // 6 + self.rng.randint(-2, 1))

    def fight(self, enemies, hp, heal_pool, boss=False):
        """Simulates one fight. enemies: [[hp, damage, cycle]]. Returns (hp, draughts_used, died)."""
        rng = self.rng
        dps = player_dps(self.stats, self.p)
        max_hp = self.stats["max_health"]
        t, dt = 0.0, 0.1
        next_attack = [rng.uniform(0.5, 2.0) for _ in enemies]
        drink_ready = 0.0
        used = 0
        while enemies:
            t += dt
            # You hit the first foe; sweeps spill a little onto the next.
            enemies[0][0] -= dps * dt * 0.85
            if len(enemies) > 1:
                enemies[1][0] -= dps * dt * 0.15
            alive = []
            for i, e in enumerate(enemies):
                if e[0] > 0:
                    alive.append((e, next_attack[i]))
            enemies = [e for e, _ in alive]
            next_attack = [n for _, n in alive]
            # Up to three foes press the attack at once; the rest circle.
            for i in range(min(3, len(enemies))):
                if t >= next_attack[i]:
                    hp -= damage_taken(enemies[i][1], self.stats, self.p, rng, 0.1 if boss and i == 0 else 0.0)
                    next_attack[i] = t + enemies[i][2] * rng.uniform(0.8, 1.25)
            # Healing: draughts over three seconds, slow regen never mid-fight.
            if heal_pool > 0:
                step = min(heal_pool, max_hp * 0.15 * dt)
                heal_pool -= step
                hp = min(max_hp, hp + step)
            if hp < max_hp * 0.35 and self.draughts > 0 and t >= drink_ready and heal_pool <= 0:
                self.draughts -= 1
                used += 1
                heal_pool += max_hp * 0.45
                drink_ready = t + 3.0
            if hp <= 0:
                return 0.0, used, True
            if t > 600:
                return hp, used, True                                  # hopelessly outmatched
        return min(max_hp, hp + heal_pool), used, False

    def expedition(self):
        """One trip down. Returns a dict describing it."""
        rng = self.rng
        floor = 1
        hp = self.stats["max_health"]
        haul, haul_gold = [], 0
        log = {"floors": 0, "died": False, "death_floor": None, "kills": 0, "bosses": 0, "caught_up": None}
        theme_index = -1
        old_deepest = self.deepest
        first_return = self.new_record
        log["first_return"] = first_return
        while True:
            if floor == old_deepest and old_deepest >= 5 and log["caught_up"] is None:
                log["caught_up"] = self.caught_up(old_deepest)
            theme_index = pick_theme(floor, theme_index, rng.random())
            theme = THEMES[theme_index]
            names, weights = list(theme), list(theme.values())
            fights = int((rng.randint(21, 31) - 4) * 0.75)            # rooms you actually clear
            rooms = [("fight", rng.randint(1, 11)) for _ in range(fights)] + [("treasure", 5), ("boss", 12)]
            for kind, depth in rooms:
                power = enemy_power(floor, depth)
                if kind == "treasure":
                    cur = rng.choice(list(self.gear.values()))
                    self.consider((cur[0], self.upgrade_level(cur[1], rng.randint(1, 2), floor)), haul)
                    self.consider(roll_item(self.drop_level(floor, depth), rng), haul)
                    haul_gold += round(rng.uniform(20, 40) * power)
                    continue
                if kind == "boss":
                    hp_boss = BOSS_HEALTH * power / 1.2                # staggers double damage taken
                    enemies = [[hp_boss, BOSS_DAMAGE * power * 1.1, 2.2]]
                    enemies += [[REGULARS["Skeleton"][0] * power, REGULARS["Skeleton"][1] * power, 2.6] for _ in range(2)]
                else:
                    count = min(max(3 + rng.randint(0, 2) + floor // 3 + depth // 6, 3), 9)
                    elite = rng.random() < 0.12 + 0.01 * floor
                    enemies = []
                    for i in range(count):
                        name = rng.choices(names, weights)[0]
                        h, d, windup, heavy = REGULARS[name]
                        mult_h, mult_d = (2.5, 1.3) if (elite and i == 0) else (1, 1)
                        enemies.append([h * power * mult_h, d * power * mult_d, windup + windup * 0.8 + 0.35 + 0.65 + 0.4])
                hp, used, died = self.fight(enemies, hp, 0.0, boss=kind == "boss")
                if died:
                    log.update(died=True, death_floor=floor)
                    self.deepest = max(self.deepest, floor)
                    return log, [], 0
                log["kills"] += len(enemies) if kind != "boss" else 3
                # Loot: kill drops, the clear reward, and the boss hoard.
                if kind == "boss":
                    log["bosses"] += 1
                    worn = list(self.gear.items())
                    rng.shuffle(worn)
                    r = rng.random()
                    nxt = 0 if r < 0.15 else 1 if r < 0.55 else 2 if r < 0.85 else 3
                    for slot, (itype, lvl) in worn[:nxt]:
                        self.consider((itype, self.upgrade_level(lvl, 1, floor)), haul)
                    e = self.echo("boss", floor)
                    if e:
                        self.consider(e, haul)
                    base = tier_of(floor_item_level(floor)) * RATINGS_PER_TIER
                    for _ in range(rng.randint(3, 6)):
                        self.consider(roll_item(base + rng.randint(0, 8), rng), haul)
                    haul_gold += round(rng.uniform(60, 120) * power)
                    self.draughts += rng.randint(0, 1)
                else:
                    for i in range(count):
                        haul_gold += max(1, round(rng.uniform(1, 3) * power))
                        e = self.echo("kill", floor)
                        if e:
                            self.consider(e, haul)
                        elif (elite and i == 0) or rng.random() < 0.06:
                            self.consider(roll_item(self.drop_level(floor, depth) + (2 if elite and i == 0 else 0), rng), haul)
                    if rng.random() < 0.45:
                        self.consider(roll_item(self.drop_level(floor, depth), rng), haul)
                    else:
                        haul_gold += round(rng.uniform(5, 10) * power)
                # A breather walking to the next room.
                hp = min(self.stats["max_health"], hp + self.stats["max_health"] * 0.015 * 8)
            # Two or three chests and secrets a floor.
            for _ in range(rng.randint(2, 3)):
                e = self.echo("chest", floor)
                if e:
                    self.consider(e, haul)
                for _ in range(rng.randint(1, 3)):
                    self.consider(roll_item(self.drop_level(floor, 6), rng), haul)
                haul_gold += round(rng.uniform(10, 35) * enemy_power(floor, 6))
            log["floors"] = floor
            self.deepest = max(self.deepest, floor)
            # Descend or go home? Bolder adventurers push on with less in reserve.
            frac = min(1.0, hp / self.stats["max_health"] + 0.3)          # after the new-floor heal
            # A full pack means dropping the least valuable finds, not going home.
            haul.sort(key=lambda it: item_value(*it), reverse=True)
            del haul[self.stats["pack"]:]
            if self.draughts == 0 or frac < self.p["push"] or rng.random() < 0.1:
                return log, haul, haul_gold
            floor += 1
            hp = min(self.stats["max_health"], hp + self.stats["max_health"] * 0.3)

    def town(self, haul, haul_gold):
        """Sell the haul, top up draughts, temper the weakest piece."""
        self.gold += haul_gold + sum(item_value(*it) for it in haul[: self.stats["pack"]])
        spent = {"draughts": 0, "temper": 0}
        cost = 20 + 2 * self.deepest
        while self.draughts < 5 and self.gold >= cost:
            self.gold -= cost
            self.draughts += 1
            spent["draughts"] += cost
        cap = temper_cap(self.deepest) if TEMPERING else -1
        while True:
            slot, (itype, lvl) = min(self.gear.items(), key=lambda kv: kv[1][1])
            c = temper_cost(itype, lvl)
            if lvl >= cap or self.gold < c:
                break
            self.gold -= c
            self.gear[slot] = (itype, lvl + 1)
            spent["temper"] += c
        self.stats = compute_stats(self.gear)
        return spent


def run_careers(n_careers, n_expeditions, seed, cap_upgrades=False, echoes=False):
    out = {}
    for k, profile in enumerate(PROFILES):
        rng = random.Random(seed * 101 + k)
        deepest = [[] for _ in range(n_expeditions)]
        gear_gap = [[] for _ in range(n_expeditions)]
        gold_in = [[] for _ in range(n_expeditions)]
        deaths_at = {}
        reached_at = {}
        boss_kills = 0
        echoes_found = 0
        catchups = []
        first_returns = []
        trips = 0
        died_trips = 0
        for _ in range(n_careers):
            a = Adventurer(profile, rng, cap_upgrades, echoes)
            for e in range(n_expeditions):
                before = a.deepest
                log, haul, haul_gold = a.expedition()
                a.new_record = a.deepest > before
                trips += 1
                boss_kills += log["bosses"]
                if log["caught_up"] is not None:
                    catchups.append(log["caught_up"])
                    if log.get("first_return"):
                        first_returns.append(log["caught_up"])
                top = log["death_floor"] if log["died"] else log["floors"]
                for f in range(1, top + 1):
                    reached_at[f] = reached_at.get(f, 0) + 1
                if log["died"]:
                    died_trips += 1
                    deaths_at[log["death_floor"]] = deaths_at.get(log["death_floor"], 0) + 1
                gold_in[e].append(haul_gold + sum(item_value(*it) for it in haul))
                a.town(haul, haul_gold)
                deepest[e].append(a.deepest)
                avg_level = sum(lvl for _, lvl in a.gear.values()) / len(a.gear)
                gear_gap[e].append(avg_level - floor_item_level(max(a.deepest, 1)))
            echoes_found += a.echo_count

        def pct(xs, q):
            xs = sorted(xs)
            return xs[min(len(xs) - 1, int(q * len(xs)))]

        out[profile] = {
            "deepest_median": [statistics.median(x) for x in deepest],
            "deepest_p10": [pct(x, 0.1) for x in deepest],
            "deepest_p90": [pct(x, 0.9) for x in deepest],
            "gear_gap_median": [statistics.median(x) for x in gear_gap],
            "gold_median": [statistics.median(x) for x in gold_in],
            "death_rate_by_floor": {f: deaths_at.get(f, 0) / reached_at[f] for f in sorted(reached_at) if reached_at[f] >= 30},
            "trip_death_rate": died_trips / trips,
            "floors_per_trip_median": None,
            "bosses_per_trip": boss_kills / trips,
            "echoes_per_trip": echoes_found / trips,
            "caught_up_on_return": statistics.mean(catchups) if catchups else None,
            "fully_caught_up_share": (sum(1 for c in catchups if c >= 0.99) / len(catchups)) if catchups else None,
            "caught_up_first_return": statistics.mean(first_returns) if first_returns else None,
        }
    return out


# ============================================================================================

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--careers", type=int, default=150)
    ap.add_argument("--expeditions", type=int, default=40)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--no-temper", action="store_true", help="no blacksmith tempering (gear comes from drops only)")
    args = ap.parse_args()
    global TEMPERING
    TEMPERING = not args.no_temper
    results = {
        "par": par_curves(100),
        "careers": run_careers(args.careers, args.expeditions, args.seed, cap_upgrades=False),
        "careers_capped": run_careers(args.careers, args.expeditions, args.seed, cap_upgrades=True),
        "careers_echo": run_careers(args.careers, args.expeditions, args.seed, cap_upgrades=True, echoes=True),
        "settings": vars(args),
        "profiles": PROFILES,
    }
    with open(os.path.join(HERE, "results.json"), "w") as f:
        json.dump(results, f)
    for label in ("careers", "careers_capped", "careers_echo"):
      print("==", label)
      for name, c in results[label].items():
        print(f"{name:8s} deepest after {args.expeditions} trips: median {c['deepest_median'][-1]}  "
              f"(p10 {c['deepest_p10'][-1]}, p90 {c['deepest_p90'][-1]})  deaths/trip {c['trip_death_rate']:.0%}  "
              f"gear vs par {c['gear_gap_median'][-1]:+.1f}  echoes/trip {c['echoes_per_trip']:.2f}  "
              f"caught up on return {c['caught_up_on_return'] or 0:.0%}, first return after a record {c['caught_up_first_return'] or 0:.0%}")
    par = results["par"]
    for f in (1, 5, 10, 20, 30, 50, 75, 100):
        r = par[f - 1]["par"]
        print(f"floor {f:3d}: hits to kill a skeleton {r['hits_to_kill']:.1f}, boss {r['boss_seconds']:.0f}s, "
              f"hits to die {r['hits_to_die']:.1f} (boss slam {r['boss_hits_to_die']:.1f}), armour soaks {r['armor_soak']:.0%}")


if __name__ == "__main__":
    main()
