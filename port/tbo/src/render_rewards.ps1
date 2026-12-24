# Draws the v29 pictures (ranks, chests, emotes, the local rank's stars) into port/tbo/ui/rk_*.png with Edge headless on
# a transparent page, then refreshes include/menu/tbo_sizes.h.   powershell -File port/tbo/src/render_rewards.ps1
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$ui = Join-Path (Split-Path -Parent $here) "ui"
$edge = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
$prof = Join-Path $env:TEMP "bt3_assets_edge_rk"
$items = [ordered]@{ rk_emblems = "2048x256"; rk_chests = "1536x256"; rk_emotes = "1024x256"; rk_star = "256x128" }
foreach ($k in $items.Keys) {
  $wh = $items[$k] -split "x"
  $png = Join-Path $ui "$k.png"
  if (Test-Path $png) { Remove-Item $png }
  $url = "file:///" + ((Join-Path $here "rewards_assets.html") -replace "\\", "/" -replace " ", "%20") + "#$k@$($items[$k])"
  & $edge --headless=new --disable-gpu --hide-scrollbars --force-device-scale-factor=1 --default-background-color=00000000 `
    --user-data-dir="$prof" --window-size=$($wh[0]),$($wh[1]) --virtual-time-budget=2000 --screenshot="$png" $url 2>$null | Out-Null
  $n = 0; while (-not (Test-Path $png) -and $n -lt 40) { Start-Sleep -Milliseconds 250; $n++ }
  "$k.png: " + $(if (Test-Path $png) { (Get-Item $png).Length } else { "MISSING" })
}
