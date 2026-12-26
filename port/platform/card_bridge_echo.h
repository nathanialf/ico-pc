/*
 * port/platform/card_bridge_echo.h
 *
 * The bridge program's own lines (card_route.h CARD_ROUTE_BRIDGE_LOG) in the
 * game's log while the game runs: what the program that carries every
 * picture to ChromeOS says (a fence that did not come, a buffer refused)
 * otherwise sits in a file of its own without a time beside it.  The file is
 * looked at every CARD_BRIDGE_ECHO_POLL_S: only what was written since the
 * last look, whole lines, each with the time it was read at (the log's own
 * seconds) and the replay finished last, a few a 10 s block and a fixed
 * count a run; the rest is counted, not lost in silence, with the times of
 * the block's first ones.  The same time goes into the program's file, a
 * line of ours after the lines it is for (CARD_BRIDGE_ECHO_MARK).
 */
#ifndef ICO_PLATFORM_CARD_BRIDGE_ECHO_H
#define ICO_PLATFORM_CARD_BRIDGE_ECHO_H

#include <stddef.h>
#include <stdint.h>

#define CARD_BRIDGE_ECHO_POLL_S 0.1
#define CARD_BRIDGE_ECHO_BLOCK 4    /* lines a block at most */
#define CARD_BRIDGE_ECHO_RUN 40     /* and in all; past it a count alone */
#define CARD_BRIDGE_ECHO_MARKS 1000 /* our lines in the program's file a run at most */
#define CARD_BRIDGE_ECHO_MARK "[ico_pc: "

typedef struct CardBridgeEcho {
    long at;            /* the file's bytes read so far */
    unsigned written;   /* lines given to the log */
    unsigned skipped;   /* and those counted instead */
    unsigned block;     /* the block's lines written */
    unsigned blockSkip; /* and counted */
    unsigned marks;     /* our lines in the program's file */
    char last[400];     /* a line that repeats the one before is counted too */
    char when[200];     /* the times of the block's counted ones, the first few */
} CardBridgeEcho;

/* The lines path gained since the last call, each to line() with " (read at
   64.2 s, after replay 1498)" behind it, now and replay the caller's; a file
   shorter than before (another bridge program began it again) from its
   start.  The program's timing lines (ScopeTimer) are its ordinary chatter:
   neither written nor counted.  Returns the lines written. */
unsigned card_bridge_echo(CardBridgeEcho *e, const char *path, double now, uint32_t replay,
                          void (*line)(const char *text));
/* The 10 s block's end: when lines were counted instead of written, one call
   to line() says how many and when they came (past CARD_BRIDGE_ECHO_RUN at
   every hundredth); the block's count starts again */
void card_bridge_echo_block(CardBridgeEcho *e, void (*line)(const char *text));

#endif
