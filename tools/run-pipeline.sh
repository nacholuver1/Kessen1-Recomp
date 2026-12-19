#!/bin/sh
# K1 Stage A pipeline (adapted from D:\Kessen II\tools\run-pipeline.sh). Steps after the ELF copy:
#   sh tools/run-pipeline.sh [--from STEP]     steps: ghidra analyzer config recomp scan
# Changes vs K2: no extract/elf/overlays steps (raw ELF game/SLUS_200.98, no overlays); config step also runs the
# K1 jump-table recovery and row completion; scan step checks the generated code for unregistered hand-over targets.
# Heavy steps run at idle priority on the upper half of the cores (mask FF00). MSYS2_ARG_CONV_EXCL stops Git Bash
# from turning cmd's "/low" into a path.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd -W 2>/dev/null || pwd)
cd "$ROOT"
export MSYS2_ARG_CONV_EXCL='*'
PS2R="D:\\Kessen II\\out\\ps2recomp"
steps="ghidra analyzer config recomp scan"
case "$#:${1:-}" in 0:) FROM=ghidra ;; 2:--from) FROM=$2 ;; *) echo "usage: sh tools/run-pipeline.sh [--from STEP] ($steps)"; exit 2 ;; esac
run=0
for s in $steps; do [ "$s" = "$FROM" ] && run=1; eval "do_$s=$run"; done
[ $run = 1 ] || { echo "unknown step $FROM"; exit 2; }
log() { echo "[pipeline] $(date +%H:%M:%S) $*"; }
mkdir -p work/recomp analysis
if [ $do_ghidra = 1 ]; then log ghidra; sh tools/run-ghidra.sh; fi
if [ $do_analyzer = 1 ]; then
    log analyzer
    cp game/SLUS_200.98 analysis/k1.elf
    (cd analysis && cmd.exe /c start /low /affinity FF00 /b /wait "" "$PS2R\\ps2xAnalyzer\\Release\\ps2_analyzer.exe" k1.elf kessen1_analyzer.toml > ../work/analyzer.log 2>&1)
    grep -a 'SCE SDK symbol' work/analyzer.log
fi
if [ $do_config = 1 ]; then
    log config
    python -I tools/fix_ghidra_csv.py analysis/kessen1_ghidra.csv analysis/kessen1_ghidra.fixed.csv
    python -I tools/k1_jumptables.py game/SLUS_200.98 analysis analysis/kessen1_ghidra.fixed.csv > work/jumptables-pass1.txt
    python -I tools/k1_merge_rows.py game/SLUS_200.98 analysis/kessen1_ghidra.fixed.csv analysis/kessen1_ghidra.merged.csv analysis
    python -I tools/k1_jumptables.py game/SLUS_200.98 analysis analysis/kessen1_ghidra.merged.csv
    python -I tools/make_recomp_config.py analysis/kessen1_analyzer.toml "$ROOT/analysis/kessen1_ghidra.merged.csv" \
        "$ROOT/game/SLUS_200.98" work/recomp/kessen1.toml
fi
if [ $do_recomp = 1 ]; then
    log recomp
    mkdir -p generated && find generated -mindepth 1 -maxdepth 1 -exec rm -rf {} +
    (cd generated && cmd.exe /c start /low /affinity FF00 /b /wait "" "$PS2R\\ps2xRecomp\\Release\\ps2_recomp.exe" "$(cygpath -w "$ROOT/work/recomp/kessen1.toml")" > "$ROOT/work/recomp/recomp.log" 2>&1)
    grep -a -E '^Functions processed|^Unhandled|^Warnings' work/recomp/recomp.log
    grep -a -q '^Unhandled instructions: 0$' work/recomp/recomp.log || { echo "recompiler reported unhandled instructions"; exit 1; }
    grep -a -q 'skipped: 0, decode failures: 0' work/recomp/recomp.log || { echo "unexpected skipped functions or decode failures"; exit 1; }
fi
if [ $do_scan = 1 ]; then
    log scan
    python -I tools/k1_scan_generated.py
fi
log done
