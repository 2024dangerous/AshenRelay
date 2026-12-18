param(
    [string]$Engine = 'F:\Program Files\Epic Games\UE_5.8\Engine',
    [switch]$OpenEditor
)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$project = Join-Path $root 'AshenRelay.uproject'
$build = Join-Path $Engine 'Build\BatchFiles\Build.bat'
$editor = Join-Path $Engine 'Binaries\Win64\UnrealEditor-Cmd.exe'
$probe = Join-Path $PSScriptRoot 'verify_bridge.py'

& $build AshenRelayEditor Win64 Development "-Project=$project" -EnablePlugin=AshenMCPBridge -WaitMutex -NoHotReloadFromIDE
if ($LASTEXITCODE -ne 0) { throw "Editor build failed ($LASTEXITCODE)" }

$marker = Join-Path $root "Saved\AshenMCP\bridge-$([guid]::NewGuid().ToString('N')).ok"
try {
    & $editor $project -EnablePlugins=AshenMCPBridge -run=PythonScript "-script=$probe" "-AshenMarker=$marker" -unattended -nullrhi -nosplash -nosound -NoP4 -stdout
    if ($LASTEXITCODE -ne 0 -or !(Test-Path -LiteralPath $marker)) {
        throw 'Native graph inspection did not complete. Check the project log.'
    }
    Get-Content -LiteralPath $marker
}
finally {
    if (Test-Path -LiteralPath $marker) { Remove-Item -LiteralPath $marker }
}
if ($OpenEditor) {
    $exe = Join-Path $Engine 'Binaries\Win64\UnrealEditor.exe'
    Start-Process -FilePath $exe -ArgumentList @("`"$project`"", '-EnablePlugins=AshenMCPBridge')
}
