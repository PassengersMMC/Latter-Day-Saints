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
2. **Epic Games Launcher**: install it with `winget install --id EpicGames.EpicGamesLauncher --exact`. Sign in, then go to **Unreal Engine → Library → +** and install **5.8**.
   - Before installing, open **Options** and untick:
     - Editor symbols for debugging (60+ GB)
     - every target platform except Windows
   - Leave Starter Content and Templates ticked. They're small.
3. **Git LFS:** run `git lfs install`. LFS objects live in the local store `C:\GameDev\LatterDaySaints-lfs.git` (see `.lfsconfig`). Create that store with `git init --bare C:\GameDev\LatterDaySaints-lfs.git` if it's missing.
4. **Source art:** run `bash tools/sync_source_art.sh` to copy the browser game's GLBs and textures into `SourceArt/BrowserGame`.
5. **Build:** right-click `LatterDaySaints.uproject` and choose **Generate Visual Studio project files**, then build `LatterDaySaintsEditor | Development Editor | Win64`. Or run `tools/build_editor.ps1`.
6. **First run, headless:**
   - `tools/unreal/create_sandbox_map.py` creates `/Game/Maps/L_Sandbox`.
   - `tools/unreal/import_browser_art.py` imports everything into `/Game/Imported/BrowserGame`.
