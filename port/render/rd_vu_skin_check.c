/* rd_vu_skin_check.c: the skinned draws' bone-block check in the game (S2)
 * and its box check (S3) (rd_vu_skin_check.h; docs/port/VU_SKIN_CHECK.md;
 * issue 163).
 *
 * The pick (rd__vu_skin_pick, doVuDraw): on an Adreno's Vulkan device
 * with a window (rd__skin_check_default; [dev] vu_skin_check = true
 * anywhere), at most every 100 ms, the next skinned command of the replay in a round
 * robin over the replay's skinned commands (Yorda's 26 draws and Ico's are
 * all covered within a few seconds).  The CPU's side is kept then: VU
 * memory 0..35 from the payload, the stream's vertices of the draw's
 * batches (at most RD_SKIN_MAXV) from the mesh, and their positions
 * through vu1_ref's cluster program (rd__skin_reference).
 *
 * The note (rd__vu_skin_note, vuDraw after the draw, in its pass): the
 * 3,840 VuBoneCB bytes the ring holds at the draw's offset (what cbCopy
 * wrote), the draw's VuCB and group 1, its b1, b3 offsets; and the box
 * check (S3): the command drawn again right there through its own key
 * with the colour writes and the Z writes off (the fixed-function mask:
 * the key without the destination read, so GS state as shader data cannot
 * put the mask in the shader), nothing written, inside an occlusion query
 * whose scissors cover the draw's scissor less the CPU's box of its
 * vertices widened by 2 GS pixels.  Only where the box is closed (every
 * vertex in front of the eye) and the pass is an ordinary one; its
 * pipeline is compiled in the background first (no hitch).
 *
 * The end (rd__vu_skin_end, the replay after its last pass): one pass on
 * the check's own RGBA8_UINT target, three probes of the command side by
 * side, each a column of 16 texels a vertex row (vu_common.hlsli
 * vu_probe_out through FrameCB's exact-viewport form: column 16 c, row v -
 * first): (0) the draw's VuCB with ICO_VU_PROBE, the draw's group 1 and
 * the SAME VuBoneCB offset, through the vertex module the draw's key took
 * (the program entry's, the plain set's where the fallback is plain); (c1)
 * the same with the CPU's bytes at a fresh ring offset of another 4 KB page
 * phase; (c2) where robust access is on and the device offers
 * VK_EXT_pipeline_robustness, the probe pipeline with uniform-buffer
 * robustness off.  Then the target and the ring's 3,840 bytes at the
 * draw's offset copied into the slot's readback buffer.  Through an index
 * list of fields 0..2 only (GS X, Y, Z): 9 indices a vertex.
 *
 * The harvest (rd__vu_skin_harvest, rd__wait_frame): once the slot's fence
 * has let the replay go (the replay FIF - 1 later, before it writes the
 * ring), the GPU's copy and the ring as the CPU reads it now are compared
 * with the bytes kept, each probe with the CPU's positions; a wrong vertex
 * is explained by the bone address whose zero matrix gives its position
 * (rd__skin_judge).  Lines on events only (the first 8, then every 100th),
 * the counts in the 10 s block.
 *
 * The twins (issue 123: the probe above is one draw now and then, drawn
 * after the picture through a pipeline of its own, and saw nothing in a
 * run whose pictures lost Yorda's shin): where they are on
 * (rd__vu_skin_twins_on: an Adreno with a window by default, Qualcomm's
 * driver and Turnip alike; mode 2 anywhere), EVERY
 * skinned draw of the replay (up to RD_SKIN_TWINS_MAX) is drawn twice more
 * right after itself, inside its own pass, with nothing written, each in
 * an occlusion query: A with the draw's own bone offset, B with the same
 * bytes copied at note time to a fresh ring offset of another 4 KB page
 * phase (the probe's c1 block).  On a draw that reads its attachment (GS
 * state as shader data, the exact blend: the Turnip reporter's profile)
 * both go through the draw's OWN pipeline with a DrawCB whose write mask
 * (WMASK) is cleared: the shader then writes back the pixel it read
 * (gs_math.hlsli gs_dst_channel), value for value in rasterization order;
 * elsewhere through the box check's pipeline (colour and Z writes off).
 * Only Z-write-off draws take the own pipeline (its Z write cannot be
 * turned off); none in a storage, DATE, stencil or MSAA pass.  The two
 * counts are equal unless the bone read depends on the offset: "twins
 * differ" names the command, both counts and page phases, and makes the
 * command the probe's target for the next 8 replays (the targeted probe,
 * whatever the clock and the schedule).  The first failure of the run is
 * captured once (rd_vu_skin_capture.c: a sidecar, and a frame dump asked
 * of the window). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "attempt_ledger.h"
#include "rd_device_rows.h" /* rd__device_value */
#include "rd_mesh.h"
#include "rd_native.h" /* rd__native_self: the native draw's check */
#include "rd_replay.h"
#include "rd_vu_compact.h" /* rd__attempt_selftest_name */
#include "rd_vu_skin_check.h"
#include "shader_consts.h"

#include "rd_plain_ab.h" /* after rd_internal.h: rd__plain_check_again */

bool g_rdSkinArm;
bool g_rdSkinTwin;

/* the scheduled probe's interval (skInterval): 100 ms, 0 (one a replay)
 * on Turnip, ICO_RD_VU_SKIN_INTERVAL_MS over both ("off": the targeted
 * probes alone) */
#define SK_INTERVAL_MS 100.0
/* a check's probe columns: the draw's block, c1, c2, and column 3 for the
 * ring-read module (rd__vu_skin_ring_module; drawn only where it exists) */
#define SK_COLS 4u
#define SK_TWINS_MAX RD_SKIN_TWINS_MAX
#define SK_TWIN_Q0 RD_SKIN_CHECKS_ALL /* twin t's queries: SK_TWIN_Q0 + 3 t + 0, 1, 2 */
#define SK_QUERIES RD_SKIN_QUERIES
#define SK_TARGET_REPLAYS 8u /* the targeted probe after a twin event */
/* mode 2: the checks one replay holds (16 x 3 x 80 texels wide); check i's
 * box query is occlusion query i */
#define SK_CHECKS_ALL RD_SKIN_CHECKS_ALL
#define SK_INDEX_VERTS 8192u
#define SK_BONE_BYTES ((uint32_t)sizeof(IcoVuBoneCB))
#define SK_VS_COUNT 3u /* RD_VS_VU_SKIN, _SKIN_SPEC, _SKIN_DEBUG */

/* --------------------------------------------------------- the switch */

static int s_set = -1;     /* rd__vu_skin_check_set */
static int s_env = -2;     /* ICO_RD_VU_SKIN_CHECK (rd__skin_check_env); -2 not read */
static int s_dev = -1;     /* the device's default (an Adreno with a window): -1 not read */
static uint32_t s_allFrom; /* mode 2: the first skinned command of the replay checked */

/* the mode, read once a run (skMode runs for every skinned command) */
static int skMode(void)
{
    if (s_set >= 0) {
        return s_set;
    }
    if (s_env == -2) {
        s_env = rd__skin_check_env(getenv("ICO_RD_VU_SKIN_CHECK"));
    }
    if (s_dev < 0) {
        /* the device table's SKIN_CHECK_DEFAULT (the row adreno: Qualcomm's
           driver or Turnip) */
        s_dev = rd__skin_check_default(g_rd.windowed,
                                       rd__device_value(RHI_DC_SKIN_CHECK_DEFAULT) != 0, -1);
    }
    return s_env >= 0 ? s_env : s_dev;
}

void rd__vu_skin_check_set(int mode)
{
    s_set = mode < 0 ? -1 : (mode > 2 ? 2 : mode);
}

const char *rd__vu_skin_check_why(void)
{
    const int m = skMode();
    if (s_set >= 0) {
        return m ? "on by the tests' or the tool's switch"
                 : "off by the tests' or the tool's switch";
    }
    if (s_env == 0) {
        return "[dev] vu_skin_check = false (ICO_RD_VU_SKIN_CHECK=0)";
    }
    if (s_env == 2) {
        return "ICO_RD_VU_SKIN_CHECK=2: every skinned command of every replay";
    }
    if (s_env == 1) {
        return "[dev] vu_skin_check = true (ICO_RD_VU_SKIN_CHECK=1)";
    }
    if (m) {
        return rd__driver_is_turnip(rhi_limits())
                   ? "on by default on an Adreno with a window (Turnip); [dev] vu_skin_check = "
                     "false turns it off"
                   : "on by default on an Adreno with a window (Qualcomm's driver); [dev] "
                     "vu_skin_check = false turns it off";
    }
    return g_rd.windowed ? "not an Adreno: ICO_RD_VU_SKIN_CHECK=1 / [dev] vu_skin_check = true "
                           "turns it on"
                         : "off without a window: ICO_RD_VU_SKIN_CHECK=1 turns it on";
}

bool rd__vu_skin_check_on(void)
{
    return g_rd.inited && g_rd.hasDevice && rhi_backend() == RHI_BACKEND_VULKAN && skMode() != 0 &&
           !rhi_device_lost();
}

static int s_twinSet = -1; /* rd__vu_skin_twins_set */
static int s_turnip = -1;  /* the device is Turnip: -1 not read */

static bool onTurnip(void)
{
    if (s_turnip < 0) {
        s_turnip = rd__driver_is_turnip(rhi_limits()) ? 1 : 0;
    }
    return s_turnip == 1;
}

void rd__vu_skin_twins_set(int on)
{
    s_twinSet = on < 0 ? -1 : on ? 1 : 0;
}

bool rd__vu_skin_twins_on(void)
{
    const int m = skMode();
    if (m == 0) {
        return false;
    }
    if (s_twinSet >= 0) {
        return s_twinSet == 1;
    }
    /* the probe check's own default rule: an Adreno (Qualcomm's driver or
     * Turnip) with a window (rd__skin_check_default) */
    return m == 2 || (g_rd.windowed && rd__device_value(RHI_DC_SKIN_CHECK_DEFAULT) != 0);
}

uint32_t rd__vu_skin_queries(void)
{
    return rd__vu_skin_twins_on() ? SK_QUERIES : RD_SKIN_CHECKS_ALL;
}

/* the twins' thinning (rd_vu_skin_check.h RD_SKIN_THIN_REPLAYS): the
 * replays with twins read and none differing since the run's start or its
 * last twin event, whether thinned, the skinned command of the replay
 * twinned while thinned (a round robin over the last replay's count), the
 * times thinned and re-armed (the lines) */
static struct {
    uint32_t clean, at, count;
    bool thin;
    uint64_t thinned, rearmed;
    /* the careful rule (rd_vu_skin_background with a reason): thinned from
     * the start, a twin event re-arming for at most RD_SKIN_CAREFUL_REARM
     * replays (left: those still to go) and at most RD_SKIN_CAREFUL_REARMS
     * times a run (used), then the events counted while thinned (held) */
    bool careful;
    uint32_t left, used;
    uint64_t held, cRearmed, cBack;
} s_thin;

static uint32_t s_carefulRearm; /* rd__vu_skin_careful_rearm_set; 0: RD_SKIN_CAREFUL_REARM */

void rd__vu_skin_careful_rearm_set(uint32_t replays)
{
    s_carefulRearm = replays;
}

static uint32_t carefulRearm(void)
{
    return s_carefulRearm ? s_carefulRearm : RD_SKIN_CAREFUL_REARM;
}

static uint32_t s_thinAfter; /* rd__vu_skin_thin_set; 0: RD_SKIN_THIN_REPLAYS */

void rd__vu_skin_thin_set(uint32_t replays)
{
    s_thinAfter = replays;
}

uint32_t rd__vu_skin_thin_after(void)
{
    return s_thinAfter ? s_thinAfter : RD_SKIN_THIN_REPLAYS;
}

bool rd__vu_skin_thinned(void)
{
    return s_thin.thin;
}

/* the scheduled probe's interval in ms: -1 none (the targeted alone); the
 * environment's (s_intervalEnv, -3 none) read once */
static double s_interval = -2.0;

static double skInterval(void)
{
    if (s_interval <= -2.0 && s_interval > -2.5) {
        const char *e = getenv("ICO_RD_VU_SKIN_INTERVAL_MS");
        if (e && e[0]) {
            s_interval = strcmp(e, "off") == 0 ? -1.0 : strtod(e, NULL);
            s_interval = s_interval < 0.0 ? -1.0 : s_interval;
        } else {
            s_interval = -3.0;
        }
    }
    if (s_interval > -2.0) {
        return s_interval;
    }
    /* one a present on Turnip until the twins are thinned */
    return onTurnip() && !s_thin.thin ? 0.0 : SK_INTERVAL_MS;
}

/* ICO_RD_VU_SKIN_SABOTAGE=A[,ring] (tests): the bone at VU address A read
 * as zeros by the check's own probe (the draw's bytes right: a wrong
 * uniform read, H1's form), or with ",ring" zeroed in the ring after the
 * bytes were kept (the draw and the probe both read zeros: H2's form) */
static struct {
    bool read;
    uint32_t addr;
    bool ring;
    uint32_t fill; /* the ring's bone filled with: zeros, or ",nan" a NaN */
    /* rd__vu_skin_sabotage_copy (the tests): a slot's copies into its
     * readback recorded once, never again (the readback holds that
     * replay's: the stamps' "not written" form) */
    bool noCopy;
} s_sab;

void rd__vu_skin_sabotage_set(uint32_t addr)
{
    s_sab.read = true;
    s_sab.addr = addr >= 16u && addr <= 252u && (addr & 3u) == 0 ? addr : 0u;
    s_sab.ring = s_sab.addr != 0u;
    s_sab.fill = 0u;
}

void rd__vu_skin_sabotage_copy(bool on)
{
    s_sab.noCopy = on;
}

static void sabRead(void)
{
    if (s_sab.read) {
        return;
    }
    s_sab.read = true;
    const char *e = getenv("ICO_RD_VU_SKIN_SABOTAGE");
    if (!e || !e[0]) {
        return;
    }
    const unsigned long a = strtoul(e, NULL, 10);
    if (a >= 16u && a <= 252u && (a & 3u) == 0) {
        s_sab.addr = (uint32_t)a;
        /* ",nan": the ring's bone made NaN after the bytes were kept (the
         * v0.10.4 picture's form: every triangle on it dropped) */
        s_sab.fill = strstr(e, "nan") != NULL ? 0x7FC00000u : 0u;
        s_sab.ring = strstr(e, "ring") != NULL || s_sab.fill != 0u;
        rd__log("VU skin check: ICO_RD_VU_SKIN_SABOTAGE: the bone at address %u read as %s %s",
                s_sab.addr, s_sab.fill ? "NaN" : "zeros",
                s_sab.ring ? "in the ring after the draw's bytes were kept (the draw, its twin A "
                             "and the probe)"
                           : "by the check's probe of the draw's block alone");
    }
}

/* ------------------------------------------------------- the pipelines */

static struct {
    RhiShader ps; /* vu_probe_ps */
    bool psTried;
    RhiPipeline probe[SK_VS_COUNT];
    bool probeTried[SK_VS_COUNT];
    /* c2: uniform robustness off, compiled in the background */
    RhiPipelineDesc roDesc[SK_VS_COUNT];
    RhiPipeline ro[SK_VS_COUNT];
    RhiPipelineJobs *roJob;
    bool roBegun, roDone;
    /* column 3: the cluster entries' ring builds (issue 123's ladder,
     * rd_vu_bones.c), compiled in the background */
    RhiPipelineDesc rgDesc[SK_VS_COUNT];
    RhiPipeline rg[SK_VS_COUNT];
    RhiPipelineJobs *rgJob;
    bool rgBegun, rgDone;
    RhiBindGroupLayout lay[3];
    RhiBuffer idx; /* fields 0..2 of SK_INDEX_VERTS vertices: 9 indices a vertex */
    bool idxTried;
} s_p;

static uint8_t vsOf(uint32_t i)
{
    return (uint8_t)(RD_VS_VU_SKIN + i);
}

/* the module a program entry's key draws through (rd_pipeline.c
 * pipelineDesc: the fallback's, the plain set's on a device of the table) */
static RhiShader moduleOf(uint8_t vs)
{
    return g_rd.vsFallback[vs].id ? g_rd.vsFallback[vs] : g_rd.vs[vs];
}

static bool probeDesc(uint32_t i, bool robustOff, bool ring, RhiPipelineDesc *d)
{
    if (!s_p.psTried) {
        s_p.psTried = true;
        s_p.ps = rd__make_shader("vu_probe_ps");
    }
    memset(d, 0, sizeof(*d));
    /* column 3's: the cluster entry's ring build (the bones through t5) */
    d->vertex = ring ? rd__vu_bones_ring_shader(vsOf(i)) : moduleOf(vsOf(i));
    d->fragment = s_p.ps;
    if (!d->vertex.id || !d->fragment.id) {
        return false;
    }
    s_p.lay[0] = g_rd.layoutFrame;
    s_p.lay[1] = g_rd.layoutVu;
    s_p.lay[2] = g_rd.layoutTex;
    d->layouts = s_p.lay;
    d->layoutCount = 3;
    d->topology = RHI_TOPO_TRIANGLE_LIST;
    d->cullNone = true;
    d->blend[0] = (RhiBlendState){.writeMask = 0xF};
    d->colorFormats[0] = RHI_FMT_RGBA8_UINT;
    d->colorCount = 1;
    d->depthFormat = RHI_FMT_UNKNOWN;
    d->debugName = robustOff ? "rd vu skin probe (uniform robustness off)"
                   : ring    ? "rd vu skin probe (the bones through the ring)"
                             : "rd vu skin probe";
    d->uniformRobustOff = robustOff;
    return true;
}

/* the three probe pipelines at once (the start-up probe; the check's first
 * use where that did not run): false when one could not be made */
static bool probesMake(void)
{
    RhiPipelineDesc d[SK_VS_COUNT];
    RhiPipeline out[SK_VS_COUNT];
    uint32_t want[SK_VS_COUNT], n = 0;
    for (uint32_t i = 0; i < SK_VS_COUNT; i++) {
        if (s_p.probeTried[i]) {
            continue;
        }
        s_p.probeTried[i] = true;
        if (probeDesc(i, false, false, &d[n])) {
            want[n++] = i;
        }
    }
    if (n) {
        memset(out, 0, sizeof(out));
        (void)rhi_create_pipelines(d, n, out, NULL);
        for (uint32_t k = 0; k < n; k++) {
            s_p.probe[want[k]] = out[k];
        }
    }
    for (uint32_t i = 0; i < SK_VS_COUNT; i++) {
        if (!s_p.probe[i].id) {
            return false;
        }
    }
    return true;
}

/* the counts: the run's and the 10 s block's */
static struct {
    uint64_t checks, wrong, blocks, reread, box, boxOut;
    /* the lines' own budgets (the first 8, then every 100th, each): a
     * wrong check's (its mismatch and variants lines), a check whose bytes
     * differed with every vertex right, a box check's samples outside, so
     * the many blocks of an H2 run never use up a wrong check's lines */
    uint64_t wrongEvents, bytesEvents, boxEvents;
    uint64_t drawn, boxDrawn; /* the checks recorded (probed) and their box checks drawn */
    /* the twins: drawn, of them through the draw's own pipeline (its
     * attachment read), read, whose counts differed; their events' line
     * budget; the checks targeted after a twin event */
    uint64_t twinsDrawn, twinsOwn, twins, twinsDiffer, twinEvents, targeted;
    /* twin C (issue 123's ladder: the ring read in the pass): drawn, read,
     * differing from B */
    uint64_t ringDrawn, ringTwins, ringDiffer;
    /* the trace (issue 123 v0.11.3): checks whose readback was not written
     * by their replay (the clear stamp an earlier replay's or none), whose
     * ring stamp was not their replay's with the rows written; the stamp
     * lines' budget */
    uint64_t unwritten, ringOld, stampEvents;
    /* issue 123 (v0.11.7): checks skipped after a reset (rd__skin_skip),
     * their lines' budget */
    uint64_t skipped, skipEvents;
    /* checks of a command past the probe's rows (RD_SKIN_MAXV), of them
     * boxed over every batch the command draws (boxOver) */
    uint64_t past, pastBoxed;
} s_run;

static struct {
    uint64_t checks, wrong, blocks, reread, box, boxOut, c1Right, c2Right, c2Run;
    /* box checks not drawn: their pipeline not made (the background
     * compile not begun or not done: one job at a time, the memory rule),
     * of them with no slot left for the key */
    uint64_t boxNot, boxFull;
    int32_t maxRight;
    /* the twins read, whose counts differed (the first at frame
     * firstDiffer), not drawn (their pipeline not made yet) */
    uint64_t twins, twinsDiffer, twinsNot;
    uint64_t ringTwins, ringDiffer; /* twin C read, differing from B */
    uint32_t firstDiffer;
    bool anyDiffer;
    uint64_t unwritten, ringOld; /* the trace's stamps (s_run's) */
    uint64_t skipped;            /* skipped after a reset (s_run's) */
    uint64_t past, pastBoxed;    /* past the probe's rows, boxed over every batch (s_run's) */
} s_blk;

/* the box check's pipelines: the draw's key without its writes, compiled
 * in the background */
#define SK_BOX_PIPES RD_VU_SKIN_BOX_PIPES

typedef struct SkBoxPipe {
    bool used, failed;
    RdPipeKeyInt key; /* rd__pipeline_key_norm's: the pass's sample count in it */
    RhiPipelineDesc desc;
    RhiBindGroupLayout lay[4];
    RhiPipelineJobs *job;
    RhiPipeline pipe;
} SkBoxPipe;

static SkBoxPipe s_box[SK_BOX_PIPES];
/* twin C's pipelines (issue 123's ladder): the twin's key with the cluster
 * entry's ring build as its vertex module, compiled in the background */
#define SK_RING_PIPES RD_VU_SKIN_RING_PIPES
static SkBoxPipe s_rbox[SK_RING_PIPES];
static RdSkinSummary *s_collect; /* rd__vu_skin_check_frame's */

/* ----------------------------------------- the background compiles' rule
 * Issue 161's memory rule for the check's own compiles (c2's three, the
 * box check's, twin C's, column 3's): one job at a time; each begun only
 * when the window's memory function (rd.h rd_vu_skin_background:
 * diag_host.h ico_diag_background_memory, as the background finisher asks
 * it) says neither the system's low-memory signal (2: none for the run)
 * nor the free-memory floor now (1: asked again at the next check).
 * Where the start-up set stopped for memory on Qualcomm's own driver
 * (window_pipe_finish.c: that driver's compiler ran the device out of
 * memory; the window passes the reason) they are compiled carefully, not
 * left out: one at a time, each begun only above the floor and at least
 * SK_CAREFUL_GAP_MS after the last one began (issue 123's v0.11.2 run
 * stopped its set 4 MB under the floor, played with 2.2 GB free and had
 * no box check and no twins when its check failed).  Until a pipeline
 * exists its part is not drawn (the box check, c2), said once. */
#define SK_CAREFUL_GAP_MS 2000.0

/* On a tile-based phone GPU (RhiLimits.tilePhone; v0.11.4: two phones lost
 * the device in the first 3D scene on v0.11.3, cause unknown) the check
 * issues what v0.11.2's issued: no careful rule, no ring stamp (no 16 bytes
 * in the ring, no copy of them, the readback laid out as before) and the
 * probe target cleared to zero, not to the replay's stamp; the stamps'
 * checks then take every readback as its replay's.  CPU-only additions (the
 * copy search, the trace) stay.  And since issue 217 (v0.11.10) none of its
 * own pipelines is ever compiled there (the box check's, the twins', c2's,
 * column 3's: bgMay, in every mode), whatever the start-up set did: v0.11.2
 * and v0.11.4 to v0.11.9 left them out only where the start-up set stopped
 * for memory on Qualcomm's own driver, and of the Adreno 710's four runs on
 * v0.11.8 and v0.11.9 the one that kept the device was the one that stopped
 * there (none compiled, none of their draws); the three that compiled them
 * lost it in the first 3D scene.  So no box check is drawn there and a twin
 * only through the draw's own pipeline (its attachment read); the probes,
 * their readbacks and the CPU's checks stay. */
static bool skAsBefore(void)
{
    /* the device table's SKIN_AS_BEFORE (the row tile-phone: RhiLimits
       .tilePhone; none before rhi_init); valid while the ring is sized
       (rd_upload.c) and every check is drawn */
    return rd__device_value(RHI_DC_SKIN_AS_BEFORE) != 0;
}

static RdBackgroundMemoryFn s_memFn;
static char s_noBg[192]; /* why the compiles are careful (the window's reason) */
static bool s_noBgPhone; /* a tile-based phone GPU (skAsBefore): none compiled, no careful rule */
static bool s_memStop;   /* the system's signal: none for the run */
/* a tile-based phone GPU (skAsBefore): the twins thinned from the start
 * (rd_vu_skin_background), whatever the start-up set did */
static bool s_phoneThin;
static bool s_bgSaid[3];  /* the lines said: the rule, the signal, the floor */
static double s_bgLastMs; /* the careful rule's last begin */

/* the run's counts for the last-run record and the report (rd.h
 * rd_vu_skin_run_counts; read by the heartbeat's thread: relaxed atomics,
 * never reset by a renderer's restart) */
static struct {
    int on, phone;
    uint64_t checks, box, twins, begun;
} s_lr;

static void lrAdd(uint64_t *n, uint64_t d)
{
    __atomic_fetch_add(n, d, __ATOMIC_RELAXED);
}

/* the phone's rule, said once (a renderer): at the window's call where the
 * check runs, else at the first compile it holds back */
static void phoneSay(void)
{
    if (s_bgSaid[0]) {
        return;
    }
    s_bgSaid[0] = true;
    rd__log("VU skin check: its box check, its twins' pipelines and its c2 variant are not "
            "compiled in the background (%s%sa tile-based phone GPU: none, whatever the start-up "
            "set did, issue 217): the check runs without them and without column 3; its probes, "
            "readbacks and CPU checks stay",
            s_noBg, s_noBg[0] ? "; " : "");
}

void rd__vu_skin_rule_start(bool on)
{
    const bool phone = on && skAsBefore();
    __atomic_store_n(&s_lr.on, on ? 1 : 0, __ATOMIC_RELAXED);
    __atomic_store_n(&s_lr.phone, phone ? 1 : 0, __ATOMIC_RELAXED);
    ico_attempt_decide_skin_phone(on ? 1 : 0, skAsBefore() ? 1 : 0);
}

void rd_vu_skin_run_counts(RdSkinRunCounts *out)
{
    out->on = __atomic_load_n(&s_lr.on, __ATOMIC_RELAXED);
    out->phone = __atomic_load_n(&s_lr.phone, __ATOMIC_RELAXED);
    out->checks = __atomic_load_n(&s_lr.checks, __ATOMIC_RELAXED);
    out->boxDrawn = __atomic_load_n(&s_lr.box, __ATOMIC_RELAXED);
    out->twinsDrawn = __atomic_load_n(&s_lr.twins, __ATOMIC_RELAXED);
    out->pipesBegun = __atomic_load_n(&s_lr.begun, __ATOMIC_RELAXED);
}

void rd_vu_skin_background(RdBackgroundMemoryFn memory, const char *noBackground)
{
    s_memFn = memory;
    snprintf(s_noBg, sizeof(s_noBg), "%s", noBackground ? noBackground : "");
    /* issue 217: on a tile-based phone GPU none at all, with or without the
     * window's reason (the line at the window's start, with it) */
    s_noBgPhone = skAsBefore();
    if (s_noBgPhone && rd__vu_skin_check_on()) {
        phoneSay();
    }
    /* the careful rule: on a GPU-bound phone (issue 123: 26.7-28.7 of 33.3 ms
     * a picture) the twins' extra draws must not cost it time, so they
     * start thinned (one a picture, the rate they reach after
     * RD_SKIN_THIN_REPLAYS clean replays) and a twin event re-arms them for
     * a bounded stretch only (thinNote); not on a tile-based phone GPU
     * (skAsBefore: none compiled at all, the phone's thinning below) */
    const bool careful = s_noBg[0] != '\0' && !s_noBgPhone;
    if (careful && !s_thin.careful) {
        s_thin.thin = true;
        s_thin.left = 0;
    }
    s_thin.careful = careful;
    /* on a tile-based phone GPU the twins start thinned too (one skinned
     * draw a picture, the rate RD_SKIN_THIN_REPLAYS clean replays reach),
     * so a first start does not twin every skinned draw of its first 3D
     * scene for 2000 replays (issue 211's Adreno 710 lost the device there
     * on v0.11.3 with them on); a twin event re-arms them as the rule
     * above does.  Fewer draws of the shapes every start draws, nothing new
     * on the GPU (twinDraw: through the draw's own pipeline where that is
     * the twin's form; the box check's, the other form's, is never compiled
     * there: bgMay, issue 217) */
    const bool phone = skAsBefore();
    if (phone && !s_phoneThin) {
        s_thin.thin = true;
        s_thin.clean = 0;
    }
    s_phoneThin = phone;
}

static bool jobBusy(void)
{
    if (s_p.roJob || s_p.rgJob) {
        return true;
    }
    for (int i = 0; i < SK_BOX_PIPES; i++) {
        if (s_box[i].job) {
            return true;
        }
    }
    for (int i = 0; i < SK_RING_PIPES; i++) {
        if (s_rbox[i].job) {
            return true;
        }
    }
    return false;
}

/* whether a background compile may begin now (wait: the tool's and the
 * tests', taken at once: always, except on a tile-based phone GPU) */
static bool bgMay(bool wait)
{
    if (skAsBefore()) {
        /* issue 217: none on a tile-based phone GPU, in every mode (the
         * tool's and the tests' replays issue what the phone issues) */
        phoneSay();
        return false;
    }
    if (wait) {
        return true;
    }
    if (jobBusy()) {
        return false;
    }
    if (s_noBg[0]) {
        if (!s_bgSaid[0]) {
            s_bgSaid[0] = true;
            rd__log("VU skin check: its box check, its twins' pipelines and its c2 variant are "
                    "compiled carefully (%s): one at a time, each only above the free-memory "
                    "floor and %.0f s after the last; until then the check runs without them",
                    s_noBg, SK_CAREFUL_GAP_MS / 1000.0);
        }
        if (!s_memFn || (s_bgLastMs != 0.0 && rd__now_ms() - s_bgLastMs < SK_CAREFUL_GAP_MS)) {
            return false;
        }
    }
    if (s_memStop) {
        return false;
    }
    if (s_memFn) {
        char why[128] = "";
        const int m = s_memFn(why, sizeof(why));
        if (m >= 2) {
            s_memStop = true;
            if (!s_bgSaid[1]) {
                s_bgSaid[1] = true;
                rd__log("VU skin check: no background compile for the rest of the run (%s): the "
                        "box checks and the c2 variant not made yet are not drawn",
                        why);
            }
            return false;
        }
        if (m == 1) {
            if (!s_bgSaid[2]) {
                s_bgSaid[2] = true;
                rd__log("VU skin check: a background compile waits for memory (%s): the box "
                        "check or the c2 variant not made yet is not drawn until then",
                        why);
            }
            return false;
        }
    }
    if (s_noBg[0]) {
        s_bgLastMs = rd__now_ms(); /* the careful rule: the caller begins one now */
    }
    return true;
}

/* c2's pipelines: begun in the background once (bgMay); wait: the tool's
 * and the tests' (taken now) */
static void roPoll(bool wait)
{
    if (!rhi_limits()->uniformRobustOff || s_p.roDone) {
        return;
    }
    if (!s_p.roBegun) {
        if (!bgMay(wait)) {
            return;
        }
        s_p.roBegun = true;
        uint32_t n = 0;
        for (uint32_t i = 0; i < SK_VS_COUNT; i++) {
            if (!probeDesc(i, true, false, &s_p.roDesc[i])) {
                s_p.roDone = true;
                return;
            }
            n++;
        }
        s_p.roJob = rhi_create_pipelines_begin(s_p.roDesc, n, 1, true);
        lrAdd(&s_lr.begun, s_p.roJob ? n : 0u);
        if (!s_p.roJob) {
            s_p.roDone = true;
            return;
        }
    }
    if (s_p.roJob && rhi_create_pipelines_end(s_p.roJob, wait, s_p.ro, NULL, NULL)) {
        s_p.roJob = NULL;
        s_p.roDone = true;
    }
}

/* column 3's pipelines: begun in the background once (bgMay) where the
 * ring builds exist (rd__vu_bones_ring_shader); wait: taken now */
static void rgPoll(bool wait)
{
    if (s_p.rgDone) {
        return;
    }
    if (!s_p.rgBegun) {
        if (!rd__vu_bones_ring_shader(RD_VS_VU_SKIN).id || !bgMay(wait)) {
            return;
        }
        s_p.rgBegun = true;
        for (uint32_t i = 0; i < SK_VS_COUNT; i++) {
            if (!probeDesc(i, false, true, &s_p.rgDesc[i])) {
                s_p.rgDone = true;
                return;
            }
        }
        s_p.rgJob = rhi_create_pipelines_begin(s_p.rgDesc, SK_VS_COUNT, 1, true);
        lrAdd(&s_lr.begun, s_p.rgJob ? SK_VS_COUNT : 0u);
        if (!s_p.rgJob) {
            s_p.rgDone = true;
            return;
        }
    }
    if (s_p.rgJob && rhi_create_pipelines_end(s_p.rgJob, wait, s_p.rg, NULL, NULL)) {
        s_p.rgJob = NULL;
        s_p.rgDone = true;
    }
}

RhiPipeline rd__vu_skin_ring_module(uint8_t vs)
{
    if (vs < RD_VS_VU_SKIN || vs >= RD_VS_VU_SKIN + SK_VS_COUNT) {
        return (RhiPipeline){0};
    }
    /* column 3: the probe through the cluster entry's ring build
     * (rd_vu_bones.c), compiled in the background as c2's (bgMay) */
    rgPoll(skMode() == 2 || s_collect != NULL);
    return s_p.rg[vs - RD_VS_VU_SKIN];
}

static bool indexMake(void)
{
    if (s_p.idxTried) {
        return s_p.idx.id != 0;
    }
    s_p.idxTried = true;
    const uint64_t bytes = (uint64_t)SK_INDEX_VERTS * 9u * 4u;
    s_p.idx = rhi_create_buffer(
        &(RhiBufferDesc){bytes, RHI_BUF_INDEX, RHI_MEM_UPLOAD, "rd vu skin probe index"});
    uint32_t *m = s_p.idx.id ? rhi_map_buffer(s_p.idx) : NULL;
    if (!m) {
        if (s_p.idx.id) {
            rhi_destroy_buffer(s_p.idx);
        }
        s_p.idx = (RhiBuffer){0};
        return false;
    }
    /* vertex v's fields 0..2 (GS X, Y, Z): SV_VertexID (v * 16 + f) * 3 + c
     * (vu_common.hlsli vu_probe_vertex) */
    for (uint32_t v = 0; v < SK_INDEX_VERTS; v++) {
        for (uint32_t f = 0; f < 3u; f++) {
            for (uint32_t c = 0; c < 3u; c++) {
                m[(v * 3u + f) * 3u + c] = (v * ICO_VU_PROBE_FIELDS + f) * 3u + c;
            }
        }
    }
    rhi_unmap_buffer(s_p.idx);
    return true;
}

RhiPipeline rd__vu_skin_probe_pipeline(uint8_t vs, bool robustOff)
{
    if (vs < RD_VS_VU_SKIN || vs >= RD_VS_VU_SKIN + SK_VS_COUNT) {
        return (RhiPipeline){0};
    }
    const uint32_t i = (uint32_t)(vs - RD_VS_VU_SKIN);
    if (robustOff) {
        roPoll(skMode() == 2);
        return s_p.ro[i];
    }
    if (!s_p.probeTried[i]) {
        (void)probesMake();
    }
    return s_p.probe[i];
}

RhiBuffer rd__vu_skin_index_buffer(void)
{
    (void)indexMake();
    return s_p.idx;
}

static bool keyEq(const RdPipeKeyInt *a, const RdPipeKeyInt *b)
{
    return memcmp(a, b, sizeof(*a)) == 0;
}

/* the pipeline of key raw in the table tab of n (the box check's, or twin
 * C's with the cluster entry's ring build as its vertex module: ring): begun
 * in the background the first time, {0} until it is made (wait: taken now) */
static RhiPipeline tablePipe(SkBoxPipe *tab, int n, const RdPipeKeyInt *raw, bool wait, bool ring)
{
    /* the key as the pass makes it: a key checked first in an MSAA pass
     * and again in a single-sampled one (or the other way) is two
     * pipelines, as rd__get_pipeline's cache holds it (review2 S8: a
     * multisampled pipeline bound in a single-sampled pass) */
    RdPipeKeyInt norm;
    rd__pipeline_key_norm(raw, &norm);
    const RdPipeKeyInt *k = &norm;
    SkBoxPipe *e = NULL;
    for (int i = 0; i < n && !e; i++) {
        if (tab[i].used && keyEq(&tab[i].key, k)) {
            e = &tab[i];
        }
    }
    if (!e) {
        for (int i = 0; i < n && !e; i++) {
            if (!tab[i].used) {
                e = &tab[i];
            }
        }
        if (!e) {
            s_blk.boxFull += !ring; /* full: the keys after the first 16 go unchecked */
            return (RhiPipeline){0};
        }
        if (!bgMay(wait)) {
            return (RhiPipeline){0}; /* another job in flight, or the memory rule */
        }
        memset(e, 0, sizeof(*e));
        e->used = true;
        e->key = *k;
        if (!rd__pipeline_desc(raw, &e->desc, e->lay)) { /* drawKey(raw): norm's */
            e->failed = true;
            return (RhiPipeline){0};
        }
        /* the description's layouts are this entry's (pipelineDesc points
         * them at its own array: copied into e->lay above) */
        e->desc.layouts = e->lay;
        e->desc.debugName =
            ring ? "rd vu skin twin C (the bones through the ring)" : "rd vu skin box check";
        if (ring) {
            e->desc.vertex = rd__vu_bones_ring_shader(k->vs);
            if (!e->desc.vertex.id) {
                e->failed = true;
                return (RhiPipeline){0};
            }
        }
        e->job = rhi_create_pipelines_begin(&e->desc, 1, 1, true);
        if (!e->job) {
            e->pipe = rhi_create_pipeline(&e->desc);
            e->failed = !e->pipe.id;
        }
        lrAdd(&s_lr.begun, 1u); /* begun in the background, or made at once */
    }
    if (e->job && rhi_create_pipelines_end(e->job, wait, &e->pipe, NULL, NULL)) {
        e->job = NULL;
        e->failed = !e->pipe.id;
    }
    return e->pipe;
}

static RhiPipeline boxPipe(const RdPipeKeyInt *raw, bool wait)
{
    return tablePipe(s_box, SK_BOX_PIPES, raw, wait, false);
}

/* twin C's pipeline: the key with the cluster entry's ring build */
static RhiPipeline ringPipe(const RdPipeKeyInt *raw, bool wait)
{
    return tablePipe(s_rbox, SK_RING_PIPES, raw, wait, true);
}

/* the job in flight taken when done (each check: one job at a time, so
 * the next key's may begin) */
static void jobsPoll(void)
{
    for (int i = 0; i < SK_BOX_PIPES + SK_RING_PIPES; i++) {
        SkBoxPipe *e = i < SK_BOX_PIPES ? &s_box[i] : &s_rbox[i - SK_BOX_PIPES];
        if (e->job && rhi_create_pipelines_end(e->job, false, &e->pipe, NULL, NULL)) {
            e->job = NULL;
            e->failed = !e->pipe.id;
        }
    }
}

/* ------------------------------------------------------------ the checks */

typedef struct SkCheck {
    /* the command */
    uint32_t frame, list, index, meshId, meshVertices;
    char mesh[24];
    int code;
    uint8_t vs;
    uint32_t first, n; /* the probed vertices of the stream */
    /* the CPU's side */
    float mem[36][4];
    float bones[240][4]; /* the ring's bytes at the draw's offset when it was recorded */
    float (*stream)[4];  /* n * 5 qwords */
    uint32_t streamCap;
    RdSkinBatch *batches;
    uint32_t batchCount, batchCap;
    RdSkinPos *ref; /* RD_SKIN_MAXV */
    /* a command whose batches run past the probe's rows (RD_SKIN_MAXV: the
     * probe compares its first batches only): every batch it draws, for
     * the box check's box (boxOver), which must hold every vertex the
     * draw places; allN 0 when they cannot be read (no box then) */
    bool past;
    uint32_t allN, allBatchCount, allBatchCap;
    RdSkinBatch *allBatches;
    const float (*allStream)[4]; /* the mesh's stream at first: allN * 5 qwords */
    /* the draw */
    IcoVuCB vcb;
    RhiBindGroup g1;
    uint64_t dOff, bonesOff, c1Off, sabOff;
    bool c2;       /* c2 drawn */
    bool boxRun;   /* its box check drawn */
    bool boxNoDst; /* ... without the draw's destination read (its _dstatt link) */
    uint8_t boxFs; /* the key's fragment entry (rd__fs_name) */
    RhiRect box;   /* the box in texels */
    bool c3;       /* column 3 (the ring-read module) drawn */
    bool targeted; /* picked as the target of a twin event */
    /* the harvest's verdict, for the twins of the same draw: read, wrong
     * vertices, the address named, of them dropped (non-finite) */
    bool judged;
    uint32_t probeWrong, probeAddr, probeDropped;
} SkCheck;

/* a twinned draw (rd__vu_skin_note): its command, the two bone offsets,
 * the fragment entry the twins went through, whether that was the draw's
 * own pipeline (its attachment read), C drawn (the ring read, B2), and
 * the slot's check of the same draw (-1: none) */
typedef struct SkTwin {
    uint32_t frame, list, index, meshId, meshVertices;
    char mesh[24];
    uint64_t bonesOff, freshOff;
    uint8_t fs;
    bool own, c;
    bool entry; /* through the program's own entry (the draw read the pre-pass record) */
    /* A and B through the entry's ring build: the record was made by the
     * pre-pass's batch builds, which read the bones through t5 */
    bool recRing;
    /* why not the draw's own pipeline: 1 it does not read its attachment,
     * 2 it reads it but writes Z (0: own, or through the entry) */
    uint8_t notOwn;
    int32_t check;
} SkTwin;

typedef struct SkSlot {
    bool pending; /* recorded, not read yet */
    uint32_t counter, rhiSlot, ringId;
    uint32_t n, cap;
    SkCheck *checks;
    RhiTexture tex;
    RhiState texState;
    uint32_t texW, texH;
    RhiBuffer rb;
    uint64_t rbSize, rowsOff;
    uint32_t pitch;
    SkTwin twins[SK_TWINS_MAX];
    uint32_t nTwins;
    /* the backend's submissions when the slot was recorded (before its
     * replay's own submit) and the newest finished when it was read
     * (rhi_gpu_progress; 0 where it does not track them): the H2 lines'
     * "after submission N, read with M finished" (issue 123: the ring read
     * back as zeros or stale values, whose order against the GPU's work
     * these two place) */
    uint64_t submitted, readFinished;
    /* the trace (rd_vu_skin_trace.c, issue 123 v0.11.3): the ring stamp's
     * offset in the check's replay, whether a replay's copies were ever
     * recorded into this readback, and check 0's block as the last harvest
     * whose clear stamp was its own read it (the "not written again" test) */
    uint64_t stampOff;
    bool wrote;
    bool prevHas;
    uint32_t prevReplay;
    uint8_t prev[sizeof(IcoVuBoneCB)];
} SkSlot;

/* each frame slot's ring as its last replay left it (rd__vu_skin_end):
 * the bytes written and the replay, for the search of a wrong copy */
static uint64_t s_ringUsed[RHI_FRAMES_IN_FLIGHT];
static uint32_t s_ringReplay[RHI_FRAMES_IN_FLIGHT];
static RdSkinTrace s_trace;
/* the search's limit in each ring (a ring may be uncached memory on the
 * device: a read is slow; only on an event line) */
#define SK_SCAN_MAX (64ull << 20)

/* rhi_gpu_progress's submitted or finished count, 0 when not tracked */
static uint64_t gpuCount(bool finished)
{
    RhiGpuProgress gp;
    if (!rhi_gpu_progress(&gp)) {
        return 0;
    }
    return finished ? gp.finished : gp.submitted;
}

static SkSlot s_slots[RHI_FRAMES_IN_FLIGHT];

/* the newest replay whose record showed the GPU's own sign of a reset
 * (rd__vu_skin_reset_seen; 0 none) */
static uint32_t s_resetReplay;

void rd__vu_skin_reset_seen(uint32_t replay)
{
    s_resetReplay = replay; /* the records come in replay order: the newest */
}

/* the pick's state: the vertex-weighted schedule (the vertices of the
 * replay's skinned commands seen so far, the last replay's total, the
 * cursor advanced by the golden ratio of the total after each probe) */
static SkCheck *s_cur;
/* the replay whose ring was replaced in its middle: not checked further */
static uint32_t s_movedReplay;
static uint32_t s_seenReplay, s_seen;
static uint64_t s_seenV, s_lastV, s_cursorV;
static bool s_pickedThis;
static double s_lastMs;
/* the command g_rdSkinTwin was set for (rd__vu_skin_pick) */
static SkTwin s_twinCmd;

/* the targeted probe: the mesh and list of the last twin event's command
 * for the replays left */
static struct {
    uint32_t meshId, list, left;
} s_target;

/* the capture, once a run: done; wanted after a twin event whose command
 * was not probed (taken at the targeted check's harvest, or with the
 * twin's data alone after the deadline replay) */
static struct {
    bool done, want;
    uint32_t deadline;
    SkTwin twin;
    uint64_t counts[3];
} s_cap;

static bool s_boxDstSaid; /* the box check's attachment-read line, once a run */
static bool s_pastSaid;   /* the first box check of a command past the probe's rows, once a run */

static bool sayNth(uint64_t n)
{
    return n <= 8u || n % 100u == 0u;
}

/* the check's batches and buffers for n vertices and nb batches */
static bool checkReserve(SkCheck *k, uint32_t n, uint32_t nb)
{
    if (!k->ref) {
        k->ref = malloc(sizeof(RdSkinPos) * RD_SKIN_MAXV);
    }
    if (k->streamCap < n) {
        free(k->stream);
        k->stream = malloc(sizeof(float[4]) * 5u * n);
        k->streamCap = k->stream ? n : 0;
    }
    if (k->batchCap < nb) {
        free(k->batches);
        k->batches = malloc(sizeof(RdSkinBatch) * nb);
        k->batchCap = k->batches ? nb : 0;
    }
    return k->ref && k->stream && k->batches;
}

static void checkFree(SkCheck *k)
{
    free(k->stream);
    free(k->batches);
    free(k->ref);
    free(k->allBatches);
    memset(k, 0, sizeof(*k));
}

static RdSkinCase caseOf(const SkCheck *k)
{
    RdSkinCase c;
    c.code = k->code;
    c.mem = (const float (*)[4])k->mem;
    c.bones = (const float (*)[4])k->bones;
    c.stream = (const float (*)[4])k->stream;
    c.qpv = 5;
    c.batches = k->batches;
    c.batchCount = k->batchCount;
    c.count = k->n;
    return c;
}

/* the command's list and index in f */
static void cmdPlace(const RdFrame *f, const RdCmd *c, uint32_t *list, uint32_t *index)
{
    *list = *index = UINT32_MAX;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        const RdCmdList *cl = &f->lists[l];
        if (cl->count && c >= cl->cmds && c < cl->cmds + cl->count) {
            *list = (uint32_t)l;
            *index = (uint32_t)(c - cl->cmds);
            return;
        }
    }
}

/* a command whose batches run past the probe's rows (checkBuild): every
 * batch from the first to last into k's all* fields, for the box check
 * (boxOver); allN 0 when one cannot be read (a batch before the first or
 * past the stream, or the command past the index probe's vertices) */
static void allBuild(SkCheck *k, const RdMeshRec *m, const RdVuPayload *p, uint32_t first,
                     uint32_t last, bool past)
{
    k->past = past;
    k->allN = k->allBatchCount = 0;
    k->allStream = NULL;
    if (!past) {
        return;
    }
    uint32_t n = 0;
    for (uint32_t b = p->firstBatch; b < last; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        if (br->firstVertex < first ||
            (uint64_t)br->firstVertex + br->vertexCount > m->vertexCount) {
            return;
        }
        const uint32_t end = br->firstVertex - first + br->vertexCount;
        n = end > n ? end : n;
    }
    const uint32_t nb = last - p->firstBatch;
    if (n == 0 || (uint64_t)first + n > SK_INDEX_VERTS) {
        return;
    }
    if (k->allBatchCap < nb) {
        free(k->allBatches);
        k->allBatches = malloc(sizeof(RdSkinBatch) * nb);
        k->allBatchCap = k->allBatches ? nb : 0;
        if (!k->allBatches) {
            return;
        }
    }
    for (uint32_t b = 0; b < nb; b++) {
        const RdVuBatchRec *br = &m->batches[p->firstBatch + b];
        k->allBatches[b].first = br->firstVertex - first;
        k->allBatches[b].count = br->vertexCount;
    }
    k->allBatchCount = nb;
    k->allN = n;
    k->allStream = (const float (*)[4])(m->stream + (size_t)first * 5u);
}

/* the CPU's side of command c (its mesh m) into k: false when the command
 * cannot be checked (not a cluster program, a stream of another layout, a
 * range past the index list) */
static bool checkBuild(SkCheck *k, const RdFrame *f, const RdCmd *c, const RdMeshRec *m)
{
    RdVuPayload p;
    if (!f->payload || (uint64_t)c->u[1] + c->u[2] > f->payloadSize ||
        c->u[2] < sizeof(p) + sizeof(RdVuBlock)) {
        return false;
    }
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    if ((p.prog != RD_PROG_SKIN && p.prog != RD_PROG_SKIN_SPEC) || m->qwPerVertex != 5u ||
        !m->stream || !m->batches || p.firstBatch >= m->batchCount) {
        return false;
    }
    uint32_t last = p.firstBatch + p.batchCount;
    if (last > m->batchCount || p.batchCount == 0) {
        last = m->batchCount;
    }
    const uint32_t first = m->batches[p.firstBatch].firstVertex;
    uint32_t n = 0, nb = 0;
    for (uint32_t b = p.firstBatch; b < last; b++) {
        const RdVuBatchRec *br = &m->batches[b];
        if (br->firstVertex < first || br->firstVertex - first + br->vertexCount > RD_SKIN_MAXV ||
            (uint64_t)br->firstVertex + br->vertexCount > m->vertexCount) {
            break; /* the rest past the probe's rows: the draw's first batches are checked */
        }
        const uint32_t end = br->firstVertex - first + br->vertexCount;
        n = end > n ? end : n;
        nb++;
    }
    if (n == 0 || first + n > SK_INDEX_VERTS || !checkReserve(k, n, nb)) {
        return false;
    }
    k->frame = f->number;
    cmdPlace(f, c, &k->list, &k->index);
    k->meshId = c->u[0];
    k->meshVertices = m->vertexCount;
    snprintf(k->mesh, sizeof(k->mesh), "%s", m->name[0] ? m->name : "?");
    k->code = p.code;
    k->vs = p.prog == RD_PROG_SKIN ? RD_VS_VU_SKIN
            : p.code == 24         ? RD_VS_VU_SKIN_DEBUG
                                   : RD_VS_VU_SKIN_SPEC;
    k->first = first;
    k->n = n;
    memcpy(k->mem, f->payload + c->u[1] + sizeof(p), sizeof(k->mem));
    memcpy(k->stream, m->stream[(size_t)first * 5u], (size_t)n * 5u * 16u);
    k->batchCount = nb;
    for (uint32_t b = 0; b < nb; b++) {
        const RdVuBatchRec *br = &m->batches[p.firstBatch + b];
        k->batches[b].first = br->firstVertex - first;
        k->batches[b].count = br->vertexCount;
    }
    allBuild(k, m, &p, first, last, nb < last - p.firstBatch);
    k->c2 = k->boxRun = k->c3 = k->targeted = k->judged = false;
    k->probeWrong = k->probeAddr = k->probeDropped = 0;
    return true;
}

/* the twins' first draw of the run: which rule put them on and at what
 * rate (once a device) */
static bool s_twinsSaid;

static void twinsOnSay(void)
{
    if (s_twinsSaid) {
        return;
    }
    s_twinsSaid = true;
    const char *rule = s_twinSet >= 0  ? "asked (the tests' or the tool's)"
                       : skMode() == 2 ? "every command (mode 2)"
                                       : "the probe check's rule: an Adreno with a window";
    if (skMode() != 1) {
        rd__log("VU skin check: twins on (%s): every skinned draw of every replay", rule);
    } else if (s_thin.careful) {
        rd__log("VU skin check: twins on (%s) at one skinned draw a picture from the start (the "
                "careful rule: %s); a twin event twins every skinned draw for %u replays, at "
                "most %u times a run",
                rule, s_noBg, carefulRearm(), (unsigned)RD_SKIN_CAREFUL_REARMS);
    } else if (s_phoneThin) {
        rd__log("VU skin check: twins on (%s) at one skinned draw a picture from the start (a "
                "tile-based phone GPU: not every skinned draw of the first 3D scene; only through "
                "the draw's own pipeline where it reads its attachment, the box check's not "
                "compiled there); a twin event twins every skinned draw again until %u replays "
                "with none differing",
                rule, rd__vu_skin_thin_after());
    } else {
        rd__log("VU skin check: twins on (%s): every skinned draw until %u replays with none "
                "differing, then one a picture",
                rule, rd__vu_skin_thin_after());
    }
}

void rd__vu_skin_pick(const RdFrame *f, const RdCmd *c, const RdMeshRec *m)
{
    g_rdSkinArm = false;
    g_rdSkinTwin = false;
    s_cur = NULL;
    if (!f || !c || !m || !rd__vu_skin_check_on()) {
        return;
    }
    if (rd__vu_prepass_selftest_running() || rd__attempt_selftest_name() != NULL ||
        rd__native_self() != 0) {
        /* the pre-pass self-test's replays (issue 123's v0.11.0 log: its
         * skinned toy mesh twinned, armed the capture and a frame dump and
         * made a target of a mesh never seen again), and every attempt's
         * start-up check after it (the native draw's: its skinned case
         * would be held as the skin check's draw and the check count it
         * not drawn natively): neither checked nor counted, so the round
         * robin below moves with the game's replays alone */
        return;
    }
    if (s_seenReplay != g_rd.replayCounter) {
        if (s_seenReplay != 0) {
            s_lastV = s_seenV;
            /* thinned: the next skinned command of the replay in turn */
            s_thin.count = s_seen;
            s_thin.at = s_thin.count ? (s_thin.at + 1u) % s_thin.count : 0u;
        }
        s_seen = 0;
        s_seenV = 0;
        s_seenReplay = g_rd.replayCounter;
        s_pickedThis = false;
    }
    const uint32_t at = s_seen++;
    const uint64_t vBefore = s_seenV;
    s_seenV += m->vertexCount;
    SkSlot *sl = &s_slots[rd__ring_slot()];
    if (sl->pending || g_rdWin.first || rd__pipeline_gathering() || rd__vu_prepass_running() ||
        s_movedReplay == g_rd.replayCounter) {
        return; /* the slot's last check not read yet; the bisect; a naming replay */
    }
    uint32_t list, index;
    cmdPlace(f, c, &list, &index);
    /* the twins: every skinned draw of the replay (vuDraw draws it on its
     * own, out of the draw merge, and rd__vu_skin_note twins it); thinned,
     * the one whose turn it is */
    if (rd__vu_skin_twins_on() && sl->nTwins < SK_TWINS_MAX && rhi_occlusion_supported() &&
        (!s_thin.thin || at == s_thin.at)) {
        memset(&s_twinCmd, 0, sizeof(s_twinCmd));
        s_twinCmd.frame = f->number;
        s_twinCmd.list = list;
        s_twinCmd.index = index;
        s_twinCmd.meshId = c->u[0];
        s_twinCmd.meshVertices = m->vertexCount;
        snprintf(s_twinCmd.mesh, sizeof(s_twinCmd.mesh), "%s", m->name[0] ? m->name : "?");
        g_rdSkinTwin = true;
        twinsOnSay();
    }
    bool targeted = false;
    if (skMode() == 2) {
        if (at < s_allFrom || sl->n >= SK_CHECKS_ALL) {
            return;
        }
    } else {
        if (s_pickedThis || sl->n != 0) {
            return;
        }
        if (s_target.left) {
            /* a twin event's command, whatever the clock and the schedule;
             * nothing else while it is the target */
            if (c->u[0] != s_target.meshId || list != s_target.list) {
                return;
            }
            targeted = true;
        } else {
            const double iv = skInterval();
            if (iv < 0.0 || (s_lastMs != 0.0 && iv > 0.0 && rd__now_ms() - s_lastMs < iv)) {
                return;
            }
            /* vertex-weighted: the command whose vertices hold the cursor
             * (of the last replay's total), so a big mesh is probed as
             * often as its share of the skinned vertices */
            if (s_lastV != 0 && vBefore + m->vertexCount <= s_cursorV % s_lastV) {
                return;
            }
        }
    }
    if (sl->cap <= sl->n) {
        const uint32_t cap = skMode() == 2 ? SK_CHECKS_ALL : 1u;
        if (cap <= sl->n) {
            return;
        }
        SkCheck *nc = realloc(sl->checks, sizeof(SkCheck) * cap);
        if (!nc) {
            return;
        }
        memset(nc + sl->cap, 0, sizeof(SkCheck) * (cap - sl->cap));
        sl->checks = nc;
        sl->cap = cap;
    }
    SkCheck *k = &sl->checks[sl->n];
    if (!checkBuild(k, f, c, m) || !rd__vu_skin_probe_pipeline(k->vs, false).id) {
        return; /* not a check this probe can make */
    }
    k->targeted = targeted;
    s_cur = k;
    g_rdSkinArm = true;
}

/* GS 12.4 X into the target's texel column (rd_vuprepass_selftest.c
 * blockRect's mapping), the window's origin ox */
static double texelX(const RdTargetRec *t, double gx)
{
    return t->ox > 0.0f ? gx * t->sx - t->ox : gx * t->tw / t->w;
}

static double texelY(const RdTargetRec *t, double gy)
{
    return gy * t->th / t->h;
}

static RhiRect clipRect(int64_t x0, int64_t y0, int64_t x1, int64_t y1, const RhiRect *sc)
{
    const int64_t sx0 = sc->x, sy0 = sc->y, sx1 = sc->x + (int64_t)sc->w,
                  sy1 = sc->y + (int64_t)sc->h;
    x0 = x0 < sx0 ? sx0 : x0;
    y0 = y0 < sy0 ? sy0 : y0;
    x1 = x1 > sx1 ? sx1 : x1;
    y1 = y1 > sy1 ? sy1 : y1;
    if (x1 <= x0 || y1 <= y0) {
        return (RhiRect){0, 0, 0, 0};
    }
    return (RhiRect){(int32_t)x0, (int32_t)y0, (uint32_t)(x1 - x0), (uint32_t)(y1 - y0)};
}

/* a block into the ring at an offset of ua (~0ull: full) */
static uint64_t ringPut(const void *data, uint64_t size, uint64_t align)
{
    const uint64_t off = rd__ring_alloc(size, align);
    if (off != ~0ull) {
        memcpy(g_rd.ringMap[rd__ring_slot()] + off, data, size);
    }
    return off;
}

/* twin B's block and the probe's c1: the bytes at a fresh ring offset
 * whose 4 KB page phase is not the draw's (the ring is host-coherent and
 * append-only within a replay: rd_replay.c rd__ring_alloc) */
static uint64_t ringFresh(const void *bytes, uint64_t drawOff, uint64_t ua)
{
    const uint64_t base = rd__ring_alloc(SK_BONE_BYTES + 4096u + ua, ua);
    if (base == ~0ull) {
        return ~0ull;
    }
    /* half a page on where the alignment allows, else the next aligned
     * offset: never the draw's phase */
    uint64_t off = base + (ua <= 2048u ? 2048u / ua * ua : 0u);
    if (((off ^ drawOff) & 4095u) == 0u) {
        off += ua;
    }
    memcpy(g_rd.ringMap[rd__ring_slot()] + off, bytes, SK_BONE_BYTES);
    return off;
}

/* the box check's positions of a command past the probe's rows: every
 * batch it draws through vu1_ref from the draw's bytes (k->bones), into a
 * buffer of the run's (the probe's own k->ref holds its first rows only);
 * NULL when its batches could not be read (allBuild) */
static const RdSkinPos *boxOver(const SkCheck *k)
{
    static RdSkinPos *s_all;
    static uint32_t s_allCap;
    if (k->allN == 0) {
        return NULL;
    }
    if (s_allCap < k->allN) {
        free(s_all);
        s_all = malloc(sizeof(RdSkinPos) * k->allN);
        s_allCap = s_all ? k->allN : 0;
        if (!s_all) {
            return NULL;
        }
    }
    RdSkinCase c = caseOf(k);
    c.stream = k->allStream;
    c.batches = k->allBatches;
    c.batchCount = k->allBatchCount;
    c.count = k->allN;
    return rd__skin_reference(&c, 0, s_all) ? s_all : NULL;
}

/* S3, inside the draw's pass right after it */
static void boxCheck(Replay *r, const DrawSetup *ds, const RdSkinDraw *d, SkCheck *k, uint32_t at)
{
    const RdTargetRec *tc = ds->tc;
    if (!rhi_occlusion_supported() || !r->passOpen || r->passStorage || r->dateStNow || !tc ||
        !tc->w || !tc->h || d->key->gs.stencil != 0 || d->key->gs.date != RD_DATE_OFF ||
        at >= SK_CHECKS_ALL) {
        return;
    }
    /* the box over the CPU's positions: closed only when every vertex of
     * the draw's batches is in front of the eye (a clipped triangle's
     * corner behind it reaches anywhere).  The box check draws the whole
     * command, so a command past the probe's rows is boxed over every batch
     * it draws (boxOver), not the probe's first ones: their box need not
     * hold the rest (issue 163's frame on fixtures: a 1448-vertex command
     * boxed over its first 999 vertices drew a sample outside) */
    const RdSkinPos *ref = k->ref;
    uint32_t n = k->n;
    if (k->past) {
        ref = boxOver(k);
        n = k->allN;
        if (!ref) {
            return;
        }
    }
    int32_t x0 = INT32_MAX, y0 = INT32_MAX, x1 = INT32_MIN, y1 = INT32_MIN;
    for (uint32_t i = 0; i < n; i++) {
        const RdSkinPos *p = &ref[i];
        if (!p->inBatch) {
            continue;
        }
        if (!p->compared) {
            return;
        }
        x0 = p->x < x0 ? p->x : x0;
        y0 = p->y < y0 ? p->y : y0;
        x1 = p->x > x1 ? p->x : x1;
        y1 = p->y > y1 ? p->y : y1;
    }
    if (x0 > x1) {
        return;
    }
    /* GS window pixels (the frame's XYOFFSET, rd_replay.c frameRefresh),
     * widened by 2 GS pixels, rounded outward to texels */
    const double ox = 2048.0 - (double)(r->st.gsW >> 1), oy = 2048.0 - (double)(r->st.gsH >> 1);
    const double gx0 = x0 / 16.0 - ox - 2.0, gx1 = x1 / 16.0 - ox + 2.0;
    const double gy0 = y0 / 16.0 - oy - 2.0, gy1 = y1 / 16.0 - oy + 2.0;
    const int64_t bx0 = (int64_t)floor(texelX(tc, gx0)), bx1 = (int64_t)ceil(texelX(tc, gx1));
    const int64_t by0 = (int64_t)floor(texelY(tc, gy0)), by1 = (int64_t)ceil(texelY(tc, gy1));
    RhiRect sc = r->sc;
    const RhiRect all = {0, 0, tc->tw, tc->th};
    sc = clipRect(sc.x, sc.y, (int64_t)sc.x + sc.w, (int64_t)sc.y + sc.h, &all);
    const int64_t sx0 = sc.x, sy0 = sc.y, sx1 = sc.x + (int64_t)sc.w, sy1 = sc.y + (int64_t)sc.h;
    const RhiRect band[4] = {
        clipRect(sx0, sy0, bx0, sy1, &sc), /* left of the box */
        clipRect(bx1, sy0, sx1, sy1, &sc), /* right */
        clipRect(bx0, sy0, bx1, by0, &sc), /* above */
        clipRect(bx0, by1, bx1, sy1, &sc), /* below */
    };
    /* the draw's own key, nothing written: no destination read (the mask in
     * the fixed function, not in GS state as shader data), colour mask 0,
     * Z write off */
    RdPipeKeyInt key = *d->key;
    key.dst = RHI_DST_READ_NONE;
    key.gs.colorMask = 0;
    key.gs.zwrite = RD_ZWRITE_OFF;
    const RhiPipeline p = boxPipe(&key, skMode() == 2);
    if (!p.id) {
        s_blk.boxNot++;
        if (s_collect) {
            s_collect->boxNot++;
        }
        if (skAsBefore()) {
            ico_attempt_fire(ICO_ATT_SKIN_PHONE, 1u); /* issue 217's rule: none compiled */
        }
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    rd__set_pipeline(cl, p, &key);
    rd__bind_uniform(cl, 0, r->frameBG);
    const uint32_t offs[3] = {(uint32_t)d->dOff, (uint32_t)d->vOff, (uint32_t)d->bonesOff};
    rhi_cmd_set_bind_group_offsets(cl, 1, d->g1, offs, 3);
    rhi_cmd_set_bind_group(cl, 2, d->g2);
    if (d->indexBuf.id) {
        rhi_cmd_set_index_buffer(cl, d->indexBuf, d->indexOff, true);
    }
    rhi_cmd_begin_occlusion(cl, at);
    for (int i = 0; i < 4; i++) {
        if (!band[i].w || !band[i].h) {
            continue;
        }
        rhi_cmd_set_scissor(cl, &band[i]);
        if (d->indexBuf.id) {
            rhi_cmd_draw_indexed(cl, d->count, d->first, 0, 1);
        } else {
            rhi_cmd_draw(cl, d->count, d->first, 1);
        }
    }
    rhi_cmd_end_occlusion(cl, at);
    /* the draw's state back for whatever the replay records next */
    rhi_cmd_set_scissor(cl, &r->sc);
    rd__set_pipeline(cl, d->pipe, d->key);
    k->boxRun = true;
    k->boxNoDst = d->key->dst != RHI_DST_READ_NONE;
    k->boxFs = d->key->fs;
    s_run.boxDrawn++;
    lrAdd(&s_lr.box, 1u);
    if (k->past) {
        s_run.pastBoxed++;
        s_blk.pastBoxed++;
        if (s_collect) {
            s_collect->pastBoxed++;
        }
        if (!s_pastSaid) {
            /* once a run: the box of such a draw is not the probe's rows' */
            s_pastSaid = true;
            rd__log("VU skin check: frame %u command %u:%u mesh %s #%u (%u vertices): past the "
                    "probe's %u rows (it compares the first %u vertices): its box check made over "
                    "every batch the command draws (%u vertices), on the CPU",
                    k->frame, k->list, k->index, k->mesh, k->meshId, k->meshVertices,
                    (unsigned)RD_SKIN_MAXV, k->n, k->allN);
        }
    }
    if (k->boxNoDst && !s_boxDstSaid) {
        /* the deep dive's last row (the pipeline's link with its
         * attachment-read fragment shader) is not what this box sees: said
         * once, so a clean box under GS state as shader data is read as
         * the vertex placement alone */
        s_boxDstSaid = true;
        rd__log("VU skin check: the box check of a draw that reads its attachment (GS state as "
                "shader data, or the exact blend) is drawn through %s without that read (with "
                "it the write mask is the shader's and colour would be written): it checks the "
                "vertex placement through the draw's vertex module and pass, not the draw's "
                "link with its attachment-read fragment shader",
                rd__fs_name(k->boxFs));
    }
    k->box = clipRect(bx0, by0, bx1, by1, &all);
}

/* ICO_RD_VU_SKIN_SABOTAGE=A,ring (or ,nan): the bone at A in the ring at
 * off zeroed (or made NaN) after its bytes were kept */
static void sabRing(uint8_t *ring, uint64_t off)
{
    uint8_t *b = ring + off + (size_t)(s_sab.addr - 16u) * 16u;
    for (uint32_t i = 0; i < 16u; i++) {
        memcpy(b + 4u * i, &s_sab.fill, 4);
    }
}

/* The twins of a draw, inside its pass right after it: A at the draw's
 * bone offset, B at fresh (the same bytes, another page phase), each in an
 * occlusion query (twin t's SK_TWIN_Q0 + 3 t and + 1), nothing written.
 * Through the draw's own pipeline where it reads its attachment and writes
 * no Z (a DrawCB copy with the write mask cleared: the shader writes back
 * the pixel it read); else through the box check's pipeline (the key with
 * no destination read, colour mask 0, Z write off), once it is made.
 * Issue 123's ladder: C (+ 2) is the same draw through the same key with
 * the cluster entry's ring build, the bones read through t5 at the draw's
 * offset (VuCB's mark lane), once its pipeline is made (twin C's table); A
 * against B says the uniform read at the draw's offset, C against B whether
 * the ring read would clear it.  Under the ring builds ([dev] vu_bones =
 * ring) the draw's own module reads t5: B's VuCB copy carries the fresh
 * offset's index, and there is no C. */
static void twinDraw(Replay *r, const RdSkinDraw *d, SkSlot *sl, uint64_t fresh, int32_t check)
{
    const RdPipeKeyInt *dk = d->key;
    if (!rhi_occlusion_supported() || !r->passOpen || r->passStorage || r->dateStNow ||
        g_rd.passSamples > 1 || dk->gs.stencil != 0 || dk->gs.date != RD_DATE_OFF ||
        dk->dst == RHI_DST_READ_STORAGE || sl->nTwins >= SK_TWINS_MAX || fresh == ~0ull) {
        return;
    }
    const uint32_t slot = rd__ring_slot();
    /* a draw through the VU pre-pass's record (vu_main_vs: every device whose
     * self-test passed, tile-based GPUs too since v0.11.0) reads the
     * record, not its bones: its twins
     * would read the same record whatever the bone offset, so they go
     * through the program's own entry, which reads the bones at b3 and
     * ignores the record (rd_replay_vu.c vuDraw's fallback key) */
    const bool entry = dk->vs != d->vs;
    /* the pre-pass's batch builds (g_rd.vuPreBatch, every device's default
     * with the pre-pass on) read the bones through the ring (t5,
     * vu_common.hlsli ICO_VU_PRE_BATCH), not the uniform block: the twins
     * of a record draw read them the same way, through the entry's ring
     * build (the plain set's: where it cannot be made, the uniform read as
     * before), so an A/B difference is one of the read the picture took */
    const bool recRing =
        entry && g_rd.vuPreBatch && !g_rd.vuBonesRing && rd__vu_bones_ring_shader(d->vs).id != 0;
    /* thinned, the box check's pipeline (colour and Z writes off): the
     * cheap form once the run has a verdict */
    const bool own = !entry && (!s_thin.thin || s_phoneThin) &&
                     dk->dst == RHI_DST_READ_ATTACHMENT && dk->gs.zwrite == RD_ZWRITE_OFF;
    RdPipeKeyInt key = *dk;
    if (entry) {
        key.vs = d->vs;
        key.gs.program = d->prog;
    }
    RhiPipeline p = d->pipe;
    uint64_t dOff = d->dOff;
    if (own) {
        /* the draw's DrawCB with WMASK cleared (rd_dst_read.c dstPass puts
         * the mask there): every channel the read value (gs_math.hlsli
         * gs_dst_channel), UNORM8 k / 255 back as k (common.hlsli
         * gs_dst_out_reg), in rasterization order after the draw's own
         * writes: the pixel stays what the draw left */
        IcoDrawCB cb;
        memcpy(&cb, g_rd.ringMap[slot] + d->dOff, sizeof(cb));
        cb.mode[0] &= ~(15u << ICO_DF_WMASK_SHIFT);
        dOff = rd__draw_cb_offset(&cb);
        if (dOff == ~0ull) {
            return;
        }
    } else {
        key.dst = RHI_DST_READ_NONE;
        key.gs.colorMask = 0;
        key.gs.zwrite = RD_ZWRITE_OFF;
        /* taken at once in the tool's and the tests' replays (mode 2, and
         * rd__vu_skin_check_replays: each harvested at once anyway) */
        p = recRing ? ringPipe(&key, skMode() == 2 || s_collect != NULL)
                    : boxPipe(&key, skMode() == 2 || s_collect != NULL);
        if (!p.id) {
            s_blk.twinsNot++;
            if (s_collect) {
                s_collect->twinsNot++;
            }
            if (skAsBefore()) {
                ico_attempt_fire2(ICO_ATT_SKIN_PHONE, 1u); /* issue 217's rule: none compiled */
            }
            return;
        }
    }
    /* the VuCB copies the ring reads need: A's and B's under the ring
     * builds (each its block's index: the draw's VuCB may carry a merge
     * table's in that lane), C's otherwise (the draw's own block) */
    const uint64_t ua = rhi_limits()->uniformAlign ? rhi_limits()->uniformAlign : 256u;
    uint64_t vOffA = d->vOff, vOffB = d->vOff, vOffC = ~0ull;
    RhiPipeline pc = {0};
    if (g_rd.vuBonesRing || recRing) {
        IcoVuCB va, vb;
        memcpy(&va, d->vcb, sizeof(va));
        memcpy(&vb, d->vcb, sizeof(vb));
        if (!rd__vu_ring_index(d->bonesOff, SK_BONE_BYTES, &va.mark[3]) ||
            !rd__vu_ring_index(fresh, SK_BONE_BYTES, &vb.mark[3])) {
            return;
        }
        vOffA = ringPut(&va, sizeof(va), ua);
        vOffB = ringPut(&vb, sizeof(vb), ua);
        if (vOffA == ~0ull || vOffB == ~0ull) {
            return;
        }
    } else {
        pc = ringPipe(own ? dk : &key, skMode() == 2 || s_collect != NULL);
        IcoVuCB vc;
        memcpy(&vc, d->vcb, sizeof(vc));
        if (pc.id && rd__vu_ring_index(d->bonesOff, SK_BONE_BYTES, &vc.mark[3])) {
            vOffC = ringPut(&vc, sizeof(vc), ua);
        }
        if (vOffC == ~0ull) {
            pc = (RhiPipeline){0};
        }
    }
    const uint32_t t = sl->nTwins++;
    SkTwin *tw = &sl->twins[t];
    *tw = s_twinCmd;
    tw->bonesOff = d->bonesOff;
    tw->freshOff = fresh;
    tw->fs = dk->fs;
    tw->own = own;
    tw->entry = entry;
    tw->recRing = recRing;
    tw->notOwn = own || entry                         ? 0u
                 : dk->dst != RHI_DST_READ_ATTACHMENT ? 1u
                 : s_thin.thin && !s_phoneThin        ? 3u
                                                      : 2u;
    tw->c = pc.id != 0; /* C, the ring read's twin */
    tw->check = check;
    const RhiCommandList cl = rd__replay_cl();
    rd__set_pipeline(cl, p, own ? dk : &key);
    rd__bind_uniform(cl, 0, r->frameBG);
    rhi_cmd_set_bind_group(cl, 2, d->g2);
    /* the attachment read's group 3 stays as the draw bound it (the same
     * pipeline; rasterization order needs no barrier between the draws:
     * rhi.h rasterOrderAttachment) */
    if (d->indexBuf.id) {
        rhi_cmd_set_index_buffer(cl, d->indexBuf, d->indexOff, true);
    }
    rhi_cmd_set_scissor(cl, &r->sc);
    for (uint32_t q = 0; q < 3u; q++) {
        if (q == 2u) {
            if (!pc.id) {
                break;
            }
            /* C: the same key through the ring build (the same group 3 where
             * it is the draw's own: the same layouts) */
            rd__set_pipeline(cl, pc, own ? dk : &key);
        }
        const uint64_t vq = q == 0 ? vOffA : q == 1 ? vOffB : vOffC;
        const uint32_t offs[3] = {(uint32_t)dOff, (uint32_t)vq,
                                  (uint32_t)(q == 1 ? fresh : d->bonesOff)};
        rhi_cmd_set_bind_group_offsets(cl, 1, d->g1, offs, 3);
        rhi_cmd_begin_occlusion(cl, SK_TWIN_Q0 + 3u * t + q);
        if (d->indexBuf.id) {
            rhi_cmd_draw_indexed(cl, d->count, d->first, 0, 1);
        } else {
            rhi_cmd_draw(cl, d->count, d->first, 1);
        }
        rhi_cmd_end_occlusion(cl, SK_TWIN_Q0 + 3u * t + q);
        /* the check's cost on the VU line (9 invocations a triangle: the
         * entry's own vertex shader, never the record) */
        g_rdPerf.skinTwinDraws++;
        g_rdPerf.skinTwinInvocations += d->count / 3u * 9u;
    }
    /* the draw's state back for whatever the replay records next */
    const uint32_t back[3] = {(uint32_t)d->dOff, (uint32_t)d->vOff, (uint32_t)d->bonesOff};
    rhi_cmd_set_bind_group_offsets(cl, 1, d->g1, back, 3);
    if (!own || pc.id) {
        rd__set_pipeline(cl, d->pipe, dk);
    }
    s_run.twinsDrawn++;
    lrAdd(&s_lr.twins, 1u);
    s_run.twinsOwn += own;
    s_run.ringDrawn += pc.id != 0;
}

void rd__vu_skin_note(Replay *r, const DrawSetup *ds, const RdSkinDraw *d)
{
    const bool arm = g_rdSkinArm;
    /* a twin only of a cluster program's draw (an arm left by a skinned
     * command that drew nothing never twins another program's draw) */
    const bool twin =
        g_rdSkinTwin && d && d->vs >= RD_VS_VU_SKIN && d->vs < RD_VS_VU_SKIN + SK_VS_COUNT;
    g_rdSkinArm = false;
    g_rdSkinTwin = false;
    SkCheck *k = s_cur;
    s_cur = NULL;
    const uint32_t slot = rd__ring_slot();
    SkSlot *sl = &s_slots[slot];
    /* a draw through a merge build's table reads VuCB and its bones through
     * that table, not the b3 offset: neither checked nor twinned */
    if (!d || (g_rd.vuMerge && g_rd.vsMerge[d->vs].id)) {
        return;
    }
    uint8_t *ring = g_rd.ringMap[slot];
    if (!ring || d->bonesOff + SK_BONE_BYTES > g_rd.ringCap[slot] || !d->g1.id) {
        return;
    }
    sabRead();
    bool check = arm && k && sl->n < sl->cap && k == &sl->checks[sl->n] && d->vs == k->vs;
    if (check) {
        memcpy(k->bones, ring + d->bonesOff, SK_BONE_BYTES);
        /* the CPU's positions from the bytes the draw's block holds */
        const RdSkinCase kc = caseOf(k);
        check = rd__skin_reference(&kc, 0, k->ref);
    }
    if (!check && !twin) {
        return;
    }
    /* twin B's block and the probe's c1: the bytes as the draw's block
     * holds them now, before anything below writes the ring */
    const uint64_t ua = rhi_limits()->uniformAlign ? rhi_limits()->uniformAlign : 256u;
    const uint64_t fresh = ringFresh(ring + d->bonesOff, d->bonesOff, ua);
    if (check) {
        /* the trace: the block checked, so a later wrong copy holding it is
         * named (rd_vu_skin_trace.c; from the cached copy, not the ring) */
        RdSkinTraceEntry te;
        memset(&te, 0, sizeof(te));
        te.hash = rd__skin_block_hash(k->bones, SK_BONE_BYTES);
        te.off = d->bonesOff;
        te.replay = g_rd.replayCounter;
        te.slot = slot;
        te.meshId = k->meshId;
        te.list = k->list;
        te.index = k->index;
        memcpy(te.mesh, k->mesh, sizeof(te.mesh));
        rd__skin_trace_note(&s_trace, &te);
        memcpy(&k->vcb, d->vcb, sizeof(k->vcb));
        k->g1 = d->g1;
        k->dOff = d->dOff;
        k->bonesOff = d->bonesOff;
        k->sabOff = d->bonesOff;
        k->c1Off = fresh;
    }
    if (s_sab.addr && s_sab.ring) {
        /* H2's form: the bytes under the GPU are not the ones kept (the
         * draw, its twin A and the probe's column 0 read them) */
        sabRing(g_rd.ringMap[slot], d->bonesOff);
    }
    if (twin) {
        twinDraw(r, d, sl, fresh, check ? (int32_t)sl->n : -1);
    }
    if (check) {
        s_run.past += k->past;
        s_blk.past += k->past;
        if (s_collect) {
            s_collect->past += k->past;
        }
        boxCheck(r, ds, d, k, sl->n);
        sl->n++;
        s_pickedThis = true;
    }
}

uint64_t rd__vu_skin_ring_bytes(void)
{
    if (!rd__vu_skin_check_on()) {
        return 0;
    }
    const uint64_t ua = rhi_limits()->uniformAlign ? rhi_limits()->uniformAlign : 256u;
    /* a check: a FrameCB and a VuCB (the column's block's ring index in its
     * mark lane) a column, the draw's VuCB, c1's and H1's blocks */
    const uint64_t one = SK_COLS * (sizeof(IcoFrameCB) + ua) +
                         (SK_COLS + 1u) * (sizeof(IcoVuCB) + ua) +
                         2u * (SK_BONE_BYTES + 4096u + ua);
    /* each twin: B's block at a fresh page phase, its own DrawCB copy (the
     * write mask cleared), the VuCB copies the ring reads need (A's and B's
     * under the ring builds, C's otherwise) */
    const uint64_t twin =
        SK_BONE_BYTES + 4096u + ua + sizeof(IcoDrawCB) + ua + 2u * (sizeof(IcoVuCB) + ua);
    /* the ring stamp (rd_vu_skin_trace.c): one a replay (none on a phone,
       skAsBefore) */
    return (skMode() == 2 ? SK_CHECKS_ALL : 1u) * one +
           (rd__vu_skin_twins_on() ? SK_TWINS_MAX * twin : 0u) + 4096u +
           (skAsBefore() ? 0u : sizeof(RdSkinRingStamp) + 16u);
}

/* the slot's target and readback buffer for cols columns of RD_SKIN_MAXV
 * rows and n bone blocks, the ring stamp after them (rd_vu_skin_trace.c) */
static bool slotEnsure(SkSlot *sl, uint32_t cols, uint32_t n)
{
    const uint32_t w = ICO_VU_PROBE_FIELDS * cols, h = RD_SKIN_MAXV;
    const RhiLimits *lim = rhi_limits();
    const uint32_t a = lim->copyRowPitchAlign ? lim->copyRowPitchAlign : 1u;
    const uint32_t pitch = (w * 4u + a - 1u) / a * a;
    const uint64_t stampBytes = skAsBefore() ? 0u : sizeof(RdSkinRingStamp);
    const uint64_t rowsOff = ((uint64_t)n * SK_BONE_BYTES + stampBytes + 255u) & ~(uint64_t)255u;
    const uint64_t need = rowsOff + (uint64_t)pitch * h;
    if (sl->tex.id && sl->texW >= w && sl->rb.id && sl->rbSize >= need && sl->pitch == pitch) {
        sl->rowsOff = rowsOff;
        return true;
    }
    if (sl->tex.id) {
        rhi_destroy_texture(sl->tex);
    }
    if (sl->rb.id) {
        rhi_destroy_buffer(sl->rb);
    }
    sl->wrote = false; /* a new readback: nothing of an earlier replay in it */
    sl->prevHas = false;
    sl->tex = rhi_create_texture(&(RhiTextureDesc){w, h, 1, RHI_FMT_RGBA8_UINT,
                                                   RHI_TEX_RENDER_TARGET | RHI_TEX_COPY_SRC,
                                                   "rd vu skin probe", 0});
    sl->texState = RHI_STATE_UNDEFINED;
    sl->rb = rhi_create_buffer(&(RhiBufferDesc){need, RHI_BUF_COPY_DST | RHI_BUF_READBACK,
                                                RHI_MEM_READBACK, "rd vu skin probe readback"});
    if (!sl->tex.id || !sl->rb.id) {
        if (sl->tex.id) {
            rhi_destroy_texture(sl->tex);
        }
        if (sl->rb.id) {
            rhi_destroy_buffer(sl->rb);
        }
        sl->tex = (RhiTexture){0};
        sl->rb = (RhiBuffer){0};
        sl->texW = sl->texH = 0;
        sl->rbSize = 0;
        return false;
    }
    sl->texW = w;
    sl->texH = h;
    sl->pitch = pitch;
    sl->rbSize = need;
    sl->rowsOff = rowsOff;
    return true;
}

void rd__vu_skin_ring_moved(void)
{
    SkSlot *sl = &s_slots[rd__ring_slot()];
    s_movedReplay = g_rd.replayCounter;
    s_cur = NULL;
    g_rdSkinArm = g_rdSkinTwin = false;
    if (!sl->pending) {
        sl->n = 0;
        sl->nTwins = 0;
    }
}

void rd__vu_skin_end(void)
{
    /* the replay's end, outside every pass (rd_replay.c replayFrame): the
       in-play record check's second read first (rd_plain_ab.h) */
    rd__plain_check_again(rd__replay_cl());
    g_rdSkinArm = false;
    s_cur = NULL;
    g_rdSkinTwin = false;
    const uint32_t slot = rd__ring_slot();
    SkSlot *sl = &s_slots[slot];
    /* the bytes this replay wrote into the slot's ring so far (an empty
     * allocation returns the ring's offset) and the replay: the search of
     * a wrong copy reads the ring as this left it (rd_vu_skin_trace.c) */
    s_ringUsed[slot] = rd__ring_alloc(0, 1);
    s_ringUsed[slot] = s_ringUsed[slot] == ~0ull ? 0u : s_ringUsed[slot];
    s_ringReplay[slot] = g_rd.replayCounter;
    if (s_target.left) {
        s_target.left--; /* the targeted probe's replays */
    }
    if (sl->pending || (sl->n == 0 && sl->nTwins == 0)) {
        return;
    }
    const uint32_t n = sl->n;
    if (n == 0) {
        /* the twins alone: their queries read with the slot */
        sl->pending = true;
        sl->counter = g_rd.replayCounter;
        sl->rhiSlot = rhi_frame_slot();
        sl->ringId = g_rd.ring[slot].id;
        sl->submitted = gpuCount(false);
        return;
    }
    const RhiCommandList cl = rd__replay_cl();
    const uint64_t ua = rhi_limits()->uniformAlign ? rhi_limits()->uniformAlign : 256u;
    if (!cl.id || !indexMake() || !slotEnsure(sl, n * SK_COLS, n)) {
        sl->n = 0;
        sl->nTwins = 0;
        return;
    }
    jobsPoll();
    roPoll(skMode() == 2);
    RhiBinding fb;
    memset(&fb, 0, sizeof(fb));
    fb.slot = 0;
    fb.type = RHI_BIND_UNIFORM_BUFFER_DYNAMIC;
    fb.buffer = g_rd.ring[slot];
    fb.offset = 0;
    fb.size = sizeof(IcoFrameCB);
    const RhiBindGroup g0 = rd__replay_bind_group(g_rd.layoutFrame, &fb, 1);
    const RhiBindGroup g2 =
        rd__tex_group(g_rd.dummy, rd__sampler(RD_FILTER_NEAREST, RD_FILTER_NEAREST, RD_WRAP_CLAMP,
                                              RD_WRAP_CLAMP));
    if (!g0.id || !g2.id) {
        sl->n = 0;
        sl->nTwins = 0;
        return;
    }
    /* each check's blocks first: c1's bytes, the probe's VuCBs, its FrameCBs */
    uint64_t vOff[SK_CHECKS_ALL][SK_COLS], fOff[SK_CHECKS_ALL][SK_COLS];
    bool index3[SK_CHECKS_ALL] = {false}; /* column 3's block has a ring index */
    bool ok = true;
    for (uint32_t i = 0; i < n && ok; i++) {
        SkCheck *k = &sl->checks[i];
        /* c1's block is twin B's, put at the note (rd__vu_skin_note) */
        if (s_sab.addr && !s_sab.ring) {
            /* H1's form: the draw's block right, the probe's read wrong */
            float b[240][4];
            memcpy(b, k->bones, sizeof(b));
            memset(b[s_sab.addr - 16u], 0, 64);
            k->sabOff = ringPut(b, SK_BONE_BYTES, ua);
        }
        for (uint32_t c = 0; c < SK_COLS; c++) {
            /* the column's VuCB: the probe flag, and in the mark lane the
             * ring index of the block the column reads (the ring builds read
             * the bones there, issue 123's ladder: column 3, and every column
             * under [dev] vu_bones = ring; no cbuffer build reads the lane) */
            IcoVuCB v = k->vcb;
            v.draw[2] |= ICO_VU_PROBE;
            const uint64_t bones = c == 0 ? k->sabOff : c == 1 ? k->c1Off : k->bonesOff;
            const bool indexed = rd__vu_ring_index(bones, SK_BONE_BYTES, &v.mark[3]);
            if (c == 3u) {
                index3[i] = indexed; /* none: column 3 not drawn */
            }
            vOff[i][c] = ringPut(&v, sizeof(v), ua);
            ok = ok && vOff[i][c] != ~0ull;
            IcoFrameCB fc;
            memset(&fc, 0, sizeof(fc));
            fc.target[0] = (float)sl->texW;
            fc.target[1] = (float)sl->texH;
            fc.target[2] = 1.0f / (float)sl->texW;
            fc.target[3] = 1.0f / (float)sl->texH;
            fc.frame[0] = 1.0f;
            /* the exact viewport's form of vu_probe_out: texel (16 col + field,
             * vertex - first) of the whole target */
            fc.vp[0] = 2.0f / (float)sl->texW;
            fc.vp[1] = 2.0f / (float)sl->texH;
            fc.misc[2] = 1.0f;
            fc.misc[3] = 1.0f;
            fc.vpo[0] = (float)(ICO_VU_PROBE_FIELDS * (i * SK_COLS + c));
            fc.vpo[1] = -(float)k->first;
            fOff[i][c] = ringPut(&fc, sizeof(fc), ua);
            ok = ok && fOff[i][c] != ~0ull;
        }
        ok = ok && k->c1Off != ~0ull && k->sabOff != ~0ull;
    }
    /* the ring stamp (rd_vu_skin_trace.c): written last into the ring and
     * copied last into the readback, so the harvest names the replay whose
     * ring the GPU read */
    const bool asBefore = skAsBefore(); /* no stamps on a phone */
    const RdSkinRingStamp stamp = {RD_SKIN_RING_STAMP_MAGIC, g_rd.replayCounter, slot,
                                   g_rd.ring[slot].id};
    sl->stampOff = ok && !asBefore ? ringPut(&stamp, sizeof(stamp), 16u) : ~0ull;
    ok = ok && (asBefore || sl->stampOff != ~0ull);
    if (!ok) {
        sl->n = 0;
        sl->nTwins = 0;
        return;
    }
    rd__transition(cl, sl->tex, &sl->texState, RHI_STATE_RENDER_TARGET);
    RhiRenderPassDesc rp;
    memset(&rp, 0, sizeof(rp));
    /* cleared to the replay's stamp: field 15 of every column is never
     * drawn (the probes write fields 0..2), so the harvest reads which
     * replay's copy wrote the rows (rd_vu_skin_trace.c) */
    rp.color[0] = (RhiColorAttachment){sl->tex, RHI_LOAD_CLEAR, {0}, RHI_STORE_STORE, false, {0}};
    if (!asBefore) {
        rd__skin_clear_stamp(g_rd.replayCounter, rp.color[0].clear);
    }
    rp.colorCount = 1;
    rp.width = sl->texW;
    rp.height = sl->texH;
    rhi_cmd_begin_render_pass(cl, &rp);
    rhi_cmd_set_index_buffer(cl, s_p.idx, 0, true);
    for (uint32_t i = 0; i < n; i++) {
        SkCheck *k = &sl->checks[i];
        const RhiPipeline main = rd__vu_skin_probe_pipeline(k->vs, false);
        const RhiPipeline ro = rd__vu_skin_probe_pipeline(k->vs, true);
        const RhiPipeline ringP = rd__vu_skin_ring_module(k->vs);
        k->c2 = ro.id != 0;
        k->c3 = ringP.id != 0 && index3[i];
        for (uint32_t c = 0; c < SK_COLS; c++) {
            const RhiPipeline p = c == 3 ? (k->c3 ? ringP : (RhiPipeline){0}) : c == 2 ? ro : main;
            if (!p.id) {
                continue;
            }
            /* column 3 reads the draw's bones through the ring (issue 123's
             * ladder: the block's index in VuCB's mark lane), at the draw's
             * own offset here */
            const uint64_t bones = c == 0 ? k->sabOff : c == 1 ? k->c1Off : k->bonesOff;
            const uint32_t f0 = (uint32_t)fOff[i][c];
            const uint32_t offs[3] = {(uint32_t)k->dOff, (uint32_t)vOff[i][c], (uint32_t)bones};
            rd__set_pipeline(cl, p, NULL);
            rhi_cmd_set_bind_group_offsets(cl, 0, g0, &f0, 1);
            rhi_cmd_set_bind_group_offsets(cl, 1, k->g1, offs, 3);
            rhi_cmd_set_bind_group(cl, 2, g2);
            rhi_cmd_draw_indexed(cl, k->n * 9u, k->first * 9u, 0, 1);
        }
    }
    rhi_cmd_end_render_pass(cl);
    rd__transition(cl, sl->tex, &sl->texState, RHI_STATE_COPY_SRC);
    /* the tests' sabotage (rd__vu_skin_sabotage_copy): a readback written
     * once is not written again (its stamps say so at the harvest) */
    if (!(s_sab.noCopy && sl->wrote)) {
        rhi_cmd_copy_texture_to_buffer(cl, sl->tex, RHI_ASPECT_COLOR,
                                       (RhiRect){0, 0, sl->texW, sl->texH}, sl->rb, sl->rowsOff,
                                       sl->pitch);
        for (uint32_t i = 0; i < n; i++) {
            /* the bytes the GPU sees at the draw's offset, after its draws */
            rhi_cmd_copy_buffer(cl, g_rd.ring[slot], sl->checks[i].bonesOff, sl->rb,
                                (uint64_t)i * SK_BONE_BYTES, SK_BONE_BYTES);
        }
        if (!asBefore) {
            rhi_cmd_copy_buffer(cl, g_rd.ring[slot], sl->stampOff, sl->rb,
                                (uint64_t)n * SK_BONE_BYTES, sizeof(RdSkinRingStamp));
        }
        sl->wrote = true;
    }
    sl->pending = true;
    s_run.drawn += n;
    lrAdd(&s_lr.checks, n);
    sl->counter = g_rd.replayCounter;
    sl->rhiSlot = rhi_frame_slot();
    sl->ringId = g_rd.ring[slot].id;
    sl->submitted = gpuCount(false);
    /* the schedule's cursor on by the golden ratio of the last total: the
     * next probe lands in another part of the skinned vertices */
    s_cursorV += s_lastV ? (uint64_t)((double)s_lastV * 0.6180339887) + 1u : 1u;
    s_lastMs = rd__now_ms();
}

/* ------------------------------------------------------------ the reading */

static int varState(const SkCheck *k, const RdSkinVerdict *v, bool run)
{
    (void)k;
    return !run ? RD_SKIN_VAR_NOT_RUN : v->wrong ? RD_SKIN_VAR_WRONG : RD_SKIN_VAR_RIGHT;
}

static const char *varWords(int s)
{
    return s == RD_SKIN_VAR_RIGHT ? "right" : s == RD_SKIN_VAR_WRONG ? "wrong" : "not run";
}

/* the probe of column col of check i from the readback rows */
static void probeRead(const SkSlot *sl, const uint8_t *map, uint32_t i, uint32_t col,
                      int32_t (*got)[3], uint32_t n)
{
    for (uint32_t v = 0; v < n; v++) {
        const uint8_t *row = map + sl->rowsOff + (size_t)v * sl->pitch;
        for (uint32_t f = 0; f < 3u; f++) {
            memcpy(&got[v][f], row + ((size_t)ICO_VU_PROBE_FIELDS * (i * SK_COLS + col) + f) * 4u,
                   4);
        }
    }
}

static void moduleName(uint8_t vs, char *out, size_t size)
{
    const char *nm = rd__vs_name(vs);
    const size_t len = strlen(nm);
    if (g_rd.vuBonesRing && vs >= RD_VS_VU_SKIN && vs <= RD_VS_VU_SKIN_DEBUG) {
        rd__vu_bones_ring_name(vs, out, size); /* the ring builds ([dev] vu_bones = ring) */
    } else if (g_rd.vsPlain[vs].id && g_rd.vsFallback[vs].id == g_rd.vsPlain[vs].id && len > 3 &&
               strcmp(nm + len - 3, "_vs") == 0) {
        snprintf(out, size, "%.*s_plain_vs", (int)(len - 3), nm);
    } else {
        snprintf(out, size, "%s", nm);
    }
}

/* the twin's two counts (C's too: UINT64_MAX not drawn) from the slot's
 * samples; false when A or B was not read */
static bool twinCounts(const SkTwin *tw, uint32_t t, const uint64_t *samples, uint32_t ns,
                       uint64_t out[3])
{
    const uint32_t q = SK_TWIN_Q0 + 3u * t;
    out[0] = out[1] = out[2] = UINT64_MAX;
    if (!samples || q + 1u >= ns || samples[q] == RHI_OCCLUSION_NONE ||
        samples[q + 1u] == RHI_OCCLUSION_NONE) {
        return false;
    }
    out[0] = samples[q];
    out[1] = samples[q + 1u];
    if (tw->c && q + 2u < ns) {
        out[2] = samples[q + 2u];
    }
    return true;
}

/* two twins' counts differ: by count where the device's queries are
 * precise, else only as zero or not (rhi.h: a count is then exact only so) */
static bool countsDiffer(uint64_t a, uint64_t b)
{
    if (rhi_limits()->occlusionPrecise) {
        return a != b;
    }
    return (a != 0u) != (b != 0u);
}

/* A and B differ */
static bool twinsDiffer(const uint64_t c[3])
{
    return countsDiffer(c[0], c[1]);
}

/* The run's capture, once (rd_vu_skin_capture.c): the sidecar from what
 * the harvest holds (k NULL: the twin's alone), then the window asked for
 * a frame dump of the next present */
static void captureWrite(const SkCheck *k, const SkTwin *tw, const uint64_t tc[3],
                         const uint8_t *gpu, const uint8_t *ringNow, const int32_t *rows,
                         const RdSkinVerdict *v0, const char *decision, bool differ)
{
    if (s_cap.done) {
        return;
    }
    s_cap.done = true;
    s_cap.want = false;
    static RdSkinCapture c;
    memset(&c, 0, sizeof(c));
    RdSkinCaptureHeader *h = &c.h;
    const SkTwin none = {.check = -1};
    if (!tw) {
        tw = &none;
    }
    h->frame = k ? k->frame : tw->frame;
    h->list = k ? k->list : tw->list;
    h->index = k ? k->index : tw->index;
    h->meshId = k ? k->meshId : tw->meshId;
    h->meshVertices = k ? k->meshVertices : tw->meshVertices;
    snprintf(h->mesh, sizeof(h->mesh), "%s", k ? k->mesh : tw->mesh);
    snprintf(h->fs, sizeof(h->fs), "%s", tw->meshId || tw->bonesOff ? rd__fs_name(tw->fs) : "");
    snprintf(h->reads, sizeof(h->reads), "%s", decision ? decision : "");
    h->bonesOff = k ? k->bonesOff : tw->bonesOff;
    h->freshOff = k ? k->c1Off : tw->freshOff;
    h->twinA = tc ? tc[0] : UINT64_MAX;
    h->twinB = tc ? tc[1] : UINT64_MAX;
    h->twinC = tc ? tc[2] : UINT64_MAX;
    h->flags = (k ? 1u : 0u) | (tc ? 2u : 0u) | (ringNow ? 4u : 0u) | (v0 && v0->wrong ? 8u : 0u) |
               (differ ? 16u : 0u) | (k && k->targeted ? 32u : 0u);
    if (k) {
        h->code = k->code;
        h->probeFirst = k->first;
        h->probeVertices = k->n;
        h->probeCols = SK_COLS;
        c.cpu = k->bones;
        h->cpuBytes = SK_BONE_BYTES;
        c.gpu = gpu;
        h->gpuBytes = gpu ? SK_BONE_BYTES : 0u;
        c.vcb = &k->vcb;
        h->vcbBytes = (uint32_t)sizeof(k->vcb);
        c.mem = k->mem;
        h->memBytes = (uint32_t)sizeof(k->mem);
        c.stream = k->stream;
        h->streamBytes = k->n * 5u * 16u;
        c.rows = rows;
        h->rowsBytes = rows ? SK_COLS * RD_SKIN_MAXV * 3u * 4u : 0u;
    } else if (ringNow) {
        /* the twin's alone: B's block holds the bytes the draw's held at
         * the note (the CPU's), the draw's offset the ring as it is now */
        c.cpu = ringNow + tw->freshOff;
        h->cpuBytes = SK_BONE_BYTES;
    }
    if (ringNow) {
        c.ring = ringNow + h->bonesOff;
        h->ringBytes = SK_BONE_BYTES;
    }
    if (v0) {
        h->wrong = v0->wrong;
        h->dropped = v0->dropped;
        h->addr = v0->addr;
        h->nanAddr = v0->nanAddr;
    }
    char path[1100];
    if (rd__vu_skin_capture_write(rd__vu_skin_capture_dir(), &c, path, sizeof(path))) {
        rd__log("VU skin check: captured %s and asked for a frame dump", path);
        rd__vu_skin_capture_ask(path);
    } else {
        rd__log("VU skin check: no sidecar written (%s); asked for a frame dump", path);
        rd__vu_skin_capture_ask("");
    }
}

/* the slot's stamps as the harvest read them (rd_vu_skin_trace.c) */
typedef struct SkStamps {
    int clear, ring;
    uint32_t clearSeen, ringSeen;
} SkStamps;

/* where check i's differing copy came from: the line's words, the kind */
static int copyFind(const SkSlot *sl, uint32_t slot, const uint8_t *map, uint32_t i, bool intact,
                    char *out, size_t size)
{
    const SkCheck *k = &sl->checks[i];
    RdSkinCopyFind in;
    memset(&in, 0, sizeof(in));
    in.gpu = map + (size_t)i * SK_BONE_BYTES;
    in.kept = (const uint8_t *)k->bones;
    in.bytes = SK_BONE_BYTES;
    in.replay = sl->counter;
    in.slot = slot;
    in.off = k->bonesOff;
    in.prev = i == 0 && sl->prevHas ? sl->prev : NULL;
    in.prevReplay = sl->prevReplay;
    in.trace = &s_trace;
    for (uint32_t s = 0; s < RHI_FRAMES_IN_FLIGHT && s < 2u; s++) {
        /* the check's own ring only while its replay's bytes are in it */
        if (g_rd.ringMap[s] && (s != slot || intact)) {
            in.ring[s] = g_rd.ringMap[s];
            in.ringUsed[s] = s_ringUsed[s] < g_rd.ringCap[s] ? s_ringUsed[s] : g_rd.ringCap[s];
            in.ringReplay[s] = s_ringReplay[s];
        }
    }
    in.align = rhi_limits()->uniformAlign ? rhi_limits()->uniformAlign : 256u;
    in.scanMax = SK_SCAN_MAX;
    RdSkinCopyFound f;
    rd__skin_copy_find(&in, &f);
    rd__skin_copy_words(&f, SK_BONE_BYTES, out, size);
    return f.kind;
}

/* a check skipped after a reset (rd__skin_skip): counted, its line (the
 * first 8, then every 100th), the attempt ledger's count */
static void skipNote(const SkSlot *sl, const SkCheck *k, int why, const RdSkinVerdict *v0,
                     const RdSkinSkipIn *in)
{
    s_run.checks++;
    s_blk.checks++;
    s_run.skipped++;
    s_blk.skipped++;
    if (s_collect) {
        s_collect->checks++;
        s_collect->skipped++;
    }
    ico_attempt_fire(ICO_ATT_SKIN_RESET_SKIP, 1u);
    if (!sayNth(++s_run.skipEvents)) {
        return;
    }
    char reason[192], place[48];
    if (why == RD_SKIN_SKIP_RESET) {
        if (sl->prevHas) {
            snprintf(reason, sizeof(reason),
                     "the GPU's own sign of a reset at replay %u, since the slot's check before "
                     "(replay %u)",
                     s_resetReplay, sl->prevReplay);
        } else {
            snprintf(reason, sizeof(reason),
                     "the GPU's own sign of a reset at replay %u, within %u replays of it",
                     s_resetReplay, (unsigned)RHI_FRAMES_IN_FLIGHT);
        }
    } else if (!in->unwritten) {
        snprintf(reason, sizeof(reason),
                 "the readback not written again: the GPU's copy is the bytes the slot held "
                 "from the check of replay %u",
                 sl->prevReplay);
    } else {
        snprintf(reason, sizeof(reason),
                 "the readback not written by this replay's copies (the stamps' line)");
    }
    if (k->list != UINT32_MAX) {
        snprintf(place, sizeof(place), "%u:%u", k->list, k->index);
    } else {
        snprintf(place, sizeof(place), "?");
    }
    rd__log("VU skin check: frame %u command %s mesh %s #%u (recorded in replay %u): skipped "
            "after a reset: %s; it read %u of %u vertices wrong, the GPU's copy of the bone "
            "block %s; not judged: no failure, no capture, nothing for the ladder (skipped %llu "
            "this run)",
            k->frame, place, k->mesh, k->meshId, sl->counter, reason, v0->wrong, v0->compared,
            in->copyDiffers ? "differing" : "equal", (unsigned long long)s_run.skipped);
}

static void readCheck(const SkSlot *sl, uint32_t slot, const uint8_t *map, uint32_t i, bool intact,
                      const uint8_t *ringNow, const uint64_t *samples, uint32_t nSamples,
                      const SkStamps *st)
{
    const SkCheck *k = &sl->checks[i];
    /* the stamps (rd_vu_skin_trace.c): rows an earlier replay's copy wrote
     * (the readback not written by this one), or the ring read as an
     * earlier replay left it */
    const bool unwritten = st->clear != RD_SKIN_STAMP_OK;
    const bool ringOld = !unwritten && st->ring != RD_SKIN_STAMP_OK;
    static int32_t got[SK_COLS][RD_SKIN_MAXV][3];
    for (uint32_t c = 0; c < SK_COLS; c++) {
        probeRead(sl, map, i, c, got[c], k->n);
    }
    const RdSkinCase kc = caseOf(k);
    RdSkinVerdict v[SK_COLS];
    rd__skin_judge(&kc, k->ref, (const int32_t (*)[3])got[0], &v[0]);
    rd__skin_judge(&kc, k->ref, (const int32_t (*)[3])got[1], &v[1]);
    if (k->c2) {
        rd__skin_judge(&kc, k->ref, (const int32_t (*)[3])got[2], &v[2]);
    } else {
        memset(&v[2], 0, sizeof(v[2]));
    }
    if (k->c3) {
        rd__skin_judge(&kc, k->ref, (const int32_t (*)[3])got[3], &v[3]);
    } else {
        memset(&v[3], 0, sizeof(v[3]));
    }
    /* the address named: the zero matrix's, else the non-finite one's
     * (every vertex on it dropped), else the first wrong vertex's lane x */
    const uint32_t named = v[0].addr ? v[0].addr : v[0].nanAddr ? v[0].nanAddr : v[0].lanes[0];
    SkCheck *km = &sl->checks[i];
    km->judged = true;
    km->probeWrong = v[0].wrong;
    km->probeAddr = v[0].wrong ? named : 0u;
    km->probeDropped = v[0].dropped;
    uint32_t q0 = 0, q1 = 0, r0 = 0, r1 = 0;
    const bool copyDiff =
        rd__skin_bytes_differ(map + (size_t)i * SK_BONE_BYTES, k->bones, SK_BONE_BYTES, &q0, &q1);
    const bool reread = intact && ringNow;
    const bool rereadDiff =
        reread && rd__skin_bytes_differ(ringNow + k->bonesOff, k->bones, SK_BONE_BYTES, &r0, &r1);
    const int c1 = varState(k, &v[1], true), c2 = varState(k, &v[2], k->c2);
    /* issue 123 (v0.11.7): a readback the reset left (rd__skin_skip) is not
     * judged: no failure, no capture, nothing for the ladder */
    const RdSkinSkipIn skIn = {
        unwritten,
        copyDiff,
        i == 0 && sl->prevHas && copyDiff && memcmp(map, sl->prev, SK_BONE_BYTES) == 0,
        sl->counter,
        sl->prevHas,
        sl->prevReplay,
        s_resetReplay,
        RHI_FRAMES_IN_FLIGHT,
    };
    const int skip = rd__skin_skip(&skIn);
    if (skip != RD_SKIN_JUDGED) {
        skipNote(sl, k, skip, &v[0], &skIn);
        km->judged = false;
        km->probeWrong = km->probeAddr = km->probeDropped = 0;
        return;
    }
    const char *decision =
        unwritten
            ? "the readback was not written by this replay's copies: its rows and bytes are an "
              "earlier replay's (the stamps' line)"
        : ringOld && copyDiff
            ? "H2, the memory: the GPU read the ring as an earlier replay left it (the ring stamp)"
            : rd__skin_decision(copyDiff, rereadDiff, v[0].wrong != 0, c1, c2);
    /* the box check */
    const uint32_t qi = i;
    const bool boxRead = k->boxRun && samples && qi < nSamples && samples[qi] != RHI_OCCLUSION_NONE;
    const uint64_t outside = boxRead ? samples[qi] : 0u;
    /* the counts */
    s_run.checks++;
    s_blk.checks++;
    s_run.targeted += k->targeted;
    s_run.wrong += v[0].wrong != 0;
    s_blk.wrong += v[0].wrong != 0;
    s_run.blocks += copyDiff;
    s_blk.blocks += copyDiff;
    s_run.reread += rereadDiff;
    s_blk.reread += rereadDiff;
    s_run.box += boxRead;
    s_blk.box += boxRead;
    s_run.boxOut += outside != 0;
    s_blk.boxOut += outside != 0;
    s_blk.c1Right += v[0].wrong && c1 == RD_SKIN_VAR_RIGHT;
    s_blk.c2Right += v[0].wrong && c2 == RD_SKIN_VAR_RIGHT;
    s_blk.c2Run += k->c2;
    s_blk.maxRight = v[0].maxRightXY > s_blk.maxRight ? v[0].maxRightXY : s_blk.maxRight;
    if (s_collect) {
        RdSkinSummary *o = s_collect;
        o->checks++;
        o->wrong += v[0].wrong != 0;
        o->blocksDiffer += copyDiff;
        o->rereadDiffer += rereadDiff;
        o->boxChecks += boxRead;
        o->boxOutside += outside != 0;
        o->c1Right += v[0].wrong && c1 == RD_SKIN_VAR_RIGHT;
        o->c2Right += v[0].wrong && c2 == RD_SKIN_VAR_RIGHT;
        o->c2Run += k->c2;
        o->c3Run += k->c3;
        o->c3Right += v[0].wrong && k->c3 && !v[3].wrong;
        o->targeted += k->targeted;
        o->targetedWrong += k->targeted && v[0].wrong;
        o->dropped += v[0].dropped;
        /* the address and the words of the last wrong check; an event
         * whose probe drew right (its bytes differed, nothing it reads
         * moved: a block whose changed bone the mesh does not use) gives
         * its words only while no wrong check has */
        if (v[0].wrong) {
            o->lastAddr = v[0].addr ? v[0].addr : v[0].nanAddr;
            snprintf(o->decision, sizeof(o->decision), "%s", decision);
        } else if ((copyDiff || rereadDiff) && o->wrong == 0) {
            snprintf(o->decision, sizeof(o->decision), "%s", decision);
        }
    }
    if (v[0].wrong && !unwritten) {
        /* issue 123's ladder: whether the ring read (column 3) clears a
         * wrong read whose bytes were right (rd_vu_bones.c); not from a
         * readback its replay did not write */
        rd__vu_bones_check(copyDiff || rereadDiff, k->c3 ? (v[3].wrong ? 0 : 1) : -1, named);
    }
    char place[48];
    if (k->list != UINT32_MAX) {
        snprintf(place, sizeof(place), "%u:%u", k->list, k->index);
    } else {
        snprintf(place, sizeof(place), "?");
    }
    if (v[0].wrong || copyDiff || rereadDiff) {
        const uint64_t ev = v[0].wrong ? ++s_run.wrongEvents : ++s_run.bytesEvents;
        if (sayNth(ev)) {
            char cw[48], rw[48], mod[48];
            rd__skin_bytes_words(copyDiff, q0, q1, cw, sizeof(cw));
            if (reread) {
                rd__skin_bytes_words(rereadDiff, r0, r1, rw, sizeof(rw));
            } else {
                snprintf(rw, sizeof(rw), "not read (the ring's slot was used again)");
            }
            moduleName(k->vs, mod, sizeof(mod));
            /* when it was recorded and read against the GPU's work (H2: a
             * read with the record's own submission not yet finished is
             * the port reading early, one past it the bytes changing
             * after) */
            char when[160];
            snprintf(when, sizeof(when),
                     "recorded in replay %u (frame slot %u) after submission %llu, read with %llu "
                     "finished",
                     sl->counter, sl->rhiSlot, (unsigned long long)sl->submitted,
                     (unsigned long long)sl->readFinished);
            if (v[0].wrong) {
                /* the address named: the one whose zero matrix gives the
                 * most wrong vertices, else the one whose non-finite matrix
                 * drops the most, else the first wrong vertex's lane x */
                const uint32_t a = named;
                char drop[128] = "";
                if (v[0].dropped) {
                    /* a non-finite or huge read: the vertex's X, Y or Z
                     * saturated, its triangles dropped (issue 123's
                     * v0.10.4 picture) */
                    if (v[0].nanAddr) {
                        snprintf(drop, sizeof(drop),
                                 "; reads as non-finite / dropped: %u of them (a non-finite "
                                 "matrix at %u drops %u)",
                                 v[0].dropped, v[0].nanAddr, v[0].nanExplained);
                    } else {
                        snprintf(drop, sizeof(drop), "; reads as non-finite / dropped: %u of them",
                                 v[0].dropped);
                    }
                }
                rd__log("VU skin check: frame %u command %s mesh %s #%u (%u vertices): %u "
                        "vertices wrong of %u, address %u: got (%.1f, %.1f, %d) want (%.1f, "
                        "%.1f, %d) (a zero matrix at %u gives it: %s; it gives %u of them%s); "
                        "the bone block as the GPU copied it: %s; as the CPU reads it after the "
                        "fence: %s; code %d through %s (wrong check %llu%s); %s",
                        k->frame, place, k->mesh, k->meshId, k->meshVertices, v[0].wrong,
                        v[0].compared, a, v[0].got[0] / 16.0, v[0].got[1] / 16.0, v[0].got[2],
                        v[0].want.x / 16.0, v[0].want.y / 16.0, v[0].want.z, a,
                        v[0].explains ? "yes" : "no", v[0].explained, drop, cw, rw, k->code, mod,
                        (unsigned long long)ev,
                        k->targeted ? "; the probe targeted after a twin event" : "", when);
                const uint64_t phase = k->c1Off & 4095u;
                const char *c2w =
                    k->c2 ? varWords(c2)
                    : !rhi_limits()->robustText || strncmp(rhi_limits()->robustText, "on", 2) != 0
                        ? "not run (robust access off)"
                    : rhi_limits()->uniformRobustOff
                        ? "not run (its pipeline not made yet)"
                        : "not offered (no VK_EXT_pipeline_robustness)";
                const char *c3w = !k->c3 ? "not drawn" : v[3].wrong == 0u ? "right" : "wrong";
                rd__log("VU skin check: frame %u command %s variants: (c1) the block at a fresh "
                        "ring offset (page phase %llu, the draw's %llu): %s (%u wrong); (c2) "
                        "uniform robustness off: %s (%u wrong); (c3) the bones through the ring: "
                        "%s (%u wrong); reads as: %s",
                        k->frame, place, (unsigned long long)phase,
                        (unsigned long long)(k->bonesOff & 4095u), varWords(c1), v[1].wrong, c2w,
                        v[2].wrong, c3w, v[3].wrong, decision);
            } else {
                rd__log("VU skin check: frame %u command %s mesh %s #%u (%u vertices): every "
                        "vertex right (%u compared); the bone block as the GPU copied it: %s; as "
                        "the CPU reads it after the fence: %s; reads as: %s (bytes event %llu); %s",
                        k->frame, place, k->mesh, k->meshId, k->meshVertices, v[0].compared, cw, rw,
                        decision, (unsigned long long)ev, when);
            }
            if (copyDiff) {
                /* issue 123 (v0.11.3): which bytes the GPU copied, so "another
                 * block" against "other memory" is one log's answer
                 * (rd_vu_skin_trace.c) */
                char found[512];
                const int kind = copyFind(sl, slot, map, i, intact, found, sizeof(found));
                if (s_collect) {
                    s_collect->lastFound = kind;
                }
                rd__log("VU skin check: frame %u command %s the GPU's copy of the bone block "
                        "(frame slot %u's ring, offset %llu of %llu written, %llu MB; recorded in "
                        "replay %u): %s",
                        k->frame, place, slot, (unsigned long long)k->bonesOff,
                        (unsigned long long)s_ringUsed[slot],
                        (unsigned long long)(g_rd.ringCap[slot] >> 20), sl->counter, found);
            }
        }
    }
    if (outside && sayNth(++s_run.boxEvents)) {
        rd__log("VU skin check: frame %u command %s drew %llu samples outside its box (texels "
                "%d,%d %ux%u, the CPU's vertices + 2 GS pixels; through %s%s; the probe %s) (box "
                "event %llu)",
                k->frame, place, (unsigned long long)outside, k->box.x, k->box.y, k->box.w,
                k->box.h, rd__fs_name(k->boxFs),
                k->boxNoDst ? " without the draw's attachment read" : "",
                v[0].wrong ? "wrong too" : "right", (unsigned long long)s_run.boxEvents);
    }
    /* the capture: the run's first wrong check, or the check targeted
     * after the twin event the capture waits for */
    if (!s_cap.done &&
        (v[0].wrong || (s_cap.want && k->targeted && k->meshId == s_cap.twin.meshId))) {
        const SkTwin *tw = NULL;
        uint64_t tc[3];
        bool haveTc = false;
        for (uint32_t t = 0; t < sl->nTwins && !tw; t++) {
            if (sl->twins[t].check == (int32_t)i) {
                tw = &sl->twins[t];
                haveTc = twinCounts(tw, t, samples, nSamples, tc);
            }
        }
        if (!haveTc && s_cap.want) {
            memcpy(tc, s_cap.counts, sizeof(tc));
            haveTc = true;
        }
        captureWrite(k, tw ? tw : (s_cap.want ? &s_cap.twin : NULL), haveTc ? tc : NULL,
                     map + (size_t)i * SK_BONE_BYTES, reread ? ringNow : NULL, &got[0][0][0], &v[0],
                     decision, haveTc && twinsDiffer(tc));
    }
}

/* twin t of the slot: its counts, and on a difference the event line, the
 * targeted probe and the capture */
static void readTwin(const SkSlot *sl, uint32_t t, const uint64_t *samples, uint32_t ns,
                     const uint8_t *ringNow)
{
    const SkTwin *tw = &sl->twins[t];
    uint64_t c[3];
    if (!twinCounts(tw, t, samples, ns, c)) {
        return;
    }
    s_run.twins++;
    s_blk.twins++;
    if (s_collect) {
        s_collect->twins++;
        s_collect->twinsOwn += tw->own;
    }
    /* C, the ring read at the draw's offset (issue 123's ladder), against
     * B, the uniform read of the same bytes at a fresh one: equal, the ring
     * read gives what the draw should have read */
    const bool ringRead = c[2] != UINT64_MAX;
    const bool ringDiffer = ringRead && countsDiffer(c[2], c[1]);
    s_run.ringTwins += ringRead;
    s_blk.ringTwins += ringRead;
    s_run.ringDiffer += ringDiffer;
    s_blk.ringDiffer += ringDiffer;
    if (s_collect) {
        s_collect->ringTwins += ringRead;
        s_collect->ringDiffer += ringDiffer;
    }
    if (!twinsDiffer(c)) {
        return;
    }
    s_run.twinsDiffer++;
    s_blk.twinsDiffer++;
    if (!s_blk.anyDiffer) {
        s_blk.anyDiffer = true;
        s_blk.firstDiffer = tw->frame;
    }
    if (s_collect) {
        s_collect->twinsDiffer++;
        s_collect->twinsDifferOwn += tw->own;
    }
    /* the probe's target for the next replays */
    s_target.meshId = tw->meshId;
    s_target.list = tw->list;
    s_target.left = SK_TARGET_REPLAYS;
    const SkCheck *k =
        tw->check >= 0 && (uint32_t)tw->check < sl->n ? &sl->checks[tw->check] : NULL;
    char probe[64];
    const char *reads;
    if (k && k->judged && k->probeWrong) {
        snprintf(probe, sizeof(probe), "wrong at address %u", k->probeAddr);
        reads = "the draw's bone read at its own offset (the probe of the same bytes is wrong "
                "too: its lines above)";
    } else if (k && k->judged) {
        snprintf(probe, sizeof(probe), "right");
        reads = "the scene pass's execution: the twins differ inside the pass while the probe "
                "of the same bytes drew right outside it";
    } else {
        snprintf(probe, sizeof(probe), "not probed");
        reads = "the bone read inside the scene pass differs between the draw's offset and the "
                "same bytes at a fresh one; the probe of this command follows in the next "
                "replays";
    }
    /* the ladder's evidence (rd_vu_bones.c): whether C cleared it, and what
     * the probe of the same command in the same replay said */
    rd__vu_bones_event(tw->frame,
                       tw->recRing  ? 0 /* A and B were the ring read: it does not clear it */
                       : !ringRead  ? -1
                       : ringDiffer ? 0
                                    : 1,
                       k && k->judged ? (k->probeWrong ? 0 : 1) : -1);
    if (sayNth(++s_run.twinEvents)) {
        char place[48], cw[48] = "";
        if (tw->list != UINT32_MAX) {
            snprintf(place, sizeof(place), "%u:%u", tw->list, tw->index);
        } else {
            snprintf(place, sizeof(place), "?");
        }
        if (c[2] != UINT64_MAX) {
            snprintf(cw, sizeof(cw), ", C (ring read) %llu samples", (unsigned long long)c[2]);
        }
        rd__log("VU skin check: frame %u command %s mesh %s #%u (%u vertices): twins differ: A "
                "(the draw's offset, page phase %llu) %llu samples, B (fresh, phase %llu) %llu "
                "samples%s; through %s%s; the probe of this command: %s; reads as: %s (twin "
                "event %llu%s)",
                tw->frame, place, tw->mesh, tw->meshId, tw->meshVertices,
                (unsigned long long)(tw->bonesOff & 4095u), (unsigned long long)c[0],
                (unsigned long long)(tw->freshOff & 4095u), (unsigned long long)c[1], cw,
                rd__fs_name(tw->fs),
                tw->own       ? " with the draw's attachment read (its own pipeline)"
                : tw->recRing ? " with colour and Z writes off (the program's own vertex entry's "
                                "ring build: the draw read the pre-pass record and its batch "
                                "builds read the bones through the ring)"
                : tw->entry   ? " with colour and Z writes off (the program's own vertex entry: "
                                "the draw read the pre-pass record)"
                : tw->notOwn == 3u
                    ? " with colour and Z writes off (the box check's pipeline: the twins "
                      "thinned)"
                : tw->notOwn == 2u
                    ? " with colour and Z writes off (the box check's pipeline: the draw reads "
                      "its attachment but writes Z)"
                    : " with colour and Z writes off (the box check's pipeline: the draw does not "
                      "read its attachment)",
                probe, reads, (unsigned long long)s_run.twinEvents,
                g_rd.vuBonesRing ? "; A and B read the bones through the ring: step 1 of the "
                                   "ladder in force"
                : tw->recRing    ? "; A and B read the bones through the ring, as the pre-pass "
                                   "record did"
                                 : "");
    }
    if (s_cap.done) {
        return;
    }
    if (k && k->judged) {
        /* probed in the same replay (its harvest above captured a wrong
         * one): the check's CPU side with the twins' counts */
        captureWrite(k, tw, c, NULL, ringNow, NULL, NULL, reads, true);
        return;
    }
    if (!s_cap.want) {
        /* wait for the targeted probe's harvest (its rows and the GPU's
         * copy), at most the targeted replays and the slots in flight */
        s_cap.want = true;
        s_cap.twin = *tw;
        memcpy(s_cap.counts, c, sizeof(c));
        s_cap.deadline = g_rd.replayCounter + SK_TARGET_REPLAYS + RHI_FRAMES_IN_FLIGHT + 1u;
    }
}

/* a slot's twins read (read, of them differ): the thinning's count, the
 * thinning and the re-arm with their lines (each the first 8, then every
 * 100th) */
static void thinNote(uint32_t read, uint32_t differ)
{
    if (!read || skMode() != 1) {
        return;
    }
    if (s_thin.careful) {
        /* the careful rule: a twin event twins every skinned draw for
         * carefulRearm() replays, at most RD_SKIN_CAREFUL_REARMS times a
         * run; the events inside a stretch do not lengthen it */
        if (!s_thin.thin) {
            if (s_thin.left > 0u) {
                s_thin.left--;
            }
            if (s_thin.left == 0u) {
                s_thin.thin = true;
                if (sayNth(++s_thin.cBack)) {
                    rd__log("VU skin check: twins back to one a picture after the careful "
                            "rule's %u replays of every skinned draw (%u of %u such stretches "
                            "this run used)",
                            carefulRearm(), s_thin.used, (unsigned)RD_SKIN_CAREFUL_REARMS);
                }
            }
            return;
        }
        if (!differ) {
            return;
        }
        if (s_thin.used < RD_SKIN_CAREFUL_REARMS) {
            s_thin.used++;
            s_thin.thin = false;
            s_thin.left = carefulRearm();
            if (sayNth(++s_thin.cRearmed)) {
                rd__log("VU skin check: twins re-armed by a twin event under the careful rule: "
                        "every skinned draw twinned for %u replays, then one a picture again "
                        "(stretch %u of at most %u this run)",
                        s_thin.left, s_thin.used, (unsigned)RD_SKIN_CAREFUL_REARMS);
            }
        } else if (sayNth(++s_thin.held)) {
            rd__log("VU skin check: a twin event under the careful rule: the twins stay at one "
                    "a picture (its %u stretches of every skinned draw used; %llu such events)",
                    (unsigned)RD_SKIN_CAREFUL_REARMS, (unsigned long long)s_thin.held);
        }
        return;
    }
    if (differ) {
        if (s_thin.thin) {
            s_thin.thin = false;
            if (sayNth(++s_thin.rearmed)) {
                rd__log("VU skin check: twins re-armed by a twin event: every skinned draw "
                        "twinned again until %u replays with none differing (re-armed %llu "
                        "times)",
                        rd__vu_skin_thin_after(), (unsigned long long)s_thin.rearmed);
            }
        }
        s_thin.clean = 0;
        return;
    }
    if (s_thin.clean < UINT32_MAX) {
        s_thin.clean++;
    }
    if (!s_thin.thin && s_thin.clean >= rd__vu_skin_thin_after()) {
        s_thin.thin = true;
        if (sayNth(++s_thin.thinned)) {
            rd__log("VU skin check: twins thinned to one a picture after %u clean replays "
                    "(through the box check's pipeline, in turn over the skinned draws%s; "
                    "re-armed by a twin event)",
                    s_thin.clean,
                    onTurnip() && s_interval <= -2.0 ? "; the probe every 100 ms again" : "");
        }
    }
}

/* the slot's two stamps from its readback (rd_vu_skin_trace.c), and their
 * line when either is not the check's replay's (the first 8, then every
 * 100th) */
static void stampsRead(const SkSlot *sl, const uint8_t *map, SkStamps *st)
{
    if (skAsBefore()) {
        /* no stamps on a phone (skAsBefore): every readback is its
           replay's, as v0.11.2 read it */
        memset(st, 0, sizeof(*st));
        st->clear = st->ring = RD_SKIN_STAMP_OK;
        return;
    }
    const uint8_t *texel =
        map + sl->rowsOff + (size_t)(sl->texH - 1u) * sl->pitch + (size_t)(sl->texW - 1u) * 4u;
    st->clear = rd__skin_clear_stamp_state(texel, sl->counter, &st->clearSeen);
    st->ring = rd__skin_ring_stamp_state(map + (size_t)sl->n * SK_BONE_BYTES, sl->counter,
                                         (uint32_t)(sl - s_slots), sl->ringId, &st->ringSeen);
    const bool unwritten = st->clear != RD_SKIN_STAMP_OK;
    const bool ringOld = !unwritten && st->ring != RD_SKIN_STAMP_OK;
    s_run.unwritten += unwritten;
    s_blk.unwritten += unwritten;
    s_run.ringOld += ringOld;
    s_blk.ringOld += ringOld;
    if (s_collect) {
        s_collect->unwritten += unwritten;
        s_collect->ringOld += ringOld;
    }
    if ((unwritten || ringOld) && sayNth(++s_run.stampEvents)) {
        char words[384];
        rd__skin_stamp_words(st->clear, st->clearSeen, st->ring, st->ringSeen, words,
                             sizeof(words));
        const SkCheck *k = &sl->checks[0];
        rd__log("VU skin check: frame %u command %u:%u replay %u (frame slot %u, readback of "
                "%u checks): %s; recorded after submission %llu, read with %llu finished (stamp "
                "event %llu)",
                k->frame, k->list, k->index, sl->counter, sl->rhiSlot, sl->n, words,
                (unsigned long long)sl->submitted, (unsigned long long)sl->readFinished,
                (unsigned long long)s_run.stampEvents);
    }
}

static void readSlot(SkSlot *sl, uint32_t slot, bool intact, bool occ)
{
    sl->readFinished = gpuCount(true);
    static uint64_t samples[SK_QUERIES];
    uint32_t ns = 0;
    bool anyBox = sl->nTwins != 0;
    for (uint32_t i = 0; i < sl->n; i++) {
        anyBox = anyBox || sl->checks[i].boxRun;
    }
    if (anyBox && occ) {
        ns = rhi_read_occlusion(samples, SK_QUERIES);
    }
    const uint8_t *ringNow = intact ? g_rd.ringMap[slot] : NULL;
    const uint8_t *map = sl->n && sl->rb.id ? rhi_map_buffer(sl->rb) : NULL;
    if (map) {
        SkStamps st;
        stampsRead(sl, map, &st);
        for (uint32_t i = 0; i < sl->n; i++) {
            readCheck(sl, slot, map, i, intact, ringNow, ns ? samples : NULL, ns, &st);
        }
        if (st.clear == RD_SKIN_STAMP_OK) {
            /* check 0's copy as this replay's copies left it: the next
             * harvest of the slot tells a readback not written again */
            memcpy(sl->prev, map, SK_BONE_BYTES);
            sl->prevHas = true;
            sl->prevReplay = sl->counter;
        }
        rhi_unmap_buffer(sl->rb);
    }
    const uint64_t twinsBefore = s_run.twins, differBefore = s_run.twinsDiffer;
    for (uint32_t t = 0; t < sl->nTwins; t++) {
        readTwin(sl, t, ns ? samples : NULL, ns, ringNow);
    }
    /* the ladder's count of replays whose twins were read */
    rd__vu_bones_twins_read((uint32_t)(s_run.twins - twinsBefore),
                            (uint32_t)(s_run.twinsDiffer - differBefore));
    thinNote((uint32_t)(s_run.twins - twinsBefore), (uint32_t)(s_run.twinsDiffer - differBefore));
    if (s_cap.want && !s_cap.done && g_rd.replayCounter >= s_cap.deadline) {
        /* no targeted probe read in time: the twin's data alone */
        captureWrite(NULL, &s_cap.twin, s_cap.counts, NULL, NULL, NULL, NULL,
                     "twins differ, the command not probed", true);
    }
    sl->pending = false;
    sl->n = 0;
    sl->nTwins = 0;
}

void rd__vu_skin_harvest(void)
{
    if (!g_rd.hasDevice) {
        return;
    }
    for (uint32_t s = 0; s < RHI_FRAMES_IN_FLIGHT; s++) {
        SkSlot *sl = &s_slots[s];
        /* the replay FIF - 1 after the check's waits for its frame: done */
        if (!sl->pending || g_rd.replayCounter + 1u < sl->counter + RHI_FRAMES_IN_FLIGHT) {
            continue;
        }
        const bool intact = g_rd.replayCounter + 1u == sl->counter + RHI_FRAMES_IN_FLIGHT &&
                            s == g_rd.replayCounter % RHI_FRAMES_IN_FLIGHT &&
                            g_rd.ring[s].id == sl->ringId;
        readSlot(sl, s, intact, rhi_frame_slot() == sl->rhiSlot);
    }
}

/* the last replay's check now (the tool, the tests): its frame slot
 * recycled as rd__occlusion_take does, the ring untouched since */
static void harvestNow(void)
{
    const uint32_t s = (g_rd.replayCounter + RHI_FRAMES_IN_FLIGHT - 1u) % RHI_FRAMES_IN_FLIGHT;
    SkSlot *sl = &s_slots[s];
    if (!sl->pending || sl->counter != g_rd.replayCounter) {
        return;
    }
    for (uint32_t k = 0; k < RHI_FRAMES_IN_FLIGHT; k++) {
        rd__wait_frame();
        if (rhi_frame_slot() == sl->rhiSlot) {
            break;
        }
    }
    rhi_wait_idle();
    readSlot(sl, s, g_rd.ring[s].id == sl->ringId, rhi_frame_slot() == sl->rhiSlot);
}

void rd__vu_skin_block(void)
{
    if (!s_blk.checks && !s_blk.twins && !s_blk.twinsNot) {
        return;
    }
    char twins[384] = "";
    if (s_blk.twins || s_blk.twinsNot) {
        char first[48] = "";
        if (s_blk.anyDiffer) {
            snprintf(first, sizeof(first), " (first at frame %u)", s_blk.firstDiffer);
        }
        /* twin C (issue 123's ladder): the ring read against B; under the
         * ring builds A and B are ring reads themselves */
        char ring[96];
        if (g_rd.vuBonesRing) {
            snprintf(ring, sizeof(ring), ", A and B through the ring");
        } else {
            snprintf(ring, sizeof(ring), ", ring twins differ %llu (of %llu read)",
                     (unsigned long long)s_blk.ringDiffer, (unsigned long long)s_blk.ringTwins);
        }
        /* the thinning: one a picture once the run has a verdict */
        char thin[96] = "";
        if (skMode() == 1 && s_thin.thin) {
            snprintf(thin, sizeof(thin), ", thinned to one a picture (%u clean replays)",
                     s_thin.clean);
        } else if (skMode() == 1) {
            snprintf(thin, sizeof(thin), ", every skinned draw (%u of %u clean replays to thin)",
                     s_thin.clean, rd__vu_skin_thin_after());
        }
        snprintf(twins, sizeof(twins),
                 "; %llu twins, %llu differ%s, %llu not drawn (their "
                 "pipeline not made yet)%s%s",
                 (unsigned long long)s_blk.twins, (unsigned long long)s_blk.twinsDiffer, first,
                 (unsigned long long)s_blk.twinsNot, ring, thin);
    }
    /* the trace's stamps (issue 123 v0.11.3), only when one was wrong */
    char stamps[160] = "";
    if (s_blk.unwritten || s_blk.ringOld) {
        snprintf(stamps, sizeof(stamps),
                 "; readbacks not written by their replay %llu, ring stamps of an earlier replay "
                 "%llu",
                 (unsigned long long)s_blk.unwritten, (unsigned long long)s_blk.ringOld);
    }
    rd__log("VU skin check: %llu checks, %llu wrong, %llu skipped after a reset, %llu blocks "
            "whose bytes differed (%llu changed after the draw); %llu box checks, %llu with "
            "samples outside the box, %llu not drawn (their pipeline not made yet; %llu with no "
            "slot left for the key); %llu checks past the probe's %u rows (%llu boxed over every "
            "batch); variants on the wrong ones: c1 right %llu, c2 right %llu (c2 "
            "drawn in %llu checks); largest difference on a right vertex %d/16 pixel%s%s",
            (unsigned long long)s_blk.checks, (unsigned long long)s_blk.wrong,
            (unsigned long long)s_blk.skipped, (unsigned long long)s_blk.blocks,
            (unsigned long long)s_blk.reread, (unsigned long long)s_blk.box,
            (unsigned long long)s_blk.boxOut, (unsigned long long)s_blk.boxNot,
            (unsigned long long)s_blk.boxFull, (unsigned long long)s_blk.past,
            (unsigned)RD_SKIN_MAXV, (unsigned long long)s_blk.pastBoxed,
            (unsigned long long)s_blk.c1Right, (unsigned long long)s_blk.c2Right,
            (unsigned long long)s_blk.c2Run, s_blk.maxRight, stamps, twins);
    memset(&s_blk, 0, sizeof(s_blk));
}

int rd__vu_skin_check_frame(const RdFrame *f, int keep, RdSkinSummary *out)
{
    memset(out, 0, sizeof(*out));
    out->lastFound = -1;
    if (!f || !g_rd.hasDevice || rhi_backend() != RHI_BACKEND_VULKAN) {
        return -1;
    }
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            out->commands += f->lists[l].cmds[i].type == RDC_SKINNED;
        }
    }
    const int saved = s_set;
    s_set = 2;
    s_collect = out;
    /* the box and twin queries' pools before any recording (no
     * first-begin stall) */
    (void)rhi_occlusion_prepare(rd__vu_skin_queries());
    int rc = 0;
    /* the replays of the commands from s_allFrom on, SK_CHECKS_ALL each */
    for (uint32_t from = 0; from < out->commands || from == 0; from += SK_CHECKS_ALL) {
        s_allFrom = from;
        if (!rd__replay_frame(f, keep, false)) {
            rc = -1;
            break;
        }
        harvestNow();
        if (out->commands == 0) {
            break;
        }
    }
    s_set = saved;
    s_collect = NULL;
    s_allFrom = 0;
    return rc < 0 ? rc : (int)out->wrong;
}

int rd__vu_skin_check_replays(const RdFrame *f, int keep, uint32_t replays, RdSkinSummary *out)
{
    memset(out, 0, sizeof(*out));
    out->lastFound = -1;
    if (!f || !g_rd.hasDevice || rhi_backend() != RHI_BACKEND_VULKAN) {
        return -1;
    }
    for (int l = rd__first_list(keep); l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            out->commands += f->lists[l].cmds[i].type == RDC_SKINNED;
        }
    }
    s_collect = out;
    (void)rhi_occlusion_prepare(rd__vu_skin_queries());
    int rc = 0;
    for (uint32_t i = 0; i < replays; i++) {
        if (!rd__replay_frame(f, keep, false)) {
            rc = -1;
            break;
        }
        harvestNow();
    }
    s_collect = NULL;
    return rc < 0 ? rc : (int)out->wrong;
}

void rd__vu_skin_shutdown(void)
{
    if (s_run.drawn) {
        /* the run's own end: what it drew and what it read (a check
         * recorded in the last replays is not read: its slot not
         * recycled), the A/B's proof that the check ran
         * (rd_vu_skin_check_ab) */
        rd__log("VU skin check: at the end of the run: %llu checks drawn (%llu box checks drawn), "
                "%llu read, %llu wrong, %llu blocks whose bytes differed, %llu box checks with "
                "samples outside; %llu readbacks not written by their replay, %llu ring stamps of "
                "an earlier replay; %llu checks skipped after a reset; %llu checks past the "
                "probe's %u rows, %llu of them boxed over every batch the command draws",
                (unsigned long long)s_run.drawn, (unsigned long long)s_run.boxDrawn,
                (unsigned long long)s_run.checks, (unsigned long long)s_run.wrong,
                (unsigned long long)s_run.blocks, (unsigned long long)s_run.boxOut,
                (unsigned long long)s_run.unwritten, (unsigned long long)s_run.ringOld,
                (unsigned long long)s_run.skipped, (unsigned long long)s_run.past,
                (unsigned)RD_SKIN_MAXV, (unsigned long long)s_run.pastBoxed);
    }
    if (s_run.twinsDrawn) {
        /* the A/B's proof that the attachment-read draws were twinned
         * through their own pipelines (rd_vu_skin_check_ab, attach) */
        /* the careful rule's stretches (thinNote), when it was ever in force */
        char careful[160] = "";
        if (s_thin.careful || s_thin.used || s_thin.held) {
            snprintf(careful, sizeof(careful),
                     "; under the careful rule %u stretches of every skinned draw (of %u), %llu "
                     "twin events with the twins kept at one a picture",
                     s_thin.used, (unsigned)RD_SKIN_CAREFUL_REARMS,
                     (unsigned long long)s_thin.held);
        }
        rd__log("VU skin check: twins at the end of the run: %llu drawn (%llu through the draw's "
                "own pipeline with its attachment read), %llu read, %llu differ; %llu checks "
                "targeted after a twin event; the ring read's twin (C) %llu drawn, %llu read, %llu "
                "differ from B; thinned %llu times, re-armed %llu times%s%s",
                (unsigned long long)s_run.twinsDrawn, (unsigned long long)s_run.twinsOwn,
                (unsigned long long)s_run.twins, (unsigned long long)s_run.twinsDiffer,
                (unsigned long long)s_run.targeted, (unsigned long long)s_run.ringDrawn,
                (unsigned long long)s_run.ringTwins, (unsigned long long)s_run.ringDiffer,
                (unsigned long long)s_thin.thinned, (unsigned long long)s_thin.rearmed,
                s_thin.thin ? " (thinned at the end)" : "", careful);
    }
    if (g_rd.hasDevice) {
        if (s_p.roJob) {
            (void)rhi_create_pipelines_end(s_p.roJob, true, s_p.ro, NULL, NULL);
        }
        if (s_p.rgJob) {
            (void)rhi_create_pipelines_end(s_p.rgJob, true, s_p.rg, NULL, NULL);
        }
        for (int i = 0; i < SK_BOX_PIPES + SK_RING_PIPES; i++) {
            SkBoxPipe *e = i < SK_BOX_PIPES ? &s_box[i] : &s_rbox[i - SK_BOX_PIPES];
            if (e->job) {
                (void)rhi_create_pipelines_end(e->job, true, &e->pipe, NULL, NULL);
            }
            if (e->pipe.id) {
                rhi_destroy_pipeline(e->pipe);
            }
        }
        for (uint32_t i = 0; i < SK_VS_COUNT; i++) {
            if (s_p.probe[i].id) {
                rhi_destroy_pipeline(s_p.probe[i]);
            }
            if (s_p.ro[i].id) {
                rhi_destroy_pipeline(s_p.ro[i]);
            }
            if (s_p.rg[i].id) {
                rhi_destroy_pipeline(s_p.rg[i]);
            }
        }
        if (s_p.ps.id) {
            rhi_destroy_shader(s_p.ps);
        }
        if (s_p.idx.id) {
            rhi_destroy_buffer(s_p.idx);
        }
        for (uint32_t s = 0; s < RHI_FRAMES_IN_FLIGHT; s++) {
            if (s_slots[s].tex.id) {
                rhi_destroy_texture(s_slots[s].tex);
            }
            if (s_slots[s].rb.id) {
                rhi_destroy_buffer(s_slots[s].rb);
            }
        }
    }
    /* the ring read's verdict and its modules, after the pipelines and the
     * background jobs made of them */
    rd__vu_bones_shutdown();
    for (uint32_t s = 0; s < RHI_FRAMES_IN_FLIGHT; s++) {
        for (uint32_t i = 0; i < s_slots[s].cap; i++) {
            checkFree(&s_slots[s].checks[i]);
        }
        free(s_slots[s].checks);
    }
    memset(s_slots, 0, sizeof(s_slots));
    memset(&s_p, 0, sizeof(s_p));
    memset(s_box, 0, sizeof(s_box));
    memset(s_rbox, 0, sizeof(s_rbox));
    memset(&s_run, 0, sizeof(s_run));
    memset(&s_blk, 0, sizeof(s_blk));
    memset(&s_sab, 0, sizeof(s_sab));
    memset(&s_trace, 0, sizeof(s_trace));
    memset(s_ringUsed, 0, sizeof(s_ringUsed));
    memset(s_ringReplay, 0, sizeof(s_ringReplay));
    s_resetReplay = 0;
    s_cur = NULL;
    g_rdSkinArm = false;
    s_movedReplay = s_seenReplay = s_seen = 0;
    s_seenV = s_lastV = s_cursorV = 0;
    memset(&s_target, 0, sizeof(s_target));
    {
        /* the capture is once a run, not once a renderer: a rebuild in the
         * run (Options > Graphics > Apply, the ladder's step 1) keeps it
         * taken */
        const bool capDone = s_cap.done;
        memset(&s_cap, 0, sizeof(s_cap));
        s_cap.done = capDone;
    }
    memset(&s_twinCmd, 0, sizeof(s_twinCmd));
    g_rdSkinTwin = false;
    s_turnip = -1;
    s_interval = -2.0;
    /* the thinning starts again with the renderer (the ladder's step 1
     * switch in the run starts its evidence from zero too) */
    {
        /* under the careful rule thinned again from the start; its
         * stretches are a run's */
        const uint32_t used = s_thin.used;
        memset(&s_thin, 0, sizeof(s_thin));
        s_thin.careful = s_noBg[0] != '\0' && !s_noBgPhone;
        s_thin.thin = s_thin.careful || s_phoneThin; /* a phone's from the start too */
        s_thin.used = used;
    }
    s_twinsSaid = false;
    s_pickedThis = false;
    s_lastMs = 0.0;
    s_env = -2;
    s_dev = -1;
    s_memStop = false;
    memset(s_bgSaid, 0, sizeof(s_bgSaid));
    s_bgLastMs = 0.0;
    s_boxDstSaid = false;
    s_pastSaid = false;
}
