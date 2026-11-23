# Deploy / follow / fetch the pla85900_10_03 fixed-ESACO vs origin run on the SSH server.
#   .\deploy_pla85900_fixed_vs_origin.ps1                 deploy + build + launch
#   .\deploy_pla85900_fixed_vs_origin.ps1 -Status         show live progress
#   .\deploy_pla85900_fixed_vs_origin.ps1 -Fetch          copy results back locally
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [switch]$IncludeCurrentOrigin,
    [string]$NPROC = '6',
    [string]$MAX_TIME = '900',
    [string]$SEED = '10'
)

$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/experiments-esaco-opt-pla85900-fixed-vs-origin'
$LOCAL  = $PSScriptRoot
$OUTDIR = 'results/pla85900_10_fixed_vs_origin_ssh'

if ($Status) {
    ssh $SSH "cd $REMOTE; echo '--- summary so far ---'; test -f $OUTDIR/summary.csv && wc -l $OUTDIR/summary.csv; tail -n 20 $OUTDIR/summary.csv; echo '--- run.log ---'; tail -n 15 run.log"
    exit 0
}

if ($Fetch) {
    New-Item -ItemType Directory -Force -Path (Join-Path $LOCAL 'results') | Out-Null
    scp -r "$SSH`:$REMOTE/$OUTDIR" (Join-Path $LOCAL 'results')
    Write-Host "Fetched -> $(Join-Path $LOCAL "results\pla85900_10_fixed_vs_origin_ssh")"
    exit 0
}

$tmp = Join-Path $env:TEMP 'esaco-fixed-vs-origin'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$fixedTar = Join-Path $tmp 'fixed-src.tar.gz'
$originTar = Join-Path $tmp 'origin-src.tar.gz'
$instTar  = Join-Path $tmp 'instances.tar.gz'
Remove-Item $fixedTar, $originTar, $instTar -ErrorAction SilentlyContinue

tar -czf $fixedTar  -C (Join-Path $LOCAL 'src') esaco
if (-not $?) { throw 'tar current src failed' }
tar -czf $originTar -C (Join-Path $LOCAL 'verification\baseline_src\src') esaco
if (-not $?) { throw 'tar baseline src failed' }
# Only the 3 needed instances (~60 MB) — tarring all 90 files (~315 MB) makes scp hang.
$instParent = (Resolve-Path (Join-Path $LOCAL '..\instances\pla85900-thop')).Path
$instFiles = @('pla85900_10_bsc_10_03.thop', 'pla85900_10_unc_10_03.thop',
               'pla85900_10_usw_10_03.thop')
tar -czf $instTar -C $instParent $instFiles
if (-not $?) { throw 'tar instances failed' }

ssh $SSH "mkdir -p $REMOTE/scripts $REMOTE/results $REMOTE/fixed $REMOTE/origin $REMOTE/instances $REMOTE/build"
if (-not $?) { throw 'remote mkdir failed' }

scp $fixedTar "$SSH`:$REMOTE/fixed-src.tar.gz"
scp $originTar "$SSH`:$REMOTE/origin-src.tar.gz"
scp $instTar  "$SSH`:$REMOTE/instances.tar.gz"
scp (Join-Path $LOCAL 'scripts\run_fixed_vs_origin_pla85900.py') "$SSH`:$REMOTE/scripts/"

ssh $SSH "cd $REMOTE; tar -xzf fixed-src.tar.gz -C fixed; tar -xzf origin-src.tar.gz -C origin; tar -xzf instances.tar.gz -C instances; echo EXTRACT-OK; ls instances/pla85900-thop/pla85900_10_*_10_03.thop | wc -l"
if (-not $?) { throw 'remote extract failed' }

if ($NoLaunch) {
    Write-Host "Deployed only. Build/launch manually on $SSH`:$REMOTE"
    exit 0
}

$extra = if ($IncludeCurrentOrigin) { 'INCLUDE_CURRENT_ORIGIN=1' } else { 'INCLUDE_CURRENT_ORIGIN=0' }
$envPrefix = "NPROC=$NPROC MAX_TIME=$MAX_TIME SEED=$SEED $extra SRC_FIXED=$REMOTE/fixed/esaco SRC_ORIGIN=$REMOTE/origin/esaco INSTANCES_DIR=$REMOTE/instances/pla85900-thop OUT_DIR=$REMOTE/$OUTDIR ESACO_BUILD=1"
ssh $SSH "cd $REMOTE; $envPrefix nohup python3 scripts/run_fixed_vs_origin_pla85900.py > run.log 2>&1 & echo LAUNCHED pid `$!"
Write-Host "Launched ($NPROC parallel tasks). Check:  .\deploy_pla85900_fixed_vs_origin.ps1 -Status"
Write-Host "Fetch results:                        .\deploy_pla85900_fixed_vs_origin.ps1 -Fetch"
