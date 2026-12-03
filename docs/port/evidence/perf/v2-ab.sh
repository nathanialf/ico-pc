#!/bin/bash
# V2 GLOW-HOLD A/B (v0.9.4 wave 2): the between-tick presents pasting the glow of
# the tick's first present (the new default) against drawing the glow's chain
# at every present ([dev] glow_redraw = true, ICO_RD_GLOW_REDRAW=1: the old
# path), on the REBUILT replay tool (the existing binary has neither the hold
# nor the "glow held" words: both runs would redraw and the script says so).
#
# rd_replay_tool DUMP OUT --interp T PREV --presents 2 at Enhanced 4:3 2x: the two
# presents of a tick at Frame rate 60 (alpha T/2 and T), present 0 the tick's
# first.  Every run with ICO_RD_STILL_REPRESENT=0 (each present rendered: the
# still re-present would show a still one again and hide the hold) and
# ICO_RD_BLEND=fixed (the gate's blend).  Per case and mode three runs: SCENE
# and WORK2 (the glow's mask) read back per present, and the presented picture
# (--present 1280x960), into after/v2-ab/<case>/{redraw,held}/<T>-p<k>.png.
# Then cmp_dirs.py redraw vs held (every picture: percent differing, |d|
# histogram, max), v1-crops.py (V1's crop tool: bounding box, busiest windows,
# old | new | |d| x 8 at 3x) on SCENE-p1 and PRESENT-p1, and the region check:
# of SCENE-p1's differing pixels, how many lie within 32, 64 and 128 texels of
# the glow's mask (WORK2 not at its fill level, either run's present 1).
# Cases: still ticks (a dump as its own tick before, --interp-any, T 0.9; the
# expected result: identical) and pans (consecutive dumps, T 1.0; expected: the
# glow halo half a tick's pan behind, a few texels, near the mask only).
# Timing (lavapipe, an ALU proxy only): --time 9 --interp 1.0 PREV per pan case
# and mode, the "time:" lines and "glow held in N of 9 replays".
# Results: after/v2-ab/result.txt.  Refuses to start while ninja builds; each
# tool run under flock $SCRATCH/replay.lock (the tool takes no lock).
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u
cd "${ICO_PC_ROOT:-.}"
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
T=build-host/linux-x64/port/render/rd_replay_tool
O=$SCRATCH/v094/after/v2-ab
CROPS=$SCRATCH/v094/after/v1-crops.py
CMP=$SCRATCH/v0710/cmp_dirs.py
K=$SCRATCH/pcsx2cmp/godrays/port2/keep
E=$SCRATCH/v091/evidence/146/frame-20261025-221358-v2567
SET="--enhanced --aspect 4:3 --resolution 2x"
if ! flock -n $SCRATCH/build.lock true; then echo "v2-ab: a build holds build.lock: not started" >&2; exit 1; fi
mkdir -p $O
R=$O/result.txt
: > $R
echo "v2-ab $(date -u +%FT%TZ) tool $(stat -c %y $T)" >> $R
# name|cur|prev|T|extra
CASES="still-01076|$K/rd-01076.rddump|$K/rd-01076.rddump|0.9|--interp-any
still-v2567|$E/frame-20261025-221358-v2567.rddump|$E/frame-20261025-221358-v2567.rddump|0.9|--interp-any
pan-v2567|$E/frame-20261025-221358-v2567.rddump|$E/frame-20261025-221358-v2567-prev.rddump|1.0|
pan-01077|$K/rd-01077.rddump|$K/rd-01076.rddump|1.0|
pan-01078|$K/rd-01078.rddump|$K/rd-01077.rddump|1.0|
pan-01079|$K/rd-01079.rddump|$K/rd-01078.rddump|1.0|
pan-01080|$K/rd-01080.rddump|$K/rd-01079.rddump|1.0|"
run() { # log env args...
  local log=$1 env=$2; shift 2
  if ! flock -n $SCRATCH/build.lock true; then echo "   a build holds build.lock: $log not run" >> $R; return 1; fi
  # shellcheck disable=SC2086
  flock $SCRATCH/replay.lock env ICO_RD_BLEND=fixed ICO_RD_STILL_REPRESENT=0 $env \
    timeout 600 $T "$@" > $log 2>&1
  local rc=$?
  [ $rc -eq 0 ] || echo "   $log rc=$rc" >> $R
  return $rc
}
while IFS='|' read -r name cur prev t extra; do
  [ -f "$cur" ] && [ -f "$prev" ] || { echo "== $name: a dump is missing" >> $R; continue; }
  W=$O/$name
  rm -rf $W
  echo "== $name: $(basename $prev) -> $(basename $cur) at T $t $extra, 2 presents, $SET" >> $R
  ok=1
  for mode in redraw held; do
    mkdir -p $W/$mode
    env=ICO_RD_GLOW_REDRAW=0
    [ $mode = redraw ] && env=ICO_RD_GLOW_REDRAW=1
    for what in SCENE WORK2 PRESENT; do
      tgt="--target $what"
      [ $what = PRESENT ] && tgt="--present 1280x960"
      # shellcheck disable=SC2086
      run $W/$mode/$what.log $env "$cur" $W/$mode/$what.png --interp $t "$prev" $extra \
        --presents 2 $SET $tgt || { ok=0; break; }
    done
    [ $ok = 1 ] || break
    grep -h 'present [0-9] of' $W/$mode/SCENE.log | sed 's/.*\(present [0-9] of [0-9]\).*restarts); /\1: /' \
      | sed "s/^/   [$mode] /" >> $R
  done
  [ $ok = 1 ] || continue
  if ! grep -q 'glow held' $W/held/SCENE.log; then
    echo "   WARNING: the default run says no \"glow held\": an old tool, or no glow to hold" >> $R
  fi
  echo "   -- cmp_dirs redraw vs held (both presents: SCENE, WORK2, PRESENT)" >> $R
  /usr/bin/python3 $CMP $W/redraw $W/held 2>&1 | sed 's/^/   /' >> $R
  echo "   -- crops (SCENE-p1, PRESENT-p1) in $W/crops" >> $R
  /usr/bin/python3 $CROPS $W/redraw $W/held $W/crops SCENE-p1 PRESENT-p1 2>&1 | sed 's/^/   /' >> $R
  echo "   -- region: SCENE-p1's differing pixels near the glow's mask" >> $R
  /usr/bin/python3 - "$W" <<'EOF' 2>&1 | sed 's/^/   /' >> $R
import sys
import numpy as np
from PIL import Image
w = sys.argv[1]
ld = lambda p: np.asarray(Image.open(p).convert("RGB")).astype(np.int32)
a, b = ld(w + "/redraw/SCENE-p1.png"), ld(w + "/held/SCENE-p1.png")
diff = np.abs(a - b).max(axis=2) > 0
mask = np.zeros(diff.shape, bool)
for mode in ("redraw", "held"):
    m = ld(w + "/%s/WORK2-p1.png" % mode).max(axis=2)
    fill = np.bincount(m.ravel()).argmax()
    mask |= m != fill
n = int(diff.sum())
print("mask %d of %d texels (%.2f%%); %d texels differ" % (mask.sum(), mask.size,
                                                         100.0 * mask.sum() / mask.size, n))
if n:
    ys, xs = np.nonzero(mask)
    for reach in (32, 64, 128):
        # the mask grown by reach texels (a square, through a summed-area table)
        s = np.zeros((mask.shape[0] + 1, mask.shape[1] + 1), np.int64)
        s[1:, 1:] = mask.cumsum(0).cumsum(1)
        H, W_ = mask.shape
        y0 = np.clip(np.arange(H) - reach, 0, H)
        y1 = np.clip(np.arange(H) + reach + 1, 0, H)
        x0 = np.clip(np.arange(W_) - reach, 0, W_)
        x1 = np.clip(np.arange(W_) + reach + 1, 0, W_)
        near = (s[y1][:, x1] - s[y0][:, x1] - s[y1][:, x0] + s[y0][:, x0]) > 0
        inside = int((diff & near).sum())
        print("within %3d texels of the mask: %d of %d (%.2f%%)" % (reach, inside, n,
                                                                   100.0 * inside / n))
EOF
done <<< "$CASES"
echo "== timing (lavapipe ALU proxy): --time 9 --interp 1.0 PREV, $SET, present 1280x960" >> $R
while IFS='|' read -r name cur prev t extra; do
  case $name in pan-*) ;; *) continue ;; esac
  [ -f "$cur" ] && [ -f "$prev" ] || continue
  for rep in 1 2 3; do
    for mode in redraw held; do
      env=ICO_RD_GLOW_REDRAW=0
      [ $mode = redraw ] && env=ICO_RD_GLOW_REDRAW=1
      L=$O/$name/time-$mode-$rep.log
      # shellcheck disable=SC2086
      run $L $env "$cur" $O/$name/time-$mode.png --interp 1.0 "$prev" --time 9 $SET \
        --present 1280x960 || continue
      grep -h 'time: [0-9]* replays\|glow held in' $L | sed 's/^[^:]*: //' | cut -c1-160 \
        | sed "s/^/   $name [$mode $rep] /" >> $R
    done
  done
done <<< "$CASES"
echo "done $(date -u +%FT%TZ)" >> $R
