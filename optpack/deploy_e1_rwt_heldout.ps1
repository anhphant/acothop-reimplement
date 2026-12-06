# E1 (docs/experiment_plan.md): RWT-B held-out + delta sweep on the SSH server.
#   .\deploy_e1_rwt_heldout.ps1            deploy + build + launch (320 runs x 900 s, ~7-9 h with NPROC=12)
#   .\deploy_e1_rwt_heldout.ps1 -Status    progress
#   .\deploy_e1_rwt_heldout.ps1 -Fetch     copy .out/.err/check.txt/best_sol back, run analyze.py
param(
    [switch]$Fetch,
    [switch]$Status,
    [switch]$NoLaunch,
    [string]$NPROC = '12',
    [string]$TL = '900'
)
$ErrorActionPreference = 'Stop'
$SSH    = 'anhpha@100.83.57.64'
$REMOTE = '~/Research/acothop/e1-rwt-heldout'
$LOCAL  = $PSScriptRoot
$RES    = Join-Path $LOCAL 'results\e1_rwt_heldout'

if ($Status) {
    ssh $SSH "cd $REMOTE; echo done: `$(grep -c rc= out/summary.txt 2>/dev/null) / 320; tail -n 3 run.log; echo running: `$(pgrep -fc e1bin); uptime; free -g | head -2"
    exit 0
}

if ($Fetch) {
    ssh $SSH "cd $REMOTE; tar -czf fetch.tar.gz --exclude='out/*.sol' out best_sol run.log"
    $t = Join-Path $env:TEMP 'e1-fetch.tar.gz'
    scp "$SSH`:$REMOTE/fetch.tar.gz" $t
    tar -xzf $t -C $RES
    python (Join-Path $RES 'analyze.py') (Join-Path $RES 'out')
    exit 0
}

# --- regression gate (E0) before deploying ---
$gitBash = 'C:\Program Files\Git\bin\bash.exe'      # plain 'bash' may resolve to a broken WSL
if (-not (Test-Path $gitBash)) { $gitBash = 'bash' }
& $gitBash (Join-Path $LOCAL 'scripts/regress_optv2.sh')
if ($LASTEXITCODE -ne 0) { throw 'E0 regression failed: not deploying' }

$tmp = Join-Path $env:TEMP 'e1-deploy'
New-Item -ItemType Directory -Force -Path $tmp | Out-Null
$srcTar = Join-Path $tmp 'src.tar.gz'; $instTar = Join-Path $tmp 'inst.tar.gz'
Remove-Item $srcTar, $instTar -ErrorAction SilentlyContinue
tar -czf $srcTar -C (Join-Path $LOCAL 'src') opt-ver-2
$p85 = (Resolve-Path (Join-Path $LOCAL '..\instances\pla85900-thop')).Path
$p33 = (Resolve-Path (Join-Path $LOCAL '..\instances\pla33810-thop')).Path
Copy-Item (Join-Path $p33 'pla33810_10_unc_10_03.thop') $tmp
$files = foreach ($k in 'bsc', 'unc', 'usw') { foreach ($s in '01', '02') { "pla85900_10_${k}_10_$s.thop" } }
foreach ($f in $files + 'pla85900_10_bsc_10_03.thop') { Copy-Item (Join-Path $p85 $f) $tmp }
tar -czf $instTar -C $tmp ($files + 'pla85900_10_bsc_10_03.thop' + 'pla33810_10_unc_10_03.thop')

ssh $SSH "mkdir -p $REMOTE/build $REMOTE/instances $REMOTE/verification $REMOTE/src"
scp $srcTar "$SSH`:$REMOTE/src.tar.gz"
scp $instTar "$SSH`:$REMOTE/inst.tar.gz"
scp (Join-Path $RES 'remote_run.py') (Join-Path $RES 'analyze.py') "$SSH`:$REMOTE/"
scp (Join-Path $LOCAL 'verification\thop_check.py') "$SSH`:$REMOTE/verification/"
ssh $SSH "cd $REMOTE && tar -xzf src.tar.gz -C src && tar -xzf inst.tar.gz -C instances && ls instances | wc -l && g++ -std=c++17 -O2 -o build/e1bin src/opt-ver-2/main.cpp && echo BUILD-OK"
if ($NoLaunch) { Write-Host 'Deployed only.'; exit 0 }
ssh $SSH "cd $REMOTE && NPROC=$NPROC TL=$TL setsid nohup python3 remote_run.py > run.log 2>&1 < /dev/null & echo LAUNCHED"
Write-Host "Status: .\deploy_e1_rwt_heldout.ps1 -Status   Fetch: .\deploy_e1_rwt_heldout.ps1 -Fetch"
