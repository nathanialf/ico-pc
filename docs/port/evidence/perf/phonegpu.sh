#!/usr/bin/env bash
# v0.9.8 PHONEGPU: the phone's GPU picture at native resolution, measured on lavapipe under the
# PowerVR phone's profile (orchestrator only, after a build of main with wt/PHONEGPU merged; the
# package agent cannot run replays).  Four parts, each one tool run a line under
# $SCRATCH/replay.lock (taken here, per run: do not wrap the script in flock):
#
#   passes  each phone dump at the phone's Resolution Auto, --pass-times --stats --gpu-repeat 9,
#           under two device profiles: pvr (the explicit flags of the rc1 phone's profile line,
#           evidence/stutter/ico-pc-previous.log:42, as crack-pass.sh) and mvk
#           (ICO_VK_FAKE_LIMITS=moltenvk: tile class, local read, no raster order; the brief's).
#           What to read: the aura's passes (AURA_WORK, WORK0, FEED128 x 3, SCENE) and their GPU
#           us against the reduction's (the other full-frame read of SCENE, 1:1), and list 11.
#   list    each dump's command lists without a device (--list --no-device): list 8's post
#           records (the aura's sprites: rect, UVs, blend) and list 11's draws.
#   vu      the VU program entries' two sets on each dump, pvr, Auto: ICO_RD_VU_SET=extended (the
#           phone's: "rd: VU shaders: extended set") against ICO_RD_VU_SET=plain ([dev] vu_set =
#           plain), each --pass-times --stats --gpu-repeat 9 (list 0's GPU time: on lavapipe the
#           vertex shaders run on the CPU, so the difference is the vertex work) and --time 40
#           (the CPU phases); the log must say which set drew.  The pictures differ by design
#           where a triangle crosses the wide-screen region (no card test, no tick cameras on
#           the plain set's draws): not compared.
#   sheet   the menu text's bake at 2x (rd_tex.c rd__sheet_bake_scaled_rect, new) against the
#           sheet shader (ICO_RD_SHEET_SHADER=1, [dev] sheet_shader = true): --pass-dump of every
#           phone dump and every corpus dump ($SCRATCH/v094/before/dumps.txt) at the phone's
#           Auto and at 2x, both ways, cmp_dirs.py: must be identical byte for byte (the gate);
#           the logs' "text:" lines say the bake was in force.
#
# All runs: ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0 ICO_RD_VU_PREPASS=0 (the phone: pre-pass off on
# a tile-based GPU).  The settings (crack-pass.sh's, rd_constant_reads_ab.cmake's):
#   phoneauto  --enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189
#              --present 2364x1080   (Resolution Auto on the 2364x1080 phone: SCENE 2366x1080)
#   phone2x    --enhanced --resolution 2x --aspect 2.189 --present 2364x1080
# A dump drawn narrower than 2.189 cannot be shown wider: such a run is retried at the dump's own
# aspect (the same flags without --aspect) and the log name says "-ownaspect".
#
# usage: phonegpu.sh [all|passes|list|vu|sheet] [--smoke]   (all is the default; --smoke: the
#        first dump, pvr, phoneauto only; TOOL=<rd_replay_tool> overrides the build's)
# Output: $SCRATCH/v098/evidence/perf/phonegpu/{passes,list,vu,sheet}/... and the summary
#         $SCRATCH/v098/evidence/perf/phonegpu.md (phonegpu-summary.py, which also reads the
#         rc3 phone CSV and the rc1 log's 10 s lines).
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u
cd "${ICO_PC_ROOT:-.}"
MODE=all
SMOKE=0
for a in "$@"; do
  case "$a" in
    --smoke) SMOKE=1 ;;
    all|passes|list|vu|sheet) MODE=$a ;;
    *) echo "usage: $0 [all|passes|list|vu|sheet] [--smoke]"; exit 2 ;;
  esac
done
EV=$SCRATCH/v098/evidence/perf
OUT=$EV/phonegpu
TOOL=${TOOL:-build-host/linux-x64/port/render/rd_replay_tool}
CMP=$SCRATCH/v0710/cmp_dirs.py
CORPUS=$SCRATCH/v094/before/dumps.txt
export VK_ICD_FILENAMES=${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}
[ -x "$TOOL" ] || { echo "no $TOOL: build main first"; exit 1; }
mkdir -p "$OUT/passes" "$OUT/list" "$OUT/vu" "$OUT/sheet"

DUMPS="dist/frame-20261028-105852-v4103.zip
dist/frame-20261028-151709-v2199.zip
dist/frame-20261028-173610-v4657.zip
dist/frame-20261028-204306-v2251.zip"
[ $SMOKE = 1 ] && DUMPS=$(echo "$DUMPS" | head -1)

args_phoneauto="--enhanced --resolution 2364x1080 --full-height --full-pixel --aspect 2.189 --present 2364x1080"
args_phone2x="--enhanced --resolution 2x --aspect 2.189 --present 2364x1080"
COMMON="ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0 ICO_RD_VU_PREPASS=0"
env_pvr="ICO_VK_FAKE_NO_DYNAMIC=1 ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_STORE_PLAN=1 ICO_RD_BLUR_FOLD=1 ICO_RD_FX_DST_LOCAL=1 ICO_RD_UINT_VIEW=0 ICO_RD_VU_PLANES=0 ICO_RD_SHADOW_ONE=1"
env_mvk="ICO_VK_FAKE_LIMITS=moltenvk"
PROFILES="pvr mvk"
[ $SMOKE = 1 ] && PROFILES=pvr

name() { basename "$1" | sed 's/\.zip$//; s/\.rddump$//'; }
n=0; bad=0

# tool <log> <env words> -- <tool args...>: one locked run; a run refused for the aspect is
# retried at the dump's own aspect (log <name>-ownaspect.log); LAST is the log used
tool() {
  local log=$1 envs=$2; shift 3
  # shellcheck disable=SC2086
  flock $SCRATCH/replay.lock env $COMMON $envs timeout 1500 "$TOOL" "$@" > "$log" 2>&1
  local rc=$?
  if [ $rc != 0 ] && grep -q "cannot show" "$log"; then
    local own=${log%.log}-ownaspect.log a=() skip=0
    for x in "$@"; do
      if [ $skip = 1 ]; then skip=0; continue; fi
      if [ "$x" = --aspect ]; then skip=1; continue; fi
      a+=("$x")
    done
    # shellcheck disable=SC2086
    flock $SCRATCH/replay.lock env $COMMON $envs timeout 1500 "$TOOL" "${a[@]}" > "$own" 2>&1
    rc=$?
    log=$own
  fi
  n=$((n + 1))
  if [ $rc != 0 ]; then
    bad=$((bad + 1)); echo "exit $rc: $log" >&2; tail -3 "$log" >&2
  fi
  LAST=$log
}
LAST=

if [ $MODE = all ] || [ $MODE = passes ]; then
  for d in $DUMPS; do
    [ -f "$d" ] || { echo "skip $d: not here"; continue; }
    b=$(name "$d")
    for p in $PROFILES; do
      eval "penv=\$env_$p"
      L=$OUT/passes/$b-$p-phoneauto.log
      # shellcheck disable=SC2086
      tool "$L" "$penv" -- "$d" "${L%.log}.png" --pass-times --stats --gpu-repeat 9 $args_phoneauto
    done
  done
fi

if [ $MODE = all ] || [ $MODE = list ]; then
  for d in $DUMPS; do
    [ -f "$d" ] || continue
    b=$(name "$d")
    tool "$OUT/list/$b.txt" "" -- "$d" - --list --no-device
  done
fi

if [ $MODE = all ] || [ $MODE = vu ]; then
  for d in $DUMPS; do
    [ -f "$d" ] || continue
    b=$(name "$d")
    for set in extended plain; do
      L=$OUT/vu/$b-$set-gpu.log
      # shellcheck disable=SC2086
      tool "$L" "$env_pvr ICO_RD_VU_SET=$set" -- "$d" "${L%.log}.png" --pass-times --stats --gpu-repeat 9 $args_phoneauto
      grep -q "rd: VU shaders: $set set" "$LAST" || echo "vu $b $set: the log does not say the $set set drew ($LAST)"
      T=$OUT/vu/$b-$set-time.log
      # shellcheck disable=SC2086
      tool "$T" "$env_pvr ICO_RD_VU_SET=$set" -- "$d" "${T%.log}.png" --time 40 $args_phoneauto
    done
  done
fi

if [ $MODE = all ] || [ $MODE = sheet ]; then
  SDUMPS=$DUMPS
  if [ $SMOKE = 0 ] && [ -f $CORPUS ]; then SDUMPS="$DUMPS
$(cat $CORPUS)"; fi
  ident=0; differ=0
  : > "$OUT/sheet/summary.txt"
  for d in $SDUMPS; do
    [ -f "$d" ] || continue
    b=$(echo "$(basename "$(dirname "$d")")-$(name "$d")" | sed 's/^dist-//')
    for s in phoneauto phone2x; do
      [ $SMOKE = 1 ] && [ $s = phone2x ] && continue
      eval "args=\$args_$s"
      for arm in baked shader; do
        D=$OUT/sheet/$b-$s-$arm
        rm -rf "$D"; mkdir -p "$D"
        e="$env_pvr"; [ $arm = shader ] && e="$e ICO_RD_SHEET_SHADER=1"
        # shellcheck disable=SC2086
        tool "$D.log" "$e" -- "$d" "$D/out.png" --pass-dump "$D" --stats $args
      done
      A=$OUT/sheet/$b-$s-baked; B=$OUT/sheet/$b-$s-shader
      /usr/bin/python3 $CMP "$A" "$B" > "$B.cmp" 2>&1
      if [ $? = 0 ]; then
        ident=$((ident + 1))
      else
        differ=$((differ + 1))
        { echo "DIFF $b $s:"; grep -v identical "$B.cmp" | head -12; } | tee -a "$OUT/sheet/summary.txt"
      fi
    done
  done
  echo "sheet bake against the sheet shader: $ident identical, $differ differ" | tee -a "$OUT/sheet/summary.txt"
  [ $differ = 0 ] || echo "GATE FAIL: the baked 2x menu text differs from font_sheet_ps" | tee -a "$OUT/sheet/summary.txt"
fi

echo "$n runs, $bad failed"
python3 -I $EV/phonegpu-summary.py --out "$OUT/../phonegpu.md" --runs "$OUT" \
  --rc3 $SCRATCH/v094/evidence/android-rc3/ico-pc-passes.csv \
  --rc1 $SCRATCH/v098/evidence/stutter/ico-pc-previous.log
echo "summary: $EV/phonegpu.md"
