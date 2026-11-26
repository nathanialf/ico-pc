/* rd_perf_split_test.c: the 10 s block's split lines (rd_perf_split.h), word
 * for word from made-up records and pieces of the boat scene's shape:
 *   - the VU pre-pass's end at the compute stage: three records read against
 *     the replay before (two ended before it, one after), one without the
 *     stamp and one without GPU times left out; no record: no line;
 *   - the shadow levels by pass: two timed replays, one with the levels'
 *     six passes (each level's step and tent, one tent's stamp missing: the
 *     pass counted, no time) and the count's check on SHADOW0 (no part: not
 *     a level's pass); a block without the levels: no line;
 *   - the stores by class and target: the stretch before list 0, list 0's
 *     SCENE in both replays, the shadow levels' SHADOW0, a piece storing
 *     nothing left out, the largest first; more entries than kept: named
 *     in the whole; no timed replay: no line;
 *   - the reset.
 * CPU only. */
#include <stdio.h>
#include <string.h>

#include "rd_perf_split.h"

static int fails;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static void text_is(const char *got, const char *want, int line)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL line %d:\n got  %s\n want %s\n", line, got, want);
        fails++;
    }
}

/* rd_perf_pass_label's words on a tile-based GPU (rd_perf.c) */
static int label(const RdPerfPass *p, char *buf, size_t n)
{
    if (p->kind == RD_PERF_PASS_RENDER) {
        return snprintf(buf, n, "list %d", (int)p->list);
    }
    return snprintf(buf, n, "%s", p->kind == RD_PERF_PASS_UPLOAD ? "before list 0" : "other");
}

/* rd_perf_target_name's words (rd_core.c) */
static const char *targetName(int code)
{
    switch (code) {
    case RD_TARGET_SCENE:
        return "SCENE";
    case RD_TARGET_SHADOW0:
        return "SHADOW0";
    case RD_TARGET_SHADOW1:
        return "SHADOW1";
    case RD_TARGET_SHADOW2:
        return "SHADOW2";
    default:
        return "none";
    }
}

static RdPerfPass piece(int kind, int list, int target, int sub, float gpuUs, uint32_t colorKB,
                        uint32_t depthKB)
{
    RdPerfPass p;
    memset(&p, 0, sizeof p);
    p.kind = (uint8_t)kind;
    p.list = (int8_t)list;
    p.post = -1;
    p.target = (uint8_t)target;
    p.sub = (uint8_t)sub;
    p.gpuUs = gpuUs;
    p.colorStoreKB = colorKB;
    p.depthStoreKB = depthKB;
    return p;
}

static void test_stage(void)
{
    RdPerfSplit s;
    char line[1024];
    rd_perf_split_reset(&s);
    CHECK(rd_perf_split_stage_text(&s, line, sizeof line) == 0 && line[0] == '\0');

    static const struct {
        uint8_t gpu, stage;
        int64_t leadNs;
    } k[] = {
        {1, 1, 1500000},  /* ended 1.5 ms before the replay before ended */
        {1, 1, 500000},   /* 0.5 ms before */
        {1, 1, -2000000}, /* 2 ms after: held behind it */
        {1, 0, 9000000},  /* no stamp (another backend, the record not by compute) */
        {0, 1, 9000000},  /* no GPU times */
    };

    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        RdPerfRecord r;
        memset(&r, 0, sizeof r);
        r.gpuValid = k[i].gpu;
        r.gpuStageValid = k[i].stage;
        r.gpuStageLeadNs = k[i].leadNs;
        rd_perf_split_record(&s, &r);
    }
    CHECK(s.stageN == 3 && s.stageBefore == 2);
    CHECK(rd_perf_split_stage_text(&s, line, sizeof line) > 0);
    text_is(line,
            "VU pre-pass: the record of 2 of 3 replays ended before the one before ended (its end "
            "stamped at the compute stage, by 1.00 ms on average where it did; a driver that "
            "writes that stamp at the pipeline's end reads 0 of 3)",
            __LINE__);
    /* none ended before */
    rd_perf_split_reset(&s);
    {
        RdPerfRecord r;
        memset(&r, 0, sizeof r);
        r.gpuValid = 1;
        r.gpuStageValid = 1;
        r.gpuStageLeadNs = -100000;
        rd_perf_split_record(&s, &r);
    }
    (void)rd_perf_split_stage_text(&s, line, sizeof line);
    text_is(line,
            "VU pre-pass: the record of 0 of 1 replays ended before the one before ended (its end "
            "stamped at the compute stage; a driver that writes that stamp at the pipeline's end "
            "reads 0 of 1)",
            __LINE__);
}

static void test_pieces(void)
{
    RdPerfSplit s;
    char line[2048];
    rd_perf_split_reset(&s);
    CHECK(rd_perf_split_shadow_text(&s, line, sizeof line) == 0 && line[0] == '\0');
    CHECK(rd_perf_split_store_text(&s, targetName, line, sizeof line) == 0 && line[0] == '\0');
    const RdPerfPass a[] = {
        piece(RD_PERF_PASS_UPLOAD, -1, RD_PERF_TARGET_NONE, 0, 500.0f, 15360, 0),
        piece(RD_PERF_PASS_RENDER, 0, RD_TARGET_SCENE, 0, 4000.0f, 10240, 12288),
        piece(RD_PERF_PASS_RENDER, 3, RD_TARGET_SHADOW0, RD_PERF_SUB_SR_STEP, 1200.0f, 1024, 0),
        /* the count's check on SHADOW0: no part, not a level's pass */
        piece(RD_PERF_PASS_RENDER, 3, RD_TARGET_SHADOW0, RD_PERF_SUB_NONE, 9000.0f, 0, 0),
        piece(RD_PERF_PASS_RENDER, 3, RD_TARGET_SHADOW1, RD_PERF_SUB_SR_STEP, 200.0f, 0, 0),
        piece(RD_PERF_PASS_RENDER, 3, RD_TARGET_SHADOW2, RD_PERF_SUB_SR_STEP, 100.0f, 0, 0),
        piece(RD_PERF_PASS_RENDER, 3, RD_TARGET_SHADOW0, RD_PERF_SUB_SR_TENT, 2000.0f, 1024, 0),
        piece(RD_PERF_PASS_RENDER, 3, RD_TARGET_SHADOW1, RD_PERF_SUB_SR_TENT, 500.0f, 0, 0),
        /* its stamp missing: counted, no time */
        piece(RD_PERF_PASS_RENDER, 3, RD_TARGET_SHADOW2, RD_PERF_SUB_SR_TENT, -1.0f, 0, 0),
    };
    const RdPerfPass b[] = {
        piece(RD_PERF_PASS_RENDER, 0, RD_TARGET_SCENE, 0, 4000.0f, 10240, 12288),
    };
    rd_perf_split_pieces(&s, a, sizeof a / sizeof a[0], label);
    rd_perf_split_pieces(&s, b, sizeof b / sizeof b[0], label);
    rd_perf_split_pieces(&s, b, 0, label); /* no pieces: no timed replay */
    CHECK(s.timed == 2 && s.srTimed == 1 && s.storeN == 3);
    CHECK(rd_perf_split_shadow_text(&s, line, sizeof line) > 0);
    text_is(line,
            "shadow levels a picture (2 timed replays, 1 with the levels; GPU ms, each pass timed "
            "apart): SHADOW0 step 0.60 ms, tent 1.00 ms; SHADOW1 step 0.10 ms, tent 0.25 ms; "
            "SHADOW2 step 0.05 ms, tent 0.00 ms; all 2.00 ms in 3.0 passes",
            __LINE__);
    CHECK(rd_perf_split_store_text(&s, targetName, line, sizeof line) > 0);
    text_is(line,
            "stores a picture by target (2 timed replays; MB of colour/depth each piece's render "
            "passes stored, by its class and colour target, the largest first): list 0 SCENE "
            "10.0/12.0, before list 0 7.5/0.0, list 3 SHADOW0 1.0/0.0 (3 of 3; all 18.5/12.0 MB)",
            __LINE__);

    /* a block without the levels: no shadow line, the stores still */
    rd_perf_split_reset(&s);
    rd_perf_split_pieces(&s, b, 1, label);
    CHECK(rd_perf_split_shadow_text(&s, line, sizeof line) == 0 && line[0] == '\0');
    (void)rd_perf_split_store_text(&s, targetName, line, sizeof line);
    text_is(line,
            "stores a picture by target (1 timed replays; MB of colour/depth each piece's render "
            "passes stored, by its class and colour target, the largest first): list 0 SCENE "
            "10.0/12.0 (1 of 1; all 10.0/12.0 MB)",
            __LINE__);

    /* more entries than kept: the first RD_PERF_SPLIT_STORES, every piece in
       the whole */
    rd_perf_split_reset(&s);
    RdPerfPass many[RD_PERF_SPLIT_STORES + 6];
    for (int i = 0; i < RD_PERF_SPLIT_STORES + 6; i++) {
        many[i] = piece(RD_PERF_PASS_RENDER, i, RD_TARGET_SCENE, 0, 10.0f, 1024, 0);
    }
    many[RD_PERF_SPLIT_STORES + 5].colorStoreKB = 4096; /* not kept, in the whole */
    rd_perf_split_pieces(&s, many, RD_PERF_SPLIT_STORES + 6, label);
    CHECK(s.storeN == RD_PERF_SPLIT_STORES);
    (void)rd_perf_split_store_text(&s, targetName, line, sizeof line);
    CHECK(strstr(line, ": list 0 SCENE 1.0/0.0, list 1 SCENE 1.0/0.0, ") != NULL);
    CHECK(strstr(line, " (8 of 64 kept, more summed in the whole; all 73.0/0.0 MB)") != NULL);
    rd_perf_split_reset(&s);
    CHECK(s.timed == 0 && s.storeN == 0 && s.stageN == 0);
}

int main(void)
{
    test_stage();
    test_pieces();
    if (fails == 0) {
        printf("rd_perf_split: ok\n");
    }
    return fails ? 1 : 0;
}
