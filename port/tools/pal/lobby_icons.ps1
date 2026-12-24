# Testing (PAL port): two copies in one lobby by address (BT3_LOBBY), each with its own profile in its own settings,
# the online screens drawn (BT3_TBO=1); the renderer's frames of both into -Out (BT3_SHOT), and their logs.
param([string]$Dir, [string]$Out, [string]$HostSet = "net_icon=31`r`nnet_country=59", [string]$JoinSet = "net_icon=4`r`nnet_country=51",
      [int]$Port = 48700, [int]$Secs = 40, [string]$HostName = "HostP1", [string]$JoinName = "JoinP2", [string]$HostDo = "", [string]$JoinDo = "")
Push-Location $Dir
foreach ($s in "lob_h", "lob_j") { if (Test-Path $s) { Remove-Item $s -Recurse -Force }; New-Item -ItemType Directory $s | Out-Null }
if (Test-Path $Out) { Remove-Item $Out -Recurse -Force }; New-Item -ItemType Directory "$Out\h", "$Out\j" | Out-Null
Set-Content lob_h\set.txt ("menu_lang=`"en`"`r`n" + $HostSet) -Encoding ascii
Set-Content lob_j\set.txt ("menu_lang=`"en`"`r`n" + $JoinSet) -Encoding ascii
function Start-Copy($dir, $name, $lobby, $shots, $do) {
    $set = @{ BT3_TBO = "1"; BT3_GS = "gpu"; BT3_SAVES = $dir; BT3_SETTINGS = "$dir\set.txt"; BT3_WINDOW = "1280x720"; BT3_SHOT = "60"; BT3_SHOT_DIR = $shots;
              BT3_NET_NAME = $name; BT3_LOBBY = $lobby; BT3_LOBBY_DO = $do }
    foreach ($k in $set.Keys) { if ($set[$k] -ne "") { Set-Item "Env:$k" $set[$k] } }
    $p = Start-Process .\Tenkaichi3Decomp.exe -PassThru -RedirectStandardError "$dir\err.txt" -RedirectStandardOutput "$dir\out.txt"
    foreach ($k in $set.Keys) { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }
    return $p
}
$h = Start-Copy "lob_h" $HostName "lobby:$Port" "$Out\h" $HostDo
Start-Sleep -Seconds 3
$j = Start-Copy "lob_j" $JoinName "lobbyjoin:127.0.0.1:$Port" "$Out\j" $JoinDo
Start-Sleep -Seconds $Secs
foreach ($p in $h, $j) { if (-not $p.HasExited) { $p.Kill() } }
Start-Sleep -Milliseconds 500
foreach ($s in "lob_h", "lob_j") { Get-Content "$s\err.txt" | Select-String "lobby:|profile" | Select-Object -First 8 | ForEach-Object { "[$s] " + $_.Line } }
Pop-Location
