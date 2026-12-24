# Testing (PAL port): the online screens in a window of -Size, one picture of the window as shown (PrintWindow,
# DPI-aware: capture_windows.ps1) after -Secs seconds, to -Out (a PNG path); optional pad table and settings.
param([string]$Dir, [string]$Out, [string]$Size = "1280x720", [int]$Secs = 26, [string]$Pad = "", [string]$Settings = "menu_lang=en")
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Push-Location $Dir
$o = "win_s"; if (Test-Path $o) { Remove-Item $o -Recurse -Force }; New-Item -ItemType Directory $o | Out-Null
$lines = @($Settings -split "\|" | ForEach-Object { if ($_ -match "^(menu_lang|net_name)=([^`"]*)$") { "$($Matches[1])=`"$($Matches[2])`"" } else { $_ } })
Set-Content "$o\set.txt" $lines -Encoding ascii
$set = @{ BT3_TBO = "1"; BT3_GS = "gpu"; BT3_SAVES = $o; BT3_SETTINGS = "$o\set.txt"; BT3_WINDOW = $Size; BT3_PAD = $Pad }
foreach ($k in $set.Keys) { if ($set[$k] -ne "") { Set-Item "Env:$k" $set[$k] } }
$p = Start-Process .\Tenkaichi3Decomp.exe -PassThru -RedirectStandardOutput "$o\out.txt" -RedirectStandardError "$o\err.txt"
foreach ($k in $set.Keys) { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }
$tmp = Join-Path $o "cap"
& powershell -NoProfile -File "$here\capture_windows.ps1" -IdList "$($p.Id)" -NameList "w" -Out $tmp -Every ($Secs - 1) -Secs $Secs
if (-not $p.HasExited) { $p.Kill() }
$last = Get-ChildItem $tmp -Filter *.png | Sort-Object Name | Select-Object -Last 1
Copy-Item $last.FullName $Out -Force
Add-Type -AssemblyName System.Drawing
$i = [System.Drawing.Image]::FromFile($Out); "$Out $($i.Width)x$($i.Height)"; $i.Dispose()
Pop-Location
