# E2: standard ThOP benchmark pilot, ACO++ (benchmark/aco++, tuned params) vs opt-ver-2 (B02, rwt0).
# 24 instances x 4 configs (acopp, B02, rwt0, P2) x 10 seeds = 960 runs, budget ceil((n-2)k/10) s (Chagas & Wagner).
# CPU ~62 h -> ~5-6 h wall with NPROC=12.  See results/e2_std_pilot/remote_run.py.
#   .\deploy_e2_std_pilot.ps1            E0 gate + deploy + build + launch
#   .\deploy_e2_std_pilot.ps1 -Status    progress
#   .\deploy_e2_std_pilot.ps1 -Fetch     copy out/best_sol/run.log back, run analyze.py
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [switch]$SkipE0,
    [string]$NPROC = '12',
    [string]$SEEDS = '1,2,3,4,5,6,7,8,9,10'
)
$ErrorActionPreference = 'Stop'
$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/e2-std-pilot'
$LOCAL  = $PSScriptRoot
$RES    = Join-Path $LOCAL 'results\e2_std_pilot'
$ACOPP  = (Resolve-Path (Join-Path $LOCAL '..\benchmark\aco++')).Path

if ($Status) {
    ssh $SSH "cd $REMOTE; echo done: `$(grep -c rc= out/summary.txt 2>/dev/null) / 960; tail -n 3 run.log; echo running: `$(pgrep -c 'optv2|acothop'); uptime; free -g | head -2"
    exit 0
}

if ($Fetch) {
    ssh $SSH "cd $REMOTE; tar -czf fetch.tar.gz --exclude='out/*.sol' out best_sol run.log"
    $t = Join-Path $env:TEMP 'e2-fetch.tar.gz'
    scp "$SSH`:$REMOTE/fetch.tar.gz" $t
    tar -xzf $t -C $RES
    python (Join-Path $RES 'analyze.py') (Join-Path $RES 'out')
    exit 0
}

if (-not $SkipE0) {
    $gitBash = 'C:\Program Files\Git\bin\bash.exe'
    if (-not (Test-Path $gitBash)) { $gitBash = 'bash' }
    & $gitBash (Join-Path $LOCAL 'scripts/regress_optv2.sh')
    if ($LASTEXITCODE -ne 0) { throw 'E0 regression failed: not deploying' }
}

$tmp = Join-Path $env:TEMP 'e2-deploy'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$srcTar = Join-Path $tmp 'src.tar.gz'; $acoTar = Join-Path $tmp 'aco.tar.gz'; $instTar = Join-Path $tmp 'inst.tar.gz'
Remove-Item $srcTar, $acoTar, $instTar -ErrorAction SilentlyContinue
tar -czf $srcTar -C (Join-Path $LOCAL 'src') opt-ver-2
$acoFiles = @(Get-ChildItem $ACOPP -File | Where-Object { $_.Name -match '\.(c|h)$' -or $_.Name -eq 'Makefile' } | ForEach-Object Name)
tar -czf $acoTar -C $ACOPP $acoFiles
$instFiles = @(Get-ChildItem (Join-Path $RES 'instances') -Filter *.thop | ForEach-Object Name)
if ($instFiles.Count -ne 24) { throw "expected 24 instances in $RES\instances, found $($instFiles.Count)" }
tar -czf $instTar -C (Join-Path $RES 'instances') $instFiles

ssh $SSH "mkdir -p $REMOTE/build $REMOTE/instances $REMOTE/verification $REMOTE/src $REMOTE/aco"
scp $srcTar "$SSH`:$REMOTE/src.tar.gz"
scp $acoTar "$SSH`:$REMOTE/aco.tar.gz"
scp $instTar "$SSH`:$REMOTE/inst.tar.gz"
scp (Join-Path $RES 'remote_run.py') (Join-Path $RES 'acopp_params.py') (Join-Path $RES 'analyze.py') "$SSH`:$REMOTE/"
scp (Join-Path $LOCAL 'verification\thop_check.py') "$SSH`:$REMOTE/verification/"
ssh $SSH ("cd $REMOTE && tar -xzf src.tar.gz -C src && tar -xzf aco.tar.gz -C aco && tar -xzf inst.tar.gz -C instances " +
          "&& sed -i 's/\r$//' instances/*.thop && ls instances | wc -l " +
          "&& g++ -std=c++17 -O2 -o build/optv2 src/opt-ver-2/main.cpp && echo OPTV2-OK " +
          "&& (cd aco && make clean >/dev/null && make >/dev/null) && cp aco/acothop build/acothop && echo ACOPP-OK")
if ($NoLaunch) { Write-Host 'Deployed only.'; exit 0 }
ssh $SSH "cd $REMOTE && NPROC=$NPROC SEEDS=$SEEDS setsid nohup python3 remote_run.py > run.log 2>&1 < /dev/null & echo LAUNCHED"
Write-Host "Status: .\deploy_e2_std_pilot.ps1 -Status   Fetch: .\deploy_e2_std_pilot.ps1 -Fetch"
