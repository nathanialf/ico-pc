/* rd_cost_split.h: the rc bench's rows that split list 3 (the shadow), list
 * 0 (the scene) and the glow, and the attachment traffic by pass of a timed
 * frame (port/render/rd_cost_split.c; docs/port/ANDROID_DIAGNOSTICS_BENCH.md,
 * "The cost split's rows").
 *
 * Why.  On the Pixel 4 XL (Adreno 640, SCENE 3040 x 1440, Enhanced) the
 * log's blocks give list 3 14 to 31 ms a picture, list 0 8.5 to 30 and the
 * opening's glow 11 to 34, but the log's per-piece GPU times mis-assign the
 * work on a tile-based GPU (a stamp lands inside work already queued), so
 * which part of each costs what is not known.  A bench row times a kept
 * frame with one part left out or changed against the baseline on the
 * phone itself.  The rows (each where the frame has what it acts on;
 * every one changes the picture: priced, timed only):
 *   list 3   the shadow window off (the reset, the volumes, the count, the
 *            levels and the composites NOPs: list 3's upper bound); the
 *            volumes' stencil draws not drawn (their box kept: the count
 *            then reads 0 and the composites, drawn over the box, fail
 *            their alpha test everywhere); the volumes' stencil draws under
 *            a one-pixel scissor (every vertex and draw kept, the fill left
 *            out: their cost apart from their fill); the count's pass not
 *            drawn and
 *            the levels' passes not drawn (named and fine), each at its own
 *            sites with everything else the frame does kept: the box, the
 *            stencil window's close, the shared DATE set-up, the empty
 *            composites' skip (as knock-outs both read SLOWER on the Pixel
 *            4 XL, +8.4 to +18.5 and +4.7 to +11.8 ms: the scan then saw no
 *            source, so the composites lost their box and their shared
 *            set-up and the window stayed open); the DATE snapshots' copies
 *            not drawn (each DATE draw of list 3 reads the snapshot held,
 *            SCENE's pass ended as for the copy; the snapshot path only);
 *            the three composites not drawn; SCENE's pass ended and begun
 *            once more after the composites (one end and one reload more:
 *            its delta is a reload's cost)
 *   list 0   textures trilinear (not anisotropic), bilinear (no mips),
 *            nearest (list 0's samplers alone); its alpha-tested and
 *            blended draws not drawn; its draws over a quarter of the
 *            picture not drawn; SCENE's pass ended and begun once more at
 *            the middle of list 0; and, for its alpha-tested and blended
 *            draws (every VU draw of list 0 on the committed play frames:
 *            ATST GREATER 0x60 AFAIL FB_ONLY with the Z write, some LERP
 *            As), its TESTs' alpha test off (one pass a draw, no discard),
 *            its TESTs' AFAIL made KEEP (the FB_ONLY split's failing pass,
 *            rd_pipeline.c rd__plan_screen_draw_ex's second pass, not drawn;
 *            one pass with the discard), its blending off
 *   the glow each of its passes not drawn, one row a pass (a run of the
 *            glow's commands on one target from one source: the fill and
 *            the mask of WORK2 (the bright pass), the lamps, the reduction
 *            into WORK0, the copies, the paste onto SCENE, ...), its blur
 *            pairs not drawn (all of them; each pair alone where the chain
 *            is drawn as recorded), and where the blur is drawn as two
 *            passes (rd_glow_blur.h) its across and its down pass each
 * The glow's rows keep the frame's light plan (rd_glow_light.c): the plan
 * of the last replay of the frame without a glow row in force (the
 * baseline's) is pinned while a glow row is in force, so a row leaves out
 * its own pass and nothing else.  Without the pin a row whose pass the
 * plan's scan names (the lamps' meshes, the fill, the mask, the blur, the
 * eye blur, WORK0's sprite, the paste) changed the plan itself: the lamps
 * not drawn turned a LAMPS frame DARK (none of the chain drawn: the
 * Pixel 4 XL's -18.9 ms was the whole chain, not the meshes), any other
 * pass not drawn broke the chain's known form and drew it WHOLE (the
 * mask's full-size pass and the fill's among it: the rows that came out
 * 4 to 10 ms slower).  The chain as a whole is its own row, "the glow:
 * none of it drawn (priced)": every glow command NOP, no pin.
 * A row is a knock-out of the bench's classes (rd_bench.h RD_BENCH_C_*),
 * a set of commands made NOPs before the replay (as a knock-out is:
 * every scan before the walk sees the NOPs), or a mode one site reads: the
 * extra break (rd_replay.c replayCmd), the DATE snapshot held
 * (rd_date_cut.c), list 0's sampler (rd_replay.c texSampler), the glow
 * blur's pass (rd_glow_blur.c), the count's passes (rd_shadow_one.c,
 * rd_replay.c doShadowResolve and shadowReduce), the levels' (rd_replay.c
 * doScreen, rd_shadowres.c drawPassIn), the volumes' draws (rd_replay.c
 * doShadowStripIn).  No row is offered on a start after a
 * lost one (the loss ladder, ICO_LOSS_ROW), and the row in force is put
 * back after each variant (rd_bench.c rd_bench_switches_restore).  Each
 * mode or knock logs once when it changes something: `rd: cost split:
 * <row> (the rc bench's row; replay R; reported once)`.
 *
 * Safety: every row draws through pipelines, samplers and pass kinds the
 * replay uses anyway (a sampler of the table, a pass ended and begun as any
 * break does, a snapshot left in its readable state, a pass or command not
 * drawn); none is a default, none is reachable but from the rc bench.
 *
 * The traffic: the bench arms one baseline replay of each frame
 * (rd__cost_traffic_arm); every piece of GPU work begun in it
 * (rd_perf_hooks.c: the uploads, each render pass, copy and snapshot) is
 * noted with the attachment bytes the RHI counted for its load and store
 * ops (rhi_traffic.h, RhiStats.pass*Bytes, copyTextureBytes), and the
 * bench says them once at the frame's end:
 * `bench: frame F | traffic a picture by piece (the baseline, one replay;
 * MB loaded/stored, colour then depth): 1 uploads; 2 list 0 SCENE colour
 * 0.0/16.7 depth 0.0/20.9; ...; all: loaded 54.2, stored 120.3, copied
 * 0.1`, so a reload's MB times a row's ms per MB can be worked out. */
#ifndef PORT_RENDER_RD_COST_SPLIT_H
#define PORT_RENDER_RD_COST_SPLIT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "rhi.h" /* RhiRect */

#ifdef __cplusplus
extern "C" {
#endif

struct RdBenchFrame;
struct RdFrame;

enum {
    RD_CS_KNOCK = 0,   /* classes knocked out by the bench's mask (RdCostSplitRow.classes) */
    RD_CS_CMDS,        /* the row's commands made NOPs (RdCostSplitRow.cmd) */
    RD_CS_BREAK,       /* SCENE's pass ended once more at the first draw at or after arm */
    RD_CS_DATE_HELD,   /* list 3's DATE snapshots not taken: the one held read */
    RD_CS_L0_TRI,      /* list 0's upgraded samplers trilinear, not anisotropic */
    RD_CS_L0_BI,       /* list 0's samplers bilinear on the base level */
    RD_CS_L0_NEAREST,  /* list 0's samplers nearest on the base level */
    RD_CS_BLUR_ACROSS, /* the glow blur's across pass not drawn */
    RD_CS_BLUR_DOWN,   /* the glow blur's down pass not drawn */
    /* list 0's state commands changed in the bench's copy of the frame
       (rd__cost_split_knock; the next variant's mask copies them back) */
    RD_CS_L0_ATE_OFF,    /* its TESTs' alpha test off: one pass a draw, no discard */
    RD_CS_L0_AFAIL_KEEP, /* its TESTs' AFAIL KEEP: the failing pass of a split not drawn */
    RD_CS_L0_BLEND_OFF,  /* its BLENDs' and ABEs' blending off */
    /* list 3's parts left out at their own sites, everything else the frame
       does kept (the scans, the box, the stencil window, the DATE set-ups,
       the empty composites' skip): their knock-outs made the frame slower */
    RD_CS_COUNT_OFF,   /* the shadow count's passes not drawn */
    RD_CS_LEVELS_OFF,  /* the shadow levels' passes not drawn (named and fine) */
    RD_CS_VOLUMES_OFF, /* the shadow volumes' stencil draws not drawn */
    /* the shadow volumes' stencil draws under a one-pixel scissor: their
       vertices, binning and draws kept, their fill left out (a diagnostic:
       the volumes' vertex cost apart from their fill) */
    RD_CS_VOLUMES_PIXEL,
    RD_CS_KIND_COUNT
};

#define RD_CS_ROWS 32 /* rows a frame at most (rd_bench.h RD_BENCH_S_CS0 ..) */
#define RD_CS_CMDS 96 /* commands a CMDS row at most (a row needing more is not offered) */

typedef struct RdCsCmd {
    uint8_t list;
    uint32_t index;
} RdCsCmd;

typedef struct RdCostSplitRow {
    char name[96];    /* the bench's row name */
    int kind;         /* RD_CS_* */
    uint32_t classes; /* RD_CS_KNOCK: RD_BENCH_BIT mask */
    int nCmds;        /* RD_CS_CMDS: the actions made NOPs */
    RdCsCmd cmd[RD_CS_CMDS];
    int armList; /* RD_CS_BREAK: the command the break is armed from */
    uint32_t armIndex;
    /* RD_CS_BREAK: the break's attachments (RD_CS_BREAK_OPS_*: kept as any break keeps them, or
       the second half's depth and stencil, or all three, begun DONT_CARE, or also the first
       half's depth and stencil stored DONT_CARE; rd__cost_split_break_ops) */
    uint8_t breakOps;
    uint8_t glowPin; /* a glow row: the frame's light plan pinned while in force */
} RdCostSplitRow;

/* RdCostSplitRow.breakOps: a pass boundary priced apart from the bytes it moves (the
   diagnostic rows beside "SCENE's pass ended and begun once more at its middle"; every one changes
   the picture: priced, timed only) */
enum {
    RD_CS_BREAK_OPS_KEEP = 0, /* the break loads and stores as any break does */
    RD_CS_BREAK_OPS_DS_LOAD,  /* the second half's depth and stencil not loaded */
    RD_CS_BREAK_OPS_ALL_LOAD, /* the second half's colour, depth and stencil not loaded */
    RD_CS_BREAK_OPS_DS_BOTH   /* the first half's depth and stencil not stored, nor loaded after */
};

/* rd_pass_area.c rd__pass_area_begin (every render pass, its desc filled): the break rows'
   attachments (RdCostSplitRow.breakOps) on SCENE's pass begun by the break (its loads made
   DONT_CARE, a clear kept) and, for RD_CS_BREAK_OPS_DS_BOTH, on SCENE's pass begun before the
   break's command in the replay (its depth and stencil stores made DONT_CARE); every op it changed
   counted in g_rdPerf.rowReplaced; nothing outside such a row */
struct RhiRenderPassDesc;
void rd__cost_split_break_ops(struct RhiRenderPassDesc *p, uint32_t cid);

/* The rows for frame b (classified: b->cls, b->classCount), planned anew;
   their count (0 on a start after a lost one, without a device, or for no
   row that applies) */
int rd__cost_split_plan(const struct RdBenchFrame *b);
/* the frame's base replay before the plan (rd_bench_run.c): true when the
   plan of frame b needs it (its composites on the DATE snapshot's path, the
   DATE_HELD row's premise); then rd__cost_split_base gives the snapshot
   copies that replay recorded (UINT32_MAX: not known, the row offered as
   before), read by the next plan alone */
bool rd__cost_split_wants_base(const struct RdBenchFrame *b);
void rd__cost_split_base(uint32_t dateCopies);
/* row k of the last plan, NULL past it */
const RdCostSplitRow *rd__cost_split_row(int k);
/* the rows the last plan left out (past RD_CS_ROWS, a commands row past
   RD_CS_CMDS, the glow's passes past its table): the count, *text their
   names with why (", " between them; the rc bench's frame line) */
int rd__cost_split_dropped(const char **text);
/* the row in force for the next replays (the bench: its variant), -1 none */
void rd__cost_split_force(int row);
/* the CMDS row in force: its commands of f made NOPs (f's lists are the
   bench's copy, made whole again by the next variant's mask); the count */
uint32_t rd__cost_split_knock(struct RdFrame *f);
/* rd_glow_light.c rd__glow_light_scan_end: the row in force is a glow row,
   so the frame's light plan as its last replay without one planned it is
   kept (RdCostSplitRow.glowPin) */
bool rd__cost_split_glow_pin(void);
/* a start after a lost one (ICO_LOSS_ROW): no row */
bool rd__cost_split_lost(void);

/* rd_replay.c replayCmd, at an action (not a state command) of list l,
   command i: true when the BREAK row in force ends the open pass here (the
   first draw on SCENE inside SCENE's open pass at or after its arm, not a
   DATE draw; once a replay): the caller ends the pass, and the draw begins
   it again, loaded */
bool rd__cost_split_break(int l, uint32_t i, int type, bool passOpen, uint32_t passColor,
                          uint32_t color, bool date);
/* rd_date_cut.c rd__date_snapshot before it takes a snapshot of list 3:
   true when DATE_HELD is in force and the snapshot held is readable
   (held): the caller returns it, no snapshot and no break */
bool rd__cost_split_date_held(bool held);
/* the count's sites (rd_shadow_one.c's passes, rd_replay.c's seven draws
   and box reduce): true when COUNT_OFF is in force; the caller leaves its
   pass out (its transitions, its box, the window's close and the levels'
   count bookkeeping kept) */
bool rd__cost_split_count_off(void);
/* the levels' sites: rd_replay.c doScreen with the draw's colour target
   (true only for SHADOW0, 1 or 2), rd_shadowres.c's passes with 0 (every
   one a level's): true when LEVELS_OFF is in force; the caller leaves the
   draw or pass out, the box and the chain's state kept */
bool rd__cost_split_levels_off(uint32_t color);
/* rd_replay.c doShadowStripIn after the box took the strip's vertices:
   true when VOLUMES_OFF is in force; the caller draws nothing */
bool rd__cost_split_volumes_off(void);
/* rd_replay.c doShadowStripIn after the draw's own scissor is set: true
   when VOLUMES_PIXEL is in force; the caller sets the scissor to the
   target's top-left pixel for the volumes' draws */
bool rd__cost_split_volumes_pixel(void);
/* the scissor that site sets for the volumes' draws, sc the draw's own: the
   target's top-left pixel (VOLUMES_PIXEL), or under the experiment row
   RD_TR_V124_VOL_HALF (rd_try_rows.h; rd__cost_split_volumes_pixel true
   for it too) the rectangle half sc each way, centred */
RhiRect rd__cs_vol_rect(RhiRect sc);
/* rd_replay.c texSampler: list 0's filter under an L0_* row (RdFilter
   values; mipmapped and aniso as texSampler takes them) */
void rd__cost_split_sampler(int *mag, int *min, int *mipmapped, int *aniso);
/* rd_replay.c prepareDrawEx: a list 0 draw's GS levels under L0_BI and
   L0_NEAREST 0 (the draw then takes texSampler's first level, as a texture
   without the game's levels does), else levels */
int rd__cost_split_gs_levels(int levels);
/* rd_glow_blur.c's pass: true when the row in force leaves out that pass
   (down 0 the across pass, 1 the down pass) */
bool rd__cost_split_blur_skip(int down);

/* the traffic: armed for the next replay begun (the bench), noted from
   rd_perf_hooks.c (begin, each piece, end), the line once done */
void rd__cost_traffic_arm(void);
void rd__cost_traffic_begin(void);
void rd__cost_traffic_pass(int kind, int target, int post);
void rd__cost_traffic_end(void);
/* "traffic a picture by piece ..." of the last noted replay into buf (n
   bytes), said once; 0 when none was noted since the arm.  The bench puts
   its frame's mark before it (rd_bench_run.c: the rc builds' alone hold
   the bench's line marks, tools/check_rc_text.py BENCH_MARKS) */
int rd__cost_traffic_line(char *buf, size_t n);

#ifdef __cplusplus
}
#endif

#endif
