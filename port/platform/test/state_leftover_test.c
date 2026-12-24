/*
 * port/platform/test/state_leftover_test.c
 *
 * A word inside a function that differs in this build, or lies at another
 * number of its name (state_xbuild.h ICO_XB_STALE_RULE, ICO_XB_NUMBER_RULE;
 * state_held.h): two synthetic arm64 builds A (it saved) and B (it loads)
 * with statics of one name, a waiting thread's slot and an arena, saved by
 * the save's own code, checked by the load's and put through the restore's
 * own scan.  Nothing of the game starts, no file is read.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../test/ico_check.h"
#include "code_hash.h"
#include "legacy_dir.h"
#include "state_frames.h"
#include "state_legacy.h"
#include "state_legacy_judge.h"
#include "state_reloc.h"
#include "state_syms.h"
#include "state_xbuild.h"

#define IMG 0x8000u
#define TEXT_LO 0x1000u
#define TEXT_HI 0x5000u
#define DATA 0x6000u
#define STEP 0x40u
#define ROWS 16

enum { CTRL = 32, STACK = 64, REGS = 8 }; /* words: a slot's control page, its stack, x19's place */

typedef struct Fn {
    unsigned imm; /* its first word: mov x0, #imm (a function's own code) */
    unsigned to;  /* what it calls (the code hash leaves it out) */
} Fn;

typedef struct Build {
    uint8_t *raw, *mem;
    uint64_t lo;
    IcoSymTab *tab;
    char nm[1024];
    size_t nm_n;
    uint64_t rows[3 * ROWS]; /* its legacy table's hashes */
    size_t n_row;
} Build;

static void put32(Build *g, uint64_t off, uint32_t w)
{
    memcpy(g->mem + off, &w, 4);
}

static uint32_t bl(uint64_t from, uint64_t to)
{
    return 0x94000000u | ((uint32_t)((int64_t)(to - from) / 4) & 0x3FFFFFFu);
}

/* n statics g_sel from `at` on (mov x0, #imm; bl to; ret), then f_after;
   g_long, whose body runs over the page start 0x3000, and g_page, whose ADRP
   makes the page of DATA in x19, both of the immediate `imm` */
static int make(Build *g, uint64_t at, const Fn *f, int n, unsigned imm)
{
    IcoSymTabEnv e;
    char why[160];
    size_t i;
    int k;

    memset(g, 0, sizeof *g);
    g->raw = (uint8_t *)calloc(1, IMG + 4096u);
    if (g->raw == NULL) {
        return -1;
    }
    g->mem = g->raw + ((4096u - ((uintptr_t)g->raw & 4095u)) & 4095u);
    g->lo = (uint64_t)(uintptr_t)g->mem;
    g->nm_n = (size_t)snprintf(g->nm, sizeof g->nm,
                               "%016x T ico_diag_init\n%016x T ico_diag_log\n%016x T f_other\n",
                               0x1800u, 0x1880u, 0x1900u);
    put32(g, 0x1800, 0xD65F03C0u);
    put32(g, 0x1880, 0xD65F03C0u);
    put32(g, 0x1900, 0xD65F03C0u);
    for (k = 0; k < n; k++) {
        const uint64_t o = at + STEP * (unsigned)k;

        g->nm_n += (size_t)snprintf(g->nm + g->nm_n, sizeof g->nm - g->nm_n, "%016llx t g_sel\n",
                                    (unsigned long long)o);
        put32(g, o, 0xD2800000u | (uint32_t)f[k].imm << 5);
        put32(g, o + 4, bl(o + 4, f[k].to));
        put32(g, o + 8, 0xD65F03C0u);
    }
    g->nm_n += (size_t)snprintf(g->nm + g->nm_n, sizeof g->nm - g->nm_n,
                                "0000000000002400 T f_after\n0000000000002800 T g_page\n"
                                "0000000000002f00 T g_long\n0000000000003100 T f_last\n");
    put32(g, 0x2400, 0xD65F03C0u);
    /* g_page: adrp x19, DATA; mov x0, #imm; ret */
    put32(g, 0x2800,
          0x90000000u | (((DATA - 0x2000u) >> 12 & 3u) << 29) | (((DATA - 0x2000u) >> 14) << 5) |
              19u);
    put32(g, 0x2804, 0xD2800000u | (uint32_t)imm << 5);
    put32(g, 0x2808, 0xD65F03C0u);
    put32(g, 0x2f00, 0xD2800000u | (uint32_t)imm << 5);
    for (i = 0x2f04; i < 0x30fc; i += 4) {
        put32(g, i, 0x91000400u); /* add x0, x0, #1 */
    }
    put32(g, 0x30fc, 0xD65F03C0u);
    put32(g, 0x3100, 0xD65F03C0u);
    memset(&e, 0, sizeof e);
    e.anchor = "ico_diag_init";
    e.anchor_addr = g->lo + 0x1800;
    e.check = "ico_diag_log";
    e.check_addr = g->lo + 0x1880;
    e.image_lo = g->lo;
    e.image_hi = g->lo + IMG;
    e.text_lo = g->lo + TEXT_LO;
    e.text_hi = g->lo + TEXT_HI;
    e.game_lo[1] = g->lo + DATA + 0x800;
    e.game_hi[1] = g->lo + DATA + 0x900;
    e.arch = ICO_CODE_A64;
    g->tab = ico_symtab_parse(g->nm, g->nm_n, &e, why, sizeof why);
    CHECK(g->tab != NULL && g->tab->n_unit <= ROWS, "the table: %s", why);
    if (g->tab == NULL) {
        return -1;
    }
    /* its units are in address order */
    for (i = 0; i < g->tab->n_unit && i < ROWS; i++) {
        g->rows[3 * i] = g->tab->unit[i].start - g->lo;
        g->rows[3 * i + 1] = g->rows[3 * i + 2] =
            ico_symtab_unit_hash_rules(g->tab, &g->tab->unit[i], ICO_CODE_HASH_RULES);
        g->n_row++;
    }
    return 0;
}

static void drop(Build *g)
{
    ico_symtab_free(g->tab);
    free(g->raw);
    memset(g, 0, sizeof *g);
}

static void image_of(const Build *g, IcoStateImage *im)
{
    memset(im, 0, sizeof *im);
    im->lo = g->lo;
    im->hi = g->lo + IMG;
    im->text_lo = g->lo + TEXT_LO;
    im->text_hi = g->lo + TEXT_HI;
}

/* the state: a slot (its stack's first DEAD_N words dead, the red zone,
   then live ones) and an arena */
enum { DEAD_N = 16, LIVE_AT = CTRL + DEAD_N + ICO_STATE_RED_ZONE / 8 };

static uint64_t s_slot[CTRL + STACK], s_arena[2];

static void slot_clear(void)
{
    memset(s_slot, 0, sizeof s_slot);
    memset(s_arena, 0, sizeof s_arena);
    s_slot[REGS + ICO_FRC_SP] = (uint64_t)(uintptr_t)(s_slot + LIVE_AT);
}

/* old: the record as an earlier version wrote it, without the number of
   functions of each name (the unit rows' flags from bit 8 on) */
static void *save(const Build *a, int old, size_t *n)
{
    IcoXbProc p;
    IcoXbRefs *r;
    IcoXbStats st;
    void *sec = NULL;

    memset(&p, 0, sizeof p);
    p.tab = a->tab;
    image_of(a, &p.image);
    p.game_lo[1] = a->tab->env.game_lo[1];
    p.game_hi[1] = a->tab->env.game_hi[1];
    p.any_address = 1;
    p.judge_lo = 0x0000007400000000ull;
    *n = 0;
    r = ico_xb_begin(&p);
    if (r == NULL) {
        return NULL;
    }
    ico_xb_frames(r, 1);
    ico_xb_where(r, "fiber slot 0");
    ico_xb_scan(r, s_slot, CTRL * 8u, (uint64_t)(uintptr_t)s_slot, 1);
    ico_xb_scan(r, s_slot + CTRL, DEAD_N * 8u, (uint64_t)(uintptr_t)(s_slot + CTRL), 0);
    ico_xb_scan(r, s_slot + CTRL + DEAD_N, (STACK - DEAD_N) * 8u,
                (uint64_t)(uintptr_t)(s_slot + CTRL + DEAD_N), 1);
    ico_xb_frames(r, 0);
    ico_xb_where(r, "the arena");
    ico_xb_scan(r, s_arena, sizeof s_arena, (uint64_t)(uintptr_t)s_arena, 1);
    CHECK(ico_xb_finish(r, &sec, n, &st) == 0, "ico_xb_finish");
    if (sec != NULL && old) {
        /* the record: 80 bytes of head (its unit count at 20), then 48 a
           unit, the flags at 40 */
        uint8_t *b = (uint8_t *)sec;
        uint32_t nu, i;

        memcpy(&nu, b + 20, 4);
        for (i = 0; i < nu && 80u + 48u * (i + 1u) <= *n; i++) {
            memset(b + 80u + 48u * i + 41u, 0, 3);
        }
    }
    return sec;
}

/* what the load knows of A's version */
enum {
    T_UNASKED = 0, /* its table not read yet */
    T_NONE,        /* looked for: there is none */
    T_SILENT,      /* a table without frames.z */
    T_FULL,        /* with it */
    T_OTHER        /* with it, of another build: another function at the word's start */
};

static int check(const void *sec, size_t n, const Build *a, const Build *b, int table,
                 const uint8_t *holds, IcoXbVerdict *v)
{
    IcoXbNow now;
    IcoXbFiber f;
    IcoXbRegion rg;
    uint64_t other[3 * ROWS];
    size_t i;

    memset(&now, 0, sizeof now);
    now.tab = b->tab;
    image_of(b, &now.image);
    now.game_lo[1] = b->tab->env.game_lo[1];
    now.game_hi[1] = b->tab->env.game_hi[1];
    now.old_game_lo[1] = a->tab->env.game_lo[1];
    now.old_game_hi[1] = a->tab->env.game_hi[1];
    now.old_image_lo = a->lo;
    now.android = 1;
    now.no_table = table == T_NONE;
    if (table >= T_SILENT) {
        now.old_tab = a->tab;
        now.old_hash = a->rows;
        now.n_old_hash = a->n_row;
        now.old_holds = table >= T_FULL ? holds : NULL;
        if (table == T_OTHER) {
            /* the same addresses, other code at each */
            memcpy(other, a->rows, sizeof other);
            for (i = 0; i < a->n_row; i++) {
                other[3 * i + 1] ^= 1;
                other[3 * i + 2] ^= 1;
            }
            now.old_hash = other;
        }
    }
    memset(&f, 0, sizeof f);
    f.slot_base = (uint64_t)(uintptr_t)s_slot;
    f.ctrl = (const unsigned char *)s_slot;
    f.ctrl_bytes = CTRL * 8u;
    f.regs_off = REGS * 8u;
    f.stack = (const unsigned char *)(s_slot + CTRL);
    f.stack_off = CTRL * 8u;
    f.stack_bytes = STACK * 8u;
    now.fibers = &f;
    now.n_fibers = 1;
    memset(&rg, 0, sizeof rg);
    rg.name = "the arena";
    rg.p = (const unsigned char *)s_arena;
    rg.n = sizeof s_arena;
    rg.data = 1;
    now.regions = &rg;
    now.n_regions = 1;
    return ico_xb_check(sec, n, &now, v);
}

/* The restore's own scan of the live words with the verdict's translation:
   the check and the restore must agree, so no live word is left without
   one.  *to: what became of the word w */
static void restore(const IcoXbVerdict *v, const Build *a, uint64_t w, uint64_t *to,
                    const char *what)
{
    IcoStateXlate xl;
    IcoStateReloc rel;
    IcoStateMiss miss;
    uint64_t live[CTRL + STACK + 2];
    const size_t n_live = CTRL + STACK - LIVE_AT;
    char why[400];
    size_t i;

    memset(&xl, 0, sizeof xl);
    memset(&rel, 0, sizeof rel);
    memset(&miss, 0, sizeof miss);
    memcpy(live, s_slot, CTRL * 8u);
    memcpy(live + CTRL, s_slot + LIVE_AT, n_live * 8u);
    memcpy(live + CTRL + n_live, s_arena, sizeof s_arena);
    *to = 0;
    xl.span = v->span;
    xl.n_span = v->n_span;
    xl.point = v->point;
    xl.n_point = v->n_point;
    xl.fiber_point = (const IcoStateSpan *const *)v->fiber_point;
    xl.fiber_n_point = v->fiber_n_point;
    xl.n_fiber = v->n_fiber;
    xl.fiber = 1;
    xl.miss = &miss;
    rel.xlate = &xl;
    rel.range[ICO_RELOC_MODULE].lo = a->lo;
    rel.range[ICO_RELOC_MODULE].hi = a->lo + IMG;
    ico_state_miss_at(&miss, "the live words", (uint64_t)(uintptr_t)live, 0, 0);
    for (i = 0; i < CTRL + n_live + 2; i++) {
        const uint64_t was = live[i];

        (void)ico_state_reloc_scan(&rel, live + i, 8, NULL);
        if (was == w && w != 0) {
            *to = live[i];
        }
    }
    CHECK(!ico_state_miss_refuses(&miss, a->lo, why, sizeof why),
          "%s: the check says it loads, the restore refuses it: %s", what, why);
}

/* where the state holds the word 8 bytes into A's g_sel `held` */
enum { IN_LIVE = 1, IN_DEAD = 2, IN_ARENA = 4, AT_START = 8, BOTH_LIVE = 16 };

typedef struct Case {
    const char *what;
    Fn a[3], b[4];
    int na, nb, held, where;
    int table;
    int sits;  /* A's table says a paused thread can sit in g_sel */
    int count; /* the record holds the number of functions of each name */
    int kind;
    int asks;
    int to; /* B's g_sel the word goes to, -1 kept as it is */
} Case;

#define X 0x1800u
#define Y 0x1880u
#define Z 0x1900u

static const Case kCase[] = {
    /* one more g_sel in front: a leftover on a stack is kept, whatever
       became of the function; a thread's own word is not */
    {"moved, no thread sits there",
     {{1, X}, {2, X}},
     {{5, X}, {1, X}, {2, X}},
     2,
     3,
     1,
     IN_LIVE,
     T_FULL,
     0,
     0,
     ICO_XB_OK,
     0,
     -1},
    {"moved, a thread can sit there",
     {{1, X}, {2, X}},
     {{5, X}, {1, X}, {2, X}},
     2,
     3,
     1,
     IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"moved, the table is another build's",
     {{1, X}, {2, X}},
     {{5, X}, {1, X}, {2, X}},
     2,
     3,
     1,
     IN_LIVE,
     T_OTHER,
     0,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"moved, the table does not say",
     {{1, X}, {2, X}},
     {{5, X}, {1, X}, {2, X}},
     2,
     3,
     1,
     IN_LIVE,
     T_SILENT,
     0,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"moved, the table not read",
     {{1, X}, {2, X}},
     {{5, X}, {1, X}, {2, X}},
     2,
     3,
     1,
     IN_LIVE,
     T_UNASKED,
     0,
     0,
     ICO_XB_CODE,
     1,
     0},
    {"moved, no table",
     {{1, X}, {2, X}},
     {{5, X}, {1, X}, {2, X}},
     2,
     3,
     1,
     IN_LIVE,
     T_NONE,
     0,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"changed, no thread sits there",
     {{1, X}, {2, X}},
     {{1, X}, {3, X}},
     2,
     2,
     1,
     IN_LIVE,
     T_FULL,
     0,
     0,
     ICO_XB_OK,
     0,
     -1},
    {"gone, no thread sits there",
     {{1, X}, {2, X}},
     {{1, X}},
     2,
     1,
     1,
     IN_LIVE,
     T_FULL,
     0,
     0,
     ICO_XB_OK,
     0,
     -1},
    {"gone, a thread can sit there",
     {{1, X}, {2, X}},
     {{1, X}},
     2,
     1,
     1,
     IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"held once, changed, no thread sits there",
     {{1, X}},
     {{3, X}},
     1,
     1,
     0,
     IN_LIVE,
     T_FULL,
     0,
     0,
     ICO_XB_OK,
     0,
     -1},
    /* A's own function was edited and another file brings one of its shape
       that calls something else: only the hash finds it, and it is not A's */
    {"edited, its shape elsewhere",
     {{1, X}, {2, X}},
     {{7, X}, {2, X}, {1, Y}},
     2,
     3,
     0,
     IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"held once, edited, its shape elsewhere",
     {{1, X}},
     {{7, X}, {1, Y}},
     1,
     2,
     0,
     IN_LIVE,
     T_UNASKED,
     0,
     0,
     ICO_XB_CODE,
     1,
     0},
    {"held once, edited, its shape elsewhere, by the table",
     {{1, X}},
     {{7, X}, {1, Y}},
     1,
     2,
     0,
     IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_CODE,
     0,
     0},
    /* the number and the hash agree, and it is another file's function */
    {"one of the same shape in front",
     {{2, X}, {2, Y}},
     {{2, Z}, {2, X}, {2, Y}},
     2,
     3,
     0,
     IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"one of the same shape in front, a leftover",
     {{2, X}, {2, Y}},
     {{2, Z}, {2, X}, {2, Y}},
     2,
     3,
     0,
     IN_LIVE,
     T_FULL,
     0,
     0,
     ICO_XB_OK,
     0,
     -1},
    {"one of the same shape in front, its pointer",
     {{2, X}, {2, Y}},
     {{2, Z}, {2, X}, {2, Y}},
     2,
     3,
     0,
     AT_START,
     T_FULL,
     0,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"one of the same shape in front, the table not read",
     {{2, X}, {2, Y}},
     {{2, Z}, {2, X}, {2, Y}},
     2,
     3,
     0,
     AT_START,
     T_UNASKED,
     0,
     0,
     ICO_XB_CODE,
     1,
     0},
    {"one of the same shape in front, no table",
     {{2, X}, {2, Y}},
     {{2, Z}, {2, X}, {2, Y}},
     2,
     3,
     0,
     BOTH_LIVE,
     T_NONE,
     0,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"one of the same shape in front, the record's count",
     {{2, X}, {2, Y}},
     {{2, Z}, {2, X}, {2, Y}},
     2,
     3,
     0,
     AT_START,
     T_NONE,
     0,
     1,
     ICO_XB_CODE,
     0,
     0},
    {"held once, one of its shape in front",
     {{2, X}},
     {{2, Z}, {2, X}},
     1,
     2,
     0,
     AT_START,
     T_UNASKED,
     0,
     0,
     ICO_XB_CODE,
     0,
     0},
    /* as many of the name in both: the number holds */
    {"unchanged, by the table",
     {{2, X}, {2, Y}},
     {{2, X}, {2, Y}},
     2,
     2,
     1,
     IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_OK,
     0,
     1},
    {"unchanged, the table not read",
     {{2, X}, {2, Y}},
     {{2, X}, {2, Y}},
     2,
     2,
     1,
     IN_LIVE,
     T_UNASKED,
     1,
     0,
     ICO_XB_CODE,
     1,
     0},
    {"unchanged, by the record's count",
     {{2, X}, {2, Y}},
     {{2, X}, {2, Y}},
     2,
     2,
     1,
     IN_LIVE,
     T_UNASKED,
     1,
     1,
     ICO_XB_OK,
     0,
     1},
    {"unchanged, no table, the record names both",
     {{2, X}, {2, Y}},
     {{2, X}, {2, Y}},
     2,
     2,
     0,
     BOTH_LIVE,
     T_NONE,
     0,
     0,
     ICO_XB_OK,
     0,
     0},
    {"unchanged, no table, alone of its code here",
     {{1, X}, {2, Y}},
     {{1, X}, {3, Y}},
     2,
     2,
     0,
     IN_LIVE,
     T_NONE,
     0,
     0,
     ICO_XB_OK,
     0,
     0},
    /* plain data: a copy in dead stack decides nothing; one in live stack does */
    {"in the arena, a copy in dead stack",
     {{1, X}, {2, X}},
     {{1, X}, {3, X}},
     2,
     2,
     1,
     IN_ARENA | IN_DEAD,
     T_UNASKED,
     1,
     0,
     ICO_XB_OK,
     0,
     -1},
    {"in the arena and in live stack",
     {{1, X}, {2, X}},
     {{1, X}, {3, X}},
     2,
     2,
     1,
     IN_ARENA | IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_CODE,
     0,
     0},
    {"in live stack below a dead copy",
     {{1, X}, {2, X}},
     {{1, X}, {3, X}},
     2,
     2,
     1,
     IN_ARENA | IN_DEAD | IN_LIVE,
     T_FULL,
     1,
     0,
     ICO_XB_CODE,
     0,
     0},
};

static void test_cases(void)
{
    size_t i;

    for (i = 0; i < sizeof kCase / sizeof kCase[0]; i++) {
        const Case *c = &kCase[i];
        uint8_t holds[ROWS];
        IcoXbVerdict v;
        Build a, b;
        uint64_t w, to = 0;
        size_t n = 0;
        void *sec;
        int k = make(&a, 0x2000, c->a, c->na, 0);

        memset(&b, 0, sizeof b);
        if (k != 0 || make(&b, 0x2080, c->b, c->nb, 0) != 0) {
            drop(&a);
            drop(&b);
            continue;
        }
        w = a.lo + 0x2000 + STEP * (unsigned)c->held + ((c->where & AT_START) ? 0u : 8u);
        slot_clear();
        if (c->where & (IN_LIVE | BOTH_LIVE)) {
            s_slot[LIVE_AT + 1] = w;
        }
        if (c->where & BOTH_LIVE) {
            s_slot[LIVE_AT + 2] = a.lo + 0x2000 + STEP * (unsigned)(1 - c->held) + 8u;
        }
        if (c->where & IN_DEAD) {
            s_slot[CTRL] = w;
        }
        if (c->where & (IN_ARENA | AT_START)) {
            s_arena[1] = w;
        }
        memset(holds, c->sits, sizeof holds);
        sec = save(&a, !c->count, &n);
        if (sec != NULL) {
            k = check(sec, n, &a, &b, c->table, holds, &v);
            CHECK(k == c->kind, "%s: %d, not %d: %s", c->what, k, c->kind, v.why);
            CHECK(v.want_namesakes == c->asks, "%s: asks for A's functions: %d", c->what,
                  v.want_namesakes);
            if (k == ICO_XB_OK) {
                const uint64_t want =
                    c->to < 0 ? w : b.lo + 0x2080 + STEP * (unsigned)c->to + (w - a.lo) % STEP;

                restore(&v, &a, w, &to, c->what);
                CHECK(to == want, "%s: the word goes to 0x%llx, not 0x%llx", c->what,
                      (unsigned long long)to, (unsigned long long)want);
                CHECK(v.stale + v.not_held == (c->to < 0), "%s: kept %u and %u", c->what, v.stale,
                      v.not_held);
            } else {
                CHECK(strstr(v.why, "g_sel") != NULL, "%s: refused by name: %s", c->what, v.why);
            }
            ico_xb_verdict_free(&v);
        }
        free(sec);
        drop(&a);
        drop(&b);
    }
}

/* What a waiting function's ADRP may have made is no leftover: the start
   of a page that lies inside a changed function no thread sits in, held in
   live stack, refuses; in dead stack, or another word inside it, does not.
   And a page only such a function's ADRP makes is a leftover with it. */
static void test_pages(void)
{
    static const Fn f[1] = {{1, X}};
    const uint8_t holds[ROWS] = {0};
    IcoXbVerdict v;
    Build a, b;
    uint64_t to = 0;
    size_t n = 0;
    void *sec;
    int k, i;

    if (make(&a, 0x2000, f, 1, 1) != 0) {
        drop(&a);
        return;
    }
    if (make(&b, 0x2080, f, 1, 2) != 0) {
        drop(&a);
        drop(&b);
        return;
    }
    for (i = 0; i < 3; i++) {
        const uint64_t w = a.lo + (i == 2 ? 0x3010u : 0x3000u);

        slot_clear();
        s_slot[i == 1 ? CTRL + 2 : LIVE_AT + 2] = w;
        s_arena[1] = i == 1 ? w : 0;
        sec = save(&a, 1, &n);
        if (sec == NULL) {
            continue;
        }
        k = check(sec, n, &a, &b, T_FULL, holds, &v);
        CHECK(k == (i == 0 ? ICO_XB_CODE : ICO_XB_OK), "a page start inside g_long (%d): %d %s", i,
              k, v.why);
        if (k == ICO_XB_OK) {
            restore(&v, &a, w, &to, "a word inside g_long");
            CHECK(to == w, "kept as it is: 0x%llx", (unsigned long long)to);
        }
        ico_xb_verdict_free(&v);
        free(sec);
    }
    /* g_page's return address and the page its ADRP makes, both leftovers */
    slot_clear();
    s_slot[LIVE_AT + 1] = a.lo + 0x2808;
    s_slot[REGS] = a.lo + DATA;
    sec = save(&a, 1, &n);
    if (sec != NULL) {
        k = check(sec, n, &a, &b, T_FULL, holds, &v);
        CHECK(k == ICO_XB_OK && v.stale == 1, "g_page and its page: %d %s", k, v.why);
        if (k == ICO_XB_OK) {
            restore(&v, &a, a.lo + DATA, &to, "g_page's page");
            CHECK(to == a.lo + DATA, "its page kept as it is: 0x%llx", (unsigned long long)to);
        }
        ico_xb_verdict_free(&v);
    }
    free(sec);
    drop(&a);
    drop(&b);
}

/* A's table as tools/state_legacy_table.py writes it; sits: 0 or 1 for
   every function in its frames.z, -1 no frames.z, -2 one cut short */
static void table_of(LjDir *d, const Build *a, int sits)
{
    uint8_t gz[4096], hz[20 * ROWS], bits[(ROWS + 7) / 8];
    char man[400];
    size_t i, gn;

    memset(d, 0, sizeof *d);
    lj_put(d, "index.txt", "android-arm64 release v9.9.9-android v9.9.8-1-gtest\n", 52);
    snprintf(man, sizeof man,
             "commit v9.9.8-1-gtest\nplatform android-arm64\nkind release\nrecord 3\n"
             "hash_rules %d\nhash_verify_rules 2\nhashes %zu\nfile syms.gzip 1 x\n"
             "file hashes.z 1 x\nfile taken.z 1 x\n%s",
             ICO_CODE_HASH_RULES, a->n_row, sits != -1 ? "file frames.z 1 x\n" : "");
    lj_put(d, "v9.9.9-android/manifest.txt", man, strlen(man));
    gn = lj_gzip(a->nm, a->nm_n, gz);
    lj_put(d, "v9.9.9-android/syms.gzip", gz, gn);
    for (i = 0; i < a->n_row; i++) {
        const uint32_t off = (uint32_t)a->rows[3 * i];

        memcpy(hz + 20 * i, &off, 4);
        memcpy(hz + 20 * i + 4, &a->rows[3 * i + 1], 16);
    }
    lj_put_z(d, "v9.9.9-android/hashes.z", hz, 20 * a->n_row);
    lj_put_z(d, "v9.9.9-android/taken.z", "2400 g 1 f_after\n", 17);
    memset(bits, sits == 1 ? 0xFF : 0, sizeof bits);
    lj_put_z(d, "v9.9.9-android/frames.z", bits, sits == -2 ? 1 : (a->n_row + 7) / 8);
}

/* The package's check (state_legacy_judge.h) over such a table: every word
   inside a function whose code is here must resume, also from a thread's
   stack; g_sel's two moved by one more in front do only when the table says
   no thread sits there. */
static void test_judge(void)
{
    static const Fn fa[2] = {{1, X}, {2, X}}, fb[3] = {{5, X}, {1, X}, {2, X}};

    static const struct {
        int sits;
        unsigned long long refused;
        const char *line;
    } kWant[] = {{0, 0, " refused 0 stacks 9 refused 0 stale 2 gone 0\n"},
                 {1, 2, "stack refused g_sel#1 "},
                 {-1, 2, " gone 0 no-frames\n"}};

    Build a, b;
    size_t i;

    if (make(&a, 0x2000, fa, 2, 0) != 0) {
        drop(&a);
        return;
    }
    if (make(&b, 0x2080, fb, 3, 0) != 0) {
        drop(&a);
        drop(&b);
        return;
    }
    for (i = 0; i < 4; i++) {
        IcoLegacyJudge r;
        IcoStateImage im;
        LjDir d;
        char out[4096];
        size_t got;
        FILE *f = fopen("state_leftover_judge.txt", "w+b");
        int k;

        if (f == NULL) {
            break;
        }
        image_of(&b, &im);
        ico_xb_image(b.tab, &im);
        table_of(&d, &a, i < 3 ? kWant[i].sits : -2);
        k = ico_legacy_judge(lj_read, &d, "android-arm64", "v9.9.8-1-gtest", b.tab, &im, f, &r);
        rewind(f);
        got = fread(out, 1, sizeof out - 1, f);
        out[got] = '\0';
        fclose(f);
        (void)remove("state_leftover_judge.txt");
        if (i == 3) {
            CHECK(k == 1 && strstr(out, "frames.z does not hold a bit per code hash") != NULL,
                  "a frames.z cut short: the table refused: %d\n%s", k, out);
        } else {
            CHECK(k == 0 && r.inside_refused == 0 && r.stack_refused == kWant[i].refused &&
                      strstr(out, kWant[i].line) != NULL,
                  "frames.z %d: %d, %llu refused on a stack\n%s", kWant[i].sits, k, r.stack_refused,
                  out);
        }
        lj_free(&d);
    }
    drop(&a);
    drop(&b);
}

int main(void)
{
    test_cases();
    test_pages();
    test_judge();
    return ico_check_summary("state_leftover");
}
