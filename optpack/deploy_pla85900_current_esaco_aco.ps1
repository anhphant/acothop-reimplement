# Deploy / follow / fetch: current source, ESACO vs ACO++ on pla85900_10_*_10_03.
# 3 instance x 2 seed x 2 variant = 12 cases, 900s each, NPROC=12 on the SSH server.
#   .\deploy_pla85900_current_esaco_aco.ps1
#   .\deploy_pla85900_current_esaco_aco.ps1 -Status
#   .\deploy_pla85900_current_esaco_aco.ps1 -Fetch
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [string]$NPROC = '12',
    [string]$MAX_TIME = '900',
    [string]$SEEDS = '10,11'
)

$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/experiments-esaco-opt-pla85900-esaco-vs-aco-current'
$LOCAL  = $PSScriptRoot
$OUTDIR = 'results/pla85900_10_esaco_vs_aco_current_ssh'

if ($Status) {
    ssh $SSH "cd $REMOTE; echo '--- summary so far ---'; test -f $OUTDIR/summary.csv && wc -l $OUTDIR/summary.csv; tail -n 15 $OUTDIR/summary.csv; echo '--- run.log ---'; tail -n 15 run.log"
    exit 0
}

if ($Fetch) {
    New-Item -ItemType Directory -Force -Path (Join-Path $LOCAL 'results') | Out-Null
    scp -r "$SSH`:$REMOTE/$OUTDIR" (Join-Path $LOCAL 'results')
    Write-Host "Fetched -> $(Join-Path $LOCAL "results\pla85900_10_esaco_vs_aco_current_ssh")"
    exit 0
}

$tmp = Join-Path $env:TEMP 'esaco-vs-aco-current'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$srcTar = Join-Path $tmp 'src.tar.gz'
$instTar = Join-Path $tmp 'inst.tar.gz'
Remove-Item $srcTar, $instTar -ErrorAction SilentlyContinue

tar -czf $srcTar -C (Join-Path $LOCAL 'src') esaco
if (-not $?) { throw 'tar src failed' }
$instParent = (Resolve-Path (Join-Path $LOCAL '..\instances\pla85900-thop')).Path
$instFiles = @('pla85900_10_bsc_10_03.thop', 'pla85900_10_unc_10_03.thop',
               'pla85900_10_usw_10_03.thop')
tar -czf $instTar -C $instParent $instFiles
if (-not $?) { throw 'tar instances failed' }

ssh $SSH "mkdir -p $REMOTE/scripts $REMOTE/results $REMOTE/build $REMOTE/instances/pla85900-thop"
if (-not $?) { throw 'remote mkdir failed' }
scp $srcTar "$SSH`:$REMOTE/src.tar.gz"
scp $instTar "$SSH`:$REMOTE/inst.tar.gz"
scp (Join-Path $LOCAL 'scripts\run_current_esaco_vs_aco_pla85900.py') "$SSH`:$REMOTE/scripts/"
ssh $SSH "cd $REMOTE; tar -xzf src.tar.gz; tar -xzf inst.tar.gz -C instances/pla85900-thop; echo EXTRACT-OK; ls instances/pla85900-thop/pla85900_10_*_10_03.thop | wc -l"
if (-not $?) { throw 'remote extract failed' }

if ($NoLaunch) {
    Write-Host "Deployed only on $SSH`:$REMOTE"
    exit 0
}

$envPrefix = "NPROC=$NPROC MAX_TIME=$MAX_TIME SEEDS=`"$SEEDS`" SRC=$REMOTE/esaco INSTANCES_DIR=$REMOTE/instances/pla85900-thop OUT_DIR=$REMOTE/$OUTDIR ESACO_BUILD=1"
ssh $SSH "cd $REMOTE; $envPrefix nohup python3 scripts/run_current_esaco_vs_aco_pla85900.py > run.log 2>&1 & echo LAUNCHED pid `$!"
Write-Host "Launched 12 cases on $NPROC cores. Check: .\deploy_pla85900_current_esaco_aco.ps1 -Status"
Write-Host "Fetch: .\deploy_pla85900_current_esaco_aco.ps1 -Fetch"
