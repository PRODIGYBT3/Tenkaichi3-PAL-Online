# Online test on one machine (PAL port): two copies of the game over UDP on 127.0.0.1, a one-on-one fight played
# from an input table (make_net_script.py), with a simulated line (each copy delays / drops / jitters what it sends).
#   powershell -File port/tools/pal/net_test.ps1 -Dir <release folder with gamedata> -Rtt 60 -Jitter 10 -Loss 1
# Prints one line per copy: the session's stats (BT3_NET_STATS) and whether the fight stayed in step.
param(
    [string]$Dir,
    [int]$Rtt = 0,            # round trip in ms (each copy adds half of it to what it sends)
    [int]$Jitter = 0,         # per packet extra 0..Jitter ms, each way
    [int]$Loss = 0,           # percent of packets dropped, each way
    [string]$Delay = "auto",  # input delay: auto or a number of blanks
    [int]$Rollback = 8,
    [int]$EndAt = 4200,
    [int]$Port = 47100,
    [string]$Script = "net_script.bin",
    [string]$Extra = "",      # extra environment for both copies: "NAME=value;NAME=value"
    [string]$Tag = "test",
    [string]$JoinExe = "",    # another program for the joining copy (an older build: compatibility)
    [string]$Spectate = "",   # "1": a third copy watches (BT3_NET_SPECTATE)
    [string]$HostExtra = "",  # environment for one copy only: "NAME=value;..."
    [string]$JoinExtra = ""
)
function Set-Side($list, [switch]$Clear) { foreach ($kv in ($list -split ";")) { if ($kv -match "^(\w+)=(.*)$") { if ($Clear) { Remove-Item "Env:$($Matches[1])" -ErrorAction SilentlyContinue } else { Set-Item "Env:$($Matches[1])" $Matches[2] } } } }
$ErrorActionPreference = "Stop"
Push-Location $Dir
foreach ($s in "net_h", "net_j") { if (Test-Path $s) { Remove-Item $s -Recurse -Force }; New-Item -ItemType Directory $s | Out-Null }
$common = @{
    BT3_DEMO = "1"; BT3_DEMO_HUMANS = "1"; BT3_SETTINGS = ""; BT3_GS = "none"; BT3_PACED = "1"; BT3_NET_STATS = "1";
    BT3_NET_SCRIPT = $Script; BT3_NET_DELAY = $Delay; BT3_NET_ROLLBACK = "$Rollback"; BT3_NET_END_AT = "$EndAt";
    BT3_NET_LATENCY = "$([int]($Rtt / 2))"; BT3_NET_JITTER = "$Jitter"; BT3_NET_LOSS = "$Loss"
}
foreach ($k in "BT3_PAD_PLAY", "BT3_SHOT", "BT3_NET_HOST", "BT3_NET_JOIN") { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }
foreach ($k in $common.Keys) { Set-Item "Env:$k" $common[$k] }
foreach ($kv in ($Extra -split ";")) { if ($kv -match "^(\w+)=(.*)$") { Set-Item "Env:$($Matches[1])" $Matches[2] } }
$env:BT3_SAVES = "net_h"; $env:BT3_NET_HOST = "$Port"; $env:BT3_NET_SIMSEED = "11"
Set-Side $HostExtra
$h = Start-Process .\Tenkaichi3Decomp.exe -NoNewWindow -PassThru -RedirectStandardOutput net_h\out.txt -RedirectStandardError net_h\err.txt
Set-Side $HostExtra -Clear
Set-Side $JoinExtra
Start-Sleep -Milliseconds 800
Remove-Item Env:BT3_NET_HOST
$env:BT3_SAVES = "net_j"; $env:BT3_NET_JOIN = "127.0.0.1:$Port"; $env:BT3_NET_SIMSEED = "22"
$exeJ = if ($JoinExe -ne "") { $JoinExe } else { ".\Tenkaichi3Decomp.exe" }
$j = Start-Process $exeJ -NoNewWindow -PassThru -RedirectStandardOutput net_j\out.txt -RedirectStandardError net_j\err.txt
Set-Side $JoinExtra -Clear
$s = $null
if ($Spectate -ne "") {
    Start-Sleep -Seconds 25
    Remove-Item Env:BT3_NET_JOIN
    if (Test-Path net_s) { Remove-Item net_s -Recurse -Force }; New-Item -ItemType Directory net_s | Out-Null
    $env:BT3_SAVES = "net_s"; $env:BT3_NET_SPECTATE = "127.0.0.1:$Port"
    $s = Start-Process .\Tenkaichi3Decomp.exe -NoNewWindow -PassThru -RedirectStandardOutput net_s\out.txt -RedirectStandardError net_s\err.txt
}
$okh = $h.WaitForExit(240000); $okj = $j.WaitForExit(30000)
if (-not $okh) { $h.Kill() }; if (-not $okj) { $j.Kill() }
if ($s -ne $null) { if (-not $s.WaitForExit(30000)) { $s.Kill() }; Remove-Item Env:BT3_NET_SPECTATE -ErrorAction SilentlyContinue }
foreach ($k in @($common.Keys) + "BT3_NET_JOIN", "BT3_SAVES", "BT3_NET_SIMSEED") { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }
foreach ($kv in ($Extra -split ";")) { if ($kv -match "^(\w+)=") { Remove-Item "Env:$($Matches[1])" -ErrorAction SilentlyContinue } }
foreach ($s in "net_h", "net_j") {
    $e = Get-Content "$s\err.txt" -ErrorAction SilentlyContinue
    $st = $e | Select-String "net: stats" | Select -Last 1
    $apart = $e | Select-String "games differ at blank" | Select -First 1
    $crash = Test-Path "$s\..\bt3_crash.txt"
    "$Tag rtt=$Rtt jit=$Jitter loss=$Loss delay=$Delay rb=$Rollback [$s] " + $(if ($st) { $st.Line -replace '^bt3: net: stats ', '' } else { "NO STATS (timeout=" + (-not $okh) + ")" }) + $(if ($apart) { " DESYNC: " + $apart.Line } else { "" })
}
Pop-Location
