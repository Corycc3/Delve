"""Turns results.json into the four data files the balance report reads (data/*.json).
Each file carries the simulator's own code, so the numbers can be checked and rerun."""
import json, os
HERE = os.path.dirname(os.path.abspath(__file__))
res = json.load(open(os.path.join(HERE, "results.json")))
code = open(os.path.join(HERE, "balance_sim.py")).read()
s = res["settings"]
run = f"python3 balance_sim.py --careers {s['careers']} --expeditions {s['expeditions']} --seed {s['seed']}"
meta = [{"label": "balance_sim.py", "value": code, "type": "code", "lang": "python"},
        {"label": "Run", "value": run}]
os.makedirs(os.path.join(HERE, "data"), exist_ok=True)

def write(name, rows):
    with open(os.path.join(HERE, "data", name), "w") as f:
        json.dump({"rows": rows, "meta": meta}, f)

par = []
for r in res["par"]:
    row = {"floor": r["floor"], "par_level": r["par_level"]}
    for k in ("par", "behind3", "ahead3"):
        for m, v in r[k].items():
            row[f"{m}_{k}"] = round(v, 3)
    par.append(row)
write("par_curves.json", par)

RULES = {"careers": "Before the cap", "careers_capped": "Capped at floor + 2", "careers_echo": "Cap + echo drops"}
careers, deaths, summary = [], [], []
for key, rules in RULES.items():
    for prof, c in res[key].items():
        for e in range(len(c["deepest_median"])):
            careers.append({"rules": rules, "profile": prof, "expedition": e + 1,
                            "deepest_median": c["deepest_median"][e], "deepest_p10": c["deepest_p10"][e],
                            "deepest_p90": c["deepest_p90"][e], "gear_vs_par": round(c["gear_gap_median"][e], 2)})
        for f, rate in c["death_rate_by_floor"].items():
            deaths.append({"rules": rules, "profile": prof, "floor": int(f), "death_rate": round(rate, 4)})
        summary.append({"key": f"{rules}|{prof}", "rules": rules, "profile": prof,
                        "deepest_final": c["deepest_median"][-1], "trip_death_rate": round(c["trip_death_rate"], 4),
                        "gear_vs_par_final": round(c["gear_gap_median"][-1], 1), "bosses_per_trip": round(c["bosses_per_trip"], 2),
                        "echoes_per_trip": round(c.get("echoes_per_trip", 0), 3),
                        "caught_up_on_return": round(c.get("caught_up_on_return") or 0, 3),
                        "caught_up_first_return": round(c.get("caught_up_first_return") or 0, 3)})
write("careers.json", careers)
write("deaths.json", deaths)
write("summary.json", summary)
print(len(par), len(careers), len(deaths), len(summary))
