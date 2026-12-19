# Bugs and findings (Phase I1 harness, first sweep)

Generated 2026-12-18/19 by `tools/unreal/playtest_survival.py`, `scan_map_holes.py` and `perf_capture.py` on `L_Valley`.
Severity: crash > blocker > major > minor. No crashes and no blockers were found. Other agents were changing code during these runs,
so recheck anything marked WIP before fixing.

## How to reproduce the runs
```
tools/playtest/run_playtest.sh playtest_survival.py <label>       # LDS_PT_WAVES / LDS_PT_MINUTES / LDS_PT_SHOT_EVERY / LDS_PT_HOP_EVERY / LDS_PT_WEAPONS
tools/playtest/run_scan.sh <label>                                # LDS_SCAN_STEP (cm) / LDS_SCAN_X / LDS_SCAN_Y
tools/playtest/run_perf_capture.sh <label>
```
All three take `Saved/.editor_lock`, write to `Saved/Playtest/<timestamp>_<label>/`, and the playtest also writes `report.md` / `report.json`.

## Evidence runs
| run | path |
|---|---|
| playtest 1 (6 waves, 384 s, no errors) | `Saved/Playtest/20261218_224438_full1/report.md` |
| playtest 2 (6 waves, 525 s, re-run for stability) | `Saved/Playtest/20261218_231109_full2/report.md` |
| map scan, play area, 3 m grid (184x54) | `Saved/Playtest/scan_20261218_222802_v3/scan_report.md` + `heatmap.png` |
| map scan, whole 2 km landscape, 10 m grid | `Saved/Playtest/scan_20261218_225210_fullvalley/scan_report.md` |
| perf, 4 fixed points | `Saved/Playtest/perf_20261218_223348_r1/perf.md` |

## Findings
| id | severity | system | repro | evidence | suspected owner / file |
|---|---|---|---|---|---|
| B-001 | major | AI / terrain | Start survival at the spawn (260,-1350); wait for the first wave. Two Zouaves that rose at (2143,-1977,-1575) and (2342,-1972,-1579) walked to about (942,-2297,-1136) / (1001,-2240,-1132) and stood there for 60+ s, 16 m from the player (`near_m` stayed 15.8). This is the steep creek bank; the scan also flags drops of 6-7 m per 3 m at (1300,-2000) and (700,-2300). | full2 report "Stuck enemies" + `runtime.json` samples t=46..100; scan v3 worst list | `Game/LDSWaveDirector.cpp` (rise point choice), `Enemies/LDSEnemy.cpp` (no nav/steering around cliffs). Pick rise spots on walkable slope and add a stuck-recovery step. |
| B-002 | major | AI / town | Teleport to the town (37800,1200,-2830) during a wave. Zouaves LDSZouave_14 / _16 rose at (37008,2637,-2896) and (36715,2109,-2894) and stopped at (37241,2542,-2865) / (36758,1953,-2865) for 10+ s, 15-16 m away. No navmesh in the town (PORT_PLAN P9). | full2 report "Stuck enemies" | `Enemies/LDSEnemy.cpp`, town navmesh (P9). |
| B-003 | major | Collision | Walk through any tree, rock or bush in the woods or on the hills. Every vegetation ISM has `NoCollision`: Cover_rock 6006, HillRocks 1800, Cover_bush 4074, HillTrees 17594, Laurel 114, Trees_tree_oak_* only 6. Only 7 `TrunkCollision` static-mesh actors exist. The player and the enemies walk through nearly all trunks and rocks. | collision audit at the end of `scan_20261218_222802_v3/scan_report.md` | Woods/Cover/Hills build scripts (`tools/unreal/build_woods_level.py`, `build_cover_level.py`, `build_hills_level.py`), world agent. Add capsule collision for trunks and rocks. |
| B-004 | major | Log spam / perf | Any PIE run. `LogTick: Warning: ... LDSInteractComponent ... could not use LDSCharacter ... because it would form a cycle` is printed every frame: 13,672 times in a 6-minute run, 15,899 in the next. | both reports, "Warnings"; first at log line 61 of `Saved/Logs/Playtest_20261218_224438.txt` | `Source/LatterDaySaints/Interaction/LDSInteractComponent.cpp:103-106` (prerequisite on the actor and on the movement component form a cycle). New file, likely WIP. |
| B-005 | major | Config | Editor start. `Ensure condition failed ... ConfigUtilities.cpp:343` followed by `Scalability.ini can only set ECVF_Scalability console variables ('r.DynamicGlobalIlluminationMethod'='2' is ignored)`, 26 Error lines with call stack. It appeared in run 2 only, so it is probably a recent config edit. | `Saved/Playtest/20261218_231109_full2/report.md` "Errors"; log line 832 | `Config/DefaultScalability.ini` (performance agent). Set that cvar from DefaultEngine.ini or a device profile. |
| B-006 | major | Performance | The scene is GPU bound: GPU 21-27 ms in the editor viewport (1014x550 PIE): spawn 25.7, meadow 25.5, town 21.4, east hills 26.8 ms, with game thread about 9 ms. During playtest 2, with other agents also using the GPU, fps fell to 12-16 around (31800,-300..-1200,-3100) for about 50 s (p95 frame 56 ms). | `perf_20261218_223348_r1/perf.md`; full2 `runtime.json` samples t=225-250 | performance agent (`perf_valley.py` sweeps). The machine is shared, so repeat the dip before acting. |
| B-007 | minor | HUD | Wave stamp shows the wave numeral overlapping the lower caption ("1" drawn over "Slain"/"Again") in the top-left box. | `Saved/Playtest/20261218_224438_full1/shots/ScreenShot00004.png` (crop: `Saved/Playtest/hudcrop.png`) | `Source/LatterDaySaints/UI` or `Game/LDSWaveDirector.cpp` (SLDSWaveOverlay). |
| B-008 | minor | Rendering | Red on-screen warnings in every screenshot: "Lumen surface cache atlas oversubscribed by 11.53%" and "MegaLights is turned on, but Hardware Ray Tracing isn't available". | same screenshot | `Config/DefaultEngine.ini`: raise `r.LumenScene.SurfaceCache.AtlasSize` or turn MegaLights off (performance agent). |
| B-009 | minor | Materials | Nanite is on for meshes whose materials are translucent: M21_MeshBasic (N048, N055), M_TownGlass (N108_part079), M54..M61_MeshStandard (N119..N126), so the engine ignores Nanite for them. MapCheck also lists M_TownGlass, M_CoverRock, M_River and M_HillsFarTree as missing the Nanite and InstancedStaticMeshes usage flags (~30 warnings per run). | log lines 2370-2405, 2559-2574 of `Saved/Logs/Playtest_20261218_213914.txt` | town/hills build scripts; re-save those materials with the usage flags, or turn Nanite off on the glass meshes. |
| B-010 | minor | Collision (town) | A grid of capsules (r42, hh92) resting on the ground blocks at 467 of 9,936 cells, all in the town. The worst offenders are single meshes covering many cells: N108_part079 (about 8 spots of 20-49 cells), N098_part069, N040_roadside. A spawn or a teleport at those points ends up inside geometry. N108_part079 also carries the glass material (B-009), so it is probably one large block. Most hits are legitimate building footprints, but the 4 m-wide N108 hits are worth a look. | `scan_20261218_222802_v3/scan_report.md` (list of `spawn_blocked`) | town build (`build_town_level.py`); `LDSWaveDirector` rise zones should reject points that fail a capsule test. |
| B-011 | minor | Terrain | Steep terrain (over 3 m between points 3 m apart, so over 45 degrees): 569 cells. They sit on the north slope (Y 5000..7600), the creek banks near the spawn ((1300,-2000), (700,-2300), (400,1900..2200)) and the far hills. Probably intended, but see B-001. No cell has no ground: 0 of 9,936 in the play area and 0 of 40,401 over the whole landscape. | `scan_20261218_222802_v3/heatmap.png` (red = steep), `scan_20261218_225210_fullvalley` | terrain / hills agent. |
| B-012 | minor | Testability | `ALDSWaveDirector::GetWave`, `ALDSEnemy::IsDead` and player health are not UFUNCTION or BlueprintVisible. The bot cannot read the wave number or health, so it infers "wave" from a cleared wave and dead enemies from the capsule collision. | `report.md` "health readable: False; wave property readable: False" | `Game/LDSWaveDirector.h`, `Enemies/LDSEnemy.h`, `Player/LDSCharacter.h`. Add `UFUNCTION(BlueprintPure)` getters (GetWave, IsDead, GetHealth). Then the bot logs real values. |

## Observations (not bugs)
- Player fell below the world or left bounds: never (0 events in two runs, with teleport hops to woods, meadow, town, east and the hills).
- The player died twice in 6 waves with the bot's random weapon spread (match reset, points back to 500). Balance, not a bug.
- "wave_dragging" events (about 150 s) follow the bot's teleport hops: the enemies have to walk 300 m back to the player. A tool artefact.
- The Python log has no Script Stack, no "Accessed None" and no Python traceback in either run.
- Screenshots (`shot showui`) capture the whole editor window, not just the game view.
