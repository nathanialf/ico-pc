/* rhi_gl_upload_test.c: when the OpenGL backend's texture uploads move from
 * the unpack buffer to client memory (gl/gl_upload.h), on made-up times: a
 * driver that waits at each call from the buffer (a virtual graphics
 * device's 6 to 68 ms), and drivers that do not, however quick client memory
 * is there; the start's rounds (an outlier in either form, a long first
 * round), and desktop OpenGL's watch in play: the project's replica of
 * ChromeOS's Linux as measured, quick drivers held up, waits that are no
 * form's; the 10 s line by form: its words, none for a period without an
 * upload, the period begun again. */
#include <stdio.h>

#include "gl/gl_upload.h"
#include "gl/gl_upload_tally.h"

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

/* Desktop OpenGL in play: a driver on made-up times and the game's pictures.
 * An upload costs `call` in its form; the first one of a picture, and in a
 * burst every `every`th, also what its form waits for the queued work */
typedef struct Driver {
    uint64_t call[2], wait[2]; /* ns, by form */
    uint32_t every;            /* 0: the picture's first call of the form alone */
} Driver;

typedef struct Run {
    GlUploadWatch w;
    uint64_t picture, spent; /* the last picture's uploads, ns */
    uint32_t opened, decided;
    uint64_t figures[2];
} Run;

static void news(Run *r, GlUploadNews n, const uint64_t f[2])
{
    r->opened += n == GL_UPLOAD_OPENED;
    if (n == GL_UPLOAD_DECIDED) {
        r->decided++;
        r->figures[0] = f[0];
        r->figures[1] = f[1];
    }
}

/* one picture of n textures of `levels` levels; stall: its call `at` takes
 * that much longer, whatever its form */
static void picture(Run *r, const Driver *d, uint32_t n, uint32_t levels, uint64_t stall,
                    uint32_t at)
{
    uint32_t made[2] = {0, 0}, i = 0;
    r->picture++;
    r->spent = 0;
    for (uint32_t t = 0; t < n; t++) {
        for (uint32_t l = 0; l < levels; l++, i++) {
            int form = -1;
            uint64_t f[2];
            news(r, gl_upload_next(&r->w, r->picture, 65536u >> (2u * l), &form, f), f);
            uint64_t took = d->call[form] + (stall && i == at ? stall : 0u);
            if (made[form]++ % (d->every ? d->every : UINT32_MAX) == 0) {
                took += d->wait[form];
            }
            r->spent += took;
            news(r, gl_upload_took(&r->w, form, took, f), f);
        }
    }
}

static void want(const char *what, bool ok, const Run *r)
{
    if (!ok) {
        printf("FAIL in play, %s: kept %d, %u trials opened, %u decided, the last at %.3f and %.3f "
               "ms a call, the last picture %.3f ms\n",
               what, r->w.kept, r->opened, r->decided, (double)r->figures[0] / 1e6,
               (double)r->figures[1] / 1e6, (double)r->spent / 1e6);
        failures++;
    }
}

static void inPlay(void)
{
    /* the replica of ChromeOS's Linux, measured: the title's two textures 24
       ms a picture from the buffer and 2.3 from client memory, an area
       change's 85 textures 460 and 60 ms; idle, 0.005 and 0.004 ms */
    const Driver idle = {{5000, 4000}, {0, 0}, 0};
    const Driver title = {{30000, 1150000}, {23940000, 0}, 0};
    const Driver area = {{30000, 700000}, {10700000, 0}, 2};
    Run r = {0};
    for (uint32_t i = 0; i < 60; i++) {
        picture(&r, &idle, 12, 3, 0, 0);
    }
    want("the replica's start, nothing queued: decides nothing", !r.w.kept && !r.opened, &r);
    for (uint32_t i = 0; i < 12; i++) {
        picture(&r, &title, 2, 1, 0, 0);
    }
    want("the replica's title: client memory within 12 pictures", r.w.kept == 1 && r.decided == 1,
         &r);
    want("the replica's title after it: 2.3 ms a picture", r.spent == 2300000, &r);
    for (uint32_t i = 0; i < 300; i++) {
        picture(&r, i % 50 == 49 ? &area : &title, i % 50 == 49 ? 85 : 2, 1, 0, 0);
    }
    want("the replica's areas from client memory: no trial again",
         r.w.kept == 1 && r.opened == 1 && r.decided == 1, &r);

    r = (Run){0};
    picture(&r, &area, 85, 1, 0, 0);
    want("the replica's first area change decides by itself", r.w.kept == 1, &r);

    /* a quick driver: pictures and area changes, a call held up now and then */
    const Driver quick = {{4000, 1500}, {0, 0}, 0};
    r = (Run){0};
    for (uint32_t i = 0; i < 2000; i++) {
        picture(&r, &quick, i % 100 == 99 ? 85 : 2, 3, i % 7 == 3 ? 20 * MS : 0, i % 5);
    }
    want("a quick driver, a call held up 20 ms every 7th picture", !r.w.kept && !r.opened, &r);
    r = (Run){0};
    for (uint32_t i = 0; i < 2000; i++) { /* held up in pairs of pictures: trials, no change */
        picture(&r, &quick, 2, 3, i % 40 < 2 ? 20 * MS : 0, i % 5);
    }
    want("a quick driver held up twice in a row", !r.w.kept && r.opened && r.decided, &r);
    /* a quick driver whose bytes cost the same in both forms */
    const Driver bytes = {{400000, 400000}, {0, 0}, 0};
    r = (Run){0};
    for (uint32_t i = 0; i < 200; i++) {
        picture(&r, &bytes, 85, 3, 0, 0);
    }
    want("both forms cost their bytes", !r.w.kept && r.decided, &r);

    /* the first upload of a picture waits whatever its form (its texture is in
       use): no form is better */
    r = (Run){0};
    for (uint32_t i = 0; i < 400; i++) {
        int form = -1;
        uint64_t f[2];
        r.picture++;
        for (uint32_t t = 0; t < 2; t++) {
            news(&r, gl_upload_next(&r.w, r.picture, 65536, &form, f), f);
            news(&r, gl_upload_took(&r.w, form, t ? 30000 : 20 * MS, f), f);
        }
    }
    want("the first upload waits in either form", !r.w.kept && r.decided, &r);

    /* one upload a picture: the forms take turns from picture to picture */
    r = (Run){0};
    for (uint32_t i = 0; i < 30; i++) {
        picture(&r, &title, 1, 1, 0, 0);
    }
    want("one upload a picture", r.w.kept == 1, &r);

    /* client memory kept, and it turns out the one that waits: back */
    const Driver turned = {{30000, 30000}, {0, 60 * MS}, 0};
    for (uint32_t i = 0; i < 40; i++) {
        picture(&r, &turned, 2, 1, 0, 0);
    }
    want("the kept form begins to wait: the trial again", r.w.kept == 0 && r.decided >= 2, &r);

    /* a run that uploads almost nothing: undecided, no trial */
    r = (Run){0};
    for (uint32_t i = 0; i < 3; i++) {
        picture(&r, &quick, 1, 1, 0, 0);
    }
    want("three uploads in the run", !r.w.kept && !r.opened, &r);

    /* more sizes in a picture than the table holds */
    r = (Run){0};
    for (uint32_t i = 0; i < 40; i++) {
        r.picture++;
        for (uint32_t t = 0; t < 40; t++) {
            int form = -1;
            uint64_t f[2];
            news(&r, gl_upload_next(&r.w, r.picture, 64u * (t + 1u), &form, f), f);
            news(&r, gl_upload_took(&r.w, form, form ? 100000 : 5 * MS, f), f);
        }
    }
    want("40 sizes a picture", r.w.kept == 1, &r);
}

/* the 10 s line by form (gl_upload_tally.h) */
static void tally(void)
{
    static const char want_[] =
        "3 in 2 of 11 pictures: from the upload buffer 2 calls, 31.0 ms, longest 21.0; from client "
        "memory 1 calls, 0.5 ms, longest 0.5; the dearest picture 21.5 ms; client memory kept";
    GlUploadTally t = {0};
    char line[400] = "";
    int n = 0;
    for (uint32_t p = 0; p <= 10u; p++) {
        if (p == 2u) {
            gl_upload_tally_add(&t, 0, 21 * MS);
            gl_upload_tally_add(&t, 1, MS / 2u);
        } else if (p == 5u) {
            gl_upload_tally_add(&t, 0, 10 * MS);
        }
        n += gl_upload_tally_picture(&t, 5000 * MS + p * 1000 * MS, 1, line, sizeof line);
    }
    if (n != (int)strlen(want_) || strcmp(line, want_)) {
        printf("FAIL the 10 s line: %s\n", line);
        failures++;
    }
    for (uint32_t p = 1; p <= 30u; p++) {
        if (gl_upload_tally_picture(&t, 15000 * MS + p * 1000 * MS, 1, line, sizeof line)) {
            printf("FAIL a line without an upload: %s\n", line);
            failures++;
        }
    }
}

int main(void)
{
    startRounds();
    tally();
    inPlay();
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
        printf("FAIL OpenGL ES's trial: under half, not half\n");
        failures++;
    }
    printf("rhi_gl_upload_test: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
