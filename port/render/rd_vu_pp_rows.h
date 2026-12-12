/* rd_vu_pp_rows.h: the VU pre-pass priced on the rc bench, and the content
 * key of its records (rd_vu_pp_rows.c; docs/port/RENDER_PERF_3.md, "The VU
 * pre-pass's passes").
 *
 * What the pre-pass is (rd_replay_vu.c vuPrepassRun): once a replay, before
 * list 0, every mesh, grid and particle command the native draw does not
 * take is evaluated once into the frame slot's record buffer, in two passes:
 * pass V (a draw a batch of entries: their vertices, then the sprites) and
 * pass T (the triangle stages over pass V's records).  Two passes, not one a
 * mesh: T reads V's slots, so a barrier sits between them.  Under the stores
 * (the Pixel 4 XL's mode) each pass has no attachment: nothing is loaded,
 * cleared or stored.  The draws of list 0's VU commands (vu_main_vs) read
 * their corners from that buffer (t4, a storage buffer read, not a texture
 * sample).
 *
 * The rows (the scene family; rd_bench.h PREPASS's block):
 *   off       the pre-pass off for the picture (rd__set_vu_prepass false):
 *             every VU draw evaluates its corners in its own vertex shader
 *             (exact: the pre-pass self-test compares the two byte for
 *             byte); counts the frame's VU commands drawn the old way
 *   on        the pre-pass on (the run's own); counts the commands its step 1
 *             walked (its entries: recorded, or left to the native draw)
 *   twice     the pre-pass recorded twice in the replay (its CPU steps and
 *             both passes once more; the second record the same bytes, so
 *             the picture the same; priced: what the passes cost); counts
 *             the commands walked the second time
 *   compute   the record written by compute dispatches (no render pass)
 *             where the run writes it by the vertex shaders' stores, and
 *   stores    the stores where the run writes it by compute dispatches:
 *             the other buffered way (rd_vu_record.c rd__vu_record_bench;
 *             the same bytes by the record's design); each counts the
 *             commands walked
 *   skin      where the VU skin check is on (an Adreno with a window) every
 *             skinned command is kept in the pre-pass and drawn by
 *             vu_main_vs, because the check picks its command at the draw
 *             (at most one every 100 ms); the row lifts that hold
 *             (rd__ppr_skin_free, rd_replay_vu.c vuPrepassRun's natEarly), so
 *             the native draw takes them; a command the check then picks is
 *             refused by the native draw at its draw (vuNativeHeld) and drawn
 *             by its program's own entry; the check itself runs as before.
 *             Priced (the native draw is held to its gate, not byte for
 *             byte); counts the frame's skinned commands
 * ICO_RD_PP_ROW=off|on|twice|compute|stores|skin (the tests' word, read once by
 * rd__ppr_env: rd_replay_tool's A/B; no config key) holds a row for the run.
 *
 * The content key (cut b's evidence): rd__ppr_key over a record entry's
 * inputs (its program, its VuCB constants and matrices, its FrameCB, its
 * stream's buffer, offset and size, its first vertex and count, its bones or
 * grid words): two entries with one key record the same words.  With
 * ICO_RD_PP_KEYS=path (the tests' word) each replay's keys are appended to
 * path, one line an entry (`replay R entry I key K vertices V`), so the keys
 * of two pictures can be compared (docs/port/evidence/perf/pp_keys.py). */
#ifndef PORT_RENDER_RD_VU_PP_ROWS_H
#define PORT_RENDER_RD_VU_PP_ROWS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum {
    RD_PPR_NONE = -1,
    RD_PPR_OFF = 0,
    RD_PPR_ON,
    RD_PPR_TWICE,
    RD_PPR_COMPUTE,
    RD_PPR_STORES,
    RD_PPR_SKIN,
    RD_PPR_COUNT
};

/* the row's word ("off", "on", ...), "?" past the table */
const char *rd__ppr_word(int row);
/* the row's name on the bench (the scene family; ROWS=VU_pre-pass names
 * them all) */
const char *rd__ppr_name(int row);
/* the row can run now: the pre-pass on (off, on, twice), the record by the
 * vertex shaders' stores with compute offered (compute), by compute
 * dispatches with the stores offered (stores); not while a row holds */
bool rd__ppr_can(int row);
/* the row offered in a bench whose ROWS does not name the family (the
 * default sweep): not the compute and stores rows, which switch the run's
 * record to a mode this run's start-up self-test never judged on the
 * device (on the Pixel 4 XL the compute row's record in a full sweep
 * ended in a SIGSEGV inside the Vulkan driver in two runs); they run
 * where ROWS=VU_pre-pass names them, offered first (rd_bench.c) */
bool rd__ppr_default_offer(int row);
/* the bench's rows chosen by ROWS: offered first, ahead of the variants'
 * cap (rd_bench_run.c, as TRYREV's rd__tr_first) */
void rd__ppr_first(bool first);
bool rd__ppr_first_get(void);
/* the bench's apply (row) and restore (-1); 0 when the row cannot run on
 * this device (the compute or stores row without the offer) */
int rd__ppr_force(int row);
/* the row held now (RD_PPR_NONE none) */
int rd__ppr_row(void);
/* ICO_RD_PP_ROW read once and forced (the replay tool's start) */
void rd__ppr_env(void);

/* the replay's hooks (rd_replay_vu.c rd__vu_prepass): before (the off row's
 * count over the frame's lists from list first), after the record of n
 * entries (the on, compute and stores rows' counts); true when the twice
 * row asks for the record once more (counted then by rd__ppr_again) */
struct RdFrame;
/* the frame has a mesh, grid or particle command (the rows' offer) */
bool rd__ppr_frame_has(const struct RdFrame *f);
void rd__ppr_before(const struct RdFrame *f, int first);
bool rd__ppr_after(uint32_t n);
/* the skin row holds: the skinned commands not kept in the pre-pass for the
 * skin check */
bool rd__ppr_skin_free(void);
void rd__ppr_again(uint32_t n);

/* the content key: FNV-1a 64 over parts[0..n) (sizes[k] bytes each), a
 * part's length mixed in before its bytes so moved bytes change it */
uint64_t rd__ppr_key(const void *const *parts, const size_t *sizes, uint32_t n);
/* ICO_RD_PP_KEYS: one entry's key and vertices into the replay's lines (a
 * no-op without the word) */
void rd__ppr_key_note(uint32_t replay, uint32_t entry, uint64_t key, uint32_t vertices);
bool rd__ppr_keys_on(void);

/* consecutive pictures' records: of cur[0..nc) how many keys are in
 * prev[0..np) (a multiset match: each of prev's matched once), and their
 * vertices (vc: cur's vertices) into *verts.  Pure (rd_vu_pp_rows_test) */
uint32_t rd__ppr_unchanged(const uint64_t *prev, uint32_t np, const uint64_t *cur,
                           const uint32_t *vc, uint32_t nc, uint64_t *verts);

#endif /* PORT_RENDER_RD_VU_PP_ROWS_H */
