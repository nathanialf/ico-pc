/* rd_why_fake.c: the why steps' planted faults and the upload note
 * (rd_why_fake.h). */
#include "rd_why_fake.h"

#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_overlap.h"

static int s_mode = -1; /* ICO_RD_WHY_FAKE, read once */
static int s_on;
static uint32_t s_target;
/* the state fault's draw: the replay it was made in and its VU draw number */
static uint32_t s_keyReplay, s_keyDraw;

int rd__why_fake_mode(void)
{
    if (s_mode < 0) {
        const char *e = getenv("ICO_RD_WHY_FAKE");
        s_mode = !e                          ? RD_WHY_FAKE_NONE
                 : strcmp(e, "upload") == 0  ? RD_WHY_FAKE_UPLOAD
                 : strcmp(e, "state") == 0   ? RD_WHY_FAKE_STATE
                 : strcmp(e, "overlap") == 0 ? RD_WHY_FAKE_OVERLAP
                                             : RD_WHY_FAKE_NONE;
    }
    return s_mode;
}

const char *rd__why_fake_words(int mode)
{
    switch (mode) {
    case RD_WHY_FAKE_UPLOAD:
        return "upload";
    case RD_WHY_FAKE_STATE:
        return "state";
    case RD_WHY_FAKE_OVERLAP:
        return "overlap";
    default:
        return "none";
    }
}

void rd__why_fake_on(int on)
{
    s_on = on != 0;
}

void rd__why_fake_target(uint32_t meshId)
{
    if (rd__why_fake_mode() == RD_WHY_FAKE_NONE || meshId == s_target) {
        return;
    }
    s_target = meshId;
    const RdMeshRec *m = rd__mesh_rec(meshId);
    rd__log("why fake: %s: the target mesh %.24s (id %u, %u vertices)",
            rd__why_fake_words(rd__why_fake_mode()), m && m->name[0] ? m->name : "-",
            (unsigned)meshId, m ? (unsigned)m->vertexCount : 0u);
}

static bool isTarget(const RdMeshRec *m)
{
    return s_target != 0 && m != NULL && m == rd__mesh_rec(s_target);
}

bool rd__why_fake_reupload(const RdMeshRec *m)
{
    const int mode = rd__why_fake_mode();
    return (mode == RD_WHY_FAKE_UPLOAD || mode == RD_WHY_FAKE_OVERLAP) && isTarget(m);
}

void rd__why_fake_corrupt(const RdMeshRec *m, uint8_t *bytes, uint64_t n)
{
    const int mode = rd__why_fake_mode();
    if (!s_on || !bytes || !isTarget(m) ||
        (mode != RD_WHY_FAKE_UPLOAD && mode != RD_WHY_FAKE_OVERLAP)) {
        return;
    }
    if (mode == RD_WHY_FAKE_OVERLAP) {
        const uint8_t b = rd__overlap_before_now();
        if (b != RD_OV_BEFORE_RUNNING && b != RD_OV_BEFORE_QUEUED) {
            return; /* the picture before finished: the fault needs it unfinished */
        }
    }
    const uint64_t k = n < RD_WHY_FAKE_BYTES ? n : RD_WHY_FAKE_BYTES;
    for (uint64_t i = 0; i < k; i++) {
        bytes[i] = (uint8_t)~bytes[i];
    }
}

bool rd__why_fake_key(RdPipeKeyInt *k, RhiBuffer streamBuf, uint64_t streamOff)
{
    if (!s_on || rd__why_fake_mode() != RD_WHY_FAKE_STATE || !k || k->gs.colorMask == 0) {
        return false; /* (a pass that writes no colour: the next draw of the mesh) */
    }
    const RdMeshRec *m = rd__mesh_rec(s_target);
    if (!m || !m->gpuChunk || streamBuf.id != rd__mesh_gpu_buffer(m->gpuChunk).id ||
        streamOff != m->gpuOff) {
        return false;
    }
    if (s_keyReplay != g_rd.replayCounter) {
        s_keyReplay = g_rd.replayCounter; /* the replay's first draw of it */
        s_keyDraw = g_rdPerf.vuDraws;
    } else if (s_keyDraw != g_rdPerf.vuDraws) {
        return false; /* a later draw of the mesh: as drawn */
    }
    k->gs.colorMask = 0; /* its colour writes off: one draw's state changed */
    return true;
}

/* ------------------------------------------------------- the upload note */

#define NOTE_MAX 512

static struct {
    uint32_t replay, n;
    uint32_t mesh[NOTE_MAX], slot[NOTE_MAX];
    uint64_t off[NOTE_MAX], size[NOTE_MAX];
} s_up;

void rd__why_note_upload(uint32_t meshId, uint32_t slot, uint64_t off, uint64_t size)
{
    if (s_up.replay != g_rd.replayCounter) {
        s_up.replay = g_rd.replayCounter;
        s_up.n = 0;
    }
    if (s_up.n < NOTE_MAX) {
        s_up.mesh[s_up.n] = meshId;
        s_up.slot[s_up.n] = slot;
        s_up.off[s_up.n] = off;
        s_up.size[s_up.n] = size;
        s_up.n++;
    }
}

bool rd__why_upload_of(uint32_t meshId, uint32_t *slot, uint64_t *off, uint64_t *size)
{
    if (s_up.replay != g_rd.replayCounter) {
        return false;
    }
    for (uint32_t i = 0; i < s_up.n; i++) {
        if (s_up.mesh[i] == meshId) {
            *slot = s_up.slot[i];
            *off = s_up.off[i];
            *size = s_up.size[i];
            return true;
        }
    }
    return false;
}
