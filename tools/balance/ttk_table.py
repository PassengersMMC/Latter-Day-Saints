"""Balance tables from Data/*.csv (the browser's numbers). Prints Markdown; docs/balance.md embeds the output.
   python tools/balance/ttk_table.py [ttk|waves|economy]  (default: all)"""
import csv, json, math, os, sys
D = os.path.join(os.path.dirname(__file__), "..", "..", "Data")
W = {r["Name"]: r for r in csv.DictReader(open(os.path.join(D, "weapons.csv")))}
E = {r["Name"]: r for r in csv.DictReader(open(os.path.join(D, "enemies.csv")))}
f = lambda r, k: float(r[k] or 0)

def hp(t, wave):
    base = f(E[t], "HP")
    if t == "ruffian": return base * (1 + wave / 15)
    if t == "rig": return base
    return base * (1 + 0.04 * wave)

def kill(wk, t, wave, head=False):
    """(shots, seconds) to kill with every pellet landing on the chest (or head)."""
    w = W[wk]; dmg = f(w, "Damage") * max(1, int(f(w, "Pellets")))
    if head: dmg *= f(w, "HeadMultiplier") or 2
    if dmg <= 0: return None
    need = hp(t, wave); shots = math.ceil(need / dmg - 1e-9)
    mag = int(f(w, "Magazine")) or 10**9; rel = f(w, "ReloadEffective"); rate = f(w, "Rate")
    t_sec = (shots - 1) * rate + (shots - 1) // mag * rel
    return shots, t_sec

def ttk():
    print("| Weapon | Dmg x pellets | Rate s | Mag | Reload s | Sustained DPS | Shambler w1 | Shambler w10 | Brute w10 | Ruffian w10 | Captain w10 | Colonel w10 | Brute head w10 |")
    print("|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for k, w in W.items():
        if w["Kind"] in ("melee",) and False: continue
        d = f(w, "Damage"); p = max(1, int(f(w, "Pellets"))); rate = f(w, "Rate"); mag = int(f(w, "Magazine")); rel = f(w, "ReloadEffective")
        cyc = (mag * rate + rel) if mag else rate
        dps = d * p * (mag if mag else 1) / cyc
        cells = []
        for t, wave, head in (("shambler", 1, False), ("shambler", 10, False), ("brute", 10, False), ("ruffian", 10, False), ("captain", 10, False), ("colonel", 10, False), ("brute", 10, True)):
            r = kill(k, t, wave, head); cells.append(f"{r[0]} / {r[1]:.1f}s" if r else "-")
        print(f"| {k} | {d:g} x {p} | {rate:g} | {mag or '-'} | {rel:g} | {dps:.0f} | " + " | ".join(cells) + " |")
    print("\nCells are `shots / seconds` (every pellet on the chest; the last shot's own delay isn't counted; head row uses the weapon's head multiplier). Shambler 60 hp, brute 220, ruffian 520, captain 900, colonel 2400 at wave 0; HP x (1 + 0.04 wave), ruffian x (1 + wave/15).")

def waves():
    print("| Wave | Monsters in the queue | Shambler | Wisp | Brute | Hounds | Bees | Ruffians | Rig | Alive cap | HP x | Speed x | Ruffian HP | Brute HP | Bounty total | Hit points ~ |")
    print("|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|")
    for n in (1, 2, 3, 5, 8, 10, 15, 20, 25, 30):
        base = round(3 + n * 1.75 + 1e-9)
        pb = min(0.4, 0.15 + n * 0.013) if n >= 3 else 0
        pw = max(0, 0.36 - pb) if n >= 2 else 0
        brute, wisp = base * pb, base * pw; sham = base - brute - wisp
        hounds = min(12, 3 + n // 5 * 2) if n % 5 == 0 else 0
        bees = min(6, 1 + n // 2); ruff = min(3, n // 5) if n % 5 == 0 else 0; rig = 1 if n % 10 == 0 else 0
        total = base + hounds + bees + ruff + rig
        cap = min(22, 5 + min(7, n))
        bounty = sham * 60 + wisp * 80 + brute * 130 + hounds * 60 + bees * 30 + ruff * 250 + rig * 600
        hits = (sham * hp("shambler", n) + wisp * hp("wisp", n) + brute * hp("brute", n) + hounds * hp("hound", n) + bees * hp("bee", n) + ruff * hp("ruffian", n)) / 3
        print(f"| {n} | {total:.0f} | {sham:.1f} | {wisp:.1f} | {brute:.1f} | {hounds} | {bees} | {ruff} | {rig} | {cap} | {1 + 0.04 * n:.2f} | {1 + min(0.5, 0.02 * n):.2f} | {hp('ruffian', n):.0f} | {hp('brute', n):.0f} | {bounty:.0f} | {hits:.0f} |")
    print("\nExpected counts use the browser's pick table (brute if r < min(.4, .15 + .013 n) from wave 3, else wisp if r < .36 from wave 2, else shambler). Hit points are round(damage/3) per hit, so about hp/3 for the wave if nothing is wasted.")

def economy():
    print("| Item | Cost | Wave-1 kills of shamblers to afford it |")
    print("|---|---|---|")
    items = []
    for r in csv.DictReader(open(os.path.join(D, "wall_buys.csv"))): items.append((f"Wall: {r['WeaponName']}", float(r["Cost"])))
    for r in csv.DictReader(open(os.path.join(D, "perks.csv"))): items.append((f"Perk: {r['DisplayName']}", float(r["Cost"])))
    doors = json.load(open(os.path.join(D, "doors.json")))["doors"]
    for k, v in doors.items(): items.append((f"Door: {v['name']}", float(v["cost"])))
    for n, c in sorted(items, key=lambda x: x[1]): print(f"| {n} | {c:.0f} | {c / (60 + 60 / 3 * 1.04):.0f} |")
    print("\nA shambler pays 60 for the kill plus about 20 for the hit points (60 hp / 3). Start with 500 points; boarding a breach pays 10 a plank.")

what = sys.argv[1] if len(sys.argv) > 1 else "all"
if what in ("ttk", "all"): ttk(); print()
if what in ("waves", "all"): waves(); print()
if what in ("economy", "all"): economy()
