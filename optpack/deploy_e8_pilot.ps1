# E8: 900 s pilot of C1.6 (--polish) on the SSH server. See results/e8_pilot/remote_run.py.
# 4 groups x 3 configs (B02, P1, P2) x 10 seeds = 120 runs, NPROC=12 -> ~3 h.
#   .\deploy_e8_pilot.ps1            E0 gate + deploy + build + launch
#   .\deploy_e8_pilot.ps1 -Status    progress
#   .\deploy_e8_pilot.ps1 -Fetch     copy out/best_sol/run.log back, run analyze.py
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [switch]$SkipE0,
    [string]$NPROC = '12',
    [string]$SEEDS = '1,2,3,4,5,6,7,8,9,10',
    [string]$ONLY = ''
)
$ErrorActionPreference = 'Stop'
$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/e8-pilot'
$LOCAL  = $PSScriptRoot
$RES    = Join-Path $LOCAL 'results\e8_pilot'
$INST   = (Resolve-Path (Join-Path $LOCAL '..\instances')).Path

if ($Status) {
    ssh $SSH "cd $REMOTE; echo done: `$(grep -c rc= out/summary.txt 2>/dev/null); tail -n 3 run.log; echo running: `$(pgrep -c e8bin); uptime; free -g | head -2"
    exit 0
}

if ($Fetch) {
    # keep best_sol/*.sol, drop the per-run .sol files
    ssh $SSH "cd $REMOTE; tar -czf fetch.tar.gz --exclude='out/*.sol' out best_sol run.log"
    $t = Join-Path $env:TEMP 'e8-fetch.tar.gz'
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

$tmp = Join-Path $env:TEMP 'e8-deploy'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$srcTar = Join-Path $tmp 'src.tar.gz'; $instTar = Join-Path $tmp 'inst.tar.gz'
Remove-Item $srcTar, $instTar -ErrorAction SilentlyContinue
tar -czf $srcTar -C (Join-Path $LOCAL 'src') opt-ver-2
$names = @('pla33810-thop/pla33810_10_bsc_10_03.thop', 'pla33810-thop/pla33810_10_unc_10_03.thop',
           'pla33810-thop/pla33810_10_usw_10_03.thop', 'pla85900-thop/pla85900_10_bsc_10_03.thop')
tar -czf $instTar -C $INST $names

ssh $SSH "mkdir -p $REMOTE/build $REMOTE/instances $REMOTE/verification $REMOTE/src"
scp $srcTar "$SSH`:$REMOTE/src.tar.gz"
scp $instTar "$SSH`:$REMOTE/inst.tar.gz"
scp (Join-Path $RES 'remote_run.py') (Join-Path $RES 'analyze.py') "$SSH`:$REMOTE/"
scp (Join-Path $LOCAL 'verification\thop_check.py') "$SSH`:$REMOTE/verification/"
ssh $SSH ("cd $REMOTE && tar -xzf src.tar.gz -C src && tar -xzf inst.tar.gz -C instances " +
          "&& sed -i 's/\r$//' instances/*/*.thop && ls instances/* | wc -l " +
          "&& g++ -std=c++17 -O2 -o build/e8bin src/opt-ver-2/main.cpp && echo E8BIN-OK")
if ($NoLaunch) { Write-Host 'Deployed only.'; exit 0 }
ssh $SSH "cd $REMOTE && NPROC=$NPROC SEEDS=$SEEDS ONLY=$ONLY setsid nohup python3 remote_run.py > run.log 2>&1 < /dev/null & echo LAUNCHED"
Write-Host "Status: .\deploy_e8_pilot.ps1 -Status   Fetch: .\deploy_e8_pilot.ps1 -Fetch"
