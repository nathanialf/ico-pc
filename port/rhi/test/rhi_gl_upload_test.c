/* rhi_gl_upload_test.c: when the OpenGL backend's texture uploads move from
 * the unpack buffer to client memory (gl/gl_upload.h), on made-up times: a
 * driver that waits at each call from the buffer (a virtual graphics
 * device's 6 to 68 ms), and drivers that do not, however quick client memory
 * is there; the start's rounds (an outlier in either form, a long first
 * round), and the watch in play: the project's replica of ChromeOS's Linux as
 * measured, quick drivers held up, waits that are no form's, a verdict
 * reached while the driver's queue was full and undone in play, what the
 * trials cost a device that gains nothing; the 10 s line by form and by
 * texture: its words, none for a period without an upload, the period begun
 * again. */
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

/* In play: a driver on made-up times and the game's pictures.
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

/* A trial made while the driver's queue was full, then the game's pictures,
 * which cost something else: the verdict must not hold for the run.  The
 * figures are a Chromebook's on OpenGL ES (14.121 against 16.990 ms a call in
 * the start-up checks, and the title's two uploads from the buffer 27.9 ms a
 * picture for 88 minutes; client memory 0.167 ms at its next start) */
static void wrongVerdict(void)
{
    const Driver full = {{14121000, 16990000}, {0, 0}, 0};
    const Driver play = {{13950000, 167000}, {0, 0}, 0};
    Run r = {0};
    while (!r.decided && r.picture < 100) {
        picture(&r, &full, 2, 1, 0, 0);
    }
    want("a full queue: the upload buffer kept", !r.w.kept && r.decided == 1, &r);
    uint64_t paid = 0;
    while (!r.w.kept && r.picture < 100000) {
        picture(&r, &play, 2, 1, 0, 0);
        paid += r.spent;
    }
    want("the title after it: client memory within 5 s of uploads",
         r.w.kept == 1 && paid < 5000 * MS, &r);

    /* the queue full for five minutes of trials: the wait between them is
       bounded, so the end of it is still found */
    r = (Run){0};
    for (uint64_t spent = 0; spent < 300000 * MS; spent += r.spent) {
        picture(&r, &full, 2, 1, 0, 0);
    }
    want("five minutes of a full queue: no change", !r.w.kept && r.decided > 2, &r);
    paid = 0;
    while (!r.w.kept && r.picture < 100000) {
        picture(&r, &play, 2, 1, 0, 0);
        paid += r.spent;
    }
    want("play after them: client memory within 40 s of uploads",
         r.w.kept == 1 && paid < 40000 * MS, &r);

    /* the figures forgotten after the start-up checks, a trial of theirs
       half made: the kept form's first two pictures begin a new one */
    r = (Run){0};
    for (uint32_t i = 0; i < 4; i++) {
        picture(&r, &full, 2, 1, 0, 0);
    }
    want("four pictures: a trial begun", r.opened == 1 && !r.decided, &r);
    gl_upload_forget(&r.w);
    want("forgotten: no sample, no figure", !r.w.samples && !r.w.other && !r.w.trialNs, &r);
    for (uint32_t i = 0; i < 9; i++) {
        picture(&r, &play, 2, 1, 0, 0);
    }
    want("the checks' samples not in the verdict", r.w.kept == 1 && r.decided == 1, &r);
}

/* what the trials cost a device that gains nothing by them: pictures of n
 * uploads, the whole run's uploads against the kept form's alone */
static void price(const char *what, const Driver *d, uint32_t n, double most)
{
    Run r = {0};
    uint64_t all = 0;
    const uint32_t pictures = 36000; /* ten minutes at 60 a second */
    for (uint32_t i = 0; i < pictures; i++) {
        picture(&r, d, n, 1, 0, 0);
        all += r.spent;
    }
    const double alone = (double)d->call[0] * n * pictures;
    if (r.w.kept || (double)all > alone * most) {
        printf("FAIL %s: kept %d, the uploads %.4f times the kept form's alone, %.4f at most (%u "
               "trials)\n",
               what, r.w.kept, (double)all / alone, most, r.opened);
        failures++;
    }
}

static void prices(void)
{
    const Driver same = {{100000, 100000}, {0, 0}, 0}; /* the Adreno 640's title, both forms */
    const Driver slow = {{100000, 1000000}, {0, 0}, 0};
    const Driver under = {{50000, 1000000}, {0, 0}, 0};
    price("a phone whose forms cost the same", &same, 17, 1.0);
    price("a phone whose mapping reads ten times slower", &slow, 17, 1.01);
    price("a phone whose uploads cost under 1 ms a picture", &under, 17, 1.0);
}

/* a number in [0, 1) from a fixed sequence */
static double next01(uint32_t *seed)
{
    *seed = *seed * 1664525u + 1013904223u;
    return (double)(*seed >> 8) / 16777216.0;
}

/* The upload buffer 0.6 ms a call; client memory 0.1, but 17 ms more in a
 * share of the pictures, two uploads each.  Ten minutes, from either form:
 * what is wanted is a rate, the uploads' time against the cheaper form's and
 * the pictures over 8 ms against all, and the trials within a tenth of the
 * uploads' time */
static void tails(void)
{
    const double shares[] = {0.0, 0.2, 0.3, 0.4, 0.6, 1.0};
    for (size_t i = 0; i < sizeof shares / sizeof shares[0]; i++) {
        for (int kept = 0; kept < 2; kept++) {
            Run r = {.w = {.kept = kept}};
            uint32_t seed = 7, late = 0;
            uint64_t all = 0, tried = 0;
            const uint32_t pictures = 36000;
            for (uint32_t p = 0; p < pictures; p++) {
                const bool waits = next01(&seed) < shares[i];
                const Driver d = {{600000, 100000}, {0, waits ? 17 * MS : 0}, 0};
                const bool trial = r.w.trial;
                picture(&r, &d, 2, 1, 0, 0);
                all += r.spent;
                tried += trial ? r.spent : 0u;
                late += r.spent > 8 * MS;
            }
            const double client = 0.2 + 17.0 * shares[i], best = client < 1.2 ? client : 1.2;
            const double times = (double)all / 1e6 / pictures / best;
            const double lateShare = (double)late / pictures;
            if (times > 1.1 || lateShare > 0.005 || tried * 10u > all) {
                printf("FAIL client memory waits in %.0f %% of the pictures, from %s: the uploads "
                       "%.3f times the cheaper form's, %.2f %% of the pictures late, %u trials "
                       "of %.1f %% of the time\n",
                       shares[i] * 100.0, kept ? "it" : "the buffer", times, lateShare * 100.0,
                       r.opened, 100.0 * (double)tried / (double)all);
                failures++;
            }
        }
    }
}

/* Desktop OpenGL whose start found that the buffer waits (12 ms): the figure
 * outlives a start-up check, so pictures from client memory that cost over
 * 1 ms begin no trial of the form known to wait; it goes with its form */
static void startFigure(void)
{
    const Driver d = {{12 * MS, 1150000}, {0, 0}, 0};
    Run r = {.w = {.kept = 1, .other = 12 * MS, .start = 12 * MS}};
    for (uint32_t c = 0; c < 5; c++) {
        gl_upload_forget(&r.w);
        for (uint32_t i = 0; i < 600; i++) {
            picture(&r, &d, 2, 1, 0, 0);
        }
    }
    want("the start's figure after the checks: no trial", r.w.kept == 1 && !r.opened, &r);
    const Driver turned = {{30000, 30 * MS}, {0, 0}, 0};
    for (uint32_t i = 0; i < 40; i++) {
        picture(&r, &turned, 2, 1, 0, 0);
    }
    gl_upload_forget(&r.w);
    want("client memory left: the start's figure gone", !r.w.kept && !r.w.other, &r);
}

/* OpenGL ES's first trial: whatever the uploads cost (the Adreno 640's, one
 * upload a picture, at a load and in play) */
static void firstTrial(void)
{
    const Driver load = {{450000, 90000}, {0, 0}, 0};
    const Driver play = {{50000, 100000}, {0, 0}, 0};
    Run r = {.w = {.trial = true, .first = true}};
    for (uint32_t i = 0; i < 40; i++) {
        picture(&r, &load, 1, 1, 0, 0);
    }
    want("a phone's first trial at a load: client memory", r.w.kept == 1 && r.decided == 1, &r);
    r = (Run){.w = {.trial = true, .first = true}};
    for (uint32_t i = 0; i < 4; i++) {
        picture(&r, &load, 1, 1, 0, 0);
    }
    gl_upload_forget(&r.w);
    for (uint32_t i = 0; i < 40; i++) {
        picture(&r, &play, 1, 1, 0, 0);
    }
    want("a phone's first trial in play, begun again after a check: the upload buffer",
         !r.w.kept && r.decided == 1, &r);

    /* 300 ms in any one call of the trial, whichever form it hits: a phone's
       load of 85 textures (4 pictures of 14 are its 7 samples), and the two
       textures of a Chromebook's title */
    const Driver phone = {{2090000, 95000}, {0, 0}, 0};
    const Driver title = {{14 * MS, 167000}, {0, 0}, 0};
    for (uint32_t at = 0; at < 56; at++) {
        r = (Run){.w = {.trial = true, .first = true}};
        for (uint32_t i = 0; i < 6; i++) {
            picture(&r, &phone, 14, 1, i == at / 14u ? 300 * MS : 0, at % 14u);
        }
        want("a phone's first trial with one call held up: client memory",
             r.w.kept == 1 && r.decided == 1, &r);
    }
    for (uint32_t at = 0; at < 14; at++) {
        r = (Run){.w = {.trial = true, .first = true}};
        for (uint32_t i = 0; i < 8; i++) {
            picture(&r, &title, 2, 1, i == at / 2u ? 300 * MS : 0, at % 2u);
        }
        want("a Chromebook title's first trial with one call held up: client memory",
             r.w.kept == 1 && r.decided == 1, &r);
    }
}

/* the 10 s line by form and by texture (gl_upload_tally.h) */
static void tallyAdd(GlUploadTally *t, bool client, uint64_t ns, const char *name, uint32_t side,
                     bool checks)
{
    gl_upload_tally_add(t, &(GlUploadCall){.client = client,
                                           .checks = checks,
                                           .ns = ns,
                                           .bytes = (uint64_t)side * side * 4u,
                                           .name = name,
                                           .w = side,
                                           .h = side});
}

static void tally(void)
{
    static const char want_[] =
        "4 in 2 of 11 pictures: from the upload buffer 3 calls, 132 KB, 38.0 ms, longest 21.0; "
        "from client memory 1 calls, 64 KB, 0.5 ms, longest 0.5; the dearest picture 28.5 ms; 1 of "
        "the calls and 7.0 ms in the start-up checks, not judged; the dearest textures: sea "
        "128x128 2 calls, 128 KB, 31.0 ms; check 32x32 1 calls, 4 KB, 7.0 ms; sky 128x128 1 calls, "
        "64 KB, 0.5 ms; client memory kept, 3 trials and 1 changes so far";
    static GlUploadTally t;
    char line[GL_UP_TALLY_TEXT] = "";
    int n = 0;
    for (uint32_t p = 0; p <= 10u; p++) {
        if (p == 2u) {
            tallyAdd(&t, false, 7 * MS, "check", 32, true);
            tallyAdd(&t, false, 21 * MS, "sea", 128, false);
            tallyAdd(&t, true, MS / 2u, "sky", 128, false);
        } else if (p == 5u) {
            tallyAdd(&t, false, 10 * MS, "sea", 128, false);
        }
        n += gl_upload_tally_picture(&t, 5000 * MS + p * 1000 * MS, 1, 3, 1, line, sizeof line);
    }
    if (n != (int)strlen(want_) || strcmp(line, want_)) {
        printf("FAIL the 10 s line: %s\n", line);
        failures++;
    }
    for (uint32_t p = 1; p <= 30u; p++) {
        if (gl_upload_tally_picture(&t, 15000 * MS + p * 1000 * MS, 1, 3, 1, line, sizeof line)) {
            printf("FAIL a line without an upload: %s\n", line);
            failures++;
        }
    }
    /* more textures than the table tells apart, each with the longest name
       and the largest figures: the line is whole, the dearest four named */
    for (uint32_t i = 0; i < 400; i++) {
        char name[32];
        snprintf(name, sizeof name, "a_texture_name_of_31_signs__%03u", i);
        tallyAdd(&t, i & 1u, (100000 + (i < GL_UP_TALLY_TEXTURES ? i : 0u)) * MS, name, 4096, true);
    }
    char last[64];
    snprintf(last, sizeof last, "a_texture_name_of_31_signs__%03u 4096x4096",
             GL_UP_TALLY_TEXTURES - 1u);
    n = gl_upload_tally_picture(&t, 60000 * MS, 0, 4000000000u, 4000000000u, line, sizeof line);
    if (n <= 0 || n >= (int)sizeof line || !strstr(line, last) || !strstr(line, "so far")) {
        printf("FAIL a period of 400 textures: %d: %s\n", n, line);
        failures++;
    }
}

int main(void)
{
    startRounds();
    tally();
    inPlay();
    wrongVerdict();
    prices();
    firstTrial();
    tails();
    startFigure();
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
        printf("FAIL client memory: under half, not half\n");
        failures++;
    }
    printf("rhi_gl_upload_test: %d failure(s)\n", failures);
    return failures ? 1 : 0;
}
