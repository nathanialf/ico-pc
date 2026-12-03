#!/usr/bin/env bash
# v0.9.8 CRACK-PASS: the crack fill's pass break on tile-based GPUs, measured (orchestrator only,
# after a build of main; the package agent cannot run replays).
#
# For each phone dump, at the phone's Auto and 2x settings, under two device profiles faked on
# lavapipe, the replay tool's --pass-times --stats --gpu-repeat 5 with the crack fill (the default)
# and without it (--no-crack-fill), then crack-pass-summary.py over the logs and over the rc3
# phone's perf CSV.  Nothing is compared byte for byte: nothing in the renderer changed (the
# package shipped no restructuring; see the hand-back).
#
# The profiles (rd_profile.c rd__profile_init and its [dev] keys; the phone's start lines):
#   pvr   the user's PowerVR phone (android-rc3 ico-pc.log:34): fog local on, DATE stencil, store
#         plan on, blur fold on, fx local read on, uint views off, VU planes whole scales only,
#         shadow count one draw, no dynamic state, VU pre-pass off.  The fill is drawn in the pass
#         begun again after its copies, which the local fog keeps (rd_crack_fill.c fillWork, fold).
#   qcom  Qualcomm's own driver (issue 177's Adreno, v098/evidence/177/ico-pc.log: local read no,
#         fog local off, DATE snapshot, depth path copy): the fill in a pass of its own, then the
#         fog's colour-only pass, then lists 4-6 in a third.
# The settings (rd_constant_reads_ab.cmake's phone settings):
#   phoneauto  --enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189
#              --present 2364x1080   (Resolution Auto on the phone: SCENE 2366x1080 or so)
#   phone2x    --enhanced --resolution 2x --aspect 2.189 --present 2364x1080
#
# usage: crack-pass.sh            (every dump, both settings, both profiles: 5 x 2 x 2 x 2 runs)
#        crack-pass.sh --smoke    (the first dump, phoneauto, pvr: 2 runs)
# Output: $SCRATCH/v098/evidence/perf/crack-pass/<dump>-<setting>-<profile>-<fill|nofill>.log
#         and $SCRATCH/v098/evidence/perf/crack-pass.md (the summary).
# Each tool run takes $SCRATCH/replay.lock itself (do not wrap the script in flock).
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u
cd "${ICO_PC_ROOT:-.}"
EV=$SCRATCH/v098/evidence/perf
OUT=$EV/crack-pass
mkdir -p "$OUT"
TOOL=${TOOL:-build-host/linux-x64/port/render/rd_replay_tool}
export VK_ICD_FILENAMES=${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}
[ -x "$TOOL" ] || { echo "no $TOOL: build main first"; exit 1; }

DUMPS="dist/frame-20261028-105852-v4103.zip
dist/frame-20261028-151709-v2199.zip
dist/frame-20261028-173610-v4657.zip
$SCRATCH/v097/evidence/163/frame/frame-20261031-211530-v10103.rddump
dist/frame-20261022-232809-v5601.zip"

SETTINGS="phoneauto phone2x"
args_phoneauto="--enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189 --present 2364x1080"
args_phone2x="--enhanced --resolution 2x --aspect 2.189 --present 2364x1080"

PROFILES="pvr qcom"
env_pvr="ICO_RD_VU_PREPASS=0 ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_STORE_PLAN=1 ICO_RD_BLUR_FOLD=1 ICO_RD_FX_DST_LOCAL=1 ICO_RD_UINT_VIEW=0 ICO_RD_VU_PLANES=0 ICO_RD_SHADOW_ONE=1"
env_qcom="ICO_RD_VU_PREPASS=0 ICO_VK_FAKE_NO_DYNAMIC=1 ICO_VK_FAKE_ADRENO=1 ICO_VK_FAKE_NO_DST=1 ICO_RD_FOG_PATH=copy ICO_RD_DATE_PATH=snapshot ICO_RD_STORE_PLAN=1 ICO_RD_BLUR_FOLD=1 ICO_RD_FX_DST_LOCAL=0 ICO_RD_UINT_VIEW=0 ICO_RD_VU_PLANES=0 ICO_RD_SHADOW_ONE=1"

if [ "${1:-}" = "--smoke" ]; then
  DUMPS=$(echo "$DUMPS" | head -1); SETTINGS=phoneauto; PROFILES=pvr
fi

name() { basename "$1" | sed 's/\.zip$//; s/\.rddump$//'; }

n=0; bad=0
for d in $DUMPS; do
  [ -f "$d" ] || { echo "skip $d: not here"; continue; }
  b=$(name "$d")
  for s in $SETTINGS; do
    eval "args=\$args_$s"
    for p in $PROFILES; do
      eval "penv=\$env_$p"
      for f in fill nofill; do
        extra=""; [ $f = nofill ] && extra="--no-crack-fill"
        L=$OUT/$b-$s-$p-$f.log
        # shellcheck disable=SC2086
        flock $SCRATCH/replay.lock env ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0 $penv \
          timeout 1200 "$TOOL" "$d" "${L%.log}.png" --pass-times --stats --gpu-repeat 5 $args $extra > "$L" 2>&1
        rc=$?
        n=$((n + 1))
        if [ $rc != 0 ]; then
          bad=$((bad + 1)); echo "exit $rc: $L"; tail -3 "$L"
        fi
      done
    done
  done
done
echo "$n runs, $bad failed"
python3 -I $EV/crack-pass-summary.py --rc3 $SCRATCH/v094/evidence/android-rc3/ico-pc-passes.csv \
  --runs "$OUT" --out $EV/crack-pass.md
echo "summary: $EV/crack-pass.md"
