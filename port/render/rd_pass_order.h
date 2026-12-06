/* rd_pass_order.h: a picture's pieces of GPU work in their order, with the median GPU time of
 * each over the replays timed piece by piece (port/render/rd_pass_order.c; docs/port/
 * RENDER_PERF_3.md, "Where the GPU's time sits by pass").
 *
 * Why.  The window's 10 s summary names the five most expensive pieces and six classes; the rc
 * bench times a picture as one span.  Neither says what share of the picture each render pass
 * takes, so whether the time sits in the passes' boundaries (a tiler's binning, loads and stores
 * per pass) or in what they draw cannot be read from the phone's own numbers.  This table lists
 * every piece (rd.h RdPerfPass: one per render pass, copy, snapshot, the present) in the order
 * the replay began them, with its median GPU time, its share of the span's median and the
 * attachment memory its passes asked for (loaded, stored, cleared).
 *
 * A piece is told apart by what it is (kind, colour target, list, effect, size, sub-step) and
 * by how many like it came before it in the same replay (the glow's chain draws several passes
 * of one size and target): the second WORK0 pass is its own row.  Its place is the mean of its
 * indices.  Pieces seen in only some replays (a pass half the pictures draw) say so.
 *
 * Two kinds of piece change their size from picture to picture: the VU pre-pass's passes (the
 * record's rows this picture fills: 1024 x usedV for pass V, 1024 x usedT for pass T) and the DATE
 * snapshot (the area it copies).  Told apart by size, each picture's sizes made pieces of their own,
 * each "in K of N": the lamps scene's two record passes a picture showed as 13 rows whose listed
 * medians summed to 7.56 ms against the 0.8 ms the two passes take a picture.  Those two kinds are
 * told apart without their size (rd_pass_order_size_free); their row gives the sizes seen as a range
 * (`record 1024x7-141`), and the occurrence keeps pass V and pass T apart.
 *
 * On a tile-based GPU a piece's stamp can land inside work already queued (the binning of the
 * pass after it, the resolve of the one before), so a piece's time is where the GPU was between
 * two stamps, not a pass's own cost alone; the table is read beside the bench's rows, which price
 * a change against the whole span.
 *
 * Users: rd_bench_run.c (the baseline's timed replays, one line a frame: `bench: frame F |
 * passes in order ...`) and the window's 10 s summary (`window: GPU passes in order: ...`).
 * Pure: no device, no renderer state (rd_pass_order_test). */
#ifndef ICO_RD_PASS_ORDER_H
#define ICO_RD_PASS_ORDER_H

#include <stddef.h>
#include <stdint.h>

#include "rd.h"

/* the distinct pieces kept and the times kept of each for its median (the first ones; later
 * replays still count toward its place, draws and bytes) */
#define RD_PASS_ORDER_MAX 64
#define RD_PASS_ORDER_SAMPLES 64

typedef struct RdPassOrderEntry {
    /* what it is (RdPerfPass's fields) and its occurrence among the like in its replay */
    uint8_t kind, target, sub, nth;
    int8_t list, post;
    uint16_t w, h;
    uint16_t wMax, hMax; /* the largest seen (w, h the smallest) where the size is not its key */
    uint32_t seen;       /* replays it was in */
    double posSum;       /* its index in each, summed */
    double draws;        /* summed */
    double kb[6];        /* colour load, colour store, depth load, depth store, cleared, copied */
    double msSum;        /* every replay's time, summed (the mean beside the median) */
    float ms[RD_PASS_ORDER_SAMPLES];
    uint32_t nms;
} RdPassOrderEntry;

typedef struct RdPassOrder {
    uint32_t replays;                  /* replays added */
    uint32_t count;                    /* entries used */
    uint32_t dropped;                  /* pieces not kept (no entry left) */
    float span[RD_PASS_ORDER_SAMPLES]; /* the replays' GPU spans (ms), the first ones */
    uint32_t nspan;
    RdPassOrderEntry e[RD_PASS_ORDER_MAX];
} RdPassOrder;

void rd_pass_order_reset(RdPassOrder *o);
/* a piece told apart without its size: the record's passes and the DATE snapshot (above) */
int rd_pass_order_size_free(int kind, int target);
/* one timed replay's pieces (rd_perf_passes_of) and its GPU span (ms; < 0 not known) */
void rd_pass_order_add(RdPassOrder *o, const RdPerfPass *p, uint32_t n, double spanMs);
/* the median of v[0..n) (0 for none); v is not changed */
double rd_pass_order_median(const float *v, uint32_t n);
/* entry indices in the picture's order (by mean place); the count written */
uint32_t rd_pass_order_sorted(const RdPassOrder *o, uint32_t *idx, uint32_t max);
/* the table as one line:
 * `N timed replays, the span's median S ms; each piece: its median GPU ms (its share of S),
 * draws, MB colour loaded/stored, depth loaded/stored, cleared: 1 uploads 0.05 (0 %); 2 list 0
 * SCENE 3042x1440 7.80 (23 %) 143 draws c 0.0/16.7 d 0.0/20.9 clr 37.6; ...; the medians summed
 * T ms`; a piece in fewer replays than all says "in K of N".  The length written, as snprintf
 * (truncated with "..." past n) */
int rd_pass_order_text(const RdPassOrder *o, char *buf, size_t n);

#endif
