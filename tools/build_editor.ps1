# Build the editor target and optionally run an editor Python script headless.
# Usage: tools/build_editor.ps1 [-Script tools/unreal/create_sandbox_map.py]
param([string]$Script)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$uproject = Join-Path $root 'LatterDaySaints.uproject'

$engine = $env:UE_ROOT
if (-not $engine) {
    $engine = (Get-ItemProperty 'HKLM:\SOFTWARE\EpicGames\Unreal Engine\5.8' -ErrorAction SilentlyContinue).InstalledDirectory
}
if (-not $engine) { $engine = 'C:\Program Files\Epic Games\UE_5.8' }
if (-not (Test-Path $engine)) { throw "Unreal 5.8 not found at $engine; set UE_ROOT" }

& "$engine\Engine\Build\BatchFiles\Build.bat" LatterDaySaintsEditor Win64 Development "-Project=$uproject" -WaitMutex -NoHotReloadFromIDE
if ($LASTEXITCODE -ne 0) { throw "Build failed ($LASTEXITCODE)" }

if ($Script) {
    $full = (Resolve-Path (Join-Path $root $Script)).Path
    & "$engine\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" $uproject -run=pythonscript "-script=$full" -unattended -nop4 -nosplash -stdout -FullStdOutLogOutput
    if ($LASTEXITCODE -ne 0) { throw "Script failed ($LASTEXITCODE)" }
}
