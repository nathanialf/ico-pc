/* rd_native_bench.c: the native draw's words for the live check's bisect
 * and the bench (rd_native.h, "The native draw against the reference in
 * play"): the commands of a frame the path asks for and what each is.
 * Referenced by the bench's files alone (rd_bench_live.c, rd_replay_tool and
 * a release candidate's program), so a release links none of it. */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_mesh.h"
#include "rd_native.h"

const char *rd__native_c36_name(int form)
{
    switch (form) {
    case RD_NATIVE_C36_PROVED:
        return "code 36 proved uncut";
    case RD_NATIVE_C36_ONCE:
        return "code 36 once within the gate";
    case RD_NATIVE_C36_FUSED:
        return "code 36 in the one fused draw";
    case RD_NATIVE_C36_TWICE:
        return "code 36 in the exact cut form's two draws";
    default:
        return "its own list";
    }
}

const char *rd__native_kind_name(int kind)
{
    switch (kind) {
    case RD_NATIVE_KIND_PRELIT:
        return "prelit";
    case RD_NATIVE_KIND_LIT:
        return "lit";
    case RD_NATIVE_KIND_SKIN:
        return "skinned";
    case RD_NATIVE_KIND_GRID:
        return "grid";
    default:
        return "none drawn";
    }
}

/* a VU command the native path asks for (rd_vu_native_arm.c rd__vun_cmd's
   rule: a mesh of normal_c or normal_l, a skinned one of cluster, a grid) */
static bool nativeCmdOf(const RdFrame *f, const RdCmd *c, RdVuPayload *p)
{
    if ((c->type != RDC_MESH && c->type != RDC_SKINNED && c->type != RDC_GRID) ||
        f->payload == NULL || c->u[1] > f->payloadSize ||
        f->payloadSize - c->u[1] < (uint32_t)sizeof(*p)) {
        return false;
    }
    memcpy(p, f->payload + c->u[1], sizeof(*p));
    const bool skin = p->prog == RD_PROG_SKIN || p->prog == RD_PROG_SKIN_SPEC;
    const bool grid = p->prog == RD_PROG_GRID || p->prog == RD_PROG_GRID_LIT;
    const bool prog = p->prog == RD_PROG_PRELIT || p->prog == RD_PROG_LIT ||
                      p->prog == RD_PROG_LIT_SPEC || p->prog == RD_PROG_REFLECT || skin || grid;
    return prog && (skin   ? c->type == RDC_SKINNED
                    : grid ? c->type == RDC_GRID
                           : c->type == RDC_MESH);
}

int rd__native_frame_cmds(const RdFrame *f, uint32_t *offs, int max)
{
    int n = 0;
    for (int l = 0; f != NULL && l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            RdVuPayload p;
            if (!nativeCmdOf(f, c, &p)) {
                continue;
            }
            bool dup = false;
            for (int k = 0; k < n && k < max && !dup; k++) {
                dup = offs[k] == c->u[1];
            }
            if (!dup) {
                if (n < max) {
                    offs[n] = c->u[1];
                }
                n++;
            }
        }
    }
    return n;
}

size_t rd__native_cmd_words(const RdFrame *f, uint32_t payloadOff, char *out, size_t cap)
{
    for (int l = 0; f != NULL && l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < f->lists[l].count; i++) {
            const RdCmd *c = &f->lists[l].cmds[i];
            RdVuPayload p;
            if (c->u[1] != payloadOff || !nativeCmdOf(f, c, &p)) {
                continue;
            }
            const RdMeshRec *m = c->type == RDC_GRID ? NULL : rd__mesh_rec(c->u[0]);
            const int w = snprintf(
                out, cap, "list %d command %u, %s %s, code %u (clip mode %u), batches %u from %u",
                l, i,
                c->type == RDC_GRID ? "the grid" : (m != NULL && m->name[0] ? m->name : "a mesh"),
                c->type == RDC_SKINNED     ? "(skinned)"
                : c->type == RDC_GRID      ? "(grid)"
                : p.prog == RD_PROG_PRELIT ? "(prelit)"
                                           : "(lit)",
                p.code, p.clip, p.batchCount, p.firstBatch);
            return w > 0 ? (size_t)w : 0u;
        }
    }
    const int w = snprintf(out, cap, "the command at payload %u (not found)", payloadOff);
    return w > 0 ? (size_t)w : 0u;
}
