# Plan: porting Chapmanville 1863 to Unreal Engine 5.9

Status: **approved, Phase 0 in progress** (2026-12-18). Decisions still open are marked **[decide]**; see section 8 for what's settled.

The source game is described in [source-game.md](source-game.md).

## 1. Goal

Rebuild the browser FPS in Unreal Engine 5.8 as a PC game that looks and plays like a current professional shooter, then push well past the original in scale and spectacle.

What carries over is the game's identity:

- 1863 Appalachia
- the undead Zouave column
- the Masonic occult layer
- anachronistic weapons
- co-op wave survival with a points economy
- the Rig
- the red mist

The code doesn't carry over. The browser code is a specification, not a source to translate line by line.

## 2. Constraints that shape everything

| Constraint | Effect |
|---|---|
| **Dev GPU: GTX 1660 SUPER, 6 GB, no RT cores** | Lumen runs in software only; hardware ray tracing isn't available; no DLSS, so TSR or FSR. A realistic expectation is about 60 FPS at 1080p with TSR on Epic-quality Lumen, and 144 FPS only with a "Competitive" preset (Lumen off or low, simpler shadows). 6 GB of VRAM limits how far Nanite and virtual textures can be pushed in the editor. |
| CPU Ryzen 5 5600G, 40 GB RAM | Fine. First engine and shader compiles take hours, then it's incremental. |
| **Disk: about 108 GB free on C:** | Tight. Unreal 5.8 (about 60 GB), Visual Studio (about 25 GB), the derived-data cache, and Megascans would fill it. **Recommend a second 1–2 TB NVMe** for the engine, the cache and the project. |
| Nothing installed yet | Needs: Epic Games Launcher, Unreal 5.8, Visual Studio 2022 with "Game development with C++", and the Windows SDK. Old Unreal config folders exist, so earlier versions were installed and removed. |
| Repo on GitHub, with Git LFS | GitHub's free LFS tier is 1 GB of storage and bandwidth, which a UE project exceeds within weeks. **[decide]** Choose one: a GitHub LFS data pack, a self-hosted LFS server, or keep only code and config on GitHub and keep large content in Perforce or Diversion. |
| UE6 early access is expected around early 2027 | Build on 5.8, the final UE5 release, and keep engine-specific hacks out so a later move is cheap. Don't wait. |

**Hardware recommendation:** an RTX 4070-class card or better (12 GB or more) unlocks hardware Lumen, DLSS and frame generation. It also makes "best graphics we can do" a realistic target. On the 1660 SUPER the game will still look far better than the browser build, but the most expensive settings can't be developed and tested on this machine.

## 3. Technical architecture

**Engine and project**
- Unreal 5.8 from the launcher build, as a C++ project called `LatterDaySaints`. The game code lives in a few modules: Core, Weapons, AI, UI.
- If we ever need engine changes, we switch to a source build.

**Gameplay framework**
- **Gameplay Ability System (GAS)** for weapons firing, reloads, ADS, perks, relics, the forge and status effects (burn, slow). GAS also replicates over the network for free.
- **Enhanced Input** for mouse, keyboard and **gamepad**. The browser game had no gamepad support.
- **Lyra Starter Game** as the reference architecture: its experience, pawn data and equipment patterns, CommonUI and replication. We borrow patterns rather than forking all of Lyra.

**Movement**
- Character Movement Component, extended with:
  - crouch, slide, mantle and vault
  - lean, optional
  - stamina-free sprint, as in the original
- All with tuned CoD-style acceleration and camera feel.

**First person**
- Unreal 5.5+ first-person rendering (separate FOV for the view model, no clipping into walls).
- A **true first-person body**: the legs are visible.
- Procedural recoil, sway and inspect layered on top of the authored clips.

**Third person and characters**
- Motion Matching and the Game Animation Sample locomotion for players and humanoid enemies.
- Control Rig for foot IK and hit reactions.
- Physical animation and ragdoll on death, and dismemberment for the undead.

**AI**
- **StateTree** with EQS and Smart Objects:
  - flanking and cover for musket Zouaves
  - pack behaviour for the wolves
  - breach-tearing and window entry as Smart Objects
- Mass AI for distant crowds, which makes the "army of the dead" set pieces possible.

**World**
- **World Partition** with one persistent world that contains Bentley Branch and Chapmanville as real neighbouring places, joined by the valley. The original kept them 420 m apart.
- Landscape plus **PCG** for the forest, undergrowth and debris.
- The photogrammetry scan is used as a Nanite hero mesh and as the height reference.

**Rendering**
- Lumen GI and reflections
- Nanite, including Nanite foliage
- Virtual shadow maps
- **MegaLights**, now production-ready, so every town lamp, window and torch can cast shadows
- Substrate materials
- volumetric fog and clouds
- Sky Atmosphere with the real sun and moon positions for 40°N
- Heterogeneous volumes for fire and smoke
- TSR

**Effects**
- Niagara for muzzle flashes, tracers, blood and dust, fire, rain, and lightning.
- Chaos destruction for crates, fences, barricades and porches.
- Fluid-ish flame from the flamethrower.

**Audio**
- MetaSounds for weapon layers (close, distant, tail by environment).
- Convolution reverb per interior, and occlusion and attenuation.
- A dynamic music system that follows the wave state. The original synthesised everything in WebAudio, so audio is almost entirely new work.

**UI**
- CommonUI and UMG.
- An animated 3D main menu (the woods at golden hour, rendered in real time).
- A redesigned HUD in the game's 1863 broadside style.
- The Gunsmith as a 3D turntable scene.

**Networking**
- Native replication with a listen server, which suits 4-player co-op.
- Server-authoritative damage, with lag compensation for hitscan. The original trusted the shooter.
- EOS or Steam online subsystem for invites and matchmaking. **[decide]** Steam versus Epic Online Services.
- Leaderboards: Steam or EOS stats.

**Settings and scalability**
- Presets: Competitive (144), High, Epic, Cinematic.
- Exposed settings: resolution scale, TSR or FSR, the FOV slider, and per-feature toggles.

## 4. Asset strategy

1. **Bring everything across first.** Import the existing GLBs with Unreal's Interchange glTF importer: view models with their clips, enemies, player bodies, props, vegetation and materials. That makes the whole game playable early with placeholder-plus art.
   - Fix-ups: flip normal-map green (OpenGL to DirectX); `muzzle` and `ejection` empties become sockets; the `camera` bone drives the first-person camera animation.
2. **Re-run the Blender generators** with an FBX and 4K-bake switch. The export path is a single `export_scene.gltf` call per asset family. This gives every weapon, enemy and prop higher texture resolution and Nanite-ready high-poly meshes, while the authored animation is kept.
3. **Fab / Quixel Megascans** (free for use in Unreal) for ground, rocks, cliffs, forest debris, bark and foliage. This is the single biggest graphics win for the woods.
4. **Characters:**
   - **Players:** MetaHumans dressed in the Mason outfit (suit, apron, collar, top hat, gloves), male and female.
   - **Zouaves:** MetaHuman bodies with undead skin, uniforms modelled in Blender, and the fez, kepi and colonel's sash variants.
   - **The Craftsman, Ruffian and wolf:** remodelled at high detail from the existing designs.
5. **Audio:** licensed libraries plus field recordings. Candidates:
   - Sonniss GDC bundles (free)
   - a pro firearms library for the authentic sounds of 1863 and modern guns
6. **Licensing cleanup:** confirm where the two scans, the relic photos and the logo came from before anything ships.

## 5. Phases

Each phase ends with a playable build and a short capture video. The phases are in order, but asset work runs in parallel from phase 1.

### Phase 0: Foundations (about 1 week)
- **Install:** Epic Launcher, Unreal 5.8, Visual Studio 2022 with C++ game development. Get the second drive first if possible.
- **Project:** create the C++ project from the blank template with modules for Core, Weapons, AI and UI.
- **Plugins:** GAS, Enhanced Input, CommonUI, StateTree, PCG, Niagara, MetaSounds, Interchange glTF.
- **Repo:** decide the hosting for large files.
- **Conventions:** folder layout, naming, and a build script that runs `RunUAT BuildCookRun` for packaged builds.
- **Automation:** Unreal Python editor scripts for bulk imports, so assets come in by script and not by hand.

### Phase 1: Vertical slice, "one wave in the woods" (about 4–6 weeks)
This phase proves the look and the feel before anything goes wide.

- **World:** a Bentley Branch blockout built from the scan and `site.json` heights, with a Megascans and PCG forest pass, golden-hour lighting and the red mist.
- **Player:** movement (sprint, jump, crouch, slide), and the M4A1 and combat knife at full quality:
  - recoil, ADS, reload and reload_empty, inspect
  - real sound layers
  - impact effects and decals
- **Enemy:** the Zouave shambler with musket and bayonet, hit zones and dismemberment.
- **Gameplay:** one Survival wave: spawn, fight, clear, points.
- **HUD:** first pass.
- **Exit criteria:**
  - a 2-minute capture we'd put next to a modern shooter trailer
  - at least 60 FPS at 1080p with TSR on the 1660 SUPER at High
  - a Competitive preset path identified

### Phase 2: The world (about 6–8 weeks, overlapping)
- **Bentley Branch** in full:
  - the fortified field: wire, breaches, graves, obelisks
  - the river and a waterfall
  - the Appalachian ridges, built as real landscape out to about 2 km with HLOD, replacing the old sine-wave ring
- **Chapmanville** rebuilt as a modular kit from the dimensions in the original `hall({...})` calls:
  - all buildings walkable inside
  - the hospital, its cellar and the tunnel
  - the lodge, the quay, the square and the muster bell
- **Time of day and weather:** golden hour, night, dawn and storm; wet surfaces and puddles; lightning.
- **Scenic walks:** the three lighting studies, kept as photo-mode showcase levels.

### Phase 3: The arsenal (about 6 weeks)
- **Weapons:** all 25 brought in through GAS, each with:
  - authored view-model clips
  - a third-person version
  - sounds
  - muzzle and impact effects
- **Special weapons:**
  - rocket and grenade launchers: projectile physics and radial damage
  - flamethrower: a fluid-looking flame stream that sets things alight
  - rail and plasma: energy beams
  - crossbow: physical bolts that pin to surfaces
- **Attachments:** all 7 gun slots and 3 blade slots, as real meshes.
- **Forge finishes:** rebuilt as Substrate materials (engraving, Damascus, case-hardening, ember, spectral, Bentley gold).
- **Gunsmith:** a 3D turntable screen.

### Phase 4: Enemies and bosses (about 6 weeks)
- **Roster:** every original enemy on StateTree. Zouaves fire in volleys and use cover. Wolves attack in packs. Wisps strafe. Bees swarm.
- **The Craftsman:** a physical tape-lash grab and throw.
- **The Ruffian:** maul ground-crack.
- **Bosses:**
  - the captain and colonel, with phases
  - **the Rig** rebuilt as a towering machine boss, with eye weak points, sound rings, marked strikes and a frenzy phase
- **Wave director:** spawning from rise zones and breaches, breach tearing and re-boarding, and scaling with player count.

### Phase 5: Modes, economy and multiplayer (about 6 weeks)
- **Points economy:**
  - wall buys
  - doors
  - the six perk drinks as physical machines
  - the serpent's egg mystery box
  - relics and drops
- **Modes:** Survival (1–4 co-op), Face the Rig, Among monsters, Duel and Gun game.
- **Networking:** a listen server with lag compensation, plus invites and lobbies through Steam or EOS.
- **Progression:** the 33 Scottish Rite degrees as rank, plus achievements and leaderboards.

### Phase 6: Campaign and "something crazy" (about 8+ weeks)
See section 6. This covers Sequencer cinematics, set pieces, story and voice work.

### Phase 7: Presentation, audio and polish (about 4 weeks)
- Animated 3D main menu, final HUD, transitions.
- Dynamic music, interior acoustics, a full sound pass.
- Settings, key rebinding, accessibility (subtitles, colour-blind options).

### Phase 8: Performance and shipping (ongoing, final push about 3 weeks)
- Profiling with Unreal Insights, and shader precompilation (PSO cache) so there's no stutter.
- Scalability presets: Competitive 144 FPS on the 1660 SUPER, and up to Cinematic on RTX cards.
- Packaged Windows builds and a store page. **[decide]** Steam, Epic or itch.

**Overall:** about 10–12 months to a complete game at hobby or AI-assisted pace. The vertical slice is about 6 weeks after setup. Most of the code, the Blender pipeline, the Unreal Python import tooling, the C++ and the Blueprint scaffolding can be AI-driven. Level art, lighting taste and play-testing need you in the editor.

## 6. "Completely transform it into something crazy": proposed direction

**[decide]** Pick one. A, plus parts of B, is recommended.

**A. "The vault opens" (recommended): escalating occult horror across time.**

The campaign keeps its 1863 opening. The gold isn't just gold: it's the seal on something beneath Bentley Lodge.

- Each chapter tears reality further:
  1. **Chapmanville, 1863.** The Zouave column arrives and the town is under siege at dusk. Grounded and gritty, the "realistic" act.
  2. **The Landing in the storm.** A river battle in a thunderstorm, with flaming boats and the dead pulling themselves out of the Guyandotte.
  3. **Bentley Branch at midnight.** The red mist rolls in. The forest becomes hostile: trees move, the wolves run in hundreds.
  4. **The Vault.** Under the lodge lies an impossible Masonic temple, a vast underground cathedral of pillars, geometry and the 47th problem drawn in light. Gravity and scale start to bend.
  5. **The Rig.** The scanned object turns out to be a key. Its true form is a colossal machine-god walking the valley. You fight it across the whole map, with Mass AI armies of the dead on the ground.
- The ending choice ("take the gold" or "seal it again") decides which reality the town is left in.
- The anachronistic weapons get a diegetic reason: the vault leaks objects from other eras, which is why a Civil War guerrilla finds an M4, a rail rifle or a ray pistol.

**B. Systems that make every match spectacular**
- Destruction: blow through walls and porches, and collapse barricades.
- Fire that spreads through dry grass and timber buildings, so the flamethrower matters.
- Dynamic weather that turns mid-match: a storm front with lightning strikes that can hit enemies.
- Huge horde moments in Survival, with hundreds of distant dead through Mass AI.
- A full movement kit (slide, mantle, vault) on top of the original walk, sprint and jump.

**C. Tonal alternative**
Lean fully into a pulp grindhouse tone: bright, loud, over-the-top, Evil Dead meets Hunt: Showdown. This is less realistic and more arcade.

## 7. Risks

| Risk | Mitigation |
|---|---|
| 1660 SUPER can't show "best graphics" | Build to scale up; get an RTX GPU for development; test the Cinematic preset on rented cloud GPUs if needed. |
| Disk and repo size | A second drive; LFS hosting decided in Phase 0. |
| Scope: 25 weapons, 9 enemies and 6 modes is a lot | The vertical slice gates everything. Weapons and enemies come in waves, each finished before the next. |
| Multiplayer is hard to retrofit | GAS and replication from day one, and test with 2 clients from Phase 1. |
| Asset licences unclear (scans, photos, `guns/`) | Audit in Phase 0, and replace anything that can't be confirmed. |
| **Title** | "Latter-day Saints" is the name members of The Church of Jesus Christ of Latter-day Saints use for themselves. For a game about undead and Masonic occultism this may cause store-review or PR friction. **[decide]** Keep it as the repo and code name, or choose a release title such as keeping "Chapmanville 1863". |

## 8. Decisions

Settled by the owner on 2026-12-18:

| Question | Decision |
|---|---|
| Engine | Unreal **5.9** (launcher build, released 2026-12-10). The owner first approved 5.8; we switched to 5.9 once it showed up in the launcher, for Unreal MCP and expanded editor Python (agent-driven editor work) and faster Nanite culling. |
| Hardware | **No upgrades.** Develop and target the GTX 1660 SUPER, 6 GB VRAM and the existing C: drive. The Cinematic preset stays in the plan but can't be fully judged on this machine. |
| Large files | **Kept on this PC.** Git LFS stores objects in `C:\GameDev\LatterDaySaints-lfs.git` (see `.lfsconfig`). GitHub gets code, config, docs and LFS pointer files only. Note that a fresh clone from GitHub has no binary assets. |
| Online services and store | Not now. Multiplayer is developed on LAN and listen servers first. |
| Title | **Latter Day Saints** |
| Install timing | Now, on C:. |

Still open:
1. The creative direction from section 6, to be decided later.
