/*
 * port/platform/state_held.c
 *
 * Where a save state holds a code word, from its saved bytes
 * (state_held.h).
 */
#include "state_held.h"

#include <stdio.h>
#include <string.h>

#include "state_frames.h"
#include "state_reloc.h"

/* the first byte offset of b[0..n) at or past `from` whose 8 bytes make a
   word in [lo, hi) */
static int find_in(const unsigned char *b, size_t from, size_t n, uint64_t lo, uint64_t hi,
                   size_t *at, uint64_t *word)
{
    const uint64_t span = hi - lo;
    size_t i;

    if (b == NULL || n < 8 || hi <= lo) {
        return 0;
    }
    for (i = from; i + 8 <= n; i++) {
        uint64_t w;

        memcpy(&w, b + i, 8);
        if (w - lo < span) {
            *at = i;
            *word = w;
            return 1;
        }
    }
    return 0;
}

/* the saved stack pointer of a fiber (0: its registers are not there) */
static uint64_t fiber_sp(const IcoXbFiber *f)
{
    uint64_t sp = 0;

    if (f->ctrl != NULL && (uint64_t)f->regs_off + ICO_FRAMES_CTX_WORDS * 8u <= f->ctrl_bytes) {
        memcpy(&sp, f->ctrl + f->regs_off + 8u * ICO_FRC_SP, 8);
    }
    return sp;
}

/* the bytes of a fiber's saved stack below its live part */
static size_t dead_bytes(const IcoXbFiber *f)
{
    return ico_state_stack_dead_bytes(f->slot_base + f->stack_off, f->stack_bytes, fiber_sp(f));
}

static void stack_place(const IcoXbFiber *f, size_t off, uint64_t w, IcoXbHeld *out)
{
    const uint64_t base = f->slot_base + f->stack_off;
    const uint64_t sp = fiber_sp(f);

    out->place = off < dead_bytes(f) ? ICO_HELD_DEAD : ICO_HELD_STACK;
    out->fiber = f->slot;
    out->off = off;
    out->sp_off = (int64_t)(base + off - sp);
    out->word = w;
}

int ico_xb_held_in(const IcoXbRegion *rg, size_t nr, const IcoXbFiber *f, size_t nf, uint64_t lo,
                   uint64_t hi, IcoXbHeld *out)
{
    size_t i, at;
    uint64_t w;

    memset(out, 0, sizeof *out);
    for (i = 0; i < nr; i++) {
        if (find_in(rg[i].p, 0, rg[i].n, lo, hi, &at, &w)) {
            out->place = ICO_HELD_REGION;
            out->region = rg[i].name;
            out->off = at;
            out->word = w;
            return 1;
        }
    }
    for (i = 0; i < nf; i++) {
        if (find_in(f[i].ctrl, 0, f[i].ctrl_bytes, lo, hi, &at, &w)) {
            const int reg = at >= f[i].regs_off &&
                            at + 8 <= f[i].regs_off + ICO_FRAMES_CTX_WORDS * 8u &&
                            (at - f[i].regs_off) % 8u == 0;

            out->place = reg ? ICO_HELD_REG : ICO_HELD_CTRL;
            out->fiber = f[i].slot;
            out->off = reg ? (at - f[i].regs_off) / 8u : at;
            out->word = w;
            return 1;
        }
        if (find_in(f[i].stack, dead_bytes(&f[i]), f[i].stack_bytes, lo, hi, &at, &w)) {
            stack_place(&f[i], at, w, out);
            return 1;
        }
    }
    return 0;
}

size_t ico_xb_held_fibers(const IcoXbFiber *f, size_t nf, uint64_t w, IcoXbHeld *frames,
                          IcoXbHeld *outside)
{
    size_t i, off, k = 0;

    memset(frames, 0, sizeof *frames);
    memset(outside, 0, sizeof *outside);
    for (i = 0; i < nf; i++) {
        const IcoXbFiber *x = &f[i];

        for (off = 0; x->ctrl != NULL && off + 8 <= x->ctrl_bytes; off += 8) {
            uint64_t v;

            memcpy(&v, x->ctrl + off, 8);
            if (v != w || (off >= x->skip_off && off < (uint64_t)x->skip_off + x->skip_n)) {
                continue;
            }
            if (off >= x->regs_off && off < (uint64_t)x->regs_off + ICO_FRAMES_CTX_WORDS * 8u) {
                if (k++ == 0) {
                    frames->place = ICO_HELD_REG;
                    frames->fiber = x->slot;
                    frames->off = (off - x->regs_off) / 8u;
                    frames->word = w;
                }
            } else if (outside->place == ICO_HELD_NONE) {
                outside->place = ICO_HELD_CTRL;
                outside->fiber = x->slot;
                outside->off = off;
                outside->word = w;
            }
        }
        for (off = 0; x->stack != NULL && off + 8 <= x->stack_bytes; off += 8) {
            uint64_t v;
            IcoXbHeld h;

            memcpy(&v, x->stack + off, 8);
            if (v != w) {
                continue;
            }
            stack_place(x, off, w, &h);
            if (h.place == ICO_HELD_STACK && k++ == 0) {
                *frames = h;
            }
        }
    }
    return k;
}

void ico_xb_held_text(const IcoXbHeld *h, char *out, size_t n)
{
    static const char *const regs[ICO_FRAMES_CTX_WORDS] = {
        "x19", "x20", "x21", "x22", "x23", "x24", "x25", "x26", "x27", "x28", "x29",
        "x30", "sp",  "lr",  "d8",  "d9",  "d10", "d11", "d12", "d13", "d14", "d15"};

    switch (h->place) {
    case ICO_HELD_REGION:
        snprintf(out, n, "%s at +0x%llx", h->region != NULL ? h->region : "a saved region",
                 (unsigned long long)h->off);
        break;
    case ICO_HELD_CTRL:
        snprintf(out, n, "fiber slot %u's control page at +0x%llx (outside its saved registers)",
                 (unsigned)h->fiber, (unsigned long long)h->off);
        break;
    case ICO_HELD_REG:
        snprintf(out, n, "fiber slot %u's saved %s", (unsigned)h->fiber,
                 h->off < ICO_FRAMES_CTX_WORDS ? regs[h->off] : "register");
        break;
    case ICO_HELD_STACK:
    case ICO_HELD_DEAD:
        snprintf(out, n, "fiber slot %u's stack at sp%c0x%llx (%s)", (unsigned)h->fiber,
                 h->sp_off < 0 ? '-' : '+',
                 (unsigned long long)(h->sp_off < 0 ? -(uint64_t)h->sp_off : (uint64_t)h->sp_off),
                 h->place == ICO_HELD_STACK ? "a live word" : "a dead frame's word");
        break;
    default:
        snprintf(out, n, "nowhere in its saved bytes");
        break;
    }
}
