# The two maps: L_Woods and L_Town

The browser game (`C:\Users\Admin\.t3\scratch\2026-12-11-4-18-2026-glb-t3-e9825c86`, source `src/main.js`, shipped as `woods.html`) has two *sites*,
Bentley Branch (the wood, with the fortified field) and Chapmanville (the town). The first Unreal port put both, and a 2 km scanned valley
heightmap, in one map, `L_Valley`: the wood stood on a hillside and the town 420 m down the valley. That was wrong on both counts. The wood is a
flat field; and the two are different places the pillars carry you between. `L_Woods` and `L_Town` are the two maps.

Line numbers below are `src/main.js` in the browser folder.

## What the browser does

### Ground of the wood (Bentley Branch)

| What | Where |
|---|---|
| The ground is a height grid, `src/site.json` `grid`: `x0 = -50, z0 = -55, cs = 0.5`, `nx = 200, nz = 220` cells, int16 centimetres. So **100 m x 110 m**, x -50..50, z -55..55 | `setupGrid` 270-279, `sampleGrid` 297-301, `baseY` 302 |
| It is **flat**: -2.3 m everywhere but the scan's lumps and the cut of Bentley Branch (range -3.84 .. +0.36 m, 5 % of the cells are scanned). Outside the grid `sampleGrid` clamps, so the ground simply carries on flat at -2.3 m | measured from site.json |
| Terrain mesh = the grid, drawn 5 cm under H; a flat skirt ring (r 48..110 m) at `H[0] - 0.07`; then "the valley the wood lies in": mountains standing all round, three ridge lines at ~197, ~332 and ~535 m (`mh(r, a)`), rising from r = 118 m, dark with forest, ~8000 far trees on them | `buildTerrain` 585-651 |
| The scan (`scan/scan.glb`, ~25 x 44 m at the origin) is drawn on top; its melted foliage and trunks are thrown away and the trees regrown | `buildScan` 414 |
| Walk bounds: the box x +-58, z +-64; with the fort up x +-49.3, z +-55.3 | 1857 |
| Shots/projectiles leave play past x +-78, z +-84 | `shotOut` 6434 |

### What is on it

| What | Where |
|---|---|
| Trees: `layout.json` (7 live trees in the scan) + undergrowth: bare shrubs, mountain laurel, ferns | `buildUnder` 1341 |
| **The fort** (only while there are monsters to hold off: `fortOn = playing() && withMobs()`): a field **hx = 50, hz = 56 m** ringed by a timber-post and four-strand barbed-wire fence, spiked logs set out in front, **12 breaches** (three to each side at -0.62, 0, +0.62 of the half length) each a timber frame with a lamp, the emblem and **5 planks**; dry grass tufts; **graves** in four rows outside the wire (5, 8.2, 11.4, 14.6 m out) with lanes before the breaches; shot-stripped trees at 1.3-1.5x the field; **4 obelisks** in the corners (hx-4, hz-4) | `fortBuild` 6312-6395 |
| **4 pillar pairs** (`FORT.portals`): woods 0 (-30, -22), 1 (30, 26), 2 (-28, 32), 3 (28, -32). Pairs 0 and 1 lead to the town; 2 and 3 to each other. Each pair stands on a 3.4 m chequered mosaic, two lathed columns +-0.95 m with brass globes, a shimmering veil | 6384-6392 |
| Muster bells beside woods pairs 0 and 1 (`bellPost` 2.6 m along each pair's face) | 7080 |
| Spawn: a mob rises *outside the wire*, 4-10 m out and up to 4.5 m along, near one of the four breaches nearest the player, then tears the planks off one by one and climbs through (`gateStep`); flyers and the Rig rise 5-21 m round (4, 2) m | `mobSpawn` 7481-7487, `gateStep` 6406 |
| Player start: walk mode (2.6, -13.5) m; survival respawns a player in the wood at (4, 2) + 9..17 m, within x +-30, z +-38 | `walk` 1640, `spawn` 8876-8883 |

### The town

| What | Where |
|---|---|
| Built only when a survival game is on (`want = playing() && GAME.mode === 'survival'`) | `townFrame` 7156 |
| It is **another site in the same scene, 420 m east** (`TOWN = { ox: 420, oz: 0 }`, `townAt(x) = x > 200`); ground = `twSurf` (bench at y = 0, bank, river bed -2.9 .. -4.6 m) + `hill(x, z)`; the river is a plane at y = -3.22 m, z = -82 | `TOWN` 6426, `buildTown` 6603, ground 6714-6735, `twSurf` 6451 |
| Two pillar pairs, town-local (-39.5, 4) and (-9, -57.5), each paired with the woods pair of the same index; a muster bell by each woods pair and one in the square (5.6, 9.4) | 7071-7080 |
| Survival **starts in the town**: `spawn()` at wave 0 puts you in the square at `townSpot([[-3, 10, 3, 13]])` facing the house; later respawns use `TW_STREET` | `spawn` 8876-8878 |
| Enemies rise from the town's own zones (`TW_RISE`) | `mobSpawn` 7483, `TW_RISE` 6592 |

### Lighting

The browser lights both from one sky: time of day, weather and fog are global scene settings (`sceneSet.time`, `weather`, `fog`;
`climate.mjs`, `lighting.js`, `townLighting.js` for the lamps and windows). The town and the wood don't change the sky; the town adds its
lamps (two lights follow the nearest lamps). So both Unreal maps take the same director (`ALDSAtmosphereDirector`) and its presets.

### How the browser switches between them: a **seamless teleport inside one scene**

* `fortFrame` (6414-6421): when a player (`PV.alive`, walk mode) comes within 0.85 m of a pillar pair, and the pillars are open, they are put
  1.7 m in front of the partner pair, facing out, with a bell chime and a puff of light, and the caption "Chapmanville" /
  "Bentley Branch" / "Between the pillars". Nothing is reloaded.
* The pillars are open only in a lull: `portalsOpen = GAME.mode !== 'survival' || !!GAME.lull` (7480). Between pairs 0/1 and the town they are
  also shut in any mode but survival ("The way is shut").
* Because it is one scene, **everything carries over**: points, guns, perks, forge levels, the wave counter and the lull timer. The next wave
  rises wherever you are standing (`mobSpawn` tests `townAt(walk.pos.x)`); a story game nags you to the right site
  (`storySite` 7479: waves 1-10 in the town, 11-20 in the wood).

## What we built

The user wants two separate maps, so the teleport becomes a **map change that carries the run** (below). The browser's behaviour (one scene)
is reproduced in every way a player can observe: same pillars, same lull rule, same captions, nothing lost.

| Map | Persistent level | Sub-levels (always loaded) |
|---|---|---|
| `/Game/Maps/L_Woods` | landscape 1009 x 1009 at 1 m, the browser's grid + mountain ring; sun, sky, clouds, fog, post process; PlayerStart; `Nav_Woods` | `Maps/Woods/L_Woods_Scan` (scan, trees, undergrowth), `L_Woods_Fort` (wire, breaches, graves, obelisks, pillars, bells), `L_Woods_Hills` (8000 far trees on the mountains), `L_Woods_Campaign` (the survey) |
| `/Game/Maps/L_Town` | landscape 1009 x 1009 at 1 m, the browser's bench / bank / river bed / hills; sun, sky, fog, post process; river plane; PlayerStart in the square; `Nav_Town` | `Valley/L_Valley_Town` (Chapmanville, shared with L_Valley), `Valley/L_Valley_Gameplay` (doors, wall guns, drinks, egg, forge, bell; shared), `Town/L_Town_Portals`, `Town/L_Town_Hills` (5500 far trees) |

* **Grounds**: `tools/terrain/make_map_grounds.py` ports the browser's ground functions (grid + `mh` for the wood; `twSurf` + `hill` for the
  town) to 16-bit heightmaps (`SourceArt/Maps/*_ground.png/.json`). Both sit at **Z = -3000 cm** (-30 m, the plain the valley's `M_ValleyGround`
  masks are written for: grass on the flat, forest floor up the hills, mud in the river bed, rock on the steep).
* **Coordinates**. The wood is at the origin (browser x, z -> UE X, Y; browser ground y = -2.3 m -> Z = -3000, so every browser y is `y * 100 -
  2770` cm; `Data/woods_layout_flat.json` carries that offset). The town **stays at X = +42000** (its raw browser offset, 420 m), Z = -3000: every
  town-local number in the code (wave rise zones, drops, ambience, `chapmanville_data.json`) keeps working, and the glb, doors, wall guns and
  drink machines are the very same sub-levels `L_Valley` streams. Nothing is re-centred.
* **Travel** (`Source/LatterDaySaints/Game/LDSTravel.*`, `World/LDSPortal.*`): `ALDSPortal` has `PortalId`, `DestMap`, `DestPortalId`. Walking
  between the pillars of a pair with a `DestMap` (open only in a lull, as in the browser) calls `ULDSTravelSubsystem::Go`, a game-instance
  subsystem: it snapshots the first player (points, perks, forge levels, guns with their ammo, the selected slot, health) and the wave
  director (wave, lull time left, whether it is the campaign), opens the other map, and `ALDSGameMode::StartPlay` resumes the wave director at
  the same wave (`ResumeMatch`) while `BeginArrival` puts the player on the floor in front of the destination pair and restores the snapshot.
  Not carried: the active relic and its timer, drops lying on the ground, the weather preset, dug survey spots, other players of a listen server
  (they drop out and rejoin: the travel is not seamless in the engine sense).
* **Menu and modes**: Play Survival, Campaign, Host co-op and the Hospital / river walks open `L_Town`; Explore, Face the Rig, Among monsters,
  the woods walk and the PvP hosts open `L_Woods`. `LDSHost` defaults to `L_Town`.

## What still refers to L_Valley

`L_Valley` and its sub-levels are untouched on disk (Content/Maps/L_Valley.umap, Content/Maps/Valley/*). L_Town re-uses `L_Valley_Town` and `L_Valley_Gameplay` as sub-levels, so they must stay.
Still pointing at it: `EditorStartupMap` in DefaultEngine.ini, the `L_Valley` entries in MapsToCook (kept so the old map still cooks), the older tools (create_valley_map, attach_valley_sublevels, shoot_*, pie_* scripts), the docs (campaign.md, modes.md, setup.md, packaging.md, BUGS.md), and the `L_Valley?mode=...` examples in the header comments of LDSModeDirector, LDSPvpDirector and LDSCampaignDirector.

## PIE results (UE 5.9, afternoon preset, `tools/unreal/pie_maps.py`)

| Check | Result |
|---|---|
| L_Woods start and overview (`Saved/Screenshots/WindowsEditor/mapspie_L_Woods_*.png`) | Flat field with the fort, graves, wire, breach gates, portals, the scanned grove at the centre and a ring of hills and trees. Not a hillside. |
| L_Woods survival (`LDSWaves start`) | Enemies rise at the breaches and close from 39 m to 1 m of the player over about 15 s, so the navmesh works. |
| L_Town start (`mapspie_L_Town_walk_fp.png`, `_walk_tp.png`) | The player now stands in the street in front of the hospital (the browser start, facing the house). |
| Portal trip town <-> woods | Run 1 (waves started): wave stays running and points (1234 given + 500 = 1734) and the lmg carry over both ways (`[travel]` log). Run 2: the pawn lands at the arrival portal on both sides (woods portal 0 at -3000,-2200; town portal 0 at 38050,400), `[portal] arrival` log. The two facts come from separate runs, because the harness's own `LDSWaves start` after the map change moved the pawn to the start in run 1. |
| L_Town survival | Dead rise in the town and close in (one reaches 3-4 m); two held at about 24 m for a minute (street props / buildings in the way). The town navmesh is thin: worth a look by whoever owns enemies. |
| Walking from the town start | +X (down the street) is free; -X, +/-Y stop within a metre (street props, hospital steps). Other town spots move freely in all four directions. |

Town start fix: the engine rated the start as encroached, because the town's own collision meshes overlap the capsule, and put the pawn at the world origin where it fell. `ALDSGameMode::ChoosePlayerStart_Implementation` now takes the placed starts regardless and `ALDSCharacter` spawns with AlwaysSpawn.
