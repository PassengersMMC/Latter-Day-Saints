# Packaging (Windows, Development)

## Command

`tools/package/package.sh` takes the editor lock (`Saved/.editor_lock`) and runs:

```
"C:/Program Files/Epic Games/UE_5.9/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun \
  -project=<repo>/LatterDaySaints.uproject -platform=Win64 -clientconfig=Development \
  -build -cook -stage -pak -archive -archivedirectory=<repo>/Saved/Packaged \
  -nop4 -utf8output -unattended -compressed
```

Output: `Saved/Packaged/Windows/LatterDaySaints.exe` (`Saved/` is gitignored).
Run it with `LatterDaySaints.exe -windowed -resx=1280 -resy=720 -log`; the log is at
`Saved/Packaged/Windows/LatterDaySaints/Saved/Logs/LatterDaySaints.log`.

`tools/package/smoke.sh` launches the packaged exe (menu, then `open L_Valley`) and takes desktop screenshots with
`tools/package/shot.ps1` into `Saved/pkgshots/`. It also holds the editor lock.

## Time and size

- Warm DDC and an incremental build: about 1m40s (`AutomationTool executed for 0h 1m 40s`), including a relink.
- First run with a full code compile of about 50 files and a cook of 2300 packages: about 4 minutes.
- A cold DDC will be much slower (shader compiles).
- Output: about 1.6 GB (`Content/Paks` is 666 MB of IoStore `.ucas`, plus the engine and the exe).

## What the config does

- `Config/DefaultGame.ini` `[/Script/UnrealEd.ProjectPackagingSettings]`:
  - `MapsToCook` lists L_MainMenu, L_Valley, L_Sandbox and all seven `Valley/L_Valley_*` sub-levels.
  - `DirectoriesToAlwaysCook` covers everything C++ loads by string path: `/Game/FX`, `Audio`, `Atmosphere`, `World`, `Enemies`,
    `Characters`, `Data`, `UI`, `Materials`, `Imported/BrowserGame/{Characters,Props,Scan,Viewmodels}`.
  - `DirectoriesToAlwaysStageAsNonUFS=UI/Fonts`: the HUD and the menu read the `.ttf` files from disk.
- `Data/grip_poses.txt` sits outside `Content/`, and `FLDSGripTable::FilePath()` reads `ProjectDir()/Data/grip_poses.txt`.
  `LatterDaySaints.Build.cs` has `RuntimeDependencies.Add("$(ProjectDir)/Data/grip_poses.txt")`, which stages it to
  `<archive>/Windows/LatterDaySaints/Data/grip_poses.txt`. No code change is needed. Any other file under `Data/` that
  the runtime reads must be added the same way (nothing else does today).

## Smoke test result (Development, 1280x720 windowed, High)

- Menu shows with the custom fonts. `open L_Valley` loads with all sub-levels, and the HUD and fonts show. The M4A1 and arms
  render, zouaves and bees spawn with idle/run animations, and the wave timer runs. No `Missing audio asset` lines.
- `stat unit` at the woods spawn: 99 FPS, 10.1 ms frame, game 3-4 ms, GPU 9.1-9.5 ms. RenderRes was 62% (794x447),
  so the dynamic-res/screen-percentage setting is active. About 375 draws and 800K prims. VRAM 2 GB, RAM 2.2 GB.
- Not checked: Quit button (the exe was closed from outside), full-res (100%) fps.
- Harmless log noise: `LoadPackage: SkipPackage .../m4/m4/SkeletalMeshes/m4stab|m4spin|m4slash_*|m4cycle*` are
  optional clip names that don't exist; the nav-mesh `RegistrationFailed_AgentNotValid` warning; the GameplayCue
  path warning (set `GameplayCueNotifyPaths` to a narrow folder in DefaultGame.ini to avoid scanning all of /Game/).

## Known issues

- Placed actors that build visuals in their constructor run on the async loading thread in a cooked build. Setting a
  `UMaterialInstanceDynamic` parameter there asserts (`FRendererModule::InvalidatePathTracedOutput`, game thread
  only). It never showed in the editor. `ULDSForgeLibrary` (`World/LDSForgeFinish.cpp`) now defers the parameter sets to
  the game thread when called off it. Any new constructor that calls `SetScalar/VectorParameterValue` has the same problem.
  Do material work in `BeginPlay`/`OnConstruction`, or go through `ApplyMidParams`.
- `M_VmArm`, `M_VmArmLit` and `M_VmArmFlat` (`Content/Characters/Mannequins/Materials/VmArms`) fail to compile for
  PCD3D_SM6: `External code identifier 'PreSkinnedPosition' is not available in the Pixel shader`. The cooked game uses
  the default material on the arms. Owner: the hands rebuild (`tools/unreal/build_vm_arm_materials.py`). Move
  PreSkinnedPosition to a vertex-only input or drop it.
- Windows Firewall prompts the first time `UnrealPak.exe` and the game exe run. Cancel is fine, because the game needs no network.

## Checklist before calling a build good

- [ ] UAT ends with `ExitCode=0`, and `grep "Failed to compile Material"` in the UAT log finds nothing.
- [ ] `Data/grip_poses.txt` is in the archive.
- [ ] Menu shows with the fonts (not the engine default font).
- [ ] `Play Survival` opens L_Valley with all sub-levels streamed, and the HUD shows with fonts.
- [ ] Guns and hands render; enemies spawn and animate.
- [ ] No `Missing audio asset` in the packaged log.
- [ ] Atmosphere (sky, weather) updates.
- [ ] Quit from the menu exits cleanly.
- [ ] `stat fps` at the woods spawn on High is at or above target.
