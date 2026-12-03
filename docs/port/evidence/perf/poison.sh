#!/usr/bin/env bash
# $SCRATCH/v096/poison.sh: the uninitialised-read probe of package VUFULL
# (issues 163 and 164), for the ORCHESTRATOR to run (it builds rd_replay_tool).
#
# What it does, each step a function, everything logged to
# $SCRATCH/v096/poison.log (results under $SCRATCH/v096/vufull/run/):
#   preflight     no ninja running, the dumps and tools there
#   build_tool    cmake --build build-host/linux-x64 --target rd_replay_tool
#                 (under flock $SCRATCH/build.lock)
#   replay_all base   every case below with the build's own shaders (the
#                 baseline is replayed here, not taken from the evidence PNGs,
#                 so both sides come from one binary; the evidence PNGs are
#                 compared as well, for information)
#   save_spv      build-host/linux-x64/shaders/*.spv copied aside
#   poison_spv    tools/spirv_poison.py --check over every vu_*.spv in place
#                 (or the --only module), each poisoned module read by
#                 spirv-cross as a structural check
#   build_tool    again: only the embed step and the link run (the .spv are
#                 newer than shaders_gen.c, the HLSL older than the .spv);
#                 verify_poisoned checks DXC did not write them back
#   validate      the 163 and 164 cases once under the Khronos validation
#                 layer (core checks only, never GPU-AV in the container):
#                 every shader module goes through its SPIR-V validator at
#                 creation, the spirv-val the container lacks
#   replay_all poison  every case with the poisoned set
#   compare       per case: differing pixels, their box, a diff PNG
#   restore_spv   the originals copied back with a fresh mtime (so the embed
#                 runs again), build_tool, and cmp against the saved copies
#                 (also run by the EXIT trap after a failure while poisoned)
#
# Usage: $SCRATCH/v096/poison.sh [--only vu_X_vs] [--skip-var N]...
#        [--only-var N]... [--cases a,b,...] [--no-validate] [--all-modules]
#   --only M       poison module M alone (bisection: by module, then by
#                  candidate with --only-var / --skip-var, the indices
#                  `tools/spirv_poison.py --list M.spv -` prints)
#   --all-modules  poison every module of the set, not only vu_*.spv (the 2D
#                  pixel shaders hold the set's only Function variables:
#                  sprite_*_ps, font_sheet_ps, yuv_ps)
#   --cases        a subset of: c163_enh c163_turnip c163_interp c164_plain
#                  c164_tiler corpus_plain300 corpus_146_interp corpus_v2011
#
# Expected (VUFULL-1.md): tools/spirv_poison.py --list finds no candidate in
# any VU vertex module (no Function or Private variable, no OpUndef; the
# spirv_check envelope gate already bans OpUndef), so the vertex shaders are
# byte-identical after poisoning.  The only candidates are the twelve VU pixel
# modules' one OpUndef each (a float4 whose w lane an OpVectorShuffle takes
# and the next OpCompositeInsert overwrites), so every case should compare
# identical; a difference would prove the analysis wrong.
# Kept in the repository as the record docs/port cites. Machine paths are parameters:
# ICO_PC_ROOT, an ico-pc checkout with its builds under build-host/ (default: .); SCRATCH,
# the folder that held this run's inputs and outputs (frame dumps, logs, helper scripts,
# the replay lock), which is not in the repository; ICO_DUMPS where frame dumps are named.
: "${SCRATCH:?set SCRATCH to the folder holding the inputs named below}"
set -u -o pipefail

ROOT=${ICO_PC_ROOT:-.}
BUILD=$ROOT/build-host/linux-x64
SHADERS=$BUILD/shaders
TOOL=$BUILD/port/render/rd_replay_tool
TMP=$SCRATCH
LOG=$TMP/v096/poison.log
RUN=$TMP/v096/vufull/run
ORIG=$RUN/orig_spv
POISONED_COPY=$RUN/poisoned_spv
EV=$TMP/v096/evidence
# the probe tool: main's once VUFULL is merged, else the package's worktree
POISON_PY=${POISON_PY:-$ROOT/tools/spirv_poison.py}
[ -f "$POISON_PY" ] || POISON_PY=$ICO_PC_ROOT/../ico-pc-wt/VUFULL/tools/spirv_poison.py
SPIRV_CROSS=$ROOT/tools/toolchain/deps/spirv-cross/bin/spirv-cross
LAYER_DIR=$ROOT/tools/toolchain/deps/vulkan-validation
LVP=/usr/share/vulkan/icd.d/lvp_icd.json
PY=$ROOT/.venv/bin/python3

ONLY=""
VAR_ARGS=()
CASES="c163_enh c163_turnip c163_interp c164_plain c164_tiler corpus_plain300 corpus_146_interp corpus_v2011"
VALIDATE=1
ALL_MODULES=0
POISONED=0

D163=$EV/163/frame/frame-20261030-153517-v10250.rddump
D163P=$EV/163/frame/frame-20261030-153517-v10250-prev.rddump
D164=$EV/164/frame/frame-20261030-091938-v5836.rddump
DC300=$TMP/corpus/dumps/plain/rd-00300.rddump
DC146=$TMP/v091/evidence/146/frame-20261025-221358-v2567/frame-20261025-221358-v2567.rddump
DC146P=$TMP/v091/evidence/146/frame-20261025-221358-v2567/frame-20261025-221358-v2567-prev.rddump
DCV2011=$ICO_DUMPS/frame-20261007-210236-v2011.rddump

log() { printf '%s %s\n' "$(date -u +%H:%M:%S)" "$*" | tee -a "$LOG"; }
die() { log "FAILED: $*"; exit 1; }

parse_args() {
    while [ $# -gt 0 ]; do
        case "$1" in
        --only) ONLY="$2"; shift 2 ;;
        --skip-var) VAR_ARGS+=(--skip-var "$2"); shift 2 ;;
        --only-var) VAR_ARGS+=(--only-var "$2"); shift 2 ;;
        --cases) CASES="${2//,/ }"; shift 2 ;;
        --no-validate) VALIDATE=0; shift ;;
        --all-modules) ALL_MODULES=1; shift ;;
        *) die "unknown argument $1" ;;
        esac
    done
    if [ ${#VAR_ARGS[@]} -gt 0 ] && [ -z "$ONLY" ]; then
        die "--skip-var / --only-var need --only (candidate indices are per module)"
    fi
}

preflight() {
    log "=== poison.sh $* (only=${ONLY:-vu_*.spv}, all modules $ALL_MODULES, cases: $CASES)"
    if pgrep -x ninja >/dev/null; then
        die "a build is running (pgrep -x ninja); run again when it is done"
    fi
    for f in "$D163" "$D163P" "$D164" "$DC300" "$DC146" "$DC146P" "$DCV2011" "$POISON_PY" \
             "$SPIRV_CROSS" "$LAYER_DIR/VkLayer_khronos_validation.json"; do
        [ -e "$f" ] || die "missing $f"
    done
    mkdir -p "$RUN/base" "$RUN/poison" "$RUN/diff" "$RUN/validate"
}

build_tool() {
    log "build: rd_replay_tool ($1)"
    if ! flock "$TMP/build.lock" cmake --build "$BUILD" --target rd_replay_tool >>"$LOG" 2>&1; then
        die "build of rd_replay_tool ($1)"
    fi
    log "build: done ($1)"
}

# one replay: case name, output png, then extra environment as NAME=VALUE
# words before a lone --, then the dump and the tool's options
replay_case() {
    local name=$1 out=$2
    shift 2
    local envs=()
    while [ $# -gt 0 ] && [ "$1" != "--" ]; do envs+=("$1"); shift; done
    shift
    if pgrep -x ninja >/dev/null; then
        die "a build started beside the replays"
    fi
    log "replay $name -> $out"
    # rd_replay_tool <dump> <out.png> [options]
    local dump=$1
    shift
    if ! env VK_ICD_FILENAMES=$LVP "${envs[@]}" flock "$TMP/replay.lock" timeout 600 \
            "$TOOL" "$dump" "$out" "$@" >>"$LOG" 2>&1; then
        log "replay $name: the tool failed (see above)"
        return 1
    fi
}

TURNIP_ENV=(ICO_RD_FOG_PATH=local ICO_RD_DATE_PATH=stencil ICO_RD_BLUR_FOLD=1 ICO_RD_VU_PREPASS=0)
TILER_ENV=(ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_VK_FAKE_NO_DUAL=1 ICO_RD_BLUR_FOLD=0
           ICO_RD_VU_PREPASS=0 ICO_VK_FAKE_NO_DYNAMIC=1)
ENH3X=(--enhanced --resolution 3x --full-height --full-pixel --filter 2 --motion-blur original)

run_case() {
    local name=$1 dir=$2
    local out=$RUN/$dir/$name.png
    case "$name" in
    c163_enh) replay_case "$name" "$out" -- "$D163" "${ENH3X[@]}" ;;
    c163_turnip) replay_case "$name" "$out" "${TURNIP_ENV[@]}" -- "$D163" "${ENH3X[@]}" ;;
    c163_interp) replay_case "$name" "$out" "${TURNIP_ENV[@]}" -- "$D163" "${ENH3X[@]}" \
                     --interp 0.5 "$D163P" ;;
    c164_plain) replay_case "$name" "$out" -- "$D164" --aspect 21:9 --resolution 1x ;;
    c164_tiler) replay_case "$name" "$out" "${TILER_ENV[@]}" -- "$D164" --aspect 21:9 \
                    --resolution 1x ;;
    corpus_plain300) replay_case "$name" "$out" -- "$DC300" --enhanced --aspect 16:9 \
                         --resolution 2x ;;
    corpus_146_interp) replay_case "$name" "$out" "${TURNIP_ENV[@]}" -- "$DC146" --enhanced \
                           --aspect 16:9 --resolution 2x --interp 0.5 "$DC146P" ;;
    corpus_v2011) replay_case "$name" "$out" -- "$DCV2011" --enhanced --aspect 16:9 \
                      --resolution 2x ;;
    *) die "unknown case $name" ;;
    esac
}

replay_all() {
    local dir=$1 failed=0
    for c in $CASES; do
        run_case "$c" "$dir" || failed=1
    done
    [ $failed -eq 0 ] || log "replay_all $dir: at least one case failed"
}

save_spv() {
    rm -rf "${ORIG:?}"
    mkdir -p "$ORIG"
    cp -p "$SHADERS"/*.spv "$ORIG"/ || die "save_spv"
    log "save_spv: $(ls "$ORIG" | wc -l) modules saved to $ORIG"
}

poison_spv() {
    local mods
    if [ -n "$ONLY" ]; then
        mods="$SHADERS/${ONLY%.spv}.spv"
        [ -f "$mods" ] || die "no module $mods"
    elif [ $ALL_MODULES -eq 1 ]; then
        mods=$(ls "$SHADERS"/*.spv)
    else
        mods=$(ls "$SHADERS"/vu_*.spv)
    fi
    POISONED=1
    rm -rf "${POISONED_COPY:?}"
    mkdir -p "$POISONED_COPY"
    local changed=0
    for m in $mods; do
        local b
        b=$(basename "$m")
        "$PY" -I "$POISON_PY" --check ${VAR_ARGS[@]+"${VAR_ARGS[@]}"} "$ORIG/$b" "$RUN/$b.tmp" >>"$LOG" 2>&1 ||
            die "spirv_poison.py on $b"
        "$SPIRV_CROSS" "$RUN/$b.tmp" >/dev/null 2>>"$LOG" || die "spirv-cross cannot read the poisoned $b"
        if ! cmp -s "$RUN/$b.tmp" "$ORIG/$b"; then
            changed=$((changed + 1))
        fi
        cp "$RUN/$b.tmp" "$m" && touch "$m"
        cp "$RUN/$b.tmp" "$POISONED_COPY/$b"
        rm -f "$RUN/$b.tmp"
    done
    log "poison_spv: $(echo "$mods" | wc -w) modules rewritten, $changed of them changed"
}

verify_poisoned() {
    local bad=0
    for p in "$POISONED_COPY"/*.spv; do
        cmp -s "$p" "$SHADERS/$(basename "$p")" || { log "verify: $(basename "$p") was rebuilt"; bad=1; }
    done
    [ $bad -eq 0 ] || die "DXC wrote modules back over the poisoned ones (HLSL newer than the .spv?)"
    [ "$BUILD/shaders/shaders_gen.c" -nt "$ORIG/vu_skin_vs.spv" ] ||
        log "verify: shaders_gen.c not newer than the saved modules (embed may not have run)"
    log "verify: the poisoned modules are the ones in the build"
}

restore_spv() {
    [ $POISONED -eq 1 ] || return 0
    log "restore_spv: copying the saved modules back"
    for o in "$ORIG"/*.spv; do
        cp "$o" "$SHADERS/$(basename "$o")" && touch "$SHADERS/$(basename "$o")"
    done
    POISONED=0
    build_tool restored
    local bad=0
    for o in "$ORIG"/*.spv; do
        cmp -s "$o" "$SHADERS/$(basename "$o")" || { log "restore: $(basename "$o") differs"; bad=1; }
    done
    [ $bad -eq 0 ] && log "restore_spv: every module is the saved one; rd_replay_tool rebuilt"
}

on_exit() {
    local rc=$?
    if [ $POISONED -eq 1 ]; then
        log "exit while poisoned (status $rc): restoring"
        restore_spv
    fi
}

validate() {
    [ $VALIDATE -eq 1 ] || return 0
    local before
    before=$(wc -l <"$LOG")
    local envs=(VK_LAYER_PATH=$LAYER_DIR ICO_VK_VALIDATION=1)
    replay_case validate_c163_turnip "$RUN/validate/c163_turnip.png" "${envs[@]}" \
        "${TURNIP_ENV[@]}" -- "$D163" "${ENH3X[@]}" || true
    replay_case validate_c164_tiler "$RUN/validate/c164_tiler.png" "${envs[@]}" \
        "${TILER_ENV[@]}" -- "$D164" --aspect 21:9 --resolution 1x || true
    local n
    n=$(tail -n +"$((before + 1))" "$LOG" | grep -c "VUID\|Validation Error")
    log "validate: $n validation messages in the two replays under the layer (0 expected;"
    log "  check the log above for a line saying the layer is not installed)"
}

compare() {
    "$PY" -I - "$RUN" "$EV" $CASES <<'EOF' 2>&1 | tee -a "$LOG"
import os, sys
from PIL import Image, ImageChops
run, ev, cases = sys.argv[1], sys.argv[2], sys.argv[3:]
evidence = {"c163_turnip": os.path.join(ev, "163/replay/163_enh_turnip.png"),
            "c164_plain": os.path.join(ev, "164/replay/164_plain.png")}
def diff(a, b, out=None):
    A = Image.open(a).convert("RGBA")
    B = Image.open(b).convert("RGBA")
    if A.size != B.size:
        return "sizes differ %s vs %s" % (A.size, B.size)
    d = ImageChops.difference(A, B)
    box = d.getbbox()
    if box is None:
        return "identical"
    n = sum(1 for p in d.getdata() if p != (0, 0, 0, 0))
    if out:
        m = d.convert("L").point(lambda v: 255 if v else 0)
        m.save(out)
    return "DIFFERENT: %d pixels in box %s" % (n, box)
for c in cases:
    base = os.path.join(run, "base", c + ".png")
    poi = os.path.join(run, "poison", c + ".png")
    if not (os.path.exists(base) and os.path.exists(poi)):
        print("compare %s: missing %s" % (c, base if not os.path.exists(base) else poi))
        continue
    print("compare %s: base vs poisoned: %s" % (c, diff(base, poi, os.path.join(run, "diff", c + ".png"))))
    if c in evidence and os.path.exists(evidence[c]):
        print("compare %s: base vs evidence %s: %s" % (c, os.path.basename(evidence[c]),
                                                       diff(base, evidence[c])))
EOF
}

main() {
    parse_args "$@"
    preflight "$@"
    trap on_exit EXIT
    build_tool baseline
    replay_all base
    save_spv
    poison_spv
    build_tool poisoned
    verify_poisoned
    validate
    replay_all poison
    restore_spv
    compare
    log "=== poison.sh done; results in $RUN, this log $LOG"
}

main "$@"
