/* rd_cpu_phase_test.c: the render thread's CPU phases (rd_cpu_phase.c), CPU
 * only.
 *
 *   1. two pictures of one frame: the first with two marks and the hash's,
 *      the look-ups counted; the second a start and its end: two pictures,
 *      one tick, one hashed, 4 + 2 clock reads, the look-ups folded once and
 *      g_rdCpu emptied, every phase's time non-negative; taken again: empty;
 *   2. the line's words from a made-up window (phase k at k + 1 ms a
 *      picture over 2 pictures of one tick), character by character;
 *   3. no picture: no line. */
#include <stdio.h>
#include <string.h>

#include "rd_cpu_phase.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    printf("rd_cpu_phase_test\n");
    /* 1. the folds */
    RdCpuWindow w;
    rd_cpu_phase_take(&w); /* empty to start with */
    rd_cpu_start();
    rd_cpu_mark(RD_CPU_I_COPY);
    rd_cpu_mark_hash(true);
    g_rdCpu.pipeLookups = 5;
    g_rdCpu.pipeHits = 3;
    g_rdCpu.uniformLookups = 7;
    g_rdCpu.uniformHits = 2;
    rd_cpu_picture(10);
    CHECK(g_rdCpu.pipeLookups == 0 && g_rdCpu.uniformLookups == 0, "the counts not emptied");
    rd_cpu_start();
    rd_cpu_pairing(true); /* a pairing made, then one kept */
    rd_cpu_pairing(false);
    rd_cpu_picture(10);
    rd_cpu_phase_take(&w);
    CHECK(w.pairings == 1 && w.paired == 2, "%llu pairings made for %llu blended pictures",
          (unsigned long long)w.pairings, (unsigned long long)w.paired);
    CHECK(w.pictures == 2 && w.ticks == 1 && w.hashed == 1,
          "%llu pictures, %llu ticks, %llu hashed", (unsigned long long)w.pictures,
          (unsigned long long)w.ticks, (unsigned long long)w.hashed);
    CHECK(w.reads == 6, "%llu clock reads, 6 expected", (unsigned long long)w.reads);
    CHECK(w.pipeLookups == 5 && w.pipeHits == 3 && w.uniformLookups == 7 && w.uniformHits == 2,
          "the look-ups %llu/%llu %llu/%llu", (unsigned long long)w.pipeLookups,
          (unsigned long long)w.pipeHits, (unsigned long long)w.uniformLookups,
          (unsigned long long)w.uniformHits);
    rd_cpu_phase_take(&w);
    CHECK(w.pictures == 0 && w.reads == 0, "taken twice: %llu pictures",
          (unsigned long long)w.pictures);
    char out[1536];
    CHECK(!rd_cpu_phase_format(&w, out, sizeof out) && out[0] == '\0', "a line with no picture");

    /* 2. the words */
    memset(&w, 0, sizeof(w));
    for (int k = 0; k < RD_CPU_PHASES; k++) {
        w.ns[k] = (uint64_t)(k + 1) * 2000000u; /* k + 1 ms a picture over 2 */
    }
    w.pictures = 2;
    w.ticks = 1;
    w.hashed = 1;
    w.reads = 44;
    w.pipeLookups = 1000;
    w.pipeHits = 900;
    w.uniformLookups = 1200;
    w.uniformHits = 300;
    w.pairings = 3;
    w.paired = 7;
    const bool ok = rd_cpu_phase_format(&w, out, sizeof out);
    const char *want =
        "CPU phases ms a picture over 2 pictures (2.0 a tick): interp copy 1.00, index 2.00 (3 "
        "pairings made for 7 blended pictures), blend 3.00, morph 4.00, unmatched 5.00, hash "
        "6.00 (1 of the pictures hashed), the rest 7.00; upload cull 8.00, ring 9.00, acquire "
        "and begin 235.00 (the display's wait 21.00, the last picture's submit 22.00, acquire "
        "23.00, the command list 24.00, the begin stamp 25.00, the pass ring 26.00, the decodes' "
        "settle 27.00, the textures 28.00, the late ring 29.00, the rest 10.00), join 11.00, "
        "meshes 12.00, "
        "scans: layer 13.00, fades 14.00, the store plan's walk 15.00, present plan 16.00, clears "
        "17.00; walk pre-pass 18.00, late uploads 19.00, lists 20.00; per picture 500 pipeline "
        "look-ups (450 hits), 600 uniform blocks looked up (150 hits); 22.0 clock reads a "
        "picture";
    CHECK(ok && strcmp(out, want) == 0, "the line:\n  %s\nexpected\n  %s", out, want);

    /* 3. the begin's own marks (rd_cpu_mark_begin): counted only between the ring's mark and the
       begin's, and only in a release candidate; with none the line keeps its old form */
    rd_cpu_phase_take(&w);
    rd_cpu_start();
    rd_cpu_mark_begin(RD_CPU_UB_DISPLAY); /* before the ring's mark: not counted */
    rd_cpu_mark(RD_CPU_U_RING);
    rd_cpu_mark_begin(RD_CPU_UB_COMMANDS);
    rd_cpu_mark(RD_CPU_U_BEGIN);
    rd_cpu_mark_begin(RD_CPU_UB_STAMP); /* after the begin's mark: not counted */
    rd_cpu_picture(11);
    rd_cpu_phase_take(&w);
    const unsigned want3 = rd_cpu_begin_marks_on() ? 5u : 4u; /* one begin mark taken, or none */
    CHECK(w.reads == want3, "%llu clock reads, %u expected", (unsigned long long)w.reads, want3);
    memset(&w, 0, sizeof(w));
    w.pictures = 1;
    w.ticks = 1;
    w.ns[RD_CPU_U_BEGIN] = 2000000u;
    CHECK(rd_cpu_phase_format(&w, out, sizeof out) &&
              strstr(out, "acquire and begin 2.00, join") != NULL,
          "no begin marks: the old form: %s", out);
    if (failures) {
        printf("rd_cpu_phase_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_cpu_phase_test: ok\n");
    return 0;
}
