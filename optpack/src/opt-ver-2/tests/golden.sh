#!/usr/bin/env bash
# LÀM GÌ:   chạy bộ cấu hình golden (refactor_plan.md P0) và in "dấu vân tay" của mỗi run:
#           md5 của .sol + các dòng quỹ đạo tất định (best/iteration, Generations, Packing calls).
#           Hai bản build cho cùng dấu vân tay <=> refactor không đổi thuật toán.
# DÙNG:     tests/golden.sh <out_dir> [extra g++ flags...]
#           FINGERPRINT_ONLY=1 tests/golden.sh <out_dir>   -> chỉ tính lại golden.txt từ *.out/*.sol có sẵn
#           ví dụ: tests/golden.sh /tmp/g0            -> out_dir/golden.txt
#                  tests/golden.sh /tmp/g1 -O3         (so với g0: phải giống hệt)
#           Các cấu hình *s / *f chạy lại G1, G3, G4b với --sds 0 / --fastpath 0: dấu vân tay phải trùng
#           cấu hình gốc (hai tùy chọn ablation không đổi lời giải); script báo lỗi nếu khác.
# CẦN:      g++ (C++17), md5sum; chạy từ bất kỳ đâu (đường dẫn tính từ vị trí script).
set -euo pipefail

HERE="$(cd "$(dirname "$0")/.." && pwd)"          # .../optpack/src/opt-ver-2
ROOT="${ROOT:-$(cd "$HERE/../../.." && pwd)}"              # repo root (chứa instances/)
OUT="${1:?usage: golden.sh <out_dir> [g++ flags]}"; shift || true
mkdir -p "$OUT"

if [ -z "${FINGERPRINT_ONLY:-}" ]; then
EXE="$OUT/optv2"
STACK=""
case "$(uname -s)" in MINGW*|MSYS*|CYGWIN*) STACK="-Wl,--stack,1073741824"; EXE="$EXE.exe";; *) ulimit -s unlimited || true;; esac
g++ -std=c++17 -O2 $STACK "$@" -o "$EXE" "$HERE/main.cpp"
fi

I="$ROOT/instances"
E51="$ROOT/optpack/results/e2_std_pilot/instances/eil51_03_bsc_01_01.thop"
BASE="--ants 10 --alpha 1 --beta 2 --rho 0.5 --localsearch 1 --nnants 20 --nnls 20 --seed 10 --time 100000 --polish 0"

# mã | instance | cờ thêm | số generation
CONFIGS=(
  "G1|$E51||500"
  "G2|$I/pr107-thop/pr107_01_bsc_01_01.thop||200"
  "G3|$I/pla7397-thop/pla7397_10_bsc_10_03.thop||30"
  "G4b|$I/pla33810-thop/pla33810_10_bsc_10_03.thop||30"
  "G4u|$I/pla33810-thop/pla33810_10_unc_10_03.thop||30"
  "G4w|$I/pla33810-thop/pla33810_10_usw_10_03.thop||30"
  "G6a|$E51|--localsearch 0|100"
  "G6b|$I/pla7397-thop/pla7397_10_bsc_10_03.thop|--localsearch 0|20"
  "G7|$I/pla7397-thop/pla7397_10_bsc_10_03.thop|--polish 1 --polish-reserve 0|30"
  "G1s|$E51|--sds 0|500"
  "G1f|$E51|--fastpath 0|500"
  "G3s|$I/pla7397-thop/pla7397_10_bsc_10_03.thop|--sds 0|30"
  "G3f|$I/pla7397-thop/pla7397_10_bsc_10_03.thop|--fastpath 0|30"
  "G4bs|$I/pla33810-thop/pla33810_10_bsc_10_03.thop|--sds 0|30"
  "G4bf|$I/pla33810-thop/pla33810_10_bsc_10_03.thop|--fastpath 0|30"
)

run_one() {
  IFS='|' read -r tag inst extra gens <<<"$1"
  "$EXE" --inputfile "$inst" $BASE $extra --max-generations "$gens" \
         --outputfile "$OUT/$tag.sol" >"$OUT/$tag.out" 2>"$OUT/$tag.err"
}
if [ -z "${FINGERPRINT_ONLY:-}" ]; then
export -f run_one; export EXE OUT BASE
printf '%s\n' "${CONFIGS[@]}" | xargs -P "${JOBS:-6}" -I{} bash -c 'run_one "$@"' _ {}
fi

: >"$OUT/golden.txt"
fingerprint() {   # $1 = tag
  local tag="$1"
  {
    echo "== $tag"
    echo "sol $(md5sum <"$OUT/$tag.sol" | cut -c1-32)"
    # bỏ cột thời gian: chỉ giữ profit + iteration
    grep -E '^best ' "$OUT/$tag.out" | sed -E 's/,[[:space:]]+time.*//' | md5sum | sed 's/ .*/ best-trajectory/'
    grep -E '^(Generations|Packing calls|Best objective):' "$OUT/$tag.out"
  }
}
ABL=""
for c in "${CONFIGS[@]}"; do
  tag="${c%%|*}"
  case "$tag" in
    *s|*f) base="${tag%?}"   # ablation twin: same fingerprint as the base config, not listed in golden.txt
           if ! diff -q <(fingerprint "$base" | tail -n +2) <(fingerprint "$tag" | tail -n +2) >/dev/null; then
             echo "ABLATION MISMATCH: $tag differs from $base"; ABL=1
           fi ;;
    *) fingerprint "$tag" >>"$OUT/golden.txt" ;;
  esac
done
[ -z "$ABL" ] && echo "ablation twins (--sds 0, --fastpath 0): identical to their base configs"
echo "golden -> $OUT/golden.txt"
