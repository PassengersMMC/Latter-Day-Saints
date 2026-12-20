# Finishing the port, then making it better

This is the working list. `PLAN.md` is the original long-range plan. This file tracks what's left to reach parity with the browser game, *Chapmanville 1863*, and the improvement passes that follow.

Each work package is sized for one agent and owns a set of files. Packages in the same phase can run in parallel.

## Where things stand (2026-12-18)

**Done**
- UE 5.9 project, with GAS, the player character, 25 weapons from the browser's data table, view models, ADS and scopes.
- Damage, hit zones and burn damage.
- The valley map: a 2 km landscape with three sub-levels.
  - Bentley Branch woods: the scan, trees, undergrowth and creek.
  - Chapmanville: the street, buildings and interiors.
  - Ground cover, plus wooded hills.
- Survival, first pass:
  - the Zouave shambler, with musket, bayonet, rise animation and death
  - waves of 3 + 1.75n
  - points per hit and a bounty per kill
  - health regeneration, wiping and a restart
  - a read-out for wave, points and health

**In progress**
- Performance pass and scalability presets.
- Hand grips redone from research, plus SMG and rocket ADS framing.

## Part A: finishing the port

### Phase P1: the Survival loop at parity
- **P1a. Wave rules in full** (`Game/LDSWaveDirector*`)
  - the browser's `waveList` mix: brutes from wave 3, wisps from wave 2, a hound pack every 5th wave, bees, ruffians, and the Rig every 10th
  - per-type HP scaling
  - town rise zones (`TW_RISE`) when players are in Chapmanville
  - lulls of 100 s, then 75 s
  - the muster bell to call the next wave early
- **P1b. Player state and interaction** ✅ done (new `Interaction/*`, added to the pawn by the game mode)
  - the F-to-interact component and its prompts
  - downed, death and revive between waves
  - three weapon slots: main, side arm, blade
  - walk 2.2 m/s and sprint 5.0 m/s, checked against the browser
- **P1c. HUD** (new `UI/*`)
  - crosshair, ammo, points pop-ups, hit and kill markers
  - damage direction, kill feed and interaction prompts
  - wave stamp and captions in the browser's style
  - The survival read-out moves here.

### Phase P2: the enemy roster
- **P2a. Ground enemies** (`Enemies/*`, base class from `LDSEnemy`)
  - Undead wolf / hound: pack, 34 HP
  - The Craftsman: 220 HP, tape-measure lash, grabs and throws
  - Ruffian: 520 HP, maul ground-crack
  - Captain and colonel: officer bosses
- **P2b. Flyers** ✅ done (`Enemies/*Flyer*`)
  - Wisp: 44 HP, ranged and strafing
  - Bee: 16 HP, flying swarm
  - Neither has a model; build them from the browser's procedural description as Niagara or mesh effects.
- **P2c. The Rig** (`Enemies/LDSRig*`)
  - the boss actor from `scan/rig`
  - eye weak points and armour
  - wire up the existing `LDSRigAttackComponent`: sound rings, marked strikes, fireballs, frenzy
  - boss health bar

### Phase P3: the world's interactables and economy
- **P3a. Buyables** ✅ done (`World/*`, placed into a new `L_Valley_Gameplay` sub-level)
  - 8 doors
  - 9 chalk wall-buys
  - the 6 perk drinks
  - the serpent's egg mystery box (950)
  - crates
  - All read from `SourceArt/Town/chapmanville_data.json`.
- **P3b. The fortified field in the woods** ✅ done
  - wire, the 12 breaches, planks that are torn off and nailed back (10 points each)
  - graves, obelisks, and the two pairs of pillar portals between the woods and the town
- **P3c. The forge, relics and drops** ✅ done (forge look overexposed: polish)
  - forge levels: +25% damage per level, finishes from Blued to Bentley gold
  - relics every 24 s
  - honey, the double-points coin, the gavel nuke

### Phase P4: completing the arsenal
- **P4a. Projectiles and radial damage:** ✅ done (FX fixes in progress) rocket, grenade launcher, crossbow bolts that pin, rail and plasma beams.
- **P4b.** ✅ flipbook FX done. Effects:** muzzle flashes, tracers, impact effects and decals, a flamethrower stream, shell ejection.
- **P4c. Attachments:** 7 gun slots and 3 blade slots, with gunsmith UI.
- **P4d. Third-person:** weapons on other players' bodies, plus the player body for co-op.

### Phase P5: audio
- **P5a.** Import the 7 MP3s.
- **P5b.** Re-create the browser's synthesised WebAudio sounds as WAV or MetaSounds: guns, musket, growls, bells, footsteps, ambience.
- **P5c.** Attenuation, interior reverb and music stings.

### Phase P6: modes and menus
- **P6a.** ✅ done. Main menu, mode select and pause menu, plus settings: scalability presets, sensitivity, FOV, key rebinding.
- **P6b. Campaign: "The gold of Bentley Branch".** ✅ done
  - 4 chapters and 20 waves, with bosses at waves 5 and 20
  - story captions, and the Euclid's-47th clue dig
  - the ending choice
- **P6c.** ✅ done. Face the Rig, and Among monsters.
- **P6d.** ✅ done. Explore and the scenic walks: the "33 degrees" walk and the three lighting studies.

### Phase P7: multiplayer
- **P7a.** Listen-server co-op for 1–4 players: replication audit of enemies, waves, economy and weapons.
- **P7b.** PvP: Duel and Gun game (an 11-weapon ladder ending on the knife).
- Steam and EOS are deferred (owner, 2026-12-18).

### Phase P8: progression ✅ done
- XP through the 33 degrees, 14 achievements and a local leaderboard, all saved to disk.

### Phase P9: atmosphere ✅ done (thunder sound, landscape wetness still to do)
- Time of day and weather: golden hour, night, dawn, storm, rain and lightning.
- The red mist (`#cc0f0f`).
- River and waterfall.
- Town navigation for enemies: a navmesh in place of the browser's nav grid.

## Part B: improving the game and finding bugs

### Phase I1: automated playtest harness
- **Scripted PIE bots** that play a whole Survival match: move, shoot, buy, use doors, die, restart. They log every `Error`, `Ensure` and Python failure, and take timed screenshots.
- **Map sanity scans:**
  - a grid of traces over the whole valley to find fall-through holes and spawns inside geometry
  - stuck-enemy detection: no progress for 10 s
- **Performance captures** at fixed points, on every run.

### Phase I2: bug hunts by system
Each sweep is: run the harness, triage, fix, re-run.
- weapons: every gun, hip and ADS, reloads, switching
- enemies: AI stuck, hit zones, deaths
- world: collision, doors, interactables
- UI
- save/load and settings

### Phase I3: feel and balance
- Time-to-kill, the wave difficulty curve and economy pacing, against the browser's numbers.
- Recoil, ADS, sway and footsteps.
- Enemy readability: silhouettes, telegraphs, audio cues.

### Phase I4: visual and performance polish
- Scan-ground smoothing, far-tree impostors and the town's dark faces.
- LODs and HLOD.
- PSO precompile against stutter.

### Phase I5: packaging ✅ (Development build, 1.6 GB, see docs/packaging.md)
- Cook and package a Windows build, then fix cook errors.
- Smoke-test the packaged game for shipping-only bugs, such as console commands and editor-only paths.

## Working rules for agents
- **Editor lock:** one Unreal process at a time, builds included.
  ```
  until mkdir Saved/.editor_lock; do sleep 15; done; <run>; rmdir Saved/.editor_lock
  ```
- **Builds:** if a build fails in files you don't own, wait and retry. Never "fix" another package's files.
- **Unattended runs:** survival does not auto-start under `-unattended`. Start it with `LDSWaves start`.
- **Commits:** the lead commits at checkpoints. Agents don't commit.
