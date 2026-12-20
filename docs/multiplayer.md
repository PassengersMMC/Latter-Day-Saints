# Multiplayer (P7)

LAN / direct-IP listen server, 1-4 players. Steam and EOS are deferred.

## Hosting and joining
- Menu: "Host co-op", "Duel (host)", "Gun game (host)", "Join (IP on clipboard)" (falls back to 127.0.0.1).
- Console: `LDSHost [map] [mode]`, `LDSJoin <ip>`, or raw `open L_Valley?listen` / `open <ip>`.
- PvP options: `L_Valley?listen?mode=duel|gungame[&goal=N]`.

## Replication design
- ASC lives on `ALDSPlayerState`; health replicates, `IsDead()` = `bDead || Health <= 0`.
- Enemies: server-driven; death replicated (`bDead`, `DeathVariant`, `OnRep_Dead`); one-shot clips and sfx are unreliable multicasts; clients derive locomotion loops from replicated velocity.
- Waves: `ALDSWaveDirector` is always relevant, `Wave` has an OnRep for the sting.
- Economy: per-player points/perks on PlayerState (`ULDSShopComponent` is a default subobject); mystery box (spot, rolling, result) and muster bell replicate.
- Weapons: `ServerFire` with seeded traces, server applies damage. `MulticastShotFx` shows tracers/sound to others; `ClientHit` gives hit markers to the remote shooter.
- Downed/revive: a downed `ALDSCharacter` is an `ILDSInteractable` ("F - Raise"), revives at 50% HP, +100 points.
- Movement: sprint/slide are sent with `ServerSetSprinting`/`ServerSlide` to avoid CMC corrections.

## PvP (`ALDSPvpDirector`)
- Waits for 2+ players, then resets and teleports players to spread-out spawns. Respawn 3 s, 12 hp/s regen after 4 s unhurt.
- Duel: first to goal kills (default 5). Gun game: 11-weapon ladder ending on the knife (claw); a kill advances the rung.
- Player-vs-player damage is blocked outside a live match (`PlayerHitBlocked`). Shop interaction is denied in PvP.
- Winner banner to all, new match after 6 s. Score plate drawn on every machine.

## Console
`LDSNet <tag>` (logs `[netcheck]` state), `LDSPvp duel|gungame [goal] | stop | win | status`, `LDSUseNow`, `LDSDownOther`.

## Testing
`bash tools/unreal/run_mp_check.sh [coop|duel|gungame]` starts host and client (`tools/unreal/pie_mp.py`); logs in `Saved/Logs/MpHost.txt` / `MpClient.txt`. Wrap with `tools/lock/editor_run.sh`.
Verified with 2 instances over 127.0.0.1: connect, replicated wave/enemy/player state (`[netcheck]`), duel (host 4 kills / client 1 seen in `[pvp]` lines) and gun game (rungs advance 0-5 on both sides).

## Known gaps
- Enemy telegraph light and Craftsman lash visuals are server-only.
- Progression/achievements are host-only.
- Atmosphere/weather not synced.
- No bees or loadout choice in duels.
- Downed players' weapons still take hits/points; sprint toggle can cause small corrections.
- Far actors (town, mystery box) replicate only when net-relevant.
- Steam/EOS deferred.

## Coop run caveat
Verified in the coop run: both players and the wave director replicate, a downed player is raised by the other (health 0/dead 1 then 57, reviver +100 points, seen on both sides). NOT verified: purchases (door/perk/box/forge) from the client - points stayed at 500 and doors stayed 0/8 after F, because the `LDSPoints` cheat and positioning in the script did not result in a purchase. Enemy kills by the client's shots were also not captured in that run. Treat shop replication as untested over the wire.
