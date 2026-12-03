/* rd_vtx_pos_test.c: the native draw's position-only stream and its grids'
 * shared vertices (port/render/rd_vtx_pos.c, rd_vtx_pos_lay.c; rd_vtx_pos.h
 * says what and why).  Pure: no device.
 *
 *   rd_vtx_pos_test   (ctest rd_vtx_pos: ICO_RD_NATIVE_DRAW=1;
 *                      rd_vtx_pos_off: and ICO_RD_VTX_POS=0)
 *
 *   p1  the layouts: 1 qword a prelit or lit vertex, 2 a skinned one, none
 *       for any other; the stream at the qword after the lists
 *   p2  the copy: every vertex's position qword (and a skinned vertex's
 *       weight qword) the stream's own words, bit for bit, read where the
 *       shader reads it (vu_common.hlsli VU_POS_QW, VU_WT_QW: vu_rec.z +
 *       v * vu_rec.y, the weights one qword on); the sabotage moves every
 *       position one vertex on and keeps the weights
 *   p3  the grids' shared list: for strips of 3 to 9 vertices, every value
 *       a multiple of 4, the smallest 8 (the own list's), none a filler,
 *       each value naming its corner's own vertex (vu_native_grid_vs: v =
 *       kick - 2 + corner), vpb distinct values a strip of its 3 (vpb - 2),
 *       the largest rd_vtx_pos_grid_hi; the sabotage names a neighbour in
 *       the same strip
 *   p4  the place: the stream read through the bound range only where the
 *       stream's group binds the whole buffer (rd_replay_vu.c vuGroup: in
 *       range, at a qword) and the copy lies inside that range, cut to the
 *       device's largest storage range
 *   p5  a mesh record: considered once (asked: made, its device copy marked
 *       for the upload; off: none), rd__mesh_index_bytes the lists and the
 *       stream at the next qword, rd__mesh_write_indices writing the lists
 *       then the copy, the ring's estimate covering it; a native draw
 *       without a device copy reads the whole vertex (vu_rec.x..z 0), and
 *       the counts' text
 *   p6  the decision: under ICO_RD_NATIVE_DRAW=1 asked and on, the bench's
 *       force off and back; under ICO_RD_VTX_POS=0 off */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_vtx_pos.h"
#include "rd_vu_share.h"
#include "shader_consts.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* a stream of nv vertices of qpv qwords, every word distinct (a skinned
   vertex's weight qword with two integer lanes, as the VIF unpacks them) */
static float (*stream(uint32_t nv, uint32_t qpv))[4]
{
    float (*s)[4] = calloc((size_t)nv * qpv, 16);
    for (uint32_t v = 0; v < nv; v++) {
        for (uint32_t q = 0; q < qpv; q++) {
            for (uint32_t l = 0; l < 4u; l++) {
                s[(size_t)v * qpv + q][l] = (float)(v * 1000u + q * 10u + l) + 0.25f;
            }
        }
        if (qpv == 5u) {
            const uint32_t addr[2] = {16u + 4u * (v % 7u), 20u + 4u * (v % 5u)};
            memcpy(&s[(size_t)v * qpv + 2u][0], &addr[0], 4);
            memcpy(&s[(size_t)v * qpv + 2u][2], &addr[1], 4);
        }
    }
    return s;
}

static void p1(void)
{
    CHECK(rd_vtx_pos_qw_of(3u) == 1u && rd_vtx_pos_qw_of(4u) == 1u && rd_vtx_pos_qw_of(5u) == 2u,
          "p1: the layouts' qwords");
    CHECK(rd_vtx_pos_qw_of(2u) == 0u && rd_vtx_pos_qw_of(6u) == 0u && rd_vtx_pos_qw_of(0u) == 0u,
          "p1: another layout has a stream");
    CHECK(rd_vtx_pos_at(0u) == 0u && rd_vtx_pos_at(12u) == 16u && rd_vtx_pos_at(16u) == 16u &&
              rd_vtx_pos_at(20u) == 32u,
          "p1: the stream's place after the lists");
    CHECK(rd_vtx_pos_bytes(10u, 1u) == 160u && rd_vtx_pos_bytes(10u, 2u) == 320u,
          "p1: the stream's bytes");
}

/* the shader's reads (vu_common.hlsli VU_POS_QW, VU_WT_QW) of a buffer bound
   from qword 0 whose copy starts at qword base */
static void p2(void)
{
    static const uint32_t layouts[] = {3u, 4u, 5u};
    for (size_t li = 0; li < 3u; li++) {
        const uint32_t qpv = layouts[li], nv = 37u, pq = rd_vtx_pos_qw_of(qpv);
        float (*s)[4] = stream(nv, qpv);
        /* the bound range: 5 qwords before the copy, the copy, 3 after */
        const uint32_t base = 5u;
        float (*buf)[4] = calloc((size_t)base + nv * pq + 3u, 16);
        rd_vtx_pos_fill((const float (*)[4])s, nv, qpv, pq, false, buf + base);
        const uint32_t recY = pq, recZ = base;
        for (uint32_t v = 0; v < nv; v++) {
            const uint32_t at = recZ + v * recY;
            CHECK(memcmp(buf[at], s[(size_t)v * qpv], 16) == 0,
                  "p2: layout %u: vertex %u's position not the stream's words", qpv, v);
            if (qpv == 5u) {
                CHECK(memcmp(buf[at + 1u], s[(size_t)v * qpv + 2u], 16) == 0,
                      "p2: vertex %u's weight qword not the stream's words", v);
            }
        }
        CHECK(buf[0][0] == 0.0f && buf[base + nv * pq][0] == 0.0f,
              "p2: layout %u: a write outside the copy", qpv);
        /* the sabotage: each position one vertex on, the weights kept */
        rd_vtx_pos_fill((const float (*)[4])s, nv, qpv, pq, true, buf + base);
        uint32_t moved = 0;
        for (uint32_t v = 0; v < nv; v++) {
            const uint32_t from = v + 1u < nv ? v + 1u : 0u;
            moved += memcmp(buf[base + v * pq], s[(size_t)from * qpv], 16) == 0 ? 1u : 0u;
            if (qpv == 5u) {
                CHECK(memcmp(buf[base + v * 2u + 1u], s[(size_t)v * qpv + 2u], 16) == 0,
                      "p2: the sabotage moved vertex %u's weights", v);
            }
        }
        CHECK(moved == nv, "p2: layout %u: the sabotage moved %u of %u positions", qpv, moved, nv);
        free(buf);
        free(s);
    }
}

static void p3(void)
{
    for (uint32_t vpb = 3u; vpb <= 9u; vpb++) {
        for (uint32_t nb = 1u; nb <= 4u; nb++) {
            const uint32_t ni = nb * (vpb - 2u) * 3u;
            uint32_t *l = malloc((size_t)ni * 4u);
            rd_vtx_pos_grid_list(nb, vpb, false, l);
            uint32_t lo = UINT32_MAX, hi = 0, distinct = 0, bad = 0;
            uint8_t *seen = calloc((size_t)nb * vpb + 8u, 1);
            uint32_t k = 0;
            for (uint32_t b = 0; b < nb; b++) {
                for (uint32_t v = 2; v < vpb; v++) {
                    for (uint32_t c = 0; c < 3u; c++, k++) {
                        const uint32_t x = l[k];
                        lo = x < lo ? x : lo;
                        hi = x > hi ? x : hi;
                        /* the shader's vertex: kick - 2 + corner */
                        const uint32_t vert = (x >> 2) - 2u + (x & 3u);
                        bad += (x & 3u) != 0u || vert != b * vpb + v - 2u + c ? 1u : 0u;
                        if (vert < nb * vpb && !seen[vert]) {
                            seen[vert] = 1;
                            distinct++;
                        }
                        /* the own list's corner names the same vertex */
                        const uint32_t own = ICO_VU_INDEX(b * vpb + v, c);
                        bad += ((own >> 2) - 2u + (own & 3u)) != vert ? 1u : 0u;
                    }
                }
            }
            CHECK(bad == 0u, "p3: vpb %u, %u strips: %u values off their corner's vertex", vpb, nb,
                  bad);
            CHECK(lo == ICO_VU_INDEX(2u, 0u) && lo % 4u == 0u,
                  "p3: vpb %u: the smallest value %u (the own list's 8)", vpb, lo);
            CHECK(hi == rd_vtx_pos_grid_hi(nb, vpb), "p3: vpb %u: the largest %u, said %u", vpb, hi,
                  rd_vtx_pos_grid_hi(nb, vpb));
            CHECK(distinct == nb * vpb, "p3: vpb %u, %u strips: %u distinct of %u vertices", vpb,
                  nb, distinct, nb * vpb);
            /* the sabotage: a neighbour of the same strip wherever one is */
            rd_vtx_pos_grid_list(nb, vpb, true, l);
            uint32_t other = 0, out = 0;
            k = 0;
            for (uint32_t b = 0; b < nb; b++) {
                for (uint32_t v = 2; v < vpb; v++) {
                    for (uint32_t c = 0; c < 3u; c++, k++) {
                        const uint32_t vert = (l[k] >> 2) - 2u;
                        other += vert != b * vpb + v - 2u + c ? 1u : 0u;
                        out += vert / vpb != b ? 1u : 0u;
                    }
                }
            }
            CHECK(other > 0u && out == 0u,
                  "p3: vpb %u: the sabotage moved %u values, %u out of their strip", vpb, other,
                  out);
            free(seen);
            free(l);
        }
    }
}

static void p4(void)
{
    uint32_t qw = 7;
    /* the whole buffer bound (no device limit), the copy inside it */
    CHECK(rd_vtx_pos_place(1u << 20, 0u, 4096u, 960u, 8192u, 320u, &qw) && qw == 512u,
          "p4: a copy in the bound range: qword %u", qw);
    /* cut to the device's range: the copy past it */
    CHECK(!rd_vtx_pos_place(1u << 20, 65536u, 4096u, 960u, 65536u, 16u, &qw) && qw == 0u,
          "p4: a copy past the device's storage range taken");
    CHECK(rd_vtx_pos_place(1u << 20, 65536u, 4096u, 960u, 65520u, 16u, &qw) && qw == 4095u,
          "p4: a copy at the range's end not taken (qword %u)", qw);
    /* the stream itself past the range: vuGroup binds its range alone */
    CHECK(!rd_vtx_pos_place(1u << 20, 65536u, 70000u, 960u, 8192u, 16u, &qw),
          "p4: the stream bound alone, the copy taken");
    /* the stream or the copy off a qword */
    CHECK(!rd_vtx_pos_place(1u << 20, 0u, 4104u, 960u, 8192u, 16u, &qw) &&
              !rd_vtx_pos_place(1u << 20, 0u, 4096u, 960u, 8200u, 16u, &qw),
          "p4: a place off a qword taken");
    CHECK(!rd_vtx_pos_place(1u << 20, 0u, 4096u, 960u, 8192u, 0u, &qw), "p4: an empty copy taken");
}

static RdMeshRec *mesh(uint32_t qpv, uint32_t nv)
{
    RdMeshRec *m = calloc(1, sizeof(*m));
    m->vu = 1;
    m->live = 1;
    m->qwPerVertex = qpv;
    m->vertexCount = nv;
    m->stream = stream(nv, qpv);
    m->indexCount = (nv - 2u) * 3u;
    m->index = malloc((size_t)m->indexCount * 4u);
    for (uint32_t k = 2; k < nv; k++) {
        for (uint32_t c = 0; c < 3u; c++) {
            m->index[(k - 2u) * 3u + c] = ICO_VU_INDEX(k, c);
        }
    }
    return m;
}

static void meshFree(RdMeshRec *m)
{
    free(m->stream);
    free(m->index);
    free(m);
}

static void p5(bool asked)
{
    static const uint32_t layouts[] = {3u, 4u, 5u, 2u};
    for (size_t li = 0; li < 4u; li++) {
        const uint32_t qpv = layouts[li];
        RdMeshRec *m = mesh(qpv, 11u);
        const uint64_t lists = rd__mesh_list_bytes(m);
        CHECK(lists == 9u * 3u * 4u && rd__mesh_index_bytes(m) == lists,
              "p5: layout %u: %llu bytes before the stream", qpv,
              (unsigned long long)rd__mesh_index_bytes(m));
        const uint64_t ring0 = rd__vtx_pos_ring_bytes(m);
        m->gpuChunk = 1; /* a device copy made before: marked for the upload */
        rd__vtx_pos_consider(m);
        const uint32_t pq = rd_vtx_pos_qw_of(qpv);
        const uint32_t want = asked ? pq : 0u;
        CHECK(m->posTried == (asked ? 1u : 0u) && m->posQw == want,
              "p5: layout %u: tried %u, %u qwords (want %u)", qpv, m->posTried, m->posQw, want);
        CHECK(!want || (m->gpuDirty && m->gpuIndexDirty),
              "p5: layout %u: the device copy not marked for the upload", qpv);
        const uint64_t ib = rd__mesh_index_bytes(m);
        const uint64_t at = rd_vtx_pos_at(lists);
        CHECK(ib == (want ? at + rd_vtx_pos_bytes(11u, want) : lists),
              "p5: layout %u: %llu bytes with the stream", qpv, (unsigned long long)ib);
        /* the estimate made before the upload covers what it writes */
        CHECK(ring0 >= ib - lists,
              "p5: layout %u: the ring's estimate %llu below the stream's %llu", qpv,
              (unsigned long long)ring0, (unsigned long long)(ib - lists));
        uint8_t *dst = calloc((size_t)ib + 16u, 1);
        memset(dst, 0xA5, (size_t)ib + 16u);
        rd__mesh_write_indices(m, dst);
        CHECK(memcmp(dst, m->index, (size_t)lists) == 0, "p5: layout %u: the lists not first", qpv);
        CHECK(dst[ib] == 0xA5u, "p5: layout %u: a write past the bytes counted", qpv);
        if (want) {
            float (*copy)[4] = (float (*)[4])(void *)(dst + at);
            uint32_t same = 0;
            for (uint32_t v = 0; v < 11u; v++) {
                same += memcmp(copy[v * want], m->stream[(size_t)v * qpv], 16) == 0 ? 1u : 0u;
            }
            CHECK(same == 11u, "p5: layout %u: %u of 11 positions the stream's", qpv, same);
        }
        free(dst);
        /* consider again: once a mesh */
        m->posQw = 0;
        rd__vtx_pos_consider(m);
        CHECK(m->posQw == 0u, "p5: layout %u: considered twice", qpv);
        m->posQw = (uint8_t)want;
        /* a native draw of it from its device copy (chunk 1 as the arena
           would hold it, no device: the buffer's id 0 and no storage
           limit): the copy named where it is on */
        IcoVuCB vcb;
        memset(&vcb, 0x5A, sizeof(vcb));
        m->gpuChunk = 1;
        m->gpuDirty = m->gpuIndexDirty = 0;
        m->gpuOff = 4096u;
        m->gpuStreamSpan = rd_vtx_pos_at((uint64_t)11u * qpv * 16u);
        m->gpuIndexOff = m->gpuOff + m->gpuStreamSpan;
        m->gpuIndexBytes = ib;
        rd__vtx_pos_draw(m, rd__mesh_gpu_buffer(1u).id, 1u << 20, m->gpuOff, 11u * qpv * 16u, 27u,
                         &vcb);
        const uint32_t wantZ = want ? (uint32_t)((m->gpuIndexOff + at) / 16u) : 0u;
        CHECK(vcb.rec[0] == 0u && vcb.rec[1] == want && vcb.rec[2] == wantZ &&
                  vcb.rec[3] == 0x5A5A5A5Au,
              "p5: layout %u: a draw from its copy: words %u %u %u (want 0 %u %u)", qpv, vcb.rec[0],
              vcb.rec[1], vcb.rec[2], want, wantZ);
        /* the copy written again with the stream but not yet uploaded: the
           whole vertex */
        memset(&vcb, 0x5A, sizeof(vcb));
        m->gpuDirty = 1;
        rd__vtx_pos_draw(m, rd__mesh_gpu_buffer(1u).id, 1u << 20, m->gpuOff, 11u * qpv * 16u, 27u,
                         &vcb);
        CHECK(vcb.rec[1] == 0u, "p5: layout %u: a draw of a copy being written named it", qpv);
        m->gpuDirty = 0;
        /* a native draw of it with no device copy: the whole vertex */
        memset(&vcb, 0x5A, sizeof(vcb));
        m->gpuChunk = 0;
        rd__vtx_pos_draw(m, 1u, 1u << 20, 0u, 11u * qpv * 16u, 27u, &vcb);
        CHECK(vcb.rec[0] == 0u && vcb.rec[1] == 0u && vcb.rec[2] == 0u && vcb.rec[3] == 0x5A5A5A5Au,
              "p5: layout %u: the words of a draw without a copy (%08x %08x %08x %08x)", qpv,
              vcb.rec[0], vcb.rec[1], vcb.rec[2], vcb.rec[3]);
        /* a grid's draw: no mesh, the words 0 */
        memset(&vcb, 0x5A, sizeof(vcb));
        rd__vtx_pos_draw(NULL, 1u, 1u << 20, 0u, 64u, 12u, &vcb);
        CHECK(vcb.rec[1] == 0u, "p5: a grid's draw named a position stream");
        meshFree(m);
    }
    rd__vtx_pos_grid_drawn(24u, 12u);
    char text[1024];
    const int w = rd__vtx_pos_text(text, sizeof(text), 1u);
    printf("p5: %s\n", text);
    CHECK(w > 0 && (size_t)w < sizeof(text), "p5: the text's length %d", w);
    /* three draws a layout of 27 invocations each (prelit 48, lit 64,
       skinned 80, the grid's layout 32 bytes a vertex): asked, the draw
       from the copy of prelit, lit and skinned through the stream (16, 16,
       32 bytes a vertex), the other nine whole; else all twelve whole */
    const char *want = asked ? "3 draws through the position stream (81 vertex invocations), 9 "
                               "read the whole vertex (0 off, 9 without a stream, 0 past the "
                               "bound range; 243 vertex invocations): the position stage's "
                               "reads 14688 bytes a picture, 18144 through the whole vertex"
                             : "0 draws through the position stream (0 vertex invocations), 12 "
                               "read the whole vertex (12 off, 0 without a stream, 0 past the "
                               "bound range; 324 vertex invocations): the position stage's "
                               "reads 18144 bytes a picture, 18144 through the whole vertex";
    CHECK(strstr(text, want) != NULL, "p5: the counts, want \"%s\"", want);
    CHECK(strstr(text, "1 grid draws through shared values, 12 vertex invocations of 24 index "
                       "values") != NULL,
          "p5: the grid's draw not counted");
    rd__vtx_pos_reset();
    (void)rd__vtx_pos_text(text, sizeof(text), 1u);
    CHECK(strstr(text, ": 0 draws through the position stream") != NULL, "p5: not reset");
}

static void p6(bool asked)
{
    CHECK(rd__vtx_pos_asked() == asked, "p6: asked %d, want %d", (int)rd__vtx_pos_asked(),
          (int)asked);
    CHECK(rd__vtx_pos_on() == asked, "p6: on %d", (int)rd__vtx_pos_on());
    const int before = rd__vtx_pos_force(0);
    CHECK(before == -1 && !rd__vtx_pos_on(), "p6: the bench's force did not turn them off");
    (void)rd__vtx_pos_force(before);
    CHECK(rd__vtx_pos_on() == asked, "p6: the force not undone");
    CHECK(!rd__vtx_pos_sabotaged(), "p6: sabotaged without a word");
    CHECK(rd__vtx_pos_grid_ring_bytes(4u, 10u) == (asked ? 4u * 8u * 12u + 16u : 0u),
          "p6: the grid's ring bytes %llu",
          (unsigned long long)rd__vtx_pos_grid_ring_bytes(4u, 10u));
}

int main(void)
{
    const char *w = getenv("ICO_RD_VTX_POS");
    /* asked wherever the native draw is not off: its tests' word (1, count,
       held) or, without one, the build's default (on in every build) */
    const char *n = getenv("ICO_RD_NATIVE_DRAW");
    const bool nativeOn =
        n == NULL || strcmp(n, "1") == 0 || strcmp(n, "count") == 0 || strcmp(n, "held") == 0;
    const bool asked = nativeOn && !(w && (strcmp(w, "0") == 0 || strcmp(w, "off") == 0));
    p1();
    p2();
    p3();
    p4();
    p6(asked);
    p5(asked);
    printf("rd_vtx_pos_test: %s (%s)\n", s_fail ? "FAILED" : "ok", asked ? "asked" : "not asked");
    return s_fail ? 1 : 0;
}
