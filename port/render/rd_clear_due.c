/* rd_clear_due.c: the start-up self-test of the clear skip's lazy clear
 * pended at the replay's first touch (rd_clear_due.h). */
#include "rd_clear_due.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_bench.h" /* rd__clear_due_bench_force */
#include "rd_internal.h"
#include "rd_device_rows.h" /* rd__device_value: the row mali's CLEAR_DUE_OFF */

/* the build's default, on in a release too (the owner's word of 2026-12-05) */
#define RD_CLEAR_DUE_DEFAULT 1

static struct {
    int test; /* -1 not run, 0 failed, 1 passed, 2 not applicable */
    char words[200];
    bool sabotageNow, testing;
} s_cd = {.test = -1};

int rd__clear_due_env(void)
{
    const char *e = getenv("ICO_RD_CLEAR_DUE");
    if (e == NULL || e[0] == '\0') {
        return -1;
    }
    return strcmp(e, "1") == 0          ? 1
           : strcmp(e, "0") == 0        ? 0
           : strcmp(e, "check") == 0    ? 2
           : strcmp(e, "sabotage") == 0 ? 3
                                        : -1;
}

/* held back by the device table (CLEAR_DUE_OFF, the row mali) where no
   test word decides: said once */
static bool held(int e)
{
    static bool said;
    const bool h = e < 0 && g_rd.hasDevice && rd__device_value(RHI_DC_CLEAR_DUE_OFF) != 0;
    if (h && !said) {
        said = true;
        rd__log("pass cut: the lazy clear pended at the first touch: off (the device table's "
                "CLEAR_DUE_OFF, row mali: held back on this device): drawn at the replay's start");
    }
    return h;
}

static bool asked(void)
{
    const int e = rd__clear_due_env();
    return e >= 2 || (e < 0 && RD_CLEAR_DUE_DEFAULT && !held(e));
}

int rd__clear_due_test_state(const char **words)
{
    if (words) {
        *words = s_cd.words[0] ? s_cd.words : "not run";
    }
    return s_cd.test;
}

bool rd__clear_due_default(const char **why)
{
    const bool on = asked() && s_cd.test == 1;
    if (why) {
        *why = on ? "its start-up self-test passed"
               : !asked() && held(rd__clear_due_env())
                   ? "held back by the device table (CLEAR_DUE_OFF): drawn at the replay's start"
               : !asked()       ? "not asked: drawn at the replay's start"
               : s_cd.test == 0 ? "its self-test failed: drawn at the replay's start"
                                : "its self-test not passed: drawn at the replay's start";
    }
    return on;
}

bool rd__clear_due_sabotage_now(void)
{
    return s_cd.sabotageNow;
}

bool rd__clear_due_testing(void)
{
    return s_cd.testing;
}

/* ------------------------------------------------------------ the frames
 * (rd_pass_cut_test.c 2b's shapes) */

static const uint8_t kLazy[4] = {0x10, 0x20, 0x30, 0x40};
static const uint8_t kGreen[4] = {0x00, 0x80, 0x00, 0x80};
static const uint8_t kGrey[4] = {0x40, 0x40, 0x40, 0x80};

static void frameBegin(RdFrame *f, uint32_t number, uint32_t w, uint32_t h)
{
    memset(f, 0, sizeof(*f));
    rd__reset_state_block(&f->startState);
    f->number = number;
    f->gsW = w;
    f->gsH = h;
}

/* untextured, unblended, Z ALWAYS, no Z write */
static bool flat(RdFrame *f, int list)
{
    return rd__st_push(f, list, RDC_TEXTURE_OFF) && rd__st_push1(f, list, RDC_ABE, 0) &&
           rd__st_test(f, list, RD_TEST_Z_ALWAYS) &&
           rd__st_push1(f, list, RDC_ZWRITE, RD_ZWRITE_OFF);
}

/* target id with no offset and no depth (the aura's FRAME), frame w x h */
static bool auraTarget(RdFrame *f, int list, RdTargetId id, uint32_t w, uint32_t h)
{
    RdCmd *c = rd__st_push(f, list, RDC_TARGET);
    if (!c) {
        return false;
    }
    c->u[0] = rd_target(id).id;
    c->u[2] = w | (h << 16);
    return true;
}

/* an unblended aura sprite over GS pixels 0 .. cw, 0 .. h of a frame w x h */
static bool auraSprite(RdFrame *f, int list, uint32_t w, uint32_t h, uint32_t cw,
                       const uint8_t rgba[4])
{
    RdPostRec p;
    memset(&p, 0, sizeof(p));
    p.rect[0] = (float)((2048 - (int32_t)(w / 2)) * 16);
    p.rect[1] = (float)((2048 - (int32_t)(h / 2)) * 16);
    p.rect[2] = p.rect[0] + (float)(cw * 16u);
    p.rect[3] = (float)((2048 + (int32_t)(h / 2)) * 16);
    p.uv[2] = (float)(w * 16u);
    p.uv[3] = (float)(h * 16u);
    memcpy(p.rgba, rgba, 4);
    p.scalar[0] = p.scalar[1] = 1024.0f;
    p.scalar[2] = 1.0f;
    p.exactInt = 1;
    p.lutOffset = ~0u;
    RdCmd *c = rd__st_push(f, list, RDC_POST_STUB);
    if (!c) {
        return false;
    }
    c->b[0] = RD_POST_AURA;
    c->u[1] = rd__frame_payload(f, &p, (uint32_t)sizeof(p));
    c->u[2] = (uint32_t)sizeof(p);
    return true;
}

/* list 8: the black sprite (kLazy) over AURA_WORK (or, half, its left half
 * in green); then WORK0's sprite textured from AURA_WORK */
static bool buildAura(RdFrame *f, uint32_t number, uint32_t gw, uint32_t gh, bool half)
{
    frameBegin(f, number, gw, gh);
    bool ok = auraTarget(f, 8, RD_TARGET_AURA_WORK, gw, gh) && flat(f, 8) &&
              auraSprite(f, 8, gw, gh, half ? gw / 2 : gw, half ? kGreen : kLazy) &&
              auraTarget(f, 8, RD_TARGET_WORK0, 256, 128);
    RdCmd *c = ok ? rd__st_push(f, 8, RDC_TEXTURE) : NULL;
    if (c) {
        c->u[0] = rd_target_texture(rd_target(RD_TARGET_AURA_WORK), RD_VIEW_RGBA).id;
        c->b[0] = RD_TEXFN_MODULATE;
        c->b[1] = RD_TCC_RGBA;
    }
    return c && auraSprite(f, 8, 256, 128, 256, kGrey);
}

/* list 8: AURA_WORK filled green */
static bool buildFill(RdFrame *f, uint32_t number, uint32_t gw, uint32_t gh)
{
    frameBegin(f, number, gw, gh);
    return auraTarget(f, 8, RD_TARGET_AURA_WORK, gw, gh) && flat(f, 8) &&
           auraSprite(f, 8, gw, gh, gw, kGreen);
}

/* a named target's bytes (malloc'd) */
static uint8_t *readTarget(RdTargetId id, size_t *n)
{
    const RdTargetRec *t = rd__target_rec(rd_target(id).id);
    if (!t) {
        return NULL;
    }
    *n = (size_t)t->tw * t->th * 4u;
    uint8_t *px = malloc(*n);
    uint32_t w = 0, h = 0;
    if (px && !rd__read_target(rd_target(id), px, *n, &w, &h)) {
        free(px);
        px = NULL;
    }
    return px;
}

enum { CD_SEQS = 2, CD_READS = CD_SEQS * 2 };

/* one arm: the sequences replayed back to back (the pending forced on or
 * off), AURA_WORK and WORK0 read after each; the pended clears taken */
static bool runArm(RdFrame *fr, int on, uint8_t *px[CD_READS], size_t n[CD_READS], uint32_t *taken)
{
    /* 0 fill, 1 aura, 2 half */
    static const int kSeq0[] = {0, 1, 1, 1, 2};
    static const int kSeq1[] = {1, 1, 2};
    const int *seqs[CD_SEQS] = {kSeq0, kSeq1};
    const int lens[CD_SEQS] = {(int)(sizeof(kSeq0) / sizeof(kSeq0[0])),
                               (int)(sizeof(kSeq1) / sizeof(kSeq1[0]))};
    rd__clear_due_bench_force(on);
    s_cd.testing = true;
    s_cd.sabotageNow = on && rd__clear_due_env() == 3;
    const uint32_t before = rd__clear_due_taken();
    bool ok = true;
    for (int s = 0; ok && s < CD_SEQS; s++) {
        for (int k = 0; ok && k < lens[s]; k++) {
            ok = rd__replay_frame(&fr[seqs[s][k]], 0, false);
        }
        px[s * 2] = ok ? readTarget(RD_TARGET_AURA_WORK, &n[s * 2]) : NULL;
        px[s * 2 + 1] = ok ? readTarget(RD_TARGET_WORK0, &n[s * 2 + 1]) : NULL;
        ok = ok && px[s * 2] && px[s * 2 + 1];
    }
    *taken = rd__clear_due_taken() - before;
    s_cd.sabotageNow = false;
    s_cd.testing = false;
    rd__clear_due_bench_force(-1);
    return ok;
}

bool rd__clear_due_selftest(void)
{
    if (!g_rd.inited || !g_rd.hasDevice || !asked()) {
        return true; /* not asked here: nothing to check */
    }
    const int env = rd__clear_due_env();
    RdTargetRec *ta = rd__target_rec(rd_target(RD_TARGET_AURA_WORK).id);
    RdTargetRec *t0 = rd__target_rec(rd_target(RD_TARGET_WORK0).id);
    if (!rd__pass_cut_on(RD_CUT_SKIP)) {
        s_cd.test = 2;
        snprintf(s_cd.words, sizeof(s_cd.words), "not applicable: the clear skip is off");
        rd__log("pass cut: the lazy clear pended at the first touch: not applicable here (the "
                "clear skip is off)");
        return true;
    }
    if (!ta || !t0 || !ta->color.id || !t0->color.id || ta->format != RHI_FMT_RGBA8_UNORM) {
        s_cd.test = 0;
        snprintf(s_cd.words, sizeof(s_cd.words), "not run: no AURA_WORK or WORK0 target");
        rd__log("pass cut: the lazy clear pended at the first touch: off for the run (self-test "
                "not run: no AURA_WORK or WORK0 target)");
        return false;
    }
    const uint32_t gw = ta->w, gh = ta->h;
    static RdFrame fr[3];
    if (!buildFill(&fr[0], 0xC1EA0u, gw, gh) || !buildAura(&fr[1], 0xC1EA1u, gw, gh, false) ||
        !buildAura(&fr[2], 0xC1EA2u, gw, gh, true)) {
        for (int i = 0; i < 3; i++) {
            rd__frame_free(&fr[i]);
        }
        s_cd.test = 0;
        snprintf(s_cd.words, sizeof(s_cd.words), "not run: could not build its frames");
        rd__log("pass cut: the lazy clear pended at the first touch: off for the run (self-test "
                "not run: could not build its frames)");
        return false;
    }
    uint8_t *off[CD_READS] = {0}, *on[CD_READS] = {0};
    size_t nOff[CD_READS] = {0}, nOn[CD_READS] = {0};
    uint32_t takenOff = 0, takenOn = 0;
    const bool ran = runArm(fr, 0, off, nOff, &takenOff) && runArm(fr, 1, on, nOn, &takenOn);
    for (int i = 0; i < 3; i++) {
        rd__frame_free(&fr[i]);
    }
    /* the next replay starts both from their clears, nothing of these
     * pending: owed their first clear as new targets are */
    rd__clear_skip_forget(rd_target(RD_TARGET_AURA_WORK).id);
    rd__clear_skip_forget(rd_target(RD_TARGET_WORK0).id);
    ta = rd__target_rec(rd_target(RD_TARGET_AURA_WORK).id);
    t0 = rd__target_rec(rd_target(RD_TARGET_WORK0).id);
    if (ta) {
        ta->clearPending = 1;
    }
    if (t0) {
        t0->clearPending = 1;
    }
    int firstRead = -1;
    size_t firstAt = 0;
    for (int r = 0; ran && r < CD_READS && firstRead < 0; r++) {
        if (nOff[r] != nOn[r]) {
            firstRead = r;
            break;
        }
        for (size_t k = 0; k < nOff[r]; k += 4) {
            if (memcmp(off[r] + k, on[r] + k, 4) != 0) {
                firstRead = r;
                firstAt = k / 4;
                break;
            }
        }
    }
    const bool taken = takenOff == 0u && takenOn >= 2u;
    static const char *const kRead[CD_READS] = {
        "AURA_WORK after the first half sprite", "WORK0 after the first half sprite",
        "AURA_WORK after the second", "WORK0 after the second"};
    if (ran && firstRead < 0 && taken) {
        s_cd.test = 1;
        snprintf(s_cd.words, sizeof(s_cd.words),
                 "passed: AURA_WORK and WORK0 the same bytes after 8 replays both ways, %u "
                 "clears pended",
                 takenOn);
        rd__log("pass cut: the lazy clear pended at the first touch: on (self-test passed: "
                "AURA_WORK %ux%u and WORK0 the same bytes after two sequences of the aura's frames "
                "replayed back to back both ways, %u clears pended at the black sprite; %s)",
                ta ? ta->tw : 0u, ta ? ta->th : 0u, takenOn,
                env == 2 ? "ICO_RD_CLEAR_DUE=check" : "the build's default, on in a release");
    } else {
        s_cd.test = 0;
        if (!ran) {
            snprintf(s_cd.words, sizeof(s_cd.words), "not run: a replay or a readback failed");
        } else if (firstRead >= 0) {
            const uint8_t *a = off[firstRead] + firstAt * 4, *b = on[firstRead] + firstAt * 4;
            snprintf(s_cd.words, sizeof(s_cd.words),
                     "failed at %s, texel %zu: %02X%02X%02X%02X for %02X%02X%02X%02X",
                     kRead[firstRead], firstAt, b[0], b[1], b[2], b[3], a[0], a[1], a[2], a[3]);
        } else {
            snprintf(s_cd.words, sizeof(s_cd.words),
                     "failed: the clear not pended as asked (%u taken on, %u off)", takenOn,
                     takenOff);
        }
        rd__log("pass cut: the lazy clear pended at the first touch: off for the run (self-test "
                "%s%s): drawn at the replay's start",
                s_cd.words, env == 3 ? "; ICO_RD_CLEAR_DUE=sabotage" : "");
    }
    for (int r = 0; r < CD_READS; r++) {
        free(off[r]);
        free(on[r]);
    }
    return s_cd.test == 1;
}
