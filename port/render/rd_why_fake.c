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

/* The overlap fault's condition, planted (not the driver's timing: a GPU
   that finishes a picture before the next one's record starts, lavapipe
   behind the bench's one frame slot wait, never answers "unfinished"): the
   picture before is claimed still on the GPU for every replay after the
   first since the last drain (rd__why_fake_drained: the GPU waited idle).
   Read once a replay, at its target's upload (forced at every replay while
   the fault is planted), whether the fault is on or not. */
static uint32_t s_firstAfter; /* the first replay since the drain (0: none yet) */
static bool s_claimSaid;

void rd__why_fake_drained(void)
{
    s_firstAfter = 0;
}

static uint8_t fakeBefore(void)
{
    if (s_firstAfter == 0) {
        s_firstAfter = g_rd.replayCounter;
        return RD_OV_BEFORE_DONE; /* drained before it: one at a time */
    }
    if (g_rd.replayCounter == s_firstAfter) {
        return RD_OV_BEFORE_DONE;
    }
    if (!s_claimSaid) {
        s_claimSaid = true;
        rd__log("why fake: overlap: replay %u claimed posted right behind an unfinished picture "
                "(every replay after the first since the GPU was drained; the driver's own answer "
                "%s)",
                (unsigned)g_rd.replayCounter, rd_overlap_before_words(rd__overlap_before_now()));
    }
    return RD_OV_BEFORE_RUNNING;
}

bool rd__why_fake_reupload(const RdMeshRec *m)
{
    const int mode = rd__why_fake_mode();
    return (mode == RD_WHY_FAKE_UPLOAD || mode == RD_WHY_FAKE_OVERLAP) && isTarget(m);
}

void rd__why_fake_corrupt(const RdMeshRec *m, uint8_t *bytes, uint64_t n)
{
    const int mode = rd__why_fake_mode();
    if (!bytes || !isTarget(m) || (mode != RD_WHY_FAKE_UPLOAD && mode != RD_WHY_FAKE_OVERLAP)) {
        return;
    }
    /* before the switch's test: both runs' replays count */
    const uint8_t before = mode == RD_WHY_FAKE_OVERLAP ? fakeBefore() : RD_OV_BEFORE_NONE;
    if (!s_on) {
        return;
    }
    if (mode == RD_WHY_FAKE_OVERLAP && before != RD_OV_BEFORE_RUNNING) {
        return; /* the picture before finished: the fault needs it unfinished */
    }
    /* every vertex's position (qword 0: x, y and z) four times as far from
       the model's origin: the mesh drawn larger, over what lies beside it
       (a fault that only moved it inside its own place could leave the
       picture as it was where a later mesh is drawn over the same place) */
    const uint64_t vq = (uint64_t)m->qwPerVertex * 16u;
    for (uint64_t at = 0; vq != 0 && at + 12u <= n; at += vq) {
        float p[3];
        memcpy(p, bytes + at, sizeof(p));
        for (int a = 0; a < 3; a++) {
            p[a] *= 4.0f;
        }
        memcpy(bytes + at, p, sizeof(p));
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
    /* its blend made subtractive (Cd - Cs As; additive where it already was):
       one draw's state changed, its pixels darker than as drawn whatever
       lies under them (colour writes off left them as the mesh drawn at the
       same place before it had them) */
    k->gs.blend = k->gs.blend == RD_BLEND_CD_SUB_CS_AS ? (uint8_t)RD_BLEND_CS_AS_ADD_CD
                                                       : (uint8_t)RD_BLEND_CD_SUB_CS_AS;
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
