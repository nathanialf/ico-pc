#!/usr/bin/env bash
# v0.9.8 BINDCACHE: the CPU the bind cache saves, measured (orchestrator only, after a build; the
# package agent cannot run replays).  docs/port/RHI.md "The bind cache".
#
# For each dump, setting, backend and device profile: rd_replay_tool --time 5 --stats with the
# build before the bind cache (BEFORE) and the build with it (AFTER).  The measurement is the
# "walk" column of the time line (the replay's command recording, where every rhi_cmd_* call is
# made); "bind" and "total" are reported beside it, and the binds recorded and skipped.  The two
# builds' pictures are compared byte for byte (cmp of the PNG the tool writes): the cache must
# change no pixel.  Lavapipe and llvmpipe walk times are for comparing the two builds on this
# host, not a phone's (the phone's 10 s line "per replay ... binds (repeats skipped: ...)" is).
#
# The dumps (this part's evidence; each zip's own rddump is replayed):
#   126b/v15344.zip   issue 126, the Direct3D 11 player (945 draws, 743 pipeline binds a window)
#   179/v22763.zip    issue 179, the Mali-G52 (pipeline binds about equal to draws)
#   174b/v32660.zip   issue 174's frame dump
# The settings:
#   orig      the defaults (Original 1x)
#   phone2x   --enhanced --resolution 2x --aspect 16:9 --present 2364x1080
# The backends: vulkan (lavapipe), opengl (llvmpipe).  The profiles (Vulkan only):
#   lvp       lavapipe as it is (dynamic depth and blend on)
#   nodyn     ICO_VK_FAKE_NO_DYNAMIC=1: no dynamic state, every blend and depth its own pipeline
#             (the PowerVR phone's and the Mali's case: pipeline binds about equal to draws)
#
# usage: BEFORE=<rd_replay_tool without the cache> AFTER=<rd_replay_tool with it> bindcache.sh
#        bindcache.sh --smoke    (the first dump, orig, vulkan, lvp)
#   BEFORE defaults to build-host/linux-x64-main/port/render/rd_replay_tool (check that build is
#   main without wt/BINDCACHE), AFTER to build-host/linux-x64/port/render/rd_replay_tool.
# Output: $SCRATCH/v098/evidence/perf/bindcache/<dump>-<setting>-<backend>-<profile>-
#         <before|after>.log and .png, and $SCRATCH/v098/evidence/perf/bindcache.md.
# Each tool run takes $SCRATCH/replay.lock (do not wrap the script in flock).
# NOTE (orchestrator, 2026-11-02): build-host/linux-x64-main dates from Oct 8 (not pre-BINDCACHE main): the
# BEFORE columns are empty unless BEFORE names a build of main before 97e68c766; the phone2x rows use
# --aspect 16:9 because the three dumps were drawn at 16:9 (the tool refuses 2.189 for them). The
# phone's own 10 s line is the measurement that counts.
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u
cd "${ICO_PC_ROOT:-.}"
EV=$SCRATCH/v098/evidence
OUT=$EV/perf/bindcache
mkdir -p "$OUT"
BEFORE=${BEFORE:-build-host/linux-x64-main/port/render/rd_replay_tool}
AFTER=${AFTER:-build-host/linux-x64/port/render/rd_replay_tool}
export VK_ICD_FILENAMES=${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}
for t in "$BEFORE" "$AFTER"; do
  [ -x "$t" ] || { echo "no $t: build it first"; exit 1; }
done

DUMPS="$EV/126b/v15344.zip
$EV/179/v22763.zip
$EV/174b/v32660.zip"
SETTINGS="orig phone2x"
args_orig=""
args_phone2x="--enhanced --resolution 2x --aspect 16:9 --present 2364x1080"
BACKENDS="vulkan opengl"
PROFILES_vulkan="lvp nodyn"
PROFILES_opengl="gl"
env_lvp=""
env_nodyn="ICO_VK_FAKE_NO_DYNAMIC=1"
env_gl="LIBGL_ALWAYS_SOFTWARE=1 SDL_VIDEO_DRIVER=offscreen"

if [ "${1:-}" = "--smoke" ]; then
  DUMPS=$(echo "$DUMPS" | head -1); SETTINGS=orig; BACKENDS=vulkan; PROFILES_vulkan=lvp
fi

name() { basename "$1" | sed 's/\.zip$//; s/\.rddump$//'; }

n=0; bad=0; differ=0
for d in $DUMPS; do
  [ -f "$d" ] || { echo "skip $d: not here"; continue; }
  b=$(name "$d")
  for s in $SETTINGS; do
    eval "args=\$args_$s"
    for be in $BACKENDS; do
      eval "profiles=\$PROFILES_$be"
      for p in $profiles; do
        eval "penv=\$env_$p"
        for w in before after; do
          tool=$BEFORE; [ $w = after ] && tool=$AFTER
          L=$OUT/$b-$s-$be-$p-$w.log
          # shellcheck disable=SC2086
          flock $SCRATCH/replay.lock env ICO_RD_BLEND=fixed ICO_RD_FADES_FOLD=0 $penv \
            timeout 1200 "$tool" "$d" "${L%.log}.png" --backend "$be" --time 5 --stats $args \
            > "$L" 2>&1
          rc=$?
          n=$((n + 1))
          if [ $rc != 0 ]; then
            bad=$((bad + 1)); echo "exit $rc: $L"; tail -3 "$L"
          fi
        done
        A=$OUT/$b-$s-$be-$p-before.png; B=$OUT/$b-$s-$be-$p-after.png
        if [ -f "$A" ] && [ -f "$B" ] && ! cmp -s "$A" "$B"; then
          differ=$((differ + 1)); echo "PICTURES DIFFER: $A $B"
        fi
      done
    done
  done
done

python3 -I - "$OUT" "$EV/perf/bindcache.md" "$BEFORE" "$AFTER" <<'EOF'
import glob, os, re, sys
out, md, before, after = sys.argv[1:5]
timeRe = re.compile(r": time: (\d+) replays, CPU mean \(min\) ms: total ([\d.]+) \(([\d.]+)\), "
                    r".*walk ([\d.]+) \(([\d.]+)\), bind ([\d.]+) \(([\d.]+)\).*?([\d.]+) draws, "
                    r"([\d.]+) pipeline binds, ([\d.]+) bind group binds")
skipRe = re.compile(r": time: bind cache: ([\d.]+) pipeline, ([\d.]+) bind group and ([\d.]+) state")
rows = {}
for log in sorted(glob.glob(os.path.join(out, "*.log"))):
    key, w = os.path.basename(log)[:-4].rsplit("-", 1)
    t = s = None
    for line in open(log, errors="replace"):
        m = timeRe.search(line)
        if m:
            t = m
        m = skipRe.search(line)
        if m:
            s = m
    rows.setdefault(key, {})[w] = (t, s)
def f(m, i):
    return m.group(i) if m else "-"
lines = ["# BINDCACHE: rd_replay_tool --time 5, before and after", "",
         "before: `%s`, after: `%s` (ICO_RD_BLEND=fixed, ICO_RD_FADES_FOLD=0)" % (before, after), "",
         "| dump-setting-backend-profile | walk mean (min) ms before | after | bind mean ms before | "
         "after | total mean ms before | after | draws | pipeline binds before / after | bind group "
         "binds before / after | skipped after (pipeline, group, state) | pictures |",
         "| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |"]
for key in sorted(rows):
    tb, _ = rows[key].get("before", (None, None))
    ta, sa = rows[key].get("after", (None, None))
    pa = os.path.join(out, key + "-before.png")
    pb = os.path.join(out, key + "-after.png")
    same = "-"
    if os.path.exists(pa) and os.path.exists(pb):
        same = "equal" if open(pa, "rb").read() == open(pb, "rb").read() else "DIFFER"
    lines.append("| %s | %s (%s) | %s (%s) | %s | %s | %s | %s | %s | %s / %s | %s / %s | %s, %s, %s | %s |" % (
        key, f(tb, 4), f(tb, 5), f(ta, 4), f(ta, 5), f(tb, 6), f(ta, 6), f(tb, 2), f(ta, 2),
        f(ta, 8), f(tb, 9), f(ta, 9), f(tb, 10), f(ta, 10), f(sa, 1), f(sa, 2), f(sa, 3), same))
open(md, "w").write("\n".join(lines) + "\n")
print("\n".join(lines))
EOF
echo "bindcache.sh: $n runs, $bad failed, $differ picture pairs differ"
[ $bad = 0 ] && [ $differ = 0 ]
