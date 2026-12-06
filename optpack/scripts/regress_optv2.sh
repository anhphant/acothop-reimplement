#!/usr/bin/env bash
# E0 (docs/experiment_plan.md): regression check for src/opt-ver-2.
#
# Builds the reference solver from a git commit (default 046345c) and the
# current working-tree src/opt-ver-2. Runs both for a fixed number of
# generations, then requires, for every (instance, flag set):
#   - byte-identical .sol, and
#   - identical "best <profit>, iteration: <g>" trajectory (time column ignored).
#
# usage: scripts/regress_optv2.sh [REF_COMMIT]          (run from optpack/)
# env:   GENS (30), SEED (10), INST_DIR (../instances), FLAGSETS (see below),
#        REGRESS_EXTRA_INST (extra instance paths, space separated)
# exit:  0 = all identical, 1 = some mismatch, 2 = build/run failure
set -u
cd "$(dirname "$0")/.."                        # optpack/
REF=${1:-046345c}
GENS=${GENS:-30}
SEED=${SEED:-10}
INST_DIR=${INST_DIR:-../instances}
WORK=build/regress
COMMON="--ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 --nnants 20 --nnls 20 --time 100000"

# Flag sets that must stay identical: the default (RWT-B on) and the old behaviour (RWT off).
# New experimental flags must default to OFF, so they never appear here.
FLAGSETS=${FLAGSETS:-"default|;rwt0|--rwt-adapt 0"}

INSTS="$INST_DIR/dsj1000-thop/dsj1000_10_bsc_10_03.thop
$INST_DIR/pla7397-thop/pla7397_10_bsc_10_03.thop
$INST_DIR/pla33810-thop/pla33810_10_bsc_10_03.thop"
for x in ${REGRESS_EXTRA_INST:-}; do INSTS="$INSTS
$x"; done

case "$(uname -s)" in
  MINGW*|MSYS*|CYGWIN*) LDF="-Wl,--stack,1073741824"; EXE=.exe ;;
  *) LDF=""; EXE=""; ulimit -s unlimited 2>/dev/null || ulimit -s 1048576 ;;
esac

mkdir -p "$WORK/ref_src" "$WORK/out"
rm -rf "$WORK/ref_src"/* "$WORK/out"/*

echo "[E0] reference = $REF, gens = $GENS, seed = $SEED"
git archive "$REF" src/opt-ver-2 | tar -x -C "$WORK/ref_src" || { echo "git archive failed"; exit 2; }

build() {  # $1 = src dir, $2 = output binary
  g++ -std=c++17 -O2 $LDF -o "$2" "$1/main.cpp" || { echo "build failed: $1"; exit 2; }
}
build "$WORK/ref_src/src/opt-ver-2" "$WORK/ref$EXE" &
build src/opt-ver-2 "$WORK/cur$EXE" &
wait
[ -x "$WORK/ref$EXE" ] && [ -x "$WORK/cur$EXE" ] || { echo "build failed"; exit 2; }

traj() { grep '^best ' "$1" | sed 's/,[[:space:]]*time.*//' ; }

fail=0; n=0
IFS=';' read -ra SETS <<< "$FLAGSETS"
while IFS= read -r inst; do
  [ -f "$inst" ] || { echo "missing instance $inst"; exit 2; }
  base=$(basename "$inst" .thop)
  for fs in "${SETS[@]}"; do
    name=${fs%%|*}; flags=${fs#*|}
    for v in ref cur; do
      o="$WORK/out/${base}_${name}_$v"
      "$WORK/$v$EXE" --inputfile "$inst" --outputfile "$o.sol" --seed "$SEED" \
        --max-generations "$GENS" $COMMON $flags > "$o.out" 2> "$o.err" &
    done
    wait
    r="$WORK/out/${base}_${name}_ref"; c="$WORK/out/${base}_${name}_cur"
    for f in "$r" "$c"; do
      grep -q '^Best objective' "$f.out" || { echo "run failed: $f (see $f.err)"; exit 2; }
    done
    n=$((n+1))
    if cmp -s "$r.sol" "$c.sol" && diff -q <(traj "$r.out") <(traj "$c.out") >/dev/null; then
      echo "SAME  $base [$name]  $(grep '^Best objective' "$c.out")  gens=$(traj "$c.out" | wc -l)"
    else
      fail=$((fail+1))
      echo "DIFF  $base [$name]  ref: $(grep '^Best objective' "$r.out")  cur: $(grep '^Best objective' "$c.out")"
    fi
  done
done <<< "$INSTS"

echo "[E0] $((n-fail))/$n identical"
[ "$fail" -eq 0 ] || exit 1
