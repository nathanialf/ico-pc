/*
 * port/platform/blind_rows.h
 *
 * The blind test's switches (docs/port/PICTURE_GATE.md, "The blind test"):
 * a release candidate's remote command `blind-ab NAME [SECONDS]` flips the
 * row NAME between its two arms while the game plays (window_blind.c), and
 * the owner says when he sees the picture change.  A row is a switch that
 * changes the picture between two forms at any present without making a
 * target again.  Its switch takes the arm: -1 the player's settings again (the
 * test's end), 0 arm A (the picture as it is), 1 arm B (the candidate); it is
 * called on the window's thread and read by the renderer at its next present.
 *
 * Adding a row is one line here: X(NAME, arm A's words, arm B's words, the
 * switch), the switch declared in a header window_blind.c includes, inside
 * #if ICO_RC_TOOLS (an rc build alone has the remote).  NAME is one word of
 * lower-case letters and digits (remote_cmd.c reads it; the host's tool
 * tools/phone_run.py sends it).  Keep each string on one line (the Android
 * compiler's -Wstring-concatenation).
 *
 * The rows after glowhold set the renderer's word (port/render/rd_blind.h),
 * taken at the next tick's first picture: each flips what its environment
 * switch flips (tweenhold ICO_RD_TWEEN_SHADOW=hold, pairsall
 * ICO_RD_VOLUME_PAIRS=all, tweenholdany ICO_RD_TWEEN_SHADOW=hold-any,
 * v124pic the last two together, at the same picture).
 */
#ifndef ICO_PLATFORM_BLIND_ROWS_H
#define ICO_PLATFORM_BLIND_ROWS_H

#define ICO_BLIND_ROWS(X)                                                                          \
    X("glowhold", "the glow's chain redrawn at every present", "the tick's glow held",             \
      rd_glow_blind_set)                                                                           \
    X("tweenhold", "the shadow window drawn at every picture",                                     \
      "the tick's shadow levels held between ticks", rd_tween_hold_blind_set)                      \
    X("pairsall", "the shadow volumes' shared side quads left out where exact",                    \
      "every shared pair of the shadow volumes' side quads left out", rd_pairsall_blind_set)       \
    X("tweenholdany", "the shadow window drawn at every picture",                                  \
      "the tick's shadow levels held between ticks, the camera moving or not",                     \
      rd_tween_hold_any_blind_set)                                                                 \
    X("v124pic", "the shared side quads left out where exact, the shadow window at every picture", \
      "every shared pair left out and the tick's shadow levels held, the camera moving or not",    \
      rd_v124pic_blind_set)

#endif /* ICO_PLATFORM_BLIND_ROWS_H */
