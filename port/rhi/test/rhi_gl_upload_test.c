/* rhi_gl_upload_test.c: when the OpenGL backend's texture uploads move from
 * the unpack buffer to client memory (gl/gl_upload.h), on made-up times: a
 * driver that waits at each call from the buffer (a virtual graphics
 * device's 6 to 68 ms), and drivers that do not, however quick client memory
 * is there; the start's rounds (an outlier in either form, a long first
 * round) and desktop OpenGL's trial in play (sizes timed against
 * themselves). */
#include <stdio.h>

#include "gl/gl_upload.h"

static int failures;

static void start(const char *what, double bufferMs, double clientMs, bool want)
{
    const bool got = gl_upload_start_client((uint64_t)(bufferMs * 1e6), (uint64_t)(clientMs * 1e6));
    if (got != want) {
        printf("FAIL %s: %.3f and %.3f ms: client memory %d, want %d\n", what, bufferMs, clientMs,
               got, want);
        failures++;
    }
}

#define MS 1000000ull

/* the start's rounds with these times (ms), made as gl_upload.c makes them;
 * the form kept and the rounds made */
static bool rounds(const double b[GL_UP_START_ROUNDS], const double c[GL_UP_START_ROUNDS],
                   uint32_t *made)
{
    uint64_t ns[2][GL_UP_START_ROUNDS] = {{0}}, least[2], at = 0;
    uint32_t r = 0;
    for (; gl_upload_start_more(r, at); r++) {
        ns[0][r] = (uint64_t)(b[r] * 1e6);
        ns[1][r] = (uint64_t)(c[r] * 1e6);
        at += ns[0][r] + ns[1][r];
    }
    gl_upload_start_least(ns, r, least);
    *made = r;
    return gl_upload_start_client(least[0], least[1]);
}

static void startRounds(void)
{
    static const struct {
        const char *what;
        double b[GL_UP_START_ROUNDS], c[GL_UP_START_ROUNDS];
        bool client;
        uint32_t made;
    } k[] = {
        {"a quick driver, one 20 ms outlier in an upload-buffer call",
         {0.1, 0.01, 20.0, 0.01, 0.01},
         {0.1, 0.004, 0.004, 0.004, 0.004},
         false,
         5},
        {"a waiting driver, one 20 ms outlier in a client-memory call",
         {12.0, 8.0, 9.0, 8.0, 7.0},
         {1.0, 0.2, 0.2, 20.0, 0.2},
         true,
         5},
        {"a waiting driver whose first round takes 300 ms",
         {300.0, 40.0, 50.0, 40.0, 40.0},
         {1.0, 0.2, 0.2, 0.2, 0.2},
         true,
         4},
        {"a quick driver whose first round takes 300 ms",
         {300.0, 0.01, 0.01, 0.01, 0.01},
         {1.0, 0.004, 0.004, 0.004, 0.004},
         false,
         4},
    };

    for (size_t i = 0; i < sizeof k / sizeof k[0]; i++) {
        uint32_t made = 0;
        const bool got = rounds(k[i].b, k[i].c, &made);
        if (got != k[i].client || made != k[i].made) {
            printf("FAIL %s: client memory %d after %u rounds, want %d after %u\n", k[i].what, got,
                   made, k[i].client, k[i].made);
            failures++;
        }
    }
}

/* desktop's trial over a texture of two levels again and again: a call costs
 * fixed + perKb a KB in each form (ns), one outlier planted in the buffer's */
static void trial(const char *what, uint64_t fixedB, uint64_t fixedC, uint64_t perKb,
                  uint64_t outlier, bool want)
{
    static const uint64_t level[2] = {65536, 16384};
    GlUploadTrial t = {0};
    uint64_t ns[2];
    uint32_t seen[2][2] = {{0}};
    for (uint32_t i = 0; i < 1000; i++) {
        const uint32_t l = i & 1u;
        const int form = gl_upload_trial_next(&t, level[l]);
        if (form < 0) {
            break;
        }
        seen[l][form]++;
        const uint64_t took =
            (form ? fixedC : fixedB) + perKb * (level[l] >> 10) + (i == 20 && !form ? outlier : 0u);
        if (gl_upload_trial_add(&t, level[l], form, took, 64, ns)) {
            const bool got = gl_upload_start_client(ns[0], ns[1]);
            if (got != want || !seen[0][0] || !seen[0][1] || !seen[1][0] || !seen[1][1]) {
                printf("FAIL %s: %.4f and %.4f ms: client memory %d, want %d (forms by level: %u "
                       "%u, %u %u)\n",
                       what, (double)ns[0] / 1e6, (double)ns[1] / 1e6, got, want, seen[0][0],
                       seen[0][1], seen[1][0], seen[1][1]);
                failures++;
            }
            return;
        }
    }
    printf("FAIL %s: the trial did not end\n", what);
    failures++;
}

static void trials(void)
{
    trial("in play, a waiting driver", 8 * MS, MS / 5, 100, 0, true);
    trial("in play, a quick driver, one call held up", 4000, 1500, 100, 20 * MS, false);
    trial("in play, one cost of a byte in both forms", 1000, 1000, 100, 0, false);
    /* more sizes than the table holds: the rest stay out, the trial ends */
    GlUploadTrial t = {0};
    uint64_t ns[2];
    bool over = false;
    uint32_t out = 0;
    for (uint32_t i = 0; i < 40u * 8u && !over; i++) {
        const uint64_t bytes = 64u * (i % 40u + 1u);
        const int form = gl_upload_trial_next(&t, bytes);
        out += form < 0;
        over = form >= 0 && gl_upload_trial_add(&t, bytes, form, MS, 64, ns);
    }
    if (!over || !out) {
        printf("FAIL in play, 40 sizes: over %d, %u left out\n", over, out);
        failures++;
    }
}

int main(void)
{
    startRounds();
    trials();
    if (gl_upload_may_move(true, false) || !gl_upload_may_move(true, true) ||
        !gl_upload_may_move(false, false) || !gl_upload_may_move(false, true)) {
        printf("FAIL a block format or an odd row pitch: OpenGL ES keeps the unpack buffer\n");
        failures++;
    }
    start("a two-core Chromebook, the quickest call", 6.0, 0.6, true);
    start("the slowest", 14.0, 0.14, true);
    start("a virtual device on a Direct3D 12 host", 68.0, 0.14, true);
    start("both forms wait", 10.0, 9.0, false);
    start("a driver that waits a little, no quicker from memory", 1.2, 0.7, false);
    start("a phone's driver", 0.036, 0.030, false);
    start("client memory far quicker, but no wait", 0.050, 0.001, false);
    start("just under a wait", 0.999, 0.001, false);
    start("nothing timed", 0.0, 0.0, false);
    if (gl_upload_half(100, 50) || !gl_upload_half(101, 50) || gl_upload_half(0, 0)) {
        printf("FAIL the trial in play: under half, not half\n");
        failures++;
    }
    printf("rhi_gl_upload_test: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
