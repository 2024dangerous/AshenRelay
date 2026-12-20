param(
    [ValidateSet("normal","lag","loss","reconnect","listen")][string]$Profile = "normal",
    [string]$Engine = "F:\Epic\UE_5.8\Engine",
    [ValidateRange(1024,65535)][int]$Port = 18771,
    [string]$ClientExe = "",
    [string]$ServerExe = ""
)
$ErrorActionPreference = "Stop"
$root = (Resolve-Path (Join-Path $PSScriptRoot "../..")).Path
$project = Join-Path $root "AshenRelay.uproject"
$editor = Join-Path $Engine "Binaries/Win64/UnrealEditor.exe"
$folder = Join-Path $root ("Saved/AshenMCP/Reports/D10/" + (Get-Date -Format "yyyyMMdd-HHmmss") + "-$Profile")
New-Item -ItemType Directory -Path $folder | Out-Null
Write-Output $folder
if (Get-NetUDPEndpoint -LocalPort $Port -ErrorAction SilentlyContinue) { throw "UDP port $Port is in use" }
if ($Profile -eq "listen" -and (!$ClientExe -or $ServerExe)) { throw "Use -ClientExe only for listen" }
if ($Profile -ne "listen" -and [bool]$ClientExe -ne [bool]$ServerExe) {
    throw "Use a matched cooked client/server pair or omit both. Editor DS cannot resolve cooked World Partition cells."
}
$common = "-unattended -nosound -nosplash -NoLiveCoding -NoP4 -multiprocess -FORCELOGFLUSH -AshenD10Probe -AshenD10Port=$Port"
if ($Profile -eq "lag") { $common += " -PktLag=60" }
if ($Profile -eq "loss") { $common += " -PktLoss=5" }
if ($Profile -eq "reconnect") { $common += " -AshenD10Reconnect" }
$children = [System.Collections.Generic.List[System.Diagnostics.Process]]::new()
function Start-RelayInstance([string]$Name,[string]$Binary,[string]$Options) {
    if (!$Binary) {
        $Binary = $editor
        $Options = "`"$project`" $Options"
    }
    $log = Join-Path $folder "$Name.log"
    $proc = Start-Process -FilePath $Binary -ArgumentList "$Options $common -abslog=`"$log`"" -WindowStyle Hidden -PassThru
    $children.Add($proc)
    Write-Output "$Name pid=$($proc.Id)"
}
function Wait-RelayMarker([string]$Name,[string]$Pattern,[int]$Timeout) {
    $until = (Get-Date).AddSeconds($Timeout)
    $path = Join-Path $folder "$Name.log"
    while ((Get-Date) -lt $until) {
        foreach ($child in $children) {
            if ($child.HasExited) { throw "PID $($child.Id) exited with $($child.ExitCode)" }
        }
        if ((Test-Path $path) -and (Select-String -LiteralPath $path -Pattern $Pattern -Quiet)) { return }
        Start-Sleep -Milliseconds 500
    }
    throw "$Name timed out waiting for $Pattern"
}
try {
    $clients = @("a","b")
    if ($Profile -eq "listen") {
        $clients = @("a")
        Start-RelayInstance "server" $ClientExe "/Game/AshenRelay/Maps/L_ProvingGround?listen -port=$Port -MULTIHOME=127.0.0.1 -RenderOffscreen -d3d11 -ResX=640 -ResY=480 -ExecCmds=`"t.MaxFPS 60`""
    } else {
        Start-RelayInstance "server" $ServerExe "-server -port=$Port -MULTIHOME=127.0.0.1 -nullrhi"
    }
    Wait-RelayMarker "server" 'D10 role=(server|listen)' 100
    foreach ($name in $clients) {
        Start-RelayInstance $name $ClientExe "127.0.0.1:$Port -game -RenderOffscreen -d3d11 -ResX=640 -ResY=480 -ExecCmds=`"t.MaxFPS 60`""
    }
    Wait-RelayMarker "server" 'D10 role=(server|listen) .*match=1 phase=.*::InCombat' 100
    Wait-RelayMarker "server" 'Round settled Match=3' 150
    foreach ($name in $clients) { Wait-RelayMarker $name 'D10 role=client .*match=3 phase=.*::(Victory|Defeat)' 15 }
    Start-Sleep -Seconds 1
    & python (Join-Path $PSScriptRoot "verify.py") $folder $Profile
    if ($LASTEXITCODE -ne 0) { throw "Network acceptance failed, see $folder" }
}
finally {
    foreach ($child in $children) {
        if (!$child.HasExited) { Stop-Process -InputObject $child -ErrorAction SilentlyContinue }
    }
}
