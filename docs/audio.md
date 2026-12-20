# Audio

Package P5. Everything here is in place except the calls from gameplay code, which belong to the owners of those files (list at the bottom).

## What exists

| Thing | Where |
|---|---|
| 7 browser MP3s (public domain) converted to WAV with ffmpeg | `SourceArt/Audio/Recorded/*.wav` -> `/Game/Audio/Imported` (`magin magnum magout pistol powder rack rifle`) |
| 105 synthesised effects and loops (86 + 19 from P5c) | `tools/audio/synth_sfx.py` -> `SourceArt/Audio/*.wav` -> `/Game/Audio/SFX` |
| Sound classes `SC_Master` > `SC_SFX`, `SC_Music`, `SC_UI`, `SC_Ambience`, and mix `SM_Default` | `/Game/Audio/Control` |
| Attenuation `ATT_GunFar` (250 m), `ATT_GunNear` (60 m), `ATT_Enemy` (45 m), `ATT_Footstep` (25 m), `ATT_World` (120 m), `ATT_UI` (2D) | `/Game/Audio/Attenuation` |
| C++ helper `ULDSSound` | `Source/LatterDaySaints/Audio/LDSSound.h/.cpp` |
| Ambience, auto-spawned | `Source/LatterDaySaints/Audio/LDSAmbience.h/.cpp` |

Regenerate: `python tools/audio/synth_sfx.py [name ...]`, then run `tools/unreal/import_audio.py` headless. Check levels with `python tools/audio/wave_stats.py`, load every asset with `tools/audio/verify_audio.py` (headless) and the PIE ambience check with `tools/audio/pie_audio_check.py`.

The recipes are ported from `src/main.js` (`gunSound`, `tone`, `hiss`, `bell`, `swish`, `boom`, `growl`, `footstep`, `lashSnd`, the crickets/birds/owl in `soundFrame`, the buzz, the fire crackle) and `src/ambience.js` (creek and rain noise beds), then layered: every gun is a transient crack + filtered body + sine thump + sub boom + reverb tail, the creatures are formant voices, and so on.

## P5c additions (new sounds, mix, interior)

New sounds (all from `tools/audio/synth_sfx.py`; stereo beds are made DC-free):

| Sound | Length | Use |
|---|---|---|
| `thunder`, `thunder_2`, `thunder_3` | 5.2 / 4.6 / 5.8 s | `LDSSound::PlayNamedAtLocation("thunder")` picks one of the three at random; the atmosphere director already calls it |
| `rain_light`, `rain_heavy` (loops) | 14 s | played by the ambience actor (below) |
| `amb_night` (loop) | 24 s | night insects, owl, frogs; ambience actor |
| `amb_storm` (loop) | 20 s | storm wind; ambience actor |
| `dig` | 0.9 s | shovel into earth; `Campaign/LDSCampaignDigSpot.cpp` |
| `plank_tear`, `plank_board` | 1.1 / 1.0 s | `World/LDSBreach.cpp` |
| `portal_hum` (loop), `portal_whoosh` | 6 s / 1.4 s | `World/LDSPortal.cpp` |
| `relic_spawn`, `relic_take` | 3.2 / 3.0 s | `World/LDSRelic.cpp` |
| `forge_hammer`, `forge_quench` | 1.6 / 1.8 s | `World/LDSForge.cpp` (`forge_quench` is not hooked yet: play it after the hammer) |
| `sting_wave_start`, `sting_wave_end` | 4.0 / 4.5 s | played by the ambience actor on wave edges (the browser has no stings; these use its drone-chord voicing) |
| `music_drone` (loop) | 28 s | the browser's CHORDS pad, in `SC_Music`; always on via the ambience actor (`lds.Audio.MusicPad`) |

Mix and voices (`ULDSSound`):
- Voice limits per sound group (footsteps 4, enemy vocals 8, weapon mechanics 4, explosions and thunder 4, planks 3, bee buzz 3, anything else 6) with a minimum gap between starts. Skipped plays are logged at `lds.Audio.Verbose 2`.
- Distance cull before spawning: sounds beyond their attenuation preset's reach (GunFar 280 m, GunNear 75 m, Enemy 55 m, Footstep 32 m, World 135 m) are never spawned. `lds.Audio.CullScale` scales it, 0 turns it off.
- `lds.Audio.Verbose 1` logs every play (name, distance, voices); gunshots now go through the same path.
- Attenuation presets GunFar, Enemy, Footstep and World have occlusion on (visibility trace, low-passed and quieter behind geometry); set in `tools/unreal/import_audio.py`, re-applied on every run.

Ambience actor, new behaviour (`Audio/LDSAmbience.cpp`):
- Weather beds follow the atmosphere director, polled four times a second: `rain=` and `stars=` are read from `Describe()` and the preset name picks storm wind (Storm 1.0, RedMist 0.45, any heavy rain 0.6). Night fades `amb_night` in with the stars, rain crossfades light to heavy at about 0.45 to 0.85, and fair-weather beds duck by up to 75% in rain or storm. A cleaner interface would be a `GetRain()` / `GetNight()` pair on the director (see needs below).
- Interior: roof trace (7 m up) and eight wall traces (9 m) at 5 Hz; indoors when the roof is hit and at least 5 of 8 walls are, held for 3 polls (0.6 s). Then `UGameplayStatics::ActivateReverbEffect` with a runtime `UReverbEffect` (decay 0.5 to 1.8 s from room size) and the outdoor beds drop to 40%; rain on the roof stays audible. Log: `LogLDSAudio: Interior reverb ON/OFF`. `lds.Audio.Interior 1/0/-1` forces on/off/automatic.
- Stings: `sting_wave_start` when the wave number changes and a wave is running, `sting_wave_end` when the lull begins after a wave. `lds.Audio.Stings 0` turns them off.
- Check: `tools/audio/pie_audio_p5c.py` (full editor, listen-free; look for `[p5c]` and `LogLDSAudio`).

## Ambience: already wired

`ULDSAudioSubsystem` (a `UWorldSubsystem`) is created in every game and PIE world automatically. On `OnWorldBeginPlay` it pushes `SM_Default` and spawns a transient `ALDSAmbienceActor`. That actor plays two 2D stereo 30 s loops, `amb_woods` and `amb_town`, equal-power cross-faded by the listener's distance to the town centre (42000, 0 cm; fully town inside 110 m, fully woods beyond 240 m). Nobody needs to place anything. `lds.Audio.Ambience 0` turns it off. Log category: `LogLDSAudio`.

## API (`#include "Audio/LDSSound.h"`, all static, Blueprint callable)

```
ULDSSound::PlayGunshot(World, ELDSGunFamily, Location, Volume = 1)
ULDSSound::PlayGunshotById(World, FName WeaponId, Location, Volume = 1)     // "pistol", "pump", "flame" ... maps via FamilyFromWeaponId
ULDSSound::PlayEnemySound(World, ELDSEnemySound, ELDSEnemyEvent, Location, Volume = 1)
ULDSSound::PlayWeaponEvent(World, ELDSWeaponEvent, Location, Volume = 1)    // MagOut MagIn Rack ShellIn DryFire MeleeSwish(Heavy) MeleeHit(Heavy/Metal)
ULDSSound::PlayFootstep(World, ELDSSurface /*Dirt|Wood*/, Location, bRunning)
ULDSSound::PlayUI(World, FName, Volume = 1)       // click wave hit headshot kill deny purchase perk mystery chime win hurt hurt_low death
ULDSSound::PlayNamedAtLocation(World, FName SfxName, Location, ELDSAttenuation, Volume, Pitch)   // bell_toll, door_open, explosion ...
ULDSSound::StartLoopAttached(Component, FName, ELDSAttenuation, Volume, FadeIn)   // minigun_loop, flame_loop, bee_buzz; FadeOut on the result
ULDSSound::SetBusVolume(World, ELDSAudioBus, Volume, FadeTime)
```

Assets load lazily by soft path, are cached, and every call adds about +-5% pitch and +-8% volume. A missing asset logs once and is skipped. All calls are no-ops on a dedicated server.

Gun families and the browser keys they came from: Pistol `pistol`; Revolver `revolver`; MachinePistol `mpistol`; SMG `smg`; Carbine `carbine`; BattleRifle `battle`; LeverRifle `lever`; Sniper `bolt`; LMG `lmg`; Minigun `minigun` (one shot `minigun_shot`, loop `minigun_loop`); Shotgun `pump`; SawnOff `sawn`; AutoShotgun `autoshot`; Rocket `rocket` (launch; `explosion` for the blast); Grenade `nade`; Crossbow `crossbow`; Rail `rail`; Plasma `plasma`; Ray `ray`; Flamethrower `flame` (`flame_loop` for sustained fire, `flame_end` on release); Flare `flint`; Musket (Zouave).

## Hookup status (P5c audit)

Done by owners: gunshots, dry fire, melee swish and hit, reload mag-out and the per-weapon reload events, fire loops (`LDSWeaponComponent`); explosion (`LDSWeaponFX`); every enemy through `ALDSEnemy::PlaySfx` (alert, attack, hurt, death, rise), musket, craftsman wrap, ground crack slam, bees, Rig bells and explosions; footsteps and hurt/death (`LDSCharacter`); hit/kill markers (`LDSHUDSubsystem`); wave bell, muster bell and `wave` (`LDSWaveDirector`); door open (`LDSDoor`); shop sounds (`LDSShopComponent`, which covers wall buys, perks and mystery boxes); drops and gavel; menu; bus volumes (`LDSMenuSettings`); progression chime/win.
Done in P5c: breach planks (`LDSBreach.cpp` `ApplyBoards`), portal hum and whoosh (`LDSPortal.cpp`), forge hammer (`LDSForge.cpp` `Interact`), relic spawn and take (`LDSRelic.cpp`), dig thuds (`LDSCampaignDigSpot.cpp` `DigSound`, every eighth of the dig, also on clients through `OnRep_DigPct`), thunder variants (inside `PlayNamedAtLocation`), stings and weather beds (ambience actor).

Still missing, per owner (these files are being edited by others, so P5c did not touch them):
- `Weapons/LDSWeaponComponent.cpp`: `MeleeHitMetal` is never used (play it when the melee trace hits a metal surface or a Rig); `ShellIn` for shotgun-style reload loops if the reload has no per-shell events.
- `Weapons/LDSProjectile.cpp`: includes `LDSSound.h` but has no call. Rocket in flight: `ULDSSound::StartLoopAttached(Mesh, "flame_loop", ELDSAttenuation::GunNear, 0.5f)` and `FadeOut(0.1f, 0)` on the returned component at explosion; bolt/arrow impact: `PlayNamedAtLocation(this, "melee_hit", Hit.ImpactPoint, ELDSAttenuation::GunNear, 0.7f)` in `OnHitSurface`.
- `World/LDSDoor.cpp`: only `door_open`. Play `door_close` in `ResetDoor()` (same call, `TEXT("door_close")`).
- `Enemies/LDSHound.cpp`: `Howl` is never requested: call `PlaySfx(ELDSEnemyEvent::Howl)` occasionally while idle and when a wave starts.
- `Enemies/LDSRuffian.cpp`: roar on spawn is covered by `Alert`; nothing else needed.
- `World/LDSDrop.cpp` is done, but a drop appearing (spawn) is silent: `PlayNamedAtLocation(this, "relic_spawn", GetActorLocation(), ELDSAttenuation::World, 0.7f, 1.3f)` in `BeginPlay`.
- Atmosphere (`Atmosphere/LDSAtmosphereDirector.h`): please add `float GetRain() const { return Cur.Rain; }`, `float GetStars() const { return Cur.Stars; }`, `float GetStorm() const { return Cur.Storm; }` so the ambience actor can stop parsing `Describe()`.
- `Modes/*` and `Menu/*`: nothing is required; the explore director already rings bells.

## Hookup list (for the file owners)

Weapons, `Weapons/LDSWeaponComponent.cpp`
- `FireOnce()`, after the shot is accepted (also on remote clients if a multicast exists): `ULDSSound::PlayGunshotById(this, Key, MuzzleLocation)`. For the minigun and flamethrower (rate <= 0.05 s) either call per shot, or start `StartLoopAttached(Muzzle, "minigun_loop" / "flame_loop")` on `StartFire()` and `FadeOut(0.1, 0)` on `StopFire()`.
- `FireOnce()` when the magazine is empty: `PlayWeaponEvent(this, ELDSWeaponEvent::DryFire, Loc)`.
- `MeleeSwing()`: `MeleeSwish` (`MeleeSwishHeavy` for `maul`) on swing, `MeleeHit` / `MeleeHitHeavy` / `MeleeHitMetal` when the trace hits something.
- `Reload()` / `FinishReload()`: `MagOut` at the start, `MagIn` about 60% in, `Rack` at the end. Shotgun-style reloads loop `ShellIn`. These could also be fired from anim notifies in `Weapons/LDSViewModelAnimInstance.cpp`.

Projectiles, P4a (rocket, grenade, bolt)
- On explode: `PlayNamedAtLocation(this, "explosion", Loc, ELDSAttenuation::GunFar)`.
- Rocket in flight: `StartLoopAttached(Mesh, "flame_loop", ELDSAttenuation::GunNear, 0.5)` is a decent stand-in.

Enemies, `Enemies/*`
- `LDSEnemy.cpp` `HandleDeath()`: `PlayEnemySound(this, Type, ELDSEnemyEvent::Death, GetActorLocation())`; on taking damage: `Hurt`.
- `LDSZouave.cpp` `Think()` when it first notices a target: `Alert`; `Stab()`: `Attack`; `FireMusket()`: `PlayGunshot(this, ELDSGunFamily::Musket, MuzzleLoc)`. The rise animation start: `Rise`.
- `LDSHound.cpp` `Think()` lunge: `PlayEnemySound(..., Wolf, Attack)`; `Howl` occasionally while idle or when a wave starts.
- `LDSCraftsman.cpp` `TryLash()`: `PlayEnemySound(..., Craftsman, Attack)` (lash); `BeginHold()`: `PlayNamedAtLocation(this, "craftsman_wrap", ...)`; `OnDied()`: `Death`.
- `LDSRuffian.cpp` `OnMeleeLanded()`: `PlayEnemySound(..., Ruffian, Attack)` (the slam); `Alert` roars on spawn. `Enemies/LDSGroundCrack.cpp` spawn: `PlayNamedAtLocation(this, "ruffian_slam", ...)`.
- `LDSRigAttackComponent.cpp` `StartShockwave()` / `StartStrikes()`: `PlayNamedAtLocation(this, "bell_deep", ...)` and `explosion`. The Rig awakening: `bell_deep`.
- Bees (flyers): `StartLoopAttached(Root, "bee_buzz", ELDSAttenuation::Enemy)`.

Player, `Player/LDSCharacter.cpp`
- `Tick()` footsteps: when `bob` crosses a half-cycle and speed > 50 cm/s, `PlayFootstep(this, Surface, FeetLoc, bSprinting)`. Use `Wood` when the floor hit's physical material or actor tag says wood (town interiors and porches), otherwise `Dirt`.
- On damage taken: `PlayUI(this, "hurt")` (and `hurt_low` under 25% health, `death` when downed).

Game and HUD
- `UI/LDSHUDSubsystem.cpp` `HandleWeaponHit()`: `PlayUI(World, bHeadshot ? "headshot" : "hit")`; `HandleEnemyDied()` when the local player got the kill: `PlayUI(World, "kill")`; `PopPoints()` is silent.
- `Game/LDSWaveDirector.cpp` `BeginWave()`: `PlayUI(this, "wave")` (or `PlayNamedAtLocation(this, "bell_toll", PlayerLoc, ELDSAttenuation::UI)`); `CallNextWave()` (muster bell): `bell_muster`; Rig awakening: `bell_deep`; match won: `PlayUI(this, "win")`.
- `Interaction/LDSInteractComponent.cpp` `ServerUse` success paths (client side message handler): door `PlayNamedAtLocation(.., "door_open"/"door_close", DoorLoc)`; buy wall-gun or door `PlayUI("purchase")`; perk `PlayUI("perk")`; mystery box `PlayUI("mystery")`; not enough points `PlayUI("deny")`.
- Perk, relic, honey and double-points pickups (P3c): `PlayUI("chime")`.

Settings menu, when one exists: `ULDSSound::SetBusVolume(this, ELDSAudioBus::Music, v)` etc.

## Notes
- Music: the browser has only a drone chord pad (`CHORDS` in `main.js`), no stings. `music_drone` is that pad (4 chords, 28 s loop) and the two stings are built from the same voicing. The ambience actor plays `music_drone` as an always-on bed at half the Music bus (0.7× indoors), like the browser; `lds.Audio.MusicPad 0` turns it off.
- The 7 MP3 recordings clip at full scale in the originals (peak 1.0). They are imported as is and are used by the browser at gain < 1. `SC_SFX` volume can be lowered if they are ever used raw. The synthesised gunshots use the layered versions, not the recordings; the recordings are available as `/Game/Audio/Imported/*` for anyone who wants the real gun transient.
- Minigun and flamethrower per-shot calls can pile up voices; prefer the loops.
