# Audio

Package P5. Everything here is in place except the calls from gameplay code, which belong to the owners of those files (list at the bottom).

## What exists

| Thing | Where |
|---|---|
| 7 browser MP3s (public domain) converted to WAV with ffmpeg | `SourceArt/Audio/Recorded/*.wav` -> `/Game/Audio/Imported` (`magin magnum magout pistol powder rack rifle`) |
| 86 synthesised effects and loops | `tools/audio/synth_sfx.py` -> `SourceArt/Audio/*.wav` -> `/Game/Audio/SFX` |
| Sound classes `SC_Master` > `SC_SFX`, `SC_Music`, `SC_UI`, `SC_Ambience`, and mix `SM_Default` | `/Game/Audio/Control` |
| Attenuation `ATT_GunFar` (250 m), `ATT_GunNear` (60 m), `ATT_Enemy` (45 m), `ATT_Footstep` (25 m), `ATT_World` (120 m), `ATT_UI` (2D) | `/Game/Audio/Attenuation` |
| C++ helper `ULDSSound` | `Source/LatterDaySaints/Audio/LDSSound.h/.cpp` |
| Ambience, auto-spawned | `Source/LatterDaySaints/Audio/LDSAmbience.h/.cpp` |

Regenerate: `python tools/audio/synth_sfx.py [name ...]`, then run `tools/unreal/import_audio.py` headless. Check levels with `python tools/audio/wave_stats.py`, load every asset with `tools/audio/verify_audio.py` (headless) and the PIE ambience check with `tools/audio/pie_audio_check.py`.

The recipes are ported from `src/main.js` (`gunSound`, `tone`, `hiss`, `bell`, `swish`, `boom`, `growl`, `footstep`, `lashSnd`, the crickets/birds/owl in `soundFrame`, the buzz, the fire crackle) and `src/ambience.js` (creek and rain noise beds), then layered: every gun is a transient crack + filtered body + sine thump + sub boom + reverb tail, the creatures are formant voices, and so on.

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
- No music is synthesised yet. The browser's four-voice drone chord pad (`CHORDS` in `main.js`) is the one thing not ported; `SC_Music` exists for it.
- The 7 MP3 recordings clip at full scale in the originals (peak 1.0). They are imported as is and are used by the browser at gain < 1. `SC_SFX` volume can be lowered if they are ever used raw. The synthesised gunshots use the layered versions, not the recordings; the recordings are available as `/Game/Audio/Imported/*` for anyone who wants the real gun transient.
- Minigun and flamethrower per-shot calls can pile up voices; prefer the loops.
