/* rd_ledger_block.h: the models drawn in a 10 s block (issue 243: a place
 * that is slow by its scene, and nothing in the log said what was in view).
 *
 * The scene ledger (rd_ledger.h) already counts every draw recorded and
 * every draw the port's visibility test left out, by model name, over the
 * whole stage.  This is the same count over one block: the ledger now less
 * the ledger at the block before, read at the block's end alone (one pass
 * over at most RD_LEDGER_SLOTS rows).  The replay's half adds the triangles
 * of each draw it left out (its batches'), so a model recorded but
 * out of the picture is not called the largest in it.
 *
 * Counts, not times: no GPU time is measured a model.  The arithmetic is
 * pure (rd_ledger_block_diff, port/render/test/rd_ledger_block_test.c). */
#ifndef ICO_RD_LEDGER_BLOCK_H
#define ICO_RD_LEDGER_BLOCK_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_ledger.h"

#define RD_LEDGER_BLOCK_TOP 6

typedef struct RdLedgerBlockRow {
    char name[RD_LEDGER_NAME];
    double draws, tris;       /* drawn a picture: recorded less left out */
    double outDraws, outTris; /* left out a picture by the port's visibility test */
} RdLedgerBlockRow;

typedef struct RdLedgerBlock {
    bool valid;                                /* the stage was in play since the block before */
    uint32_t ticks;                            /* the game's frames recorded in the block */
    uint32_t pictures;                         /* and replayed */
    uint32_t models;                           /* the names drawn */
    double tris;                               /* all names' triangles drawn a picture */
    uint32_t n;                                /* top's rows */
    RdLedgerBlockRow top[RD_LEDGER_BLOCK_TOP]; /* the most triangles first */
} RdLedgerBlock;

/* the ledger's counts at a block's end: a row of the game's half and a row
   of the replay's keep their places while the stage lasts */
typedef struct RdLedgerMark {
    uint32_t epoch; /* the stage's (0 none) */
    uint32_t tick, pictures;
    uint32_t draws[RD_LEDGER_SLOTS];
    uint64_t tris[RD_LEDGER_SLOTS];
    uint32_t outDraws[RD_LEDGER_SLOTS];
    uint64_t outTris[RD_LEDGER_SLOTS];
} RdLedgerMark;

/* the block from the mark before, the game's half cur and the replay's rep
   (its outTris by row) now; the mark brought up to now.  A mark of another
   stage's epoch gives a block that is not valid */
void rd_ledger_block_diff(RdLedgerMark *mark, uint32_t epoch, uint32_t tick, uint32_t pictures,
                          const RdLedgerTable *cur, const RdLedgerTable *rep,
                          const uint64_t *repOutTris, RdLedgerBlock *out);

/* rd_ledger_live.c: the block since the last call (the game's thread, at
   the 10 s block's end) */
void rd_ledger_block_take(RdLedgerBlock *out);

#endif
