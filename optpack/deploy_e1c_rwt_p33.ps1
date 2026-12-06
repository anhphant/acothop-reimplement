# E1c: RWT-B on held-out pla33810 instances (_01, _02 x bsc/unc/usw). 240 runs x 900 s, ~5-6 h with NPROC=12.
# Reuses the exact binary of E1 (~/Research/acothop/e1-rwt-heldout/build/e1bin, HEAD 046345c) so E1 and E1c compare 1:1.
#   .\deploy_e1c_rwt_p33.ps1            deploy + launch
#   .\deploy_e1c_rwt_p33.ps1 -Status    progress
#   .\deploy_e1c_rwt_p33.ps1 -Fetch     copy out/best_sol/run.log back, run analyze.py
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [string]$NPROC = '12',
    [string]$TL = '900'
)
$ErrorActionPreference = 'Stop'
$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/e1c-rwt-p33'
$E1DIR  = '~/Research/acothop/e1-rwt-heldout'
$LOCAL  = $PSScriptRoot
$RES    = Join-Path $LOCAL 'results\e1c_rwt_p33_heldout'

if ($Status) {
    ssh $SSH "cd $REMOTE; echo done: `$(grep -c rc= out/summary.txt 2>/dev/null) / 240; tail -n 3 run.log; echo running: `$(pgrep -c e1bin); uptime; free -g | head -2"
    exit 0
}

if ($Fetch) {
    ssh $SSH "cd $REMOTE; tar -czf fetch.tar.gz --exclude='out/*.sol' out best_sol run.log"
    $t = Join-Path $env:TEMP 'e1c-fetch.tar.gz'
    scp "$SSH`:$REMOTE/fetch.tar.gz" $t
    tar -xzf $t -C $RES
    python (Join-Path $RES 'analyze.py') (Join-Path $RES 'out')
    exit 0
}

$tmp = Join-Path $env:TEMP 'e1c-deploy'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$instTar = Join-Path $tmp 'inst.tar.gz'
Remove-Item $instTar -ErrorAction SilentlyContinue
$p33 = (Resolve-Path (Join-Path $LOCAL '..\instances\pla33810-thop')).Path
$files = foreach ($k in 'bsc', 'unc', 'usw') { foreach ($s in '01', '02') { "pla33810_10_${k}_10_$s.thop" } }
foreach ($f in $files) { Copy-Item (Join-Path $p33 $f) $tmp }
tar -czf $instTar -C $tmp $files

ssh $SSH "mkdir -p $REMOTE/build $REMOTE/instances $REMOTE/verification && cp $E1DIR/build/e1bin $REMOTE/build/ && cp $E1DIR/verification/thop_check.py $REMOTE/verification/ && sha256sum $E1DIR/build/e1bin $REMOTE/build/e1bin"
scp $instTar "$SSH`:$REMOTE/inst.tar.gz"
scp (Join-Path $RES 'remote_run.py') (Join-Path $RES 'analyze.py') "$SSH`:$REMOTE/"
ssh $SSH "cd $REMOTE && tar -xzf inst.tar.gz -C instances && ls instances | wc -l && ./build/e1bin --help > /dev/null 2>&1; echo BIN-OK"
if ($NoLaunch) { Write-Host 'Deployed only.'; exit 0 }
ssh $SSH "cd $REMOTE && NPROC=$NPROC TL=$TL setsid nohup python3 remote_run.py > run.log 2>&1 < /dev/null & echo LAUNCHED"
Write-Host "Status: .\deploy_e1c_rwt_p33.ps1 -Status   Fetch: .\deploy_e1c_rwt_p33.ps1 -Fetch"
