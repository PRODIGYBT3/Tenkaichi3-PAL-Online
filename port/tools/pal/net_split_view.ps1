# Testing (PAL port): an online match with windows (the GPU renderer), both copies on this machine, each switching
# its split screen at its own blanks, with the players' names; pictures of both windows every few seconds
# (capture_windows.ps1) and each copy's log (net_h, net_j). For looking at the HUD and the names.
param([string]$Dir, [string]$HostSplit = "1500,2100,2700", [string]$JoinSplit = "1800,2400", [int]$EndAt = 3600,
      [int]$Rtt = 60, [int]$Jitter = 0, [int]$Loss = 0, [int]$Port = 48100, [string]$Out, [string]$Script = "net_script.bin",
      [string]$HostEnv = "", [string]$JoinEnv = "",
      [int]$Keys = 0, [int]$KeysAfter = 35, [int]$KeysEveryMs = 700,   # real Space presses sent to the host's window
      [string]$KeySeq = "",   # instead: these virtual keys in turn, e.g. "9,32,32,27,32" (Tab, Space, Space, Esc, Space)
      [switch]$NoCapture)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
Push-Location $Dir
foreach ($s in "net_h", "net_j") { if (Test-Path $s) { Remove-Item $s -Recurse -Force }; New-Item -ItemType Directory $s | Out-Null }
$common = @{ BT3_DEMO = "1"; BT3_DEMO_HUMANS = "1"; BT3_SETTINGS = ""; BT3_GS = "gpu"; BT3_NET_STATS = "1"; BT3_NET_SCRIPT = $Script;
             BT3_NET_DELAY = "auto"; BT3_NET_ROLLBACK = "8"; BT3_NET_END_AT = "$EndAt"; BT3_NET_LATENCY = "$([int]($Rtt / 2))";
             BT3_NET_JITTER = "$Jitter"; BT3_NET_LOSS = "$Loss" }
foreach ($k in $common.Keys) { Set-Item "Env:$k" $common[$k] }
function Set-Extra($list, [switch]$Clear) { foreach ($kv in ($list -split ";")) { if ($kv -match "^(\w+)=(.*)$") { if ($Clear) { Remove-Item "Env:$($Matches[1])" -ErrorAction SilentlyContinue } else { Set-Item "Env:$($Matches[1])" $Matches[2] } } } }
$env:BT3_SAVES = "net_h"; $env:BT3_NET_HOST = "$Port"; $env:BT3_NET_NAME = "HostP1"; $env:BT3_NET_SPLIT_AT = $HostSplit; $env:BT3_NET_SIMSEED = "11"
Set-Extra $HostEnv
$h = Start-Process .\Tenkaichi3Decomp.exe -PassThru -RedirectStandardOutput net_h\out.txt -RedirectStandardError net_h\err.txt
Set-Extra $HostEnv -Clear
Start-Sleep -Milliseconds 800
Remove-Item Env:BT3_NET_HOST
$env:BT3_SAVES = "net_j"; $env:BT3_NET_JOIN = "127.0.0.1:$Port"; $env:BT3_NET_NAME = "JoinP2"; $env:BT3_NET_SPLIT_AT = $JoinSplit; $env:BT3_NET_SIMSEED = "22"
Set-Extra $JoinEnv
$j = Start-Process .\Tenkaichi3Decomp.exe -PassThru -RedirectStandardOutput net_j\out.txt -RedirectStandardError net_j\err.txt
Set-Extra $JoinEnv -Clear
foreach ($k in @($common.Keys) + "BT3_NET_JOIN", "BT3_SAVES", "BT3_NET_NAME", "BT3_NET_SPLIT_AT", "BT3_NET_SIMSEED") { Remove-Item "Env:$k" -ErrorAction SilentlyContinue }
$vks = @(); if ($KeySeq -ne "") { $vks = @($KeySeq -split "," | ForEach-Object { [byte][int]$_ }); $Keys = $vks.Count }
$scans = @{ 9 = 0x0F; 32 = 0x39; 27 = 0x01; 13 = 0x1C; 16 = 0x2A; 112 = 0x3B }
if ($Keys -gt 0) {
    Add-Type @"
using System; using System.Runtime.InteropServices;
public static class K {
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  [DllImport("user32.dll")] public static extern void keybd_event(byte vk, byte scan, uint flags, UIntPtr extra);
}
"@
    Start-Sleep -Seconds $KeysAfter
    $hw = (Get-Process -Id $h.Id).MainWindowHandle
    [void][K]::SetForegroundWindow($hw); Start-Sleep -Milliseconds 1000   # (the host's window first has the keyboard)
    for ($i = 0; $i -lt $Keys; $i++) {
        [void][K]::SetForegroundWindow($hw)
        Start-Sleep -Milliseconds 60
        $vk = if ($vks.Count -gt 0) { $vks[$i] } else { [byte]0x20 }
        $sc = if ($scans.ContainsKey([int]$vk)) { [byte]$scans[[int]$vk] } else { [byte]0 }
        [K]::keybd_event($vk, $sc, 8, [UIntPtr]::Zero)      # down (KEYEVENTF_SCANCODE: as a key of the keyboard)
        Start-Sleep -Milliseconds 50
        [K]::keybd_event($vk, $sc, 10, [UIntPtr]::Zero)     # up
        Start-Sleep -Milliseconds $KeysEveryMs
    }
}
if (-not $NoCapture) {
    & powershell -NoProfile -File "$here\capture_windows.ps1" -IdList "$($h.Id),$($j.Id)" -NameList "host,join" -Out $Out -Every 3 -Secs 240
}
[void]$h.WaitForExit(240000); [void]$j.WaitForExit(30000)
if (-not $h.HasExited) { $h.Kill() }; if (-not $j.HasExited) { $j.Kill() }
foreach ($s in "net_h", "net_j") { Get-Content "$s\err.txt" | Select-String "split screen|net: stats|differ at|GPU renderer" | ForEach-Object { "[$s] " + $_.Line } }
Pop-Location
