/* rd_shot_draws.c: the character draws of a captured frame (rd_shot_draws.h) */
#include "rd_shot_draws.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_mesh.h"

static size_t put(char *out, size_t cap, size_t at, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (at + 1u >= cap) {
        return at;
    }
    va_start(ap, fmt);
    n = vsnprintf(out + at, cap - at, fmt, ap);
    va_end(ap);
    return n < 0 ? at : at + (size_t)n < cap ? at + (size_t)n : cap - 1u;
}

static const char *mesh_name(const RdCmd *c)
{
    const RdMeshRec *m = rd__mesh_rec(c->u[0]);

    return m != NULL && m->name[0] != '\0' ? m->name : "a mesh";
}

/* a skinned draw's bones in its frame's payload: their count of floats, 0
   when the command does not hold them; *p its head */
static uint32_t bones(const RdFrame *f, const RdCmd *c, RdVuPayload *p, const uint8_t **at)
{
    const uint32_t head = (uint32_t)(sizeof(RdVuPayload) + sizeof(RdVuBlock));

    memset(p, 0, sizeof(*p));
    if (c->u[2] < head || c->u[1] > f->payloadSize || c->u[2] > f->payloadSize - c->u[1]) {
        return 0;
    }
    memcpy(p, f->payload + c->u[1], sizeof(*p));
    if (p->boneQw > (c->u[2] - head) / 16u) {
        return 0;
    }
    *at = f->payload + c->u[1] + head;
    return p->boneQw * 4u;
}

static const RdCmd *same(const RdFrame *prev, int list, const RdCmd *c)
{
    if (prev == NULL || (c->keyLo | c->keyHi) == 0u) {
        return NULL;
    }
    for (uint32_t i = 0; i < prev->lists[list].count; i++) {
        const RdCmd *o = &prev->lists[list].cmds[i];

        if (o->type == RDC_SKINNED && o->keyLo == c->keyLo && o->keyHi == c->keyHi) {
            return o;
        }
    }
    return NULL;
}

size_t rd__shot_draws(const RdFrame *f, const RdFrame *prev, const char *(*name)(const RdCmd *c),
                      char *out, size_t cap)
{
    size_t at = 0;
    uint32_t n = 0;

    if (cap == 0u) {
        return 0;
    }
    out[0] = '\0';
    if (f == NULL) {
        return put(out, cap, at, "characters: no frame\n");
    }
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];

            if (c->type != RDC_SKINNED || n++ >= RD_SHOT_DRAWS_MAX) {
                continue;
            }
            RdVuPayload p, q;
            const uint8_t *b = NULL, *o = NULL;
            const uint32_t floats = bones(f, c, &p, &b);
            const RdCmd *pc = same(prev, l, c);
            const uint32_t before = pc != NULL ? bones(prev, pc, &q, &o) : 0u;
            uint32_t bad = 0;
            float most = 0.0f, moved = 0.0f;

            for (uint32_t k = 0; k < floats; k++) {
                float v, w;

                memcpy(&v, b + k * 4u, 4u);
                if (!isfinite(v)) {
                    bad++;
                    continue;
                }
                most = fabsf(v) > most ? fabsf(v) : most;
                if (before == floats) {
                    memcpy(&w, o + k * 4u, 4u);
                    moved = fabsf(v - w) > moved ? fabsf(v - w) : moved;
                }
            }
            at = put(out, cap, at,
                     "character: list %d draw %u \"%s\" program %u, clip %u, batches %u from %u, "
                     "bones %u rows (largest %.6g, not finite %u)",
                     l, i, (name != NULL ? name : mesh_name)(c), p.code, p.clip, p.batchCount,
                     p.firstBatch, p.boneQw, (double)most, bad);
            at = before == floats && floats != 0u
                     ? put(out, cap, at, ", the tick before: moved %.6g at most\n", (double)moved)
                     : put(out, cap, at, ", the tick before: %s\n",
                           pc != NULL ? "other bones" : "not drawn");
        }
    }
    return put(out, cap, at, "characters: %u skinned draws in frame %u%s\n", n, f->number,
               n > RD_SHOT_DRAWS_MAX ? " (the first 64 listed)" : "");
}

size_t rd_shot_draws_text(char *out, size_t cap)
{
    const RdFrame *f = rd__last_frame();

    return rd__shot_draws(f != NULL && f->closed ? f : NULL, rd__prev_frame(), NULL, out, cap);
}
