#!/usr/bin/env bash
# =============================================================================
# ci_d3d11_warp.sh
#
# The renderer's tests on Direct3D 11 through WARP (Microsoft's software
# adapter), for CI's `windows` job (.github/workflows/ci.yml; issue 126:
# the Direct3D 11 backend is exercised on no other CI device).
#
#   tools/ci_d3d11_warp.sh stage <win-x64 build dir> <out dir>
#       (Linux, the `linux` job) copies the test programs below and the DLL
#       they load (SDL3.dll: every other import is a system DLL) into one
#       flat folder, which the job uploads as an artifact.
#
#   tools/ci_d3d11_warp.sh run <dir with the programs> [<log dir>]
#       (Windows, Git Bash, the `windows` job) runs each test on Direct3D 11
#       with ICO_RHI_BACKEND=d3d11 (port/rhi/rhi_backend.c takes the default
#       backend from it) and ICO_D3D11_ADAPTER=warp (d3d11_device.c), each
#       log to <log dir>/<test>.log; a failed test prints its device line,
#       its debug-layer lines and the end of its log.  Exit 0 when every test
#       passed, 1 otherwise; a test's own 77 ("no usable device") counts as a
#       failure here, since WARP is always there; so does a "SKIP:" line in
#       a test's log (the two self-test scripts exit 0 after printing it),
#       and so does any debug-layer error or corruption line in a test's log
#       (the runtime drops the call it names, so a program can pass its own
#       checks while drawing less than it should).
#
# ICO_D3D11_DEBUG=1 asks for the debug layer; the device line says whether
# it was there ("debug layer on" / "asked for, not installed"), and its
# absence fails nothing.  The tests carry their own expectations (their
# OpenGL twins, port/render/CMakeLists.txt, prove them backend-neutral):
# a pass means Direct3D 11 draws what Vulkan and OpenGL draw.
# docs/port/TESTING.md ("The render suite on Direct3D 11 (WARP)") lists
# what runs and what does not.
# =============================================================================
set -u

# the programs (paths in the win-x64 build folder)
PROGRAMS=(
    port/rhi/rhi_d3d11_shader_plan_test.exe
    port/rhi/rhi_d3d11_test.exe
    port/render/rd_blend_selftest_test.exe
    port/render/rd_vuprepass_selftest_test.exe
    port/render/rd_fog_selftest_test.exe
    port/render/rd_pixel_test.exe
    port/render/rd_replay_tool.exe
    port/render/rd_present_test.exe
    port/render/rd_msaa_test.exe
    port/render/rd_crt_test.exe
    port/render/rd_mirror_test.exe
    port/render/rd_tex_phases_test.exe
    port/render/rd_upload_count_test.exe
    port/fmv/rd_video_test.exe
    port/platform/fiber_test.exe
)

stage() {
    local build="$1" out="$2"
    rm -rf "$out"
    mkdir -p "$out"
    for p in "${PROGRAMS[@]}"; do
        if [ ! -f "$build/$p" ]; then
            echo "ci_d3d11_warp: $build/$p was not built" >&2
            return 1
        fi
        cp "$build/$p" "$out/"
    done
    cp "$build/SDL3.dll" "$out/"
    ls -l "$out"
}

# --------------------------------------------------------------------- run
DIR=""
LOGS=""
SRC=""
WORK=""
declare -a NAMES=()
declare -a RESULTS=()
FAILED=0
# coreutils' timeout (Git Bash's /usr/bin), not Windows' own timeout.exe,
# which a PATH with System32 first would find
TIMEOUT=/usr/bin/timeout
[ -x "$TIMEOUT" ] || TIMEOUT=timeout

winpath() {
    if command -v cygpath > /dev/null 2>&1; then
        cygpath -m "$1"
    else
        printf '%s\n' "$1"
    fi
}

# the lines a failed test's reader needs first
report_failure() {
    local name="$1" log="$2"
    echo "::group::$name: device line, debug layer, log end"
    echo "-- device line:"
    grep -a -m1 "(D3D11, feature level" "$log" || echo "(no device line: rhi_init did not finish)"
    echo "-- debug layer messages (first 40):"
    grep -a -E "rhi_d3d11 debug (error|corruption|warning)" "$log" | head -n 40 || true
    echo "-- self-test lines:"
    grep -a -E "(blend|fog): (self-test|depth path|fixed-function|WARNING)|self-test failed on Direct3D 11|VU pre-pass: |texture-to-buffer cop" "$log" | head -n 20 || true
    echo "-- the log's last 150 lines:"
    tail -n 150 "$log"
    echo "::endgroup::"
}

# run_test <name> <command...>: the command's output to <name>.log, its exit
# status noted.  The two streams are taken apart and joined after the run
# (the errors' lines, then the output's): written into one file they
# collided (v0.12.1: a block of rd_replay_tool's --stats output ended in
# the middle of a line and the next 15 bytes of a backend line were gone,
# so a log_has check missed a line that had been printed); every check
# here is a search of the log, none reads the order of the two streams
run_test() {
    local name="$1"
    shift
    local log="$LOGS/$name.log"
    local t0 t1 rc
    t0=$(date +%s)
    echo "== $name: $*"
    (cd "$WORK" && "$TIMEOUT" 2400 "$@") > "$log.out" 2> "$log"
    rc=$?
    cat "$log.out" >> "$log"
    rm -f "$log.out"
    t1=$(date +%s)
    local verdict="passed"
    if [ "$rc" -eq 77 ]; then
        verdict="FAILED (77: no usable device)"
    elif [ "$rc" -eq 124 ]; then
        verdict="FAILED (timed out after 2400 s)"
    elif [ "$rc" -ne 0 ]; then
        verdict="FAILED (exit $rc)"
    elif grep -a -q "SKIP:" "$log"; then
        # the self-test scripts turn a program's 77 into cmake's exit 0 and
        # print "SKIP: ..."; here a skip is a failure too
        verdict="FAILED (skipped: no usable device)"
    fi
    local errs
    errs=$(grep -a -c -E "rhi_d3d11 debug (error|corruption)" "$log" || true)
    if [ "$verdict" = "passed" ] && [ "${errs:-0}" -gt 0 ]; then
        verdict="FAILED (debug-layer errors)"
    fi
    echo "   $verdict in $((t1 - t0)) s; debug-layer errors: ${errs:-0}"
    NAMES+=("$name")
    RESULTS+=("$verdict; $((t1 - t0)) s; debug-layer errors ${errs:-0}")
    if [ "$verdict" != "passed" ]; then
        FAILED=1
        report_failure "$name" "$log"
    fi
}

# log_has <name> <log> <pattern> <absent text or "">: a check on a test's
# log, noted as a row of its own: the extended regex present, the fixed
# text (when given) absent
log_has() {
    local name="$1" log="$2" want="$3" absent="$4"
    local verdict="passed"
    if [ ! -f "$log" ]; then
        verdict="FAILED (no log $log)"
    elif ! grep -a -q -E "$want" "$log"; then
        verdict="FAILED (no line matching: $want)"
    elif [ -n "$absent" ] && grep -a -q -F "$absent" "$log"; then
        verdict="FAILED (a line says: $absent)"
    fi
    echo "== $name: $verdict"
    NAMES+=("$name")
    RESULTS+=("$verdict")
    if [ "$verdict" != "passed" ]; then
        FAILED=1
        grep -a -E "VU merge|VU fuse|VU pre-pass|texture-to-buffer cop|rd_vumerge_ab|rd_vufuse_ab|rd_vustage_ab" "$log" 2> /dev/null | head -n 20 || true
    fi
}

run() {
    DIR="$(cd "$1" && pwd)"
    LOGS="${2:-$DIR/logs}"
    mkdir -p "$LOGS"
    LOGS="$(cd "$LOGS" && pwd)"
    SRC="$(cd "$(dirname "$0")/.." && pwd)"
    WORK="$DIR/work"
    mkdir -p "$WORK"
    export ICO_RHI_BACKEND="${ICO_RHI_BACKEND:-d3d11}"
    export ICO_D3D11_ADAPTER="${ICO_D3D11_ADAPTER:-warp}"
    echo "ci_d3d11_warp: ICO_RHI_BACKEND=$ICO_RHI_BACKEND ICO_D3D11_ADAPTER=$ICO_D3D11_ADAPTER" \
        "ICO_D3D11_DEBUG=${ICO_D3D11_DEBUG:-} in $DIR, logs in $LOGS"

    local W
    W="$(winpath "$DIR")"
    local CMAKE_BIN
    CMAKE_BIN="$(command -v cmake || true)"

    # the CPU-only half of the shader route (no device), as on Linux
    run_test rhi_d3d11_shader_plan "$DIR/rhi_d3d11_shader_plan_test.exe"
    # the RHI's exact-texel cells on WARP, the hardware adapter (none on the
    # runner: skipped), the swapchain on a hidden window, Vulkan (none:
    # skipped); --console: no message box, the log to stdout
    run_test rhi_d3d11 "$DIR/rhi_d3d11_test.exe" --console
    # the bind cache cell on both WARP runs (rhi_test_common.c bindCacheCell,
    # docs/port/RHI.md "The bind cache"): every repeated bind skipped and
    # counted, the pictures equal, the texture group bound again after a
    # pass's start (Direct3D 11 unbinds shader resources there) drawn
    log_has rhi_d3d11_bind_cache "$LOGS/rhi_d3d11.log" \
        "rhi_d3d11_test \(WARP\): bind cache cell passed" ""
    log_has rhi_d3d11_bind_cache_mapped "$LOGS/rhi_d3d11.log" \
        "rhi_d3d11_test \(WARP, mapped constants\): bind cache cell passed" ""
    # the blend's and the fog's self-tests, through the same cmake scripts
    # as ctest's rd_blend_selftest and rd_fog_selftest (without the Vulkan
    # profile line rd_blend_selftest also matches)
    if [ -n "$CMAKE_BIN" ]; then
        run_test rd_blend_selftest "$CMAKE_BIN" "-DTOOL=$W/rd_blend_selftest_test.exe" -DMODE=fixed \
            "-DNAME=fixed-function" \
            '-DRESULTS=fixed-function ok [0-2], exact modes not asked for: \[dev\] blend = attachment\|storage tries one' \
            '-DEXTRA=rd: blend: fixed-function \(the default. \[dev\] blend = attachment\|storage opts into an exact mode\)' \
            -P "$(winpath "$SRC/port/render/test/rd_blend_selftest.cmake")"
        run_test rd_fog_selftest "$CMAKE_BIN" "-DTOOL=$W/rd_fog_selftest_test.exe" -DFOG_PATH=inplace \
            "-DRESULTS=inplace ok [0-2], copy not tried, buffer not tried" \
            -P "$(winpath "$SRC/port/render/test/rd_fog_selftest.cmake")"
        # the VU vertex pre-pass's self-test (issue 126, v0.10.0: on on
        # Direct3D 11, its record copied by the backend's compute shader,
        # d3d11_cmd.c), through ctest's script (port/render/CMakeLists.txt
        # rd_vuprepass_selftest*): on and byte for byte in the pre-pass's
        # batches (vu_X_batch_pre_vs, FXC's first compile of them) and one
        # an entry (vu_X_pre_vs), and off when its first command's records
        # are drawn a texel off (the failure path a player's driver takes)
        local vst_on='on \(self-test: prelit, lit, skin(, the tick cameras)?(, the record at [0-9]+ rows \(play.s size\))? and particles byte for byte over 4 replays in both frame slots, [0-9]+ vertices and 4 sprites in [0-9]+ pre-pass draws \(2 passes, [0-9]+ triangle slots\), [0-9]+ of [0-9]+ pixels drawn\) on SCENE [0-9]+x[0-9]+ at [0-9]+x[0-9]+ texels in [0-9.]+ ms'
        local vst_off='off \(self-test: the pictures differ: in replay [1-4] of 4 \(frame slot [01]\), [0-9]+ of [0-9]+ bytes, the first at texel [0-9]+,[0-9]+: [0-9,]+ want [0-9,]+\) on SCENE'
        local vst_script
        vst_script="$(winpath "$SRC/port/render/test/rd_vuprepass_selftest.cmake")"
        run_test rd_vuprepass_selftest "$CMAKE_BIN" "-DTOOL=$W/rd_vuprepass_selftest_test.exe" \
            -DMODE=on "-DLINE=$vst_on" -P "$vst_script"
        run_test rd_vuprepass_selftest_unbatched env ICO_RD_VU_PREPASS_BATCH=0 "$CMAKE_BIN" \
            "-DTOOL=$W/rd_vuprepass_selftest_test.exe" -DMODE=on "-DLINE=$vst_on" -P "$vst_script"
        run_test rd_vuprepass_selftest_sabotage env ICO_RD_VU_PREPASS_SABOTAGE=1 "$CMAKE_BIN" \
            "-DTOOL=$W/rd_vuprepass_selftest_test.exe" -DMODE=off "-DLINE=$vst_off" \
            "-DEXTRA=rd: VU pre-pass: ICO_RD_VU_PREPASS_SABOTAGE: " -P "$vst_script"
    else
        echo "ci_d3d11_warp: no cmake on PATH: the self-test scripts cannot run"
        NAMES+=("rd_blend_selftest" "rd_fog_selftest" "rd_vuprepass_selftest"
            "rd_vuprepass_selftest_unbatched" "rd_vuprepass_selftest_sabotage")
        RESULTS+=("FAILED (no cmake)" "FAILED (no cmake)" "FAILED (no cmake)" "FAILED (no cmake)"
            "FAILED (no cmake)")
        FAILED=1
    fi
    # a palette's round drawn from kept textures against every change
    # uploaded, SCENE byte for byte (ctest's rd_tex_phases)
    run_test rd_tex_phases "$DIR/rd_tex_phases_test.exe"
    # a texture that changes while no draw samples it, against every change
    # uploaded, SCENE byte for byte (ctest's rd_upload_count, its last part)
    run_test rd_upload_hidden "$DIR/rd_upload_count_test.exe" --hidden
    # rd_pixel writes the dump rd_replay_tool replays (ctest's fixture rd_dump)
    run_test rd_pixel "$DIR/rd_pixel_test.exe" "$(winpath "$WORK")"
    if [ -f "$WORK/rd_pixel_frame.rddump" ]; then
        run_test rd_replay_tool "$DIR/rd_replay_tool.exe" "$(winpath "$WORK/rd_pixel_frame.rddump")" \
            "$(winpath "$WORK/rd_replay_tool.png")" --present 640x480 --stats --backend d3d11
        # the draw merge is on here too (issue 126: v0.9.5 and before said
        # "off on Direct3D 11" and drew one GPU draw a VU draw)
        log_has rd_replay_tool_merge_on "$LOGS/rd_replay_tool.log" "rd: VU merge: on" \
            "VU merge: off on Direct3D 11"
        # and the VU vertex pre-pass (v0.10.0; v0.9.7 and before said "off on
        # Direct3D 11 (the backend holds the colour targets to 32 bytes ...")
        log_has rd_replay_tool_prepass_on "$LOGS/rd_replay_tool.log" "rd: VU pre-pass: on: " \
            "VU pre-pass: off on Direct3D 11"
        # the bind cache's counts on a real frame (v0.10.0): the --stats line
        log_has rd_replay_tool_bind_cache "$LOGS/rd_replay_tool.log" \
            "stats: bind cache: [0-9]+ pipeline, [0-9]+ bind group and [0-9]+ state repeats skipped" ""
        # a frame of VU draws through the record: its copies by the
        # backend's compute shader, no VU draw the old way
        if [ -f "$WORK/rd_pixel_vu.rddump" ]; then
            run_test rd_replay_tool_vu "$DIR/rd_replay_tool.exe" \
                "$(winpath "$WORK/rd_pixel_vu.rddump")" "$(winpath "$WORK/rd_replay_tool_vu.png")" \
                --stats --backend d3d11
            log_has rd_replay_tool_vu_record "$LOGS/rd_replay_tool_vu.log" \
                "stats: VU pre-pass on: [12] passes, [1-9][0-9]* vertices in [0-9]+ draws; 0 mesh and grid draws the old way" \
                "rhi_cmd_copy_texture_to_buffer: "
            log_has rd_replay_tool_vu_compute_copy "$LOGS/rd_replay_tool_vu.log" \
                "rhi_d3d11: texture-to-buffer copies into storage buffers: a compute shader \(cs_5_0" \
                "the compute shader could not be made"
        fi
        # the draw merge and the fused scissor pair against one GPU draw a
        # VU draw and the kicks under their own pipelines, byte for byte, on
        # the frames rd_pixel leaves (port/render/CMakeLists.txt
        # rd_vumerge_ab_pixel and rd_vufuse_ab_pixel run the same on Vulkan):
        # rd_pixel_vu (64 code-32 draws of one state: the merge joins them),
        # rd_pixel_vu36 (a code-36 cut and kick pair) and rd_pixel_frame (no
        # VU draw). The 16:9 and phone settings skip for these 4:3 frames.
        if [ -n "$CMAKE_BIN" ]; then
            printf '%s\n' rd_pixel_vu.rddump rd_pixel_vu36.rddump rd_pixel_frame.rddump \
                > "$WORK/vu_pixel_dumps.txt"
            run_test rd_vumerge_ab "$CMAKE_BIN" "-DTOOL=$W/rd_replay_tool.exe" \
                "-DLIST=$(winpath "$WORK/vu_pixel_dumps.txt")" "-DOUT=$(winpath "$WORK/vumerge_ab")" \
                -P "$(winpath "$SRC/port/render/test/rd_vumerge_ab.cmake")"
            # some draws merged (the script's own gate is fewer GPU draws in all)
            log_has rd_vumerge_ab_joined "$LOGS/rd_vumerge_ab.log" \
                "\([1-9][0-9]* draws merged into [1-9]" ""
            # a merge build the driver refuses (faked) turns the merge off
            # from the next replay: the later replays draw one GPU draw a VU draw
            run_test rd_vumerge_fallback "$CMAKE_BIN" "-DTOOL=$W/rd_replay_tool.exe" \
                "-DDUMP=$(winpath "$WORK/rd_pixel_vu.rddump")" \
                "-DOUT=$(winpath "$WORK/vumerge_fallback")" \
                -P "$(winpath "$SRC/port/render/test/rd_vumerge_fallback.cmake")"
            run_test rd_vufuse_ab "$CMAKE_BIN" "-DTOOL=$W/rd_replay_tool.exe" \
                "-DLIST=$(winpath "$WORK/vu_pixel_dumps.txt")" "-DEXTRA=" \
                "-DOUT=$(winpath "$WORK/vufuse_ab")" \
                -P "$(winpath "$SRC/port/render/test/rd_vufuse_ab.cmake")"
            # the VU vertex pre-pass against the programs' own entries
            # (ICO_RD_VU_PREPASS=0), byte for byte, every VU draw through
            # the record (port/render/CMakeLists.txt rd_vustage_ab runs the
            # same on Vulkan), on the same frames
            run_test rd_vustage_ab "$CMAKE_BIN" "-DTOOL=$W/rd_replay_tool.exe" \
                "-DLIST=$(winpath "$WORK/vu_pixel_dumps.txt")" "-DOUT=$(winpath "$WORK/vustage_ab")" \
                -P "$(winpath "$SRC/port/render/test/rd_vustage_ab.cmake")"
            log_has rd_vustage_ab_compared "$LOGS/rd_vustage_ab.log" \
                "rd_vustage_ab: [1-9][0-9]* targets equal over 3 dumps at 2 settings" ""
            # the main shader's flat outputs at the provoking corner against
            # every corner computing them (ICO_RD_VU_FLAT0=0, the twins), byte
            # for byte, merged and one draw a command (port/render/
            # rd_vu_flat0.cmake rd_vu_flat0_ab_pixel runs the same on Vulkan)
            printf 'corpus %s\n' rd_pixel_vu.rddump rd_pixel_vu36.rddump rd_pixel_frame.rddump \
                > "$WORK/vu_flat0_dumps.txt"
            run_test rd_vu_flat0_ab "$CMAKE_BIN" "-DTOOL=$W/rd_replay_tool.exe" \
                "-DLIST=$(winpath "$WORK/vu_flat0_dumps.txt")" "-DOUT=$(winpath "$WORK/vu_flat0_ab")" \
                -DBACKEND=d3d11 -P "$(winpath "$SRC/port/render/test/rd_vu_flat0_ab.cmake")"
            log_has rd_vu_flat0_ab_compared "$LOGS/rd_vu_flat0_ab.log" \
                "rd_vu_flat0_ab \(d3d11\): [1-9][0-9]* targets compared" ""
        else
            echo "ci_d3d11_warp: no cmake on PATH: the merge, fuse and pre-pass A/Bs cannot run"
            NAMES+=("rd_vumerge_ab" "rd_vumerge_fallback" "rd_vufuse_ab" "rd_vustage_ab"
                "rd_vu_flat0_ab")
            RESULTS+=("FAILED (no cmake)" "FAILED (no cmake)" "FAILED (no cmake)"
                "FAILED (no cmake)" "FAILED (no cmake)")
            FAILED=1
        fi
    else
        echo "ci_d3d11_warp: rd_pixel left no rd_pixel_frame.rddump: rd_replay_tool not run"
        NAMES+=("rd_replay_tool")
        RESULTS+=("FAILED (no dump from rd_pixel)")
        FAILED=1
    fi
    run_test rd_present "$DIR/rd_present_test.exe" "$(winpath "$WORK")"
    run_test rd_msaa "$DIR/rd_msaa_test.exe"
    run_test rd_crt "$DIR/rd_crt_test.exe" "$(winpath "$WORK")"
    run_test rd_mirror "$DIR/rd_mirror_test.exe"
    # the movie's colour conversion (yuv.hlsl) against the CPU's, flat and
    # ramp among the cases: FXC read the conversion's hex constants as
    # unsigned and the movies were purple on Direct3D 11
    run_test rd_video "$DIR/rd_video_test.exe"
    # not the renderer: a stack overflow on a game thread's fiber reaches the
    # crash handler on Windows, where only a real Windows run shows it
    # (fiber.h ICO_FIBER_GUARD_BAND, issue 247); no device involved
    run_test fiber_guard "$DIR/fiber_test.exe" guard

    # the whole D3D11 shader set: FXC compiles every shader at run time and
    # warns in its own words; the backend logs each distinct warning text
    # once ("rhi_d3d11: shader compiler warnings"). Any FXC warning fails the
    # job but two FXC-only hints the WARP picture tests prove harmless: X3556
    # (an integer divide or modulus "may be much slower": the GS arithmetic
    # is signed by design) and X4000 ("potentially uninitialized" on a
    # function that returns from every branch; DXC's -WX covers real cases).
    # X3092/X3203 (an unsigned hex literal in signed arithmetic: the purple
    # movie) stay fatal.
    local warned hints
    warned=$(grep -a -h -E 'warning X[0-9]{4}' "$LOGS"/*.log 2> /dev/null |
        grep -a -v -E 'warning X(3556|4000):' |
        sed -e 's/^.*rhi_d3d11: shader compiler warnings ([^)]*): //' -e 's/^[A-Za-z]:[^ ]*[\\/]//' |
        sort -u | head -n 20 || true)
    hints=$(grep -a -h -E 'warning X(3556|4000):' "$LOGS"/*.log 2> /dev/null | sort -u | wc -l || true)
    echo "d3d11_shader_warnings: $hints distinct X3556/X4000 hint lines (not failures)"
    NAMES+=("d3d11_shader_warnings")
    if [ -n "$warned" ]; then
        echo "== d3d11_shader_warnings: FAILED"
        echo "$warned"
        RESULTS+=("FAILED (the shader compiler warned: see the logs' rhi_d3d11 lines)")
        FAILED=1
    else
        echo "== d3d11_shader_warnings: passed"
        RESULTS+=("passed")
    fi

    # the summary: the device line once (the first log that has one) and
    # whether the debug layer was there, then the verdicts
    local dev
    dev=$(cat "$LOGS"/*.log 2> /dev/null | grep -a -m1 "(D3D11, feature level" || true)
    {
        echo "### Direct3D 11 on WARP"
        echo
        echo "Device: \`${dev:-no device line in any log}\`"
        echo
        echo "| test | result |"
        echo "| --- | --- |"
        for i in "${!NAMES[@]}"; do
            echo "| ${NAMES[$i]} | ${RESULTS[$i]} |"
        done
    } > "$LOGS/summary.md"
    cat "$LOGS/summary.md"
    if [ -n "${GITHUB_STEP_SUMMARY:-}" ]; then
        cat "$LOGS/summary.md" >> "$GITHUB_STEP_SUMMARY"
    fi
    return "$FAILED"
}

case "${1:-}" in
stage)
    [ $# -eq 3 ] || {
        echo "usage: $0 stage <win-x64 build dir> <out dir>" >&2
        exit 2
    }
    stage "$2" "$3"
    ;;
run)
    [ $# -ge 2 ] || {
        echo "usage: $0 run <dir> [<log dir>]" >&2
        exit 2
    }
    run "$2" "${3:-}"
    ;;
*)
    echo "usage: $0 stage <win-x64 build dir> <out dir> | run <dir> [<log dir>]" >&2
    exit 2
    ;;
esac
