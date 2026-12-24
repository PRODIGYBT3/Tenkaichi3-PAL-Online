# Testing (PAL port): every -Every seconds, a picture of each window of the given processes (PrintWindow, the
# window's whole content as shown, the overlay with the players' names included), as PNG in -Out:
#   <name>_<seconds>.png. Ends when the processes have ended or after -Secs.
param([string]$IdList, [string]$NameList, [string]$Out, [double]$Every = 2.0, [int]$Secs = 200)
$Ids = @($IdList -split "," | ForEach-Object { [int]$_ }); $Names = @($NameList -split ",")
Add-Type -AssemblyName System.Drawing
Add-Type @"
using System; using System.Runtime.InteropServices;
public static class W {
  [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h, IntPtr dc, uint flags);
  [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr c);
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
}
"@
[void][W]::SetThreadDpiAwarenessContext([IntPtr](-4))   # (per-monitor aware: the client size in real pixels, not 100 % ones)
New-Item -ItemType Directory -Force $Out | Out-Null
$t0 = Get-Date
while (((Get-Date) - $t0).TotalSeconds -lt $Secs) {
    $alive = 0
    for ($i = 0; $i -lt $Ids.Count; $i++) {
        $p = Get-Process -Id $Ids[$i] -ErrorAction SilentlyContinue
        if ($p -eq $null) { continue }
        $alive++
        $h = $p.MainWindowHandle
        if ($h -eq [IntPtr]::Zero) { continue }
        $r = New-Object W+RECT
        [void][W]::GetClientRect($h, [ref]$r)
        $w = $r.R - $r.L; $ht = $r.B - $r.T
        if ($w -le 0 -or $ht -le 0) { continue }
        $bmp = New-Object System.Drawing.Bitmap $w, $ht
        $g = [System.Drawing.Graphics]::FromImage($bmp)
        $dc = $g.GetHdc()
        [void][W]::PrintWindow($h, $dc, 3)   # PW_CLIENTONLY | PW_RENDERFULLCONTENT
        $g.ReleaseHdc($dc); $g.Dispose()
        $s = [int]((Get-Date) - $t0).TotalSeconds
        $bmp.Save("$Out\$($Names[$i])_$('{0:D3}' -f $s).png", [System.Drawing.Imaging.ImageFormat]::Png)
        $bmp.Dispose()
    }
    if ($alive -eq 0) { break }
    Start-Sleep -Milliseconds ([int]($Every * 1000))
}
