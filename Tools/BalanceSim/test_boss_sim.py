"""Tests for boss_sim.py.   Run:  python3 -m unittest test_boss_sim   (from Tools/BalanceSim, about 20 s)

The data check re-dumps the bosses from the logic-test binary when it has been built
(Tools/LogicTests: python3 -c "import run_tests; g,i=run_tests.prepare(); run_tests.build(g,i)") and fails if
data/bosses.json is stale; without the binary that one test is skipped.
"""
import copy
import json
import math
import os
import random
import subprocess
import tempfile
import unittest

import boss_sim as b

HERE = os.path.dirname(os.path.abspath(__file__))
BINARY = os.path.join(HERE, "..", "LogicTests", "build", "delve_tests")
VENOMOUS = b.VARIANTS.index("Venomous")
ANCIENT = b.VARIANTS.index("Ancient")


class BossData(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = b.load_bosses()

    def test_every_pairing_is_there(self):
        bosses = self.data["bosses"]
        self.assertEqual(len(bosses), 250)
        self.assertEqual({(x["archetype"], x["variant"]) for x in bosses}, {(a, v) for a in range(25) for v in range(10)})
        self.assertEqual(len({x["name"] for x in bosses}), 250)
        for x in bosses:
            self.assertTrue(x["name"].endswith("the " + b.VARIANTS[x["variant"]]), x["name"])
            self.assertTrue(x["attacks"], x["name"])
            for s in x["summons"]:
                self.assertLess(s, len(self.data["regulars"]))

    def test_ancient_is_the_variant_the_tables_say(self):
        # EnemyCatalog BuildVariants (tuned December 2026): the Ancient has 1.3x health, 1.0x damage, 1.2x
        # stagger threshold and 1.1x slower windups, against the Gilded variant's plain 1.0s.
        gilded = b.VARIANTS.index("Gilded")
        for a in range(25):
            plain, ancient = self.data["bosses"][a * 10 + gilded], self.data["bosses"][a * 10 + ANCIENT]
            self.assertAlmostEqual(ancient["health"] / plain["health"], 1.3, places=3)
            self.assertAlmostEqual(ancient["damage"] / plain["damage"], 1.0, places=3)
            self.assertAlmostEqual(ancient["stagger"] / plain["stagger"], 1.2, places=3)
            for pa, aa in zip(plain["attacks"], ancient["attacks"]):
                self.assertAlmostEqual(aa["windup"] / pa["windup"], 1.1, places=3)

    def test_variant_element_overrides_the_archetype(self):
        # Elemental variants replace every attack's element; the four plain variants keep the archetype's.
        fire = b.ELEMENTS.index("Fire")
        for a in range(25):
            for at in self.data["bosses"][a * 10]["attacks"]:              # the Smouldering
                if at["kind_name"] not in ("Blink", "Summon"):
                    self.assertEqual(at["element"], fire)
            plain = [at["element"] for at in self.data["bosses"][a * 10 + ANCIENT]["attacks"]]
            self.assertEqual(plain, [at["element"] for at in self.data["bosses"][a * 10 + b.VARIANTS.index("Gilded")]["attacks"]])

    @unittest.skipUnless(os.path.exists(BINARY), "logic tests not built")
    def test_committed_data_matches_the_cpp(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "bosses.json")
            subprocess.run([BINARY, "--bosses", path], check=True, capture_output=True)
            with open(path) as fresh, open(b.DATA) as committed:
                self.assertEqual(json.load(fresh), json.load(committed),
                                 "data/bosses.json is stale: rerun delve_tests --bosses Tools/BalanceSim/data/bosses.json")


class Mechanics(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.data = b.load_bosses()

    def attack(self, kind, **kw):
        a = dict(kind=b.KINDS.index(kind), kind_name=kind, windup=1.0, recover=1.0, min_range=0.0, max_range=300.0,
                 hit_range=300.0, damage=1.0, count=1, duration=0.0, weight=1.0, element=0)
        a.update(kw)
        return a

    def test_invulnerability_caps_multi_shot_attacks(self):
        self.assertEqual(b.landed_hits(self.attack("Nova", count=20)), 1.0)
        self.assertEqual(b.landed_hits(self.attack("Volley", count=9)), 1.0)
        self.assertEqual(b.landed_hits(self.attack("Blink")), 0.0)
        self.assertEqual(b.landed_hits(self.attack("Summon", count=5)), 0.0)
        # 40 shots over 1.2 s can land at most 4 times, one every 0.3 s.
        self.assertAlmostEqual(b.landed_hits(self.attack("Barrage", count=40, duration=1.2)), 4.0)
        self.assertAlmostEqual(b.landed_hits(self.attack("Barrage", count=8, duration=1.6)), 8 * b.MODEL["barrage_hit"])
        self.assertGreater(b.landed_hits(self.attack("Spiral", count=2, duration=3.0)),
                           b.landed_hits(self.attack("Spiral", count=1, duration=3.0)))

    def test_duels_are_reproducible(self):
        boss = self.data["bosses"][37]
        one = [b.Duel(boss, self.data["regulars"], 10, "Average", random.Random(5), 8).run() for _ in range(3)]
        two = [b.Duel(boss, self.data["regulars"], 10, "Average", random.Random(5), 8).run() for _ in range(3)]
        self.assertEqual(one, two)

    def threat_of(self, boss, n=60, floor=10, ahead=8):
        rng = random.Random(11)
        duel = b.Duel(boss, self.data["regulars"], floor, "Average", rng, ahead)
        runs = [duel.run(immortal=True) for _ in range(n)]
        return sum(r["taken"] for r in runs) / n, sum(r["seconds"] for r in runs) / n, runs

    def test_immortal_fights_always_finish(self):
        for boss in self.data["bosses"][::25]:
            _, _, runs = self.threat_of(boss, n=5)
            self.assertTrue(all(r["won"] and not r["timeout"] for r in runs), boss["name"])

    def test_harder_bosses_score_harder(self):
        boss = self.data["bosses"][VENOMOUS]
        taken, seconds, _ = self.threat_of(boss)
        tougher = dict(boss, health=boss["health"] * 1.5)
        t2, s2, _ = self.threat_of(tougher)
        self.assertGreater(s2, seconds * 1.3)
        self.assertGreater(t2, taken * 1.25)
        harder = dict(boss, damage=boss["damage"] * 1.5)
        t3, s3, _ = self.threat_of(harder)
        self.assertGreater(t3, taken * 1.3)

    def test_fire_burns_through_armour(self):
        # Same boss, same hits: the fire version's burn ticks unarmoured damage on top.
        boss = copy.deepcopy(self.data["bosses"][b.VARIANTS.index("Gilded")])    # Bone Colossus, no element
        burning = copy.deepcopy(boss)
        for at in burning["attacks"]:
            at["element"] = b.ELEMENTS.index("Fire")
        self.assertGreater(self.threat_of(burning)[0], self.threat_of(boss)[0] * 1.15)

    def test_staggers_cut_fights_short(self):
        boss = self.data["bosses"][VENOMOUS]
        _, seconds, _ = self.threat_of(boss)
        _, easy_to_stagger, _ = self.threat_of(dict(boss, stagger=40.0))
        self.assertLess(easy_to_stagger, seconds * 0.9)

    def test_longsword_light_combo_cannot_outpace_the_stagger_drain(self):
        # A finding the report relies on: the meter drains 15% of the threshold a second, and the longsword's
        # light combo fills it more slowly than that even at a skilled player's uptime, so only parries
        # stagger a boss (threshold 160 x variant) with it.
        duel = b.Duel(self.data["bosses"][VENOMOUS], self.data["regulars"], 20, "Skilled", random.Random(1), 14)
        self.assertLess(duel.hit_rate * duel.stagger_per_hit, 0.15 * 160.0)

    def test_more_gear_is_easier(self):
        boss = self.data["bosses"][VENOMOUS]
        self.assertLess(self.threat_of(boss, ahead=15)[0], self.threat_of(boss, ahead=5)[0])


class Analysis(unittest.TestCase):
    def rows(self, threat):
        return [{"id": a * 10 + v, "archetype": a, "variant": v, "taken": threat(a, v), "win_rate": 1.0,
                 "name": f"{a}/{v}", "title": str(a)} for a in range(25) for v in range(10)]

    def test_outliers_are_measured_from_the_median(self):
        rows = self.rows(lambda a, v: 1.0)
        rows[17]["taken"] = 1.5
        rows[42]["taken"] = 0.6
        med, out = b.flag_outliers(rows)
        self.assertEqual(med, 1.0)
        self.assertEqual([r["id"] for r in out], [17, 42])

    def test_pairings_that_fit_archetype_times_variant_are_not_odd(self):
        rows = self.rows(lambda a, v: (0.5 + a / 25) * (0.8 + v / 20))
        b.flag_outliers(rows)
        self.assertEqual(b.pairing_residuals(rows), [])
        for r in rows:
            self.assertAlmostEqual(r["pairing_residual"], 1.0, places=9)
        rows = self.rows(lambda a, v: (0.5 + a / 25) * (0.8 + v / 20) * (1.6 if (a, v) == (7, 3) else 1.0))
        b.flag_outliers(rows)
        odd = b.pairing_residuals(rows)
        self.assertEqual(odd[0]["id"], 73)
        self.assertGreater(odd[0]["pairing_residual"], 1.4)

    def test_rank_correlation(self):
        xs = [0.3, 1.2, 0.9, 2.0, 1.1]
        self.assertAlmostEqual(b.rank_correlation(xs, xs), 1.0)
        self.assertAlmostEqual(b.rank_correlation(xs, [-x for x in xs]), -1.0)

    def test_tuning_scales_only_what_it_names(self):
        data = b.load_bosses()
        before = copy.deepcopy(data)
        b.apply_tuning(data, {"archetypes": {"Headsman": {"health": 0.5}}, "variants": {"Ancient": {"stagger": 2.0}}})
        for old, new in zip(before["bosses"], data["bosses"]):
            self.assertAlmostEqual(new["health"], old["health"] * (0.5 if old["title"] == "Headsman" else 1.0))
            self.assertAlmostEqual(new["stagger"], old["stagger"] * (2.0 if old["variant"] == ANCIENT else 1.0))
            self.assertEqual(new["damage"], old["damage"])

    def test_proposed_tuning_names_real_bosses(self):
        with open(os.path.join(HERE, "proposed_tuning.json")) as f:
            tuning = json.load(f)
        titles = {x["title"] for x in b.load_bosses()["bosses"]}
        self.assertLessEqual(set(tuning["archetypes"]), titles)
        self.assertLessEqual(set(tuning["variants"]), set(b.VARIANTS))


if __name__ == "__main__":
    unittest.main()
