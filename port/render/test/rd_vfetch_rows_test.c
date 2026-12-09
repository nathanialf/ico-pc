/* rd_vfetch_rows_test.c (rd_vfetch_rows, CPU): the rc bench's vertex fetch rows
 * (port/render/rd_vfetch_rows.h; docs/port/ANDROID_DIAGNOSTICS_BENCH.md "The vertex fetch rows"):
 *   the rows' names: each under 96 bytes (RdBenchVariant.name), distinct, beginning
 *     "vfetch <letter>: " with the letters a to f in the rows' order;
 *   the scene: the triangles split into the draws whole (about 34k triangles, 290 draws), every
 *     word of every triangle the bits of a finite float of sign 0 (so no OR of them is all ones,
 *     vfetch_probe.hlsl's liveness test, and the attribute forms carry them unchanged), the
 *     verdict word's flags 0 (every triangle drawn), the triangles covering the target once (their
 *     areas add up to the whole, each inside it);
 *   the picture hash: FNV-1a over 32-bit words (a known value, and a word changed changes it);
 *   the ranking line: none without a vfetch row; with rows a, b and e timed, least GPU time first,
 *     each against the baseline and against a, and the picture check's count (none read here).
 * Exits 1 on the first failure, naming it. */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../platform/bench_plan.h"
#include "rd_vfetch_rows.h"

static int s_fail;

static void check(bool ok, const char *what)
{
    if (!ok) {
        fprintf(stderr, "rd_vfetch_rows_test: FAILED: %s\n", what);
        s_fail++;
    }
}

static float u2f(uint32_t u)
{
    float f;
    memcpy(&f, &u, sizeof(f));
    return f;
}

int main(void)
{
    for (int k = 0; k < RD_VF_ROWS; k++) {
        const char *n = rd__vf_name(k);
        char head[16];
        snprintf(head, sizeof(head), "vfetch %c: ", 'a' + k);
        check(strlen(n) > strlen(head) && strlen(n) < 96, "a name's length");
        check(strncmp(n, head, strlen(head)) == 0, "a name's head");
        for (int j = 0; j < k; j++) {
            check(strcmp(n, rd__vf_name(j)) != 0, "names distinct");
        }
    }
    check(rd__vf_name(RD_VF_ROWS)[0] == '\0' && rd__vf_name(-1)[0] == '\0', "past the rows");
    check(RD_VF_TRIS_DRAW * RD_VF_DRAWS == RD_VF_TRIS, "the draws hold every triangle");
    check(RD_VF_TRIS >= 34000u && RD_VF_TRIS <= 35000u && RD_VF_DRAWS == 290u, "the title's size");
    double area = 0.0;
    bool words = true, inside = true, drawn = true;
    for (uint32_t t = 0; t < RD_VF_TRIS; t++) {
        uint32_t w[RD_VF_WORDS][4];
        rd__vf_tri_words(t, w);
        drawn = drawn && (w[0][0] & 1u) == 0u;
        for (uint32_t i = 0; i < RD_VF_WORDS; i++) {
            for (uint32_t c = 0; c < 4u; c++) {
                const float f = u2f(w[i][c]);
                words = words && (w[i][c] >> 31) == 0u && isfinite(f);
            }
        }
        float x[3], y[3];
        for (uint32_t k = 0; k < 3u; k++) {
            x[k] = u2f(w[1u + k * 3u][0]);
            y[k] = u2f(w[1u + k * 3u][1]);
            inside = inside && x[k] >= 0.0f && x[k] <= 1.0f && y[k] >= 0.0f && y[k] <= 1.0f;
        }
        area +=
            fabs((double)(x[1] - x[0]) * (y[2] - y[0]) - (double)(x[2] - x[0]) * (y[1] - y[0])) /
            2.0;
    }
    check(words, "every word a finite float's bits of sign 0");
    check(drawn, "every triangle drawn (the verdict's flag clear)");
    check(inside, "every corner inside the target");
    check(fabs(area - 1.0) < 1e-4, "the triangles cover the target once");
    const uint32_t hw[3] = {1u, 2u, 3u};
    const uint64_t h = rd__vf_hash_words(hw, 3);
    const uint32_t hw2[3] = {1u, 2u, 4u};
    check(rd__vf_hash_words(NULL, 0) == 1469598103934665603ull, "the empty hash");
    check(h != rd__vf_hash_words(hw2, 3), "a word changed changes the hash");
    /* the ranking line */
    static IcoBenchRun run;
    static IcoBenchResult res[4];
    char line[1024];
    memset(&run, 0, sizeof(run));
    memset(res, 0, sizeof(res));
    run.frame = 2;
    run.nVariants = 1;
    snprintf(run.info[0].name, sizeof(run.info[0].name), "baseline");
    check(rd__vf_rank_line(line, sizeof(line), &run, res) == 0 && line[0] == '\0',
          "no line without a vfetch row");
    run.nVariants = 4;
    snprintf(run.info[1].name, sizeof(run.info[1].name), "%s", rd__vf_name(RD_VF_GATHER));
    snprintf(run.info[2].name, sizeof(run.info[2].name), "%s", rd__vf_name(RD_VF_ATTR));
    snprintf(run.info[3].name, sizeof(run.info[3].name), "%s", rd__vf_name(RD_VF_DEAD));
    const double gpu[4] = {30.0, 37.5, 33.0, 33.25};
    for (int i = 0; i < 4; i++) {
        res[i].ran = 12;
        res[i].gpu.median = gpu[i];
        res[i].gpu.n = 12;
        res[i].pic.median = gpu[i] + 1.0;
    }
    check(rd__vf_rank_line(line, sizeof(line), &run, res) > 0, "a line with the rows");
    const char *want = "bench: frame 2 | vfetch: the rows by GPU time (the whole picture's stamps) "
                       "a picture (median; the baseline 30.00 ms), least first: a 33.00 ms (+3.00 "
                       "over the baseline), e 33.25 ms (+3.25 over the baseline, +0.25 over a), b "
                       "37.50 ms (+7.50 over the baseline, +4.50 over a) | pictures: 0 the same as "
                       "row a's, 0 differing, 3 not read | ";
    check(strncmp(line, want, strlen(want)) == 0, "the ranking line");
    if (strncmp(line, want, strlen(want)) != 0) {
        fprintf(stderr, "got:  %s\nwant: %s\n", line, want);
    }
    if (s_fail) {
        return 1;
    }
    printf("rd_vfetch_rows_test: ok (%u triangles in %u draws, %d rows)\n", RD_VF_TRIS, RD_VF_DRAWS,
           RD_VF_ROWS);
    return 0;
}
