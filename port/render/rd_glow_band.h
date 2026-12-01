/* rd_glow_band.h: the glow's rows pass over the lamps' rows alone
 * (rd_glow_band.c; the pass is rd_aura_box.c's; docs/port/WORK_BUFFERS.md,
 * "The glow's rows over the lamps' band").
 *
 * What the glow draws on the title's lamps pictures on the Pixel 4 XL (the
 * rc47 dumps' list 7, the rc59 log and bench): WORK2's fill as the lamps'
 * pass's CLEAR to (0, 0, 0, 0), the lamps' meshes into WORK2 (GEQUAL on
 * SCENE's depth, writing it), then the reduction of WORK2 into WORK0 in two
 * passes (rd_glow_box.h): the rows pass into ROWBOX (408 x 1440 at the
 * phone's 3042 x 1440 WORK2, each texel 16 loads of its WORK2 row by
 * fx_aura_rows16_ps or a loop by fx_aura_rows_ps: 587,520 texels), then
 * WORK0's sum of them (52,224 texels).  The rc59 title block's top passes
 * name "glow ROWBOX 408x1440 1 draws 2.72 ms"; the reduction not drawn
 * read -2.98 ms on the lamps picture.  The lamps lie in a band of WORK2's
 * rows (the lamps' area row's log: their tiles "3042x512 at 0,0 of
 * 3042x1440"); every other row of WORK2 is the fill's (0, 0, 0, 0).
 *
 * What.  The rows pass begins ROWBOX with a CLEAR to 0 (an integer target:
 * every channel 0) in place of DONT_CARE and draws its one triangle under a
 * scissor over the lamps' rows alone (rd__lamps_lit_rows: the union of the
 * lamps' boxes, which the lamps' area already relies on, clipped to WORK2),
 * the pass's other rows left as the clear wrote them.  Nothing else
 * changes: the same pass, entry, DrawCB, FrameCB and WORK0's sum.
 *
 * Exact.  ROWBOX(c, y) is a function of WORK2's row y alone (fx_kernel_row
 * and fx_aura_rows_fixed_ps load int2(x, pos.y) only, y = the row the pass
 * draws): R' = (16 R + Dx / 2) / Dx, R the row's weighted taps.  A row
 * outside the band holds (0, 0, 0, 0) in every texel (rd__lamps_lit_rows'
 * conditions), and TEXA leaves a zero texel zero for an RGBA32 source (the
 * gate: gs_texa_expand changes only the 24- and 16-bit formats), so R = 0
 * and R' = (Dx / 2) / Dx = 0 for every column (Dx >= 1): what the clear
 * leaves there.  Rows inside the band are drawn as before.  So ROWBOX holds
 * the same integers in every texel the sum pass reads (and 0 in the
 * discarded columns the sum never reads), and WORK0 the same bytes.
 *
 * Defaults: on in a release candidate (ICO_RC_TOOLS) behind its start-up
 * self-test, off in a release; off for a start after a lost one
 * (ICO_LOSS_ROW).  ICO_RD_GLOW_BAND=0|1|sabotage (the tests' word, no
 * config key); sabotage leaves the self-test's banded arm one row short,
 * so the self-test must refuse and the unit stay off.  The self-test
 * (RD_CHECK_GLOW_BAND, the start-up checks' last): a random RGBA8 source
 * whose rows outside a band are 0 read into a ROWBOX three times through
 * the rows pass's key as play picks it (whole with DONT_CARE, the band
 * with the CLEAR and the scissor, whole again), read back and compared
 * texel for texel, three bands (the middle at the phone's step 240, the top
 * at the PowerVR phone's 295, the bottom at 2x's 131 with both clamps).
 * The rc bench's row draws the rows pass over every row
 * (RD_BENCH_S_GLOW_BAND). */
#ifndef PORT_RENDER_RD_GLOW_BAND_H
#define PORT_RENDER_RD_GLOW_BAND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct IcoDrawCB;

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_GLOW_BAND_DEFAULT 1
#else
#define RD_GLOW_BAND_DEFAULT 0
#endif

/* why a glow rows pass was drawn over every row (the 10 s line, --stats) */
enum {
    RD_GBAND_WHY_NONE = 0, /* over the band */
    RD_GBAND_WHY_OFF,      /* off, the bench, the self-test not passed, the loss ladder */
    RD_GBAND_WHY_PLAN,     /* not a lamps picture (rd__lamps_lit_rows RD_LAMPS_LIT_PLAN) */
    RD_GBAND_WHY_BOX,      /* a lamp's box not known, another write into WORK2 */
    RD_GBAND_WHY_CLEAR,    /* WORK2's passes not the fill's CLEAR to 0 and loads */
    RD_GBAND_WHY_ORDER,    /* not the scan's reduction, LOWRES, another height */
    RD_GBAND_WHY_TEXA,     /* not an RGBA32 source: TEXA may lift a zero texel */
    RD_GBAND_WHY_WHOLE,    /* the band is every row: nothing left out */
    RD_GBAND_WHY_COUNT
};

/* pure (rd_glow_band_test.c): the verdict from the switch, the lamps' answer
 * (RD_LAMPS_LIT_*), the DrawCB's texture format word (mode[1] >> 8) and the
 * rows; RD_GBAND_WHY_NONE where the band [y0, y1) of h rows is taken */
int rd__glow_band_why(bool on, int lit, uint32_t texfmt, uint32_t h, uint32_t y0, uint32_t y1);
const char *rd__glow_band_why_text(int why);

/* ICO_RD_GLOW_BAND: -1 unset, 0, 1, 2 sabotage */
int rd__glow_band_env(void);
/* the default, the word, not after a loss */
bool rd__glow_band_asked(void);
/* asked (or the bench's variant) and the self-test passed */
bool rd__glow_band_on(void);
/* the bench: 0 off, 1 on (behind the self-test), -1 back */
void rd__glow_band_force(int v);
/* the self-test: 1 passed, 0 failed or not run with a reason, -1 not run */
int rd__glow_band_test_state(const char **words);

/* rd_aura_box.c, the glow's rows pass into ROWBOX of h rows (WORK2's):
 * true with the band [*y0, *y1) (possibly empty) where it is taken (the
 * pass then CLEARs ROWBOX to 0 and draws under that scissor), false where
 * the pass is drawn over every row; counted either way */
bool rd__glow_band_rows(const struct IcoDrawCB *cb, uint32_t h, uint32_t *y0, uint32_t *y1);

void rd__glow_band_init(void);
/* rd_start_checks.c RD_CHECK_GLOW_BAND: textures of its own, made and
   drawn there */
bool rd__glow_band_selftest(void);

void rd__glow_band_line(void);
/* --stats (rd_replay_tool.c) and the run's counts */
void rd__glow_band_text(char *out, size_t size);
void rd__glow_band_counts(uint64_t *banded, uint64_t *whole, uint64_t *rowsDrawn,
                          uint64_t *rowsAll);

#ifdef __cplusplus
}
#endif

#endif
