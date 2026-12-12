/* rd_date_area.h: the DATE snapshot's pass over the texels it takes alone
 * (port/render/rd_date_area.c; docs/port/WORK_BUFFERS.md, "The DATE
 * snapshot's pass over its area").
 *
 * Why.  On DATE's snapshot path (RdProfile.dateStencil off: Arm, Qualcomm,
 * Apple) rd_date_cut.c rd__date_snapshot draws the target's alpha MSB into
 * the R8 snapshot over `take`, the texels the DATE draw can touch (its box
 * cut to the shadow volumes' box for a shadow composite), under a scissor,
 * in a pass begun over the whole snapshot with its colour LOADED.  On a
 * tile-based GPU that pass loads and stores every tile of the R8 target
 * whatever the scissor leaves: the Pixel 4 XL's 10 s lines of 2026-12-03
 * (Enhanced, frame rate 60) time "DATE snapshot SCENE 889x1068" in play at
 * 1.96 to 2.01 ms a picture and the whole-target "DATE snapshot SCENE
 * 3042x1440" at 1.70 to 2.39 ms: the pass's time does not follow the texels
 * it draws.
 *
 * The cut.  The same draw in a pass whose render area is `take`
 * (RhiRenderPassDesc.area) and whose colour is not loaded
 * (RHI_LOAD_DONT_CARE).  Why the bytes are the same, the whole R8 texture:
 * outside `take` the old pass loads and stores each texel unchanged (the
 * scissor is `take`, so no fragment lands there) and the area pass does not
 * touch it (Vulkan: load and store operations apply within the render area
 * alone); inside `take` both passes write every texel (the full-target
 * triangle under the viewport of the target's size covers it, and
 * date_snap_ps has no discard), so the load the old pass made is
 * overwritten before it is stored.  No reader is changed: the DATE draws
 * read the snapshot inside Replay.dateArea (= take) alone, as before.
 *
 * Exactness is checked on the device: a start-up self-test
 * (rd__date_area_selftest, rd_start_checks.c RD_CHECK_DATE_AREA) clears
 * two R8 targets to 128, draws date_snap_ps from a source of sixteen alpha
 * stripes over a part at odd offsets both ways, reads both back and
 * compares every texel (and the old form's against the values it must
 * hold).  Any difference keeps the old pass for the run.  Sabotage
 * (ICO_RD_DATE_AREA=sabotage): the area one texel to the right of `take`,
 * so `take`'s first column keeps the 128 the old form overwrites, and it
 * must refuse.
 *
 * Defaults: on in a release and a release candidate alike behind its
 * self-test (the owner's ruling for lamps of 2026-12-12); under Vulkan
 * alone (the other backends ignore a render area); never on a start
 * after a lost one (ICO_LOSS_ROW above 0).  No config key:
 * ICO_RD_DATE_AREA=0|1|sabotage is the tests' word.  The rc bench's
 * exact row "the DATE snapshot's pass over the whole target, loaded (not
 * over the texels it takes alone)" draws the other way where the
 * self-test passed.
 *
 * Lines:
 *   rd: date area: asked, held until its start-up self-test passes (the
 *       build's default, on in a release): ...            (the first ask)
 *   rd: date area: on (self-test passed: ...)        (the self-test)
 *   rd: date area: off for the run (self-test failed at texel ...)
 *   rd: date area: the first DATE snapshot over its area, frame F, WxH of
 *       TWxTH (reported once)
 *   window: date area: N of M DATE snapshots over their area, not loaded
 *       (K over the whole target: ...); T of U texels in their areas
 *                                                    (the 10 s line)
 *   stats: date area on (self-test passed: ...): N of M DATE snapshots
 *       over their area, P of them a part of the target   (--stats) */
#ifndef PORT_RENDER_RD_DATE_AREA_H
#define PORT_RENDER_RD_DATE_AREA_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h"

#ifdef __cplusplus
extern "C" {
#endif

#define RD_DATE_AREA_DEFAULT 1 /* on in a release too, behind its start-up self-test */

/* why a DATE snapshot's pass kept the whole target (the 10 s line, --stats) */
enum {
    RD_DTA_WHY_NONE = 0, /* over its area */
    RD_DTA_WHY_OFF,      /* off: the switch, the build's default, the loss ladder, the bench */
    RD_DTA_WHY_BACKEND,  /* not Vulkan, or no device */
    RD_DTA_WHY_TEST,     /* its self-test failed or has not run */
    RD_DTA_WHY_COUNT
};

const char *rd__date_area_why_text(int why);

/* the gate, pure: asked (the switch, the default, the bench), vulkan (a
   Vulkan device), test (0 not run, 1 passed, 2 failed); NONE when the pass
   may take the area */
int rd__date_area_why(int asked, int vulkan, int test);

/* the form, pure: the pass p over take (the texels drawn, inside the
   pass's width x height) with its colour attachment 0 not loaded; sabotage
   moves the area one texel right (cut to the pass).  False (p unchanged)
   when take is empty or leaves the pass */
bool rd__date_area_form(RhiRenderPassDesc *p, RhiRect take, bool sabotage);

/* ICO_RD_DATE_AREA: -1 unset, 0, 1, 2 sabotage (env NULL: the
   environment's, read once; else env parsed) */
int rd__date_area_env(const char *env);
/* asked: the switch or the build's default, not on a start after a lost
   one (said once) */
bool rd__date_area_asked(void);
/* in force: asked (or the bench's variant), Vulkan, the self-test passed */
bool rd__date_area_on(void);
/* the bench (rd_bench.c): 0 the whole target loaded, 1 over the area
   (behind the self-test), -1 back */
void rd__date_area_force(int v);
/* 0 not run, 1 passed, 2 failed or not run with a reason; words its line's */
int rd__date_area_test_state(const char **words);

/* rd_date_cut.c rd__date_snapshot, before its pass begins: the pass p
   (the snapshot's colour alone, the whole snapshot, loaded) over take
   where the unit is on, counted either way; true when it took the area */
bool rd__date_area_pass(RhiRenderPassDesc *p, RhiRect take);

/* rd_lamps.c: this renderer's state (nothing made) */
void rd__date_area_init(void);
/* rd_start_checks.c RD_CHECK_DATE_AREA: true when passed or not asked */
bool rd__date_area_selftest(void);

/* the 10 s line (rd_lamps.c rd_lamps_line) */
void rd__date_area_line(void);
/* --stats (rd_replay_tool.c) */
void rd__date_area_text(char *out, size_t size);
/* the run's counts since rd_init: snapshots over their area, of them a
   part of the target, over the whole target */
void rd__date_area_counts(uint64_t *taken, uint64_t *part, uint64_t *kept);

#ifdef __cplusplus
}
#endif

#endif
