# Draws the fight's button prompts (port/tbo/src/prompt_assets.html) into port/tbo/ui/bt_prompts.png with Edge headless on a
# transparent page. After a change of its size: port/tools/tbo_sizes.py.
#   powershell -File port/tbo/src/render_prompts.ps1
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$png = Join-Path (Join-Path (Split-Path -Parent $here) "ui") "bt_prompts.png"
$edge = "C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe"
$url = "file:///" + ((Join-Path $here "prompt_assets.html") -replace "\\", "/" -replace " ", "%20")
if (Test-Path $png) { Remove-Item $png }
& $edge --headless=new --disable-gpu --hide-scrollbars --force-device-scale-factor=1 --default-background-color=00000000 `
  --user-data-dir="$(Join-Path $env:TEMP 'bt3_assets_edge')" --window-size=1536,960 --virtual-time-budget=2000 --screenshot="$png" $url 2>$null | Out-Null
$n = 0; while (-not (Test-Path $png) -and $n -lt 40) { Start-Sleep -Milliseconds 250; $n++ }
"bt_prompts.png: " + $(if (Test-Path $png) { (Get-Item $png).Length } else { "MISSING" })
