# Draws the emblems of the ranked battles' ranks (ranks_assets.html) into port/tbo/ui/rk_emblems.png with Edge headless on
# a transparent page.   powershell -File port/tbo/src/render_ranks.ps1
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$png = Join-Path (Join-Path (Split-Path -Parent $here) "ui") "rk_emblems.png"
$edge = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
$prof = Join-Path $env:TEMP "bt3_assets_edge_rk"
$url = "file:///" + ((Join-Path $here "ranks_assets.html") -replace "\\", "/" -replace " ", "%20")
$was = if (Test-Path $png) { (Get-Item $png).LastWriteTimeUtc } else { [DateTime]::MinValue }
& $edge --headless=new --disable-gpu --hide-scrollbars --force-device-scale-factor=1 --default-background-color=00000000 `
  --user-data-dir="$prof" --window-size=2048,256 --virtual-time-budget=2000 --screenshot="$png" $url 2>$null | Out-Null
$n = 0; while ($n -lt 40 -and (-not (Test-Path $png) -or (Get-Item $png).LastWriteTimeUtc -le $was)) { Start-Sleep -Milliseconds 250; $n++ }
"rk_emblems.png: " + (Get-Item $png).Length + $(if ((Get-Item $png).LastWriteTimeUtc -le $was) { " (NOT RENEWED)" })
