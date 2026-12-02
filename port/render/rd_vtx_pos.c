/* rd_vtx_pos.c: the native draw's position-only stream and its grids'
 * shared vertices: the decision, the meshes' copies, a draw's words, the
 * counts and their text (rd_vtx_pos.h says what and why; the layouts are
 * rd_vtx_pos_lay.c's). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_device_rows.h" /* the device table's NATIVE_VTXPOS */
#include "rd_internal.h"
#include "rd_native.h"
#include "rd_vtx_pos.h"
#include "rd_vu_share.h" /* the lists before the stream */
#include "shader_consts.h"
#include "rd_rc_words.h" /* RD_RC_DEFAULT_WORDS */

/* A release candidate (ICO_RC_TOOLS) asks for them where the native draw
   draws and no row or word decides, as it asks for the native draw */
#if defined(ICO_RC_TOOLS) && ICO_RC_TOOLS
#define RD_VTX_POS_RC_DEFAULT 1
#else
#define RD_VTX_POS_RC_DEFAULT 0
#endif

#define VP_NAME "the position-only stream and the grids' shared vertices"

/* a draw that read the whole vertex, by why */
enum { VP_WHOLE_OFF, VP_WHOLE_NONE, VP_WHOLE_RANGE, VP_WHOLE_N };

static struct {
    int env;   /* -2 not read; -1 none, 0 off, 1 on, 2 sabotage */
    int asked; /* -1: not read */
    bool refused, forcedOn, said;
    int force; /* -1 as decided, 0 off */
    char why[200];
    /* the meshes' streams made (the run's) */
    uint64_t meshes, meshBytes;
    /* the draws (since the counts' reset) */
    uint64_t posDraws, posInv, posRead, wholeRead;
    uint64_t whole[VP_WHOLE_N], wholeInv;
    uint64_t gridDraws, gridValues, gridInv;
} s_vp = {.env = -2, .asked = -1, .force = -1};

static int envWord(void)
{
    if (s_vp.env == -2) {
        const char *e = getenv("ICO_RD_VTX_POS");
        s_vp.env = e == NULL || e[0] == '\0'                      ? -1
                   : strcmp(e, "0") == 0 || strcmp(e, "off") == 0 ? 0
                   : strcmp(e, "1") == 0 || strcmp(e, "on") == 0  ? 1
                   : strcmp(e, "sabotage") == 0                   ? 2
                                                                  : -1;
        if (e != NULL && e[0] != '\0' && s_vp.env < 0) {
            rd__log("native draw: ICO_RD_VTX_POS=%s is none of 0, 1, sabotage: unset", e);
        }
    }
    return s_vp.env;
}

bool rd__vtx_pos_asked(void)
{
    if (s_vp.asked < 0) {
        const int mode = rd_native_draw_mode();
        if (s_vp.asked >= 0) {
            return s_vp.asked == 1; /* decided inside that first read (its start line) */
        }
        const int e = envWord();
        const char *tests = getenv("ICO_RD_NATIVE_DRAW");
        const char *lr = getenv("ICO_LOSS_ROW");
        const long lost = lr != NULL ? strtol(lr, NULL, 10) : 0;
        bool asked = false;
        if (lost > 0) {
            snprintf(s_vp.why, sizeof(s_vp.why),
                     "off for this start: the loss ladder (ICO_LOSS_ROW %ld; the native draw is "
                     "off too)",
                     lost);
        } else if (mode == RD_NATIVE_DRAW_OFF) {
            snprintf(s_vp.why, sizeof(s_vp.why), "off: the native draw is off");
        } else if (e == 0) {
            snprintf(s_vp.why, sizeof(s_vp.why), "off (the tests' ICO_RD_VTX_POS=0)");
        } else if (e >= 1) {
            asked = true;
            snprintf(s_vp.why, sizeof(s_vp.why), "on (the tests' ICO_RD_VTX_POS=%s)",
                     e == 2 ? "sabotage" : "1");
        } else if (tests != NULL) {
            asked = true;
            snprintf(s_vp.why, sizeof(s_vp.why), "on (the tests' ICO_RD_NATIVE_DRAW=%s)", tests);
        } else if (rd__device_value(RHI_DC_NATIVE_VTXPOS) != 0) {
            asked = true;
            snprintf(s_vp.why, sizeof(s_vp.why), "on by the device table (NATIVE_VTXPOS)");
        } else if (RD_VTX_POS_RC_DEFAULT) {
            asked = true;
            snprintf(s_vp.why, sizeof(s_vp.why), "on: " RD_RC_DEFAULT_WORDS);
        } else {
            snprintf(s_vp.why, sizeof(s_vp.why),
                     "off: no device-table row turns them on (NATIVE_VTXPOS; on in a release "
                     "candidate)");
        }
        /* the tests' word forces them: the start-up check's verdict is said,
           not taken */
        s_vp.forcedOn = asked && e >= 1;
        s_vp.asked = asked ? 1 : 0;
    }
    return s_vp.asked == 1;
}

bool rd__vtx_pos_on(void)
{
    return rd__vtx_pos_asked() && !s_vp.refused && s_vp.force != 0;
}

void rd__vtx_pos_start(bool nativeAsked)
{
    const bool asked = rd__vtx_pos_asked();
    if (s_vp.said || (!nativeAsked && rd_native_draw_mode() == RD_NATIVE_DRAW_OFF)) {
        return;
    }
    s_vp.said = true;
    rd__log("native draw: %s: %s%s", VP_NAME, s_vp.why,
            asked ? ", held to the same bytes as without them by the native draw's start-up check"
                  : "");
}

int rd__vtx_pos_force(int v)
{
    const int before = s_vp.force;
    s_vp.force = v < 0 ? -1 : 0;
    return before;
}

bool rd__vtx_pos_sabotaged(void)
{
    const char *sab = getenv("ICO_RD_NATIVE_SELFTEST_SABOTAGE");
    return envWord() == 2 || (sab != NULL && strcmp(sab, "vtxpos") == 0);
}

void rd__vtx_pos_verdict(bool same, uint64_t differ, uint64_t pixels, uint64_t posDraws,
                         uint64_t gridDraws)
{
    if (!rd__vtx_pos_asked()) {
        return;
    }
    if (same && posDraws > 0u && gridDraws > 0u) {
        rd__log("native draw: %s: on (start-up check: the same bytes through them as through the "
                "whole vertex and each corner's own value: %llu draws through the position "
                "stream, %llu grid draws through shared values)",
                VP_NAME, (unsigned long long)posDraws, (unsigned long long)gridDraws);
        return;
    }
    char why[240];
    if (!same) {
        snprintf(why, sizeof(why),
                 "the picture through them differs from the one through the whole vertex and "
                 "each corner's own value: %llu of %llu pixels",
                 (unsigned long long)differ, (unsigned long long)pixels);
    } else {
        snprintf(why, sizeof(why),
                 "a part of them drew nothing in the check: %llu draws through the position "
                 "stream, %llu grid draws through shared values",
                 (unsigned long long)posDraws, (unsigned long long)gridDraws);
    }
    if (s_vp.forcedOn) {
        rd__log("native draw: %s: on, forced by the tests' ICO_RD_VTX_POS (start-up check: %s)",
                VP_NAME, why);
        return;
    }
    s_vp.refused = true;
    snprintf(s_vp.why, sizeof(s_vp.why), "off for the run (its start-up check)");
    rd__log("native draw: %s: off for the run (start-up check: %s; the native draw is not "
            "changed by it)",
            VP_NAME, why);
}

void rd__vtx_pos_totals(uint64_t *posDraws, uint64_t *gridDraws)
{
    *posDraws = s_vp.posDraws;
    *gridDraws = s_vp.gridDraws;
}

/* ------------------------------------------------------------ the meshes */

void rd__vtx_pos_consider(RdMeshRec *m)
{
    if (m == NULL || !m->vu || m->posTried || m->transient || !rd__vtx_pos_on()) {
        /* (on: asked and not refused by its start-up check, nor turned off by the bench) */
        return;
    }
    m->posTried = 1;
    const uint32_t q = rd_vtx_pos_qw_of(m->qwPerVertex);
    if (q == 0u || m->stream == NULL || m->vertexCount == 0u) {
        return;
    }
    m->posQw = (uint8_t)q;
    s_vp.meshes++;
    s_vp.meshBytes += rd_vtx_pos_bytes(m->vertexCount, q);
    if (m->gpuChunk) {
        m->gpuDirty = 1;      /* the device copy again, with the stream (rd_upload.c) */
        m->gpuIndexDirty = 1; /* its lists into a fresh block (rd_arena_guard.h) */
    }
}

uint64_t rd__vtx_pos_tail_bytes(const RdMeshRec *m, uint64_t listBytes)
{
    if (m == NULL || m->posQw == 0u) {
        return 0;
    }
    return rd_vtx_pos_at(listBytes) - listBytes + rd_vtx_pos_bytes(m->vertexCount, m->posQw);
}

void rd__vtx_pos_write(const RdMeshRec *m, uint64_t listBytes, uint8_t *lists)
{
    if (m == NULL || m->posQw == 0u || m->stream == NULL) {
        return;
    }
    const uint64_t at = rd_vtx_pos_at(listBytes);
    if (at > listBytes) {
        memset(lists + listBytes, 0, (size_t)(at - listBytes));
    }
    rd_vtx_pos_fill((const float (*)[4])m->stream, m->vertexCount, m->qwPerVertex, m->posQw,
                    rd__vtx_pos_sabotaged(), (float (*)[4])(void *)(lists + at));
}

uint64_t rd__vtx_pos_ring_bytes(const RdMeshRec *m)
{
    if (m == NULL) {
        return 0;
    }
    uint32_t q = m->posQw;
    if (q == 0u && !m->posTried && !m->transient && rd__vtx_pos_on()) {
        q = rd_vtx_pos_qw_of(m->qwPerVertex); /* the upload may make it */
    }
    return q ? rd_vtx_pos_bytes(m->vertexCount, q) + 16u : 0u;
}

uint64_t rd__vtx_pos_grid_ring_bytes(uint32_t batches, uint32_t vpb)
{
    if (!rd__vtx_pos_on() || vpb < 3u) {
        return 0;
    }
    return (uint64_t)batches * (vpb - 2u) * 12u + 16u;
}

/* ------------------------------------------------------------- the draws */

void rd__vtx_pos_draw(const RdMeshRec *m, uint32_t streamBuf, uint64_t bufSize, uint64_t streamOff,
                      uint64_t streamSize, uint32_t inv, IcoVuCB *vcb)
{
    /* vu_rec.x..z: read by nothing else in a native draw (no record);
       vu_rec.y 0 reads the stream's own qwords */
    vcb->rec[0] = vcb->rec[1] = vcb->rec[2] = 0;
    if (m == NULL) {
        return; /* a grid: its stream is the draw's payload in the ring */
    }
    const uint64_t qpv = m->qwPerVertex;
    s_vp.wholeRead += (uint64_t)inv * qpv * 16u;
    int whole = -1;
    uint32_t qw = 0;
    if (!rd__vtx_pos_on()) {
        whole = VP_WHOLE_OFF;
    } else if (m->posQw == 0u || !m->gpuChunk || m->gpuDirty || m->gpuIndexDirty || m->transient ||
               rd__mesh_gpu_buffer(m->gpuChunk).id != streamBuf || streamOff != m->gpuOff ||
               m->gpuIndexBytes != rd__mesh_index_bytes(m)) {
        /* no copy, or not this draw's: the ring, a range written again, the
           tests' late read of the range before */
        whole = VP_WHOLE_NONE;
    } else {
        const uint64_t posOff = m->gpuIndexOff + rd_vtx_pos_at(rd__mesh_list_bytes(m));
        if (!rd_vtx_pos_place(bufSize, rhi_limits()->maxStorageRange, streamOff, streamSize, posOff,
                              rd_vtx_pos_bytes(m->vertexCount, m->posQw), &qw)) {
            whole = VP_WHOLE_RANGE;
        }
    }
    if (whole >= 0) {
        s_vp.whole[whole]++;
        s_vp.wholeInv += inv;
        s_vp.posRead += (uint64_t)inv * qpv * 16u;
        return;
    }
    vcb->rec[1] = m->posQw;
    vcb->rec[2] = qw;
    s_vp.posDraws++;
    s_vp.posInv += inv;
    s_vp.posRead += (uint64_t)inv * m->posQw * 16u;
}

void rd__vtx_pos_grid_drawn(uint32_t values, uint32_t inv)
{
    s_vp.gridDraws++;
    s_vp.gridValues += values;
    s_vp.gridInv += inv;
}

void rd__vtx_pos_reset(void)
{
    s_vp.posDraws = s_vp.posInv = s_vp.posRead = s_vp.wholeRead = s_vp.wholeInv = 0;
    memset(s_vp.whole, 0, sizeof(s_vp.whole));
    s_vp.gridDraws = s_vp.gridValues = s_vp.gridInv = 0;
}

int rd__vtx_pos_text(char *out, size_t cap, uint32_t replays)
{
    const bool asked = rd__vtx_pos_asked();
    const char *state = !asked            ? s_vp.why
                        : s_vp.refused    ? "off for the run (its start-up check)"
                        : s_vp.force == 0 ? "off (the bench's candidate)"
                                          : "on";
    const uint64_t r = replays ? replays : 1u;
    return snprintf(
        out, cap,
        "%s: %s: %llu draws through the position stream (%llu vertex invocations), "
        "%llu read the whole vertex (%llu off, %llu without a stream, %llu past the "
        "bound range; %llu vertex invocations): the position stage's reads %llu "
        "bytes a picture, %llu through the whole vertex; %llu grid draws through "
        "shared values, %llu vertex invocations of %llu index values; %llu meshes "
        "with a position stream (%llu bytes once)",
        VP_NAME, state, (unsigned long long)s_vp.posDraws, (unsigned long long)s_vp.posInv,
        (unsigned long long)(s_vp.whole[0] + s_vp.whole[1] + s_vp.whole[2]),
        (unsigned long long)s_vp.whole[VP_WHOLE_OFF], (unsigned long long)s_vp.whole[VP_WHOLE_NONE],
        (unsigned long long)s_vp.whole[VP_WHOLE_RANGE], (unsigned long long)s_vp.wholeInv,
        (unsigned long long)(s_vp.posRead / r), (unsigned long long)(s_vp.wholeRead / r),
        (unsigned long long)s_vp.gridDraws, (unsigned long long)s_vp.gridInv,
        (unsigned long long)s_vp.gridValues, (unsigned long long)s_vp.meshes,
        (unsigned long long)s_vp.meshBytes);
}
