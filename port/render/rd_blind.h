/*
 * port/render/rd_blind.h
 *
 * The renderer's switches a release candidate's blind test flips
 * (port/platform/blind_rows.h, window_blind.c; docs/port/PICTURE_GATE.md,
 * "The blind test").  Each takes the arm: -1 the player's settings again,
 * 0 arm A (the picture as it is), 1 arm B (the candidate).  Called on the
 * window's thread; the renderer reads the arm at its next present (the
 * rows below the glow's: at the next tick's first picture).  An rc build
 * alone (ICO_RC_TOOLS): a release has none of them.
 */
#ifndef PORT_RENDER_RD_BLIND_H
#define PORT_RENDER_RD_BLIND_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
/* glowhold (rd_glow_hold.c): arm A the glow's chain redrawn at every present
   (as Glow between frames: Smooth), arm B the tick's glow held between ticks
   (as Original); over Smooth's row and ICO_RD_GLOW_REDRAW while set */
void rd_glow_blind_set(int arm);
/* tweenhold (rd_tween_hold.c, rd_tween.h): arm A the shadow window drawn at
   every picture, arm B the tick's shadow levels held on the later pictures
   of a tick whose camera did not move (as ICO_RD_TWEEN_SHADOW=hold), behind
   the hold's start-up self-test; over the switch while set */
void rd_tween_hold_blind_set(int arm);
/* pairsall (rd_blind.c, rd_volume_pairs.c): arm A the shadow volumes'
   shared side quads left out where exact (the build's default), arm B every
   shared pair left out (as ICO_RD_VOLUME_PAIRS=all), behind that form's
   start-up self-test and its bound; over the switch while set */
void rd_pairsall_blind_set(int arm);
/* tweenholdany (rd_blind.c, rd_tween_hold.c): arm A as tweenhold's, arm B
   the tick's shadow levels held on every later picture of a tick, the
   camera moving or not (as ICO_RD_TWEEN_SHADOW=hold-any) */
void rd_tween_hold_any_blind_set(int arm);
/* v124pic (rd_blind.c): pairsall and tweenholdany flipped together, at the
   same picture: arm A both arms A, arm B both arms B */
void rd_v124pic_blind_set(int arm);
#endif

/* ---------------------------------------------------------------------------
 * The arms' word and its latch (rd_blind.c), in every build and dormant: an
 * rc build's switches above (all but the glow's) or the replay tool's test
 * words (ICO_RD_BLIND_TEST, rd__blind_tool_env) alone set it.
 *
 * The switches set the word on the window's thread at any moment; the
 * renderer takes it (rd__blind_latch, from rd_tween_hold.c rd__tween_frame)
 * at a tick's first picture and at a replay that is neither a picture
 * between ticks nor a keep frame's, never at a picture between ticks: a flip
 * lands at the next tick's first picture, so every picture of a tick is
 * drawn under one arm (the hold's record is its tick's first picture's,
 * drawn under the arm the tick's later pictures read).  Nothing else has to
 * be made again at a flip: the shared side quads are cut at each strip's
 * replay (rd_volume_bounds.c), the empty-prism measure and the closure are
 * taken from the strip as sent, before the cut; the hold's record is taken
 * at each tick's first picture; the paused scene's hold keys on the word
 * (rd_hold_key.c), so a flip during a pause starts a new chain.
 */
enum {
    RD_BLIND_ROW_TWEENHOLD = 0, /* tweenhold */
    RD_BLIND_ROW_PAIRSALL,      /* pairsall */
    RD_BLIND_ROW_TWEENHOLDANY,  /* tweenholdany */
    RD_BLIND_ROW_V124PIC,       /* v124pic */
    RD_BLIND_ROW_COUNT
};

/* a row's arm into the word (any thread): -1 the row's units back to none */
void rd__blind_row_set(int row, int arm);
/* the row of blind_rows.h's NAME on the renderer's side, -1 none (glowhold
   has its own switch, rd_glow_hold.c) */
int rd__blind_row_find(const char *name);
const char *rd__blind_row_name(int row);
/* the renderer's thread, between pictures: the word taken (a line when it
   changed); frame the replay's frame number */
void rd__blind_latch(uint32_t frame);
/* at a picture between ticks: the word changed since the latch is left for
   the next tick's first picture (counted, the first said) */
void rd__blind_deferred(uint32_t frame);
/* the taken arms: the shared side quads -1 none, 0 the exact form (arm A),
   1 every shared pair (arm B); the shadow levels between ticks -1 none, 0
   the window drawn (arm A), else RD_TWEEN_SHADOW_HOLD or _HOLD_ANY */
int rd__blind_pairs(void);
int rd__blind_tween(void);
/* the taken word, 0 with no arm (the paused scene's hold's key) */
uint32_t rd__blind_key(void);
/* the replay tool (rd_tween_hold.c rd__tween_tool_env, any build): its test
   words ICO_RD_BLIND_TEST=ROW:ARMS, one letter an rd_interp.c picture (A, B,
   or - for none), each set just before that picture's replay as the
   window's thread would; whether they name a row flipping the unit */
void rd__blind_tool_env(void);
void rd__blind_tool_step(void);
bool rd__blind_tool_wants_pairs(void);
bool rd__blind_tool_wants_tween(void);
/* whether the shared side quads' self-test is to run for a row whatever
   ICO_RD_VOLUME_PAIRS says: a release candidate's start (its rows may take
   the forms), the replay tool's where its test words name such a row */
bool rd__blind_asks_pairs(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_RENDER_RD_BLIND_H */
