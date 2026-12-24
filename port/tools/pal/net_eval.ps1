# The whole netcode evaluation (PAL port): the matrix with the adaptive delay off (the behaviour before) and on, the
# line-gets-worse tests, team and 120% matches. Results in -OutDir (before.txt, after.txt, spikes.txt, modes.txt).
param([string]$Dir, [string]$OutDir)
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
New-Item -ItemType Directory -Force $OutDir | Out-Null
foreach ($f in "before.txt", "after.txt", "spikes.txt", "modes.txt") { Remove-Item "$OutDir\$f" -ErrorAction SilentlyContinue }
& powershell -NoProfile -File "$here\net_matrix.ps1" -Dir $Dir -Out "$OutDir\before.txt" -Tag before -Extra "BT3_NET_ADAPT=0" -Lockstep
& powershell -NoProfile -File "$here\net_matrix.ps1" -Dir $Dir -Out "$OutDir\after.txt" -Tag after -Extra "BT3_NET_ADAPT=1"
$port = 47900
foreach ($ad in 0, 1) {
    foreach ($c in @(@("spike60to200", "1500:100:10"), @("spike60to280", "1500:130:20"), @("spike-recover", "1500:130:20,3000:30:0"))) {
        $port += 2
        & powershell -NoProfile -File "$here\net_test.ps1" -Dir $Dir -Rtt 60 -Port $port -Tag "$($c[0])-adapt$ad" -Extra "BT3_NET_LATENCY_AT=$($c[1]);BT3_NET_ADAPT=$ad" | Add-Content "$OutDir\spikes.txt"
    }
}
foreach ($ad in 0, 1) {
    foreach ($c in @(@("team3", "BT3_DEMO_TEAM=3"), @("turbo120", "BT3_NET_SPEED=120"), @("team3turbo", "BT3_DEMO_TEAM=3;BT3_NET_SPEED=120"))) {
        $port += 2
        & powershell -NoProfile -File "$here\net_test.ps1" -Dir $Dir -Rtt 120 -Jitter 10 -Loss 1 -Port $port -Tag "$($c[0])-adapt$ad" -Extra "$($c[1]);BT3_NET_ADAPT=$ad" | Add-Content "$OutDir\modes.txt"
    }
}
"done" | Add-Content "$OutDir\modes.txt"
