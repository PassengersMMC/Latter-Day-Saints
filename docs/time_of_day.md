# Time of day in Survival

The sky follows the wave loop. The design (decided): the lull is **day**; a normal wave starts in the **afternoon** with only the living, the sun **sets** partway through and the rest comes at **night**; a boss round (every 5th wave) is under a **red sun** from start to finish.

| Phase | When | Preset | Who comes out |
|---|---|---|---|
| Day | the lull (before wave 1 and after each wave) | `Day` (high white sun, clean sky) | nobody |
| Afternoon | the first part of a normal wave | `Afternoon` (the level as built) | the living: Craftsman (`Brute`), Ruffian, Bee |
| Night | after the sunset, the rest of a normal wave | `Night` (moon, stars, lamps) | everything still due: Shambler, Hound, Wisp, plus any living not yet risen |
| RedSun | the whole of wave 5, 10, 15 ... | `RedSun` (low huge blood-red sun, red sky and fog, ground mist) | the full list: hound packs, ruffians, the Rig on every 10th |

## Code

- `ELDSDayPhase { Day, Afternoon, Night, RedSun }` and `ALDSWaveDirector::GetDayPhase()` (`Game/LDSWaveDirector.h`). `DayPhase` is a replicated property with `OnRep_DayPhase` (clients play the sting and caption), so the HUD and a joining client can read it.
- `virtual bool UsesDayCycle() const` (default true). `ALDSModeDirector` (Rig, Monsters) returns false; `ALDSCampaignDirector` returns `!bCampaignOn`. When false the wave is not split, the phase stays Day, and the atmosphere hook falls back to the old `PresetForWaveState` mapping.
- `BuildWaveList(N)` is unchanged (the browser's list). `BeginWave` then calls `SplitDayList` (static) on it: the afternoon list becomes `Queue`, the night list waits in `NightQueue`. `Remaining` and `GetQueued()` count both, so the wave plate and the "cleared" test are unchanged.
- `ALDSAtmosphereDirector::UpdateHook` follows the phase (polled twice a second). Day-cycle blends: Day→Afternoon 5 s, Afternoon→Night **10 s as a chain Golden 3.5 s → Dusk 3 s → Night 3.5 s** (`BlendChain`), Night→Day 6 s, Day→RedSun 7 s, RedSun→Day 8 s. The sun moves only during these blends, so the virtual shadow map pages are only invalidated then (`r.Shadow.Virtual.ResolutionLodBiasDirectionalMoving` already covers it).
- Presets `Day` and `RedSun` are in `Atmosphere/LDSAtmospherePresets.cpp`. New preset field `SunAngle` (the sun disk's angular size in degrees, set on the directional light; the red sun is 5.5°, the level's sun 0.54°). Tune live: `LDSAtmosSet RedSun SunAngle 8`.
- Sunset caption ("Nightfall" / "The sun is down. The rest are coming.") and a wolf howl, red sun caption ("The red sun" / "It will not set tonight.") and the deep bell, via `ULDSHUDSubsystem::ShowCaption` and `ULDSSound::PlayUI` (`ALDSWaveDirector::AnnouncePhase`). The wave sting (`sting_wave_start`) and the wave-start sound still play as before.

## The split rule (`SplitDayList`)

1. Take the browser's list. The living entries (Brute, Ruffian, Bee) are the afternoon; the rest is the night. Order inside each part is kept (spawning is from the back).
2. Afternoon minimum: `want = min(total, max(3, ceil(0.4 * total)))`. While the living are fewer than that, a random Shambler is turned into a Bee or a Craftsman:
   - waves 1-2: Bees only (the Craftsman does not exist before wave 3);
   - wave 3 on: alternating Bee, Craftsman, Bee ...; at most 8 Bees in all (then Craftsmen only).
   The total wave size is unchanged: every conversion removes a Shambler, so the browser's count of the dead is shaved by that many (wave 1: 6 mobs, 3 afternoon bees + 3 shamblers; wave 2: 9 mobs, 4 living).
3. If the night list ends up empty, there is no sunset (the wave stays in the afternoon until it is cleared).
4. Boss waves (`N % 5 == 0`) are not split: `RedSun` for the whole wave.

## The sunset trigger

While in the Afternoon with a night list waiting, the sun sets as soon as **the afternoon list is all risen and two or fewer of the living are still up** (`SunsetAliveThreshold`), or **75 s** after the wave began (`AfternoonCapSeconds`), whichever comes first. The first night enemy rises about 5 s after the phase flips (half the blend), so the sky is dark by the time they appear. Clearing the wave (nothing queued or alive) goes back to Day and starts the lull.

## Console

- `LDSWaves sunset`: force the sunset now (in an afternoon only).
- `LDSAtmos Day | RedSun | ...` still sets a preset by hand (and stops following the waves until `LDSAtmos auto`).
- `lds.Day.Log 1`: log every spawn as `[LDSDay] spawn wave N phase P type T` (phase 0 Day, 1 Afternoon, 2 Night, 3 RedSun); phase changes are always logged as `[LDSDay]`.

## Test

`tools/unreal/pie_time_of_day.py` (full editor, see its header) starts the match, skips lulls through wave 5, forces a sunset in wave 2, and takes `tod_day_*`, `tod_afternoon_*`, `tod_night_*`, `tod_redsun_*` shots (facing the sun and away). Log lines: `[LDSDay]`, `[TOD]`, `Hook:`.

## Open

- Other modes (Rig, Monsters, campaign) keep their own skies; the campaign could adopt the cycle later by returning true from `UsesDayCycle()` once its waves are tuned for it.
- Only the server announces on its own; clients get the caption and sting from `OnRep_DayPhase`. The wave number caption (`Wave n`) is unchanged.
