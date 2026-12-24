# The online test matrix (PAL port): net_test.ps1 for every line condition, results appended to -Out.
#   powershell -File port/tools/pal/net_matrix.ps1 -Dir <release folder> -Out <file> [-Tag before] [-Extra "..."]
param([string]$Dir, [string]$Out, [string]$Tag = "run", [string]$Extra = "", [int]$EndAt = 4200, [switch]$Lockstep)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$port = 47200
$cases = @()
foreach ($rtt in 20, 60, 120, 200) {
    $cases += , @($rtt, 0, 0)
    $cases += , @($rtt, 10, 1)
    $cases += , @($rtt, 30, 5)
}
$x = @(); if ($Extra -ne "") { $x = @("-Extra", $Extra) }
foreach ($c in $cases) {
    $port += 2
    & powershell -NoProfile -File "$here\net_test.ps1" -Dir $Dir -Rtt $c[0] -Jitter $c[1] -Loss $c[2] -EndAt $EndAt -Port $port -Tag $Tag @x | Add-Content $Out
}
if ($Lockstep) {
    foreach ($rtt in 60, 120) {
        $port += 2
        & powershell -NoProfile -File "$here\net_test.ps1" -Dir $Dir -Rtt $rtt -Rollback 0 -EndAt $EndAt -Port $port -Tag "$Tag-lockstep" @x | Add-Content $Out
    }
}
"done" | Add-Content $Out
