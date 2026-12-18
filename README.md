# Latter Day Saints

An Unreal Engine 5.9 rebuild of **Chapmanville 1863**, the browser FPS: undead Zouaves, Masonic occultism and anachronistic weapons in 1863 West Virginia.

- [docs/PLAN.md](docs/PLAN.md): the port plan, phases and open decisions.
- [docs/source-game.md](docs/source-game.md): an inventory of the original game and what we can reuse.
- [docs/setup.md](docs/setup.md): setting up a dev machine.

## Status

Phase 0, foundations. The C++ project skeleton is in place: the game module, a first-person character (walk, toggle sprint, jump, crouch, slide, keyboard and gamepad), and the renderer config (software Lumen, Nanite, virtual shadow maps, MegaLights, Substrate, TSR on DX12 SM6).

## Large files

Binary assets are stored with Git LFS **on this PC** (`C:\GameDev\LatterDaySaints-lfs.git`), not on GitHub. GitHub has the code, config, docs and LFS pointers only.

## Layout

| Path | Contents |
|---|---|
| `Source/LatterDaySaints` | Game C++ |
| `Config` | Engine, game and input settings |
| `Content` | Unreal assets (LFS) |
| `SourceArt/BrowserGame` | GLBs and textures from the browser game (LFS) |
| `tools/` | Sync, build and Unreal Python import scripts |
