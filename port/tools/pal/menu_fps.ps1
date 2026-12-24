# Testing (PAL port): frame times and memory of the online screens (BT3_TBO=1) in a window with the GPU renderer
# (BT3_GS_VERBOSE=1 "time:" lines every 60 frames), the program -Exe (default the folder's), a pad table -Pad
# (BT3_PAD), settings -Settings ("a=1|menu_lang=en"), more variables -Env ("A=1;B=": B unset). Prints frame_times.py's line from -From on and the memory.
param([string]$Dir, [string]$Exe = ".\Tenkaichi3Decomp.exe", [int]$Secs = 40, [int]$From = 1000, [string]$Pad = "", [string]$Settings = "menu_lang=en",
      [string]$Tag = "menu", [string]$Size = "1280x720", [string]$Env = "")
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Push-Location $Dir
$o = "menu_fps"; if (Test-Path $o) { Remove-Item $o -Recurse -Force }; New-Item -ItemType Directory $o | Out-Null
$lines = @($Settings -split "\|" | ForEach-Object { if ($_ -match "^(menu_lang|net_name)=([^`"]*)$") { "$($Matches[1])=`"$($Matches[2])`"" } else { $_ } })
Set-Content "$o\set.txt" $lines -Encoding ascii
$set = @{ BT3_TBO = "1"; BT3_GS = "gpu"; BT3_GS_VERBOSE = "1"; BT3_SAVES = $o; BT3_SETTINGS = "$o\set.txt"; BT3_WINDOW = $Size; BT3_PAD = $Pad }
foreach ($kv in ($Env -split ";")) { if ($kv -match "^(\w+)=(.*)$") { $set[$Matches[1]] = $Matches[2] } } # (-Env "BT3_TBO=;BT3_MENU_MODE=4": the main menu)
foreach ($k in $set.Keys) { if ($set[$k] -ne "") { Set-Item "Env:$k" $set[$k] } }
$p = Start-Process $Exe -PassThru -RedirectStandardOutput "$o\out.txt" -RedirectStandardError "$o\err.txt"
foreach ($k in $set.Keys) { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }
$mem = @()
for ($i = 0; $i -lt $Secs; $i++) {
    Start-Sleep -Seconds 1
    try { $q = Get-Process -Id $p.Id -ErrorAction Stop; $mem += [math]::Round($q.WorkingSet64 / 1MB, 1) } catch { break }
}
if (-not $p.HasExited) { $p.Kill() }
Start-Sleep -Milliseconds 500
$py = Join-Path (Split-Path (Split-Path (Split-Path $here))) ".tools\py\python.exe"
$ft = & $py "$here\frame_times.py" "$o\err.txt" --from $From
$m20 = if ($mem.Count -ge 20) { $mem[19] } else { "-" }
"$Tag : $ft | memory MB at 20 s $m20, at end $($mem[-1]), max $(($mem | Measure-Object -Maximum).Maximum)"
Pop-Location
