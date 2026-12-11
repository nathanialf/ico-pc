/*
 * port/render/rd_blind.h
 *
 * The renderer's switches a release candidate's blind test flips
 * (port/platform/blind_rows.h, window_blind.c; docs/port/PICTURE_GATE.md,
 * "The blind test").  Each takes the arm: -1 the player's settings again,
 * 0 arm A (the picture as it is), 1 arm B (the candidate).  Called on the
 * window's thread; the renderer reads the arm at its next present.  An rc
 * build alone (ICO_RC_TOOLS): a release has none of them.
 */
#ifndef PORT_RENDER_RD_BLIND_H
#define PORT_RENDER_RD_BLIND_H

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
#endif

#endif /* PORT_RENDER_RD_BLIND_H */
