/* rd_check_diag.c: what a failed start-up comparison drew (rd_check_diag.h
 * says what and why). */
#include "rd_check_diag.h"

#include <stdio.h>
#include <string.h>

#include "rd_bench_pipes.h"  /* the pipelines made again, the bind's turn */
#include "rd_nodual_count.h" /* rd__key_fs_name */
#include "shader_consts.h"

static struct {
    bool on;
    uint32_t n[RD_CDIAG_SLOTS];
    uint32_t seen; /* the last replay's passes, recorded or not */
    RdCdiagPass p[RD_CDIAG_SLOTS][RD_CDIAG_PASSES];
} s_cd;

void rd__cdiag_record(bool on)
{
    s_cd.on = on;
    s_cd.n[0] = 0;
    s_cd.seen = 0;
}

bool rd__cdiag_recording(void)
{
    return s_cd.on;
}

void rd__cdiag_replay_begin(void)
{
    s_cd.n[0] = 0;
    s_cd.seen = 0;
}

/* the depth and blend words as the pipeline holds them: where the device
   leaves them dynamic (rd__key_dynamic_normalise: the depth test and write,
   the blend and the colour mask set by the draw), keys apart in them alone
   share one pipeline by design, so "bound for two keys" compares these (the
   host check's lavapipe, dynamic depth and blend: 25 pairs of one vu_np_ps
   pipeline over Z write 0 and 1, blend 12 and 4, counted as two keys) */
static void pipeWords(RdCdiagPass *r, const RdPipeKeyInt *k)
{
    RdPipeKeyInt n = *k;
    rd__key_dynamic_normalise(&n);
    r->pzt = n.gs.ztst;
    r->pzw = n.gs.zwrite;
    r->pblend = n.gs.blend;
    r->pmask = n.gs.colorMask;
    r->pnodual = n.gs.nodual;
}

int rd__cdiag_pass(const RdPipeKeyInt *k, RhiPipeline p, const IcoDrawCB *cb)
{
    if (!s_cd.on || k == NULL) {
        return -1;
    }
    s_cd.seen++;
    if (s_cd.n[0] >= RD_CDIAG_PASSES) {
        return -1;
    }
    const int i = (int)s_cd.n[0]++;
    RdCdiagPass *r = &s_cd.p[0][i];
    memset(r, 0, sizeof(*r));
    r->vs = k->vs;
    r->fs = r->fsOut = k->fs;
    r->program = k->gs.program;
    r->blend = k->gs.blend;
    r->atst = k->gs.atst;
    r->split = k->gs.afailSplit;
    r->ztst = k->gs.ztst;
    r->zwrite = k->gs.zwrite;
    r->mask = k->gs.colorMask;
    r->nodual = k->gs.nodual;
    r->date = k->gs.date;
    r->fba = k->gs.fba;
    r->pipe = r->pipeOut = p.id;
    pipeWords(r, k);
    (void)rd__pipeline_origin(p.id, &r->made);
    if (cb != NULL) {
        memcpy(r->mode, cb->mode, sizeof(r->mode));
        r->alpha = cb->blend[0];
    }
    return i;
}

void rd__cdiag_pass_bound(int i, const RdPipeKeyInt *k, RhiPipeline p)
{
    if (i < 0 || (uint32_t)i >= s_cd.n[0] || k == NULL) {
        return;
    }
    s_cd.p[0][i].fsOut = k->fs;
    s_cd.p[0][i].pipeOut = p.id;
    pipeWords(&s_cd.p[0][i], k);
    (void)rd__pipeline_origin(p.id, &s_cd.p[0][i].made);
}

void rd__cdiag_origin_text(const RdPipeOrigin *o, char *out, size_t cap)
{
    if (cap == 0u) {
        return;
    }
    char ms[32] = "";
    if (o->ms >= 0.0f) {
        snprintf(ms, sizeof(ms), " in %.1f ms", (double)o->ms);
    }
    switch (o->how) {
    case RD_PIPE_MADE_ALONE:
        snprintf(out, cap, "alone at its first use%s", ms);
        break;
    case RD_PIPE_MADE_BATCH:
        snprintf(out, cap, "in a batch of %u on %u thread%s%s", o->batch, o->threads,
                 o->threads == 1u ? "" : "s", ms);
        break;
    case RD_PIPE_MADE_BACKGROUND:
        snprintf(out, cap, "in the background set's batch of %u on %u thread%s%s", o->batch,
                 o->threads, o->threads == 1u ? "" : "s", ms);
        break;
    case RD_PIPE_MADE_QUEUE:
        snprintf(out, cap, "in the twins' queue's batch of %u on %u thread%s%s", o->batch,
                 o->threads, o->threads == 1u ? "" : "s", ms);
        break;
    default:
        snprintf(out, cap, "how not known");
        break;
    }
}

void rd__cdiag_keep(int slot)
{
    if (slot <= 0 || slot >= RD_CDIAG_SLOTS) {
        return;
    }
    s_cd.n[slot] = s_cd.n[0];
    memcpy(s_cd.p[slot], s_cd.p[0], sizeof(s_cd.p[0]));
}

uint32_t rd__cdiag_count(int slot)
{
    return slot >= 0 && slot < RD_CDIAG_SLOTS ? s_cd.n[slot] : 0u;
}

const RdCdiagPass *rd__cdiag_get(int slot, uint32_t i)
{
    return slot >= 0 && slot < RD_CDIAG_SLOTS && i < s_cd.n[slot] ? &s_cd.p[slot][i] : NULL;
}

void rd__cdiag_pass_text(const RdCdiagPass *p, char *out, size_t cap)
{
    if (cap == 0u) {
        return;
    }
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.vs = p->vs;
    k.fs = p->fsOut;
    char fs[48] = "", made[96];
    rd__key_fs_name(&k, fs, sizeof(fs));
    rd__cdiag_origin_text(&p->made, made, sizeof(made));
    snprintf(out, cap,
             "%s vs %u program %u blend %u atst %u split %u ztst %u zwrite %u mask %u nodual %u "
             "date %u fba %u pipeline 0x%08X%s mode %08X %08X %08X %08X alpha 0x%X made %s",
             fs[0] ? fs : "?", p->vs, p->program, p->blend, p->atst, p->split, p->ztst, p->zwrite,
             p->mask, p->nodual, p->date, p->fba, p->pipeOut,
             p->pipeOut != p->pipe ? " (turned)" : "", p->mode[0], p->mode[1], p->mode[2],
             p->mode[3], p->alpha, made);
}

/* two passes' words apart (the entry and the pipeline it turned to left
   out: the arms differ there by design) */
static bool wordsApart(const RdCdiagPass *x, const RdCdiagPass *y)
{
    return x->vs != y->vs || x->fs != y->fs || x->program != y->program || x->blend != y->blend ||
           x->atst != y->atst || x->split != y->split || x->ztst != y->ztst ||
           x->zwrite != y->zwrite || x->mask != y->mask || x->nodual != y->nodual ||
           x->date != y->date || x->fba != y->fba || x->alpha != y->alpha ||
           memcmp(x->mode, y->mode, sizeof(x->mode)) != 0;
}

/* the keys' words alone (the DrawCB left out), the dynamic state's as the
   pipeline holds them (pipeWords) */
static bool keyApart(const RdCdiagPass *x, const RdCdiagPass *y)
{
    return x->vs != y->vs || x->fsOut != y->fsOut || x->program != y->program ||
           x->pblend != y->pblend || x->atst != y->atst || x->split != y->split ||
           x->pzt != y->pzt || x->pzw != y->pzw || x->pmask != y->pmask ||
           x->pnodual != y->pnodual || x->date != y->date || x->fba != y->fba;
}

void rd__cdiag_compare_text(int a, int b, char *out, size_t cap)
{
    if (cap == 0u) {
        return;
    }
    const uint32_t na = rd__cdiag_count(a), nb = rd__cdiag_count(b);
    const uint32_t n = na < nb ? na : nb;
    uint32_t apart = 0, firstApart = UINT32_MAX;
    for (uint32_t i = 0; i < n; i++) {
        if (wordsApart(&s_cd.p[a][i], &s_cd.p[b][i])) {
            firstApart = apart++ == 0u ? i : firstApart;
        }
    }
    /* one pipeline id bound for two keys apart, in either slot or across */
    uint32_t shared = 0;
    for (int s = 0; s < 2; s++) {
        const int slot = s == 0 ? a : b;
        const uint32_t m = rd__cdiag_count(slot);
        for (uint32_t i = 0; i < m; i++) {
            for (uint32_t j = i + 1u; j < m; j++) {
                const RdCdiagPass *x = &s_cd.p[slot][i], *y = &s_cd.p[slot][j];
                shared += x->pipeOut != 0u && x->pipeOut == y->pipeOut && keyApart(x, y);
            }
        }
    }
    char first[64] = "";
    if (apart != 0u) {
        snprintf(first, sizeof(first), " (the first: pass %u)", firstApart + 1u);
    }
    snprintf(out, cap,
             "%u and %u passes, %u apart in a key's or a DrawCB's words but the entry%s, %u "
             "pipelines bound for two keys",
             na, nb, apart, first, shared);
}

void rd__cdiag_passes_text(int slot, char *out, size_t cap)
{
    if (cap == 0u) {
        return;
    }
    out[0] = '\0';
    size_t at = 0;
    const uint32_t n = rd__cdiag_count(slot);
    for (uint32_t i = 0; i < n && at + 1u < cap; i++) {
        char one[320];
        rd__cdiag_pass_text(&s_cd.p[slot][i], one, sizeof(one));
        const int m = snprintf(out + at, cap - at, "%s%u: %s", i ? "; " : "", i + 1u, one);
        if (m < 0 || (size_t)m >= cap - at) {
            break;
        }
        at += (size_t)m;
    }
    if (n == 0u) {
        snprintf(out, cap, "none recorded");
    }
}

bool rd__cdiag_remade(int mode, RdCdiagReplayFn fn, void *ctx, uint8_t *px, const uint8_t *ref,
                      size_t size, uint64_t *differ, uint64_t *turned, uint32_t *made,
                      uint32_t *failed)
{
    *differ = 0;
    *turned = 0;
    *made = 0;
    *failed = 0;
    if (fn == NULL || px == NULL || ref == NULL) {
        return false;
    }
    RdBenchPipesCounts c0, c1;
    rd_bench_pipes_counts(mode, &c0);
    rd_bench_pipes_on(mode);
    const bool ok = fn(ctx, px, size);
    rd_bench_pipes_off();
    rd_bench_pipes_counts(mode, &c1);
    *turned = c1.turned - c0.turned;
    *made = c1.made - c0.made;
    *failed = c1.failed - c0.failed;
    for (size_t i = 0; ok && i + 3u < size; i += 4u) {
        *differ += memcmp(px + i, ref + i, 4u) != 0 ? 1u : 0u;
    }
    return ok;
}

void rd__cdiag_remade_end(void)
{
    rd_bench_pipes_forget(); /* their pipelines destroyed (past the frames in flight) */
}

void rd__cdiag_remade_text(bool fresh, bool ran, uint64_t differ, uint64_t texels, uint64_t turned,
                           uint32_t made, uint32_t failed, const char *what, char *out, size_t cap)
{
    if (cap == 0u) {
        return;
    }
    const char *how = fresh ? "without the driver's cache" : "through the driver's cache";
    if (!ran) {
        snprintf(out, cap, "%s: not run (a replay or the readback failed)", how);
        return;
    }
    snprintf(out, cap,
             "%s: %llu of %llu texels apart from %s (%llu binds turned to %u pipelines made again, "
             "%u failed)",
             how, (unsigned long long)differ, (unsigned long long)texels, what ? what : "?",
             (unsigned long long)turned, made, failed);
}
