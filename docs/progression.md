# Progression (P8)

`Source/LatterDaySaints/Progression/`, a `ULDSProgressionSubsystem` (GameInstanceSubsystem) saving a `ULDSProgressSave` to slot `LDSProgress` (`Saved/SaveGames/LDSProgress.sav`). Loaded at game start, saved 1.2 s after any change, on a run ending and on shutdown.

## What was ported (browser `src/main.js`)
- 33 degrees and 6 bodies: `DEGREES`/`BODIES` (line ~3066). Threshold `rankNeed(lv) = round(350 * (lv-1)^1.75)` (line 9487), 33rd = 150,689 XP. Data: `Data/progression_degrees.csv`, embedded in `LDSProgressionData.cpp`.
- 14 achievements, `ACH` (line 9489). Data: `Data/progression_achievements.csv`. Ids: first, hundred, thousand, bees, streak, wave5, wave10, rig, rigfast, forge, egg, honey, duel, top.
- XP: the browser awards every point earned (`addPts` -> `profXp`, line 8138): hits, kill bounties, streak bonuses; spending is not XP. Here: positive `ALDSPlayerState::OnPointsChanged` deltas while a wave is running, plus the streak bonus (25 x run, max 200, kills within 4.5 s) as XP only.
- Lifetime record `PROF` (xp, kills, bees, foes, games, rigs, honey, forged, eggs) and bests `BEST` (wave, streak, slain, rig fastest seconds).
- Local leaderboard: the browser only keeps those bests; this adds the top 10 survival runs (wave, then score).

## Hooks (no other files edited)
A 0.2 s ticker finds the game world, binds `ALDSEnemy::OnEnemyKilled` to every enemy (actor-spawned handler + existing actors), `ALDSPlayerState::OnPointsChanged`, and polls `ALDSWaveDirector` (wave reached, wiped = run over). Rig kill time = Rig spawn to death.
Not hooked (no delegate exists): honey, serpent's egg draws, forge, duel wins. Owners of those features should call `ULDSProgressionSubsystem::Get(this)->BumpStat("honey" | "eggs" | "forged" | "foes")`.

## API
```
ULDSProgressionSubsystem::Get(WorldContext)
GetDegreeIndex() 1..33, GetDegreeName(), GetDegreeMotto(), GetBodyName()
GetXp(), GetXpToNext() (0 at 33), GetDegreeProgress() 0..1
GetAllDegrees() -> TArray<FLDSDegreeInfo>  (static)
GetAchievements() -> TArray<FLDSAchievementInfo> {Id, Name, Description, bUnlocked, UnlockedUnixTime}
GetAchievementsUnlocked(), IsAchievementUnlocked(Id)
GetLeaderboard() -> TArray<FLDSRunRecord> {Mode, Wave, Score, Kills, Seconds, UnixTime}
GetSave() -> const ULDSProgressSave* (Kills, Bees, Foes, Games, Rigs, BestWave, BestStreak, BestSlain, BestRigSeconds ...)
AddXp(N), BumpStat(Name, N), UnlockAchievement(Id), FinishRun(), ResetProgress(), SaveNow()
OnRankUp(New, Old), OnAchievementUnlocked(Id)   // native multicast delegates
```
All the getters are BlueprintPure. Rank-ups and unlocks show through `ULDSHUDSubsystem::ShowCaption`/`AddFeedLine` and `ULDSSound::PlayUI` ("win", "chime").

## Console
`LDSProgress show | addxp N | reset | unlock <id> | save`. Log category `LogLDSProgress`.

## Verified
PIE on L_Sandbox: `LDSWaves start`, skip, `LDSSpawn zouave 3 10`, `LDSSpawn hurt`: 3 kills, 305 XP, "First light" unlocked, run filed; `addxp 400` showed "Raised to the 2°" (`docs/img/progression_rankup.png`), `unlock wave5` (`docs/img/progression_achievement.png`). A second launch logged "Loaded progression: 705 xp, degree 2, 2 achievements".
