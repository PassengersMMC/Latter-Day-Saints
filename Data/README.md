# Gameplay data from the browser game

These tables come from `src/main.js` in the browser game (10,558 lines; the `main.before-*.js` backups were ignored). Enemy display names come from `src/hud.js:174`. The table values were not typed in by hand. A script evaluated the source's literal objects (`GUNS`, `ATT`, `MOBS`, `RELICS`, `PERKS`, `DEGREES`, `ACH`, `STORY`, `SITE` and others) and copied them out. Rules that are written as code (formulas, timings, effects) were copied by hand from the lines given in each file's `_source`.

**Units are the browser's own: metres, seconds, metres/second, hit points and points. Nothing has been converted to Unreal units (centimetres).** Multiply distances and speeds by 100 when you import them. Times of day are in hours on a 0–24 clock. Colours are sRGB hex.

## Files

- `weapons.json` / `weapons.csv`: 25 weapons (key, name, slot, kind, damage, pellets, rate, auto, magazine, raw and effective reload, spread, range, ADS zoom, head multiplier, melee reach, projectile speed, splash, sound, allowed attachments, view-model parameters), plus the damage, rate, magazine, reload and spread formulas. `main.js:4108-4134`
- `attachments.json` / `attachments.csv`: 26 attachments (slot, forge level that unlocks it, fx multipliers, fit rule, compatible weapons). `main.js:4894-4942`
- `enemies.json` / `enemies.csv`: 9 monster types (shambler, hound, wisp, brute, ruffian, bee, rig, captain, colonel), with HP scaling, bounty, AI ranges, Rig attacks and the Craftsman's braces (LASH). `main.js:5695-5703, 7494-7495, 7647, 7905-7988`
- `perks.json` / `perks.csv`: 6 drinks (cost, effect). `main.js:8125-8137`
- `relics.json` / `relics.csv`: 9 relics (duration, effect) and their spawn rules. `main.js:8042-8114`
- `wall_buys.json` / `wall_buys.csv`: 9 chalk-wall weapons (cost, building, door), plus the mystery box (the serpent's egg, 950 points). `main.js:6806, 6881, 6959-7004, 7333-7340, 8133, 8298-8303`
- `doors.json`: 8 buyable doors (2 on the Chapman house, 6 hall doors). `main.js:6805, 6959-7004, 7253-7258`
- `bounties.json`: kill bounties (9 explicit, with a default of 60 for the rest), points per hit, streaks, boarding, PvP kills, starting points, drops. `main.js:6301, 5149-5153, 9942-9989`
- `forge.json`: cost formula (3000 + 1500 × level), damage and magazine scaling, 10 finishes, attachment unlock levels. `main.js:9515-9551`
- `degrees.json`: 33 degrees, 6 bodies, XP formula `round(350·(lv−1)^1.75)` and the XP needed for each degree. `main.js:3068-3081, 9487-9488`
- `achievements.json`: 14 achievements, each with a structured condition and the original condition code. `main.js:9489-9496`
- `waves.json`: survival wave composition (`waveList`), campaign composition (`storyList`), spawn timings and caps, and boss, monsters and bee spawning. `main.js:7526-7534, 7566-7574, 7900-7915`
- `hit_zones.json`: body-zone multipliers, player hit boxes, monster hit boxes (as fractions of radius and height), Rig eye rules. `main.js:5049, 5064-5073, 5081-5095`
- `player.json`: health, regen, walk/sprint, jump and gravity, eye height, aiming, respawn, difficulty. `main.js:1640-1641, 1808-1836, 8135, 8885-8900, 9986, 10111`
- `modes.json`: the 5 modes plus the campaign, kill goal, slots and the 11-step gun-game ladder. `main.js:4135-4137, 8964-8975, 9645-9652`
- `campaign.json`: 4 chapters (waves, time of day, weather, boss, narration), the 2 town clue numbers, the survey and its 8 dig sites (feet, positions, conditions, rewards), and the winning numbers. `main.js:7344-7357, 7425-7441, 7500-7552`

## Ambiguities and runtime-only behaviour

1. **Reload time.** The table's `rel` is not the time used in play. `relTime` multiplies it by 0.65 (`main.js:8137`); both values are kept. The gunsmith stats panel shows the raw `rel` without the 0.65 (`main.js:9220`), so the menu and actual play disagree.
2. **Spread** is not an angle. Each component of the unit aim vector gets ±spread uniform noise, and the vector is then renormalised (`main.js:5669-5671`). For small values it is roughly radians.
3. **Pellet damage.** `damage` is per pellet. The stats panel shows `dmg × pellets` (`main.js:9219`).
4. **Default values left out of `GUNS`** were filled in from code: range 130 (`5672`), ADS zoom 0.8 (`10164`), head multiplier `BODY.head` = 2 (`5683`). Flags in the JSON (`rangeIsDefault`, `headMultiplierIsDefault`) mark the filled-in values. Rockets and grenades skip body zones and use splash only.
5. **Status effects are code, not table fields:**
   - Ray slow: 3.5 s at 0.4× on monsters; 3 s at 0.5× on players (`5157, 9033, 1815`).
   - Bleed: plain bullets only, not on undead or the Rig (`5158-5164`).
   - Flame "burn" (2.2 s, `5683`) and ground fire (`5498`) are visual only and do no damage.
6. **Captain and colonel** are built by spreading `MOBS.shambler` (`7494-7495`). The CSV has the resolved values, and `DerivedFrom` names the source.
7. **The Rig** has both `ranged: 1` and `wave: 1`. The `T.wave` branch runs first, so it never throws fireballs (`7968-7983`). It alternates shockwave and ground strike. Strike damage 32 and radius 3.35 are hard-coded (`5732, 5765`); shockwave damage is `MOBS.rig.dmg`.
8. **Monster HP is scaled when the monster spawns**, using the current wave, or the peer count for the Rig (`6295`). Speed is scaled every frame by wave (`7940`).
9. **Kill bounty fallback.** Shambler and hound have no entry in the bounty table and fall back to `|| 60` (`6301`).
10. **The cap dig awards 33** (`7432`), but 33 is not one of the winning numbers `[9, 15, 27, 36, 45]` (`7518`, `7469`). It is a decoy. The "wall" dig site sits at 43.5 ft although its label says 45 ft (`7353`).
11. **Relics depend on `ITEMS`.** A relic spawns only if the Objects library (`window.__ITEMS__`, `main.js:2613`) has an item with the same key (`8093`). Which relics actually appear depends on content outside these tables.
12. **Perk and relic effects are spread through the code** (fire, takeDamage, updateWalk, magOf, relTime, the regen line). They are written here as `effect` objects with line references. The perk and purplestone speed multipliers are combined and then capped at 1.7× (`1815`).
13. **Difficulty** (0.6, 1 or 1.5) multiplies only damage that has no `from` player and is not self-inflicted (`8887`). That includes monster attacks, Rig strikes, brace landings and the 55-damage wall dig.
14. **Door and wall-buy positions use local frames.** Chapman house doors are in house coordinates (`6805`). Hall positions are in the town frame, and `TOWN.ox`/`TOWN.oz` are added at runtime. Hall wall-side codes are `R`, `L` and `F`; anything else, including `'B'`, falls through to the back wall (`6931`).
15. **Randomised at runtime, so only the rules are stored:**
    - Mystery-box pool: every gun except the ones you carry and the trowel (`8298-8299`).
    - Which 4 of the 6 perks are placed (`8260`).
    - Relic and monster spawn positions.
    - Wave rolls.
16. **LASH times are seconds since the throw started.** The comment says "three to seven metres", but the code uses `min: 4, max: 9` (`7638` vs `7647`). The data follows the code.
17. **`campaign.json` time of day** is in hours. `sceneSet.time` is treated as an hour elsewhere: `h > 7 && h < 19` is daylight (`5229`).
18. **Forge has no level cap** (`9544-9551`). The magazine bonus stops at +100%, and the finish stays "Bentley gold" past level 10. The damage bonus keeps growing by 0.25 per level.
19. **Some anchors in the brief were off.** LASH is at 7647 (its comment block starts at 7638), ATT at 4896 and the attachment slot lists at 4894. The other anchors were within a line or two.

## Port changes (deliberate differences from the browser game)

- **Flamethrower burn deals damage.** Flame hits set the target alight for `BurnDuration` seconds at `BurnDps`: the flamethrower burns for 2.2 s at 10 damage per second, ticking every 0.25 s. A new hit refreshes the timer rather than stacking. In the browser game the burn was visual only. The new columns in `weapons.csv` are `BurnDuration`, `BurnDps`, `SlowDuration` and `SlowSpeedFactor`.
- **The Rig uses its ranged attack.** It cycles shockwave → marked strike → fireball volley. In the browser game its ranged flag was never used.
- **The Rig's strike values are editable.** Its strike radius and damage are now properties of `ULDSRigAttackComponent` instead of hard-coded numbers.
- **Frenzied Rig strikes everyone.** When frenzied, the Rig marks a strike under every player.
- **Rig armour stops everything except its eyes**, including explosions.

The same notes are recorded in `_portChanges` in `weapons.json` and `enemies.json`.
