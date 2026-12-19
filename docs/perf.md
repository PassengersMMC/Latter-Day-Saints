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
