/*
 * port/platform/attempt_ledger.c
 *
 * The attempt ledger (attempt_ledger.h): the rows' table and their texts.
 */
#include "attempt_ledger.h"

#include "rhi_device_table.h" /* port/rhi: the words where no row sets a choice */
#include "stall_coincide.h"   /* the stall lines' rule, for the stalls clause */

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* A row's words: its name, its first count's words ("threads moved"; NULL:
   a static row, no count printed) and its second's (NULL none), each
   printed after the number */
typedef struct AttRow {
    const char *name, *unit, *unit2;
} AttRow;

/* A row's third count's words (NULL none) and whether its counts are the
   run's totals rather than the block's (k_more, the few rows with either) */
typedef struct AttMore {
    const char *unit3;
    int total;
} AttMore;

/* one row an attempt: add one here and one enum value in the header */
static const AttRow k_rows[ICO_ATT_COUNT] = {
    [ICO_ATT_FEW_CORES] = {"few-cores rule", "threads moved", NULL},
    [ICO_ATT_PIPE_SET_CORES] = {"pipeline set on every core", "workers", "sets"},
    /* the slow-scene dumps alone: F12's and the skin check's captures go
       another way (window_dump_auto.c skin_capture, window_host.c
       frame_dump) and are not counted (issue 123's v0.11.6 log: "0
       captures" beside two of those) */
    [ICO_ATT_CAPTURE_TWO_STEP] = {"slow-scene capture in two steps", "slow-scene captures",
                                  "made here"},
    [ICO_ATT_FLAT0] = {"flat outputs at the provoking corner", NULL, NULL},
    [ICO_ATT_DATE_ONE] = {"one DATE set-up", "shared", "retaken by the guard"},
    [ICO_ATT_EMPTY_SKIP] = {"empty composites skipped", "skipped", NULL},
    [ICO_ATT_NO_VOLUME_BREAK] = {"no-volume break", "pictures", NULL},
    /* the second count the block's stalls (ico_attempt_block_text's), on
       the row that judges the hangs (the queue priority's row counted them
       until its removal in v0.11.8) */
    [ICO_ATT_ADRENO_A] = {"Qualcomm passes as VkRenderPass objects", "passes",
                          "stalls in the block"},
    /* removed in v0.11.8 (issues 215 and 123): the row stays so two logs
       compare row by row; no count */
    [ICO_ATT_ADRENO_B] = {"Qualcomm queue at high priority", NULL, NULL},
    [ICO_ATT_SUBPASS] = {"subpass read", "DATE set-ups in the pass", NULL},
    [ICO_ATT_BLEND_CONST] = {"blend constant", "draws", NULL},
    [ICO_ATT_COMPACTION] = {"index compaction", "triangles left out", NULL},
    [ICO_ATT_VU_COMPUTE_CLASS] = {"VU record by compute on the PowerVR", "dispatches", NULL},
    [ICO_ATT_TURN_FOLD] = {"turn in the present's blit", "presents", "kept the turn pass"},
    [ICO_ATT_REC_NEED] = {"VU record sized from need", "growths in play", NULL},
    [ICO_ATT_PACE_GPU] = {"in-between pictures for the GPU's predicted end", "pictures placed",
                          "at the bound"},
    [ICO_ATT_AS_MADE_TIMER] = {"in-between pictures on their own timer", "pictures timed",
                               "held in their frame's tick"},
    [ICO_ATT_PACE_SCREEN] = {"in-between pictures for the screen's refresh", "pictures placed",
                             "held at their frame's edges"},
    [ICO_ATT_PACE_EVEN] = {"an even number of refreshes a picture", "pictures aimed",
                           "late for their refresh"},
    [ICO_ATT_PASTE_SPEC] = {"the glow's paste by its own entry", "pastes",
                            "kept on the general entry"},
    [ICO_ATT_CHAIN3] = {"the glow chain in three passes", "chains", NULL},
    [ICO_ATT_VOLUME_FS] = {"the shadow volumes by the stencil-only entry", "volume draws",
                           "kept on sprite_ps"},
    [ICO_ATT_COMP_SPEC] = {"the shadow composites by their own entry", "draws",
                           "kept on sprite_ps"},
    [ICO_ATT_ROBUST_LINE] = {"the old robust-access line taken off", NULL, NULL},
    [ICO_ATT_SKIN_RESET_SKIP] = {"no capture after a stall", "checks skipped after a reset", NULL},
    [ICO_ATT_PICTURE_HEALTH] = {"picture health", "3D pictures with stamps unwritten",
                                "GPU clock restarts"},
    [ICO_ATT_PIN_RELEASE] = {"pins let go at one picture a tick", "times let go", "taken again"},
    [ICO_ATT_SHADOW_COUNT] = {"the shadow levels' count from the stencil", "steps from the stencil",
                              "full-size passes drawn after all"},
    [ICO_ATT_SET_SIZE] = {"the start-up set sized by the memory fall", "left to first use",
                          "made on first use"},
    [ICO_ATT_PLAIN_CAMERA] = {"the camera rule for static meshes on the plain set",
                              "mesh and grid draws by the camera", "skinned draws kept"},
    [ICO_ATT_SCENE_HOLD] = {"the paused scene held under the menu", "pictures held",
                            "drawn in full while paused"},
    [ICO_ATT_SKIN_PHONE] = {"the skin check's own pipelines left out on a phone",
                            "box checks not drawn", "twins not drawn"},
    /* one verdict a run (rd_ab.c, JUDGEONCE): a verdict "with it" or
       "without it", each kept for every stage after it; the counts restart
       with a renderer made again */
    [ICO_ATT_AB_ZERO] = {"the zero-area cull timed in play", "verdicts with it so far",
                         "without it"},
    [ICO_ATT_AB_NODISCARD] = {"the discard-free twins timed in play", "verdicts with them so far",
                              "without them"},
    [ICO_ATT_AB_FASTPS] = {"the fast pixel build timed in play", "verdicts with it so far",
                           "without it"},
    [ICO_ATT_AB_ND_CAMERA] = {"the discard-free twins' camera rule class timed in play",
                              "verdicts with them so far", "without them"},
    [ICO_ATT_AB_ONEPASS] = {"the one-pass blend timed in play", "verdicts with it so far",
                            "without it"},
    [ICO_ATT_NATIVE_DRAW] = {"the native draw of the world meshes", "draws",
                             "kept on the reference path"},
};

static const AttMore k_more[ICO_ATT_COUNT] = {
    /* the run's totals: a verdict is once a stage, the block's would be 0
       nearly always */
    [ICO_ATT_AB_ZERO] = {"trials run", 1},    [ICO_ATT_AB_NODISCARD] = {"trials run", 1},
    [ICO_ATT_AB_FASTPS] = {"trials run", 1},  [ICO_ATT_AB_ND_CAMERA] = {"trials run", 1},
    [ICO_ATT_AB_ONEPASS] = {"trials run", 1},
};

/* the rows' live values (__atomic), and the block text's last counts (the
   window thread's alone) */
static struct {
    int state;
    const char *why;
    uint64_t n, n2, n3;
    uint64_t lastN, lastN2, lastN3;
} s_att[ICO_ATT_COUNT] = {
    [ICO_ATT_ADRENO_B] = {ICO_ATT_REMOVED, ICO_ATT_QPRIO_REMOVED_WHY, 0, 0, 0, 0, 0, 0},
    [ICO_ATT_BLEND_CONST] = {ICO_ATT_NOT_BUILT, NULL, 0, 0, 0, 0, 0, 0},
    [ICO_ATT_CHAIN3] = {ICO_ATT_NOT_BUILT, NULL, 0, 0, 0, 0, 0, 0},
};

/* the shipped build's flat outputs or the tests' twins, as the renderer
   said at its start (-1: not said yet) */
static int s_flat0On = -1;

/* a row's state and why at the start */
static int startState(int i)
{
    if (i == ICO_ATT_ADRENO_B) {
        return ICO_ATT_REMOVED;
    }
    return i == ICO_ATT_BLEND_CONST || i == ICO_ATT_CHAIN3 ? ICO_ATT_NOT_BUILT : ICO_ATT_NOT_SET;
}

static const char *startWhy(int i)
{
    return i == ICO_ATT_ADRENO_B ? ICO_ATT_QPRIO_REMOVED_WHY : NULL;
}

static uint32_t s_serial; /* __atomic */

static int idOk(int id)
{
    return id >= 0 && id < ICO_ATT_COUNT;
}

void ico_attempt_state(int id, IcoAttemptState state, const char *why)
{
    if (!idOk(id)) {
        return;
    }
    __atomic_store_n(&s_att[id].why, why, __ATOMIC_RELEASE);
    if (__atomic_exchange_n(&s_att[id].state, (int)state, __ATOMIC_ACQ_REL) != (int)state) {
        __atomic_fetch_add(&s_serial, 1u, __ATOMIC_RELAXED);
    }
}

void ico_attempt_fire(int id, uint64_t n)
{
    if (idOk(id)) {
        __atomic_fetch_add(&s_att[id].n, n, __ATOMIC_RELAXED);
    }
}

void ico_attempt_fire2(int id, uint64_t n)
{
    if (idOk(id)) {
        __atomic_fetch_add(&s_att[id].n2, n, __ATOMIC_RELAXED);
    }
}

void ico_attempt_fire3(int id, uint64_t n)
{
    if (idOk(id)) {
        __atomic_fetch_add(&s_att[id].n3, n, __ATOMIC_RELAXED);
    }
}

IcoAttemptState ico_attempt_state_of(int id)
{
    return idOk(id) ? (IcoAttemptState)__atomic_load_n(&s_att[id].state, __ATOMIC_ACQUIRE)
                    : ICO_ATT_NOT_SET;
}

const char *ico_attempt_why_of(int id)
{
    return idOk(id) ? __atomic_load_n(&s_att[id].why, __ATOMIC_ACQUIRE) : NULL;
}

const char *ico_attempt_name(int id)
{
    return idOk(id) ? k_rows[id].name : NULL;
}

const char *ico_attempt_state_word(IcoAttemptState s)
{
    switch (s) {
    case ICO_ATT_ON:
        return "on";
    case ICO_ATT_OFF_DEFAULT:
        return "off by default";
    case ICO_ATT_REFUSED:
        return "refused by its self-test";
    case ICO_ATT_NA:
        return "not applicable here";
    case ICO_ATT_NOT_BUILT:
        return "not in this build";
    case ICO_ATT_REMOVED:
        return "removed";
    default:
        return "not reported";
    }
}

uint32_t ico_attempt_serial(void)
{
    return __atomic_load_n(&s_serial, __ATOMIC_ACQUIRE);
}

/* snprintf into out at *at, *at kept at most cap - 1 (the total as
   snprintf's in *total) */
typedef struct Put {
    char *out;
    size_t cap, at, total;
} Put;

static void put(Put *p, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    const int w = vsnprintf(p->out + p->at, p->cap - p->at, fmt, ap);
    va_end(ap);
    if (w < 0) {
        return;
    }
    p->total += (size_t)w;
    p->at = p->at + (size_t)w < p->cap ? p->at + (size_t)w : p->cap - 1u;
}

/* row i's start words ("; name state (why)"; no "; " for the first) */
static void startRow(Put *p, int i, int first)
{
    if (!idOk(i)) {
        return;
    }
    const IcoAttemptState st = ico_attempt_state_of(i);
    const char *why = __atomic_load_n(&s_att[i].why, __ATOMIC_ACQUIRE);
    put(p, "%s %s %s", first ? "" : ";", k_rows[i].name, ico_attempt_state_word(st));
    if (st != ICO_ATT_NOT_SET && why != NULL && why[0] != '\0') {
        put(p, " (%s)", why);
    }
}

size_t ico_attempt_start_text(char *out, size_t cap)
{
    if (cap == 0) {
        return 0;
    }
    Put p = {out, cap, 0, 0};
    out[0] = '\0';
    put(&p, "attempts at the start:");
    for (int i = 0; i < ICO_ATT_COUNT; i++) {
        startRow(&p, i, i == 0);
    }
    return p.at;
}

size_t ico_attempt_start_part(char *out, size_t cap, int *row)
{
    if (cap == 0 || row == NULL || *row < 0 || *row >= ICO_ATT_COUNT) {
        if (cap > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    Put p = {out, cap, 0, 0};
    out[0] = '\0';
    const int from = *row;
    put(&p, from == 0 ? "attempts at the start:" : "attempts at the start (continued):");
    int i = from;
    for (; i < ICO_ATT_COUNT; i++) {
        /* the row into the rest of the buffer: kept whole, or (past the
           first of the part) left for the next part */
        const size_t at = p.at, total = p.total;
        startRow(&p, i, i == from);
        if (p.total - total + at + 1u > cap) {
            if (i > from) {
                p.at = at;
                p.total = total;
                out[at] = '\0';
            } else {
                i++; /* one row over the whole buffer: cut, and on */
            }
            break;
        }
    }
    *row = i;
    return p.at;
}

size_t ico_attempt_on_text(char *out, size_t cap)
{
    if (cap == 0) {
        return 0;
    }
    Put p = {out, cap, 0, 0};
    out[0] = '\0';
    int shown = 0;
    for (int i = 0; i < ICO_ATT_COUNT; i++) {
        const IcoAttemptState st = ico_attempt_state_of(i);
        const bool judged = i == ICO_ATT_AB_ZERO || i == ICO_ATT_AB_NODISCARD ||
                            i == ICO_ATT_AB_FASTPS || i == ICO_ATT_AB_ND_CAMERA ||
                            i == ICO_ATT_AB_ONEPASS;
        if (st != ICO_ATT_ON && !(judged && st != ICO_ATT_NOT_SET && st != ICO_ATT_NOT_BUILT &&
                                  st != ICO_ATT_REMOVED)) {
            continue;
        }
        put(&p, "%s%s %s", shown ? "; " : "", k_rows[i].name, ico_attempt_state_word(st));
        if (k_rows[i].unit != NULL) {
            /* the counts so far (the block's since the last block line, or
               the run's), not taken */
            const uint64_t n = __atomic_load_n(&s_att[i].n, __ATOMIC_RELAXED);
            const uint64_t n2 = __atomic_load_n(&s_att[i].n2, __ATOMIC_RELAXED);
            const uint64_t n3 = __atomic_load_n(&s_att[i].n3, __ATOMIC_RELAXED);
            put(&p, " %llu", (unsigned long long)(k_more[i].total ? n : n - s_att[i].lastN));
            if (k_rows[i].unit2 != NULL) {
                put(&p, "/%llu", (unsigned long long)(k_more[i].total ? n2 : n2 - s_att[i].lastN2));
            }
            if (k_more[i].unit3 != NULL) {
                put(&p, "/%llu", (unsigned long long)(k_more[i].total ? n3 : n3 - s_att[i].lastN3));
            }
        }
        shown++;
    }
    if (shown == 0) {
        put(&p, "none on");
    }
    return p.at;
}

size_t ico_attempt_block_text(char *out, size_t cap, int stalls)
{
    if (cap == 0) {
        return 0;
    }
    Put p = {out, cap, 0, 0};
    out[0] = '\0';
    int shown = 0;
    int adreno = -1; /* -1 the Adreno row not reported, 0 reported and not on, 1 on */
    /* the block's stalls on the Adreno row's second count (the row that
       judges the hangs), whatever its state */
    if (stalls > 0) {
        ico_attempt_fire2(ICO_ATT_ADRENO_A, (uint64_t)stalls);
    }
    for (int i = 0; i < ICO_ATT_COUNT; i++) {
        const IcoAttemptState st = ico_attempt_state_of(i);
        const uint64_t n = __atomic_load_n(&s_att[i].n, __ATOMIC_RELAXED);
        const uint64_t n2 = __atomic_load_n(&s_att[i].n2, __ATOMIC_RELAXED);
        const uint64_t n3 = __atomic_load_n(&s_att[i].n3, __ATOMIC_RELAXED);
        /* the block's counts, or the run's (k_rows total) */
        const uint64_t d = k_more[i].total ? n : n - s_att[i].lastN;
        const uint64_t d2 = k_more[i].total ? n2 : n2 - s_att[i].lastN2;
        const uint64_t d3 = k_more[i].total ? n3 : n3 - s_att[i].lastN3;
        s_att[i].lastN = n;
        s_att[i].lastN2 = n2;
        s_att[i].lastN3 = n3;
        if (st == ICO_ATT_NOT_SET || st == ICO_ATT_NOT_BUILT || st == ICO_ATT_REMOVED) {
            continue;
        }
        if (i == ICO_ATT_ADRENO_A) {
            adreno = st == ICO_ATT_ON ? 1 : 0;
        }
        put(&p, "%s %s %s", shown ? ";" : "attempts:", k_rows[i].name, ico_attempt_state_word(st));
        if (k_rows[i].unit == NULL) {
            put(&p, " (static)");
        } else {
            put(&p, " %llu %s", (unsigned long long)d, k_rows[i].unit);
            /* the Adreno row's stalls only where the row applies (issue
               179's Mali: "not applicable here 0 passes (3 stalls in the
               block)" read as a third kind of stall) */
            if (k_rows[i].unit2 != NULL && !(i == ICO_ATT_ADRENO_A && st == ICO_ATT_NA)) {
                put(&p, " (%llu %s", (unsigned long long)d2, k_rows[i].unit2);
                if (k_more[i].unit3 != NULL) {
                    put(&p, "; %llu %s", (unsigned long long)d3, k_more[i].unit3);
                }
                put(&p, ")");
            }
        }
        shown++;
    }
    if (stalls >= 0) {
        /* the stall lines' stalls (stall_coincide.h), not the presents
           blocked over 50 ms the GPU gap line counts */
        put(&p,
            "%sstalls %d in the block (a present over %.0f ms or a pass over %.0f times its "
            "block median and %.0f ms",
            shown ? "; " : "attempts: ", stalls, STALL_PRESENT_MS, STALL_PASS_TIMES, STALL_PASS_MS);
        if (adreno >= 0) {
            put(&p, "; the Adreno attempt %s", adreno ? "on" : "off");
        }
        put(&p, ")");
        shown++;
    }
    return shown ? p.at : 0u;
}

void ico_attempt_reset(void)
{
    for (int i = 0; i < ICO_ATT_COUNT; i++) {
        __atomic_store_n(&s_att[i].state, startState(i), __ATOMIC_RELEASE);
        __atomic_store_n(&s_att[i].why, startWhy(i), __ATOMIC_RELEASE);
        __atomic_store_n(&s_att[i].n, 0u, __ATOMIC_RELEASE);
        __atomic_store_n(&s_att[i].n2, 0u, __ATOMIC_RELEASE);
        __atomic_store_n(&s_att[i].n3, 0u, __ATOMIC_RELEASE);
        s_att[i].lastN = s_att[i].lastN2 = s_att[i].lastN3 = 0;
    }
    s_flat0On = -1;
}

void ico_attempt_decide_cores(int faster, int pin, const char *noPin)
{
    const char *why;
    IcoAttemptState st = ICO_ATT_NA;
    if (!pin) {
        why = noPin != NULL ? noPin : "no core pinned on this device";
    } else if (faster == 1 || faster == 2) {
        st = ICO_ATT_ON;
        why = faster == 2 ? "2 cores faster than the slowest" : "1 core faster than the slowest";
    } else if (faster >= 3) {
        why = "3 or more cores faster than the slowest: the keeper's rule";
    } else {
        why = "the cores are of one speed";
    }
    ico_attempt_state(ICO_ATT_FEW_CORES, st, why);
    ico_attempt_state(ICO_ATT_PIPE_SET_CORES, st, why);
}

void ico_attempt_decide_capture(void)
{
    ico_attempt_state(ICO_ATT_CAPTURE_TWO_STEP, ICO_ATT_ON,
                      "the copy into a block the dump worker made");
}

void ico_attempt_decide_flat0(int on, int prepass)
{
    s_flat0On = on ? 1 : 0;
    if (!prepass) {
        /* vu_main_vs runs only through the pre-pass's record: with the
           pre-pass off (the Adreno 740's device table, issue 123's
           v0.11.6 log) the change does not reach the device */
        ico_attempt_state(ICO_ATT_FLAT0, ICO_ATT_NA,
                          "the VU pre-pass is off here: vu_main_vs, the shader it changes, draws "
                          "only through the pre-pass's record");
        return;
    }
    ico_attempt_state(ICO_ATT_FLAT0, on ? ICO_ATT_ON : ICO_ATT_OFF_DEFAULT,
                      on ? "every device and backend with the VU pre-pass"
                         : "ICO_RD_VU_FLAT0=0: the tests' twins");
}

void ico_attempt_flat0_reach(int prepass)
{
    if (s_flat0On >= 0) {
        ico_attempt_decide_flat0(s_flat0On, prepass);
    }
}

void ico_attempt_decide_date_one(int mode, int setting)
{
    if (mode == 0) {
        ico_attempt_state(ICO_ATT_DATE_ONE, ICO_ATT_OFF_DEFAULT,
                          "ICO_RD_DATE_ONE=0: the tests' switch");
    } else if (setting) {
        ico_attempt_state(ICO_ATT_DATE_ONE, ICO_ATT_NA,
                          "MSAA or the exact blend in force: nothing shared");
    } else {
        ico_attempt_state(ICO_ATT_DATE_ONE, ICO_ATT_ON,
                          mode == 2 ? "ICO_RD_DATE_ONE=force: the tests' sabotage"
                                    : "every device and backend, where no composite can set the "
                                      "alpha's top bit");
    }
}

void ico_attempt_decide_empty_skip(int box, int mode)
{
    if (!box) {
        ico_attempt_state(ICO_ATT_EMPTY_SKIP, ICO_ATT_OFF_DEFAULT, "ICO_RD_SHADOW_BOX=0: no box");
    } else if (!mode) {
        ico_attempt_state(ICO_ATT_EMPTY_SKIP, ICO_ATT_OFF_DEFAULT,
                          "ICO_RD_EMPTY_SKIP=0: the tests' switch");
    } else {
        ico_attempt_state(ICO_ATT_EMPTY_SKIP, ICO_ATT_ON, "every device and backend");
    }
}

void ico_attempt_decide_no_volume_break(int env, int classOk, int measured, int defaultOn,
                                        const char *gateWhy)
{
    if (env == 0) {
        ico_attempt_state(ICO_ATT_NO_VOLUME_BREAK, ICO_ATT_OFF_DEFAULT,
                          "ICO_RD_NO_VOLUME_BREAK=0: the tests' switch");
    } else if (env != 1 && !classOk) {
        ico_attempt_state(ICO_ATT_NO_VOLUME_BREAK, ICO_ATT_NA,
                          rhi_device_choice_na_words(RHI_DC_NO_VOLUME_CLASS));
    } else if (gateWhy != NULL) {
        ico_attempt_state(ICO_ATT_NO_VOLUME_BREAK, ICO_ATT_NA, gateWhy);
    } else if (env == 1) {
        ico_attempt_state(ICO_ATT_NO_VOLUME_BREAK, ICO_ATT_ON, "ICO_RD_NO_VOLUME_BREAK=1");
    } else if (!defaultOn) {
        ico_attempt_state(ICO_ATT_NO_VOLUME_BREAK, ICO_ATT_OFF_DEFAULT,
                          "RD_NO_VOLUME_BREAK_DEFAULT 0");
    } else if (!measured) {
        ico_attempt_state(ICO_ATT_NO_VOLUME_BREAK, ICO_ATT_OFF_DEFAULT,
                          "shown clean only on the PowerVR D-Series DXT-48-1536's title and pause "
                          "menu; not tried on this device");
    } else {
        ico_attempt_state(ICO_ATT_NO_VOLUME_BREAK, ICO_ATT_ON, "the PowerVR D-Series DXT-48-1536");
    }
}

void ico_attempt_decide_rec_need(int wanted, uint32_t made, uint32_t bound, uint32_t need,
                                 uint32_t have)
{
    if (!wanted) {
        ico_attempt_state(ICO_ATT_REC_NEED, ICO_ATT_NA, "the VU pre-pass is off");
    } else if (made == 0u && need != 0u && have >= need) {
        /* the owner's Pixel (v0.11.7-rc1): the record held 1024 rows, its
           largest, the run's need 1024: nothing to make, with 774 MB above
           the floor (rd_early_plan.c largestRows: no row past the held) */
        ico_attempt_state(ICO_ATT_REC_NEED, ICO_ATT_NA,
                          "the record already held the run's need at start-up: nothing to make");
    } else if (made == 0u) {
        ico_attempt_state(ICO_ATT_REC_NEED, ICO_ATT_NA,
                          "nothing made at start-up: the free memory under its floor or the "
                          "system's low-memory signal, or no larger record within the memory "
                          "bound");
    } else if (need != 0u && made != 0u && made < bound) {
        ico_attempt_state(ICO_ATT_REC_NEED, ICO_ATT_ON,
                          "made at the run's need, less than the memory bound allowed");
    } else {
        ico_attempt_state(ICO_ATT_REC_NEED, ICO_ATT_NA,
                          "the memory bound allowed no more than the run's need");
    }
}

void ico_attempt_decide_pace_gpu(int asMade, int clock, int waited, int on)
{
    if (!asMade) {
        ico_attempt_state(ICO_ATT_PACE_GPU, ICO_ATT_NA,
                          "the pictures are paced here (vsync on, a frame rate cap, the Original "
                          "frame rate or the render thread off): the present clock's moment");
    } else if (clock && !on) {
        ico_attempt_state(ICO_ATT_PACE_GPU, ICO_ATT_OFF_DEFAULT,
                          "off by default (the owner's phone felt worse with it in rc3; kept for "
                          "measurement)");
    } else if (clock) {
        ico_attempt_state(ICO_ATT_PACE_GPU, ICO_ATT_ON,
                          "ICO_RD_PACE_GPU=1: each picture drawn for its GPU work's predicted end");
    } else if (waited) {
        ico_attempt_state(ICO_ATT_PACE_GPU, ICO_ATT_NA,
                          "no GPU span or slot clock on this backend (OpenGL, Direct3D 11 or "
                          "timestamps off): the hand-over less the mean drain kept");
    }
}

void ico_attempt_decide_as_made_timer(int asMade, int on, const char *why)
{
    if (!asMade) {
        ico_attempt_state(ICO_ATT_AS_MADE_TIMER, ICO_ATT_NA,
                          "the pictures are paced here: the present clock's moment");
    } else if (!on) {
        ico_attempt_state(ICO_ATT_AS_MADE_TIMER, ICO_ATT_OFF_DEFAULT,
                          why != NULL ? why : "computed and reported");
    } else {
        ico_attempt_state(ICO_ATT_AS_MADE_TIMER, ICO_ATT_ON,
                          why != NULL ? why : "each picture's moment from its own timer");
    }
}

void ico_attempt_decide_pace_screen(int asMade, int clock, int times, int on, const char *why)
{
    if (!asMade) {
        ico_attempt_state(ICO_ATT_PACE_SCREEN, ICO_ATT_NA,
                          "the pictures are paced here: the present clock's moment");
    } else if (clock == 0) {
        ico_attempt_state(ICO_ATT_PACE_SCREEN, ICO_ATT_NA,
                          "no GPU end to predict from on this backend (no GPU span or slot "
                          "clock): the moment drawn otherwise kept");
    } else if (times == 0) {
        ico_attempt_state(ICO_ATT_PACE_SCREEN, ICO_ATT_NA,
                          "the display gives no times back (no VK_GOOGLE_display_timing: "
                          "desktop, OpenGL, Direct3D): the moment drawn otherwise kept");
    } else if (times == 1 && clock == 1 && !on) {
        ico_attempt_state(ICO_ATT_PACE_SCREEN, ICO_ATT_OFF_DEFAULT,
                          why != NULL ? why : "computed and reported on the on-glass line");
    } else if (times == 1 && clock == 1) {
        ico_attempt_state(ICO_ATT_PACE_SCREEN, ICO_ATT_ON,
                          why != NULL ? why
                                      : "each picture drawn for the refresh the screen is "
                                        "predicted to show it at");
    }
}

void ico_attempt_decide_pace_even(int asMade, int clock, int times, int on)
{
    if (!asMade) {
        ico_attempt_state(ICO_ATT_PACE_EVEN, ICO_ATT_NA,
                          "the pictures are paced here: the present clock and the display");
    } else if (clock == 0) {
        ico_attempt_state(ICO_ATT_PACE_EVEN, ICO_ATT_NA,
                          "no GPU end to aim from on this backend (no GPU span or slot clock): "
                          "the pictures as made");
    } else if (times == 0) {
        ico_attempt_state(ICO_ATT_PACE_EVEN, ICO_ATT_NA,
                          "the display gives no times back (no VK_GOOGLE_display_timing: "
                          "desktop, OpenGL, Direct3D): the pictures as made");
    } else if (times == 1 && clock == 1 && !on) {
        ico_attempt_state(ICO_ATT_PACE_EVEN, ICO_ATT_OFF_DEFAULT,
                          "three phone rcs did not land pictures on their refresh");
    } else if (times == 1 && clock == 1) {
        ico_attempt_state(ICO_ATT_PACE_EVEN, ICO_ATT_ON,
                          "every picture shown for the same whole number of refreshes, the "
                          "number from the measured picture time");
    }
}

void ico_attempt_decide_pass_objects(const char *row)
{
    ico_attempt_state(ICO_ATT_ADRENO_A, row != NULL ? ICO_ATT_ON : ICO_ATT_NA,
                      row != NULL ? row : rhi_device_choice_na_words(RHI_DC_PASS_OBJECTS));
}

int ico_attempt_decide_vu_compute(int byName, int stores, int compute, int powervr, int measured,
                                  int env, int defaultOn)
{
    IcoAttemptState st = ICO_ATT_NA;
    const char *why;
    int on = 0;
    if (byName) {
        why = "[dev] vu_record asked for a write by name";
    } else if (!stores) {
        why = "no vertex stores here: auto's own order";
    } else if (!compute) {
        why = "no compute stores here";
    } else if (env == 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "ICO_RD_VU_COMPUTE_CLASS=0: the tests' switch";
    } else if (env == 1) {
        st = ICO_ATT_ON;
        on = 1;
        why = powervr ? "ICO_RD_VU_COMPUTE_CLASS=1 on the PowerVR class"
                      : "ICO_RD_VU_COMPUTE_CLASS=1: the tests' switch on another class";
    } else if (!powervr) {
        why = rhi_device_choice_na_words(RHI_DC_VU_COMPUTE_CLASS);
    } else if (!defaultOn) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "RD_VU_COMPUTE_CLASS_DEFAULT 0: the vertex stores";
    } else if (!measured) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "not the PowerVR D-Series DXT-48-1536 it was shown on: the vertex stores (its "
              "self-test judges the record's bytes, not a device lost on a driver not tried)";
    } else {
        st = ICO_ATT_ON;
        on = 1;
        why = "the PowerVR D-Series DXT-48-1536: compute dispatches in place of the vertex stores";
    }
    ico_attempt_state(ICO_ATT_VU_COMPUTE_CLASS, st, why);
    return on;
}

int ico_attempt_decide_turn_fold(int turned, int env, int defaultOn, int selftest)
{
    IcoAttemptState st = ICO_ATT_NA;
    const char *why;
    int on = 0;
    if (!turned) {
        why = "the swapchain is not pre-rotated here";
    } else if (env == 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "ICO_RD_TURN_FOLD=0: the tests' switch";
    } else if (env != 1 && !defaultOn) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "off by default until a phone rc shows the turned phone's pictures with it";
    } else if (selftest == 0) {
        st = ICO_ATT_REFUSED;
        why = "the box blit drawn turned differs from the turn pass's bytes";
    } else if (selftest < 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "its self-test not run yet";
    } else {
        st = ICO_ATT_ON;
        on = 1;
        why = env == 1 ? "ICO_RD_TURN_FOLD=1, self-test passed"
                       : "self-test passed: presents of the box blit alone";
    }
    ico_attempt_state(ICO_ATT_TURN_FOLD, st, why);
    return on;
}

/* the class's define (the other device's: none, off) */
static int cmpClassDefault(int cls, int defaultOn, int armDefaultOn)
{
    return cls == ICO_ATT_CMP_G52 ? armDefaultOn : cls == ICO_ATT_CMP_DXT ? defaultOn : 0;
}

int ico_attempt_compaction_candidate(int compute, int cls, int env, int defaultOn, int armDefaultOn)
{
    return compute && env != 0 && (env == 1 || cmpClassDefault(cls, defaultOn, armDefaultOn)) ? 1
                                                                                              : 0;
}

int ico_attempt_decide_compaction(int compute, const char *notWhy, int cls, int env, int defaultOn,
                                  int armDefaultOn, int selftest)
{
    IcoAttemptState st = ICO_ATT_NA;
    const char *why;
    int on = 0;
    if (!compute) {
        why = notWhy != NULL ? notWhy : "not the compute record";
    } else if (env == 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "ICO_RD_VU_COMPACT=0: the tests' switch";
    } else if (selftest == ICO_ATT_CMP_ST_REFUSED) {
        st = ICO_ATT_REFUSED;
        why = "the record's self-test failed with it and passed without it: every draw reads its "
              "own index list";
    } else if (selftest == ICO_ATT_CMP_ST_OWN_REFUSED) {
        st = ICO_ATT_REFUSED;
        why = "its own start-up test refused it (the lists the CPU writes first read back, the "
              "pictures or the stamps): every draw reads its own index list";
    } else if (selftest == ICO_ATT_CMP_ST_PLAY_REFUSED) {
        st = ICO_ATT_REFUSED;
        why = "off for the run in play: a picture's recorded stamps came back unwritten after its "
              "work was signalled finished with it on";
    } else if (selftest == ICO_ATT_CMP_ST_UNCHECKED) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "its own start-up test could not check it: tried again at the next start";
    } else if (env != 1 && cls != ICO_ATT_CMP_G52 && cls != ICO_ATT_CMP_DXT) {
        st = ICO_ATT_OFF_DEFAULT;
        why = rhi_device_choice_na_words(RHI_DC_COMPACTION_CLASS);
    } else if (env != 1 && !cmpClassDefault(cls, defaultOn, armDefaultOn)) {
        st = ICO_ATT_OFF_DEFAULT;
        why = cls == ICO_ATT_CMP_G52
                  ? "off by default on the Mali-G52: it blacked out the picture there in v0.11.6 "
                    "and lost the graphics device in v0.11.16 (issue 179; "
                    "RD_VU_COMPACT_ARM_DEFAULT 0)"
                  : "off by default on the PowerVR D-Series DXT-48-1536 "
                    "(RD_VU_COMPACT_DEFAULT 0)";
    } else if (selftest < 0 && env != 1) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "its start-up self-test not run (yet)";
    } else {
        st = ICO_ATT_ON;
        on = 1;
        why = selftest < 0             ? "ICO_RD_VU_COMPACT=1: the tests' switch"
              : env == 1               ? "ICO_RD_VU_COMPACT=1, its start-up self-test passed"
              : cls == ICO_ATT_CMP_G52 ? "the Mali-G52, its own start-up test passed (the lists "
                                         "written by the CPU first)"
                                       : "the PowerVR D-Series DXT-48-1536, its start-up "
                                         "self-test passed";
    }
    ico_attempt_state(ICO_ATT_COMPACTION, st, why);
    return on;
}

void ico_attempt_decide_subpass(int route, int on, int refused, int offDefault, const char *why)
{
    IcoAttemptState st = ICO_ATT_NA;
    if (!route) {
        why = "not a VkRenderPass path without local read (dynamic rendering's local read, or "
              "another backend)";
    } else if (on) {
        st = ICO_ATT_ON;
    } else if (refused) {
        st = ICO_ATT_REFUSED;
    } else if (offDefault) {
        st = ICO_ATT_OFF_DEFAULT;
    }
    ico_attempt_state(ICO_ATT_SUBPASS, st, why);
}

int ico_attempt_decide_paste_spec(int module, int env, int defaultOn, int selftest)
{
    IcoAttemptState st = ICO_ATT_NA;
    const char *why;
    int on = 0;
    if (env == 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "ICO_RD_PASTE_SPEC=0: the tests' switch";
    } else if (!module) {
        why = "fx_paste_ps is not made on this backend (Direct3D)";
    } else if (env != 1 && !defaultOn) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "off by default (RD_PASTE_SPEC_DEFAULT 0)";
    } else if (selftest == 0) {
        st = ICO_ATT_REFUSED;
        why = "fx_paste_ps's draw differs from fx_frame_ps's bytes on this device";
    } else if (selftest < 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "its self-test not run yet";
    } else {
        st = ICO_ATT_ON;
        on = 1;
        why = env == 1 ? "ICO_RD_PASTE_SPEC=1, self-test passed"
                       : "self-test passed: the same bytes as fx_frame_ps";
    }
    ico_attempt_state(ICO_ATT_PASTE_SPEC, st, why);
    return on;
}

int ico_attempt_decide_volume_fs(int module, int env, int defaultOn, int selftest)
{
    IcoAttemptState st = ICO_ATT_NA;
    const char *why;
    int on = 0;
    if (env == 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "ICO_RD_VOLUME_FS=0: the tests' switch";
    } else if (!module) {
        why = "date_clear_ps does not draw the volumes on this backend";
    } else if (env != 1 && !defaultOn) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "off by default (RD_VOLUME_FS_DEFAULT 0)";
    } else if (selftest == 0) {
        st = ICO_ATT_REFUSED;
        why = "the volumes' count by date_clear_ps differs from sprite_ps's on this device";
    } else if (selftest < 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "its self-test not run yet";
    } else {
        st = ICO_ATT_ON;
        on = 1;
        why = env == 1 ? "ICO_RD_VOLUME_FS=1, self-test passed"
                       : "self-test passed: the same count as sprite_ps";
    }
    ico_attempt_state(ICO_ATT_VOLUME_FS, st, why);
    return on;
}

int ico_attempt_decide_native(int on, int forced, int check, int lost, const char *checkWhy)
{
    IcoAttemptState st;
    const char *why;
    static char lostWhy[128]; /* the row keeps the pointer (ico_attempt_state) */
    static char failWhy[224];
    int take = 0;
    if (lost > 0) {
        st = ICO_ATT_OFF_DEFAULT;
        snprintf(lostWhy, sizeof lostWhy,
                 "off for this start: the loss ladder (%d start%s in a row before it lost the "
                 "graphics device)",
                 lost, lost == 1 ? "" : "s");
        why = lostWhy;
    } else if (!on) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "off: the tests' ICO_RD_NATIVE_DRAW word (on by default in every build)";
    } else if (forced) {
        st = ICO_ATT_ON;
        take = 1;
        why = "ICO_RD_NATIVE_DRAW=1: the tests' word, whatever its start-up check says";
    } else if (check == 0) {
        st = ICO_ATT_REFUSED;
        /* the check's own reason (rd_native_selftest.c): the gate, a case
           not drawn natively and why, the device, not run */
        snprintf(failWhy, sizeof failWhy, "its start-up check failed on this device: %s",
                 checkWhy != NULL && checkWhy[0] ? checkWhy : "no reason given");
        why = failWhy;
    } else if (check < 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "held until its start-up check passes";
    } else {
        st = ICO_ATT_ON;
        take = 1;
        why = "start-up check passed: the pictures within the gate";
    }
    ico_attempt_state(ICO_ATT_NATIVE_DRAW, st, why);
    return take;
}

int ico_attempt_decide_comp_spec(int module, int device, int env, int defaultOn, int selftest,
                                 int lost)
{
    IcoAttemptState st = ICO_ATT_NA;
    const char *why;
    int on = 0;
    static char lostWhy[128]; /* the row keeps the pointer (ico_attempt_state) */
    if (env == 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "ICO_RD_COMP_SPEC=0: the tests' switch";
    } else if (lost > 0) {
        st = ICO_ATT_OFF_DEFAULT;
        snprintf(lostWhy, sizeof lostWhy,
                 "off for this start: the loss ladder (%d start%s in a row before it lost the "
                 "graphics device)",
                 lost, lost == 1 ? "" : "s");
        why = lostWhy;
    } else if (!module) {
        why = "sprite_comp_ps is not made on this backend";
    } else if (!device) {
        why = "no dual-source fixed-function blend, and the two-pass blend's entry not taken by "
              "this class's device-table row (or the exact blend)";
    } else if (env != 1 && !defaultOn) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "off by default (RD_COMP_SPEC_DEFAULT 0)";
    } else if (selftest == 0) {
        st = ICO_ATT_REFUSED;
        why = device == 2 ? "sprite_comp_ps_nodual's passes differ from sprite_ps_nodual's bytes "
                            "on this device"
                          : "sprite_comp_ps's draws differ from sprite_ps's bytes on this device";
    } else if (selftest < 0) {
        st = ICO_ATT_OFF_DEFAULT;
        why = "its self-test not run yet";
    } else {
        st = ICO_ATT_ON;
        on = 1;
        why = env == 1      ? "ICO_RD_COMP_SPEC=1, self-test passed"
              : device == 2 ? "self-test passed through the two-pass blend: the same bytes as "
                              "sprite_ps_nodual"
                            : "self-test passed: the same bytes as sprite_ps";
    }
    ico_attempt_state(ICO_ATT_COMP_SPEC, st, why);
    return on;
}

void ico_attempt_decide_robust_line(int found, int removed)
{
    if (!found) {
        ico_attempt_state(ICO_ATT_ROBUST_LINE, ICO_ATT_NA,
                          "no [dev] gpu_robust = true without the game's mark in config.toml");
    } else if (removed < 0) {
        ico_attempt_state(ICO_ATT_ROBUST_LINE, ICO_ATT_REFUSED,
                          "gpu_robust = true in config.toml is in a hand-written form the game "
                          "cannot take out (a quoted key or an inline table): nothing written, "
                          "robust access stays on; delete the line by hand");
    } else if (!removed) {
        ico_attempt_state(ICO_ATT_ROBUST_LINE, ICO_ATT_REFUSED,
                          "config.toml could not be written: robust access stays on, the next "
                          "start tries again");
    } else {
        ico_attempt_state(ICO_ATT_ROBUST_LINE, ICO_ATT_ON,
                          "[dev] gpu_robust = true without the game's mark removed from "
                          "config.toml: robust access off from this start");
    }
}

void ico_attempt_decide_skin_skip(int on)
{
    ico_attempt_state(ICO_ATT_SKIN_RESET_SKIP, on ? ICO_ATT_ON : ICO_ATT_NA,
                      on ? "a skin check read after a GPU reset is skipped, not captured"
                         : "the skin check is off here");
}

void ico_attempt_decide_skin_phone(int on, int phone)
{
    if (!on) {
        ico_attempt_state(ICO_ATT_SKIN_PHONE, ICO_ATT_NA, "the skin check is off here");
    } else if (!phone) {
        ico_attempt_state(ICO_ATT_SKIN_PHONE, ICO_ATT_NA,
                          "not a tile-based phone GPU: compiled under the memory rule");
    } else {
        ico_attempt_state(ICO_ATT_SKIN_PHONE, ICO_ATT_ON,
                          "a tile-based phone GPU: none compiled, whatever the start-up set did, "
                          "issue 217");
    }
}

void ico_attempt_decide_pin_release(int android, int rule)
{
    if (!android) {
        ico_attempt_state(ICO_ATT_PIN_RELEASE, ICO_ATT_NA, "Android's core placement only");
    } else if (rule == 2) {
        ico_attempt_state(ICO_ATT_PIN_RELEASE, ICO_ATT_NA,
                          "one or two cores faster than the slowest: the few-cores rule keeps "
                          "its pins");
    } else if (rule != 1) {
        ico_attempt_state(ICO_ATT_PIN_RELEASE, ICO_ATT_NA,
                          "nothing pinned here (the cores of one speed, or [dev] big_cores = "
                          "false)");
    } else {
        ico_attempt_state(ICO_ATT_PIN_RELEASE, ICO_ATT_ON,
                          "a second at one picture a tick with a picture's CPU raised lets the "
                          "render and game threads run on any faster core until 10 s pass "
                          "without one");
    }
}

void ico_attempt_decide_shadow_count(int view)
{
    if (view) {
        ico_attempt_state(ICO_ATT_SHADOW_COUNT, ICO_ATT_ON,
                          "above 1x, checked and timed at the first shadowed scene");
    } else {
        ico_attempt_state(ICO_ATT_SHADOW_COUNT, ICO_ATT_NA,
                          "no stencil view here: the seven draws make the count");
    }
}

void ico_attempt_decide_picture_health(int vulkan)
{
    if (vulkan) {
        ico_attempt_state(ICO_ATT_PICTURE_HEALTH, ICO_ATT_ON,
                          "counting: 16 of 32 3D pictures unfinished are said once");
    } else {
        ico_attempt_state(ICO_ATT_PICTURE_HEALTH, ICO_ATT_NA,
                          "only Vulkan's GPU stamps say a picture came back unfinished");
    }
}

void ico_attempt_decide_set_size(int floorOn)
{
    if (floorOn) {
        ico_attempt_state(ICO_ATT_SET_SIZE, ICO_ATT_ON,
                          "measured at each start: a family whose rest does not fit above the "
                          "floor is made on first use");
    } else {
        ico_attempt_state(ICO_ATT_SET_SIZE, ICO_ATT_NA,
                          "no free-memory floor here: the set as before");
    }
}

void ico_attempt_decide_plain_camera(int plainRow, int camera)
{
    if (!plainRow) {
        ico_attempt_state(ICO_ATT_PLAIN_CAMERA, ICO_ATT_NA,
                          "this device draws with the extended set or by choice with the plain "
                          "one: the camera decides on every draw");
    } else if (!camera) {
        ico_attempt_state(ICO_ATT_PLAIN_CAMERA, ICO_ATT_NA,
                          "[dev] region_rule = ps2: the PS2's drops on every draw");
    } else {
        ico_attempt_state(ICO_ATT_PLAIN_CAMERA, ICO_ATT_ON,
                          "static meshes and grids by the camera, skinned draws keep the PS2's "
                          "drops (issue 163)");
    }
}

void ico_attempt_decide_scene_hold(const char *offWhy)
{
    if (offWhy == NULL) {
        ico_attempt_state(ICO_ATT_SCENE_HOLD, ICO_ATT_ON, "while paused");
    } else {
        ico_attempt_state(ICO_ATT_SCENE_HOLD, ICO_ATT_NA, offWhy);
    }
}

void ico_attempt_decide_timed(int id, int mode, int allowed, int stopped)
{
    if (mode != 0) {
        ico_attempt_state(id, ICO_ATT_OFF_DEFAULT,
                          mode == 1 ? "ICO_RD_AB=on: the tests' switch, every picture with it"
                          : mode == 2
                              ? "ICO_RD_AB=off: the tests' switch, every picture without it"
                              : "ICO_RD_AB=alt: the tests' switch, with and without in turn");
    } else if (!allowed && !stopped) {
        ico_attempt_state(id, ICO_ATT_NA, "the attempt is off here: nothing to time");
    } else if (stopped) {
        ico_attempt_state(id, ICO_ATT_OFF_DEFAULT,
                          "every trial stopped for the run (a device loss or the GPU's own sign "
                          "of a reset): without it from there");
    } else {
        ico_attempt_state(id, ICO_ATT_ON,
                          "timed once a run, with it and without it in turn: the faster kept "
                          "for every stage");
    }
}
