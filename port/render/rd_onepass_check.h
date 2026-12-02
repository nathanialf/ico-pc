/* rd_onepass_check.h: the one-pass blend's device check for the screen draws'
 * and the fog's pairs (rd_onepass_check.c; docs/port/PIPELINES.md "The
 * one-pass blend").
 *
 * Why.  On a device without dual-source blending rd_onepass_screen.c draws a
 * screen draw's or the fog's pair (a colour pass and an alpha pass) in one
 * pass where the one-pass blend is in use.  The one-pass blend's own check
 * (rd_onepass_selftest.c) replays VU frames alone: no screen pair and no fog
 * pair was ever drawn on the device before play (the code review's M2).
 *
 * What.  Its own start-up check, the table's RD_CHECK_ONEPASS_SCREEN (at
 * the end of the fog's round: the fog's depth path chosen, every screen
 * entry's check before it), one arm a kind, each on a frame of its own on
 * SCENE at its real size: list 0 a destination of cells of their own
 * colour, alpha and depth (the clear between them), then
 *   screen  a textured sprite (an 8 x 8 RGBA32 texture of random colours,
 *           alphas 0..128, MODULATE with TCC, linear) and an untextured
 *           Gouraud sprite (corner alphas 9..127), each (Cs - Cd) As + Cd
 *           over the cells, Z ALWAYS;
 *   fog     the fog (ZFog.c fogHostDraw, as rd_fog_straight.c's check
 *           records it: a table whose every entry differs, its alphas
 *           0x18..0x78) over the cells' depths.
 * Each frame drawn with every pair in two passes (arm 0), with the pairs
 * taken as play's would be (arm 1), and once more with the alpha's constant
 * 127/255 (the control, which must differ); SCENE read whole after each.
 * The pipelines of the three arms gathered once and made first, the twins'
 * queue made and waited for until a replay asks for none.  The lean entries
 * and fog_straight_ps(_nodual) take their draws in both arms as in play, so
 * the keys drawn are play's.
 *
 * The verdict of a kind: "the same bytes" (every texel equal, at least one
 * pair in one pass, the control seen to differ): its pairs go to one pass
 * in play (rd__ops_check_set).  "failed: N texels differ ...": its pairs
 * stay two-pass for the run, logged.  "not run: ..." (the one-pass blend not
 * in use, no SCENE, its frame could not be built, a replay failed without a
 * device loss, pipelines not made, no pair of its case taken): its pairs
 * stay two-pass for the run, never "failed"; the check runs again at the
 * next start.  "not tested: its control did not differ": two-pass.  A
 * device loss during it: the loss ladder's rung (the one-pass blend off on
 * the next start: ICO_LOSS_ROW).  The tests' forced one-pass blend
 * (ICO_RD_ONEPASS=plain|full) and the rc bench's rows take the pairs
 * without it, as before; ICO_RD_ONEPASS_SABOTAGE=screen (the tests') turns
 * arm 1 into the control, so both kinds must fail.
 *
 *   rd: one-pass blend: the device check's screen arm (a textured and an
 *     untextured screen sprite, (Cs - Cd) As + Cd over cells, As 0..128) on
 *     SCENE WxH at TWxTH texels: the same bytes (N pairs in one pass, the
 *     control 127/255 differed at M texels, P replays, in X ms): in use
 *   rd: one-pass blend: the device check's fog arm (...): ...
 */
#ifndef PORT_RENDER_RD_ONEPASS_CHECK_H
#define PORT_RENDER_RD_ONEPASS_CHECK_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the start-up check (rd_start_checks.c's table): true unless an arm was
   measured to differ */
bool rd__ops_check(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_ONEPASS_CHECK_H */
