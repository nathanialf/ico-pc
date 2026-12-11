/* rd_tween.h: the pictures between ticks made cheaper, two pricing units off
 * by default (rd_price_env.h ICO_RD_TWEEN_SHADOW=hold and
 * ICO_RD_TWEEN_WARP=stub; docs/port/ANDROID_DIAGNOSTICS_BENCH.md "Platform
 * switches for one start").
 *
 * The hold (rd_tween_hold.c).  A tick's first picture draws list 3's shadow
 * window as ever and records, as it draws them, each level's box (the
 * volumes' box through the level's sprite, rd_shadow_box.c) and rectangles;
 * the fine levels above 1x stay in their own textures (rd_shadowres.c).  A
 * later picture of the same tick whose camera is the first picture's to the
 * bit (its frame's view and projection, f->camera: the blended camera of a
 * still view is the tick before's exactly, rd_interp.c camSetup) draws
 * the frame with list 3's reset and volumes made RDC_NOP (a copy of the
 * frame's list 3, every ordinal kept), and at replay the count does nothing
 * (rd_no_volume.c rd__no_volume_resolve's hold), each level's sprite draws
 * nothing and leaves its box and rectangles as the first picture drew them
 * (rd__shadow_box_hold_level), and the composites draw as ever, reading the
 * levels the first picture left (the fine ones by rd__tween_hold_fine_replay).
 * Exact on a tick whose list 3 is the first picture's; where a caster moves
 * under a still camera its shadow is the first picture's (a picture change,
 * the gate's and the blind test's).  Refused (the window drawn) without the
 * first picture's record of this tick, with another replay since it, a
 * camera that moved (unless hold-any), a frame with more than one window or
 * a write into a level outside it, or a failed self-test.
 *
 * The stub (rd_tween_warp.c).  A tick's first picture copies SCENE's colour
 * and depth at list 11's start (the pass ended there); a later picture of
 * the tick replays lists 0-10 as RDC_NOP and draws at list 11's start one
 * full-size pass into SCENE that samples the copy where the copy's camera
 * saw the point this picture's camera sees at the copy's depth
 * (tween_warp_ps: the matrix from the two pictures' world-to-GS-screen
 * matrices, rd_tween_warp.c svOf), then lists
 * 11-12 and the present as ever.  A price: no object moves, no fog sheet or
 * halo is redrawn, nothing disoccluded is filled, list 11's depth is not the
 * scene's.
 *
 * Both act at the replay (rd_hold.c's two hooks: rd__hold_frame's start and
 * list 11's) of a picture rd_interp.c made (rd__tween_note: whether it is
 * its tick's first), and the replay's record says what it took
 * (RdPerfRecord.tweenPrice: RD_TWEEN_TOOK_HOLD, _WARP, _TAKE). */
#ifndef PORT_RENDER_RD_TWEEN_H
#define PORT_RENDER_RD_TWEEN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rd_internal.h"
#include "rd_price_env.h"
#include "rd_tween_math.h" /* rd_tween_warp_matrix */

#ifdef __cplusplus
extern "C" {
#endif

struct Replay;

/* rd_interp.c's picture between or at ticks (rd__tween_price, every
 * build): the frame it built and whether it is its tick's first, for the
 * replay that draws it (the replay tool draws its pictures without a
 * present, so the replay's present flag cannot say) */
void rd__tween_note(const RdFrame *f, int firstOfTick);
/* rd_hold.c rd__hold_frame's start: the frame this replay draws (f, or a
 * copy with list 3's reset and volumes made RDC_NOP for the hold, lists
 * 0-10's actions for the stub) */
const RdFrame *rd__tween_frame(const RdFrame *f, int keep, bool present);
/* rd_hold.c rd__hold_list: list 11's start (the stub's copy, or its draw) */
void rd__tween_list(struct Replay *r, int l);

/* the hold's replay hooks: this replay holds the levels; the count's
 * resolve does nothing (true: rd_no_volume.c returns); a level's sprite is
 * not drawn and its box and rectangles are the first picture's (true:
 * rd__no_volume_skip skips it); the replay whose fine levels the composites
 * read (0 none: rd_shadowres.c rd__shadow_fine) */
bool rd__tween_hold_now(void);
bool rd__tween_hold_resolve(struct Replay *r);
bool rd__tween_hold_skip(struct Replay *r);
uint32_t rd__tween_hold_fine_replay(void);
/* rd_shadow_box.c: this replay records the levels' boxes (a tick's first
 * picture, or the self-test's first arm) */
bool rd__tween_hold_recording(void);

/* the hold's start-up self-test (rd_start_checks.h RD_CHECK_TWEEN_HOLD): a
 * frame of its own with a shadow window drawn in full, then held, SCENE
 * compared byte for byte; run where the hold is asked */
bool rd__tween_hold_selftest(void);
/* the 10 s clause ("; tween hold: ..."), empty when the switches are off;
   the block's counts begun again */
void rd__tween_block_text(char *out, size_t size);

/* the replay tool, any build: rd__tween_tool_env (rd_price_env.h) */

/* rd_shadow_box.c's half of the hold: a level's box and rectangles noted as
 * the recording replay drew them; given again to a held replay's level at
 * its ordinal (empty: the sabotage); how many are noted */
void rd__shadow_box_hold_forget(void);
bool rd__shadow_box_hold_level(uint32_t target, bool empty);
unsigned rd__shadow_box_hold_count(void);

/* rd_tween_warp.c */
const RdFrame *rd__tween_warp_frame(const RdFrame *f, int keep, bool picture, bool first);
void rd__tween_warp_list(struct Replay *r);
void rd__tween_warp_forget(void);
void rd__tween_warp_text(char *out, size_t size, size_t *at);
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
/* the blind test's row tweenhold (port/platform/blind_rows.h): arm A the
   window drawn at every picture, arm B the hold (as the switch's hold) */
void rd_tween_hold_blind_set(int arm);
#endif

#ifdef __cplusplus
}
#endif

#endif
