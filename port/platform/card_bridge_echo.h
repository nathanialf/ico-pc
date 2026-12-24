/*
 * port/platform/card_bridge_echo.h
 *
 * The bridge program's own lines (card_route.h CARD_ROUTE_BRIDGE_LOG) in the
 * game's log while the game runs: what the program that carries every
 * picture to ChromeOS says (a fence that did not come, a buffer refused)
 * otherwise sits in a file of its own without a time beside it.  Read once a
 * 10 s block: only what was written since the last read, whole lines, a few
 * a block and a fixed count a run; the rest is counted, not lost in silence.
 */
#ifndef ICO_PLATFORM_CARD_BRIDGE_ECHO_H
#define ICO_PLATFORM_CARD_BRIDGE_ECHO_H

#include <stddef.h>

#define CARD_BRIDGE_ECHO_BLOCK 4 /* lines a read at most */
#define CARD_BRIDGE_ECHO_RUN 40  /* and in all; past it a count alone */

typedef struct CardBridgeEcho {
    long at;          /* the file's bytes read so far */
    unsigned written; /* lines given to the log */
    unsigned skipped; /* and those counted instead */
    char last[400];   /* a line that repeats the one before is counted too */
} CardBridgeEcho;

/* The lines path gained since the last call, each to line(); a file shorter
   than before (another bridge program began it again) from its start.  The
   program's timing lines (ScopeTimer) are its ordinary chatter: neither
   written nor counted.  When lines were counted instead, one more call to
   line() says how many (past CARD_BRIDGE_ECHO_RUN at every hundredth).  Returns the lines written. */
unsigned card_bridge_echo(CardBridgeEcho *e, const char *path, void (*line)(const char *text));

#endif
