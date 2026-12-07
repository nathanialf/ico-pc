/*
 * port/platform/test/count_since_test.c
 *
 * ctest count_since: ico_count_since (port/platform/count_since.h), the
 * window's lines' counts over a span: the difference while the counter
 * runs on; the count itself when the counter started again inside the
 * span (the renderer made again by Options > Graphics > Apply).  The
 * report's numbers (issue 233) after the switch to OpenGL, 4294965789
 * texture decodes, 4294966744 pipelines created and 4294966438 frame
 * numbers, are a counter 1507, 552 and 858 below the span's start.
 * CPU only.  Exit 0 on success, 1 on a failure.
 */
#include <stdio.h>
#include <stdint.h>

#include "count_since.h"

static int failures;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "count_since: FAIL %s:%d: ", __FILE__, __LINE__);                      \
            fprintf(stderr, __VA_ARGS__);                                                          \
            fprintf(stderr, "\n");                                                                 \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

int main(void)
{
    /* the counter runs on */
    CHECK(ico_count_since(10u, 4u) == 6u, "10 since 4: %u", ico_count_since(10u, 4u));
    CHECK(ico_count_since(7u, 7u) == 0u, "7 since 7: %u", ico_count_since(7u, 7u));
    CHECK(ico_count_since(UINT32_MAX, 0u) == UINT32_MAX, "the whole range");
    CHECK(ico_count_since(UINT32_MAX, UINT32_MAX - 1u) == 1u, "at the top");

    /* the report's lines: the renderer made again inside the span */
    {
        const uint32_t decodesBefore = 1507u, pipesBefore = 552u, framesBefore = 2106u;
        CHECK((uint32_t)(0u - decodesBefore) == 4294965789u &&
                  (uint32_t)(0u - pipesBefore) == 4294966744u &&
                  (uint32_t)(1248u - framesBefore) == 4294966438u,
              "the plain differences are the report's numbers");
        CHECK(ico_count_since(0u, decodesBefore) == 0u, "texture decodes: %u",
              ico_count_since(0u, decodesBefore));
        CHECK(ico_count_since(0u, pipesBefore) == 0u, "pipelines created: %u",
              ico_count_since(0u, pipesBefore));
        CHECK(ico_count_since(1248u, framesBefore) == 1248u, "frame numbers: %u",
              ico_count_since(1248u, framesBefore));
        CHECK(ico_count_since(36u, pipesBefore) == 36u, "36 pipelines since the restart: %u",
              ico_count_since(36u, pipesBefore));
    }
    if (failures) {
        printf("count_since: %d failure(s)\n", failures);
        return 1;
    }
    printf("count_since: ok\n");
    return 0;
}
