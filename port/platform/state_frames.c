/*
 * port/platform/state_frames.c
 *
 * A paused fiber's frames from its saved bytes (state_frames.h): one
 * function's frame setup, stack pointer and branches, a register's
 * sources at a word, the words of a frame nothing reads, and the unwinding
 * from minicoro's saved registers to _mco_main.  tools/code_hash_a64.py's
 * FrFn, fr_sources and fr_slot_dead are the same in Python.
 */
#include "state_frames.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "code_hash.h"

#define CALL_KILL (0x7FFFFu | 1u << 30) /* a call: x0-x18 and x30 */
#define ARGS 0x1FFu                     /* x0-x8: what a branch out or a return hands on */
#define CALL_REGS 0x1FFFFFFFu           /* x0-x28: what a call hands on (its callee may read any) */
#define BIG ((int64_t)1 << 30)          /* no frame is this large */

const char *ico_frames_err_text(int err)
{
    switch (err) {
    case ICO_FR_OK:
        return "it can be followed";
    case ICO_FR_UNKNOWN:
        return "it holds a word the decoder does not know";
    case ICO_FR_PAC:
        return "it signs its return address";
    case ICO_FR_RECORD:
        return "its entry sets up no frame record with x29 at it";
    case ICO_FR_UNSAVED:
        return "it writes a register of x19-x28 that it does not save";
    case ICO_FR_EARLY:
        return "it writes a register of x19-x28 before it saves it";
    case ICO_FR_SP:
        return "it moves its stack pointer by a register or another way not followed";
    case ICO_FR_SHRINK:
        return "it sets up its frame away from its entry (shrink-wrapped)";
    case ICO_FR_SPJOIN:
        return "its stack pointer cannot be told on every path";
    case ICO_FR_SAVEOVER:
        return "a store covers its frame record or a save slot";
    case ICO_FR_FP:
        return "it sets x29 other than from sp in its entry, or writes it after that other than "
               "reloading it from its frame record";
    case ICO_FR_ALIGN:
        return "its frame is empty or not a multiple of 16 bytes";
    case ICO_FR_OUT:
        return "a branch leaves it with its frame set (a part of it placed elsewhere)";
    case ICO_FR_CALLPOP:
        return "it calls with its frame not set (popped)";
    case ICO_FR_SETUPST:
        return "a word of its setup stores a register that is not the save or record it sets up";
    case ICO_FR_UNREACHED:
        return "it holds code its branches do not reach (a C++ landing pad)";
    default:
        return "no memory";
    }
}

static int64_t sx(uint64_t v, int bits)
{
    const uint64_t m = 1ull << (bits - 1);

    return (int64_t)((v ^ m) - m);
}

static int pac_sign(uint32_t w)
{
    const unsigned h = (w >> 5) & 0x7Fu;

    return (w & 0xFFFFF01Fu) == 0xD503201Fu && h >= 0x18u && h <= 0x1Bu;
}

static int flow_word(uint32_t w)
{
    return (w & 0x7C000000u) == 0x14000000u || (w & 0xFF000000u) == 0x54000000u ||
           (w & 0xFF000000u) == 0xD4000000u || (w & 0x7E000000u) == 0x34000000u ||
           (w & 0x7E000000u) == 0x36000000u || (w & 0xFE000000u) == 0xD6000000u;
}

static int is_call(uint32_t w)
{
    return (w & 0xFC000000u) == 0x94000000u ||
           ((w & 0xFE000000u) == 0xD6000000u && ((w >> 21) & 7u) == 1u);
}

/* a load or store (tools/code_hash_a64.py fr_mem) */
enum { M_NONE = 0, M_IMM, M_REG, M_OTHER };

typedef struct Mem {
    int kind;
    int load, v, x, wb, stgp;
    unsigned rn, rt, rt2; /* rt2 32: none */
    int64_t off;          /* the first byte from the base before any write-back */
    uint32_t width, step;
} Mem;

static void mem_of(uint32_t w, Mem *m)
{
    const unsigned size = (w >> 30) & 3u, opc = (w >> 22) & 3u;

    memset(m, 0, sizeof *m);
    if ((w & 0x0A000000u) != 0x08000000u) {
        return;
    }
    m->rn = (w >> 5) & 31u;
    m->rt = w & 31u;
    m->rt2 = 32;
    m->v = (int)((w >> 26) & 1u);
    if ((w & 0x3A000000u) == 0x28000000u) { /* pairs */
        const unsigned ld = (w >> 22) & 1u, idx = (w >> 23) & 3u;
        uint32_t sc;

        m->stgp = !m->v && size == 1u && !ld;
        sc = m->v ? 4u << size : m->stgp ? 16u : (size & 2u) ? 8u : 4u;
        m->kind = M_IMM;
        m->load = (int)ld;
        m->rt2 = (w >> 10) & 31u;
        m->x = !m->v && size == 2u;
        m->off = idx == 1u ? 0 : sx((w >> 15) & 0x7Fu, 7) * (int64_t)sc;
        m->width = m->stgp ? 16u : 2u * sc;
        m->wb = idx == 1u || idx == 3u;
        m->step = sc;
        return;
    }
    m->width = (m->v && size == 0u && (opc & 2u) != 0) ? 16u : 1u << size;
    m->load = m->v ? (int)(opc & 1u) : opc != 0;
    m->x = !m->v && size == 3u && opc < 2u;
    if ((w & 0x3B000000u) == 0x39000000u) { /* unsigned offset */
        m->kind = M_IMM;
        m->off = (int64_t)((w >> 10) & 0xFFFu) * (int64_t)m->width;
        return;
    }
    if ((w & 0x3B200000u) == 0x38000000u) { /* the 9-bit forms */
        const unsigned idx = (w >> 10) & 3u;

        m->kind = M_IMM;
        m->off = idx == 1u ? 0 : sx((w >> 12) & 0x1FFu, 9);
        m->wb = idx == 1u || idx == 3u;
        return;
    }
    m->kind = (w & 0x3B200C00u) == 0x38200800u ? M_REG : M_OTHER;
}

/* CFA - sp after the word from st before it (fp < 0: x29 not set): 0 and
   *out, or ICO_FR_SP */
static int sp_step(uint32_t w, int64_t st, int64_t fp, int64_t *out)
{
    const unsigned rn = (w >> 5) & 31u, rd = w & 31u;
    Mem m;

    *out = st;
    if ((w & 0x1F800000u) == 0x11000000u) { /* ADD/SUB (immediate) */
        int64_t imm;

        if (rd != 31u || ((w >> 29) & 1u) != 0) {
            return 0;
        }
        if (((w >> 31) & 1u) == 0) {
            return ICO_FR_SP;
        }
        imm = (int64_t)((w >> 10) & 0xFFFu) << (((w >> 22) & 1u) ? 12 : 0);
        if (rn == 31u) {
            *out = ((w >> 30) & 1u) ? st + imm : st - imm;
            return 0;
        }
        if (rn == 29u && fp >= 0) {
            *out = ((w >> 30) & 1u) ? fp + imm : fp - imm;
            return 0;
        }
        return ICO_FR_SP;
    }
    if ((w & 0x1F200000u) == 0x0B200000u) { /* ADD/SUB (extended register) */
        return rd == 31u && ((w >> 29) & 1u) == 0 ? ICO_FR_SP : 0;
    }
    if ((w & 0x1F800000u) == 0x12000000u) { /* logical (immediate): Rd 31 is sp but for ANDS */
        return rd == 31u && ((w >> 29) & 3u) != 3u ? ICO_FR_SP : 0;
    }
    if ((w & 0x0A000000u) != 0x08000000u || rn != 31u) {
        return 0;
    }
    mem_of(w, &m);
    if (m.kind == M_IMM) {
        if (!m.wb) {
            return 0;
        }
        if ((w & 0x3A000000u) == 0x28000000u) {
            if (m.stgp) {
                return ICO_FR_SP;
            }
            *out = st - sx((w >> 15) & 0x7Fu, 7) * (int64_t)m.step;
            return 0;
        }
        *out = st - sx((w >> 12) & 0x1FFu, 9);
        return 0;
    }
    if (m.kind == M_REG) {
        return 0;
    }
    if (((w & 0x3B200400u) == 0x38200400u && (w & 0x800u) != 0) ||
        ((w & 0xBE000000u) == 0x0C000000u && (w & 0x00800000u) != 0) ||
        (w & 0x3B000000u) == 0x19000000u) {
        return ICO_FR_SP; /* LDRAA/LDRAB write-back, SIMD structures, RCpc, tags, copies */
    }
    return 0;
}

typedef struct Slot {
    unsigned reg;
    int d;
    int64_t off; /* CFA - slot */
} Slot;

/* the 64-bit registers a store through sp puts in the frame (at most 2) */
static int sp_stores(uint32_t w, int64_t st, Slot out[2])
{
    Mem m;
    int64_t base;

    mem_of(w, &m);
    if (m.kind != M_IMM || m.load || m.rn != 31u) {
        return 0;
    }
    base = st - m.off;
    if ((w & 0x3A000000u) == 0x28000000u) {
        if (m.x || (m.v && m.width == 16u)) {
            out[0].reg = m.rt;
            out[0].d = m.v;
            out[0].off = base;
            out[1].reg = m.rt2;
            out[1].d = m.v;
            out[1].off = base - 8;
            return 2;
        }
        return 0;
    }
    if (m.x || (m.v && m.width == 8u)) {
        out[0].reg = m.rt;
        out[0].d = m.v;
        out[0].off = base;
        return 1;
    }
    return 0;
}

/* the entry run's frame (tools/code_hash_a64.py fr_setup): 0, or ICO_FR_*
   and *at */
static int setup_of(const uint32_t *ws, size_t n, IcoFrameSetup *su, uint8_t *is_setup, size_t *at)
{
    int64_t st = 0, fp = -1, r29 = -1, r30 = -1;
    uint32_t written = 0;
    size_t j;

    memset(su, 0, sizeof *su);
    *at = 0;
    for (j = 0; j < n; j++) {
        const uint32_t w = ws[j], wr = ico_code_a64_writes(w);
        int64_t nst;
        int e, setup, k, ns;
        Slot sl[2];

        if (pac_sign(w)) {
            *at = j;
            return ICO_FR_PAC;
        }
        if (flow_word(w) || wr == ~0u) {
            break;
        }
        e = sp_step(w, st, fp, &nst);
        if (e != 0) {
            *at = j;
            return e;
        }
        if (nst < st || (((wr >> 29) & 1u) != 0 && (w & 0xFFC003FFu) != 0x910003FDu)) {
            break; /* sp moved up or x29 written: the epilogue of a function with no call before
                      it (a later x29 write is the pass after the flow's) */
        }
        setup = nst != st;
        ns = sp_stores(w, st, sl);
        for (k = 0; k < ns; k++) {
            const unsigned reg = sl[k].reg;

            if (sl[k].off <= 0) {
                continue; /* above the CFA: no slot of this frame */
            }
            if (sl[k].d) {
                if (reg >= 8u && reg <= 15u && ((su->dsaved >> (reg - 8u)) & 1u) == 0) {
                    su->dsaved |= 1u << (reg - 8u);
                    setup = 1;
                }
            } else if (reg >= 19u && reg <= 28u && su->save[reg - 19u] == 0) {
                if (((written >> (reg - 19u)) & 1u) != 0) {
                    *at = j;
                    return ICO_FR_EARLY;
                }
                su->save[reg - 19u] = (uint32_t)sl[k].off;
                setup = 1;
            } else if (reg == 29u && r29 < 0) {
                r29 = sl[k].off;
                setup = 1;
            } else if (reg == 30u && r30 < 0) {
                r30 = sl[k].off;
                setup = 1;
            }
        }
        if ((w & 0xFFC003FFu) == 0x910003FDu) { /* ADD x29, sp, #imm */
            fp = st - (int64_t)((w >> 10) & 0xFFFu);
            setup = 1;
        }
        written |= (wr >> 19) & 0x3FFu;
        if (setup) {
            su->end = (uint32_t)(j + 1);
            is_setup[j] = 1;
        }
        st = nst;
    }
    *at = su->end;
    if (r29 < 0 || r30 != r29 - 8 || fp != r29) {
        return ICO_FR_RECORD;
    }
    if (st <= 0 || st % 16 != 0 || st > BIG) {
        return ICO_FR_ALIGN;
    }
    su->size = (uint32_t)st;
    su->fp = (uint32_t)fp;
    su->rec = (uint32_t)r29;
    return 0;
}

/* the words after word j inside the function (st: CFA - sp at it) into
   out (at most 2): their count, -2 for a jump table (a BR with the frame
   set), or -1 for a branch by register that is neither that nor a tail call
   (the frame popped) */
static int succ_of(const uint32_t *ws, size_t n, size_t j, int64_t st, const IcoFrameSetup *su,
                   uint32_t *out)
{
    const uint32_t w = ws[j];
    const int nx = j + 1 < n;
    int64_t t;
    int c = 0;

    /* a branch out of the function is a tail call only with the frame
       popped (st 0); with it set it leads to code not seen here (-3) */
    if ((w & 0xFC000000u) == 0x14000000u) {
        t = (int64_t)j + sx(w & 0x3FFFFFFu, 26);
        if (t >= 0 && t < (int64_t)n) {
            out[c++] = (uint32_t)t;
        } else if (st != 0) {
            return -3;
        }
        return c;
    }
    if ((w & 0xFF000000u) == 0x54000000u || (w & 0x7E000000u) == 0x34000000u) {
        t = (int64_t)j + sx((w >> 5) & 0x7FFFFu, 19);
        if ((t < 0 || t >= (int64_t)n) && st != 0) {
            return -3;
        }
        if (nx && (w & 0xFF00001Fu) != 0x5400000Eu) {
            out[c++] = (uint32_t)(j + 1);
        }
        if (t >= 0 && t < (int64_t)n) {
            out[c++] = (uint32_t)t;
        }
        return c;
    }
    if ((w & 0x7E000000u) == 0x36000000u) {
        t = (int64_t)j + sx((w >> 5) & 0x3FFFu, 14);
        if ((t < 0 || t >= (int64_t)n) && st != 0) {
            return -3;
        }
        if (nx) {
            out[c++] = (uint32_t)(j + 1);
        }
        if (t >= 0 && t < (int64_t)n) {
            out[c++] = (uint32_t)t;
        }
        return c;
    }
    if ((w & 0xFE000000u) == 0xD6000000u) {
        const unsigned opc = (w >> 21) & 7u;

        if (opc == 1u) {
            if (nx) {
                out[c++] = (uint32_t)(j + 1);
            }
            return c;
        }
        if (opc != 0u) {
            return 0; /* RET, ERET */
        }
        if (st == 0) {
            return 0; /* a tail call: the frame popped */
        }
        return st == (int64_t)su->size ? -2 : -1; /* a jump table (ico_frames_fn_init) */
    }
    if (nx) {
        out[c++] = (uint32_t)(j + 1);
    }
    return c;
}

void ico_frames_fn_free(IcoFrameFn *f)
{
    free(f->state);
    free(f->is_setup);
    free(f->succ_at);
    free(f->succ);
    free(f->pred_at);
    free(f->pred);
    free(f->reads);
    memset(f, 0, sizeof *f);
}

/* the successor lists, grown as made */
typedef struct Csr {
    uint32_t *v;
    size_t n, cap;
} Csr;

static int csr_add(Csr *c, const uint32_t *v, size_t k)
{
    if (c->n + k > c->cap) {
        size_t cap = c->cap ? c->cap : 256;
        uint32_t *q;

        while (cap < c->n + k) {
            cap *= 2;
        }
        q = (uint32_t *)realloc(c->v, cap * sizeof *q);
        if (q == NULL) {
            return -1;
        }
        c->v = q;
        c->cap = cap;
    }
    if (k > 0) {
        memcpy(c->v + c->n, v, k * sizeof *v);
    }
    c->n += k;
    return 0;
}

int ico_frames_fn_init(IcoFrameFn *f, const uint32_t *ws, size_t words)
{
    size_t n = words, j, *work = NULL, nwork = 0, nxt;
    uint32_t *tmp = NULL, *start = NULL, *cnt = NULL;
    uint8_t *table = NULL; /* per word: a jump table's BR */
    int tables = 0;
    Csr sc = {NULL, 0, 0};
    int e;

    memset(f, 0, sizeof *f);
    while (n > 0 && (ws[n - 1] == 0 || ws[n - 1] == 0xD503201Fu)) {
        n--;
    }
    f->ws = ws;
    f->n = n;
    f->is_setup = (uint8_t *)calloc(n ? n : 1, 1);
    if (f->is_setup == NULL) {
        f->err = ICO_FR_NOMEM;
        return -1;
    }
    e = setup_of(ws, n, &f->su, f->is_setup, &f->at);
    if (e == ICO_FR_RECORD) {
        /* no frame at the entry: one set up further on is shrink-wrapping */
        for (j = f->at; j < n; j++) {
            int64_t s2;

            if (sp_step(ws[j], BIG, -1, &s2) == 0 && s2 > BIG) {
                e = ICO_FR_SHRINK;
                f->at = j;
                break;
            }
        }
    }
    if (e != 0) {
        f->err = e;
        return 0;
    }
    f->at = 0; /* the word of an error only (setup_of leaves its end there) */
    for (j = 0; j < n; j++) {
        const uint32_t wr = ico_code_a64_writes(ws[j]);
        unsigned r;

        if (wr == ~0u) {
            f->err = ICO_FR_UNKNOWN;
            f->at = j;
            return 0;
        }
        if (pac_sign(ws[j])) {
            f->err = ICO_FR_PAC;
            f->at = j;
            return 0;
        }
        for (r = 0; r < 10u; r++) {
            if (((wr >> (19u + r)) & 1u) != 0 && f->su.save[r] == 0) {
                f->err = ICO_FR_UNSAVED;
                f->at = j;
                return 0;
            }
        }
    }
    f->state = (int32_t *)malloc((n ? n : 1) * sizeof *f->state);
    work = (size_t *)malloc((n ? n : 1) * sizeof *work);
    tmp = (uint32_t *)malloc((n + 2) * sizeof *tmp);
    start = (uint32_t *)calloc(n + 1, sizeof *start);
    cnt = (uint32_t *)calloc(n + 1, sizeof *cnt);
    table = (uint8_t *)calloc(n + 1, 1);
    if (f->state == NULL || work == NULL || tmp == NULL || start == NULL || cnt == NULL ||
        table == NULL) {
        goto nomem;
    }
    nxt = f->su.end;
    for (j = 0; j < n; j++) {
        f->state[j] = -1;
    }
    /* the stack pointer over the function's branches; each word's
       successors kept as they are made (start[j], cnt[j] into sc).  A jump
       table (a BR with the frame set) leads to every word after the setup
       that runs with the frame set: the words the other paths do not reach
       are taken one at a time, in order, as such targets, each followed
       before the next (tools/code_hash_a64.py FrFn) */
    if (n > 0) {
        f->state[0] = 0;
        work[nwork++] = 0;
    }
    for (;;) {
        while (nwork > 0) {
            const size_t i = work[--nwork];
            const int64_t st = f->state[i];
            int64_t nst;
            int c, k;

            e = sp_step(ws[i], st, i >= f->su.end ? (int64_t)f->su.fp : -1, &nst);
            if (e == 0 && ((i >= f->su.end && nst > st) || nst < 0 || nst > BIG)) {
                e = nst > st && i >= f->su.end ? ICO_FR_SHRINK : ICO_FR_SPJOIN;
            }
            c = e == 0 ? succ_of(ws, n, i, nst, &f->su, tmp) : 0;
            if (e == 0 && c == -1) {
                e = ICO_FR_SPJOIN;
            } else if (e == 0 && c == -3) {
                e = ICO_FR_OUT;
            }
            if (e != 0) {
                f->err = e;
                f->at = i;
                goto done;
            }
            if (c == -2) {
                table[i] = 1;
                tables = 1;
                continue;
            }
            start[i] = (uint32_t)sc.n;
            cnt[i] = (uint32_t)c;
            if (csr_add(&sc, tmp, (size_t)c) != 0) {
                goto nomem;
            }
            for (k = 0; k < c; k++) {
                const uint32_t t = tmp[k];

                if (f->state[t] < 0) {
                    f->state[t] = (int32_t)nst;
                    work[nwork++] = t;
                } else if (f->state[t] != (int32_t)nst) {
                    f->err = ICO_FR_SPJOIN;
                    f->at = t;
                    goto done;
                }
            }
        }
        if (!tables) {
            break;
        }
        while (nxt < n && f->state[nxt] >= 0) {
            nxt++;
        }
        if (nxt == n) {
            break;
        }
        f->state[nxt] = (int32_t)f->su.size;
        work[nwork++] = nxt;
    }
    /* a jump table's successors: every word after the setup with the frame set */
    for (j = 0; j < n; j++) {
        size_t t;

        if (!table[j]) {
            continue;
        }
        start[j] = (uint32_t)sc.n;
        for (t = f->su.end; t < n; t++) {
            if (f->state[t] == (int32_t)f->su.size) {
                const uint32_t tt = (uint32_t)t;

                if (csr_add(&sc, &tt, 1) != 0) {
                    goto nomem;
                }
                cnt[j]++;
            }
        }
    }
    /* no store after the setup over the record or a save slot */
    for (j = 0; j < n; j++) {
        Mem m;
        int64_t c0;
        unsigned r;

        if (f->state[j] < 0 || f->is_setup[j]) {
            continue;
        }
        mem_of(ws[j], &m);
        /* x29 after the setup: only reloaded from the record's slot */
        if (((ico_code_a64_writes(ws[j]) >> 29) & 1u) != 0) {
            int ok = m.kind == M_IMM && m.load && !m.v && m.rn == 31u;

            if (ok) {
                c0 = (int64_t)f->state[j] - m.off;
                ok = (m.rt == 29u && c0 == (int64_t)f->su.rec) ||
                     (m.rt2 == 29u && c0 - 8 == (int64_t)f->su.rec);
            }
            if (!ok) {
                f->err = ICO_FR_FP;
                f->at = j;
                goto done;
            }
        }
        if (m.kind != M_IMM || m.load || (m.rn != 29u && m.rn != 31u)) {
            continue;
        }
        c0 = (m.rn == 31u ? (int64_t)f->state[j] : (int64_t)f->su.fp) - m.off;
#define OVER(o) (c0 - (int64_t)m.width < (int64_t)(o) && (int64_t)(o) - 8 < c0)
        if (OVER(f->su.rec) || OVER(f->su.rec - 8u)) {
            f->err = ICO_FR_SAVEOVER;
            f->at = j;
            goto done;
        }
        for (r = 0; r < 10u; r++) {
            if (f->su.save[r] != 0 && OVER(f->su.save[r])) {
                f->err = ICO_FR_SAVEOVER;
                f->at = j;
                goto done;
            }
        }
#undef OVER
    }
    /* successors and predecessors as two compact lists */
    f->succ_at = (uint32_t *)calloc(n + 1, sizeof *f->succ_at);
    f->pred_at = (uint32_t *)calloc(n + 2, sizeof *f->pred_at);
    f->succ = (uint32_t *)malloc((sc.n ? sc.n : 1) * sizeof *f->succ);
    f->pred = (uint32_t *)malloc((sc.n ? sc.n : 1) * sizeof *f->pred);
    if (f->succ_at == NULL || f->pred_at == NULL || f->succ == NULL || f->pred == NULL) {
        goto nomem;
    }
    {
        uint32_t at = 0, k;

        for (j = 0; j < n; j++) {
            f->succ_at[j] = at;
            for (k = 0; k < cnt[j]; k++) {
                f->succ[at++] = sc.v[start[j] + k];
                f->pred_at[sc.v[start[j] + k] + 2]++;
            }
        }
        f->succ_at[n] = at;
        for (j = 0; j < n; j++) {
            f->pred_at[j + 2] += f->pred_at[j + 1];
        }
        /* pred_at[t + 1] is now where t's predecessors start; fill them */
        for (j = 0; j < n; j++) {
            for (k = f->succ_at[j]; k < f->succ_at[j + 1]; k++) {
                f->pred[f->pred_at[f->succ[k] + 1]++] = (uint32_t)j;
            }
        }
        /* pred_at[t + 1] is t's end, pred_at[t] its start */
    }
    /* a call made with the frame not at its size: its callee's stack
       arguments would be another frame's words */
    for (j = 0; j < n; j++) {
        if (f->state[j] >= 0 && is_call(ws[j]) && f->state[j] != (int32_t)f->su.size) {
            f->err = ICO_FR_CALLPOP;
            f->at = j;
            goto done;
        }
    }
    /* a setup word stores only the save or record it sets up */
    for (j = 0; j < n; j++) {
        Mem m;
        Slot sl[2];
        int ns, q, ok;

        if (!f->is_setup[j]) {
            continue;
        }
        mem_of(ws[j], &m);
        if (m.kind != M_IMM || m.load) {
            continue;
        }
        ns = sp_stores(ws[j], f->state[j], sl);
        ok = ns > 0 && m.rn == 31u;
        for (q = 0; q < ns; q++) {
            const unsigned reg = sl[q].reg;

            if (sl[q].d) {
                ok = ok && reg >= 8u && reg <= 15u;
            } else if (reg >= 19u && reg <= 28u) {
                ok = ok && (int64_t)f->su.save[reg - 19u] == sl[q].off;
            } else if (reg == 29u) {
                ok = ok && sl[q].off == (int64_t)f->su.rec;
            } else if (reg == 30u) {
                ok = ok && sl[q].off == (int64_t)f->su.rec - 8;
            } else {
                ok = 0;
            }
        }
        if (!ok) {
            f->err = ICO_FR_SETUPST;
            f->at = j;
            goto done;
        }
    }
    /* no access through x29 reachable from its reload (x29 is then the
       caller's frame pointer) */
    {
        uint8_t *seen = (uint8_t *)calloc(n ? n : 1, 1);
        size_t *stk = (size_t *)malloc((f->succ_at[n] + 1) * sizeof *stk), ns2 = 0;
        uint32_t k2;

        if (seen == NULL || stk == NULL) {
            free(seen);
            free(stk);
            goto nomem;
        }
        for (j = 0; j < n; j++) {
            if (f->state[j] >= 0 && !f->is_setup[j] &&
                ((ico_code_a64_writes(ws[j]) >> 29) & 1u) != 0) {
                for (k2 = f->succ_at[j]; k2 < f->succ_at[j + 1]; k2++) {
                    stk[ns2++] = f->succ[k2];
                }
            }
        }
        while (ns2 > 0) {
            const size_t q = stk[--ns2];
            Mem m;

            if (seen[q]) {
                continue;
            }
            seen[q] = 1;
            mem_of(ws[q], &m);
            if (m.kind != M_NONE && ((ws[q] >> 5) & 31u) == 29u) {
                f->err = ICO_FR_FP;
                f->at = q;
                free(seen);
                free(stk);
                goto done;
            }
            for (k2 = f->succ_at[q]; k2 < f->succ_at[q + 1]; k2++) {
                if (!seen[f->succ[k2]]) {
                    stk[ns2++] = f->succ[k2];
                }
            }
        }
        free(seen);
        free(stk);
    }
    /* every word reached but padding (an unwinder enters a C++ landing pad
       without a branch: its code would not be seen); a jump table reaches
       every word already */
    if (!tables) {
        for (j = 0; j < n; j++) {
            if (f->state[j] < 0 && ws[j] != 0 && ws[j] != 0xD503201Fu) {
                f->err = ICO_FR_UNREACHED;
                f->at = j;
                goto done;
            }
        }
    }
done:
    free(work);
    free(tmp);
    free(start);
    free(cnt);
    free(table);
    free(sc.v);
    return 0;
nomem:
    free(work);
    free(tmp);
    free(start);
    free(cnt);
    free(table);
    free(sc.v);
    f->err = ICO_FR_NOMEM;
    return -1;
}

/* 1 when the word surely writes x<r> as a 32-bit value (fr_w32) */
static int w32_write(uint32_t w, unsigned r)
{
    Mem m;
    const unsigned size = (w >> 30) & 3u, opc = (w >> 22) & 3u;

    if ((w & 0x1C000000u) == 0x10000000u && (w & 0x1F000000u) != 0x10000000u) {
        return ((w >> 31) & 1u) == 0 && (w & 31u) == r;
    }
    if ((w & 0x0E000000u) == 0x0A000000u) {
        return ((w >> 31) & 1u) == 0 && (w & 31u) == r && ico_code_a64_writes(w) != 0;
    }
    mem_of(w, &m);
    if (m.kind != M_IMM || !m.load || m.v) {
        return 0;
    }
    if ((w & 0x3A000000u) == 0x28000000u) {
        return size == 0u && (m.rt == r || m.rt2 == r);
    }
    return m.rt == r && ((size < 3u && opc == 1u) || (size < 2u && opc == 3u));
}

static int src_cmp(const void *a, const void *b)
{
    const IcoRegSrc *x = (const IcoRegSrc *)a, *y = (const IcoRegSrc *)b;

    if (x->kind != y->kind) {
        return x->kind < y->kind ? -1 : 1;
    }
    if (x->at != y->at) {
        return x->at < y->at ? -1 : 1;
    }
    return x->x < y->x ? -1 : x->x > y->x;
}

/* a distinct source into the growing list */
static int src_add(IcoRegSrc **v, size_t *n, size_t *cap, int kind, uint32_t at, unsigned x)
{
    size_t i;

    for (i = 0; i < *n; i++) {
        if ((*v)[i].kind == kind && (*v)[i].at == at && (*v)[i].x == x) {
            return 0;
        }
    }
    if (*n == *cap) {
        const size_t c = *cap ? *cap * 2 : 16;
        IcoRegSrc *q = (IcoRegSrc *)realloc(*v, c * sizeof *q);

        if (q == NULL) {
            return -1;
        }
        *v = q;
        *cap = c;
    }
    (*v)[*n].kind = (uint8_t)kind;
    (*v)[*n].at = at;
    (*v)[*n].x = (uint8_t)x;
    (*n)++;
    return 0;
}

int ico_frames_reg_sources(const IcoFrameFn *f, size_t k, unsigned reg, IcoRegSrc *out, size_t cap,
                           unsigned *excluded)
{
    const size_t n = f->n;
    uint32_t *seen = NULL; /* per word, the registers looked for before it */
    uint8_t *excl = NULL;  /* per word, its write excluded */
    uint64_t *work = NULL; /* (word << 5 | register) */
    size_t nwork = 0, cwork = 0, nv = 0, cv = 0, i;
    IcoRegSrc *v = NULL;
    unsigned ex = 0;
    int rc = -1;

    if (excluded != NULL) {
        *excluded = 0;
    }
    if (f->err != 0 || f->pred_at == NULL || k >= n || reg > 30u) {
        return -1;
    }
    seen = (uint32_t *)calloc(n, sizeof *seen);
    excl = (uint8_t *)calloc(n, 1);
    cwork = 64;
    work = (uint64_t *)malloc(cwork * sizeof *work);
    if (seen == NULL || excl == NULL || work == NULL) {
        goto out;
    }
    work[nwork++] = (uint64_t)k << 5 | reg;
    while (nwork > 0) {
        const uint64_t it = work[--nwork];
        const size_t j = (size_t)(it >> 5);
        const unsigned r = (unsigned)(it & 31u);
        uint32_t p;

        if (((seen[j] >> r) & 1u) != 0) {
            continue;
        }
        seen[j] |= 1u << r;
        if (j == 0 && src_add(&v, &nv, &cv, r >= 19u && r <= 28u ? ICO_SRC_ENTRY : ICO_SRC_FOREIGN,
                              0, r >= 19u && r <= 28u ? r : ICO_SRC_ARG) != 0) {
            goto out;
        }
        for (p = f->pred_at[j]; p < f->pred_at[j + 1]; p++) {
            const uint32_t q = f->pred[p], w = f->ws[q];
            const unsigned rd = w & 31u;
            unsigned next = 32; /* a register to follow before word q */
            int kind = 0, x = 0;

            if (((ico_code_a64_writes(w) >> r) & 1u) == 0) {
                next = r;
            } else if ((w & 0x9F000000u) == 0x90000000u && rd == r) {
                kind = ICO_SRC_ADRP;
                x = (int)r;
            } else if ((w & 0xFFE0FFE0u) == 0xAA0003E0u && rd == r) {
                const unsigned m = (w >> 16) & 31u;

                if (m == 31u) {
                    /* xzr: 0, no page; passed over uncounted */
                } else if (m == 29u || m == 30u) {
                    kind = ICO_SRC_FOREIGN;
                    x = ICO_SRC_FRAME;
                } else {
                    next = m;
                }
            } else if ((w & 0xFF800000u) == 0x91000000u && rd == r) {
                const unsigned nn = (w >> 5) & 31u;

                if (((w >> 10) & 0x1FFFu) != 0) {
                    kind = ICO_SRC_FOREIGN;
                    x = ICO_SRC_ADD;
                } else if (nn == 29u || nn == 31u) {
                    kind = ICO_SRC_FOREIGN;
                    x = ICO_SRC_FRAME;
                } else {
                    next = nn;
                }
            } else if (w32_write(w, r)) {
                excl[q] = 1;
            } else {
                Mem m;

                mem_of(w, &m);
                kind = ICO_SRC_FOREIGN;
                x = is_call(w) || (w & 0xFE000000u) == 0xD6000000u ? ICO_SRC_CALL
                    : m.kind != M_NONE                             ? ICO_SRC_LOAD
                                                                   : ICO_SRC_OTHER;
            }
            if (kind != 0 && src_add(&v, &nv, &cv, kind, q, (unsigned)x) != 0) {
                goto out;
            }
            if (next < 32u) {
                if (nwork == cwork) {
                    uint64_t *qq = (uint64_t *)realloc(work, cwork * 2 * sizeof *qq);

                    if (qq == NULL) {
                        goto out;
                    }
                    work = qq;
                    cwork *= 2;
                }
                work[nwork++] = (uint64_t)q << 5 | next;
            }
        }
    }
    if (nv > 1) {
        qsort(v, nv, sizeof *v, src_cmp);
    }
    for (i = 0; i < nv && i < cap; i++) {
        out[i] = v[i];
    }
    for (i = 0; i < n; i++) {
        ex += excl[i];
    }
    if (excluded != NULL) {
        *excluded = ex;
    }
    rc = (int)nv;
out:
    free(seen);
    free(excl);
    free(work);
    free(v);
    return rc;
}

/* the general registers x0-x30 the word may read (fr_reads) */
static uint32_t reads_of(uint32_t w)
{
    const unsigned rt = w & 31u, rn = (w >> 5) & 31u, rt2 = (w >> 10) & 31u, rm = (w >> 16) & 31u;
#define B(r) ((r) == 31u ? 0u : 1u << (r))

    if ((w & 0x7C000000u) == 0x14000000u || (w & 0xFF000000u) == 0x54000000u ||
        (w & 0xFF000000u) == 0xD4000000u) {
        return 0;
    }
    if ((w & 0x7E000000u) == 0x34000000u || (w & 0x7E000000u) == 0x36000000u) {
        return B(rt);
    }
    if ((w & 0xFE000000u) == 0xD6000000u) {
        return B(rn) | B(rt);
    }
    if ((w & 0xFFC00000u) == 0xD5000000u) {
        return (w & 0x200000u) != 0 ? 0u : B(rt);
    }
    if ((w & 0x1C000000u) == 0x10000000u) {
        if ((w & 0x1F000000u) == 0x10000000u) {
            return 0;
        }
        if ((w & 0x1F800000u) == 0x12800000u) {
            return ((w >> 29) & 3u) == 3u ? B(rt) : 0u;
        }
        if ((w & 0x1F800000u) == 0x13000000u) {
            return B(rn) | (((w >> 29) & 3u) == 1u ? B(rt) : 0u);
        }
        if ((w & 0x1F800000u) == 0x13800000u) {
            return B(rn) | B(rm);
        }
        return B(rn);
    }
    if ((w & 0x0A000000u) == 0x08000000u) {
        Mem m;

        mem_of(w, &m);
        if (m.kind == M_IMM) {
            if (m.load || m.v) {
                return B(rn);
            }
            return B(rn) | B(rt) | (m.rt2 < 32u ? B(m.rt2) : 0u);
        }
        if (m.kind == M_REG) {
            return B(rn) | B(rm) | (((w >> 26) & 1u) == 0 && ((w >> 22) & 3u) == 0 ? B(rt) : 0u);
        }
        return B(rt) | B(rn) | B(rt2) | B(rm);
    }
    if ((w & 0x0E000000u) == 0x0A000000u) {
        return B(rn) | B(rm) | B(rt2);
    }
    if ((w & 0x0E000000u) == 0x0E000000u) {
        return B(rn);
    }
    return B(rt) | B(rn) | B(rt2) | B(rm);
#undef B
}

static int reads_sp(uint32_t w)
{
    if (((w >> 5) & 31u) != 31u) {
        return 0;
    }
    return (w & 0x1F000000u) == 0x11000000u || (w & 0x1F200000u) == 0x0B200000u ||
           (w & 0x0A000000u) == 0x08000000u;
}

/* a word that only sets the flags (fr_compare) */
static int compare_only(uint32_t w)
{
    if ((w & 0x1FE00000u) == 0x1A400000u) {
        return 1;
    }
    if ((w & 31u) != 31u || ((w >> 29) & 1u) == 0) {
        return 0;
    }
    return (w & 0x1F000000u) == 0x11000000u || (w & 0x1F000000u) == 0x0B000000u ||
           ((w & 0x1F000000u) == 0x0A000000u && ((w >> 29) & 3u) == 3u) ||
           ((w & 0x1F800000u) == 0x12000000u && ((w >> 29) & 3u) == 3u);
}

static int read_add(IcoFrameFn *f, size_t *cap, int64_t c0, uint32_t width)
{
    size_t i;

    for (i = 0; i < f->n_reads; i++) {
        if (f->reads[2 * i] == (int32_t)c0 && f->reads[2 * i + 1] == (int32_t)width) {
            return 0;
        }
    }
    if (f->n_reads == *cap) {
        const size_t c = *cap ? *cap * 2 : 16;
        int32_t *q = (int32_t *)realloc(f->reads, c * 2 * sizeof *q);

        if (q == NULL) {
            return -1;
        }
        f->reads = q;
        *cap = c;
    }
    f->reads[2 * f->n_reads] = (int32_t)c0;
    f->reads[2 * f->n_reads + 1] = (int32_t)width;
    f->n_reads++;
    return 0;
}

/* fr_frame_reads: f->escapes, f->every, f->reads.  0, or -1 (no memory) */
static int frame_reads(IcoFrameFn *f)
{
    const size_t n = f->n;
    uint32_t *into = NULL;
    uint8_t *seen = NULL, *queued = NULL;
    size_t *work = NULL, nwork = 0, cap = 0;
    int rc = -1;

    f->reads_made = 1;
    f->escapes = f->every = 0;
    f->n_reads = 0;
    if (n == 0) {
        return 0;
    }
    into = (uint32_t *)calloc(n, sizeof *into);
    seen = (uint8_t *)calloc(n, 1);
    queued = (uint8_t *)calloc(n, 1);
    work = (size_t *)malloc(n * sizeof *work);
    if (into == NULL || seen == NULL || queued == NULL || work == NULL) {
        goto out;
    }
    seen[0] = 1;
    queued[0] = 1;
    work[nwork++] = 0;
    while (nwork > 0) {
        const size_t j = work[--nwork];
        const uint32_t w = f->ws[j], t = into[j], fa = t | 1u << 29;
        uint32_t nw = 0, o, k;
        Mem m;

        queued[j] = 0;
        mem_of(w, &m);
        if (f->is_setup[j]) {
            /* the setup's own saves, sp moves and x29 */
        } else if (m.kind == M_IMM) {
            const uint32_t stored =
                m.load || m.v ? 0u
                              : (m.rt < 31u ? 1u << m.rt : 0u) | (m.rt2 < 31u ? 1u << m.rt2 : 0u);

            if ((stored & fa) != 0 || (m.rn == 29u && m.wb)) {
                f->escapes = 1;
                break;
            }
            if (m.rn == 29u || m.rn == 31u) {
                if (m.load) {
                    if (m.rn == 29u && j < f->su.end) {
                        f->every = 1;
                    } else {
                        const int64_t c0 =
                            (m.rn == 31u ? (int64_t)f->state[j] : (int64_t)f->su.fp) - m.off;
                        const int64_t ww = m.step != 0 ? (int64_t)m.step : (int64_t)m.width;
                        const int64_t rec = (int64_t)f->su.rec;
                        const unsigned r2[2] = {m.rt, m.rt2};
                        unsigned q2;

                        if (read_add(f, &cap, c0, m.width) != 0) {
                            goto out;
                        }
                        /* the frame record's x29 is the caller's frame pointer: a
                           register loaded from it holds a frame address (x29
                           itself: the epilogue, judged by the x29 rules) */
                        for (q2 = 0; q2 < 2u && r2[q2] < 32u; q2++) {
                            const int64_t c = c0 - (int64_t)q2 * ww;

                            if (c - ww < rec && rec - 8 < c &&
                                (m.v || (r2[q2] != 29u && r2[q2] != 31u))) {
                                if (m.v) {
                                    f->escapes = 1;
                                    break;
                                }
                                nw |= 1u << r2[q2];
                            }
                        }
                        if (f->escapes) {
                            break;
                        }
                    }
                }
            } else if (((fa >> m.rn) & 1u) != 0) {
                f->escapes = 1;
                break;
            }
        } else if (m.kind != M_NONE) {
            if ((reads_of(w) & fa & ~(1u << m.rn)) != 0 ||
                (m.rn != 29u && ((fa >> m.rn) & 1u) != 0)) {
                f->escapes = 1;
                break;
            }
            if (m.rn == 29u || m.rn == 31u) {
                f->every = 1;
            }
        } else if ((reads_of(w) & fa) != 0 || reads_sp(w)) {
            const unsigned rd = w & 31u, rn = (w >> 5) & 31u;

            if (compare_only(w)) {
                /* flags alone */
            } else if (((w & 0xFF000000u) == 0x91000000u || (w & 0xFF000000u) == 0xD1000000u) &&
                       ((w >> 23) & 1u) == 0 && rd != 29u && rd != 31u &&
                       (rn == 31u || ((fa >> rn) & 1u) != 0)) {
                nw = 1u << rd; /* ADD/SUB Xd, <a frame address>, #imm */
            } else if ((w & 0xFFE0FFE0u) == 0xAA0003E0u && rd != 29u && rd != 31u) {
                nw = 1u << rd; /* MOV Xd, <a frame address> */
            } else if ((w & 0x1F800000u) == 0x11000000u && rd == 31u && (rn == 29u || rn == 31u) &&
                       ((w >> 29) & 1u) == 0) {
                /* sp from sp or x29: the epilogue */
            } else {
                f->escapes = 1;
                break;
            }
        }
        if (flow_word(w) && (t & (is_call(w) ? CALL_REGS : ARGS)) != 0) {
            f->escapes = 1;
            break;
        }
        o = (t & ~ico_code_a64_must_writes(w)) | nw;
        if (is_call(w)) {
            o &= ~CALL_KILL;
        }
        for (k = f->succ_at[j]; k < f->succ_at[j + 1]; k++) {
            const uint32_t q = f->succ[k];

            if (!seen[q] || (o & ~into[q]) != 0) {
                seen[q] = 1;
                into[q] |= o;
                if (!queued[q]) {
                    queued[q] = 1;
                    work[nwork++] = q;
                }
            }
        }
    }
    rc = 0;
out:
    free(into);
    free(seen);
    free(queued);
    free(work);
    if (rc != 0) {
        f->reads_made = 0;
    }
    return rc;
}

int ico_frames_slot_dead(IcoFrameFn *f, uint32_t off)
{
    size_t i;

    if (f->err != 0 || f->succ_at == NULL) {
        return 0;
    }
    if (!f->reads_made && frame_reads(f) != 0) {
        return -1;
    }
    if (f->escapes || f->every) {
        return 0;
    }
    for (i = 0; i < f->n_reads; i++) {
        const int64_t c = f->reads[2 * i], wd = f->reads[2 * i + 1];

        if (c - wd < (int64_t)off && (int64_t)off - 8 < c) {
            return 0;
        }
    }
    return 1;
}

/* what a word that the form takes does to the record's two registers: bit 0
   x29, bit 1 x30 reloaded from the frame record (fr_restores) */
static unsigned restores(const IcoFrameFn *f, size_t j, unsigned b)
{
    const uint32_t w = f->ws[j];
    Mem m;

    mem_of(w, &m);
    if (m.kind == M_IMM) {
        const int64_t c0 = (m.rn == 31u ? (int64_t)f->state[j] : (int64_t)f->su.fp) - m.off;
        const int64_t ww = m.step != 0 ? (int64_t)m.step : (int64_t)m.width;
        const int64_t rec = (int64_t)f->su.rec;
        const unsigned r2[2] = {m.rt, m.rt2};
        unsigned q;

        if (!m.load || m.v) {
            return b;
        }
        for (q = 0; q < 2u && r2[q] < 32u; q++) {
            const int64_t c = c0 - (int64_t)q * ww;

            if (r2[q] == 29u) {
                b = ww == 8 && c == rec ? b | 1u : b & ~1u;
            } else if (r2[q] == 30u) {
                b = ww == 8 && c == rec - 8 ? b | 2u : b & ~2u;
            }
        }
        return b;
    }
    return ((ico_code_a64_writes(w) >> 30) & 1u) != 0 ? b & ~2u : b;
}

int ico_frames_quiet_after(IcoFrameFn *f, size_t k, size_t *at)
{
    const size_t n = f->n;
    uint8_t *seen; /* per word, the restore states (bit 1 << b) it was reached in */
    size_t *stk, ns = 0;
    int rc = 1;

    *at = 0;
    if (f->err != 0 || f->succ_at == NULL || k >= n) {
        *at = k;
        return 0;
    }
    if (!f->reads_made && frame_reads(f) != 0) {
        return -1;
    }
    if (f->escapes || f->every) {
        *at = k;
        return 0;
    }
    seen = (uint8_t *)calloc(n, 1);
    stk = (size_t *)malloc((4u * f->succ_at[n] + 2) * sizeof *stk);
    if (seen == NULL || stk == NULL) {
        free(seen);
        free(stk);
        return -1;
    }
    if (k + 1 < n) {
        stk[ns++] = (k + 1) << 2;
    }
    while (ns > 0 && rc == 1) {
        const size_t j = stk[ns - 1] >> 2;
        const unsigned b = (unsigned)(stk[ns - 1] & 3u);
        const uint32_t w = f->ws[j];
        int ok = 0, br = 0;
        int64_t t = 0;
        uint32_t q;
        unsigned nb = b;

        ns--;
        if ((seen[j] >> b) & 1u) {
            continue;
        }
        seen[j] |= (uint8_t)(1u << b);
        if (f->state[j] < 0) {
            ok = 0;
        } else if ((w & 0xFFFFF01Fu) == 0xD503201Fu) {
            const unsigned h = (w >> 5) & 0x7Fu;

            ok = h == 0u || h == 0x20u || h == 0x22u || h == 0x24u || h == 0x26u; /* NOP, BTI */
        } else if ((w & 0xFC000000u) == 0x14000000u) {
            t = (int64_t)j + sx(w & 0x3FFFFFFu, 26);
            br = 1;
        } else if ((w & 0xFF000000u) == 0x54000000u || (w & 0x7E000000u) == 0x34000000u) {
            t = (int64_t)j + sx((w >> 5) & 0x7FFFFu, 19);
            br = 1;
        } else if ((w & 0x7E000000u) == 0x36000000u) {
            t = (int64_t)j + sx((w >> 5) & 0x3FFFu, 14);
            br = 1;
        } else if ((w & 0xFFFFFC1Fu) == 0xD65F0000u) {
            /* RET: with sp back at the CFA, and x29 and x30 the record's
               (reloaded on this path), so the caller resumes as it paused */
            ok = ((w >> 5) & 31u) == 30u && f->state[j] == 0 && b == 3u;
        } else if ((w & 0x0A000000u) == 0x08000000u) {
            Mem m;
            const unsigned rn = (w >> 5) & 31u;

            mem_of(w, &m);
            if (m.kind == M_IMM && (rn == 29u || rn == 31u)) {
                const int64_t c0 = (rn == 31u ? (int64_t)f->state[j] : (int64_t)f->su.fp) - m.off;
                int64_t nst;
                const int e = sp_step(w, f->state[j], (int64_t)f->su.fp, &nst);

                ok = e == 0 && nst <= f->state[j] && c0 - (int64_t)m.width >= 0 &&
                     c0 <= f->state[j] && !(rn == 29u && m.wb);
                nb = restores(f, j, b);
            }
        } else if ((w & 0x1C000000u) == 0x10000000u || (w & 0x0E000000u) == 0x0A000000u ||
                   (w & 0x0E000000u) == 0x0E000000u) {
            int64_t nst;
            const int e = sp_step(w, f->state[j], (int64_t)f->su.fp, &nst);
            const uint32_t wr = ico_code_a64_writes(w);

            if (e != 0 || wr == ~0u) {
                ok = 0;
            } else if (nst != f->state[j]) {
                ok = nst < f->state[j] && (w & 0x1F800000u) == 0x11000000u &&
                     (((w >> 5) & 31u) == 29u || ((w >> 5) & 31u) == 31u);
            } else {
                ok = ((wr >> 29) & 1u) == 0 && !reads_sp(w) && ((reads_of(w) >> 29) & 1u) == 0;
            }
            nb = restores(f, j, b);
        }
        if (br) {
            ok = !is_call(w) && t >= 0 && t < (int64_t)n;
        }
        if (!ok) {
            *at = j;
            rc = 0;
            break;
        }
        for (q = f->succ_at[j]; q < f->succ_at[j + 1]; q++) {
            if (!((seen[f->succ[q]] >> nb) & 1u)) {
                stk[ns++] = (size_t)f->succ[q] << 2 | nb;
            }
        }
    }
    free(seen);
    free(stk);
    return rc;
}

int ico_frames_reads_above(IcoFrameFn *f, uint32_t at)
{
    size_t i;

    if (f->err != 0 || f->succ_at == NULL) {
        return 1;
    }
    if (!f->reads_made && frame_reads(f) != 0) {
        return -1;
    }
    if (f->escapes || f->every) {
        return 1;
    }
    for (i = 0; i < f->n_reads; i++) {
        const int64_t c = f->reads[2 * i], wd = f->reads[2 * i + 1];

        if (-c < (int64_t)at + 8 && (int64_t)at < -c + wd) {
            return 1;
        }
    }
    return 0;
}

int ico_frames_slot_stored(const IcoFrameFn *f, uint32_t off)
{
    size_t j;

    if (f->err != 0 || f->state == NULL) {
        return 0;
    }
    for (j = 0; j < f->n; j++) {
        Mem m;
        int64_t c0;

        if (f->state[j] < 0 || f->is_setup[j]) {
            continue;
        }
        mem_of(f->ws[j], &m);
        if (m.kind == M_NONE) {
            continue;
        }
        if (m.kind != M_IMM) {
            if (((f->ws[j] >> 5) & 31u) == 29u || ((f->ws[j] >> 5) & 31u) == 31u) {
                return 1;
            }
            continue;
        }
        if (m.load || (m.rn != 29u && m.rn != 31u)) {
            continue;
        }
        c0 = (m.rn == 31u ? (int64_t)f->state[j] : (int64_t)f->su.fp) - m.off;
        if (c0 - (int64_t)m.width < (int64_t)off && (int64_t)off - 8 < c0) {
            return 1;
        }
    }
    return 0;
}

int ico_frames_tail_calls(const IcoFrameFn *f, IcoFrameTail *out, size_t cap)
{
    size_t j, c = 0;

    if (f->err != 0 || f->state == NULL) {
        return -1;
    }
    for (j = 0; j < f->n; j++) {
        const uint32_t w = f->ws[j];
        int64_t d;
        int kind = 0;

        if (f->state[j] != 0) {
            continue;
        }
        if ((w & 0xFC000000u) == 0x14000000u) {
            d = sx(w & 0x3FFFFFFu, 26);
            kind = 1;
        } else if ((w & 0xFF000000u) == 0x54000000u || (w & 0x7E000000u) == 0x34000000u) {
            d = sx((w >> 5) & 0x7FFFFu, 19);
            kind = 1;
        } else if ((w & 0x7E000000u) == 0x36000000u) {
            d = sx((w >> 5) & 0x3FFFu, 14);
            kind = 1;
        } else if ((w & 0xFE000000u) == 0xD6000000u && ((w >> 21) & 7u) == 0u) {
            d = 0;
            kind = 2;
        } else {
            continue;
        }
        if (kind == 1 && (int64_t)j + d >= 0 && (int64_t)j + d < (int64_t)f->n) {
            continue; /* inside the function */
        }
        if (c < cap) {
            out[c].at = (uint32_t)j;
            out[c].kind = (uint8_t)kind;
            out[c].disp = (int32_t)d;
        }
        c++;
    }
    return (int)c;
}

/* --- unwinding ---------------------------------------------------------------- */

static int read64(const IcoFrameStack *st, uint64_t at, uint64_t *v)
{
    if (at < st->lo || at > st->hi || st->hi - at < 8 || (at & 7u) != 0) {
        return -1;
    }
    memcpy(v, st->stack + (size_t)(at - st->lo), 8);
    return 0;
}

int ico_frames_unwind(const IcoFrameStack *st, IcoFrameLookup look, void *user, IcoFrame *out,
                      size_t cap, size_t *n, char *why, size_t why_n)
{
    uint64_t ra = st->regs[ICO_FRC_LR], sp = st->regs[ICO_FRC_SP], fp = st->regs[ICO_FRC_X29];
    size_t i;

    *n = 0;
    if (why_n > 0) {
        why[0] = '\0';
    }
    if (st->regs[ICO_FRC_X30] != ra) {
        snprintf(why, why_n, "its saved x30 and return address differ");
        return -1;
    }
    for (i = 0; i < cap && i < ICO_FRAMES_MAX; i++) {
        IcoFrame *fr = &out[i];
        IcoFrameFn *fn = NULL;
        uint64_t start = 0, off, cfa, rec, s29, s30;
        const char *name = "?";
        size_t k;
        uint32_t w;

        if ((sp & 15u) != 0 || sp < st->lo || sp > st->hi) {
            snprintf(why, why_n, "frame %zu's stack pointer 0x%llx is outside its saved stack", i,
                     (unsigned long long)sp);
            return -1;
        }
        if (!look(user, ra, &fn, &start, &name) || fn == NULL) {
            snprintf(why, why_n,
                     "frame %zu's return address 0x%llx lies in no function the save names that "
                     "is alike here",
                     i, (unsigned long long)ra);
            return -1;
        }
        if (fn->err != 0) {
            snprintf(why, why_n, "frame %zu (%s) cannot be followed: %s (+0x%zx)", i, name,
                     ico_frames_err_text(fn->err), 4 * fn->at);
            return -1;
        }
        off = ra - start;
        k = (size_t)(off / 4u);
        if (ra < start || off < 4 || (off & 3u) != 0 || k > fn->n) {
            snprintf(why, why_n, "frame %zu's return address %s+0x%llx follows no call", i, name,
                     (unsigned long long)off);
            return -1;
        }
        k--;
        w = fn->ws[k];
        if ((w & 0xFC000000u) != 0x94000000u && (w & 0xFFFFFC1Fu) != 0xD63F0000u) {
            snprintf(why, why_n, "frame %zu's return address %s+0x%llx follows no BL or BLR", i,
                     name, (unsigned long long)off);
            return -1;
        }
        if (fn->state[k] != (int32_t)fn->su.size) {
            snprintf(why, why_n,
                     "frame %zu (%s) is not at its frame's stack pointer at its call +0x%zx", i,
                     name, 4 * k);
            return -1;
        }
        cfa = sp + fn->su.size;
        if (cfa < sp || cfa > st->hi || fp != cfa - fn->su.fp) {
            snprintf(why, why_n,
                     "frame %zu (%s)'s frame pointer 0x%llx is not its frame's (0x%llx)", i, name,
                     (unsigned long long)fp, (unsigned long long)(cfa - fn->su.fp));
            return -1;
        }
        rec = cfa - fn->su.rec;
        if (rec < sp || read64(st, rec, &s29) != 0 || read64(st, rec + 8, &s30) != 0) {
            snprintf(why, why_n, "frame %zu (%s)'s record lies outside its saved stack", i, name);
            return -1;
        }
        fr->fn = fn;
        fr->start = start;
        fr->name = name;
        fr->ra = ra;
        fr->sp = sp;
        fr->cfa = cfa;
        fr->call = k;
        *n = i + 1;
        if (s30 == ICO_FRAMES_DUMMY_RA) {
            if (cfa == st->hi && s29 == 0) {
                return 0;
            }
            snprintf(why, why_n,
                     "frame %zu (%s) returns to minicoro's start away from the stack's top", i,
                     name);
            return -1;
        }
        ra = s30;
        sp = cfa;
        fp = s29;
    }
    snprintf(why, why_n, "it holds more than %d frames", ICO_FRAMES_MAX);
    return -1;
}
