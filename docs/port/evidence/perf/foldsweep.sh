#!/usr/bin/env bash
# GPUROUND: the fades fold above 1x, modelled on main's tool (foldmodel.py).
# usage: foldsweep.sh <setting> <dump>...   setting: phone | phone43 | enh2x43 | fhd
# Per dump: --list --no-device for list 11's last SCREEN sprites into SCENE;
# ref = ICO_RD_FADES_FOLD=0 with --pass-dump; nos = the same with those
# sprites NOPed; then foldmodel.py with the steps fitted from SCENE.
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u
EV=$SCRATCH/v098/evidence/gpuround
TOOL=${TOOL:-${ICO_PC_ROOT:-.}/build-host/linux-x64/port/render/rd_replay_tool}
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
PVR="ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_STORE_PLAN=1 ICO_RD_BLUR_FOLD=1 ICO_RD_FX_DST_LOCAL=1 ICO_RD_UINT_VIEW=0 ICO_RD_VU_PLANES=0 ICO_RD_SHADOW_ONE=1 ICO_RD_BLEND=fixed ICO_RD_VU_PREPASS=0 ICO_RD_FADES_FOLD=0"
set_=$1; shift
case $set_ in
  phone) A="--enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189 --present 2364x1080";;
  phone43) A="--enhanced --resolution 1440x1080 --full-height --full-pixel --aspect 4:3 --present 1440x1080";;
  enh2x43) A="--enhanced --aspect 4:3 --resolution 2x --present 1280x960";;
  fhd) A="--enhanced --resolution 1920x1080 --full-height --full-pixel --present 1920x1080";;
  *) echo bad; exit 2;;
esac
for d in "$@"; do
  n=$(basename "$(dirname "$d")")-$(basename "$d" .rddump)
  O=$EV/fold/$set_/$n; mkdir -p $O/ref $O/nos
  "$TOOL" "$d" /dev/null --list --no-device > $O/list.txt 2>&1
  nops=$(python3 -I $EV/scripts/lastsprites.py $O/list.txt)
  if [ -z "$nops" ]; then echo "$n $set_: no list-11 sprites"; continue; fi
  a="$A"
  env $PVR flock $SCRATCH/replay.lock "$TOOL" "$d" $O/ref.png $a --stats --pass-dump $O/ref > $O/ref.log 2>&1
  if grep -q "cannot show" $O/ref.log; then
    a=$(echo "$A" | sed 's/--aspect [^ ]*//')
    env $PVR flock $SCRATCH/replay.lock "$TOOL" "$d" $O/ref.png $a --stats --pass-dump $O/ref > $O/ref.log 2>&1
  fi
  env $PVR flock $SCRATCH/replay.lock "$TOOL" "$d" $O/nos.png $a --stats --nop $nops --pass-dump $O/nos > $O/nos.log 2>&1
  echo "$n $set_ (nop $nops; $(grep -o 'display: scene [0-9.x]*' $O/ref.log | head -1)): $(python3 -I $EV/scripts/foldfit.py $O/ref $O/nos)"
done
