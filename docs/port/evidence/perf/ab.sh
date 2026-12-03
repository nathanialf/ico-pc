#!/usr/bin/env bash
# CHEAPPASSES A/B on lavapipe with main's built rd_replay_tool (no build).
# usage: ab.sh <arm> <setting: orig|enh2x43|phone|phone43> [ENV=V ...] [-- TOOLARGS...]
#   orig/enh2x43: compared with the v0.9.5 w3 pass-dump baselines (byte-exact before);
#   phone: compared with the arm "base" of the same setting (run it first: ab.sh base phone)
# One run at a time under $SCRATCH/replay.lock.  Outputs: evidence/cheap/<arm>-<setting>/
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u
cd "${ICO_PC_ROOT:-.}"
ARM=$1; SET=$2; shift 2
ENVS=(); XARGS=()
while [ $# -gt 0 ]; do if [ "$1" = -- ]; then shift; XARGS=("$@"); break; fi; ENVS+=("$1"); shift; done
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
TOOL=build-host/linux-x64/port/render/rd_replay_tool
EV=$SCRATCH/v098/evidence/cheap
OUT=$EV/$ARM-$SET; mkdir -p $OUT
PVR="ICO_RD_VU_PREPASS=0 ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_STORE_PLAN=1 ICO_RD_BLUR_FOLD=1 ICO_RD_FX_DST_LOCAL=1 ICO_RD_UINT_VIEW=0 ICO_RD_VU_PLANES=0 ICO_RD_SHADOW_ONE=1"
case $SET in
  orig) args="--aspect 4:3"; prof="";;
  enh2x43) args="--enhanced --aspect 4:3 --resolution 2x --present 1280x960"; prof="";;
  phone43) args="--enhanced --resolution 1440x1080 --full-height --full-pixel --aspect 4:3 --present 1440x1080"; prof="$PVR";;
  phone) args="--enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189 --present 2364x1080"; prof="$PVR";;
esac
name() { local d=$1; echo "$(basename $(dirname $d))-$(basename $d .rddump)" | sed 's/^ico-dumps-//; s/^102-//; s/^95-//; s/^deja-//; s/^keep-//; s/\.zip$//'; }
LIST=$(cat ${LISTFILE:-$SCRATCH/v094/before/dumps.txt})
if [ $SET = phone ]; then
  LIST="$LIST dist/frame-20261028-105852-v4103.zip dist/frame-20261028-151709-v2199.zip dist/frame-20261028-173610-v4657.zip dist/frame-20261028-204306-v2251.zip $SCRATCH/v098/evidence/rc3/frame-20261102-091017-v15677.zip $SCRATCH/v098/evidence/rc4/frame-20261102-114223-v2381.zip $SCRATCH/v098/evidence/rc5/frame-20261102-122555-v3347.zip"
fi
for d in $LIST; do
  [ -f "$d" ] || continue
  b=$(name $d)
  grep -q " $b\$" $OUT/runs.txt 2>/dev/null && [ -f $OUT/$b.log ] && grep -q "stats:\|cannot show" $OUT/$b.log && continue # done before
  A=$OUT/$b; mkdir -p $A
  flock $SCRATCH/replay.lock env ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0 $prof "${ENVS[@]}" timeout 900 $TOOL "$d" $A/out.png --pass-dump $A --stats $args "${XARGS[@]}" > $A.log 2>&1
  echo "rc $? $b" >> $OUT/runs.txt
  if [ $SET = phone -o $SET = phone43 ]; then B=$EV/base-$SET/$b; else B=$SCRATCH/v095/after/w3/pd/$b-$SET; fi
  if [ "${KEEP:-0}" = 0 ] && [ "$ARM" != base ] && [ -d $B ]; then
    /usr/bin/python3 $SCRATCH/v0710/cmp_dirs.py $B $A > $A.cmp 2>&1
    rm -rf $A
  fi
done
echo done $ARM $SET
