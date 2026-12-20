# Performance notes (I4 pass, 2026-12-19)

Hardware: GTX 1660 SUPER 6 GB, Ryzen 5 5600G. Numbers are PIE in the editor (1014x550 viewport, `tools/playtest/run_perf_capture.sh`),
so they are not comparable with the earlier standalone 66/66/76 fps; the editor adds about 5 ms. They compare with the first PIE
capture (`perf_20261218_223348_r1`: 26.4 / 26.2 / 22.2 / 27.4 ms at spawn / meadow / town / east hills).

| point | before this pass (ms) | after (ms) |
|---|---|---|
| spawn | 20.5 | 20.4 |
| meadow | 20.6 | 20.5 |
| town | 18.1 | 18.0 |
| east hills | 21.2 | 20.6 |
| fort, south wire | 20.7 | 20.4 |
| fort, at a breach | 21.3 | 21.0 |

Steady state was already fine: the fort (152 posts, 680 strands, 3,264 barbs, about 590 graves, 27 logs, obelisks) costs nothing
measurable, because its HISMs already have cull distances (barbs 15 to 25 m, wire 35 to 60 m, graves 50 to 90 m) and only posts and
logs cast shadows. The gameplay point lights are all unshadowed. No fort or light change was needed.

## The dips (15 to 18 fps, at t=8 s and at every wave start)

Not asset loads and not the fort. `tools/playtest/run_perf_survival.sh` records per-frame GPU, game thread and frame time through a
survival match (`LDS_PS_MODE=skip` isolates the lull skip). Game thread stays at 10 ms; the GPU goes from 20 ms to 70-85 ms for about
four seconds at the start of the match and at every wave start and end.

Cause: `LDSAtmosphereDirector` blends a preset on each wave state change (about 4 s) and rotates the sun every frame. A moving
directional light invalidates every cached virtual shadow page, so `RenderVirtualShadowMaps(Nanite)` re-rasterises the whole view:
44.7 ms of a 66 ms frame (`profilegpu` while blending; HW rasterisation 41.7 ms).

Fix: `r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving` raised from 0 to 2 (3 on Low and Medium) in `Config/DefaultScalability.ini`,
under `[ShadowQuality@N]`. Probe (`tools/unreal/perf_atmos_probe.py`, mid-blend GPU frame): 66.5 ms at 0, 24.7 at 1, 22.6 at 2, 22.3 at 3,
against 20.0 steady. The sun's shadow is two mips coarser only while the sun moves, then snaps back. Rejected: clipmap last level
(15: 38 ms, 11: 26.6 ms but it removes the far shadows), disabling VSM (worse), cloud, sky capture or volumetric fog toggles (no effect).
After the fix the survival run has no multi-second dip: the worst frame per second is 68 to 93 ms and lasts one frame.

## Remaining hitches (single frames)

About 80 to 100 ms, two frames after every `LDSWeapon give` (a skip alone does not cause it): `ULDSViewModelComponent::Equip` loads the gun
mesh, the arms and about a dozen clips with `StaticLoadObject` the first time each weapon is held. 50 to 60 ms at the first enemies of a
match: `ALDSEnemy` soft-loads its animation clips with `LoadSynchronous`. Sounds load on first play (`ULDSSound` cache).
`Source/LatterDaySaints/Game/LDSPreload.*` (`ULDSPreloadSubsystem`, a world subsystem) loads all three in the background at
`OnWorldBeginPlay`: view-model meshes and clips of every weapon in DT_Weapons, every soft-referenced asset on the `ALDSEnemy` classes'
defaults, and the sound effects three per frame into the ULDSSound cache. `lds.Preload 0` disables it; `LDSPreload` prints its state.
**Status: compiled alone (`-SingleFile`) but not yet linked or run**, because the full build is blocked by a unity-build clash in files owned by others
(`FortMat` defined in both LDSBreach.cpp and LDSPortal.cpp; `GlowPath` in LDSWispBolt.cpp; `Rnd`/`Rf` in LDSWeaponFX.cpp). Once the build passes, rerun
`LDS_PS_SECONDS=60 tools/playtest/run_perf_survival.sh preload` and check that the 80 to 100 ms frames after each weapon give are gone.

## Materials

Usage flags (Nanite and InstancedStaticMeshes) set and saved on M_CoverRock, M_River, M_HillsFarTree, M_TownGlass, the laurel materials
and the master M_GLTF. The eleven town meshes that carry translucent materials (N048, N055, N108_part079, N119..N126) have Nanite
turned off (they are 2 to 124 triangles), so the "Invalid material ... Nanite static mesh" warnings are gone and the glass renders as
translucent. Script: `tools/unreal/fix_material_flags.py` (headless, re-runnable). A rebuild of the town from its script would set
Nanite on those meshes again.

## Tools

- `tools/playtest/run_perf_capture.sh [label]`: six fixed points (spawn, meadow, town, east hills, fort south wire, fort at a breach).
- `tools/playtest/run_perf_survival.sh [label]`: per-second GPU/game/frame table through a survival match.
- `tools/unreal/perf_atmos_probe.py`: cvar variants while the atmosphere blends. `tools/unreal/fort_shots.py`: fort screenshots.


## I4 second half (2026-12-19): LODs, impostors, dark faces, PSO

### LODs, HLOD, far trees: nothing to add
`tools/unreal/i4p_inspect.py` (full editor): 293 of 304 town meshes are Nanite (242,000 triangles in total; the 11 that are not are the translucent
glass pieces of 2 to 124 triangles). Trees (3,000 to 8,800 triangles per mesh), barrels, props and every building are Nanite too, so Nanite's own
cluster LOD already does what mesh LODs and HLOD would. The hills already swap real trees for `SM_FarTree` (330 triangles, no shadow) past
110 to 130 m (`build_hills_level.py`). No LOD or HLOD asset was added, since it would only duplicate Nanite. The valley ground smoothing was skipped on
request (the woods and the town are being rebuilt as separate maps).

### The town's dark faces
Not flipped normals: `tools/unreal/i4p_dark.py` found 0 of 304 meshes with triangle winding opposite their vertex normals. Not lightmaps (no static
lighting, SSGI). Findings:
- The building shells (`*_exterior`, `*_interior`, market square, roadside: 31 meshes on `M01_Chapmanville_joinery`) get their paint from glTF `COLOR_0`
  times a neutral texture. The browser's colours are dark (median linear 0.07 to 0.13, e.g. (0.088, 0.068, 0.05)), and the browser lit them with
  a strong ambient term. Here the sun-shadowed faces only get sky light under SSGI, so they render near black while sunlit sides are fine.
- Wrongly suspected and ruled out: `M33_MeshStandard_proc` (0.02 base colour) only covers door braces, fences and similar small parts. Raising it changed
  no wall (shots `i4p_town_*` before, `i4p_after_town_*` after). The `M30` shingles hit by the wall traces are the roofs.
- Tools: `i4p_trace.py` (which mesh and material is under a screen point), `i4p_variants.py` (render a view with one material's textures swapped).
- **Fix written, not run or verified:** `tools/unreal/fix_town_vcol.py` raises the vertex colours of the M01 meshes with c^0.65 (re-runnable, tagged by
  asset metadata; the town build re-imports the glb, so run it again after a rebuild). `tools/unreal/i4p_lift_shots.py` runs it and shoots
  five views (`i4p_lift_*`). Neither ran: the batch was closed first. Compare with `i4p_town_*`. The alternative is a fill/sky light bump in the
  atmosphere presets, which is not mine to change.
- `tools/unreal/fix_town_dark.py` (M33/M53 base colour) did run and its edit is saved in `M33_MeshStandard_proc` / `M53_MeshStandard`. It lifts door braces and
  the like, not the walls. Revert it, or keep it as a small fix.

### PSO cache (packaged Development build)
Runtime PSO precaching (`r.PSOPrecaching`, on by default in 5.9, proxies are held back until their PSOs are ready) already covers placed
components. The bundled cache covers what it cannot know about: spawned enemies, projectiles, FX, weapons, weather.
- Config (`Config/DefaultEngine.ini`): `[DevOptions.Shaders] NeedsShaderStableKeys=true` (the cook writes
  `Saved/Cooked/Windows/LatterDaySaints/Metadata/PipelineCaches/ShaderStableInfo-*.shk`), `r.ShaderPipelineCache.Enabled=1`, `r.PSOPrecaching=1`.
- Gathering: `Source/LatterDaySaints/Game/LDSPsoTour.{h,cpp}`: `LatterDaySaints.exe -PsoTour [-PsoTourQuit]` waits in the menu, opens L_Valley and
  runs a 275-step tour (`LDSPsoTour` console command): every weapon (give, fire, aim, reload), every enemy type, drops, relics, all eight atmosphere
  presets and lightning, the meadow, town, hills and fort, breach tear/board. It prints the hitch count at the end. The weapon and spawn
  commands exist only in non-Shipping builds, so gather from Development.
- Steps (`tools/lock/editor_build.sh` for each, exclusive):
  1. `ARCHIVE=Saved/PackagedTest bash tools/package/package.sh` (gives matching .shk files)
  2. `bash tools/package/gather_pso.sh` (runs the tour with `-logPSO`, expands `*.rec.upipelinecache` with the .shk files to
     `Build/Windows/PipelineCaches/LatterDaySaints_PCD3D_SM6.spc`; commit that file)
  3. Package again: the cook turns it into `Content/PipelineCaches/Windows/LatterDaySaints_PCD3D_SM6.stable.upipelinecache` in the pak;
     the log shows `Opened FPipelineCacheFile ... with 148 entries`. Re-gather after shader or material changes (stale entries are skipped).
  4. `bash tools/package/pso_tour_run.sh` measures the hitches.
- Result (tour, 1280x720, GTX 1660 SUPER; no other game running, other agents' editors may have been): without the cache 24,149 frames, 4 over
  33 ms, 2 over 100 ms, worst 143 ms. With it: 17,372 frames, 1 over 33 ms, 0 over 100 ms, worst 38 ms; and again 24,181 frames, 1 over 33 ms, worst 38 ms.
  The cache holds 148 PSOs (1,145 stable permutations).
- Caveats: the without-cache run came first, so the NVIDIA driver's own shader disk cache was cold for it and warm for the others; part of the gain may
  be that, not the bundled cache. A clean comparison would clear `%LOCALAPPDATA%\NVIDIA\DXCache` between runs (not done: it is system-wide).
  One run each, not averaged. The editor perf captures (spawn, meadow, town, east hills, fort) were not rerun: nothing changed that affects them.
- The first package of the day crashed on load (`ALDSForge::StoneBlock` setting MID parameters in a constructor off the game thread); the lead fixed it
  and the later package loaded and ran the whole tour.
