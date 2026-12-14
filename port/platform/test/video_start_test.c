/* video_start_test.c: SDL's video start with its second try
 * (port/platform/video_start.c, issue 244), on SDL's dummy video driver,
 * which needs no display and which SDL takes by name only.
 *
 *   video_start_test <case>
 *
 * One process a case: SDL copies the environment at its first read.  Each
 * case that names a driver the library does not hold first shows the cause
 * itself: SDL's own video init fails there with "<name> not available" and
 * tries nothing else.  The lines the start writes are read back from the
 * case's own log file (stderr, video_start_test_<case>.log in the working
 * folder).
 *
 *   text          the failure sentence, word for word, and this build's order
 *   env_old       SDL_VIDEODRIVER=nosuchdriver: the retry opens the display,
 *                 both variables and the hint are gone afterwards
 *   env_new       the same with SDL_VIDEO_DRIVER
 *   hint          the same with the hint set by the program
 *   asked_ok      SDL_VIDEO_DRIVER=dummy: taken as asked, no retry, the
 *                 variable left alone
 *   both_fail     the request and the retry both fail: false, the sentence
 *                 for the box, SDL's video not up
 *   order         nothing asked: the build's order is tried in its order and
 *                 is not taken for a request by the next start
 *   order_retry   the build's order opens nothing: the retry does
 *   order_yields  a request by name wins over the build's order
 *   window        after a retry SDL's video makes a window, and two starts
 *                 need two ends
 *
 * Exit 0 on success, 1 on a failure. */
#include "../video_start.h"
#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_failures;
static char s_log[8192];
static char s_logPath[128];

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                    \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

#define CHECK_TEXT(got, want)                                                                      \
    do {                                                                                           \
        if (strcmp((got), (want)) != 0) {                                                          \
            printf("FAIL %s:%d:\n  got  \"%s\"\n  want \"%s\"\n", __FILE__, __LINE__, (got),       \
                   (want));                                                                        \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

#define CHECK_LOG(want)                                                                            \
    do {                                                                                           \
        read_log();                                                                                \
        if (strstr(s_log, (want)) == NULL) {                                                       \
            printf("FAIL %s:%d: the log lacks \"%s\"; it holds:\n%s\n", __FILE__, __LINE__,        \
                   (want), s_log);                                                                 \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

#define CHECK_NO_LOG(bad)                                                                          \
    do {                                                                                           \
        read_log();                                                                                \
        if (strstr(s_log, (bad)) != NULL) {                                                        \
            printf("FAIL %s:%d: the log holds \"%s\":\n%s\n", __FILE__, __LINE__, (bad), s_log);   \
            s_failures++;                                                                          \
        }                                                                                          \
    } while (0)

static void read_log(void)
{
    FILE *f;
    size_t n = 0;

    fflush(stderr);
    f = fopen(s_logPath, "rb");
    if (f != NULL) {
        n = fread(s_log, 1, sizeof s_log - 1, f);
        fclose(f);
    }
    s_log[n] = '\0';
}

static void env_set(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value != NULL ? value : "");
#else
    if (value != NULL) {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
#endif
}

static const char *env_get(const char *name)
{
    const char *v = getenv(name);

    return v != NULL && v[0] != '\0' ? v : NULL;
}

static const char *driver(void)
{
    const char *d = SDL_GetCurrentVideoDriver();

    return d != NULL ? d : "(none)";
}

/* the cause: with a name asked for that no driver has, SDL's own init
   fails with "<name> not available" and nothing is up */
static void sdl_alone_fails(const char *name)
{
    char want[96];

    snprintf(want, sizeof want, "%s not available", name);
    CHECK(!SDL_InitSubSystem(SDL_INIT_VIDEO));
    CHECK_TEXT(SDL_GetError(), want);
    CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0);
}

/* nothing asks for a driver by name any more */
static void request_gone(void)
{
    CHECK(env_get("SDL_VIDEODRIVER") == NULL);
    CHECK(env_get("SDL_VIDEO_DRIVER") == NULL);
    CHECK(SDL_GetEnvironmentVariable(SDL_GetEnvironment(), "SDL_VIDEODRIVER") == NULL);
    CHECK(SDL_GetEnvironmentVariable(SDL_GetEnvironment(), "SDL_VIDEO_DRIVER") == NULL);
    const char *h = SDL_GetHint(SDL_HINT_VIDEO_DRIVER);

    CHECK(h == NULL || h[0] == '\0');
}

static void case_text(void)
{
    char t[256];
    size_t n;

    n = ico_video_start_failure_text(t, sizeof t, "wayland", "wayland not available",
                                     "x11, wayland", "No available video device");
    CHECK_TEXT(t, "No display could be opened (asked for: wayland: wayland not available; then "
                  "tried: x11, wayland: No available video device)");
    CHECK(n == strlen(t));
    ico_video_start_failure_text(t, sizeof t, NULL, NULL, NULL, "No available video device");
    CHECK_TEXT(t, "No display could be opened (No available video device)");
    ico_video_start_failure_text(t, sizeof t, "", "x11,wayland not available", "wayland, x11",
                                 "No available video device");
    CHECK_TEXT(t, "No display could be opened (tried: wayland, x11: No available video device)");
    ico_video_start_failure_text(t, sizeof t, "wayland", "", "", NULL);
    CHECK_TEXT(t, "No display could be opened (asked for: wayland: no reason given; then tried: "
                  "the system's own choice: no reason given)");
    n = ico_video_start_failure_text(t, 12, "wayland", "a", "b", "c");
    CHECK(n == 11 && strlen(t) == 11);
    CHECK(ico_video_start_failure_text(NULL, 0, "a", "b", "c", "d") == 0);
    CHECK_TEXT(ico_video_start_failure(), "");
#if defined(__linux__) && !defined(__ANDROID__) && defined(__x86_64__)
    CHECK(ico_video_start_default_order() != NULL);
    CHECK_TEXT(ico_video_start_default_order(), "x11,wayland");
#else
    CHECK(ico_video_start_default_order() == NULL);
#endif
}

/* how: 0 SDL_VIDEODRIVER, 1 SDL_VIDEO_DRIVER, 2 the hint */
static void case_named_missing(int how)
{
    const char *from = how == 0   ? "asked for by SDL_VIDEODRIVER in the environment"
                       : how == 1 ? "asked for by SDL_VIDEO_DRIVER in the environment"
                                  : "asked for by a hint";
    char line[256];

    if (how == 0) {
        env_set("SDL_VIDEODRIVER", "nosuchdriver");
    } else if (how == 1) {
        env_set("SDL_VIDEO_DRIVER", "nosuchdriver");
    } else {
        CHECK(SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "nosuchdriver"));
    }
    sdl_alone_fails("nosuchdriver");
    /* the build's order (the second argument) is not used: a name is asked for */
    CHECK(ico_video_start_orders("test", "alsomissing", "dummy"));
    CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0);
    CHECK_TEXT(driver(), "dummy");
    CHECK_TEXT(ico_video_start_failure(), "");
    request_gone();
    snprintf(line, sizeof line,
             "test: video: SDL's \"nosuchdriver\" video driver, %s, did not start (nosuchdriver "
             "not available); trying again with dummy\n",
             from);
    CHECK_LOG(line);
    CHECK_LOG("test: video: the display opened with SDL's dummy video driver instead; the "
              "request for \"nosuchdriver\" is dropped for this run\n");
    CHECK_NO_LOG("alsomissing");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0);
}

static void case_asked_ok(void)
{
    env_set("SDL_VIDEO_DRIVER", "dummy");
    CHECK(ico_video_start_orders("test", "nosuchdriver", "alsomissing"));
    CHECK_TEXT(driver(), "dummy");
    CHECK_TEXT(ico_video_start_failure(), "");
    CHECK(env_get("SDL_VIDEO_DRIVER") != NULL && strcmp(env_get("SDL_VIDEO_DRIVER"), "dummy") == 0);
    CHECK_LOG("test: video: SDL's dummy video driver, as \"dummy\" asked for by SDL_VIDEO_DRIVER "
              "in the environment\n");
    CHECK_NO_LOG("did not start");
    CHECK_NO_LOG("instead");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

static void case_both_fail(void)
{
    env_set("SDL_VIDEODRIVER", "nosuchdriver");
    sdl_alone_fails("nosuchdriver");
    CHECK(!ico_video_start_orders("test", NULL, "alsomissing"));
    CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0);
    CHECK_TEXT(SDL_GetError(), "alsomissing not available");
    CHECK_TEXT(ico_video_start_failure(),
               "No display could be opened (asked for: nosuchdriver: nosuchdriver not available; "
               "then tried: alsomissing: alsomissing not available)");
    CHECK_LOG("test: video: No display could be opened (asked for: nosuchdriver: nosuchdriver "
              "not available; then tried: alsomissing: alsomissing not available)\n");
    request_gone();
    /* a start that opens a display clears the sentence */
    CHECK(ico_video_start_orders("test", "dummy", NULL));
    CHECK_TEXT(ico_video_start_failure(), "");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

static void case_order(void)
{
    for (int round = 0; round < 2; round++) {
        /* the second name opens: the list is gone through in its order */
        CHECK(ico_video_start_orders("test", "nosuchdriver,dummy", "alsomissing"));
        CHECK_TEXT(driver(), "dummy");
        CHECK_TEXT(ico_video_start_failure(), "");
        request_gone(); /* the order is not left behind as a request */
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
        CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0);
    }
    CHECK_LOG("test: video: SDL's dummy video driver, from this build's order "
              "\"nosuchdriver,dummy\" (nothing asked for by name; SDL_VIDEODRIVER in the "
              "environment names another)\n");
    CHECK_NO_LOG("did not start");
    CHECK_NO_LOG("asked for by a hint");
}

static void case_order_retry(void)
{
    CHECK(ico_video_start_orders("test", "nosuchdriver", "dummy"));
    CHECK_TEXT(driver(), "dummy");
    CHECK_TEXT(ico_video_start_failure(), "");
    CHECK_LOG("test: video: this build's order \"nosuchdriver\" opened no display (nosuchdriver "
              "not available); trying again with dummy\n");
    CHECK_LOG("test: video: the display opened with SDL's dummy video driver instead\n");
    CHECK_NO_LOG("is dropped");
    request_gone();
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    /* neither the build's order nor the retry: the sentence names no request */
    CHECK(!ico_video_start_orders("test", "nosuchdriver", "alsomissing"));
    CHECK_TEXT(ico_video_start_failure(),
               "No display could be opened (tried: alsomissing: alsomissing not available)");
    CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0);
}

static void case_order_yields(void)
{
    env_set("SDL_VIDEODRIVER", "dummy");
    CHECK(ico_video_start_orders("test", "nosuchdriver", "alsomissing"));
    CHECK_TEXT(driver(), "dummy");
    CHECK(env_get("SDL_VIDEODRIVER") != NULL);
    CHECK_LOG("test: video: SDL's dummy video driver, as \"dummy\" asked for by SDL_VIDEODRIVER "
              "in the environment\n");
    CHECK_NO_LOG("this build's order");
    CHECK_NO_LOG("did not start");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
}

static void case_window(void)
{
    env_set("SDL_VIDEODRIVER", "nosuchdriver");
    CHECK(ico_video_start_orders("test", NULL, "dummy"));
    CHECK_TEXT(driver(), "dummy");
    SDL_Window *w = SDL_CreateWindow("video_start_test", 320, 240, 0);

    CHECK(w != NULL);
    if (w != NULL) {
        int ww = 0, wh = 0;

        CHECK(SDL_GetWindowSize(w, &ww, &wh) && ww == 320 && wh == 240);
        SDL_DestroyWindow(w);
    }
    /* up already: one more hold, no new line, the driver kept */
    CHECK(ico_video_start_orders("test", "nosuchdriver", "alsomissing"));
    CHECK_TEXT(driver(), "dummy");
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    CHECK((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0);
    CHECK_NO_LOG("alsomissing");
}

int main(int argc, char **argv)
{
    const char *c = argc > 1 ? argv[1] : "";

    /* the runner's own environment asks for nothing */
    env_set("SDL_VIDEODRIVER", NULL);
    env_set("SDL_VIDEO_DRIVER", NULL);
    snprintf(s_logPath, sizeof s_logPath, "video_start_test_%.40s.log", c);
    if (freopen(s_logPath, "w", stderr) == NULL) {
        printf("FAIL: no log file %s\n", s_logPath);
        return 1;
    }
    if (strcmp(c, "text") == 0) {
        case_text();
    } else if (strcmp(c, "env_old") == 0) {
        case_named_missing(0);
    } else if (strcmp(c, "env_new") == 0) {
        case_named_missing(1);
    } else if (strcmp(c, "hint") == 0) {
        case_named_missing(2);
    } else if (strcmp(c, "asked_ok") == 0) {
        case_asked_ok();
    } else if (strcmp(c, "both_fail") == 0) {
        case_both_fail();
    } else if (strcmp(c, "order") == 0) {
        case_order();
    } else if (strcmp(c, "order_retry") == 0) {
        case_order_retry();
    } else if (strcmp(c, "order_yields") == 0) {
        case_order_yields();
    } else if (strcmp(c, "window") == 0) {
        case_window();
    } else {
        printf("usage: video_start_test text|env_old|env_new|hint|asked_ok|both_fail|order|"
               "order_retry|order_yields|window\n");
        return 1;
    }
    SDL_Quit();
    read_log();
    printf("video_start_test %s: %s\nthe lines:\n%s", c, s_failures ? "FAILED" : "ok", s_log);
    return s_failures ? 1 : 0;
}
