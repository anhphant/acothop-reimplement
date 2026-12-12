#!/usr/bin/env bash
# LÀM GÌ:   build tests/check_main.cpp và chạy nó trên vài instance: mọi bản nhanh phải trùng bản định nghĩa
#           (pack, fast path, cận Σd/s², best_next, đọc pheromone, tour NN, station LS). Thay các cờ -D*_VERIFY cũ.
# DÙNG:     tests/check.sh <out_dir>             -> eil51, pr107, pla7397 + 9 instance biên
#           FULL=1 tests/check.sh <out_dir>      -> thêm pla33810 (bsc, unc, usw), không so pack với reference
# CẦN:      g++ (C++17), python (sinh instance biên vào <out_dir>/edge nếu chưa có).
set -euo pipefail

HERE="$(cd "$(dirname "$0")/.." && pwd)"                # .../optpack/src/opt-ver-2
ROOT="${ROOT:-$(cd "$HERE/../../.." && pwd)}"            # repo root (chứa instances/)
OUT="${1:?usage: check.sh <out_dir>}"
mkdir -p "$OUT"

EXE="$OUT/check"
STACK=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) STACK="-Wl,--stack,1073741824"; EXE="$EXE.exe";; *) ulimit -s unlimited || true;; esac
g++ -std=c++17 -O2 $STACK -o "$EXE" "$HERE/tests/check_main.cpp"

EDGE="$OUT/edge"
[ -f "$EDGE/e_small.thop" ] || python "$HERE/tools/gen_edge_instances.py" "$EDGE" >/dev/null

I="$ROOT/instances"
E51="$ROOT/optpack/results/e2_std_pilot/instances/eil51_03_bsc_01_01.thop"
# instance | tùy chọn của check
RUNS=(
  "$E51|--gens 100"
  "$E51|--gens 50 --localsearch 0 --seed 2"
  "$I/pr107-thop/pr107_01_bsc_01_01.thop|--gens 50"
  "$I/pla7397-thop/pla7397_10_bsc_10_03.thop|--gens 10 --pack-checks 30"
)
for f in "$EDGE"/*.thop; do RUNS+=("$f|--gens 10 --pack-checks 20"); done
if [ -n "${FULL:-}" ]; then
  for v in bsc unc usw; do RUNS+=("$I/pla33810-thop/pla33810_10_${v}_10_03.thop|--gens 5 --pack-checks 0 --prefixes 16"); done
fi

run_one() {
  IFS='|' read -r inst opts <<<"$1"
  local tag; tag="$(basename "$inst" .thop)_$(echo "$opts" | tr -cd 'a-z0-9')"
  if "$EXE" "$inst" $opts >"$OUT/$tag.out" 2>"$OUT/$tag.err"; then grep '^\[check\]' "$OUT/$tag.out"
  else echo "[check] FAILED $inst $opts (see $OUT/$tag.err)"; tail -1 "$OUT/$tag.out"; return 1; fi
}
export -f run_one; export EXE OUT
if printf '%s\n' "${RUNS[@]}" | xargs -P "${JOBS:-6}" -I{} bash -c 'run_one "$@"' _ {}; then
  echo "check: all runs passed"
else
  echo "check: FAILED"; exit 1
fi
