/* rd_start_checks_test.c: the start-up checks' order, times, sizes and turns
 * (rd_start_checks.c), without a device:
 *   order    a round in the table's order: no check out of order; a check
 *            begun after a later one counted and said; a new round after a
 *            round's end starts the order again;
 *   owners   the units' modules by name (exact, with _nodual, by prefix, the
 *            exact name before the prefix that would take it) and their
 *            pipelines by pixel entry and the native draw's vertex shaders;
 *            the table's general modules belong to none;
 *   turns    with the watch (ICO_RD_CHECKS_WATCH=1): a unit's module made
 *            outside every check before its turn counted outside; one made
 *            during another unit's check counted during and said at once,
 *            naming both; the lean entries' pipeline during the native
 *            draw's check after the two-way line (its first check) counted
 *            as between its own checks; a unit's own inside its check and
 *            any check's after its last ended not counted; nested checks
 *            (the lamps' list inside the crack swap's) take the outer unit's
 *            turn as their own only for the outer unit;
 *   probe    the two-way line's probe of the native draw's check: the native
 *            draw's own inside it, another unit's counted as during the
 *            native draw's check, the native draw's after it counted during
 *            the two-way check, no order changed, refused outside a check;
 *   lines    the round's three lines (sizes, times, the made-before list)
 *            and the second round's "again" lines without the turn rule;
 *   watch    ICO_RD_CHECKS_WATCH=0: nothing counted;
 *   repeat   a line written while the bench switches is written once; the
 *            same line outside the switches is always written; the note of
 *            the first dropped line once;
 *   quiet    rd__checks_quiet: true while another unit's check runs (the
 *            innermost one open), false in play, between checks, in the
 *            unit's own check and in its unit's other checks;
 *   progress rd_set_check_progress_fn (issue 248): each check's begin and
 *            end with its name, nested ones too, a picture inside a check
 *            with the innermost one's name, none between checks or in
 *            play, none once cleared. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_start_checks.h"
#include "rd_log_repeat.h"
#include "rhi_checks.h"

static int failures;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static char s_logPath[512];

/* "" takes the variable away (the build's way) */
static void setEnv(const char *k, const char *v)
{
#ifdef _WIN32
    (void)_putenv_s(k, v);
#else
    if (v[0] == '\0') {
        unsetenv(k);
    } else {
        setenv(k, v, 1);
    }
#endif
}

/* stderr into a file of its own, read back whole */
static void logBegin(void)
{
    fflush(stderr);
    if (freopen(s_logPath, "w", stderr) == NULL) {
        printf("FAIL: stderr not redirected to %s\n", s_logPath);
        failures++;
    }
}

static char *logEnd(void)
{
    fflush(stderr);
    FILE *f = fopen(s_logPath, "rb");
    if (!f) {
        return calloc(1, 1);
    }
    fseek(f, 0, SEEK_END);
    const long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *b = calloc((size_t)(n > 0 ? n : 0) + 1, 1);
    if (n > 0 && fread(b, 1, (size_t)n, f) != (size_t)n) {
        b[0] = '\0';
    }
    fclose(f);
    return b;
}

static int count(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = strstr(hay, needle); p; p = strstr(p + 1, needle)) {
        n++;
    }
    return n;
}

static void run(RdCheckId id)
{
    rd__check_begin(id);
    rd__check_end(id);
}

static void testOwners(void)
{
    CHECK(rd__checks_unit_of_module("sprite_a1x_ps") == RD_CHECK_A1X_HW);
    CHECK(rd__checks_unit_of_module("sprite_a1x_ps_nodual") == RD_CHECK_A1X_HW);
    CHECK(rd__checks_unit_of_module("sprite_a1x_loads_ps") == RD_CHECK_A1X_FORM);
    CHECK(rd__checks_unit_of_module("sprite_a1x_fixed_240x206_ps") == RD_CHECK_A1X_FORM);
    CHECK(rd__checks_unit_of_module("vu_np_lean_nd_fba_ps") == RD_CHECK_VL_TWOWAY);
    CHECK(rd__checks_unit_of_module("vu_native_prelit_merge_vs") == RD_CHECK_NATIVE);
    CHECK(rd__checks_unit_of_module("fx_mblur_ps") == RD_CHECK_MBLUR_SPEC);
    CHECK(rd__checks_unit_of_module("fx_mblur_gather_ps") == RD_CHECK_MBG);
    CHECK(rd__checks_unit_of_module("fx_mblur_direct_ps") == RD_CHECK_MBLUR_FORMS);
    CHECK(rd__checks_unit_of_module("fx_box9x13_ps") == RD_CHECK_FX_BOX);
    CHECK(rd__checks_unit_of_module("vu_np_pmfix_lod_s_ps") == RD_CHECK_VU_PM);
    CHECK(rd__checks_unit_of_module("vu_np_pm_nd_ps") == RD_CHECK_VU_PM);
    CHECK(rd__checks_unit_of_module("sprite_ps") == -1);
    CHECK(rd__checks_unit_of_module("vu_np_ps") == -1);
    CHECK(rd__checks_unit_of_module("fx_mblur_ps_other") == -1);
    CHECK(rd__checks_unit_of_module(NULL) == -1);
    CHECK(rd__checks_unit_of_key(0, RD_FS_SPRITE_A1X) == RD_CHECK_A1X_HW);
    CHECK(rd__checks_unit_of_key(0, RD_FS_VU_LEAN_B_FBA) == RD_CHECK_VL_TWOWAY);
    CHECK(rd__checks_unit_of_key(0, RD_FS_VU_PM + 15) == RD_CHECK_VU_PM);
    /* every slot of the early twins' range (the lean entries' six from + 18 were missing) */
    for (int fs = RD_FS_VU_EARLY; fs <= RD_FS_VU_EARLY_LAST; fs++) {
        CHECK(rd__checks_unit_of_key(0, (uint8_t)fs) == RD_CHECK_VU_EARLY);
    }
    CHECK(rd__checks_unit_of_module("vu_early_lean_b_fba_ps") == RD_CHECK_VU_EARLY);
    CHECK(rd__checks_unit_of_module("vu_early_planes_pmfix_lod_s_ps") == RD_CHECK_VU_EARLY);
    CHECK(rd__checks_unit_of_module("vu_early_pm_b_ps") == RD_CHECK_VU_EARLY);
    CHECK(rd__checks_unit_of_key(0, RD_FS_VU_PM_PLANES_LAST) == RD_CHECK_VU_PM);
    CHECK(rd__checks_unit_of_module("vu_pmfix_lod_s_ps") == RD_CHECK_VU_PM);
    CHECK(rd__checks_unit_of_key(RD_VS_VU_NATIVE_LIT, RD_FS_VU) == RD_CHECK_NATIVE);
    CHECK(rd__checks_unit_of_key(0, RD_FS_SPRITE) == -1);
    CHECK(strcmp(rd__checks_unit_name(RD_CHECK_VL_TWOWAY), "vu lean") == 0);
    CHECK(strcmp(rd__checks_unit_name(RD_CHECK_VU_LEAN), "vu lean") == 0);
    CHECK(strcmp(rd__check_name(RD_CHECK_NATIVE), "native draw") == 0);
}

static void testRound(void)
{
    setEnv("ICO_RD_CHECKS_WATCH", "1");
    rd__checks_init();
    uint32_t during, outside, order;
    logBegin();
    /* the renderer's start: the lean entries' modules and a1x's made */
    rd__checks_note_module("vu_np_lean_nd_ps");
    rd__checks_note_module("vu_np_lean_s_ps");
    rd__checks_note_module("sprite_a1x_ps");
    rd__checks_note_module("sprite_ps"); /* the table's: no unit */
    run(RD_CHECK_BLEND);
    run(RD_CHECK_VU_SKIN);
    /* the two-way line makes the lean modules: its own */
    rd__check_begin(RD_CHECK_VL_TWOWAY);
    rd__checks_note_module("vu_np_lean_nd_ps");
    rd__check_end(RD_CHECK_VL_TWOWAY);
    /* the native draw's check: a lean pipeline asked for, a draw through
       it, and fx_box's module made */
    rd__check_begin(RD_CHECK_NATIVE);
    rd__checks_note_pipeline(0, RD_FS_VU_LEAN_ND, true);
    rd__checks_note_pipeline(0, RD_FS_VU_LEAN_ND, false);
    rd__checks_note_pipeline(0, RD_FS_VU_LEAN_ND, false);
    rd__checks_note_module("fx_box9x13_ps");
    rd__checks_note_pipeline(RD_VS_VU_NATIVE, RD_FS_VU, false); /* its own */
    rd__check_end(RD_CHECK_NATIVE);
    run(RD_CHECK_VU_LEAN);
    /* the lean entries after their last check: anyone's */
    rd__check_begin(RD_CHECK_DATE);
    rd__checks_note_pipeline(0, RD_FS_VU_LEAN_S, false);
    rd__check_end(RD_CHECK_DATE);
    /* the crack swap's nested list: the lamps' list inside it */
    rd__check_begin(RD_CHECK_CRACK_SWAP);
    rd__check_begin(RD_CHECK_LAMPS_AREA);
    rd__check_begin(RD_CHECK_A1X_HW);
    rd__checks_note_pipeline(0, RD_FS_SPRITE_A1X, true); /* its own */
    rd__check_end(RD_CHECK_A1X_HW);
    rd__check_begin(RD_CHECK_AA0_FIXED);
    rd__checks_note_pipeline(0, RD_FS_SPRITE_A1X, false); /* a1x's turn is over */
    rd__checks_note_pipeline(0, RD_FS_FX_BOX, false);     /* fx_box's to come */
    rd__check_end(RD_CHECK_AA0_FIXED);
    rd__check_end(RD_CHECK_LAMPS_AREA);
    rd__check_end(RD_CHECK_CRACK_SWAP);
    /* out of order */
    run(RD_CHECK_FOG);
    run(RD_CHECK_SHADOW);
    run(RD_CHECK_FOG_FILL);
    rd__checks_counts(&during, &outside, &order);
    rd__checks_round_end("the start");
    /* after the first round: nothing watched */
    rd__checks_note_module("fx_mask_ps");
    /* a second round: the order again from its start */
    run(RD_CHECK_BLEND);
    run(RD_CHECK_SHADOW);
    rd__checks_round_end("a new SCENE size, 3040x1440 texels");
    char *log = logEnd();
    /* outside: two lean modules, a1x's module; during: the lean pipeline,
       its two draws, fx_box's module, fx_box's draw */
    CHECK(outside == 3u);
    CHECK(during == 5u);
    CHECK(order == 1u);
    uint32_t d2, o2, r2;
    rd__checks_counts(&d2, &o2, &r2);
    CHECK(d2 == during && o2 == outside); /* nothing after the first round */
    CHECK(count(log, "rd: start-up checks: vu lean made or asked for a pipeline of "
                     "vu_np_lean_nd_ps during the native draw check, between its own checks") == 1);
    CHECK(count(log, "rd: start-up checks: vu lean drew through a pipeline of vu_np_lean_nd_ps "
                     "during the native draw check, between its own checks") == 0); /* once */
    CHECK(count(log, "rd: start-up checks: box made the module fx_box9x13_ps during the native "
                     "draw check, before its turn") == 1);
    CHECK(count(log, "rd: start-up checks: box drew through a pipeline of fx_box9x13_ps during "
                     "the aa0 fixed check, before its turn") == 1);
    CHECK(count(log, "rd: start-up checks: out of order: shadow count begun after fog") == 1);
    /* the count from the table itself (RD_CHECK_COUNT): a check added to rd_start_checks.h
       changes no line of this test */
    char want[512];
    snprintf(want, sizeof(want),
             "rd: start-up checks: 13 of %d in the fixed order (rd_start_checks.h) at SCENE 0x0 "
             "texels (every one) | 1 out of order | 5 made or drawn by a unit during another's "
             "check, 3 outside every check before the unit's turn",
             (int)RD_CHECK_COUNT);
    CHECK(count(log, want) == 1);
    /* the table's checks no range reached named once, in the start's round alone (the tail
       depth's sat outside every range of rd_fog_path.c and never ran) */
    CHECK(count(log, "rd: start-up checks: never begun in the start's round though run from the "
                     "table") == 1);
    CHECK(count(log, ", tail depth") == 1);
    CHECK(count(log, "rd: start-up checks: their times (ms of its own, the checks inside it "
                     "apart; what it made): blend ") == 1);
    CHECK(count(log, ", native draw ") == 1);
    CHECK(count(log, " (1 pipelines, 1 modules), ") == 1); /* the native draw's */
    CHECK(count(log, "rd: start-up checks: made or drawn before the unit's turn outside every "
                     "check (the renderer's start, the pipeline set): vu lean 2 modules "
                     "(vu_np_lean_nd_ps first); a1x 1 module (sprite_a1x_ps first)") == 1);
    snprintf(want, sizeof(want),
             "rd: start-up checks again: a new SCENE size, 3040x1440 texels: 2 of %d in the fixed "
             "order (rd_start_checks.h) at SCENE 0x0 texels (every one) | 0 out of order | the "
             "turn rule watched in the first round alone",
             (int)RD_CHECK_COUNT);
    CHECK(count(log, want) == 1);
    CHECK(count(log, "rd: start-up checks again: their times") == 1);
    CHECK(count(log, "made or drawn before the unit's turn") == 1); /* the first round's alone */
    if (failures) {
        printf("--- the log ---\n%s\n---\n", log);
    }
    free(log);
}

/* the two-way line's probes (rd_vu_lean.c rd__vl_twoway): the native draw's
   check drawn inside the lean unit's two-way check */
static void testProbe(void)
{
    setEnv("ICO_RD_CHECKS_WATCH", "1");
    rd__checks_init();
    logBegin();
    run(RD_CHECK_BLEND);
    rd__check_probe_begin(RD_CHECK_NATIVE);                    /* outside every check: refused */
    rd__checks_note_pipeline(RD_VS_VU_NATIVE, RD_FS_VU, true); /* outside, before its turn */
    rd__check_probe_end();
    rd__check_begin(RD_CHECK_VL_TWOWAY);
    rd__check_probe_begin(RD_CHECK_NATIVE);
    rd__checks_note_pipeline(RD_VS_VU_NATIVE, RD_FS_VU, true);  /* the probe's own */
    rd__checks_note_pipeline(RD_VS_VU_NATIVE, RD_FS_VU, false); /* the probe's own */
    rd__checks_note_pipeline(0, RD_FS_VU_LEAN_ND, false);       /* lean during the probe */
    rd__checks_note_module("fx_box9x13_ps");                    /* box during the probe */
    rd__check_probe_end();
    rd__checks_note_module("vu_np_lean_nd_ps");                 /* the two-way's own */
    rd__checks_note_pipeline(RD_VS_VU_NATIVE, RD_FS_VU, false); /* after the probe: counted */
    rd__check_end(RD_CHECK_VL_TWOWAY);
    rd__check_begin(RD_CHECK_NATIVE);
    rd__checks_note_pipeline(RD_VS_VU_NATIVE, RD_FS_VU, false); /* its own */
    rd__check_end(RD_CHECK_NATIVE);
    uint32_t during, outside, order;
    rd__checks_counts(&during, &outside, &order);
    rd__checks_round_end("the start");
    char *log = logEnd();
    CHECK(outside == 1u);
    CHECK(during == 3u); /* the lean draw, box's module, the native draw after the probe */
    CHECK(order == 0u);  /* the probe neither begins nor ends the native draw's check */
    CHECK(count(log, "rd: start-up checks: vu lean drew through a pipeline of vu_np_lean_nd_ps "
                     "during the native draw check, between its own checks") == 1);
    CHECK(count(log, "rd: start-up checks: box made the module fx_box9x13_ps during the native "
                     "draw check, before its turn") == 1);
    CHECK(count(log, "rd: start-up checks: native draw drew through a pipeline of") == 1);
    CHECK(count(log, "during the vu lean two-way check, before its turn") == 1);
    free(log);
    setEnv("ICO_RD_CHECKS_WATCH", "");
}

static void testUnwatched(void)
{
    setEnv("ICO_RD_CHECKS_WATCH", "0");
    rd__checks_init();
    logBegin();
    rd__checks_note_module("vu_np_lean_nd_ps");
    rd__check_begin(RD_CHECK_NATIVE);
    rd__checks_note_pipeline(0, RD_FS_VU_LEAN_ND, false);
    rd__check_end(RD_CHECK_NATIVE);
    uint32_t during, outside, order;
    rd__checks_counts(&during, &outside, &order);
    rd__checks_round_end("the start");
    char *log = logEnd();
    CHECK(during == 0u && outside == 0u && order == 0u);
    CHECK(count(log, "the turn rule not watched (a release build: a release candidate's or a "
                     "debug build watches it)") == 1);
    CHECK(count(log, "made or drawn before the unit's turn") == 0);
    free(log);
    setEnv("ICO_RD_CHECKS_WATCH", "");
}

static void testRepeat(void)
{
    logBegin();
    rd__log("a1x: state: on (the build's default)");
    rd__log("a1x: state: on (the build's default)");
    rd__log_repeat_quiet(true);
    rd__log("a1x: state: %s (%s)", "off", "the bench's variant: off");
    rd__log("a1x: state: %s (%s)", "on", "the build's default");
    rd__log("a1x: state: %s (%s)", "off", "the bench's variant: off");
    rd__log("a1x: state: %s (%s)", "on", "the build's default");
    rd__log("mask: state: %s", "off (the bench's variant: off)");
    rd__log_repeat_quiet(false);
    rd__log("a1x: state: on (the build's default)");
    rd__log_repeat_quiet(true);
    rd__log("a1x: state: %s (%s)", "off", "the bench's variant: off");
    rd__log("mask: state: %s", "off (the bench's variant: off)");
    rd__log_repeat_quiet(false);
    char *log = logEnd();
    CHECK(count(log, "rd: a1x: state: on (the build's default)") == 4);
    CHECK(count(log, "rd: a1x: state: off (the bench's variant: off)") == 1);
    CHECK(count(log, "rd: mask: state: off (the bench's variant: off)") == 1);
    CHECK(count(log, "rd: bench: a line its variants' switches repeat") == 1);
    if (failures) {
        printf("--- the log ---\n%s\n---\n", log);
    }
    free(log);
}

/* rd__checks_quiet (the third render review's L1): another unit's check
   running quiets a unit's picks; its own (or its unit's other) check, a
   round with no check open, and play do not */
static void testQuiet(void)
{
    setEnv("ICO_RD_CHECKS_WATCH", "0");
    rd__checks_init();
    logBegin();
    CHECK(!rd__checks_quiet(RD_CHECK_MBLUR_AXIS)); /* no round: play */
    rd__check_begin(RD_CHECK_MBLUR_PASS);
    CHECK(rd__checks_quiet(RD_CHECK_MBLUR_AXIS)); /* the mblur pass check's replay */
    CHECK(rd__checks_quiet(RD_CHECK_POST_LEAN));
    CHECK(!rd__checks_quiet(RD_CHECK_MBLUR_PASS)); /* its own */
    rd__check_end(RD_CHECK_MBLUR_PASS);
    CHECK(!rd__checks_quiet(RD_CHECK_MBLUR_AXIS)); /* a round open, no check running */
    rd__check_begin(RD_CHECK_MBLUR_AXIS);
    CHECK(!rd__checks_quiet(RD_CHECK_MBLUR_AXIS)); /* the axis's own check */
    rd__check_end(RD_CHECK_MBLUR_AXIS);
    rd__check_begin(RD_CHECK_VL_TWOWAY);
    CHECK(!rd__checks_quiet(RD_CHECK_VU_LEAN)); /* the same unit's other check */
    CHECK(rd__checks_quiet(RD_CHECK_FLAT_HW));
    rd__check_end(RD_CHECK_VL_TWOWAY);
    rd__check_begin(RD_CHECK_LAMPS_AREA);
    rd__check_begin(RD_CHECK_POST_LEAN);
    CHECK(!rd__checks_quiet(RD_CHECK_POST_LEAN)); /* its own, nested in the lamps' list */
    rd__check_end(RD_CHECK_POST_LEAN);
    CHECK(rd__checks_quiet(RD_CHECK_POST_LEAN)); /* the lamps' own part again */
    rd__check_end(RD_CHECK_LAMPS_AREA);
    rd__checks_round_end("the start");
    CHECK(!rd__checks_quiet(RD_CHECK_FLAT_HW)); /* the round ended: play */
    free(logEnd());
    setEnv("ICO_RD_CHECKS_WATCH", "");
}

/* rd_set_check_progress_fn (issue 248, the switch's watch): each check's
   begin and end with its name, nested ones too, a picture begun inside a
   check with the innermost open one's name, none between checks or after
   the round's end (play), none once cleared; and rhi_checks_state, what a
   backend's measures ask: odd while a check is open, the nested one's end
   not the outer's, another even number after each */
static int s_prog[3];
static char s_progName[64];

static void progressFn(int what, const char *name)
{
    if (what >= 0 && what < 3) {
        s_prog[what]++;
    }
    snprintf(s_progName, sizeof(s_progName), "%s", name != NULL ? name : "(null)");
}

static void testProgress(void)
{
    setEnv("ICO_RD_CHECKS_WATCH", "0");
    rd__checks_init();
    logBegin();
    memset(s_prog, 0, sizeof(s_prog));
    rd_set_check_progress_fn(progressFn);
    rd__checks_picture(); /* no round: play */
    const uint32_t play = rhi_checks_state();
    CHECK((play & 1u) == 0u);
    CHECK(s_prog[RD_CHECK_PROGRESS_PICTURE] == 0);
    rd__check_begin(RD_CHECK_BLEND);
    CHECK((rhi_checks_state() & 1u) == 1u);
    CHECK(s_prog[RD_CHECK_PROGRESS_BEGIN] == 1 && strcmp(s_progName, "blend") == 0);
    rd__checks_picture();
    rd__checks_picture();
    CHECK(s_prog[RD_CHECK_PROGRESS_PICTURE] == 2 && strcmp(s_progName, "blend") == 0);
    rd__check_end(RD_CHECK_BLEND);
    CHECK(s_prog[RD_CHECK_PROGRESS_END] == 1 && strcmp(s_progName, "blend") == 0);
    const uint32_t between = rhi_checks_state();
    CHECK((between & 1u) == 0u && between != play);
    rd__checks_picture(); /* a round open, no check: the start screen's own */
    CHECK(s_prog[RD_CHECK_PROGRESS_PICTURE] == 2);
    rd__check_begin(RD_CHECK_LAMPS_AREA);
    rd__check_begin(RD_CHECK_POST_LEAN);
    rd__checks_picture();
    CHECK(strcmp(s_progName, rd__check_name(RD_CHECK_POST_LEAN)) == 0);
    rd__check_end(RD_CHECK_POST_LEAN);
    rd__checks_picture();
    CHECK(strcmp(s_progName, rd__check_name(RD_CHECK_LAMPS_AREA)) == 0);
    CHECK((rhi_checks_state() & 1u) == 1u); /* the nested one's end: still inside */
    rd__check_end(RD_CHECK_LAMPS_AREA);
    CHECK((rhi_checks_state() & 1u) == 0u && rhi_checks_state() != between);
    CHECK(s_prog[RD_CHECK_PROGRESS_BEGIN] == 3 && s_prog[RD_CHECK_PROGRESS_END] == 3 &&
          s_prog[RD_CHECK_PROGRESS_PICTURE] == 4);
    rd__checks_round_end("the start");
    rd__checks_picture(); /* the round ended: play */
    CHECK(s_prog[RD_CHECK_PROGRESS_PICTURE] == 4);
    rd_set_check_progress_fn(NULL);
    run(RD_CHECK_BLEND);
    CHECK(s_prog[RD_CHECK_PROGRESS_BEGIN] == 3 && s_prog[RD_CHECK_PROGRESS_END] == 3);
    rd__checks_round_end("the start");
    free(logEnd());
    setEnv("ICO_RD_CHECKS_WATCH", "");
}

int main(int argc, char **argv)
{
    snprintf(s_logPath, sizeof(s_logPath), "%s", argc > 1 ? argv[1] : "rd_start_checks_test.log");
    testOwners();
    testRound();
    testProbe();
    testUnwatched();
    testRepeat();
    testQuiet();
    testProgress();
    printf("rd_start_checks_test: %s\n", failures ? "FAILED" : "ok");
    return failures ? 1 : 0;
}
