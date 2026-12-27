/* rd_aura_frame.h: the aura's chain of list 8 with no aura object on screen,
 * as one frame built in memory (rd_aura_frame.c), for the start-up checks of
 * the paste (rd_aura_band.c) and their tests.  Never recorded, never
 * presented.
 *
 * SCENE takes cells of known colours and alphas; WORK0 and FEED128 a bright
 * colour of alpha 128 (what the game's work buffers hold where the aura's
 * sprites do not reach); then staticBlur.c's chain: AURA_WORK's clear sprite,
 * AURA_WORK into WORK0's rows 0-111, WORK0 into FEED128, FEED128 over SCENE by
 * (Cs - Cd) * As + Cd with RGBAQ (64, 64, 64, 128).  So the paste leaves
 * SCENE's RGB as it is wherever it reads FEED128's rows 0-111, and lightens
 * the rows at the bottom whose kernel reaches row 112.  RD_AURA_FRAME_PASTE is
 * the paste alone over the same cells, FEED128 in cells of its own of every
 * alpha: what an aura object on screen leaves it to paste. */
#ifndef PORT_RENDER_RD_AURA_FRAME_H
#define PORT_RENDER_RD_AURA_FRAME_H

#include <stdbool.h>
#include <stdint.h>

struct RdFrame;

#define RD_AURA_FRAME_ROWS 112u /* the rows of WORK0 the aura's first sprite covers (448 / 4) */

enum { RD_AURA_FRAME_CHAIN, RD_AURA_FRAME_PASTE };

/* false: a target is missing or the frame did not fit; the caller frees f
 * (rd__frame_free) either way */
bool rd__aura_frame_build(struct RdFrame *f, int what);

/* round a check's replays of it: the targets still owed their first clear
 * noted (owed: RD_MAX_TARGETS), then owed again, and with them the four the
 * frame drew into, so nothing of it is left to the game */
void rd__aura_frame_owed(uint32_t *owed);
void rd__aura_frame_restore(const uint32_t *owed);

#endif
