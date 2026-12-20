# The single-player modes (P6c, P6d)

Ported from the browser game (`src/main.js`: `MODES` 4137, `mobsSim` 7906, `bossWon`/`survivalCheck` 8900-8915, `resultsSoon` 9926, `MODE_INFO` 9645,
`goExplore` 9913, the 33 degrees 3066-3255, `showcase` 9788, `src/studies.js`, `src/layout.json`).

## Starting them

| Mode | Menu | URL option | Console |
|---|---|---|---|
| Face the Rig | "Face the Rig" | `L_Valley?mode=rig` | `LDSMode rig` |
| Among monsters | "Among monsters" | `L_Valley?mode=monsters` | `LDSMode monsters` |
| Explore the woods | "Explore" | `L_Valley?mode=explore` | `LDSMode explore` |
| Scenic walks | "Walk: the woods / Hospital / the river" | `L_Valley?mode=walk?study=woods\|town\|river` | `LDSMode walk woods\|town\|river` |

`ALDSGameMode::StartPlay` has one small branch for them, ahead of the survival one. Not started in unattended runs (the script uses `LDSMode`), except Explore and the
walks, which have no waves and start at once. Console: `LDSMode rig | monsters | win | lose | again | stop | status` (the Rig and Monsters),
`LDSMode explore | walk <study> | stone N | lit N | stop | status` (Explore and the walks). `LDSMode` works in any L_Valley game; it spawns the director it needs.

| File | What |
|---|---|
| `Source/LatterDaySaints/Modes/LDSModeDirector.*` | `ALDSModeDirector` (Rig and Monsters), the results card |
| `Source/LatterDaySaints/Modes/LDSExploreDirector.*` | `ALDSExploreDirector` (Explore, the walks), the `LDSMode` command |
| `Source/LatterDaySaints/Modes/LDSDegreeStone.*` | one of the 33 stones |
| `tools/unreal/pie_modes.py`, `run_modes_check.sh` | the self-driving check |

## Face the Rig (`mobsSim` 'boss')

The mode card plays ("Face the Rig" / "One great machine. Only its eyes can be hurt. Jump the rings of sound it throws."), 3.5 s later the Rig rises
("The Rig awakens" / "Only its eyes can be hurt. Jump the rings of sound.", the deep bell). Nine seconds after that, and every 7 s, while fewer than four
(Rig included) are up, a shambler (18%: a brute) comes. Up to three bees, one every 5-9 s. The Rig's own boss bar and attacks are `ALDSRigBoss`'s.
Win: the Rig dies, whatever else stands falls; "The Rig is silenced" / "Both eyes out in N seconds" (N = seconds from the Rig rising), five chimes, a feed line,
then (2.6 s later) the results card (seconds, "A new best"/"Best N s", monsters slain, points, time) with **Try again** and **Back to the menu**.
Lose: every player down: "The Rig still stands" / "Shoot it in the eyes.", and the card. Progression's own hooks count the kill, the game, the "rig" and "rigfast"
achievements and the best time (`BestRigSeconds`); a loss adds one game (`BumpStat("games")`).

## Among monsters (solo)

Card: "Among monsters" / "Monsters hunt you. See how many you can put down." Every 4 s, while fewer than seven are up (first after 3 s), one of
shambler x4, wisp, brute x2, hound; up to three bees. Falling is never the end: "The monsters got you" / "Back in three seconds", then you are up again at a random place
9-17 m from the field's centre, the dead where they were. No end, no card: leave through the pause menu. (The browser's duel mode of the same name needs another player, P7b.)

## How the two ride the survival code

`ALDSModeDirector` is an `ALDSWaveDirector` so that its spawn-point search (the woods ring, the town's rise zones, the fort's breaches), regeneration (`CheckPlayers`)
and wipe detection are reused, but `Tick` does not call the wave loop and `bRunning` stays false. So the wave read-out, the muster-bell prompt, the closed portals,
the atmosphere hook and the survival run record all stand aside, and the mode's director is `GameMode->GetWaveDirector()` (`LDSWaves start | stop | kill` reach it).
Enemies rise at wave 0 scaling (hp x1), as in the browser (`GAME.wave` is 0 in these games).

## Explore the woods (`goExplore` + the 33 degrees)

Caption "The woods" / "Walk with W A S D. Esc for the menu."; 4.4 s later "From darkness to light" / "Find the 1° stone, under the shaft of light."
The 33 stones are the saved layout (`layout.json`, a spiral round the start; 1.3 m round-topped slabs, the 33rd a 2.08 m pillar), each cut with its number, name
and motto (from `ULDSProgressionSubsystem::GetAllDegrees`) in the colour of its body of the Rite. A soft shaft stands over the next stone (`M_RigGlow`, 46 m tall).
Stones are won **in order** (`journey.order`) by standing within 1.6 m; out of order: "n° is further along the path" / "First find the k° stone, under the shaft of light".
Reaching one: a bell (a pentatonic climb, `degreeNote`), a flare of the body's colour, and the captions (first of a body: the body's name, "Degrees a to b", then 3.6 s later the card;
others the card for 7 s). All 33: "The journey is complete" / "From darkness to light. Every stone on the path is lit." (12 s) and the chord.
The world starts dark and brightens with the stones (the browser's `journeyLight`): Night, then Dawn at 11, Afternoon at 22, Golden at 33 (`ALDSAtmosphereDirector::SetPreset`, 9 s blends).

## Scenic walks (`showcase`, `studies`)

Free walks with no monsters, the arms put away, started where the browser puts the camera (browser metres: x, z, yaw, pitch):
Bentley Branch (11, -0.8; Golden): "Bentley Branch" / "Golden hour"; Chapmanville Hospital (417, 15; Night): "Chapmanville Hospital" / "Nightfall  ·  1863";
the Guyandotte River (427, -60; Dawn): "The Guyandotte" / "First light at the landing". Forward is (-sin yaw, -cos yaw) in the browser's (x, z); the UE yaw is `atan2(-cos, -sin)`.

## Not done

- **Build**, **Duel**, **Gun game** stay "coming soon" in the menu. Duel and Gun game need another player (the browser says so: "needs another player"), P7b. Build is the
  in-game level editor (move trees, place objects, shape the ground); not started.
- The lodge room that `layout.json` also holds (altar, thrones, pavement, the finds, a coffin), the journey's hill and the "Save the map" settings (the editor).
- Scenic walks' lighting studies also set fog tints, ambient and exposure per study; here the atmosphere presets stand in.
- Co-op (P7a): captions go to every local controller on the host.

## Verified (standalone `-game`, `tools/unreal/run_modes_check.sh`, log `Saved/Logs/ModeCheck.txt`)

Rig (card, rise, boss bar, helpers, win and lose cards), Monsters (spawn mix, wipe caption, respawn), Explore (33 stones, order warning, captions,
atmosphere stages, completion) and all three walks (arms and gun hidden) were driven through `LDSMode` and looked at in screenshots.
The `?mode=` URL path was run for rig, monsters, explore and the three walks (`tools/unreal/run_url_modes.sh`, logs `Saved/Logs/Url_*.txt`): each started its mode, walks set weapons safe. The pause-menu Restart was not run. The HUD still shows points and ammo during walks.

## Integration hooks (HUD, weapons, progression)

- **HUD walk mode.** `ULDSHUDSubsystem::SetCombatHudVisible(PC, bool)` hides points, health, ammo, crosshair, hit markers, the wave plate and the kill feed (captions, the boss bar,
  the prompt stay). `SetCounter(PC, FText)` paints a small "Degrees / n / 33°" counter where the points were, only while the combat HUD is hidden. `ALDSExploreDirector::SyncPlayers`
  pushes both every 0.25 s (Explore and the walks) and undoes them when the director ends.
- **Weapons safe.** `ULDSWeaponComponent::SetWeaponsSafe(bool)` / `AreWeaponsSafe()`: blocks `StartFire`, `StartAim`, `Reload` and `CanFire`, lets go of the trigger and the sights.
  The walks set it (Explore keeps the weapons, and so the weapons stay on the screen there).
- **BestSlain.** `ULDSProgressionSubsystem::ReportSlain(Count)` raises `BestSlain` when higher (a max, so the survival `RunKills` path at `FinishRun` cannot double-count) and saves.
  `ALDSModeDirector` (Among monsters) calls it when the player falls, when the match stops and at EndPlay.
