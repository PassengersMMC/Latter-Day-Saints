# Balance (Phase I3)

The browser game is the reference (`src/main.js`; numbers extracted to `Data/*.csv|json`, see `Data/README.md`). This page compares the port against it, lists what was changed on purpose, and has the tables. Regenerate the tables with `python tools/balance/ttk_table.py [ttk|waves|economy]`; check the live game with the `LDSTtk` console command (below).

## Port against browser

| Thing | Browser | Port | Verdict |
|---|---|---|---|
| Enemy base HP, speed, damage, cooldown, reach | `MOBS` (main.js 5695-5703, 7494) | class constructors `LDS*.cpp`: same values (distances and speeds x100 for cm) | match |
| Monster HP scaling | hp x (1 + 0.04 wave); ruffian x (1 + wave/15); rig x (1 + 0.6 per extra player) | `ALDSEnemy::SetWave` / `ComputeHealthScale`, `LDSRuffian.h`, `LDSRigBoss.cpp` | match (checked live, see Measured) |
| Speed scaling | x (1 + min(0.5, 0.02 wave)) | `ALDSEnemy::SetWave` | match |
| Wave size and mix | `waveList` (7566): round(3 + 1.75 n), brutes, wisps, hounds every 5th, bees, ruffians, rig every 10th | `ALDSWaveDirector::BuildWaveList` | match, except the hounds come as one pack (intentional) |
| Lull, first delay, trickle, alive cap | 75 s, 100 s, 0.7 s, 5 + min(7, wave), global 22 | `ALDSWaveDirector` (`Lull`, `FirstLull`, `TrickleInterval`, `MaxAlive`, cap) | match |
| Kill bounty | rig 600, colonel 900, captain 400, ruffian 250, brute 130, wisp 80, bee 30, else 60 | `KillBounty` in each class; `LDSEnemies::Bounty` | match |
| Points per hit | max(1, round(dmg / 3)) | `ReportHit` used round(dmg / 3), so a hit under 1.5 damage paid nothing | **fixed** (now max 1) |
| Kill streak bonus | min(200, 25 x run) from run 2, 4.5 s window | `ULDSProgressionSubsystem` | match |
| Starting points, boards | 500, 10 a plank | `ALDSPlayerState::StartingPoints`, `ALDSBreach::PointsPerPlank` | match |
| Weapon damage, rate, magazine, reload (x0.65), spread, range, head multiplier | `GUNS` | `Data/weapons.csv` -> `DT_Weapons`, read by `ULDSWeaponComponent` | match |
| Spread aimed / moving | x0.45 aimed, up to +60% by 4 m/s | `ComputeSpread` | match |
| Damage per zone | head 2 (bolt 2.2), neck 1.5, chest 1, arm .75, leg .6 | `ULDSCombatLibrary::HitZoneMultiplier` | match |
| Forge, perks, attachments | x(1 + .25 level), punch x1.3, attachment fx | `ULDSShopComponent`, `GetAttachmentMultiplier` | match |
| Musket hit chance | clamp(.86 - .021 d - .07 v, .18, .86) | `ALDSZouave::FireMusket` | match |
| Melee timing | hits at the instant of the attack | wind-up before the hit (`MeleeWindup`) | intentional, see readability |
| Flamethrower | burn is visual only | burns 2.2 s at 10 dps | intentional (Data/README) |
| View kick | camera pitch kick `min(.055, 0.006 + dmg x pellets x .00022)` rad, x0.7 aimed, decays e^-17t, aim not affected | real recoil on the controller, with recovery (below) | intentional |
| Walk bob, footsteps | bob += dt x v x 3.6, 2.2 cm, a step every pi of bob (87 cm) | bob and steps tied together, 98 cm walking, 150 cm sprinting | intentional |

Nothing in the wave curve, HP scaling, bounties or prices diverged, so none of it was changed. The curve is the browser's.

## Day cycle (decided after this pass)

Waves now run on a time-of-day cycle (another agent's work in `LDSWaveDirector`/`LDSAtmosphereDirector`): the day is the lull, each normal wave opens in the afternoon with living mobs only (Craftsman, ruffian, bee), then sunset and the rest at night; every 5th wave is a red-sun boss wave with everything. That splits `BuildWaveList`'s output without changing its size, and may turn some early shamblers into bees. The tables below are the queue before the split. Counts, HP and bounties are unchanged, so the totals still hold; only the order and the alive cap's effect on pacing differ. If the afternoon half feels thin or the night half too heavy, tune counts and HP scaling, not the split.

## Time to kill (every pellet on the chest)

| Weapon | Dmg x pellets | Rate s | Mag | Reload s | Sustained DPS | Shambler w1 | Shambler w10 | Brute w10 | Ruffian w10 | Captain w10 | Colonel w10 | Brute head w10 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| pistol | 22 x 1 | 0.17 | 12 | 0.715 | 96 | 3 / 0.3s | 4 / 0.5s | 14 / 2.9s | 40 / 8.8s | 58 / 12.6s | 153 / 34.4s | 7 / 1.0s |
| revolver | 48 x 1 | 0.42 | 6 | 1.235 | 77 | 2 / 0.4s | 2 / 0.4s | 7 / 3.8s | 19 / 11.3s | 27 / 15.9s | 70 / 42.6s | 4 / 1.3s |
| mpistol | 12 x 1 | 0.065 | 22 | 0.845 | 116 | 6 / 0.3s | 7 / 0.4s | 26 / 2.5s | 73 / 7.2s | 105 / 10.1s | 280 / 28.3s | 13 / 0.8s |
| sawn | 9 x 9 | 0.5 | 2 | 1.04 | 79 | 1 / 0.0s | 2 / 0.5s | 4 / 2.5s | 11 / 10.2s | 16 / 14.8s | 42 / 41.3s | 2 / 0.5s |
| ray | 25 x 1 | 0.3 | 20 | 0.91 | 72 | 3 / 0.6s | 4 / 0.9s | 13 / 3.6s | 35 / 11.1s | 51 / 16.8s | 135 / 45.7s | 7 / 1.8s |
| flint | 85 x 1 | 0.5 | 1 | 1.56 | 41 | 1 / 0.0s | 1 / 0.0s | 4 / 6.2s | 11 / 20.6s | 15 / 28.8s | 40 / 80.3s | 2 / 2.1s |
| smg | 15 x 1 | 0.072 | 32 | 1.04 | 144 | 5 / 0.3s | 6 / 0.4s | 21 / 1.4s | 58 / 5.1s | 84 / 8.1s | 224 / 22.3s | 11 / 0.7s |
| carbine | 20 x 1 | 0.1 | 30 | 1.235 | 142 | 4 / 0.3s | 5 / 0.4s | 16 / 1.5s | 44 / 5.5s | 63 / 8.7s | 168 / 22.9s | 8 / 0.7s |
| battle | 36 x 1 | 0.2 | 20 | 1.365 | 134 | 2 / 0.2s | 3 / 0.4s | 9 / 1.6s | 25 / 6.2s | 35 / 8.2s | 94 / 24.1s | 5 / 0.8s |
| lever | 55 x 1 | 0.55 | 7 | 1.56 | 71 | 2 / 0.6s | 2 / 0.6s | 6 / 2.8s | 16 / 11.4s | 23 / 16.8s | 62 / 46.0s | 3 / 1.1s |
| bolt | 96 x 1 | 1.1 | 5 | 1.69 | 67 | 1 / 0.0s | 1 / 0.0s | 4 / 3.3s | 10 / 11.6s | 14 / 17.7s | 35 / 47.5s | 2 / 1.1s |
| pump | 10 x 9 | 0.8 | 6 | 1.69 | 83 | 1 / 0.0s | 1 / 0.0s | 4 / 2.4s | 10 / 8.9s | 14 / 13.8s | 38 / 39.7s | 2 / 0.8s |
| autoshot | 8 x 7 | 0.27 | 8 | 1.625 | 118 | 2 / 0.3s | 2 / 0.3s | 6 / 1.4s | 16 / 5.7s | 23 / 9.2s | 60 / 27.3s | 3 / 0.5s |
| lmg | 19 x 1 | 0.085 | 80 | 2.6 | 162 | 4 / 0.3s | 5 / 0.3s | 17 / 1.4s | 46 / 3.8s | 67 / 5.6s | 177 / 20.2s | 9 / 0.7s |
| minigun | 11 x 1 | 0.04 | 160 | 2.925 | 189 | 6 / 0.2s | 8 / 0.3s | 28 / 1.1s | 79 / 3.1s | 115 / 4.6s | 306 / 15.1s | 14 / 0.5s |
| rocket | 115 x 1 | 1.2 | 1 | 1.56 | 42 | 1 / 0.0s | 1 / 0.0s | 3 / 5.5s | 8 / 19.3s | 11 / 27.6s | 30 / 80.0s | 2 / 2.8s |
| nade | 90 x 1 | 0.75 | 4 | 1.95 | 73 | 1 / 0.0s | 1 / 0.0s | 4 / 2.2s | 10 / 10.7s | 14 / 15.6s | 38 / 45.3s | 2 / 0.8s |
| plasma | 17 x 1 | 0.09 | 50 | 1.43 | 143 | 4 / 0.3s | 5 / 0.4s | 19 / 1.6s | 51 / 5.9s | 75 / 8.1s | 198 / 22.0s | 10 / 0.8s |
| rail | 125 x 1 | 1.5 | 3 | 1.95 | 58 | 1 / 0.0s | 1 / 0.0s | 3 / 3.0s | 7 / 12.9s | 11 / 20.9s | 27 / 54.6s | 2 / 1.5s |
| crossbow | 72 x 1 | 0.3 | 1 | 0.975 | 56 | 1 / 0.0s | 2 / 1.3s | 5 / 5.1s | 13 / 15.3s | 18 / 21.7s | 47 / 58.6s | 3 / 2.5s |
| flame | 5 x 1 | 0.05 | 120 | 2.275 | 73 | 13 / 0.6s | 17 / 0.8s | 62 / 3.1s | 174 / 10.9s | 252 / 17.1s | 672 / 44.9s | 31 / 1.5s |
| claw | 62 x 1 | 0.5 | - | 0 | 124 | 2 / 0.5s | 2 / 0.5s | 5 / 2.0s | 14 / 6.5s | 21 / 10.0s | 55 / 27.0s | 3 / 1.0s |
| sword | 78 x 1 | 0.7 | - | 0 | 111 | 1 / 0.0s | 2 / 0.7s | 4 / 2.1s | 12 / 7.7s | 17 / 11.2s | 44 / 30.1s | 2 / 0.7s |
| maul | 110 x 1 | 1.05 | - | 0 | 105 | 1 / 0.0s | 1 / 0.0s | 3 / 2.1s | 8 / 7.4s | 12 / 11.6s | 31 / 31.5s | 2 / 1.1s |
| trowel | 40 x 1 | 0.32 | - | 0 | 125 | 2 / 0.3s | 3 / 0.6s | 8 / 2.2s | 22 / 6.7s | 32 / 9.9s | 84 / 26.6s | 4 / 1.0s |

Cells are `shots / seconds` (every pellet on the chest; the last shot's own delay isn't counted; head row uses the weapon's head multiplier). Shambler 60 hp, brute 220, ruffian 520, captain 900, colonel 2400 at wave 0; HP x (1 + 0.04 wave), ruffian x (1 + wave/15).



Reading it: a carbine kills a wave-10 shambler (84 hp) in 5 rounds and 0.4 s, a wave-10 Craftsman (308 hp) in 16 rounds and 1.5 s, a ruffian (867 hp) takes 44 rounds and 5.5 s. A headshot halves the brute's time on most guns. The pump (90 a shot) one-shots shamblers to wave 12, the bolt rifle (96) to wave 15. The colonel (2400 hp) is a campaign boss: 15 to 80 s of fire, which is the browser's design.

## Wave curve

| Wave | Monsters in the queue | Shambler | Wisp | Brute | Hounds | Bees | Ruffians | Rig | Alive cap | HP x | Speed x | Ruffian HP | Brute HP | Bounty total | Hit points ~ |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 1 | 6 | 5.0 | 0.0 | 0.0 | 0 | 1 | 0 | 0 | 6 | 1.04 | 1.02 | 555 | 229 | 330 | 110 |
| 2 | 9 | 4.5 | 2.5 | 0.0 | 0 | 2 | 0 | 0 | 7 | 1.08 | 1.04 | 589 | 238 | 530 | 148 |
| 3 | 10 | 5.1 | 1.4 | 1.5 | 0 | 2 | 0 | 0 | 8 | 1.12 | 1.06 | 624 | 246 | 673 | 273 |
| 5 | 21 | 7.7 | 1.7 | 2.6 | 5 | 3 | 1 | 0 | 10 | 1.20 | 1.10 | 693 | 264 | 1575 | 760 |
| 8 | 22 | 10.9 | 1.8 | 4.3 | 0 | 5 | 0 | 0 | 12 | 1.32 | 1.16 | 797 | 290 | 1508 | 775 |
| 10 | 37 | 13.4 | 1.7 | 5.9 | 7 | 6 | 2 | 1 | 12 | 1.40 | 1.20 | 867 | 308 | 3405 | 1748 |
| 15 | 47 | 18.6 | 0.4 | 10.0 | 9 | 6 | 3 | 0 | 12 | 1.60 | 1.30 | 1040 | 352 | 3919 | 3032 |
| 20 | 59 | 22.8 | 0.0 | 15.2 | 11 | 6 | 3 | 1 | 12 | 1.80 | 1.40 | 1213 | 396 | 5534 | 4323 |
| 25 | 68 | 28.2 | 0.0 | 18.8 | 12 | 6 | 3 | 0 | 12 | 2.00 | 1.50 | 1387 | 440 | 5786 | 5608 |
| 30 | 78 | 33.6 | 0.0 | 22.4 | 12 | 6 | 3 | 1 | 12 | 2.20 | 1.50 | 1560 | 484 | 7178 | 7022 |

Expected counts use the browser's pick table (brute if r < min(.4, .15 + .013 n) from wave 3, else wisp if r < .36 from wave 2, else shambler). Hit points are round(damage/3) per hit, so about hp/3 for the wave if nothing is wasted.



The live-monster cap rises from 6 to 12 by wave 7, so from wave 8 the queue drains as fast as you kill (trickle 0.7 s). HP growth is linear and slow (x2.2 at wave 30) while the brute share grows to a third of the wave, which is where the pressure comes from. Waves 5, 10, 15... bring hounds and ruffians; every 10th brings the Rig.

## Economy

| Item | Cost | Wave-1 kills of shamblers to afford it |
|---|---|---|
| Wall: Mosin rifle | 500 | 6 |
| Wall: Luger | 600 | 7 |
| Door: The general store | 750 | 9 |
| Door: The post office | 750 | 9 |
| Wall: Grease gun | 1000 | 12 |
| Wall: Sledgehammer | 1000 | 12 |
| Door: The Guyandotte House | 1000 | 12 |
| Door: The smithy | 1000 | 12 |
| Door: The livery | 1000 | 12 |
| Wall: M4A1 | 1200 | 15 |
| Door: The Chapman house, back | 1250 | 15 |
| Door: The church | 1250 | 15 |
| Wall: Pump shotgun | 1500 | 19 |
| Wall: Crossbow | 1500 | 19 |
| Perk: Acacia Ale | 1500 | 19 |
| Perk: Keystone Kola | 1500 | 19 |
| Door: The Chapman house | 1500 | 19 |
| Wall: AK-47 | 1800 | 22 |
| Perk: Level Lager | 1800 | 22 |
| Wall: Suomi KP | 2000 | 25 |
| Perk: Fellowcraft Fizz | 2000 | 25 |
| Perk: Plumb Line Punch | 2000 | 25 |
| Perk: Tyler's Tonic | 2500 | 31 |

A shambler pays 60 for the kill plus about 20 for the hit points (60 hp / 3). Start with 500 points; boarding a breach pays 10 a plank.


Income per wave (`Bounty total` plus `Hit points` above): about 440 points in wave 1, 950 in wave 3, 2300 in wave 5, 5100 in wave 10, 9900 in wave 20. A first 1000 point wall gun or door is one to two waves of income; the 2000+ items (perks, LMG) come around waves 4 to 6. The port pays the same bounties as the browser, so nothing was changed.

## Measured (PIE, `LDSTtk` through the real damage pipeline)

`LDSTtk <weapon|all> <enemy|all> [wave] [head]` spawns the enemy at that wave and lands the weapon's shots through `ULDSCombatLibrary::ApplyDamage` on a virtual clock (rate, magazine, reload x0.65). `LDSFire start|stop` holds the trigger. `tools/unreal/pie_feel_i3.py` runs the lot in PIE and logs `[ttk]`, `[i3][recoil]`, `[i3][bob]`, `[i3][enemy]` and `[i3][thunder]` lines.

Run `Saved/Logs/I3.txt` (500 `[ttk]` lines). Live health and shot counts equal the analytic tables above, so the port's HP scaling and damage pipeline match the browser:

| Weapon vs enemy | Wave 1 | Wave 10 | Wave 20 |
|---|---|---|---|
| carbine vs shambler | hp 62, 4 shots, 0.30 s | hp 84, 5 shots, 0.40 s | hp 108, 6 shots, 0.50 s |
| carbine vs Craftsman | hp 229, 12 shots, 1.10 s | hp 308, 16 shots, 1.50 s | see log |
| carbine vs ruffian | hp 555, 28 shots, 2.70 s | hp 867, 44 shots, 5.53 s | see log |
| pump vs ruffian | 7 shots, 6.49 s | 10 shots, 8.89 s | see log |

Other checks in the same run:
- Recoil (carbine held 2.4 s, hip): pitch climbs about 4 degrees a second and reaches the 7 degree cap at 1.7 s, with a few tenths of a degree of side walk. After release it settles from 7.00 to 2.46 degrees in about 0.8 s (65% of the climb returned, 35% stays).
- Enemy wind-up: a ruffian swing glows 0 -> 55 -> 148 -> 299 -> 510 over 0.5 s and cuts out when the blow lands. Heavy footsteps (`step_dirt_*`), `ruffian_roar` and `ruffian_slam` played on approach and at the wind-up.
- Thunder: `LDSAtmos flash 1.5` logged the flash, then `thunder` (`thunder_2`) played 1.5 s later (vol 0.80, pitch 1.00).
- Head bob: the scripted walk did not move the pawn (speed 0), so the camera height range (4.4 cm) is not a walking figure; the bob and stride were not measured in motion, only compiled and run without errors. Needs a hands-on check.


## Feel changes (all tunable with console variables)

| Cvar | Default | What |
|---|---|---|
| `lds.Feel.RecoilScale` | 1 | camera recoil per shot x the browser's kick formula (0.006 + dmg x pellets x 0.00022 rad, x0.7 aimed, x attachment `Kick`). 0 = off. Scaled by rate so fast guns don't climb faster per second than slow ones (kick x clamp(rate / 0.1, .25, 1)); the flamethrower x0.3 |
| `lds.Feel.RecoilRecover` | 0.65 | fraction of the climb the sights settle back after the trigger is released |
| `lds.Feel.RecoilRate` | 7 | recovery speed per second |
| `lds.Feel.RecoilMaxDeg` | 7 | most a burst can climb |
| `lds.Feel.AdsFovRate` | 14 | FOV ease into aim (scoped guns, `AdsZoom` < 0.35, use two thirds of it) |
| `lds.Feel.StrideWalk` / `StrideSprint` | 98 / 150 cm | distance between footfalls and one head-bob cycle |
| `lds.Feel.HeadBob` / `Breath` | 1 / 1 | head bob (2.2 cm, 1.35x sprinting) and idle breathing; both cut to a quarter while aiming |
| `lds.Feel.Telegraph` | 1 | wind-up glow of enemy swings |
| `lds.Feel.ApproachCues` | 1 | growls and heavy footfalls of approaching enemies |

Recoil pattern: each shot climbs `kick x (1 down to 0.6 over the first 12 shots)` with a fixed side-to-side walk `0.55 sin(0.85 n)` plus 20% noise, so a burst is learnable. A pause of 0.35 s (or 2.5 x the fire interval) starts a new burst. Pulling the mouse down against the climb spends it, so recovery never corrects twice. The shot is fired before the kick is applied, so the first round of a burst goes where the player aimed. ADS speed itself (the view model's 0.139 s crossfade, the browser's) was left as it is.

Readability: wind-ups are longer (hound 0.12 -> 0.2 s, Craftsman 0.3 -> 0.45, ruffian 0.3 -> 0.5, bee 0.18 -> 0.25; the stab, wisp cast and the rest keep theirs). During a wind-up a red glow on the enemy builds to its peak at the moment of the blow (local cosmetic: listen server and single player), and the swing sound plays at the start of the wind-up. On approach, enemies within 18 m growl every 3 to 6 s (louder the nearer, the browser's `growl()` curve), and the Craftsman and ruffian make heavy footfalls from 22 m. Fresnel rim silhouettes were not added: they need per-material work that belongs with the world materials.

Thunder: already synthesised (`thunder`, `thunder_2`, `thunder_3` in `tools/audio/synth_sfx.py`, 4.6 to 5.8 s, peak -1 dB) and played by the atmosphere director after each flash. Now the delay (0.5 to 4.5 s) also sets the strike's distance, volume and pitch (later = farther, quieter, deeper), and `[atmos] lightning` / `[atmos] thunder` lines are logged.
