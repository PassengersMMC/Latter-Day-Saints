# Setting up a dev machine

1. **Visual Studio 2022 Community** with the "Game development with C++" workload, plus:
   - MSVC v143
   - the Windows 11 SDK (22621)
   - the .NET Framework 4.6.2 targeting pack
   - Unreal Engine installer and IDE support

   Install it with:
   ```
   winget install --id Microsoft.VisualStudio.2022.Community --exact --override "--wait --passive --norestart --add Microsoft.VisualStudio.Workload.NativeGame --add Microsoft.VisualStudio.Component.VC.Tools.x86.x64 --add Microsoft.VisualStudio.Component.Windows11SDK.22621 --add Microsoft.Net.Component.4.6.2.TargetingPack --add Component.Unreal --add Component.Unreal.Ide --includeRecommended"
   ```
2. **Epic Games Launcher**: install it with `winget install --id EpicGames.EpicGamesLauncher --exact`. Sign in, then go to **Unreal Engine → Library → +** and install **5.9**.
   - Before installing, open **Options** and untick:
     - Editor symbols for debugging (60+ GB)
     - every target platform except Windows
   - Leave Starter Content and Templates ticked. They're small.
3. **Git LFS:** run `git lfs install`. LFS objects live in the local store `C:\GameDev\LatterDaySaints-lfs.git` (see `.lfsconfig`). Create that store with `git init --bare C:\GameDev\LatterDaySaints-lfs.git` if it's missing.
4. **Source art:** run `bash tools/sync_source_art.sh` to copy the browser game's GLBs and textures into `SourceArt/BrowserGame`.
5. **Build:** right-click `LatterDaySaints.uproject` and choose **Generate Visual Studio project files**, then build `LatterDaySaintsEditor | Development Editor | Win64`. Or run `tools/build_editor.ps1`.
6. **First run, headless** (the imported content is already committed, so this is only needed to rebuild it). Run each with `UnrealEditor-Cmd.exe LatterDaySaints.uproject -run=pythonscript -script="<abs path>"`, in this order:
   1. `tools/unreal/import_browser_art.py` imports everything into `/Game/Imported/BrowserGame`.
   2. `tools/unreal/import_fixups.py` imports the two GLBs that need preprocessing (the gallery and the player body with its clips).
   3. `tools/unreal/fix_masked_materials.py` puts the foliage and fur back on a masked parent.
   4. `tools/unreal/own_gltf_master.py` reparents the imported materials to the project's `/Game/Materials/Masters/M_GLTF`, which carries the skeletal-mesh usage flag. Without it, skinned meshes render with the default material in PIE and packaged builds. Re-run it after any re-import.
   5. `tools/unreal/import_data_tables.py` builds `/Game/Data/DT_Weapons` from `Data/weapons.csv`. Regenerate the CSVs first with `node tools/data/extract_browser_data.js <browser repo>/src/main.js Data`.
   6. `tools/unreal/create_sandbox_map.py` creates `/Game/Maps/L_Sandbox`. The game starts in `L_Valley` (below); `L_Sandbox` stays for movement and look-dev.
   7. `tools/unreal/create_valley_map.py` builds `/Game/Maps/L_Valley` and `/Game/Materials/Landscape/M_ValleyGround` from `SourceArt/Terrain/bentley_valley_2017.png`. This one is **not** headless: landscape edit layers merge on the GPU, so run it in the full editor with `UnrealEditor.exe LatterDaySaints.uproject -ExecCmds="py <abs path>/tools/unreal/create_valley_map.py"`. It quits by itself and is safe to re-run.
   8. The two browser maps are sub-levels of `L_Valley` under `/Game/Maps/Valley`. Build them in this order:
      1. Bentley Branch, the woods at the scan origin: `python tools/data/extract_woods.py`, then run `tools/unreal/build_woods_level.py` headless (`-run=pythonscript`). It writes `L_Valley_Woods`.
      2. Ground cover: `python tools/data/scatter_ground_cover.py`, then run `tools/unreal/build_cover_level.py` in the full editor (it reads landscape heights). It writes `L_Valley_Cover`.
      3. Chapmanville, 420 m down the valley: `bash tools/town/export_town.sh` exports the browser town to `SourceArt/Town`, then run `tools/unreal/build_town_level.py`. It writes `L_Valley_Town`.
      4. `create_valley_map.py` attaches all three when it finishes (set `LDS_VALLEY_NO_SUBLEVELS=1` to skip this). After rebuilding only a sub-level, re-attach with `tools/unreal/attach_valley_sublevels.py` (headless).

      For collision, use `set_collision_profile_name("NoCollision")`, not `set_collision_enabled`: the profile is re-applied on level load and overrides the flag. Tree meshes have no collision because their simple collision is a hull around the whole crown; the trunk cylinders block instead.
      `shoot_valley.py`, `shoot_woods.py` and `shoot_town.py` take editor screenshots into `Saved/Screenshots`.
7. **Visual checks** need the full editor, so they run through `-ExecCmds="py <abs path>"`. Don't use `-ExecutePythonScript`: in 5.9 it closes the editor as soon as the script returns.
   - `tools/unreal/asset_lineup.py` lines up the imported characters and props.
   - `tools/unreal/pie_viewmodel_check.py` plays in editor and steps the first-person weapon through idle, ADS, fire, reload and the knife.
   - `tools/unreal/pie_arms_survey.py` screenshots every weapon's view model, idle and aimed, to review the arm poses. Set `LDS_SURVEY` to a comma-separated list of weapon keys to shoot only those. Shots are `LDS_arms_<weapon>_{idle,ads}.png`.
   - `tools/unreal/pie_vm_tune.py` screenshots view model variants for tuning the `lds.vm.*` framing console variables. Set `LDS_TUNE` to a JSON list of `{"name", "weapon", "aim", "cvars"}` entries. Shots are `LDS_tune_<name>.png`.
   - The weapon hip framing is data: `PORT.viewModelHip` in `tools/data/extract_browser_data.js` becomes the `VmHip*` columns of `Data/weapons.csv`. After changing it, regenerate the CSVs and re-run `import_data_tables.py` to rebuild `DT_Weapons`. The `lds.vm.Hip*` console variables are added on top of it.
   - Screenshots land in `Saved/Screenshots/WindowsEditor/`.
