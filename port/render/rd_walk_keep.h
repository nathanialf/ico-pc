/*
 * port/render/rd_walk_keep.h
 *
 * A VU draw pass's DrawCB kept across pictures by its every input word
 * (docs/port/RENDER_PERF.md "The walk's CPU", "A VU pass's DrawCB kept by
 * its inputs").
 *
 * rd_replay_vu.c fills a DrawCB for every pass of every VU draw it holds in
 * the merge's run or draws alone (rd_replay.c fillDrawCB through
 * rd__replay_fill_draw_cb): two a draw where the device has no dual-source
 * blending, about 1900 a picture in the phone's first room, of a few
 * hundred distinct states.  For the passes of the VU pixel shaders (vu_ps,
 * vu_texa_ps and their twins without the planes) over no texture or an
 * image texture (no render target, no font or sheet texture, no Full pixel
 * crop) the DrawCB is a pure function of the words below (read from the
 * code of fillDrawCB and every function it calls for such a pass), so a
 * pass whose words equal those of a DrawCB kept in the memo takes that
 * DrawCB, the counts fillDrawCB would have added, and the notes it would
 * have made (rd__fill_draw_cb_extra, run again on the kept DrawCB); any
 * other pass is filled and kept.  The key is the words themselves,
 * compared whole: no counter, epoch or serial stands for any of them.
 *
 * The DrawCB's every input word for such a pass (RdCbKey):
 *   - the state block's draw state from ALPHA to TME (RdDrawState's bytes
 *     8 to 23: the blend, COLCLAMP, TEXA, the texture function, TCC, the
 *     filters, the wrap and TME, with the bytes between them; the TEST
 *     fields and FBMSK are not read: the pass carries its own alpha test),
 *     its texture's id under TME, and TEX1's mipmap fields (tex1Lod);
 *   - under TME the texture's record: whether it exists, its kind, format,
 *     source format, pack replacement flag, GS levels, generated levels and
 *     whether it holds the GS's own levels (gsChain);
 *   - the draw's setup: textured, mipmapped, pack replacement, GS levels,
 *     the texture's TEXFMT and its size (DrawSetup tw, th);
 *   - the pass: its pixel shader, flags, modeZ, aref, FIX and the storage
 *     pass merge's Cs alone (csOnly);
 *   - the renderer's: the preset and the texture filter's upgrade.
 * Every other word fillDrawCB reads for other passes (the Full pixel
 * border's wrap of a target texture, the above-1x sprite's steps, the
 * font sheet's style, the reduction's fold) is out of the memo's reach:
 * those passes are filled every time.  The counts fillDrawCB adds for such
 * a pass (RdPerfRecord gridDraws, texaDraws) are kept with the DrawCB and
 * added again where it is taken; its once-a-run line was said when the
 * DrawCB was made.
 *
 * The start's check: the first RD_WALKKEEP_START_CHECKS DrawCBs the memo
 * would answer from the start are filled again and compared (the check
 * mode's work), whichever replays they fall in; one differing turns the
 * memo off for the run, said once with the key's words.  Under the tests' ICO_RD_WALKKEEP_SABOTAGE=1 a kept DrawCB's
 * flags word is stored with one bit flipped, which the start's check must
 * refuse (the self-test's sabotage arm).
 *
 * A debug build (no NDEBUG) cross-checks as it goes: every
 * RD_WALKKEEP_DEBUG_EVERY-th kept DrawCB is filled again and compared,
 * counted as checked (not kept) and a difference said once.
 *
 * Under the tests' ICO_RD_WALKKEEP: unset or 1 the memo; 0 every DrawCB
 * filled (still counted); check: every kept DrawCB filled again too and
 * compared, a difference counted, said once, and the filled one used.
 * ICO_RD_WALKKEEP_DROP=N (the tests' mutation): key word N cleared before
 * the look-up.  ICO_LOSS_ROW above 0: off for the start (the loss
 * ladder's rung; nothing written to the settings).  The rc bench's
 * candidate turns it off (rd__walk_keep_bench_force).
 *
 * The counts: each replay's DrawCBs asked, in the memo's reach and kept,
 * handed over at the next replay's first ask into the 10 s render CPU
 * line's clause (rd_walk_cost.h) and the run's totals
 * (rd_walk_keep_totals: rd_replay_tool --stats).  Render thread.
 */
#ifndef ICO_RENDER_RD_WALK_KEEP_H
#define ICO_RENDER_RD_WALK_KEEP_H

#include <stdbool.h>
#include <stdint.h>

#include "rd_internal.h"

struct Replay;    /* rd_replay.h */
struct DrawSetup; /* rd_replay.h */
struct IcoDrawCB; /* shader_consts.h */

/* the memo's slots (direct-mapped by the key's words) */
#define RD_WALKKEEP_SLOTS 1024u
/* the kept DrawCBs the start's check fills again */
#define RD_WALKKEEP_START_CHECKS 64u
/* a debug build (no NDEBUG) fills every this many-th kept DrawCB again and
   compares it, as the check mode does */
#define RD_WALKKEEP_DEBUG_EVERY 16u

typedef struct RdCbKey {
    uint32_t ds[4];    /* RdDrawState's bytes 8 to 23 (blend .. texEnabled) */
    uint32_t tex;      /* RdStateBlock.tex under TME, else 0 */
    uint32_t tex1Lod;  /* RdStateBlock.tex1Lod */
    uint32_t texRec;   /* under TME: 1 a record | kind << 8 | format << 16 | src << 24 */
    uint32_t texRec2;  /* under TME: replacement | gsLevels << 8 | mipLevels << 16 | chain << 24 */
    uint32_t setup;    /* textured | mipmapped << 1 | replacement << 2 */
    uint32_t gsLevels; /* DrawSetup.gsLevels */
    uint32_t tfmt;     /* DrawSetup.tfmt */
    uint32_t tw, th;   /* DrawSetup.tw, th */
    uint32_t fs;       /* the pass's pixel shader (RdDrawPass.key.fs) */
    uint32_t flags;    /* RdDrawPass.flags */
    uint32_t modeZ;    /* RdDrawPass.modeZ */
    uint32_t aref;     /* RdDrawPass.aref */
    uint32_t fix;      /* RdDrawPass.fix */
    uint32_t csOnly;   /* RdDrawPass.csOnly */
    uint32_t dev;      /* preset | filterUpgrade << 8 */
} RdCbKey;

#define RD_WALKKEEP_KEY_WORDS ((uint32_t)(sizeof(RdCbKey) / sizeof(uint32_t)))

/* the DrawCB of pass dp of a VU draw with setup ds under r->st, through the
   memo (rd__replay_fill_draw_cb where the pass is out of its reach) */
void rd__walk_keep_draw_cb(const struct Replay *r, const RdDrawPass *dp, const struct DrawSetup *ds,
                           struct IcoDrawCB *cb);
/* the key of a pass (false: one out of the memo's reach, filled every
   time) */
bool rd__walk_keep_key(const struct Replay *r, const RdDrawPass *dp, const struct DrawSetup *ds,
                       RdCbKey *k);

enum { RD_WALKKEEP_ON = 0, RD_WALKKEEP_OFF = 1, RD_WALKKEEP_CHECK = 2 };

/* the mode (ICO_RD_WALKKEEP and ICO_LOSS_ROW, read once; the start's check
   may turn it off for the run) and the tests' hooks: a mode set (-1 back
   to the env word's), key word drop (-1 none), the sabotage (the env
   word's, or 0/1), every slot forgotten and the start's check begun again */
int rd__walk_keep_mode(void);
void rd__walk_keep_set_mode(int mode);
void rd__walk_keep_set_drop(int word);
void rd__walk_keep_set_sabotage(int on);
void rd__walk_keep_forget(void);
/* the rc bench (rd_bench.c): 0 off, 1 on, -1 back to the mode's */
void rd__walk_keep_bench_force(int on);
/* on for the next ask (the mode's or the bench's) */
bool rd__walk_keep_on(void);
/* the --stats word: "on", "off", "check", "off: the start's check",
   "off: the loss ladder", "off: the bench", "on: the bench" */
const char *rd__walk_keep_tag(void);

typedef struct RdWalkKeepTotals {
    uint64_t replays;         /* replays with a DrawCB asked */
    uint64_t asked, reach;    /* DrawCBs asked, and in the memo's reach */
    uint64_t kept;            /* taken from the memo */
    uint64_t checked, differ; /* under check or the start's: kept ones filled again, differing */
} RdWalkKeepTotals;

/* the run's totals, the replay being counted handed over first */
void rd_walk_keep_totals(RdWalkKeepTotals *out);

#endif /* ICO_RENDER_RD_WALK_KEEP_H */
