#!/bin/sh
# K1 Stage A1: ghidra headless import + auto analysis + ExportPS2Functions. Adapted from
# D:\Kessen II\tools\run-pipeline.sh (ghidra step). Changes: raw K1 ELF (no combined/overlay ELF),
# project name kessen1, output under k1proj, run at low priority on half the cores (mask FF00).
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
cd "$ROOT"
GHIDRA=/d/Tools/ghidra_12.2_PUBLIC
export JAVA_HOME="D:\\Tools\\jdk\\jdk-25.0.5.1+2"
rm -rf work/ghidra && mkdir -p work/ghidra/proj work/ghidra/scripts
rm -f analysis/kessen1_ghidra.csv analysis/kessen1_ghidra.toml
cp "/d/Kessen II/external/PS2Recomp/ps2xRecomp/tools/ghidra/ExportPS2Functions.java" work/ghidra/scripts/
A=$(cygpath -m "$ROOT/analysis")
printf 'Choose output TOML config file Save = %s/kessen1_ghidra.toml\nChoose output CSV file Save = %s/kessen1_ghidra.csv\n' \
    "$A" "$A" > work/ghidra/scripts/ExportPS2Functions.properties
cmd.exe //c "start /low /affinity FF00 /b /wait $(cygpath -w "$GHIDRA/support/analyzeHeadless.bat") $(cygpath -w "$ROOT/work/ghidra/proj") kessen1 -import $(cygpath -w "$ROOT/game/SLUS_200.98") -overwrite -scriptPath $(cygpath -w "$ROOT/work/ghidra/scripts") -postScript ExportPS2Functions.java -log $(cygpath -w "$ROOT/work/ghidra/analysis.log")" < /dev/null > work/ghidra/console.log 2>&1 || true
[ -s analysis/kessen1_ghidra.csv ] && grep -a -q 'Exported TOML config' work/ghidra/console.log \
    || { echo "ghidra export failed: see work/ghidra/console.log"; tail -5 work/ghidra/console.log; exit 1; }
grep -a -o 'Exported [0-9]* functions and [0-9]* executable labels' work/ghidra/console.log
