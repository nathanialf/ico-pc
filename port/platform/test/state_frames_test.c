/*
 * port/platform/test/state_frames_test.c
 *
 * A paused fiber's frames from its saved bytes (state_frames.h), on
 * hand-made arm64 functions laid out as a bird thread's chain: an entry
 * frame (_mco_main's, minicoro's dummy return address at the stack's top),
 * a producer (ADRPs into x25 and x26 kept across its call), a middle frame
 * that touches neither, and frame 0 (it saves x25, loads it and calls the
 * switch).  The unwinding and its special cases (a tail call that leaves
 * no frame, two functions of one name, the stop at the dummy return
 * address) and its refusals (a return address after no call, x30 and the
 * return address apart, a frame pointer not the frame's, the dummy away
 * from the top, an address in no function); the function analysis'
 * refusals (alloca, a register written and not saved, written before
 * saved, shrink-wrapping, PAC); the sources of a register (an ADRP through
 * MOV and ADD #0, a 64-bit load on one path, a 32-bit write excluded, an
 * argument, a call's result, an ADD of an offset, the entry's pass-through)
 * and the frame words nothing reads.  No build output, no game.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "state_frames.h"

#define STP_PRE(t, t2, imm)                                                                        \
    (0xA9800000u | ((uint32_t)((imm) / 8) & 0x7Fu) << 15 | (uint32_t)(t2) << 10 | 31u << 5 |       \
     (uint32_t)(t))
#define STP_OFF(t, t2, imm)                                                                        \
    (0xA9000000u | ((uint32_t)((imm) / 8) & 0x7Fu) << 15 | (uint32_t)(t2) << 10 | 31u << 5 |       \
     (uint32_t)(t))
#define LDP_POST(t, t2, imm)                                                                       \
    (0xA8C00000u | ((uint32_t)((imm) / 8) & 0x7Fu) << 15 | (uint32_t)(t2) << 10 | 31u << 5 |       \
     (uint32_t)(t))
#define LDP_OFF(t, t2, imm)                                                                        \
    (0xA9400000u | ((uint32_t)((imm) / 8) & 0x7Fu) << 15 | (uint32_t)(t2) << 10 | 31u << 5 |       \
     (uint32_t)(t))
#define STR_X(t, n, imm)                                                                           \
    (0xF9000000u | (uint32_t)((imm) / 8) << 10 | (uint32_t)(n) << 5 | (uint32_t)(t))
#define LDR_X(t, n, imm)                                                                           \
    (0xF9400000u | (uint32_t)((imm) / 8) << 10 | (uint32_t)(n) << 5 | (uint32_t)(t))
#define ADD_X(d, n, imm) (0x91000000u | (uint32_t)(imm) << 10 | (uint32_t)(n) << 5 | (uint32_t)(d))
#define SUB_SP(imm) (0xD10003FFu | (uint32_t)(imm) << 10)
#define ADD_SP(imm) (0x910003FFu | (uint32_t)(imm) << 10)
#define MOV_X(d, m) (0xAA0003E0u | (uint32_t)(m) << 16 | (uint32_t)(d))
#define MOV_FP 0x910003FDu /* mov x29, sp */
#define ADRP(d) (0x90000000u | (uint32_t)(d))
#define BLR_X8 0xD63F0100u
#define RET 0xD65F03C0u
#define BL_FAR 0x94000400u /* bl +0x1000: a callee outside every function here */
#define DUMMY ICO_FRAMES_DUMMY_RA

static uint32_t bl_to(uint64_t from, uint64_t to)
{
    return 0x94000000u | ((uint32_t)(((int64_t)to - (int64_t)from) / 4) & 0x3FFFFFFu);
}

/* the functions, at their addresses in the "saving build" */
#define F_Y 0x10000u   /* frame 0 */
#define F_M 0x10100u   /* the middle */
#define F_W 0x10200u   /* the producer */
#define F_E 0x10300u   /* the entry */
#define F_T 0x10400u   /* a tail call to Y */
#define F_M2 0x10500u  /* a second function named as F_M */
#define F_W2 0x10600u  /* the producer calling F_T */
#define F_BAD 0x10700u /* paused at a call made with its frame popped */
#define F_REC 0x10800u /* its record below its stack pointer */

typedef struct Fn {
    uint64_t start;
    const char *name;
    uint32_t ws[16];
    size_t n;
    IcoFrameFn fn;
} Fn;

static Fn s_fn[12];
static int s_nfn;

static Fn *fn_add(uint64_t start, const char *name, const uint32_t *ws, size_t n)
{
    Fn *f = &s_fn[s_nfn++];

    f->start = start;
    f->name = name;
    memcpy(f->ws, ws, n * sizeof *ws);
    f->n = n;
    CHECK(ico_frames_fn_init(&f->fn, f->ws, n) == 0, "%s analysed", name);
    return f;
}

static int look(void *user, uint64_t ra, IcoFrameFn **fn, uint64_t *start, const char **name)
{
    int i;

    (void)user;
    for (i = 0; i < s_nfn; i++) {
        if (ra >= s_fn[i].start && ra < s_fn[i].start + 4u * s_fn[i].n) {
            *fn = &s_fn[i].fn;
            *start = s_fn[i].start;
            *name = s_fn[i].name;
            return 1;
        }
    }
    return 0;
}

/* the stack: [LO, HI) of the saving process */
#define HI 0x7F0000001000ull
#define LO (HI - 0x200u)

static unsigned char s_stack[0x210]; /* 0x10 more above HI: the stack's top moved (s_hi) */
static uint64_t s_hi = HI;
static uint64_t s_regs[ICO_FRAMES_CTX_WORDS];

static void put(uint64_t at, uint64_t v)
{
    memcpy(s_stack + (size_t)(at - LO), &v, 8);
}

static void build_funcs(void)
{
    const uint32_t y[] = {
        STP_PRE(29, 30, -0x20), STR_X(25, 31, 0x10),    MOV_FP, LDR_X(25, 0, 0), BL_FAR,
        LDR_X(25, 31, 0x10),    LDP_POST(29, 30, 0x20), RET};
    uint32_t m[] = {STP_PRE(29, 30, -0x10), MOV_FP, 0, LDP_POST(29, 30, 0x10), RET};
    uint32_t w[] = {STP_PRE(29, 30, -0x20), STP_OFF(26, 25, 0x10),  MOV_FP, ADRP(25), ADRP(26), 0,
                    LDP_OFF(26, 25, 0x10),  LDP_POST(29, 30, 0x20), RET};
    const uint32_t e[] = {STP_PRE(29, 30, -0x10), MOV_FP, BLR_X8, LDP_POST(29, 30, 0x10), RET};
    uint32_t t[1];

    s_nfn = 0;
    fn_add(F_Y, "f_y", y, 8);
    m[2] = bl_to(F_M + 8, F_Y);
    fn_add(F_M, "thread_main", m, 5);
    w[5] = bl_to(F_W + 20, F_M);
    fn_add(F_W, "f_w", w, 9);
    fn_add(F_E, "f_e", e, 5);
    t[0] = 0x14000000u | ((uint32_t)(((int64_t)F_Y - (int64_t)F_T) / 4) & 0x3FFFFFFu); /* b f_y */
    fn_add(F_T, "f_t", t, 1);
    m[2] = bl_to(F_M2 + 8, F_Y);
    fn_add(F_M2, "thread_main", m, 5);
    w[5] = bl_to(F_W2 + 20, F_T);
    fn_add(F_W2, "f_w2", w, 9);
    {
        /* a call after its epilogue (sp back at its CFA there) */
        const uint32_t bad[] = {STP_PRE(29, 30, -0x10), MOV_FP, BL_FAR,
                                LDP_POST(29, 30, 0x10), BL_FAR, RET};
        /* the record stored, then sp moved above it: the record below sp */
        const uint32_t rec[] = {SUB_SP(0x20), STP_OFF(29, 30, 0),     MOV_FP, ADD_SP(0x10),
                                BL_FAR,       LDP_OFF(29, 30, -0x10), RET};

        fn_add(F_BAD, "f_bad", bad, 6);
        fn_add(F_REC, "f_rec", rec, 7);
    }
}

static void free_funcs(void)
{
    int i;

    for (i = 0; i < s_nfn; i++) {
        ico_frames_fn_free(&s_fn[i].fn);
    }
    s_nfn = 0;
}

/* the chain f_e -> f_w -> (mid) -> f_y on the stack: mid 0 = f_m, 1 = no
   middle (f_w2 calls f_t, which tail-calls f_y and leaves no frame), 2 =
   f_m2 (thread_main's other copy); the page in x26 of the context and in
   f_y's x25 save slot */
static uint64_t s_sp_y, s_sp_w;

static void build_stack(int mid, uint64_t page)
{
    const uint64_t sp_e = HI - 0x10, sp_w = sp_e - 0x20;
    uint64_t sp_m = sp_w, sp_y;

    memset(s_stack, 0, sizeof s_stack);
    memset(s_regs, 0, sizeof s_regs);
    put(sp_e, 0);
    put(sp_e + 8, DUMMY);
    put(sp_w, sp_e);
    put(sp_w + 8, F_E + 12);
    if (mid != 1) {
        sp_m = sp_w - 0x10;
        put(sp_m, sp_w);
        put(sp_m + 8, F_W + 24);
    }
    sp_y = sp_m - 0x20;
    put(sp_y, mid == 1 ? sp_w : sp_m);
    put(sp_y + 8, mid == 0 ? F_M + 12 : mid == 2 ? F_M2 + 12 : F_W2 + 24);
    put(sp_y + 16, page);     /* f_y's save slot of x25: its caller's */
    put(sp_y + 24, page);     /* f_y's padding: a stale word */
    s_regs[25 - 19] = 0x1234; /* f_y's own x25 (a load) */
    s_regs[26 - 19] = page;
    s_regs[ICO_FRC_X29] = sp_y;
    s_regs[ICO_FRC_X30] = F_Y + 20;
    s_regs[ICO_FRC_LR] = F_Y + 20;
    s_regs[ICO_FRC_SP] = sp_y;
    s_sp_y = sp_y;
    s_sp_w = sp_w;
}

static int unwind(IcoFrame *fr, size_t *n, char *why, size_t wn)
{
    IcoFrameStack st;

    st.regs = s_regs;
    st.stack = s_stack;
    st.lo = LO;
    st.hi = s_hi;
    return ico_frames_unwind(&st, look, NULL, fr, ICO_FRAMES_MAX, n, why, wn);
}

static int src_is(const IcoRegSrc *s, int kind, uint32_t at, unsigned x)
{
    return s->kind == kind && s->at == at && s->x == x;
}

static void test_unwind(void)
{
    IcoFrame fr[ICO_FRAMES_MAX];
    IcoRegSrc src[8];
    unsigned ex = 9;
    size_t n = 0;
    char why[200];
    int mid;

    build_funcs();
    /* the chain: four frames, each at its call, the producer two frames up */
    build_stack(0, 0x7400295000ull);
    CHECK(unwind(fr, &n, why, sizeof why) == 0 && n == 4, "the chain unwinds: %zu %s", n, why);
    if (n == 4) {
        CHECK(fr[0].start == F_Y && fr[0].call == 4 && fr[0].sp == s_sp_y &&
                  fr[0].cfa == s_sp_y + 0x20,
              "frame 0: f_y at its switch call");
        CHECK(fr[1].start == F_M && fr[1].call == 2 && fr[2].start == F_W && fr[2].call == 5 &&
                  fr[3].start == F_E && fr[3].call == 2 && fr[3].cfa == HI,
              "frames 1-3: the middle, the producer, the entry at the stack's top");
        /* the pass-through: the context's x26 is f_y's (its entry's), f_m's
           (its entry's), then f_w's ADRP */
        CHECK(ico_frames_reg_sources(fr[0].fn, fr[0].call, 26, src, 8, &ex) == 1 &&
                  src_is(&src[0], ICO_SRC_ENTRY, 0, 26) && ex == 0,
              "f_y leaves x26 its caller's");
        CHECK(ico_frames_reg_sources(fr[1].fn, fr[1].call, 26, src, 8, &ex) == 1 &&
                  src_is(&src[0], ICO_SRC_ENTRY, 0, 26),
              "f_m leaves x26 its caller's");
        CHECK(ico_frames_reg_sources(fr[2].fn, fr[2].call, 26, src, 8, &ex) == 1 &&
                  src_is(&src[0], ICO_SRC_ADRP, 4, 26),
              "f_w's ADRP at word 4 made x26");
        CHECK(ico_frames_reg_sources(fr[2].fn, fr[2].call, 25, src, 8, &ex) == 1 &&
                  src_is(&src[0], ICO_SRC_ADRP, 3, 25),
              "f_w's ADRP at word 3 made x25 (f_y's save slot holds it)");
        CHECK(ico_frames_reg_sources(fr[0].fn, fr[0].call, 25, src, 8, &ex) == 1 &&
                  src_is(&src[0], ICO_SRC_FOREIGN, 3, ICO_SRC_LOAD),
              "f_y's own x25 is a load");
        CHECK(ico_frames_reg_sources(fr[3].fn, fr[3].call, 26, src, 8, &ex) == 1 &&
                  src_is(&src[0], ICO_SRC_ENTRY, 0, 26),
              "the entry frame passes x26 to minicoro's start");
        /* the frame words: f_y's padding is read by nothing; its save slot and
           record are read by its epilogue */
        CHECK(fr[0].fn->su.save[25 - 19] == 0x10 && ico_frames_slot_dead(fr[0].fn, 8) == 1,
              "f_y: x25 at CFA-0x10, the padding at CFA-0x8 dead");
    }
    /* a tail call leaves no frame: f_w calls f_t, which branches to f_y */
    for (mid = 1; mid <= 2; mid++) {
        build_stack(mid, 0x7400295000ull);
        n = 0;
        CHECK(unwind(fr, &n, why, sizeof why) == 0 && n == (mid == 1 ? 3u : 4u),
              "mid %d: unwinds: %zu %s", mid, n, why);
        if (mid == 1 && n == 3) {
            CHECK(fr[1].start == F_W2 && fr[1].call == 5 && fr[1].cfa == HI - 0x10,
                  "a tail call: f_y's caller is f_w2, whose call was to f_t (no frame of it)");
        }
        if (mid == 2 && n == 4) {
            CHECK(fr[1].start == F_M2 && strcmp(fr[1].name, "thread_main") == 0,
                  "two functions of one name: told apart by address");
        }
    }
    /* refusals */
    build_stack(0, 0x7400295000ull);
    s_regs[ICO_FRC_LR] = s_regs[ICO_FRC_X30] = F_Y + 16; /* after a load, not a call */
    CHECK(unwind(fr, &n, why, sizeof why) == -1 && strstr(why, "follows no BL or BLR") != NULL,
          "a return address after no call: %s", why);
    build_stack(0, 0x7400295000ull);
    s_regs[ICO_FRC_X30] = F_Y + 8;
    CHECK(unwind(fr, &n, why, sizeof why) == -1 &&
              strstr(why, "saved x30 and return address differ") != NULL,
          "x30 and lr apart: %s", why);
    build_stack(0, 0x7400295000ull);
    s_regs[ICO_FRC_X29] += 16;
    CHECK(unwind(fr, &n, why, sizeof why) == -1 && strstr(why, "frame pointer") != NULL,
          "a frame pointer not the frame's: %s", why);
    build_stack(0, 0x7400295000ull);
    put(s_sp_w + 8, 0x20000); /* f_w's return address in no function */
    CHECK(unwind(fr, &n, why, sizeof why) == -1 && strstr(why, "lies in no function") != NULL,
          "an address in no function: %s", why);
    build_stack(0, 0x7400295000ull);
    put(s_sp_w, 0x99); /* f_e's x29 as f_w saved it: not 0 */
    CHECK(unwind(fr, &n, why, sizeof why) == -1 && strstr(why, "frame pointer") != NULL,
          "the entry's frame pointer wrong: %s", why);
    build_stack(0, 0x7400295000ull);
    put(HI - 0x10, 0x5); /* the entry's saved x29 (minicoro's 0) */
    CHECK(unwind(fr, &n, why, sizeof why) == -1 && strstr(why, "minicoro's start") != NULL,
          "the dummy return address with a saved x29 not 0: %s", why);
    /* the dummy return address where the stack's top is not: the saved
       bytes run 0x10 past f_e's CFA */
    build_stack(0, 0x7400295000ull);
    s_hi = HI + 0x10;
    CHECK(unwind(fr, &n, why, sizeof why) == -1 && strstr(why, "away from the stack's top") != NULL,
          "the dummy return address below the stack's top: %s", why);
    s_hi = HI;
    /* paused at a call its function makes with its frame popped: every
       other check holds (x29, the record, the chain above), the sp one
       refuses */
    {
        const uint64_t sp_e = HI - 0x10, sp0 = sp_e - 0x10;

        memset(s_stack, 0, sizeof s_stack);
        memset(s_regs, 0, sizeof s_regs);
        put(sp_e, 0);
        put(sp_e + 8, DUMMY);
        put(sp0, sp_e);
        put(sp0 + 8, F_E + 12);
        s_regs[ICO_FRC_X29] = sp0;
        s_regs[ICO_FRC_X30] = s_regs[ICO_FRC_LR] = F_BAD + 20;
        s_regs[ICO_FRC_SP] = sp0;
        /* (a call with the frame popped now refuses the whole function,
           ICO_FR_CALLPOP: the unwinder's check at the paused call is implied) */
        CHECK(unwind(fr, &n, why, sizeof why) == -1 &&
                  strstr(why, "it calls with its frame not set (popped)") != NULL,
              "a call with the frame popped: %s", why);
        s_regs[ICO_FRC_X30] = s_regs[ICO_FRC_LR] = F_BAD + 12;
        CHECK(unwind(fr, &n, why, sizeof why) == -1 &&
                  strstr(why, "it calls with its frame not set (popped)") != NULL,
              "paused at its call with the frame set, the function still refused: %s", why);
        /* f_rec: its record 0x10 below its stack pointer, a chain readable
           there: refused */
        put(sp0 - 0x10, sp_e);
        put(sp0 - 8, F_E + 12);
        s_regs[ICO_FRC_X29] = sp0 - 0x10;
        s_regs[ICO_FRC_X30] = s_regs[ICO_FRC_LR] = F_REC + 20;
        /* (its setup run now ends at the sp move up, so the record bound
           is implied: refused for its stack pointer at the call) */
        CHECK(unwind(fr, &n, why, sizeof why) == -1, "a record below the stack pointer: %s", why);
    }
    free_funcs();
    printf("state_frames: the chain unwinds to minicoro's start, tail calls and repeated names "
           "too; its refusals named\n");
}

static void test_refusals(void)
{
    /* alloca: sp moved by a register */
    const uint32_t alloca_ws[] = {
        STP_PRE(29, 30, -0x10), MOV_FP, 0xCB2863FFu /* sub sp, sp, x8 */, BL_FAR, ADD_X(31, 29, 0),
        LDP_POST(29, 30, 0x10), RET};
    const uint32_t unsaved[] = {STP_PRE(29, 30, -0x10), MOV_FP, MOV_X(21, 0), BL_FAR,
                                LDP_POST(29, 30, 0x10), RET};
    const uint32_t early[] = {STP_PRE(29, 30, -0x20),
                              MOV_X(19, 0),
                              STR_X(19, 31, 0x10),
                              MOV_FP,
                              BL_FAR,
                              LDR_X(19, 31, 0x10),
                              LDP_POST(29, 30, 0x20),
                              RET};
    /* ico_sched_signal_sema's shape: the frame only on the path to the call */
    const uint32_t shrink[] = {0xB40000A0u /* cbz x0, +5 */,
                               STP_PRE(29, 30, -0x10),
                               MOV_FP,
                               BL_FAR,
                               LDP_POST(29, 30, 0x10),
                               RET};
    const uint32_t pac[] = {0xD503233Fu /* paciasp */, STP_PRE(29, 30, -0x10),    MOV_FP, BL_FAR,
                            LDP_POST(29, 30, 0x10),    0xD50323BFu /* autiasp */, RET};
    const uint32_t norec[] = {SUB_SP(0x10), BL_FAR, ADD_SP(0x10), RET};
    /* a store over its own save slot of x19 after the setup */
    const uint32_t over[] = {STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10),    MOV_FP,
                             MOV_X(19, 0),           STR_X(8, 31, 0x10),     BL_FAR,
                             LDR_X(19, 31, 0x10),    LDP_POST(29, 30, 0x20), RET};
    /* a store over its frame record (x29's slot at sp) after the setup */
    const uint32_t overrec[] = {STP_PRE(29, 30, -0x20), MOV_FP, STR_X(8, 31, 0), BL_FAR,
                                LDP_POST(29, 30, 0x20), RET};
    /* a B out of the function with its frame set, after its call */
    const uint32_t outb[] = {STP_PRE(29, 30, -0x10), MOV_FP, BL_FAR, 0x14000400u /* b +0x1000 */,
                             LDP_POST(29, 30, 0x10), RET};
    /* a branch out of the function with its frame set (GCC's .cold part) */
    const uint32_t out[] = {
        STP_PRE(29, 30, -0x10), MOV_FP, 0x35008000u /* cbnz w0, +0x1000 */, BL_FAR,
        LDP_POST(29, 30, 0x10), RET};
    /* a TBNZ out of the function with its frame set */
    const uint32_t outt[] = {
        STP_PRE(29, 30, -0x10), MOV_FP, 0x37008000u /* tbnz w0, #0, +0x1000 */, BL_FAR,
        LDP_POST(29, 30, 0x10), RET};
    /* x29 reloaded through sp, but from a slot that is not its record's */
    const uint32_t fpslot[] = {
        STP_PRE(29, 30, -0x20), MOV_FP, BL_FAR, LDR_X(29, 31, 0x10) /* ldr x29, [sp, #0x10] */,
        LDP_POST(29, 30, 0x20), RET};
    /* x29 written after the setup (not its reload from the record) */
    const uint32_t fpw[] = {STP_PRE(29, 30, -0x10), MOV_FP, BL_FAR, MOV_X(29, 0),
                            LDP_POST(29, 30, 0x10), RET};

    const struct {
        const uint32_t *ws;
        size_t n;
        int err;
        size_t at;
        const char *what;
    } c[] = {{alloca_ws, 7, ICO_FR_SP, 2, "alloca"},
             {unsaved, 6, ICO_FR_UNSAVED, 2, "x21 written, not saved"},
             {early, 8, ICO_FR_EARLY, 2, "x19 written before saved"},
             {shrink, 6, ICO_FR_SHRINK, 1, "shrink-wrapped"},
             {pac, 7, ICO_FR_PAC, 0, "a signed return address"},
             {norec, 4, ICO_FR_RECORD, 1, "no frame record"},
             {over, 9, ICO_FR_SAVEOVER, 4, "a store over a save slot"},
             {out, 6, ICO_FR_OUT, 2, "a branch out with the frame set"},
             {overrec, 6, ICO_FR_SAVEOVER, 2, "a store over the frame record"},
             {outb, 6, ICO_FR_OUT, 3, "a B out with the frame set"},
             {fpw, 6, ICO_FR_FP, 3, "x29 written after the setup"},
             {outt, 6, ICO_FR_OUT, 2, "a TBNZ out with the frame set"},
             {fpslot, 6, ICO_FR_FP, 3, "x29 reloaded from another slot"}};

    size_t i;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        IcoFrameFn f;
        IcoRegSrc src[4];

        CHECK(ico_frames_fn_init(&f, c[i].ws, c[i].n) == 0);
        CHECK(f.err == c[i].err && f.at == c[i].at, "%s: error %d at %zu (%s), want %d at %zu",
              c[i].what, f.err, f.at, ico_frames_err_text(f.err), c[i].err, c[i].at);
        CHECK(ico_frames_reg_sources(&f, 3, 19, src, 4, NULL) == -1 &&
                  ico_frames_slot_dead(&f, 8) == 0,
              "%s: no sources, no dead word", c[i].what);
        ico_frames_fn_free(&f);
    }
    {
        /* a tail call made with the frame popped, and the epilogue's reload
           of x29 from the record: followed */
        const uint32_t tail[] = {STP_PRE(29, 30, -0x10), MOV_FP, BL_FAR, LDP_POST(29, 30, 0x10),
                                 0x14000400u /* b +0x1000 */};
        IcoFrameFn f;

        /* x29 reloaded from its record as the second register of a pair
           (the record at sp + 0x10) */
        const uint32_t rt2[] = {SUB_SP(0x20),
                                STP_OFF(29, 30, 0x10),
                                ADD_X(29, 31, 0x10),
                                BL_FAR,
                                LDP_OFF(9, 29, 0x8) /* ldp x9, x29, [sp, #8] */,
                                LDR_X(30, 31, 0x18),
                                ADD_SP(0x20),
                                RET};
        IcoFrameTail tl[2];

        CHECK(ico_frames_fn_init(&f, tail, 5) == 0 && f.err == 0, "a tail call, frame popped: %d",
              f.err);
        CHECK(ico_frames_tail_calls(&f, tl, 2) == 1 && tl[0].at == 4 && tl[0].kind == 1 &&
                  tl[0].disp == 0x400,
              "its tail call listed");
        ico_frames_fn_free(&f);
        {
            /* a branch inside it after the epilogue is no tail call; the B out is */
            const uint32_t tail2[] = {STP_PRE(29, 30, -0x10),
                                      MOV_FP,
                                      BL_FAR,
                                      LDP_POST(29, 30, 0x10),
                                      0xB4000040u /* cbz x0, +8 */,
                                      0x14000400u /* b +0x1000 */,
                                      RET};
            IcoFrameFn f2;

            CHECK(ico_frames_fn_init(&f2, tail2, 7) == 0 && f2.err == 0 &&
                      ico_frames_tail_calls(&f2, tl, 2) == 1 && tl[0].at == 5,
                  "a branch inside after the epilogue: no tail call");
            ico_frames_fn_free(&f2);
        }
        CHECK(ico_frames_fn_init(&f, rt2, 8) == 0 && f.err == 0,
              "x29 reloaded from its record as a pair's second register: %d", f.err);
        ico_frames_fn_free(&f);
    }
    printf("state_frames: alloca, an unsaved or early write, shrink-wrapping, PAC, no record, a "
           "store over a save slot, a branch out with the frame set and a later x29 refused\n");
}

static void test_sources(void)
{
    uint32_t s[] = {STP_PRE(29, 30, -0x20),
                    STP_OFF(20, 19, 0x10),
                    MOV_FP,
                    ADRP(8),
                    MOV_X(19, 8),
                    ADD_X(20, 8, 0),
                    0xB4000060u /* cbz x0, +3: to the call */,
                    LDR_X(19, 1, 0),
                    0x528000B4u /* mov w20, #5 */,
                    BL_FAR,
                    LDP_OFF(20, 19, 0x10),
                    LDP_POST(29, 30, 0x20),
                    RET};
    IcoFrameFn f;
    IcoRegSrc src[8];
    unsigned ex = 9;
    int k;

    CHECK(ico_frames_fn_init(&f, s, 13) == 0 && f.err == 0, "the sources' function: %d", f.err);
    /* x19: the ADRP through a MOV on the branch, a 64-bit load on the other path */
    k = ico_frames_reg_sources(&f, 9, 19, src, 8, &ex);
    CHECK(k == 2 && src_is(&src[0], ICO_SRC_ADRP, 3, 8) &&
              src_is(&src[1], ICO_SRC_FOREIGN, 7, ICO_SRC_LOAD) && ex == 0,
          "x19: the ADRP and a load: %d", k);
    /* x20: the ADRP through ADD #0, a 32-bit write excluded */
    k = ico_frames_reg_sources(&f, 9, 20, src, 8, &ex);
    CHECK(k == 1 && src_is(&src[0], ICO_SRC_ADRP, 3, 8) && ex == 1,
          "x20: the ADRP, the 32-bit write excluded: %d %u", k, ex);
    /* x0: an argument; after the call, the call's result */
    k = ico_frames_reg_sources(&f, 9, 0, src, 8, &ex);
    CHECK(k == 1 && src_is(&src[0], ICO_SRC_FOREIGN, 0, ICO_SRC_ARG), "x0: an argument: %d", k);
    k = ico_frames_reg_sources(&f, 10, 0, src, 8, &ex);
    CHECK(k == 1 && src_is(&src[0], ICO_SRC_FOREIGN, 9, ICO_SRC_CALL),
          "x0 after the call: its result: %d", k);
    /* x21: the function never writes it: the caller's */
    k = ico_frames_reg_sources(&f, 9, 21, src, 8, &ex);
    CHECK(k == 1 && src_is(&src[0], ICO_SRC_ENTRY, 0, 21), "x21: the caller's: %d", k);
    ico_frames_fn_free(&f);
    /* a 64-bit constant write (MOVZ x20) is no 32-bit write: FOREIGN */
    s[8] = 0xD28000B4u; /* movz x20, #5 */
    CHECK(ico_frames_fn_init(&f, s, 13) == 0 && f.err == 0);
    k = ico_frames_reg_sources(&f, 9, 20, src, 8, &ex);
    CHECK(k == 2 && src_is(&src[0], ICO_SRC_ADRP, 3, 8) &&
              src_is(&src[1], ICO_SRC_FOREIGN, 8, ICO_SRC_OTHER) && ex == 0,
          "x20: a 64-bit constant on one path: FOREIGN: %d %u", k, ex);
    ico_frames_fn_free(&f);
    /* a copy of xzr is passed over and not counted */
    s[8] = MOV_X(20, 31);
    CHECK(ico_frames_fn_init(&f, s, 13) == 0 && f.err == 0);
    k = ico_frames_reg_sources(&f, 9, 20, src, 8, &ex);
    CHECK(k == 1 && src_is(&src[0], ICO_SRC_ADRP, 3, 8) && ex == 0,
          "x20: a copy of xzr passed over, uncounted: %d %u", k, ex);
    ico_frames_fn_free(&f);
    s[8] = 0x528000B4u;
    /* an ADD of an offset ends the page */
    s[5] = ADD_X(20, 8, 0x10);
    CHECK(ico_frames_fn_init(&f, s, 13) == 0 && f.err == 0);
    k = ico_frames_reg_sources(&f, 9, 20, src, 8, &ex);
    CHECK(k == 1 && src_is(&src[0], ICO_SRC_FOREIGN, 5, ICO_SRC_ADD), "x20: an ADD of 0x10: %d", k);
    ico_frames_fn_free(&f);
    printf("state_frames: a register's sources by its function's paths\n");
}

static void test_dead(void)
{
    /* ico_fiber_yield's shape: sp only compared, a word stored and read
       back, the record above the locals */
    uint32_t d[] = {SUB_SP(0x30),
                    STP_OFF(29, 30, 0x10),
                    ADD_X(29, 31, 0x10),
                    ADD_X(10, 31, 0) /* mov x10, sp */,
                    0xEB09015Fu /* cmp x10, x9 */,
                    STR_X(8, 31, 8),
                    BL_FAR,
                    LDR_X(9, 31, 8),
                    LDP_OFF(29, 30, 0x10),
                    ADD_SP(0x30),
                    RET};
    IcoFrameFn f;

    CHECK(ico_frames_fn_init(&f, d, 11) == 0 && f.err == 0 && f.su.size == 0x30 &&
              f.su.rec == 0x20 && f.su.fp == 0x20,
          "the dead words' function: %d", f.err);
    CHECK(ico_frames_slot_stored(&f, 0x28) == 1 && ico_frames_slot_stored(&f, 0x30) == 0 &&
              ico_frames_slot_stored(&f, 0x10) == 0,
          "sp+8 stored after the setup (an argument its callees may read), sp+0 and sp+0x20 not");
    /* x10 still holds sp at the call, and a callee may read any of x0-x28:
       the frame's address leaves it, nothing is dead */
    CHECK(ico_frames_slot_dead(&f, 0x30) == 0 && ico_frames_slot_dead(&f, 0x8) == 0 && f.escapes,
          "sp kept in x10 at the call: nothing dead");
    ico_frames_fn_free(&f);
    /* sp compared in place (cmp sp, x9): no register holds it */
    d[3] = 0xEB2963FFu; /* cmp sp, x9 */
    d[4] = 0xD503201Fu;
    CHECK(ico_frames_fn_init(&f, d, 11) == 0 && f.err == 0);
    CHECK(ico_frames_slot_dead(&f, 0x30) == 1 && ico_frames_slot_dead(&f, 0x28) == 0 &&
              ico_frames_slot_dead(&f, 0x10) == 1 && ico_frames_slot_dead(&f, 0x8) == 1 &&
              !f.escapes,
          "sp+0 dead, sp+8 read back, sp+0x20 and sp+0x28 dead (sp only compared)");
    ico_frames_fn_free(&f);
    d[3] = ADD_X(10, 31, 0);
    d[4] = 0xEB09015Fu;
    /* a store through sp at a register offset: every word may be stored */
    d[5] = 0xF8296BE8u; /* str x8, [sp, x9] */
    CHECK(ico_frames_fn_init(&f, d, 11) == 0 && f.err == 0);
    CHECK(ico_frames_slot_stored(&f, 0x30) == 1 && ico_frames_slot_stored(&f, 0x10) == 1,
          "a store at an unknown offset: every word stored");
    ico_frames_fn_free(&f);
    d[5] = STR_X(8, 31, 8);
    /* the frame's address handed to a call: no word of it is dead */
    d[3] = ADD_X(0, 31, 8);
    d[4] = 0xD503201Fu;
    CHECK(ico_frames_fn_init(&f, d, 11) == 0 && f.err == 0);
    CHECK(ico_frames_slot_dead(&f, 0x30) == 0 && f.escapes, "an escaped frame: nothing dead");
    ico_frames_fn_free(&f);
    /* a frame address in x1, then a PRFM whose prefetch operation field is
       1: the decoder claims a write of x1, no sure write: still a frame
       address at the call (escaped) */
    d[3] = ADD_X(1, 31, 8);
    d[4] = 0xF9800061u; /* prfm pldl1strm, [x3] */
    CHECK(ico_frames_fn_init(&f, d, 11) == 0 && f.err == 0);
    CHECK(ico_frames_slot_dead(&f, 0x30) == 0 && f.escapes,
          "a claimed write ends no frame address: escaped");
    ico_frames_fn_free(&f);
    {
        /* its caller's frame above its CFA: a stack argument read after
           its call, and none */
        const uint32_t g[] = {STP_PRE(29, 30, -0x10),
                              MOV_FP,
                              BL_FAR,
                              LDR_X(9, 29, 0x18) /* ldr x9, [x29, #0x18]: CFA + 8 */,
                              LDP_POST(29, 30, 0x10),
                              RET};
        const uint32_t h[] = {STP_PRE(29, 30, -0x10), MOV_FP, BL_FAR, LDP_POST(29, 30, 0x10), RET};

        CHECK(ico_frames_fn_init(&f, g, 6) == 0 && f.err == 0);
        CHECK(ico_frames_reads_above(&f, 8) == 1 && ico_frames_reads_above(&f, 0) == 0 &&
                  ico_frames_reads_above(&f, 0x10) == 0,
              "a stack argument at CFA + 8 read, its neighbours not");
        ico_frames_fn_free(&f);
        CHECK(ico_frames_fn_init(&f, h, 5) == 0 && f.err == 0);
        CHECK(ico_frames_reads_above(&f, 0) == 0 && ico_frames_reads_above(&f, 8) == 0,
              "no stack argument read");
        ico_frames_fn_free(&f);
    }
    printf("state_frames: a frame's words nothing reads\n");
}

/* the form for leaving a word (ico_frames_quiet_after): each clause, an
   instruction of it after the paused call kept, one outside it refusing at
   its word; and the refusals ico_frames_fn_init adds for it */
static void test_form(void)
{
    const uint32_t base[] = {
        STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10),    MOV_FP, BL_FAR, 0xD503201Fu,
        LDR_X(19, 31, 0x10),    LDP_POST(29, 30, 0x20), RET};

    const struct {
        uint32_t w;
        int quiet;
        const char *what;
    } c[] = {
        {0xD503201Fu, 1, "1: NOP"},
        {0xD503245Fu, 1, "1: BTI"},
        {0x54000020u, 1, "2: a B.cond inside"},
        {LDR_X(9, 31, 8), 1, "4: a load through sp inside the frame"},
        {STR_X(9, 31, 0x18), 1, "4: a store through sp inside the frame"},
        {LDR_X(9, 31, 0x20), 0, "4: a load through sp above the CFA"},
        {LDR_X(9, 29, 0x20), 0, "4: a load through x29 above the CFA"},
        {LDR_X(9, 29, 0), 1, "4: a load of the record's x29 (nothing read through it)"},
        {LDR_X(9, 1, 0), 0, "a load through another register (what it holds is not known)"},
        {0xF8626829u, 0, "a register-offset load through another register"},
        {0xF9000029u, 0, "a store through another register"},
        {0xF9400149u, 0, "a load through x10 (the stack pointer after minicoro's switch)"},
        {ADD_X(9, 1, 1), 1, "5: data processing"},
        {ADD_X(9, 31, 0), 0, "5: sp read (mov x9, sp)"},
        {MOV_X(9, 29), 0, "5: x29 read (mov x9, x29)"},
        {BL_FAR, 0, "a call (BL)"},
        {BLR_X8, 0, "a call (BLR)"},
        {0xD4000001u, 0, "an exception word (SVC)"},
        {0xD53BD049u, 0, "a system word (MRS)"},
        {0xC85F7C29u, 0, "an exclusive load (LDXR)"},
    };

    uint32_t ws[8];
    IcoFrameFn f;
    size_t i, at = 9;

    for (i = 0; i < sizeof c / sizeof c[0]; i++) {
        memcpy(ws, base, sizeof ws);
        ws[4] = c[i].w;
        CHECK(ico_frames_fn_init(&f, ws, 8) == 0 && f.err == 0, "%s: followed (%d)", c[i].what,
              f.err);
        CHECK(ico_frames_quiet_after(&f, 3, &at) == c[i].quiet && (c[i].quiet || at == 4),
              "%s: %s the form (at %zu)", c[i].what, c[i].quiet ? "inside" : "outside", at);
        ico_frames_fn_free(&f);
    }
    /* 2: a branch out (a tail call, the frame popped): outside */
    memcpy(ws, base, sizeof ws);
    ws[7] = 0x14000400u; /* b +0x1000 */
    CHECK(ico_frames_fn_init(&f, ws, 8) == 0 && f.err == 0 &&
              ico_frames_quiet_after(&f, 3, &at) == 0 && at == 7,
          "a tail call after the resume: outside the form at %zu", at);
    ico_frames_fn_free(&f);
    /* the frame's address passed to the paused call: outside, at once */
    {
        const uint32_t e[] = {
            STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10),    MOV_FP, ADD_X(0, 31, 8), BL_FAR,
            LDR_X(19, 31, 0x10),    LDP_POST(29, 30, 0x20), RET};

        CHECK(ico_frames_fn_init(&f, e, 8) == 0 && f.err == 0 &&
                  ico_frames_quiet_after(&f, 4, &at) == 0,
              "an escaped frame: outside the form");
        ico_frames_fn_free(&f);
    }
    /* the frame record's x29 (the caller's frame pointer) loaded and used as
       a base, and a frame address kept in x19 across the call: the frame's
       address leaves it, so no word of it is dead and it has not the form */
    {
        const uint32_t walk[] = {STP_PRE(29, 30, -0x20),
                                 STR_X(19, 31, 0x10),
                                 MOV_FP,
                                 BL_FAR,
                                 LDR_X(9, 29, 0),
                                 0xF85F012Au /* ldur x10, [x9, #-0x10] */,
                                 LDR_X(19, 31, 0x10),
                                 LDP_POST(29, 30, 0x20),
                                 RET};
        const uint32_t walkctl[] = {STP_PRE(29, 30, -0x20),
                                    STR_X(19, 31, 0x10),
                                    MOV_FP,
                                    BL_FAR,
                                    LDR_X(9, 29, 0),
                                    ADD_X(10, 9, 8),
                                    LDR_X(19, 31, 0x10),
                                    LDP_POST(29, 30, 0x20),
                                    RET};
        const uint32_t pair[] = {STP_PRE(29, 30, -0x20),
                                 STR_X(19, 31, 0x10),
                                 MOV_FP,
                                 BL_FAR,
                                 LDP_OFF(9, 10, 0),
                                 0xF9400140u /* ldr x0, [x10] */,
                                 0xF9400120u /* ldr x0, [x9] */,
                                 LDR_X(19, 31, 0x10),
                                 LDP_POST(29, 30, 0x20),
                                 RET};
        const uint32_t simd[] = {STP_PRE(29, 30, -0x20),
                                 STR_X(19, 31, 0x10),
                                 MOV_FP,
                                 BL_FAR,
                                 0xFD4003BFu /* ldr d31, [x29]: v31, not xzr */,
                                 LDR_X(19, 31, 0x10),
                                 LDP_POST(29, 30, 0x20),
                                 RET};
        const uint32_t keep19[] = {
            STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10),    MOV_FP, ADD_X(19, 31, 0x18), BL_FAR,
            LDR_X(19, 31, 0x10),    LDP_POST(29, 30, 0x20), RET};
        const uint32_t keep9[] = {
            STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10),    MOV_FP, ADD_X(9, 31, 0x18), BL_FAR,
            LDR_X(19, 31, 0x10),    LDP_POST(29, 30, 0x20), RET};
        const uint32_t ret9[] = {
            STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10),    MOV_FP, BL_FAR, ADD_X(9, 31, 0x18),
            LDR_X(19, 31, 0x10),    LDP_POST(29, 30, 0x20), RET};

        const struct {
            const uint32_t *ws;
            size_t n, k;
            int quiet;
            size_t at;
            int dead;
            const char *what;
        } r[] = {
            {walk, 9, 3, 0, 3, 0, "the record's x29 loaded, then a load through it"},
            {walkctl, 9, 3, 1, 0, 1, "the record's x29 loaded and only added to"},
            {pair, 10, 3, 0, 3, 0, "the record read by a pair: x9 (x29's slot) a frame address"},
            {simd, 8, 3, 0, 3, 0, "the record's x29 loaded into a SIMD register (not followed)"},
            {keep19, 8, 4, 0, 4, 0, "a frame address in x19 at the call"},
            {keep9, 8, 4, 0, 4, 0, "a frame address in x9 at the call"},
            /* at a return only x0-x8 count; its sp read is outside the form */
            {ret9, 8, 3, 0, 4, 1, "a frame address in x9 at the return"},
        };

        for (i = 0; i < sizeof r / sizeof r[0]; i++) {
            CHECK(ico_frames_fn_init(&f, r[i].ws, r[i].n) == 0 && f.err == 0, "%s: followed (%d)",
                  r[i].what, f.err);
            CHECK(ico_frames_quiet_after(&f, r[i].k, &at) == r[i].quiet && at == r[i].at &&
                      ico_frames_slot_dead(&f, 0x8) == r[i].dead,
                  "%s: %s the form (at %zu), padding %s", r[i].what,
                  r[i].quiet ? "inside" : "outside", at, r[i].dead ? "dead" : "not dead");
            ico_frames_fn_free(&f);
        }
    }
    /* 3: RET only with sp at the CFA and x29 and x30 reloaded from the record
       on the path: else the caller would resume with another sp, frame
       pointer or return address (code the form never saw) */
    {
        const uint32_t retx30[] = {
            STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10),    MOV_FP,       BL_FAR,
            LDR_X(19, 31, 0x10),    LDP_POST(29, 30, 0x20), MOV_X(30, 9), RET};
        const uint32_t retsp[] = {STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10), MOV_FP, BL_FAR,
                                  LDR_X(19, 31, 0x10),    LDP_OFF(29, 30, 0),  RET};
        const uint32_t ret29[] = {STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10), MOV_FP,       BL_FAR,
                                  LDR_X(19, 31, 0x10),    LDR_X(30, 31, 8),    ADD_SP(0x20), RET};
        const uint32_t retok[] = {
            STP_PRE(29, 30, -0x20), STR_X(19, 31, 0x10), MOV_FP,       BL_FAR, LDR_X(19, 31, 0x10),
            LDR_X(30, 31, 8),       LDR_X(29, 31, 0),    ADD_SP(0x20), RET};

        const struct {
            const uint32_t *ws;
            size_t n, at;
            const char *what;
        } r[] = {{retx30, 8, 7, "x30 written after its reload"},
                 {retsp, 7, 6, "sp not back at the CFA"},
                 {ret29, 8, 7, "x29 not reloaded"},
                 {retok, 9, 0, "x30 and x29 reloaded one by one, sp popped"}};

        for (i = 0; i < sizeof r / sizeof r[0]; i++) {
            CHECK(ico_frames_fn_init(&f, r[i].ws, r[i].n) == 0 && f.err == 0, "%s: followed (%d)",
                  r[i].what, f.err);
            CHECK(ico_frames_quiet_after(&f, 3, &at) == (r[i].at == 0) && at == r[i].at,
                  "a return with %s: %s the form (at %zu)", r[i].what,
                  r[i].at == 0 ? "inside" : "outside", at);
            ico_frames_fn_free(&f);
        }
    }
    /* ico_frames_fn_init's refusals for the form */
    {
        const uint32_t setupst[] = {STP_PRE(29, 30, -0x10),
                                    MOV_FP,
                                    0xF81F0FE8u /* str x8, [sp, #-0x10]! */,
                                    BL_FAR,
                                    ADD_SP(0x10),
                                    LDP_POST(29, 30, 0x10),
                                    RET};
        const uint32_t fpreach[] = {STP_PRE(29, 30, -0x20),
                                    MOV_FP,
                                    BL_FAR,
                                    LDP_POST(29, 30, 0x20),
                                    0xF85F03A9u /* ldur x9, [x29, #-0x10] */,
                                    RET};
        const uint32_t callpop[] = {STP_PRE(29, 30, -0x10), MOV_FP, BL_FAR,
                                    LDP_POST(29, 30, 0x10), BL_FAR, RET};
        const uint32_t unreached[] = {
            STP_PRE(29, 30, -0x10), MOV_FP, BL_FAR, LDP_POST(29, 30, 0x10), RET,
            LDR_X(9, 31, 0),        RET};

        const struct {
            const uint32_t *ws;
            size_t n;
            int err;
            size_t at;
            const char *what;
        } r[] = {{setupst, 7, ICO_FR_SETUPST, 2, "a setup word storing no save"},
                 {fpreach, 6, ICO_FR_FP, 4, "an access through x29 after its reload"},
                 {callpop, 6, ICO_FR_CALLPOP, 4, "a call with the frame popped"},
                 {unreached, 7, ICO_FR_UNREACHED, 5, "an unreached word (a landing pad)"}};

        for (i = 0; i < sizeof r / sizeof r[0]; i++) {
            CHECK(ico_frames_fn_init(&f, r[i].ws, r[i].n) == 0 && f.err == r[i].err &&
                      f.at == r[i].at,
                  "%s: error %d at %zu, want %d at %zu", r[i].what, f.err, f.at, r[i].err, r[i].at);
            ico_frames_fn_free(&f);
        }
    }
    printf("state_frames: the form for leaving a word, clause by clause\n");
}

int main(void)
{
    test_unwind();
    test_refusals();
    test_sources();
    test_dead();
    test_form();
    return ico_check_summary("state_frames");
}
