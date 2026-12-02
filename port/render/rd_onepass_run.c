/* rd_onepass_run.c: the one-pass blend in the renderer (rd_onepass.h): its
 * state for the run, the install's mark, a pair's choice at its draw, a
 * code 36 command's unfuse, the blend constant, the counts and the lines.
 * The fast pixel build's form (rd_fastps_run.c), one subject.
 *
 * The state: off (ICO_RD_ONEPASS=0, the loss ladder, a check that put
 * nothing in use, a pipeline the background could not
 * make), held (until the check: every pair in two passes, nothing unfused)
 * or on with its classes.  ICO_RD_ONEPASS=plain|full (tests) starts on
 * without the check, its pipelines made in the draw.
 *
 *   rd: one-pass blend: off for this start (the loss ladder: ...)
 *   rd: one-pass blend: off for the run: a pipeline of it could not be made
 *     in the background (...)
 *   rd: one-pass blend: 250 pictures drawn with it since its check: its
 *     mark says on
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h> /* _commit */
#else
#include <unistd.h> /* fsync */
#endif

#include "host_fs.h" /* ico_fopen: UTF-8 paths on Windows */
#include "rd_ab_run.h"
#include "rd_internal.h"
#include "rd_native.h"    /* rd__native_self: the native draw's own check */
#include "rd_nodiscard.h" /* rd__nd_applicable: the device's own features */
#include "rd_onepass.h"
#include "rd_onepass_comp.h"   /* the shadow composites' clause */
#include "rd_onepass_screen.h" /* the screen draws' and the fog's clause */
#include "shader_consts.h"     /* ICO_VU_CUT_ONLY: the proven cuts counted */

enum { O_HELD, O_ON, O_OFF };

/* ICO_RD_ONEPASS_SABOTAGE (tests) */
enum { OS_NONE, OS_CONSTANT, OS_CUT, OS_UNMADE, OS_SLIVER, OS_READ, OS_NATIVE, OS_PROVEN };

static struct {
    int state;
    uint32_t classes; /* in use (RD_OP_PLAIN, RD_OP_CUT) */
    uint32_t forced;  /* ICO_RD_ONEPASS=plain|full: the classes, no check */
    int arm;          /* the check's arm drawn (RD_OP_ARM_*), -1 none */
    bool sabNow;      /* the check's taken pairs at 127/255 */
    int sabotage;
    bool cmdFused;       /* the code 36 command being drawn fused */
    uint32_t pictures;   /* pictures drawn with it since the check */
    bool markedOn;       /* "on" written */
    bool wasOn;          /* on at some point of the run (the 10 s clause when off) */
    bool drewNow;        /* the replay being made drew a pair in one pass */
    bool tried;          /* "trying" written */
    char why[384];       /* off's or held's words */
    char markPath[1024]; /* ICO_ONEPASS_MARK: the platform's mark file, "" none */
    char version[64];    /* ICO_ONEPASS_VERSION */
    uint64_t chkOne[2], chkUnfused, chkUnmade; /* the check's, since rd__op_check_take */
    RdOpUse use;                               /* the replay being made, for the judge */
    bool benchOff;                             /* the rc-only bench's candidate */
    bool benchCount; /* the rc bench's rows: pairs counted while held or off */
    bool apartOff;   /* the rc bench's row: code 36's pairs drawn apart kept two-pass */
    int apartEnv;    /* ICO_RD_ONEPASS_APART=0 (the tests' A/B arm), -1 not read */
    /* code 36's cuts drawn apart and proven in front of the eye: admitted
       once the check's proven-cut frame passed (rd__op_cuts_verdict) */
    int cuts;           /* O_HELD until the frame, O_ON, O_OFF (kicks alone) */
    char cutsWhy[256];  /* held's or off's words */
    uint64_t chkProven; /* the check's proven cuts taken, since rd__op_check_proven_cuts */
} s_o = {.arm = -1, .apartEnv = -1};

/* code 36's cuts and kicks drawn apart admitted under the plain class
   (rd_op_admit): not the rc bench's row without them, not the tests'
   ICO_RD_ONEPASS_APART=0 */
static bool apartOn(void)
{
    if (s_o.apartEnv < 0) {
        const char *e = getenv("ICO_RD_ONEPASS_APART"); /* the tests only: no config key */
        s_o.apartEnv = e != NULL && strcmp(e, "0") == 0 ? 0 : 1;
        if (s_o.apartEnv == 0) {
            rd__log("one-pass blend: ICO_RD_ONEPASS_APART=0: code 36's cuts and kicks drawn apart "
                    "kept in two passes");
        }
    }
    return s_o.apartEnv != 0 && !s_o.apartOff;
}

/* a cut drawn apart proven in front of the eye may be admitted (rd_op_apart_safe):
   its frame passed, the check's arm A (which draws that frame), or the
   tests' forced state and the rc bench's rows (no check) */
static bool cutsDrawn(void)
{
    return s_o.cuts == O_ON || s_o.arm == RD_OP_ARM_A || s_o.forced != 0u;
}

/* the native draws' pairs (rd_onepass.h "the native draw's pairs"): held
   until the native draw's check, on, or off with its words */
enum { N_HELD, N_ON, N_OFF };

static struct {
    int state;
    int arm;                /* the native draw's check's: -1 none, 0 one pass, 1 its control */
    uint64_t taken, unmade; /* the arm's, since rd__op_native_taken */
    char why[320];
} s_n = {.arm = -1};

/* off for the run: kept through a renderer made again in the same process */
static char s_runOff[384];

/* the counts: the block's (the window's 10 s line) and the run's (the
   replay tool's stats); written on the replaying thread, read from the
   window's (atomics) */
typedef struct OCounts {
    uint64_t pairs, one, oneCut, tris, unfused, refused[RD_OP_REASONS];
    uint64_t oneNative, trisNative; /* of one and tris: the native draws' */
} OCounts;

static OCounts s_block, s_run;

static void add(uint64_t *a, uint64_t *b, uint64_t v)
{
    __atomic_fetch_add(a, v, __ATOMIC_RELAXED);
    __atomic_fetch_add(b, v, __ATOMIC_RELAXED);
}

static void setOff(const char *why)
{
    s_o.state = O_OFF;
    s_o.classes = 0;
    snprintf(s_o.why, sizeof(s_o.why), "%s", why);
}

static void setRunOff(const char *why)
{
    setOff(why);
    snprintf(s_runOff, sizeof(s_runOff), "%s", s_o.why);
}

/* the mark (port/platform/onepass_mark.h): the stage word and the running
   version, synced where asked (trying, counting, failed) */
static bool writeMark(const char *word, bool sync)
{
    if (s_o.markPath[0] == '\0') {
        return true; /* no platform's mark (the replay tool, the tests) */
    }
    FILE *f = ico_fopen(s_o.markPath, "wb");
    if (f == NULL) {
        rd__log("one-pass blend: its mark %s could not be written (%s)", s_o.markPath, word);
        return false;
    }
    bool ok = (s_o.version[0] != '\0' ? fprintf(f, "%s %s\n", word, s_o.version)
                                      : fprintf(f, "%s\n", word)) > 0;
    ok = fflush(f) == 0 && ok;
    if (sync) {
#ifdef _WIN32
        (void)_commit(_fileno(f));
#else
        (void)fsync(fileno(f));
#endif
    }
    return fclose(f) == 0 && ok;
}

void rd__op_init(void)
{
    s_o.arm = -1;
    s_o.sabNow = false;
    s_o.cmdFused = false;
    s_o.pictures = 0;
    s_o.markedOn = false;
    s_o.wasOn = false;
    s_o.drewNow = false;
    s_o.tried = false;
    s_o.classes = 0;
    s_o.forced = 0;
    memset(s_o.chkOne, 0, sizeof(s_o.chkOne));
    s_o.chkUnfused = s_o.chkUnmade = 0;
    s_o.chkProven = 0;
    s_o.cuts = O_HELD;
    snprintf(s_o.cutsWhy, sizeof(s_o.cutsWhy), "until the check's proven-cut frame");
    memset(&s_o.use, 0, sizeof(s_o.use));
    const char *mark = getenv("ICO_ONEPASS_MARK");
    snprintf(s_o.markPath, sizeof(s_o.markPath), "%s", mark != NULL ? mark : "");
    const char *ver = getenv("ICO_ONEPASS_VERSION");
    snprintf(s_o.version, sizeof(s_o.version), "%.*s", 63,
             ver != NULL && strchr(ver, '\n') == NULL ? ver : "");
    s_o.state = O_HELD;
    snprintf(s_o.why, sizeof(s_o.why), "until its device check");
    const char *sb = getenv("ICO_RD_ONEPASS_SABOTAGE");
    s_o.sabotage = sb == NULL                     ? OS_NONE
                   : strcmp(sb, "constant") == 0  ? OS_CONSTANT
                   : strcmp(sb, "cut") == 0       ? OS_CUT
                   : strcmp(sb, "unmade") == 0    ? OS_UNMADE
                   : strcmp(sb, "sliver") == 0    ? OS_SLIVER
                   : strcmp(sb, "read") == 0      ? OS_READ
                   : strcmp(sb, "native") == 0    ? OS_NATIVE
                   : strcmp(sb, "provencut") == 0 ? OS_PROVEN
                                                  : OS_NONE;
    if (s_o.sabotage != OS_NONE) {
        rd__log("one-pass blend: ICO_RD_ONEPASS_SABOTAGE: %s",
                s_o.sabotage == OS_CONSTANT ? "the constant's alpha 127/255 in the check's arms A "
                                              "and C (both must differ)"
                : s_o.sabotage == OS_CUT    ? "the constant's alpha 127/255 in the check's arm C "
                                              "on its code 36 frames (C must differ, A not)"
                : s_o.sabotage == OS_SLIVER ? "arm C's picture given a texel on the code 36 "
                                              "frames today's two passes drew nothing on (C must "
                                              "differ)"
                : s_o.sabotage == OS_READ   ? "the first frame's reference read taken as failed "
                                              "without a device loss (not checked, no verdict)"
                : s_o.sabotage == OS_NATIVE ? "the constant's alpha 64/255 in every native draw's "
                                              "one-pass key, in play and in the native draw's "
                                              "check (both must differ)"
                : s_o.sabotage == OS_PROVEN ? "the constant's alpha 127/255 in the check's "
                                              "proven-cut frame alone (it must differ, arm A "
                                              "not)"
                                            : "every one-pass pipeline taken as not made in the "
                                              "check (its arms not checked)");
    }
    const char *env = getenv("ICO_RD_ONEPASS");
    const char *row = getenv("ICO_LOSS_ROW");
    const long lost = row != NULL ? strtol(row, NULL, 10) : 0;
    if (s_runOff[0] != '\0') {
        setOff(s_runOff);
    } else if (env != NULL && strcmp(env, "0") == 0) {
        setOff("ICO_RD_ONEPASS=0");
    } else if (lost > 0) {
        char why[256];
        snprintf(why, sizeof(why),
                 "for this start (the loss ladder: %ld start%s in a row before this one lost the "
                 "graphics device or hung its driver, ICO_LOSS_ROW %ld; nothing written to the "
                 "settings)",
                 lost, lost == 1 ? "" : "s", lost);
        setOff(why);
        rd__log("one-pass blend: off %s", s_o.why);
    } else if (env != NULL && (strcmp(env, "plain") == 0 || strcmp(env, "full") == 0)) {
        s_o.forced = strcmp(env, "full") == 0 ? (RD_OP_PLAIN | RD_OP_CUT) : RD_OP_PLAIN;
        s_o.state = O_ON;
        s_o.classes = s_o.forced;
        s_o.wasOn = true;
        snprintf(s_o.why, sizeof(s_o.why), "ICO_RD_ONEPASS=%s", env);
        rd__log("one-pass blend: on without its check (ICO_RD_ONEPASS=%s: %s), its pipelines "
                "made in the draw",
                env, rd_op_classes_name(s_o.classes));
    }
    /* the native draws' pairs: as the run's state, held until the native
       draw's check where the one-pass check decides it */
    s_n.arm = -1;
    s_n.taken = s_n.unmade = 0;
    s_o.benchOff = false;
    if (s_o.state == O_OFF) {
        s_n.state = N_OFF;
        snprintf(s_n.why, sizeof(s_n.why), "the one-pass blend is off");
    } else if (s_o.forced != 0u) {
        s_n.state = N_ON;
        snprintf(s_n.why, sizeof(s_n.why), "%.300s", s_o.why);
    } else {
        s_n.state = N_HELD;
        snprintf(s_n.why, sizeof(s_n.why), "until the native draw's start-up check");
    }
}

bool rd__op_on(void)
{
    return s_o.state == O_ON || s_o.arm >= 0;
}

/* the rc bench's rows without dual-source blending (rd_nodual_bench.h): the
   state they found, given back when they end */
static struct {
    bool on;
    int state, nState;
    uint32_t classes, forced;
    char why[384], nWhy[320];
} s_ob;

bool rd__op_triable(void)
{
    /* never the bench's forced state: the in-play judge and its ledger row
       see the run's own */
    return s_o.state == O_ON && s_o.arm < 0 && s_o.classes != 0u && !s_ob.on;
}

bool rd__op_bench_can(void)
{
    const char *env = getenv("ICO_RD_ONEPASS");
    const char *row = getenv("ICO_LOSS_ROW");
    return s_runOff[0] == '\0' && !(env != NULL && strcmp(env, "0") == 0) &&
           !(row != NULL && strtol(row, NULL, 10) > 0) && g_rd.hasDevice &&
           rhi_backend() == RHI_BACKEND_VULKAN;
}

void rd__op_bench_nodual(int on)
{
    if (on > 0) {
        if (!s_ob.on) {
            s_ob.on = true;
            s_ob.state = s_o.state;
            s_ob.classes = s_o.classes;
            s_ob.forced = s_o.forced;
            memcpy(s_ob.why, s_o.why, sizeof(s_ob.why));
            s_ob.nState = s_n.state;
            memcpy(s_ob.nWhy, s_n.why, sizeof(s_ob.nWhy));
        }
        /* the plain class without the check, as ICO_RD_ONEPASS=plain: its
           pipelines made in the draw (the bench's untimed replay), the
           native draws' pairs with it */
        s_o.state = O_ON;
        s_o.classes = RD_OP_PLAIN;
        s_o.forced = RD_OP_PLAIN;
        s_n.state = N_ON;
        return;
    }
    if (!s_ob.on) {
        return;
    }
    s_ob.on = false;
    s_o.forced = s_ob.forced;
    s_n.state = s_ob.nState;
    memcpy(s_n.why, s_ob.nWhy, sizeof(s_n.why));
    if (s_runOff[0] != '\0') {
        setOff(s_runOff); /* a fault while the rows ran: off for the run, as play's */
        return;
    }
    s_o.state = s_ob.state;
    s_o.classes = s_ob.classes;
    memcpy(s_o.why, s_ob.why, sizeof(s_o.why));
}

bool rd__op_bench_forced(void)
{
    return s_ob.on;
}

bool rd__op_forced(void)
{
    return s_o.forced != 0u;
}

int rd__op_sabotage(void)
{
    return s_o.sabotage;
}

const char *rd__op_state_text(void)
{
    return s_o.state == O_ON ? "on" : s_o.state == O_HELD ? "held" : "off";
}

const char *rd__op_not_applicable_text(void)
{
    if (!g_rd.hasDevice) {
        return NULL;
    }
    if (rhi_backend() != RHI_BACKEND_VULKAN) {
        return "not applicable here: not the Vulkan backend (it is for a Vulkan device without "
               "dual-source blending)";
    }
    if (rd__nd_applicable()) {
        return NULL;
    }
    return g_rd.noDual ? "not applicable here: the device has dual-source blending (the two-pass "
                         "blend is its fallback): it is for a device without it"
                       : "not applicable here: the device blends with two outputs, so no pair is "
                         "drawn in two passes";
}

static void count(int why, uint32_t cls, uint32_t tris, bool native)
{
    if (s_o.arm >= 0) {
        /* the check's (its own counts) */
        if (why == RD_OP_ONE) {
            s_o.chkOne[cls == RD_OP_CUT ? 1 : 0]++;
        } else if (why == RD_OP_UNMADE) {
            s_o.chkUnmade++;
        }
        return;
    }
    add(&s_block.pairs, &s_run.pairs, 1u);
    if (why == RD_OP_ONE) {
        add(&s_block.one, &s_run.one, 1u);
        add(&s_block.tris, &s_run.tris, tris);
        if (native) {
            add(&s_block.oneNative, &s_run.oneNative, 1u);
            add(&s_block.trisNative, &s_run.trisNative, tris);
        }
        if (cls == RD_OP_CUT) {
            add(&s_block.oneCut, &s_run.oneCut, 1u);
        }
    } else if (why > 0 && why < RD_OP_REASONS) {
        add(&s_block.refused[why], &s_run.refused[why], 1u);
    }
}

/* the classes the replay being made may take: the check's arm's, or play's */
static uint32_t useNow(void)
{
    switch (s_o.arm) {
    case RD_OP_ARM_A:
        return RD_OP_PLAIN;
    case RD_OP_ARM_C:
        return RD_OP_PLAIN | RD_OP_CUT;
    case RD_OP_ARM_REF:
    case RD_OP_ARM_B:
        return 0u;
    default:
        return s_o.state == O_ON ? s_o.classes : 0u;
    }
}

/* the one-pass key of a pair's colour pass: A in the mask, the bit */
static RdPipeKeyInt onepassKey(const RdPipeKeyInt *k)
{
    RdPipeKeyInt t = *k;
    t.gs.colorMask = (uint8_t)(t.gs.colorMask | 8u);
    t.gs.nodual = (uint8_t)(t.gs.nodual | RD_NODUAL_ONEPASS);
    return t;
}

/* whether key t's pipeline is made (asked for in the background when not;
   the forced tests' made in the draw by rd__get_pipeline, the gathering's
   named) */
static bool madeOrAsked(const RdPipeKeyInt *t)
{
    if (rd__pipeline_gathering() || s_o.forced) {
        return true;
    }
    if (s_o.arm >= 0 && s_o.sabotage == OS_UNMADE && (t->gs.nodual & RD_NODUAL_ONEPASS)) {
        (void)rd__pipeline_twin(t);
        return false; /* the tests' =unmade */
    }
    return rd__pipeline_twin(t).id != 0;
}

void rd__op_bench_count(int on)
{
    s_o.benchCount = on > 0;
}

void rd__op_run_counts(uint64_t *pairs, uint64_t *one, uint64_t *oneNative, uint64_t *refused)
{
    *pairs = __atomic_load_n(&s_run.pairs, __ATOMIC_RELAXED);
    *one = __atomic_load_n(&s_run.one, __ATOMIC_RELAXED);
    *oneNative = __atomic_load_n(&s_run.oneNative, __ATOMIC_RELAXED);
    for (int i = 0; i < RD_OP_REASONS; i++) {
        refused[i] = __atomic_load_n(&s_run.refused[i], __ATOMIC_RELAXED);
    }
}

/* the rc bench's rows with the blend held or off (rd__op_bench_count): each
   pair of dp[0 .. np) counted by its proof's reason, a pair the proof takes
   as its class not in use (a fused one as fused, one a corner of which may
   be behind the eye as such); nothing changed */
static void countOnly(const RdDrawPass *dp, int np, uint8_t hi, uint32_t vuBits, uint32_t count3,
                      bool particle, bool proven, const RdPipeKeyInt *keys, bool native)
{
    for (int i = 0; i + 1 < np; i++) {
        if (!rd__no_dual_second(dp, i + 1)) {
            continue;
        }
        RdDrawPass c = dp[i], a = dp[i + 1];
        if (keys != NULL) {
            c.key = keys[i];
            a.key = keys[i + 1];
        }
        int why = rd_op_why(&c, &a, hi, g_rd.passSamples);
        const uint32_t cls = rd_op_class_of(vuBits, s_o.cmdFused);
        if (why == RD_OP_ONE && cls == 0u) {
            why = RD_OP_FUSED;
        } else if (why == RD_OP_ONE && !rd_op_safe_draw(vuBits, particle, proven)) {
            why = RD_OP_EYE;
        } else if (why == RD_OP_ONE) {
            why = RD_OP_CLASS;
        }
        count(why, cls, count3 / 3u, native);
    }
}

void rd__op_take(RdDrawPass *dp, int *np, uint8_t hi, uint32_t vuBits, uint32_t count3,
                 bool particle, bool proven)
{
    const bool check = s_o.arm >= 0;
    if ((!check && s_o.state != O_ON) || s_o.benchOff) {
        if (!check && s_o.benchCount) {
            countOnly(dp, *np, hi, vuBits, count3, particle, proven, NULL, false);
        }
        return; /* held, off (or the bench's candidate): nothing asked, nothing counted */
    }
    const uint32_t use = useNow();
    if (check && use == 0u) {
        return; /* the check's REF and B: every pair in two passes */
    }
    /* the in-play judge (the tests' forced state too: ICO_RD_AB=off puts
       every replay at its off arm, rd_onepass_ab); not the rc bench's rows */
    const bool judged = !check && !s_ob.on;
    for (int i = 0; i + 1 < *np; i++) {
        if (!rd__no_dual_second(dp, i + 1)) {
            continue;
        }
        int why = rd_op_why(&dp[i], &dp[i + 1], hi, g_rd.passSamples);
        const uint32_t cls = rd_op_class_of(vuBits, s_o.cmdFused);
        const bool safe = rd_op_safe_draw(vuBits, particle, proven);
        /* a cut drawn apart through its proof only once the device drew one
           (rd_op_apart_safe; else "class not in use") */
        const uint32_t adm = rd_op_admit(
            cls, use,
            cls == RD_OP_CUT ? rd_op_apart_safe(vuBits, particle, proven, cutsDrawn()) : safe,
            apartOn());
        if (why == RD_OP_ONE && cls == 0u) {
            why = RD_OP_FUSED;
        } else if (why == RD_OP_ONE && adm == 0u) {
            why = RD_OP_CLASS;
        } else if (why == RD_OP_ONE && adm == RD_OP_PLAIN && !safe) {
            why = RD_OP_EYE; /* the plain class, in play and in arm A alike */
        }
        const RdPipeKeyInt t = onepassKey(&dp[i].key);
        if (why == RD_OP_ONE && !madeOrAsked(&t)) {
            why = RD_OP_UNMADE;
        } else if (why == RD_OP_ONE && judged && rd__ab_off(RD_AB_ONEPASS)) {
            why = RD_OP_TRIAL; /* the in-play judge's off arm: two passes */
        }
        if (judged) {
            /* the judge times a replay only when every pair it would take
               had its pipeline (one not made yet takes the replay out) */
            rd_op_use_note(&s_o.use, why);
            if (rd_op_use_counts(&s_o.use)) {
                rd__ab_used(RD_AB_ONEPASS);
            } else if (why == RD_OP_UNMADE) {
                rd__ab_unused(RD_AB_ONEPASS);
                rd__ab_unmade();
            }
        }
        count(why, cls, count3 / 3u, false);
        if (why != RD_OP_ONE) {
            continue;
        }
        if (check && cls == RD_OP_CUT && adm == RD_OP_PLAIN &&
            (vuBits & (uint32_t)ICO_VU_CUT_ONLY) != 0u) {
            s_o.chkProven++; /* a cut admitted through its proof */
        }
        /* the colour pass carries A (the constant at bind, rd__op_bind), the
           alpha pass dropped: the passes after it moved down */
        dp[i].key = t;
        for (int j = i + 1; j + 1 < *np; j++) {
            dp[j] = dp[j + 1];
        }
        (*np)--;
        if (!check) {
            s_o.drewNow = true;
        }
    }
}

void rd__op_take_native(RdDrawPass *dp, int *np, RdPipeKeyInt *keys, RhiPipeline *pipes, uint8_t hi,
                        uint32_t vuBits, uint32_t count3, bool exact)
{
    const bool check = s_n.arm >= 0;
    /* in play: on (the one-pass check's verdict), not in a check's replay
       (the native draw's own check draws its arm alone), not the bench's
       candidate */
    if (!check && (s_o.state != O_ON || s_o.arm >= 0 || rd__native_self() != 0)) {
        if (s_o.benchCount && s_o.state != O_ON && s_o.arm < 0 && rd__native_self() == 0) {
            countOnly(dp, *np, hi, vuBits, count3, false, exact, keys, true);
        }
        return;
    }
    if (s_o.benchOff) {
        return;
    }
    const uint32_t use = check ? RD_OP_PLAIN : s_o.classes;
    for (int i = 0; i + 1 < *np; i++) {
        if (!rd__no_dual_second(dp, i + 1)) {
            continue;
        }
        /* the proof on the passes as drawn: their native keys */
        RdDrawPass c = dp[i], a = dp[i + 1];
        c.key = keys[i];
        a.key = keys[i + 1];
        int why = rd_op_why(&c, &a, hi, g_rd.passSamples);
        const uint32_t cls = rd_op_class_of(vuBits, s_o.cmdFused);
        const bool safe = rd_op_safe_draw(vuBits, false, exact);
        const bool admSafe =
            cls == RD_OP_CUT ? rd_op_apart_safe(vuBits, false, exact, cutsDrawn()) : safe;
        if (why == RD_OP_ONE && cls == 0u) {
            why = RD_OP_FUSED;
        } else if (why == RD_OP_ONE && rd_op_admit(cls, use, admSafe, apartOn()) == 0u) {
            why = RD_OP_CLASS;
        } else if (why == RD_OP_ONE && !safe) {
            why = RD_OP_EYE;
        } else if (why == RD_OP_ONE && !check && s_n.state != N_ON) {
            why = RD_OP_NATIVE; /* held until the native draw's check, or off */
        }
        const RdPipeKeyInt t = onepassKey(&keys[i]);
        RhiPipeline p = {0};
        if (why == RD_OP_ONE) {
            /* the check's and the tests' forced state: made in the draw (a
               start-up compile); play's: made in the background, asked for
               where not (a gathering's replay gathers it) */
            if (check) {
                p = rd__get_pipeline(&t);
                why = p.id || rd__pipeline_gathering() ? why : RD_OP_UNMADE;
            } else if (s_o.forced) {
                p = rd__get_pipeline(&t); /* as the reference's forced pairs */
            } else {
                p = rd__pipeline_twin(&t);
                why = p.id || rd__pipeline_gathering() ? why : RD_OP_UNMADE;
            }
        }
        if (why == RD_OP_ONE && !check && rd__ab_off(RD_AB_ONEPASS)) {
            why = RD_OP_TRIAL; /* the in-play judge's off arm: two passes */
        }
        if (check) {
            s_n.taken += why == RD_OP_ONE ? 1u : 0u;
            s_n.unmade += why == RD_OP_UNMADE ? 1u : 0u;
        } else {
            rd_op_use_note(&s_o.use, why);
            if (rd_op_use_counts(&s_o.use)) {
                rd__ab_used(RD_AB_ONEPASS);
            } else if (why == RD_OP_UNMADE) {
                rd__ab_unused(RD_AB_ONEPASS);
                rd__ab_unmade();
            }
            count(why, cls, count3 / 3u, true);
        }
        if (why != RD_OP_ONE) {
            continue;
        }
        /* the colour pass carries A (the constant at bind), the alpha pass
           dropped from the plan, the keys and the pipelines alike */
        dp[i].key = onepassKey(&dp[i].key);
        keys[i] = t;
        pipes[i] = p;
        for (int j = i + 1; j + 1 < *np; j++) {
            dp[j] = dp[j + 1];
            keys[j] = keys[j + 1];
            pipes[j] = pipes[j + 1];
        }
        (*np)--;
        if (!check) {
            s_o.drewNow = true;
        }
    }
}

bool rd__op_native_checkable(void)
{
    return s_o.state == O_ON && (s_o.classes & RD_OP_PLAIN) != 0u && s_o.forced == 0u &&
           s_n.state == N_HELD && g_rd.hasDevice;
}

void rd__op_native_arm(int arm)
{
    s_n.arm = arm == 0 || arm == 1 ? arm : -1;
}

uint64_t rd__op_native_taken(uint64_t *unmade)
{
    const uint64_t n = s_n.taken;
    if (unmade != NULL) {
        *unmade = s_n.unmade;
    }
    s_n.taken = s_n.unmade = 0;
    return n;
}

void rd__op_native_verdict(bool pass, const char *why)
{
    s_n.arm = -1;
    if (s_n.state != N_HELD) {
        return; /* off with the run's one-pass blend, or forced on */
    }
    if (pass && s_o.state == O_ON) {
        s_n.state = N_ON;
        snprintf(s_n.why, sizeof(s_n.why), "%.300s", why != NULL ? why : "");
        rd__log("one-pass blend: native draws: on (start-up check: %s)", s_n.why);
    } else {
        s_n.state = N_OFF;
        snprintf(s_n.why, sizeof(s_n.why), "for the run (start-up check: %.260s)",
                 why != NULL ? why : "");
        rd__log("one-pass blend: native draws: off %s; the reference path's pairs as its check "
                "decided",
                s_n.why);
    }
}

const char *rd__op_native_state_text(void)
{
    static char buf[352];
    if (s_o.state == O_OFF || s_n.state == N_OFF) {
        snprintf(buf, sizeof(buf), "off (%.300s)", s_o.state == O_OFF ? s_o.why : s_n.why);
    } else if (s_n.state == N_ON) {
        snprintf(buf, sizeof(buf), "on");
    } else {
        snprintf(buf, sizeof(buf), "held (%.300s)", s_n.why);
    }
    return buf;
}

void rd__op_bench_apart_off(int off)
{
    s_o.apartOff = off > 0;
}

void rd__op_bench_off(int off)
{
    s_o.benchOff = off > 0;
}

bool rd__op_unfuse(const RdDrawPass *cut, int nc, const RdDrawPass *kick, int nk, uint8_t hi)
{
    const bool check = s_o.arm >= 0;
    if (check ? (s_o.arm != RD_OP_ARM_B && s_o.arm != RD_OP_ARM_C)
              : (s_o.state != O_ON || (s_o.classes & RD_OP_CUT) == 0u)) {
        return false;
    }
    /* the cut's pair as one pass would take it, the kick one pass of its
       own (blending off) */
    if (nc != 2 || nk != 1 || !rd__no_dual_second(cut, 1) ||
        rd_op_why(&cut[0], &cut[1], hi, g_rd.passSamples) != RD_OP_ONE) {
        return false;
    }
    if (!check && rd__ab_off(RD_AB_ONEPASS)) {
        /* the judge's off arm: fused as today, the replay noted as one the
           rule would have changed (the on arm's unfused cut is noted by its
           take) */
        rd_op_use_note(&s_o.use, RD_OP_TRIAL);
        if (rd_op_use_counts(&s_o.use)) {
            rd__ab_used(RD_AB_ONEPASS);
        }
        return false;
    }
    /* both pipelines made (never made in the draw: a phone's compile is a
       second or more); B keeps the cut's two passes, its keys the fused
       ones' */
    const RdPipeKeyInt t = onepassKey(&cut[0].key);
    const bool cutMade = check && s_o.arm == RD_OP_ARM_B ? true : madeOrAsked(&t);
    const bool kickMade = cutMade && madeOrAsked(&kick[0].key);
    if (!cutMade || !kickMade) {
        if (check) {
            s_o.chkUnmade++;
        } else {
            add(&s_block.refused[RD_OP_UNMADE], &s_run.refused[RD_OP_UNMADE], 1u);
            rd__ab_unmade();
        }
        return false;
    }
    if (check) {
        s_o.chkUnfused++;
    } else {
        add(&s_block.unfused, &s_run.unfused, 1u);
    }
    return true;
}

void rd__op_cut_fused(bool fused)
{
    s_o.cmdFused = fused;
}

void rd__op_bind(RhiCommandList cl, const RdPipeKeyInt *k)
{
    if (k == NULL || (k->gs.nodual & RD_NODUAL_ONEPASS) == 0u || (k->gs.colorMask & 8u) == 0u) {
        return;
    }
    /* the alpha factor's constant (RHI_BF_CONSTANT reads the constant's
       alpha for the alpha channel); the check's control one lower */
    /* the native draw's check's control one lower too; the tests'
       =native sabotage far lower (64/255: every As from 2 up stored apart,
       so a fixture's picture shows it) on every native draw's key */
    const bool nat = rd__vs_is_native(k->vs);
    const bool low = s_o.sabNow || (nat && s_n.arm == 1);
    const float a = nat && s_o.sabotage == OS_NATIVE && s_o.arm < 0 ? 64.0f / 255.0f
                    : low                                           ? 127.0f / 255.0f
                                                                    : 128.0f / 255.0f;
    const float c[4] = {a, a, a, a};
    rhi_cmd_set_blend_constant(cl, c);
}

void rd__op_fault(const char *what)
{
    if (s_o.state == O_OFF) {
        return;
    }
    char why[384];
    snprintf(why, sizeof(why), "for the run: %.360s", what);
    setRunOff(why);
    rd__log("one-pass blend: off %s (the mark is not changed: a background compile that failed "
            "once is this run's; the next start checks it again)",
            s_o.why);
}

void rd__op_replay_begin(void)
{
    memset(&s_o.use, 0, sizeof(s_o.use));
    s_o.cmdFused = false;
    if (s_o.drewNow) {
        s_o.drewNow = false;
        if (s_o.state == O_ON && s_o.forced == 0u && !s_o.markedOn &&
            ++s_o.pictures >= RD_OP_PROBATION) {
            s_o.markedOn = true;
            (void)writeMark("on", false);
            rd__log("one-pass blend: %u pictures drawn with it since its check: its mark says on",
                    (unsigned)RD_OP_PROBATION);
        }
    }
}

/* ------------------------------------------------------ the check's part */

void rd__op_check_arm(int arm, bool sabotage)
{
    s_o.arm = arm >= 0 && arm < RD_OP_ARMS ? arm : -1;
    s_o.sabNow = s_o.arm >= 0 && sabotage;
}

void rd__op_check_take(uint64_t one[2], uint64_t *unfused, uint64_t *unmade)
{
    one[0] = s_o.chkOne[0];
    one[1] = s_o.chkOne[1];
    *unfused = s_o.chkUnfused;
    *unmade = s_o.chkUnmade;
    memset(s_o.chkOne, 0, sizeof(s_o.chkOne));
    s_o.chkUnfused = s_o.chkUnmade = 0;
}

uint64_t rd__op_check_proven_cuts(void)
{
    const uint64_t n = s_o.chkProven;
    s_o.chkProven = 0;
    return n;
}

void rd__op_cuts_verdict(bool pass, const char *why)
{
    if (s_o.cuts != O_HELD) {
        return; /* decided once a run */
    }
    s_o.cuts = pass ? O_ON : O_OFF;
    snprintf(s_o.cutsWhy, sizeof(s_o.cutsWhy), "%.250s", why != NULL ? why : "");
    rd__log("one-pass blend: code 36's cuts drawn apart and proven in front of the eye: %s (%s)",
            pass ? "in use with the plain class"
                 : "kept in two passes for the run, its kicks drawn apart alone in use",
            s_o.cutsWhy);
}

const char *rd__op_cuts_text(void)
{
    static char buf[300];
    snprintf(buf, sizeof(buf), "%s%.256s%s",
             s_o.cuts == O_ON     ? "in use"
             : s_o.cuts == O_HELD ? "held ("
                                  : "kicks alone (",
             s_o.cuts == O_ON ? "" : s_o.cutsWhy, s_o.cuts == O_ON ? "" : ")");
    return buf;
}

bool rd__op_try_begin(void)
{
    if (s_o.state == O_OFF || !g_rd.hasDevice) {
        return false;
    }
    /* the mark first: a crash or a hang inside the check leaves it for the
       next start */
    if (!s_o.tried && !writeMark("trying", true)) {
        return false;
    }
    s_o.tried = true;
    return true;
}

void rd__op_verdict(uint32_t classes, bool measured, const char *why)
{
    if (s_o.state == O_OFF && s_o.tried && s_o.markPath[0] != '\0') {
        /* turned off during the check (a background fault): no verdict of
           the check's, never "trying" left for a later end to be blamed on */
        (void)ico_remove(s_o.markPath);
    }
    if (s_o.state == O_OFF || s_o.forced) {
        return;
    }
    classes &= RD_OP_PLAIN | RD_OP_CUT;
    if (classes != 0u) {
        s_o.state = O_ON;
        s_o.classes = classes;
        s_o.wasOn = true;
        s_o.why[0] = '\0';
        s_o.pictures = 0;
        if (s_o.tried) {
            (void)writeMark("counting", true);
        }
    } else {
        char w[300];
        snprintf(w, sizeof(w), "for the run (its check: %.250s)", why);
        setRunOff(w);
        if (s_o.tried && measured) {
            (void)writeMark("failed", true);
        } else if (s_o.tried && s_o.markPath[0] != '\0') {
            /* no verdict: not tried as far as the next start goes */
            (void)ico_remove(s_o.markPath);
        }
    }
}

void rd__op_selftest_skip(const char *why)
{
    if (s_o.state == O_HELD) {
        char w[300];
        snprintf(w, sizeof(w), "for the run (check not run: %.250s)", why);
        setOff(w); /* not a fault: a renderer made again checks it */
        rd__log("one-pass blend: off %s", s_o.why);
    }
    rd__op_start_line();
}

void rd__op_start_line(void)
{
    if (s_o.state == O_ON) {
        rd__log("one-pass blend: on (%s%s%s), %u of its pipelines alive",
                rd_op_classes_name(s_o.classes), s_o.forced ? ", " : "", s_o.forced ? s_o.why : "",
                (unsigned)rd__pipeline_count_onepass());
    } else {
        rd__log("one-pass blend: %s (%s), %u of its pipelines alive", rd__op_state_text(), s_o.why,
                (unsigned)rd__pipeline_count_onepass());
    }
}

/* -------------------------------------------------------------- the lines */

static uint64_t takeN(uint64_t *v)
{
    return __atomic_exchange_n(v, 0u, __ATOMIC_RELAXED);
}

size_t rd_op_text(char *out, size_t cap, unsigned n)
{
    if (cap == 0) {
        return 0;
    }
    OCounts c;
    c.pairs = takeN(&s_block.pairs);
    c.one = takeN(&s_block.one);
    c.oneCut = takeN(&s_block.oneCut);
    c.tris = takeN(&s_block.tris);
    c.unfused = takeN(&s_block.unfused);
    c.oneNative = takeN(&s_block.oneNative);
    c.trisNative = takeN(&s_block.trisNative);
    uint64_t refused = 0;
    for (int i = 0; i < RD_OP_REASONS; i++) {
        c.refused[i] = takeN(&s_block.refused[i]);
        refused += i > 0 ? c.refused[i] : 0u;
    }
    out[0] = '\0';
    if (s_o.state != O_ON) {
        if (!s_o.wasOn) {
            return 0;
        }
        const int k = snprintf(out, cap, "; one-pass blend %s (%s)", rd__op_state_text(), s_o.why);
        return k < 0 ? 0u : ((size_t)k < cap ? (size_t)k : cap - 1u);
    }
    const double d = n ? (double)n : 1.0;
    int at =
        snprintf(out, cap,
                 "; one-pass blend (%s): %.0f pairs a picture in one pass (%.0f of code 36), "
                 "%.0f triangles, %.0f code 36 commands unfused, %.0f of the pairs native "
                 "draws' (%.0f triangles) (%.0f pairs kept two-pass a picture:",
                 s_o.classes == (RD_OP_PLAIN | RD_OP_CUT) ? "both classes"
                 : s_o.classes == RD_OP_PLAIN             ? "outside code 36"
                                                          : "code 36",
                 (double)c.one / d, (double)c.oneCut / d, (double)c.tris / d, (double)c.unfused / d,
                 (double)c.oneNative / d, (double)c.trisNative / d, (double)refused / d);
    for (int i = 1; i < RD_OP_REASONS && at > 0 && (size_t)at < cap; i++) {
        at += snprintf(out + at, cap - (size_t)at, "%s %s %.0f", i > 1 ? "," : "",
                       rd_op_reason_name(i), (double)c.refused[i] / d);
    }
    if (at > 0 && (size_t)at < cap) {
        at += snprintf(out + at, cap - (size_t)at, ")");
    }
    if (at > 0 && (size_t)at < cap) {
        /* the shadow composites' pairs (rd_onepass_comp.c) */
        at += (int)rd__opc_text(out + at, cap - (size_t)at, n);
    }
    if (at > 0 && (size_t)at < cap) {
        /* the other screen draws' and the fog's (rd_onepass_screen.c) */
        at += (int)rd__ops_text(out + at, cap - (size_t)at, n);
    }
    return at < 0 ? 0u : ((size_t)at < cap ? (size_t)at : cap - 1u);
}

int rd__op_stats_text(char *out, size_t cap)
{
    const OCounts *c = &s_run;
    char refused[320];
    int at = 0;
    refused[0] = '\0';
    for (int i = 1; i < RD_OP_REASONS && at >= 0 && (size_t)at < sizeof(refused); i++) {
        at += snprintf(refused + at, sizeof(refused) - (size_t)at, "%s%s %llu", i > 1 ? ", " : "",
                       rd_op_reason_name(i), (unsigned long long)c->refused[i]);
    }
    const char *na = rd__op_not_applicable_text();
    return snprintf(
        out, cap,
        "one-pass blend %s (%s): %llu pairs in one pass of %llu (%llu of code 36), "
        "%llu triangles, %llu code 36 commands unfused, %llu of the pairs native draws' (%llu "
        "triangles; native draws %s); kept two-pass: %s; %u of its pipelines alive%s%s%s",
        rd__op_state_text(), s_o.state == O_ON ? rd_op_classes_name(s_o.classes) : s_o.why,
        (unsigned long long)c->one, (unsigned long long)c->pairs, (unsigned long long)c->oneCut,
        (unsigned long long)c->tris, (unsigned long long)c->unfused,
        (unsigned long long)c->oneNative, (unsigned long long)c->trisNative,
        rd__op_native_state_text(), refused, (unsigned)rd__pipeline_count_onepass(), na ? " (" : "",
        na ? na : "", na ? ")" : "");
}
