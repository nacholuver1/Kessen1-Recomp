# usage: bash work/audio_batch.sh <ini> <run numbers...>   (40 s intro runs, sound dropout log)
cd "$(dirname "$0")/.."
ini=$1; shift
for n in "$@"; do
  [ -d work/run$n ] && { echo "run$n exists"; exit 1; }
  powershell -NoProfile -ExecutionPolicy Bypass -File work/runk.ps1 -Name run$n -Seconds 40 -Lean -ExtraEnv "K1_INI=F:\\Kessen\\k1proj\\work\\$ini;K1_AUDIO_LOG=1" -ExtraArgs "--player" >/dev/null 2>&1
  s=work/run$n/stderr.log
  echo "run$n $ini exe=$(date -r out/k1/Release/kessen1.exe +%T) dry=[$(grep -oE '\[audio\] dry \+[0-9]+ at [0-9.]+' $s | awk '{print $NF}' | tr '\n' ' ')] first=[$(grep -m1 -E '\[perf:late\]' $s | grep -oE 'reanchored=[0-9]+ max_late_ms=[0-9.]+')] vps1=$(grep -m1 '\[perf\] ' $s | grep -oE 'guest_vps=[0-9.]+')"
done
