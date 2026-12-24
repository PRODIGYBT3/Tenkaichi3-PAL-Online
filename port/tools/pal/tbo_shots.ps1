# Testing (PAL port): pictures of the online screens (BT3_TBO=1) from the renderer itself (BT3_SHOT every -Every
# frames into -Out, as PPM, converted to PNG), in a window of -Size, with an optional pad table (BT3_PAD) and settings.
param([string]$Dir, [string]$Out, [string]$Size = "1280x720", [int]$Every = 120, [int]$Secs = 20, [string]$Env = "", [string]$Settings = "", [switch]$Keep)
Push-Location $Dir
if (Test-Path $Out) { Remove-Item $Out -Recurse -Force }; New-Item -ItemType Directory $Out | Out-Null
$s = "tbo_s"; if (-not $Keep) { if (Test-Path $s) { Remove-Item $s -Recurse -Force }; New-Item -ItemType Directory $s | Out-Null }
if ($Settings -ne "") { # ("a=1|menu_lang=en": lines; a text setting's quotes are put in here)
    $lines = @($Settings -split "\|" | ForEach-Object { if ($_ -match "^(menu_lang|net_name)=([^`"]*)$") { "$($Matches[1])=`"$($Matches[2])`"" } else { $_ } })
    Set-Content "$s\set.txt" $lines -Encoding ascii }
$set = @{ BT3_TBO = "1"; BT3_GS = "gpu"; BT3_SAVES = $s; BT3_SETTINGS = "$s\set.txt"; BT3_WINDOW = $Size; BT3_SHOT = "$Every"; BT3_SHOT_DIR = $Out }
foreach ($kv in ($Env -split ";")) { if ($kv -match "^(\w+)=(.*)$") { $set[$Matches[1]] = $Matches[2] } }
foreach ($k in $set.Keys) { Set-Item "Env:$k" $set[$k] }
$p = Start-Process .\Tenkaichi3Decomp.exe -PassThru -RedirectStandardError "$s\err.txt" -RedirectStandardOutput "$s\out.txt"
foreach ($k in $set.Keys) { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }
Start-Sleep -Seconds $Secs
if (-not $p.HasExited) { $p.Kill() }
Start-Sleep -Milliseconds 500
$py = "python"
& $py -c @"
import sys, glob, zlib, struct, os
for f in sorted(glob.glob(os.path.join(sys.argv[1], '*.ppm'))):
    d = open(f, 'rb').read(); parts = d.split(b'\n', 3); w, h = map(int, parts[1].split()); px = parts[3]
    raw = b''.join(b'\x00' + px[y*w*3:(y+1)*w*3] for y in range(h))
    c = lambda t, x: struct.pack('>I', len(x)) + t + x + struct.pack('>I', zlib.crc32(t + x) & 0xffffffff)
    open(f[:-4] + '.png', 'wb').write(b'\x89PNG\r\n\x1a\n' + c(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0)) + c(b'IDAT', zlib.compress(raw, 6)) + c(b'IEND', b''))
    os.remove(f)
"@ $Out
Get-ChildItem $Out -Filter *.png | Select-Object Name, Length
Pop-Location
