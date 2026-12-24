/* rd_held_make_test.c: on a virtual graphics device (llvmpipe under
 * ICO_GL_FAKE_LATE_COMPILE_MS) the pipelines the start-up set leaves out are
 * made while the picture is held and never between two pictures of play
 * (rd_held_make.h; rd_pipeline.c heldTick; rd_pp_judge_run.h, the second set):
 *   - the start-up set holds no key of the second set, and the second set is
 *     not empty;
 *   - two asked for in play (rd__pipeline_twin) and any number of pictures of
 *     play: none made;
 *   - a held picture: none in the hold's first half second, then one a picture
 *     at the most, the second set before another key asked for, until it is ready; each
 *     drawn with once when it was made;
 *   - play again: none, and the set still ready.
 * 77 without a device. */
#include <stdio.h>
#include <string.h>

#include "rd_internal.h"
#include "rd_ab.h"
#include "rd_bench_pipes.h"
#include "rd_held_make.h"
#include "rd_nodiscard.h"
#include "rd_pp_judge_run.h"
#include "rd_submit.h"

#include <SDL3/SDL_timer.h>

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

#define SECOND 256u

static RdPipeKeyInt s_set[RD_PIPELINE_CACHE_MAX], s_second[SECOND];

static bool cached(const RdPipeKeyInt *k)
{
    RdPipeKeyInt norm;
    return rd__pipeline_cached(k, &norm).id != 0u;
}

static uint32_t picture(bool keep)
{
    const uint32_t n = rd__pipeline_count();
    rd__held_picture_note(keep);
    rd__pipe_finish_tick(0.0);
    return rd__pipeline_count() - n;
}

int main(void)
{
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.aspect = 4.0f / 3.0f;
    st.sceneScale = 1.0f;
    st.outputWidth = 640;
    st.outputHeight = 480;
    if (!rd_init(640, 448, &st, NULL)) {
        printf("rd_held_make_test: SKIP: no usable device\n");
        return 77;
    }
    CHECK(rhi_limits()->firstDrawCompiles && rd__ppj_wanted(), "not the device this is about");
    const uint32_t n = rd__enumerate_reachable(s_set, RD_PIPELINE_CACHE_MAX);
    const uint32_t m = rd__vu_second_keys(s_second, SECOND);
    CHECK(m > 1u && m <= SECOND, "the second set: %u keys", m);
    uint32_t both = 0;
    for (uint32_t i = 0; i < n; i++) {
        for (uint32_t j = 0; j < m; j++) {
            both += rd__pipe_key_equal(&s_set[i], &s_second[j]);
        }
    }
    CHECK(both == 0u, "%u of the second set's %u keys in the start-up set of %u", both, m, n);

    RdPerfRecord r;
    memset(&r, 0, sizeof(r));
    rd__ppj_begin(&r, 3, true, RD_AB_AUTO, false);
    rd__ppj_end();
    const RdPipeKeyInt asked = s_second[m - 1u]; /* the set's last, so its turn shows */
    CHECK(!cached(&asked) && rd__pipeline_twin(&asked).id == 0u, "made when asked for");
    const RdPipeKeyInt next = s_second[m - 2u]; /* and one behind it: not made beside it */
    CHECK(!cached(&next) && rd__pipeline_twin(&next).id == 0u, "made when asked for");
    uint32_t made = 0;
    for (int i = 0; i < 200; i++) {
        made += picture(false);
    }
    CHECK(made == 0u, "%u made between pictures of play", made);

    /* a load as the game has it: neither play nor a cutscene, another stage's */
    rd__ppj_begin(&r, 4, false, RD_AB_AUTO, false);
    rd__ppj_end();
    const double t0 = rd__now_ms();
    uint32_t pictures = 0, most = 0, early = 0;
    bool first = false;
    while (!rd__ppj_second_ready() && rd__now_ms() - t0 < 200000.0) {
        const uint32_t c = picture(true);
        if (c != 0u && rd__now_ms() - t0 < RD_HELD_LEAD_MS) {
            early++;
        }
        if (c != 0u && made == 0u) {
            first = !cached(&asked) && !cached(&next); /* the set's order, not the queue's */
        }
        most = c > most ? c : most;
        made += c;
        pictures++;
        SDL_Delay(1);
    }
    uint32_t have = 0;
    for (uint32_t j = 0; j < m; j++) {
        have += cached(&s_second[j]);
    }
    CHECK(rd__ppj_second_ready() && have == m, "the second set: %u of %u made in %u held pictures",
          have, m, pictures);
    CHECK(early == 0u && most == 1u, "%u in the hold's lead, at most %u after a picture", early,
          most);
    CHECK(first, "the queue was made before the second set");
    CHECK(picture(false) == 0u && rd__ppj_second_ready(), "after the hold");
    printf("rd_held_make_test: %u of %u made in %u held pictures, %.1f s\n", made, m, pictures,
           (rd__now_ms() - t0) / 1000.0);
    rd_shutdown();
    if (failures) {
        printf("rd_held_make_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_held_make_test: all passed\n");
    return 0;
}
