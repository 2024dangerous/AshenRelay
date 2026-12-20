param(
    [ValidateSet("Game","Server")][string]$Target = "Game",
    [string]$Engine = "F:\Epic\UE_5.8\Engine"
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
$project = Join-Path $root "AshenRelay.uproject"
$folder = Join-Path $root ("Saved/D10/" + (Get-Date -Format "yyyyMMdd-HHmmss") + "-$Target")
New-Item -ItemType Directory -Path $folder | Out-Null
Write-Output "D10 staging in $folder"
$options = @("BuildCookRun", "-project=$project", "-nop4", "-unattended", "-utf8output",
    "-platform=Win64", "-clientconfig=Development", "-skipbuildeditor", "-build",
    "-cook", "-map=/Game/AshenRelay/Maps/L_ProvingGround+/Engine/Maps/Entry",
    "-stage", "-pak", "-package", "-stagingdirectory=$folder", "-ubtargs=-NoUBA")
if ($Target -eq "Server") {
    $options += @("-server", "-noclient", "-serverplatform=Win64", "-serverconfig=Development")
}
& (Join-Path $Engine "Build/BatchFiles/RunUAT.bat") @options
if ($LASTEXITCODE -ne 0) { throw "BuildCookRun $Target failed with exit $LASTEXITCODE" }
Get-ChildItem -LiteralPath $folder -Recurse -Filter "AshenRelay*.exe" | Select-Object -ExpandProperty FullName
