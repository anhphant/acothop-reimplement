# Deploy / follow / fetch the pla85900_10 ESACO-vs-ACO++ run on the SSH server.
#   .\deploy_pla85900.ps1                 deploy + build + launch (nohup)
#   .\deploy_pla85900.ps1 -Status         show live progress
#   .\deploy_pla85900.ps1 -Fetch          copy results back to local results/
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [string]$NPROC = '12',
    [string]$MAX_TIME = '900'
)

$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/experiments-esaco-opt-pla85900'
$LOCAL  = $PSScriptRoot
$OUTDIR = 'results/pla85900_10_all_900_ssh'

if ($Status) {
    ssh $SSH "cd $REMOTE; echo '--- summary so far ---'; test -f $OUTDIR/summary.csv && wc -l $OUTDIR/summary.csv; echo '--- last lines ---'; tail -n 15 run.log"
    exit 0
}

if ($Fetch) {
    New-Item -ItemType Directory -Force -Path (Join-Path $LOCAL 'results') | Out-Null
    scp -r "$SSH`:$REMOTE/$OUTDIR" (Join-Path $LOCAL 'results')
    Write-Host "Fetched -> $(Join-Path $LOCAL "results\pla85900_10_all_900_ssh")"
    exit 0
}

$SRC_TAR  = Join-Path $env:TEMP 'esaco-pla85900-src.tar.gz'
$INST_TAR = Join-Path $env:TEMP 'esaco-pla85900-inst.tar.gz'
Remove-Item $SRC_TAR, $INST_TAR -ErrorAction SilentlyContinue

tar -czf $SRC_TAR -C (Join-Path $LOCAL 'src') esaco
if (-not $?) { throw 'tar src failed' }
$INST_DIR = (Resolve-Path (Join-Path $LOCAL '..\instances')).Path
tar -czf $INST_TAR -C $INST_DIR pla85900-thop
if (-not $?) { throw 'tar instances failed' }

ssh $SSH "mkdir -p $REMOTE/src $REMOTE/scripts $REMOTE/instances $REMOTE/results $REMOTE/build"
if (-not $?) { throw 'remote mkdir failed' }

scp $SRC_TAR  "$SSH`:$REMOTE/esaco-src.tar.gz"
scp $INST_TAR "$SSH`:$REMOTE/pla85900-inst.tar.gz"
scp (Join-Path $LOCAL 'scripts\run_esaco_origin_pla85900.py') "$SSH`:$REMOTE/scripts/"
scp (Join-Path $LOCAL 'scripts\analyze_pla85900.py')          "$SSH`:$REMOTE/scripts/"

ssh $SSH "cd $REMOTE; tar -xzf esaco-src.tar.gz -C src; tar -xzf pla85900-inst.tar.gz -C instances; echo EXTRACT-OK; ls instances/pla85900-thop/*.thop | wc -l"
if (-not $?) { throw 'remote extract failed' }

if ($NoLaunch) {
    Write-Host "Deployed only. Build/launch manually on $SSH`:$REMOTE"
    exit 0
}

ssh $SSH "cd $REMOTE; NPROC=$NPROC MAX_TIME=$MAX_TIME ESACO_BUILD=1 INSTANCES_DIR=$REMOTE/instances/pla85900-thop nohup python3 scripts/run_esaco_origin_pla85900.py > run.log 2>&1 & echo LAUNCHED pid `$!"
Write-Host "Launched. Check:  .\deploy_pla85900.ps1 -Status"
Write-Host "Fetch results:   .\deploy_pla85900.ps1 -Fetch"
