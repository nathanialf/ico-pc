/* rd_arena_guard_test.c: no write into a mesh range an unfinished picture
 * may still read (rd_arena_guard.h), with the native draw on
 * (ICO_RD_NATIVE_DRAW=1, set by the test's registration).
 *
 * Three prelit meshes of code 34 (no rule: the native draw takes them, the
 * reference's vu_prelit entry otherwise) on SCENE: one the game rewrites
 * every tick with the same bytes (rd_update_vu_mesh marks it gpuDirty
 * whatever it holds; the pictures between ticks draw it from the arena,
 * rd_interp.c morphDraw: the same shape, no scratch mesh), one rewritten
 * every tick with a new shape (blended between ticks through a scratch mesh
 * from the ring) and one never rewritten.
 *
 *   flight  the in-between pictures: interpolation on, the renderer's own
 *           thread on where the backend has it (the pictures handed over
 *           and submitted on its submit thread, the next one recorded while
 *           the one before may run), 12 ticks, each presented at alpha
 *           0.25, 0.5, 0.75 and 1.  Every range a replay draws from and
 *           every copy into the arena traced (rd__arena_trace).  The
 *           overlap a driver's reordering would need: a copy of replay R
 *           over a range a replay R' drew, R - RHI_FRAMES_IN_FLIGHT < R' < R
 *           (replay R's frame slot wait proves only R - RHI_FRAMES_IN_FLIGHT
 *           and earlier finished, rd_arena_guard.h).  Must be 0, with the
 *           meshes written again (the path ran), every rewrite into a fresh
 *           range, none in place, the retired bytes at most
 *           (RHI_FRAMES_IN_FLIGHT + 1) times the rewritten spans of a
 *           replay, and native draws made.  Under the tests'
 *           ICO_RD_ARENA_IN_PLACE=1 (the old in-place write; the second
 *           registration): at least one such overlap, and the in-place
 *           count over an unfinished picture's range at least one (the test
 *           sees what it holds to 0).
 *   late    the fault model (rd__arena_late_read): a frame drawn (the
 *           reference picture), the morphing mesh moved 150 GS pixels, and
 *           the frame replayed with each mesh rewritten in that replay
 *           drawn from the spans the replay before drew from: the earlier
 *           picture's draws as a driver would run them after the next
 *           picture's copies.  With the fix that picture is the reference's
 *           byte for byte (the old range still holds the old shape); in
 *           place it is outside the native draw's gate (rd_native_gate: the
 *           moved shape, the owner's missing triangles by construction).
 *           The frame drawn normally after it shows the moved shape (the
 *           morph is visible: a sanity check of the model).
 *
 * The host cannot reorder a GPU's work; the trace and the late read model
 * what such a reordering would read.  Exit 0 all, 1 a failure, 77 without a
 * Vulkan device. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_arena_guard.h"
#include "rd_mesh.h"
#include "rd_native.h"
#include "rd_overlap.h"
#include "rd_thread.h"
#include "vk/rhi_vk.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

#define GS_W 512
#define GS_H 448
#define VERTS 4
#define TICKS 12

static const uint8_t kBg[4] = {0x30, 0x50, 0x70, 0x80};
static const char kKey;

/* a quad strip of 4 vertices at GS pixels (x, y) to (x + 150, y + 150) */
static void quadQw(float (*qw)[4], float x, float y, float z, const uint8_t rgb[3])
{
    memset(qw, 0, sizeof(float) * 4 * (1 + VERTS * 3));
    const uint32_t tag = 0x8000u | VERTS; /* NLOOP, EOP */
    memcpy(&qw[0][0], &tag, 4);
    static const float corner[VERTS][2] = {{0, 0}, {150, 0}, {0, 150}, {150, 150}};
    for (int k = 0; k < VERTS; k++) {
        float *p = qw[1 + k * 3];
        p[0] = x + corner[k][0];
        p[1] = y + corner[k][1];
        p[2] = z;
        p[3] = 1.0f;
        qw[1 + k * 3 + 1][2] = 1.0f;                 /* Q */
        qw[1 + k * 3 + 1][3] = k == 0 ? 0.0f : 1.0f; /* the strip flag: starts at 0 */
        for (int i = 0; i < 3; i++) {
            qw[1 + k * 3 + 2][i] = (float)rgb[i];
        }
        qw[1 + k * 3 + 2][3] = 127.0f;
    }
}

static RdMesh quadMesh(float x, float y, float z, const uint8_t rgb[3], const char *name)
{
    float qw[1 + VERTS * 3][4];
    quadQw(qw, x, y, z, rgb);
    const RdVuBatchDesc bd = {0, 0, 0};
    RdVuMeshDesc md;
    memset(&md, 0, sizeof(md));
    md.qw = (const float (*)[4])qw;
    md.qwCount = 1 + VERTS * 3;
    md.qwPerVertex = RD_VU_QW_PRELIT;
    md.batchCount = 1;
    md.batches = &bd;
    md.debugName = name;
    const RdMesh m = rd_create_vu_mesh(&md);
    CHECK(m.id != 0, "rd_create_vu_mesh (%s)", name);
    return m;
}

/* code 34 (no rule), the identity model-to-screen matrix */
static void quadDraw(RdMesh m, int i)
{
    RdVuDraw d;
    memset(&d, 0, sizeof(d));
    d.prog = RD_PROG_PRELIT;
    d.code = 34;
    d.clip = RD_VU_CLIP_NONE;
    for (int c = 0; c < 4; c++) {
        d.vu.mem[16 + c][c] = 1.0f;
    }
    d.vu.mem[23][3] = 1.0f;
    d.vu.mem[22][2] = 1.0f / 1020000.0f;
    rd_draw_vu_mesh(m, &d, RD_KEY(&kKey, i, 0));
}

static const uint8_t kSame[3] = {230, 60, 60}, kMorph[3] = {60, 230, 60}, kStill[3] = {60, 60, 230};

typedef struct Meshes {
    RdMesh same, morph, still;
} Meshes;

/* one game frame: the rewrites first (sameAgain: the same bytes again;
   morphX >= 0: the morphing quad moved to x), then the three draws */
static void recordFrame(const Meshes *ms, bool sameAgain, float morphX)
{
    rd_begin_frame();
    RdFrameHead h;
    memset(&h, 0, sizeof(h));
    memcpy(h.rgba, kBg, 4);
    h.gsW = GS_W;
    h.gsH = GS_H;
    h.clear = 1;
    rd_frame_head(&h);
    rd_select_list(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), GS_W, GS_H, 1);
    rd_test_gs(RD_TEST_Z_GEQUAL);
    rd_z_write(1);
    rd_blend(RD_BLEND_LERP_AS, 0x80, 0);
    rd_abe(0);
    rd_pabe(0);
    rd_fba(0);
    rd_gouraud(1);
    rd_texture_off();
    float qw[1 + VERTS * 3][4];
    if (sameAgain) {
        quadQw(qw, 2060.0f, 1880.0f, 1000000.0f, kSame);
        CHECK(rd_update_vu_mesh(ms->same, (const float (*)[4])qw), "the same bytes again");
    }
    if (morphX >= 0.0f) {
        quadQw(qw, morphX, 2060.0f, 1010000.0f, kMorph);
        CHECK(rd_update_vu_mesh(ms->morph, (const float (*)[4])qw), "a morph");
    }
    quadDraw(ms->same, 0);
    quadDraw(ms->morph, 1);
    quadDraw(ms->still, 2);
    rd_end_frame(0);
}

static bool makeMeshes(Meshes *ms, float morphX)
{
    ms->same = quadMesh(2060.0f, 1880.0f, 1000000.0f, kSame, "arena same");
    ms->morph = quadMesh(morphX, 2060.0f, 1010000.0f, kMorph, "arena morph");
    ms->still = quadMesh(1850.0f, 1880.0f, 1020000.0f, kStill, "arena still");
    return ms->same.id && ms->morph.id && ms->still.id;
}

static RdSettings settings(bool interpolate)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.interpolate = interpolate ? 1 : 0;
    return st;
}

/* the trace's overlaps a reordering would need (the head comment) */
static size_t traceOverlaps(void)
{
    size_t n = 0, hits = 0;
    const RdArenaRange *r = rd__arena_trace_get(&n);
    for (size_t i = 0; i < n; i++) {
        if (!r[i].write) {
            continue;
        }
        for (size_t j = 0; j < n; j++) {
            const RdArenaRange *d = &r[j];
            if (d->write || d->chunk != r[i].chunk || d->replay >= r[i].replay ||
                d->replay + RHI_FRAMES_IN_FLIGHT <= r[i].replay) {
                continue;
            }
            if (d->off < r[i].off + r[i].size && r[i].off < d->off + d->size) {
                if (hits == 0) {
                    printf("  overlap: replay %u wrote %llu bytes at %llu of chunk %u, replay %u "
                           "drew %llu bytes at %llu\n",
                           (unsigned)r[i].replay, (unsigned long long)r[i].size,
                           (unsigned long long)r[i].off, (unsigned)r[i].chunk, (unsigned)d->replay,
                           (unsigned long long)d->size, (unsigned long long)d->off);
                }
                hits++;
            }
        }
    }
    return hits;
}

/* returns 77 without a device */
static int flight(bool inPlace)
{
    RdSettings st = settings(true);
    if (!rd_init(GS_W, GS_H, &st, NULL)) {
        printf("no Vulkan device: skipped\n");
        return 77;
    }
    const bool thread = rd_thread_local_start(RD_THREAD_ON);
    printf("rd_arena_guard: flight: the renderer's own thread %s\n",
           thread ? "on (the submit thread hands the pictures over)" : "not available: off");
    Meshes ms;
    if (!makeMeshes(&ms, 1850.0f)) {
        if (thread) {
            rd_thread_local_stop();
        }
        rd_shutdown();
        return 1;
    }
    rd__arena_reset();
    rd__overlap_reset();
    rd__arena_trace(true);
    const uint64_t native0 = rd__native_drawn_total();
    static const float kAlpha[4] = {0.25f, 0.5f, 0.75f, 1.0f};
    for (int t = 0; t < TICKS; t++) {
        recordFrame(&ms, t > 0, t > 0 ? 1850.0f + 8.0f * (float)t : -1.0f);
        for (int a = 0; a < 4; a++) {
            (void)rd_present_post(kAlpha[a]);
        }
    }
    (void)rd_thread_drain();
    rd__arena_trace(false);
    const size_t hits = traceOverlaps();
    RdArenaCounts c;
    rd__arena_counts(&c);
    const uint64_t native = rd__native_drawn_total() - native0;
    char line[2048];
    (void)rd__arena_text(line, sizeof(line));
    printf("rd_arena_guard: flight%s: %s; native draws %llu; trace overlaps %zu\n",
           inPlace ? " (in place)" : "", line, (unsigned long long)native, hits);
    char gap[2048];
    if (rd_overlap_block_take(gap, sizeof(gap)) > 0) {
        printf("rd_arena_guard: flight%s: %s\n", inPlace ? " (in place)" : "", gap);
        if (!inPlace) {
            CHECK(strstr(gap, "through the vertex stage was unfinished 0 of 0 pictures") != NULL,
                  "the gap in numbers counts an in-place write: %s", gap);
        }
    }
    CHECK(c.rewrites >= TICKS - 1, "the meshes written again only %llu times (the path ran?)",
          (unsigned long long)c.rewrites);
    CHECK(native > 0, "no native draw (ICO_RD_NATIVE_DRAW=1 set? its line: the tool's)");
    if (inPlace) {
        CHECK(c.inPlace == c.rewrites && c.inPlaceOver >= 1,
              "in place: %llu of %llu rewrites in place, %llu over an unfinished picture's range "
              "(the word restores the old write)",
              (unsigned long long)c.inPlace, (unsigned long long)c.rewrites,
              (unsigned long long)c.inPlaceOver);
        CHECK(hits >= 1, "in place: no copy over a range an unfinished replay drew (the trace "
                         "cannot see the hazard it is meant to)");
    } else {
        CHECK(c.fresh == c.rewrites && c.inPlace == 0 && c.inPlaceOver == 0 && c.ring == 0,
              "fresh %llu of %llu rewrites, %llu in place (%llu over), %llu from the ring",
              (unsigned long long)c.fresh, (unsigned long long)c.rewrites,
              (unsigned long long)c.inPlace, (unsigned long long)c.inPlaceOver,
              (unsigned long long)c.ring);
        CHECK(hits == 0, "%zu copies over a range a replay not yet past its fence drew", hits);
        /* a replay rewrites at most the two meshes: their stream spans */
        const uint64_t qpv = RD_VU_QW_PRELIT;
        const uint64_t span = ((uint64_t)VERTS * qpv * 16u + 15u) / 16u * 16u + 256u;
        const uint64_t bound = (RHI_FRAMES_IN_FLIGHT + 1u) * 2u * span;
        CHECK(c.retiredPeak > 0 && c.retiredPeak <= bound,
              "retired bytes at most %llu, the bound %llu ((frames in flight + 1) x the spans "
              "a replay rewrites, with their marks)",
              (unsigned long long)c.retiredPeak, (unsigned long long)bound);
    }
    CHECK(rhi_vk_validation_error_count() == 0, "flight: %u validation errors",
          rhi_vk_validation_error_count());
    if (thread) {
        rd_thread_local_stop();
    }
    rd_shutdown();
    return 0;
}

static uint8_t *readScene(uint32_t *w, uint32_t *h)
{
    const size_t cap = (size_t)GS_W * GS_H * 4u * 4u;
    uint8_t *px = malloc(cap);
    if (px && !rd__read_target(rd_target(RD_TARGET_SCENE), px, cap, w, h)) {
        free(px);
        px = NULL;
    }
    return px;
}

static int late(bool inPlace)
{
    RdSettings st = settings(false);
    if (!rd_init(GS_W, GS_H, &st, NULL)) {
        return 77;
    }
    Meshes ms;
    if (!makeMeshes(&ms, 1850.0f)) {
        rd_shutdown();
        return 1;
    }
    rd__arena_reset();
    recordFrame(&ms, false, -1.0f); /* replayed once by rd_end_frame */
    const RdFrame *f = rd__last_frame();
    CHECK(f != NULL, "late: no closed frame");
    if (!f) {
        rd_shutdown();
        return 1;
    }
    (void)rd__replay_frame(f, 0, true); /* from the arena, settled */
    uint32_t w = 0, h = 0, w2 = 0, h2 = 0, w3 = 0, h3 = 0;
    uint8_t *ref = readScene(&w, &h);
    /* the next picture's rewrite, and the picture before's draws after it */
    float qw[1 + VERTS * 3][4];
    quadQw(qw, 2000.0f, 2060.0f, 1010000.0f, kMorph);
    CHECK(rd_update_vu_mesh(ms.morph, (const float (*)[4])qw), "late: the morph");
    rd__arena_late_read(true);
    (void)rd__replay_frame(f, 0, true);
    rd__arena_late_read(false);
    uint8_t *lateRead = readScene(&w2, &h2);
    (void)rd__replay_frame(f, 0, true);
    uint8_t *now = readScene(&w3, &h3);
    RdArenaCounts c;
    rd__arena_counts(&c);
    CHECK(ref && lateRead && now && w == w2 && h == h2 && w == w3 && h == h3 && w && h,
          "late: SCENE not read back");
    if (ref && lateRead && now && w == w2 && h == h2 && w == w3 && h == h3 && w && h) {
        RdNativeGate gl, gn;
        const bool okL = rd_native_gate(lateRead, ref, w, h, w * 4u, &gl);
        const bool okN = rd_native_gate(now, ref, w, h, w * 4u, &gn);
        printf("rd_arena_guard: late%s: %llu draw sources moved; the late read against the "
               "reference picture: %llu of %llu pixels differ, the largest by %u, %s the gate; "
               "the moved shape drawn: %llu differ, %s the gate\n",
               inPlace ? " (in place)" : "", (unsigned long long)c.lateReads,
               (unsigned long long)gl.differ, (unsigned long long)gl.pixels, gl.largest,
               okL && gl.holds ? "inside" : "OUTSIDE", (unsigned long long)gn.differ,
               okN && gn.holds ? "inside" : "OUTSIDE");
        CHECK(c.lateReads > 0, "late: the late read moved no draw (the model did not run)");
        CHECK(okN && !gn.holds, "late: the moved shape is inside the gate (the model shows "
                                "nothing)");
        if (inPlace) {
            CHECK(okL && !gl.holds, "late, in place: the earlier picture's late draws hold the "
                                    "gate (the model does not show the fault)");
        } else {
            CHECK(okL && gl.differ == 0,
                  "late: the earlier picture's draws after the next one's copies differ from "
                  "it in %llu pixels",
                  (unsigned long long)gl.differ);
        }
    }
    free(ref);
    free(lateRead);
    free(now);
    CHECK(rhi_vk_validation_error_count() == 0, "late: %u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    return 0;
}

int main(void)
{
    rd__set_not_implemented_fatal(true);
    const bool inPlace = rd__arena_in_place();
    printf("rd_arena_guard: %s\n",
           inPlace ? "ICO_RD_ARENA_IN_PLACE=1: the old in-place write (the hazard must be seen)"
                   : "a rewrite into a fresh range (the hazard must not be)");
    const int rc = flight(inPlace);
    if (rc == 77) {
        return 77;
    }
    (void)late(inPlace);
    if (failures) {
        printf("rd_arena_guard: %d failure(s)\n", failures);
        return 1;
    }
    printf("rd_arena_guard: ok\n");
    return 0;
}
