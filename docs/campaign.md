# The campaign: "The gold of Bentley Branch" (P6b)

Ported from the browser game (`src/main.js`: `STORY` ~7501, `storyList`/`storyWave`/`storyCleared`/`storyEnding` ~7517-7565, `SITE`/`siteDone` ~7341-7445).
It runs on the survival rules (points, tonics, the forge, doors, the muster bell), as in the browser.

## Starting it

- URL option: `L_Valley?mode=campaign`. `ALDSGameMode::StartPlay` spawns an `ALDSCampaignDirector` instead of the survival `ALDSWaveDirector`
  and calls `StartCampaign()` (not in unattended runs, as for survival).
- Menu API: `UGameplayStatics::OpenLevel(World, "L_Valley", true, ALDSCampaignDirector::MapOptions())` (`MapOptions()` is `"mode=campaign"`).
- Console (`LDSCampaign`): `start` | `chapter N` | `wave N` | `ending take|seal` | `dig <node|chain|ouro|cap|pocket|wall|cross|gold>` | `kill` | `status`.
  `wave N` makes wave N begin in a moment, with the clues of the waves before it. `LDSWaves kill` does **not** reach campaign enemies; use
  `LDSCampaign kill` or `LDSSpawn hurt 100000`.

## What is where

| File | What |
|---|---|
| `Source/LatterDaySaints/Campaign/LDSCampaignData.*` | the data: 4 chapters, captions (the browser's exact text), 2 clues, the 8 survey spots, `BuildWaveList(n)` (`storyList`) |
| `Source/LatterDaySaints/Campaign/LDSCampaignDirector.*` | the chapter/wave loop, captions, boss bar, the dig, the ending card, the `LDSCampaign` command |
| `Source/LatterDaySaints/Campaign/LDSCampaignDigSpot.*` | an interactable mark on the survey (F to dig), with its dug visuals |
| `tools/unreal/build_campaign_level.py` | builds `L_Valley_Campaign` (8 spots, the tape, the false wall); attached by `attach_valley_sublevels.py` |
| `tools/unreal/pie_campaign.py`, `run_campaign_check.sh` | the self-driving playthrough check |

## The story

Chapters (waves, scene): Chapmanville 1-5 (golden, boss: Zouave captain at 5), The Landing 6-10 (rain), Bentley Branch 11-15 (night),
The Vault 16-20 (storm, boss: Zouave colonel at 20). Chapter lighting calls `ALDSAtmosphereDirector::SetPreset`: Golden, Storm, Night, Storm
(the browser's 18.6 / 15.5 rain / 23.4 / 21.6 storm). TODO: a lighter rain preset for chapter two.

Wave n: `round(4 + 1.05 n)` of the chapter's mix (ch1 shamblers; ch2 72% shamblers, wisps; ch3 30% wisps, 40% shamblers, brutes; ch4 50% shamblers,
28% brutes, wisps), plus 1 bee (3 in chapter two), 2 ruffians at 10, 2 brutes and a ruffian at 15, a ruffian from 18, every fifth wave
`min(10, 3 + 2n/5)` hounds, and the captain (5) or colonel (20) last. Wisps and anything with no class yet are replaced by a shambler or dropped.
Lulls: 100 s before wave 1 (ring the muster bell), then `max(75, caption time + 1.5)` s.

Captions: on the first wave of a chapter the intro lines play one after another (secs + 0.4 s apart), then the "Wave N / chapter. K are coming." stamp;
the boss wave shows the boss line; a cleared wave shows "Held N", or the clue (waves 5, 10: numbers 9 and 15) and the chapter's closing line.

The numbers: 9 (wave 5), 15 (wave 10), 27 (serpent stone), 36 (pocket), 45 (false wall). They are shown in every dig caption.

## The dig (Euclid's 47th)

Survey: datum (7.1, -5.9) m, direction (-0.772, 0.635), 1 ft = 0.3048 m, Unreal X = x*100, Y = z*100. Spots are dug with F; the dig takes
`secs`, shows "Digging N%", and is cancelled by moving 2.2 m away or dying.

| spot | feet | needs | secs | result |
|---|---|---|---|---|
| node | 0 | wave >= 10 | 1.4 | the baseline |
| chain | 8 | node | 2.2 | +50 points, decoy |
| ouro | 27 | node | 3 | number 27; three hounds rise |
| cap | 33 | ouro, wave >= 15 | 2.4 | number 33 (not on the board), decoy |
| pocket | 36 | ouro, wave >= 15 | 3 | number 36, decoy |
| wall | 43.5 | ouro, wave >= 15 | 3 | number 45; the bank falls (55 damage, leaves 1 health), a brute rises |
| cross | 27 + 6 ft south | ouro, pocket, wall | 3.2 | the cross and triangle: "go straight down" |
| gold | under the cross | cross, wave 20 cleared | 4 | the ending card after 2.5 s |

After wave 20 the director calls `StopMatch()` (no more wave read-out or bell) and the finale begins: "Find the cross" / "Dig straight down under the cross".
Ending card ("The Bentley Branch gold"): **Take the gold** ("You took the gold ...") or **Seal it again** ("You sealed the cache ..."); `OnEnded` fires.
Cap's number 33 is granted but the trestle board lists 9, 15, 27, 36, 45, as in the browser.

## Hooks wanted from the wave director (the lead owns it)

`ALDSWaveDirector` has no hook for a different wave list, so the campaign works around it, and these would remove the workarounds:

1. `virtual TArray<ELDSEnemyType> BuildWaveList(int32)` (or a `SetWaveListOverride(TFunction<...>)`), so the base spawning, trickle, caps, stuck culling, spawn points and `LDSWaves kill` serve the campaign.
2. `virtual void OnWaveBegan(int32 Wave)` / `OnWaveCleared(int32 Wave)` and a `virtual float NextLullSeconds(int32 Wave)` (the campaign's lull is `max(75, caption time + 1.5)`).
3. `protected:` (not `private:`) state, or setters for Wave, bLull, LullEndsAt, bWiped, and a `virtual void Tick` split so the subclass can skip the survival loop.

Today `ALDSCampaignDirector` is an `ALDSWaveDirector` subclass that does not call the base `Tick` while a campaign runs (the base would run survival waves),
writes the base's private replicated state (Wave, Remaining, bLull, LullEndsAt, bWiped) by reflection (`CampSetBase`), and re-implements the spawn-point
search, stuck culling and regeneration (copied, ~150 lines). It stays an `ALDSWaveDirector` so the wave read-out, the HUD, the muster bell
(`GM->GetWaveDirector()`), the atmosphere hook and `LDSWaves skip` keep working. `LDSWaves kill/start/stop` act on the base only.

## Not done

- The town's trestle board (the browser's `townBoard`) showing the numbers: it lives in the town/gameplay builders (`World/*`, owned elsewhere). `ALDSCampaignDirector::GetNumbers()` has what it needs.
- Co-op: captions go to every local player controller on the host; remote clients get none (P7a).
- Digging sound and dust, the serpent stone's carved texture and the browser's Ouroboros/stone-cross props (basic shapes stand in).
- `resultsSoon` (the results card after the ending).
