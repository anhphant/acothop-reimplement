# E9: comprehensive RWT-B check on large-scale instances (SSH server). See results/e9_rwt_large/remote_run.py.
# 180 instances (5 TSP x 3 KP x k{01,10} x cap{01,05,10} x time{01,03}) x 2 configs (rwt0, B02) x 5 seeds
# = 1800 runs of 900 s, NPROC=12 -> about 39 h. Jobs are seed-major: each finished seed is a balanced design.
#   .\deploy_e9_rwt_large.ps1            E0 gate + deploy + build + launch
#   .\deploy_e9_rwt_large.ps1 -Status    progress
#   .\deploy_e9_rwt_large.ps1 -Fetch     copy out (without per-run .sol), best_sol, run.log back; run analyze.py
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [switch]$SkipE0,
    [string]$NPROC = '12',
    [string]$SEEDS = '1,2,3,4,5',
    [string]$ONLY = ''
)
$ErrorActionPreference = 'Stop'
$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/e9-rwt-large'
$LOCAL  = $PSScriptRoot
$RES    = Join-Path $LOCAL 'results\e9_rwt_large'
$INST   = (Resolve-Path (Join-Path $LOCAL '..\instances')).Path
$TOTAL  = 1800

if ($Status) {
    ssh $SSH "cd $REMOTE; echo done: `$(grep -c rc= out/summary.txt 2>/dev/null) / $TOTAL; echo failed: `$(grep -vc 'rc=0' out/summary.txt 2>/dev/null); tail -n 3 run.log; echo running: `$(pgrep -c e9bin); uptime; free -g | head -2; df -h . | tail -1"
    exit 0
}

if ($Fetch) {
    # per-run .sol files are large (pla85900); keep only best_sol/*.sol
    ssh $SSH "cd $REMOTE; tar -czf fetch.tar.gz --exclude='out/*.sol' out best_sol run.log"
    $t = Join-Path $env:TEMP 'e9-fetch.tar.gz'
    scp "$SSH`:$REMOTE/fetch.tar.gz" $t
    New-Item -ItemType Directory -Force -Path (Join-Path $RES 'server') | Out-Null
    tar -xzf $t -C (Join-Path $RES 'server')
    python (Join-Path $RES 'analyze.py') (Join-Path $RES 'server\out')
    exit 0
}

if (-not $SkipE0) {
    $gitBash = 'C:\Program Files\Git\bin\bash.exe'
    if (-not (Test-Path $gitBash)) { $gitBash = 'bash' }
    & $gitBash (Join-Path $LOCAL 'scripts/regress_optv2.sh')
    if ($LASTEXITCODE -ne 0) { throw 'E0 regression failed: not deploying' }
}

$tmp = Join-Path $env:TEMP 'e9-deploy'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$srcTar = Join-Path $tmp 'src.tar.gz'; $instTar = Join-Path $tmp 'inst.tar.gz'
Remove-Item $srcTar, $instTar -ErrorAction SilentlyContinue
tar -czf $srcTar -C (Join-Path $LOCAL 'src') opt-ver-2
$names = @()
foreach ($t in 'd2103', 'pla7397', 'd15112', 'pla33810', 'pla85900') {
  foreach ($k in '01', '10') { foreach ($kp in 'bsc', 'unc', 'usw') {
    foreach ($c in '01', '05', '10') { foreach ($tt in '01', '03') {
      $n = "$t-thop/${t}_${k}_${kp}_${c}_${tt}.thop"
      if (-not (Test-Path (Join-Path $INST $n))) { throw "missing instance $n" }
      $names += $n
    } } } }
}
Write-Host "packing $($names.Count) instances (about 700 MB raw)..."
tar -czf $instTar -C $INST $names

ssh $SSH "mkdir -p $REMOTE/build $REMOTE/instances $REMOTE/verification $REMOTE/src"
scp $srcTar "$SSH`:$REMOTE/src.tar.gz"
scp $instTar "$SSH`:$REMOTE/inst.tar.gz"
scp (Join-Path $RES 'remote_run.py') (Join-Path $RES 'analyze.py') "$SSH`:$REMOTE/"
scp (Join-Path $LOCAL 'verification\thop_check.py') "$SSH`:$REMOTE/verification/"
ssh $SSH ("cd $REMOTE && tar -xzf src.tar.gz -C src && tar -xzf inst.tar.gz -C instances " +
          "&& sed -i 's/\r$//' instances/*/*.thop && echo instances: `$(ls instances/*/*.thop | wc -l) " +
          "&& g++ -std=c++17 -O2 -o build/e9bin src/opt-ver-2/main.cpp && echo E9BIN-OK " +
          "&& df -h . | tail -1 && free -g | head -2")
if ($NoLaunch) { Write-Host 'Deployed only.'; exit 0 }
ssh $SSH "cd $REMOTE && NPROC=$NPROC SEEDS=$SEEDS ONLY=$ONLY setsid nohup python3 remote_run.py > run.log 2>&1 < /dev/null & echo LAUNCHED"
Write-Host "Status: .\deploy_e9_rwt_large.ps1 -Status   Fetch: .\deploy_e9_rwt_large.ps1 -Fetch"
