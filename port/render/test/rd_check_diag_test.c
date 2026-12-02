/* rd_check_diag_test.c: a failed start-up check's diagnosis (rd_check_diag.c),
 * its CPU part, without a device:
 *   record   nothing recorded while off; on, a replay's passes from its
 *            begin, each key's words, the pipeline id and the DrawCB's
 *            mode words and ALPHA word; a pass's turn (the entry and
 *            pipeline bound) kept beside the given ones; the bound
 *            (RD_CDIAG_PASSES) held; a replay's begin starts from none;
 *   keep     a replay's passes kept in slots 1 and 2, the next replay's not
 *            in them;
 *   compare  two replays alike but the entry a turn took: 0 apart, 0
 *            pipelines bound for two keys; a DrawCB word apart (the alpha
 *            test's) counted and named by its pass; a key's Z write apart
 *            counted; one pipeline id bound for two keys apart counted, not
 *            where they are apart only in the depth and blend words the
 *            device leaves dynamic (rd__key_dynamic_normalise);
 *   words    a pass's words (the entry's name, "(turned)"), the passes'
 *            "; "-joined list cut at its room, the made-again words both
 *            ways and "not run";
 *   origin   how a bound pipeline was made, in a pass's words: "how not
 *            known" for one the cache does not hold, then each kind (alone,
 *            a batch, the background set, the twins' queue) with its batch,
 *            threads and time, no time where it is not known. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "rd_check_diag.h"
#include "rd_internal.h"
#include "shader_consts.h"

static int failures;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

static RdPipeKeyInt key(uint8_t blend, uint8_t zwrite)
{
    RdPipeKeyInt k;
    memset(&k, 0, sizeof(k));
    k.vs = 9;
    k.fs = RD_FS_VU_NP;
    k.gs.program = 1;
    k.gs.blend = blend;
    k.gs.ztst = 2;
    k.gs.zwrite = zwrite;
    k.gs.colorMask = 15;
    return k;
}

static IcoDrawCB drawCB(uint32_t z)
{
    IcoDrawCB cb;
    memset(&cb, 0, sizeof(cb));
    cb.mode[0] = 5u; /* textured, TCC */
    cb.mode[2] = z;
    cb.blend[0] = 0x44u;
    return cb;
}

/* one replay: the opaque pass, the lerp pass (turned where turn), the
   probe; lerpZ the lerp's DrawCB mode.z, lerpWrite its key's Z write */
static void replay(bool turn, uint32_t lerpZ, uint8_t lerpWrite, uint32_t lerpPipe)
{
    rd__cdiag_replay_begin();
    const RdPipeKeyInt k0 = key(RD_BLEND_COUNT, 1), k1 = key(4, lerpWrite),
                       k2 = key(RD_BLEND_COUNT, 0);
    const IcoDrawCB c0 = drawCB(0), c1 = drawCB(lerpZ);
    (void)rd__cdiag_pass(&k0, (RhiPipeline){0x00100001u}, &c0);
    const int i = rd__cdiag_pass(&k1, (RhiPipeline){lerpPipe}, &c1);
    if (turn) {
        RdPipeKeyInt t = k1;
        t.fs = (uint8_t)(RD_FS_VU_NP + 1);
        rd__cdiag_pass_bound(i, &t, (RhiPipeline){0x00100009u});
    }
    (void)rd__cdiag_pass(&k2, (RhiPipeline){0x00100003u}, &c0);
}

int main(void)
{
    char text[4096];

    /* record: off, nothing */
    rd__cdiag_record(false);
    replay(false, 0, 1, 0x00100002u);
    CHECK(rd__cdiag_count(0) == 0u);
    CHECK(!rd__cdiag_recording());

    /* on: the replay's passes, the turn beside the given */
    rd__cdiag_record(true);
    CHECK(rd__cdiag_recording());
    replay(true, 0, 1, 0x00100002u);
    CHECK(rd__cdiag_count(0) == 3u);
    const RdCdiagPass *p = rd__cdiag_get(0, 1);
    CHECK(p != NULL && p->blend == 4u && p->zwrite == 1u && p->ztst == 2u && p->mask == 15u);
    CHECK(p != NULL && p->fs == RD_FS_VU_NP && p->fsOut == RD_FS_VU_NP + 1);
    CHECK(p != NULL && p->pipe == 0x00100002u && p->pipeOut == 0x00100009u);
    CHECK(p != NULL && p->mode[0] == 5u && p->alpha == 0x44u);
    CHECK(rd__cdiag_get(0, 3) == NULL);
    rd__cdiag_keep(1);

    /* without the entries: the same passes, none turned */
    replay(false, 0, 1, 0x00100002u);
    rd__cdiag_keep(2);
    CHECK(rd__cdiag_count(1) == 3u && rd__cdiag_count(2) == 3u);
    CHECK(rd__cdiag_get(1, 1)->pipeOut == 0x00100009u);
    CHECK(rd__cdiag_get(2, 1)->pipeOut == 0x00100002u);
    rd__cdiag_compare_text(1, 2, text, sizeof(text));
    printf("alike: %s\n", text);
    CHECK(strstr(text, "3 and 3 passes, 0 apart in a key's or a DrawCB's words but the entry, 0 "
                       "pipelines bound for two keys") != NULL);

    /* a DrawCB word apart: the lerp's alpha test (mode.z) */
    replay(false, 0x106u, 1, 0x00100002u);
    rd__cdiag_keep(2);
    rd__cdiag_compare_text(1, 2, text, sizeof(text));
    printf("mode.z apart: %s\n", text);
    CHECK(
        strstr(text, "1 apart in a key's or a DrawCB's words but the entry (the first: pass 2)") !=
        NULL);

    /* a key's Z write apart */
    replay(false, 0, 0, 0x00100002u);
    rd__cdiag_keep(2);
    rd__cdiag_compare_text(1, 2, text, sizeof(text));
    CHECK(strstr(text, "1 apart") != NULL);

    /* one pipeline for two keys: the lerp bound with the opaque's id */
    replay(false, 0, 1, 0x00100001u);
    rd__cdiag_keep(2);
    rd__cdiag_compare_text(1, 2, text, sizeof(text));
    printf("one id for two keys: %s\n", text);
    CHECK(strstr(text, "1 pipelines bound for two keys") != NULL);

    /* the bound held; a begin starts from none; slots kept */
    rd__cdiag_replay_begin();
    const RdPipeKeyInt k = key(4, 1);
    const IcoDrawCB cb = drawCB(0);
    int last = 0;
    for (int i = 0; i < RD_CDIAG_PASSES + 5; i++) {
        last = rd__cdiag_pass(&k, (RhiPipeline){1u}, &cb);
    }
    CHECK(last == -1);
    CHECK(rd__cdiag_count(0) == RD_CDIAG_PASSES);
    rd__cdiag_replay_begin();
    CHECK(rd__cdiag_count(0) == 0u && rd__cdiag_count(1) == 3u);
    rd__cdiag_record(false);
    CHECK(rd__cdiag_pass(&k, (RhiPipeline){1u}, &cb) == -1);

    /* words: one pass, the list, its cut */
    rd__cdiag_pass_text(rd__cdiag_get(1, 1), text, sizeof(text));
    printf("pass: %s\n", text);
    CHECK(strstr(text, "vs 9 program 1 blend 4 atst 0 split 0 ztst 2 zwrite 1 mask 15 nodual 0 "
                       "date 0 fba 0 pipeline 0x00100009 (turned) mode 00000005 00000000 00000000 "
                       "00000000 alpha 0x44") != NULL);
    /* the origin: a pipeline the cache does not hold (no device here) */
    CHECK(strstr(text, "alpha 0x44 made how not known") != NULL);
    {
        RdPipeOrigin o;
        CHECK(!rd__pipeline_origin(0x00100009u, &o) && o.how == RD_PIPE_MADE_UNKNOWN &&
              o.ms < 0.0f);
        RdCdiagPass q = *rd__cdiag_get(1, 1);
        q.made = (RdPipeOrigin){RD_PIPE_MADE_BATCH, 4u, 4u, 0u, 0.0f};
        rd__cdiag_pass_text(&q, text, sizeof(text));
        CHECK(strstr(text, "alpha 0x44 made in a batch of 4 on 4 threads in 0.0 ms") != NULL);
        q.made = (RdPipeOrigin){RD_PIPE_MADE_ALONE, 1u, 1u, 0u, 512.7f};
        rd__cdiag_pass_text(&q, text, sizeof(text));
        CHECK(strstr(text, "made alone at its first use in 512.7 ms") != NULL);
        q.made = (RdPipeOrigin){RD_PIPE_MADE_QUEUE, 4u, 7u, 0u, -1.0f};
        rd__cdiag_pass_text(&q, text, sizeof(text));
        CHECK(strstr(text, "made in the twins' queue's batch of 7 on 4 threads") != NULL &&
              strstr(text, "threads in") == NULL);
        q.made = (RdPipeOrigin){RD_PIPE_MADE_BACKGROUND, 1u, 8u, 0u, 3.0f};
        rd__cdiag_pass_text(&q, text, sizeof(text));
        CHECK(strstr(text, "made in the background set's batch of 8 on 1 thread in 3.0 ms") !=
              NULL);
        printf("origin: %s\n", text);
    }
    rd__cdiag_passes_text(1, text, sizeof(text));
    CHECK(strncmp(text, "1: ", 3) == 0 && strstr(text, "; 2: ") != NULL &&
          strstr(text, "; 3: ") != NULL);
    char small[40];
    rd__cdiag_passes_text(1, small, sizeof(small));
    CHECK(strlen(small) < sizeof(small));
    rd__cdiag_passes_text(0, text, sizeof(text));
    CHECK(strcmp(text, "none recorded") == 0);

    rd__cdiag_remade_text(true, true, 9581, 4377600, 40, 12, 0, "the picture with the entries",
                          text, sizeof(text));
    printf("remade: %s\n", text);
    CHECK(strcmp(text,
                 "without the driver's cache: 9581 of 4377600 texels apart from the picture "
                 "with the entries (40 binds turned to 12 pipelines made again, 0 failed)") == 0);
    rd__cdiag_remade_text(false, false, 0, 0, 0, 0, 0, "x", text, sizeof(text));
    CHECK(strcmp(text, "through the driver's cache: not run (a replay or the readback failed)") ==
          0);

    /* dynamic depth and blend (rd__key_dynamic_normalise, lavapipe's and
       most Vulkan devices'): two keys apart in the Z write and the blend
       alone share one pipeline by design, not counted as bound for two keys;
       apart in another word (the program), they are */
    {
        g_rd.dynDepth = g_rd.dynBlend = true;
        RdPipeKeyInt a = key(4, 0), c = key(12, 1), d = key(12, 1);
        a.vs = c.vs = d.vs = RD_VS_VU_PRELIT;
        a.depthFmt = c.depthFmt = d.depthFmt = RHI_FMT_D32F_S8;
        a.colorFmt = c.colorFmt = d.colorFmt = RHI_FMT_RGBA8_UNORM;
        d.gs.program = 2;
        CHECK(rd__key_dynamic_bits(&a) == (RHI_DYN_DEPTH | RHI_DYN_BLEND));
        const IcoDrawCB cb0 = drawCB(0);
        rd__cdiag_record(true);
        rd__cdiag_replay_begin();
        (void)rd__cdiag_pass(&a, (RhiPipeline){0x00100012u}, &cb0);
        (void)rd__cdiag_pass(&c, (RhiPipeline){0x00100012u}, &cb0);
        rd__cdiag_keep(1);
        rd__cdiag_replay_begin();
        (void)rd__cdiag_pass(&a, (RhiPipeline){0x00100012u}, &cb0);
        (void)rd__cdiag_pass(&d, (RhiPipeline){0x00100012u}, &cb0);
        rd__cdiag_keep(2);
        rd__cdiag_compare_text(1, 2, text, sizeof(text));
        printf("dynamic state: %s\n", text);
        CHECK(strstr(text, "1 pipelines bound for two keys") != NULL);
        rd__cdiag_record(false);
        g_rd.dynDepth = g_rd.dynBlend = false;
    }

    if (failures) {
        printf("rd_check_diag_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_check_diag_test: ok\n");
    return 0;
}
