# Draws the online screens' cosmic pictures (port/tbo/src/cosmic_assets.html) into port/tbo/ui/cz_*.png with Edge
# headless on a transparent page, then refreshes include/menu/tbo_sizes.h (port/tools/tbo_sizes.py).
#   powershell -File port/tbo/src/render_assets.ps1 [-Only "bg,mascot"]
param([string]$Only = "")
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$ui = Join-Path (Split-Path -Parent $here) "ui"
$edge = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
$prof = Join-Path $env:TEMP "bt3_assets_edge"
$items = [ordered]@{ bg = "1920x1080"; bg_far = "1920x1080"; bg_galaxy = "512x512"; bg_planet = "1920x1080"; panel = "256x256"; tile = "256x256"; tile_sel = "256x256"; tile_lock = "256x256"; hero = "1024x200";
  ball = "256x256"; glyphs = "1024x128"; medal = "256x256"; aura = "512x560"; cards = "1200x1296"; pill = "512x96"; pill_sel = "512x96";
  pill_red = "512x96"; ring = "256x256"; spark = "128x128"; flame = "128x192"; sweep = "256x64"; dot = "64x64"; box = "64x64"; flags = "1536x832";
  s2_panel = "256x256"; s2_slab = "256x256"; s2_slab_lock = "256x256"; s2_gold = "256x256"; s2_red = "256x256"; s2_stone = "1024x200"; s2_bar = "1024x128" }
$want = @($Only -split "," | Where-Object { $_ -ne "" })
foreach ($k in $items.Keys) {
  if ($want.Count -gt 0 -and -not ($want -contains $k)) { continue }
  $wh = $items[$k] -split "x"
  $png = Join-Path $ui $(if ($k -like "s2_*") { "$k.png" } else { "cz_$k.png" })
  if (Test-Path $png) { Remove-Item $png }
  $url = "file:///" + ((Join-Path $here "cosmic_assets.html") -replace "\\", "/" -replace " ", "%20") + "#$k@$($items[$k])"
  & $edge --headless=new --disable-gpu --hide-scrollbars --force-device-scale-factor=1 --default-background-color=00000000 `
    --user-data-dir="$prof" --window-size=$($wh[0]),$($wh[1]) --virtual-time-budget=2000 --screenshot="$png" $url 2>$null | Out-Null
  $n = 0; while (-not (Test-Path $png) -and $n -lt 40) { Start-Sleep -Milliseconds 250; $n++ }
  "$k.png: " + $(if (Test-Path $png) { (Get-Item $png).Length } else { "MISSING" })
}
