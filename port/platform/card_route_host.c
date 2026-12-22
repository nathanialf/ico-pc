/*
 * port/platform/card_route_host.c: see card_route_host.h.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "card_route_host.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "card_route.h"

#if defined(__linux__) && !defined(__ANDROID__) && !defined(ICO_HEADLESS)

#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../diagnose/dg_child.h"
#include "card_bridge.h"
#include "config.h"
#include "diag_host.h"
#include "gfx_check.h"
#include "gpu_access_linux.h"
#include "gpu_reach.h"
#include "host_config.h"
#include "start_guard.h"
#include "win_bridge.h"

/* how long a bridge program is given to answer on its connection before a
   client is given it (card_bridge_ready: one that cannot start ends
   instead, which is seen at once) */
#define CARD_ROUTE_BRIDGE_READY_MS 10000
/* how long a bridge is given to end by itself once its client has left */
#define CARD_ROUTE_BRIDGE_END_MS 2000

static struct {
    int use;              /* this start goes through the route */
    int onRoute;          /* SDL's video is up on the route's connection */
    int fake;             /* the test's fake host */
    CardRouteFacts facts; /* this start's */
    char startChosen[12]; /* the Graphics API chosen at the start ("" Automatic) */
    char up[12];          /* the renderer up now ("" none yet) */
    char firstUp[12];     /* the start's own */
    int others;           /* the APIs this build links: HAVE_ */
    int began;            /* card_route_begin ran on a Linux with facts */
    int cros;             /* on ChromeOS's */
    int tried;            /* the route was tried with the API chosen by hand */
    int first;            /* the start's own renderer: 0 not up, 1 the chip, -1 the processor */
    int dropped;          /* an API was declined on the route by this run's use of it */
    int worked;           /* the route's renderer was the chip in this run */
    int said;             /* the last answer logged, plus one */
    int markedUp;         /* the kept mark is "up" */
    char api[12];         /* the API accepted */
    char now[12];         /* the API of the renderer up now ("" none through the node) */
    int upSeen;           /* a renderer came up on the route's connection */
    char card[64];
    char prog[512];
    char logs[ICO_PATH_MAX];
    CardRouteKept kept;
    CardBridge bridge;
    int atexitSet;
} s = {.bridge = {-1, -1}};

static void say(const char *line)
{
    ico_diag_log("window: route: %s", line);
}

/* --- the kept verdict's file ---------------------------------------------- */

static int kept_path(char *out, size_t size)
{
    if (s.logs[0] == '\0') {
        return -1;
    }
    return snprintf(out, size, "%s/" CARD_ROUTE_FILE, s.logs) < (int)size ? 0 : -1;
}

static int kept_read(CardRouteKept *k)
{
    char path[ICO_PATH_MAX + 32], text[4096];
    FILE *f;
    size_t got;
    if (kept_path(path, sizeof path) != 0 || (f = fopen(path, "rb")) == NULL) {
        return -1;
    }
    got = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[got] = '\0';
    return card_route_kept_parse(text, k);
}

static void kept_write(void)
{
    char path[ICO_PATH_MAX + 32], text[4096];
    FILE *f;
    if (kept_path(path, sizeof path) != 0 || (f = fopen(path, "wb")) == NULL) {
        say("the verdict could not be kept (its file in the logs folder does not open): the "
            "check is made again at the next start");
        return;
    }
    const size_t n = card_route_kept_format(&s.kept, text, sizeof text);
    if (fwrite(text, 1, n, f) != n) {
        say("the verdict could not be kept (its file could not be written)");
    }
    fclose(f);
}

/* An API's verdict in this Linux; the other API's stays */
static void kept_verdict(const char *api, CardRouteVerdictKept verdict, const char *renderer,
                         const char *why)
{
    CardRouteKeptApi *a = card_route_kept_api(&s.kept, api);
    if (a == NULL) {
        return;
    }
    memset(a, 0, sizeof *a);
    a->verdict = verdict;
    snprintf(a->renderer, sizeof a->renderer, "%s", renderer);
    snprintf(a->why, sizeof a->why, "%.*s", (int)sizeof a->why - 1, why);
    kept_write();
}

/* the bridge program did not serve this start: counted, no API's verdict
   touched */
static void kept_bridge(const char *why)
{
    s.kept.bridge++;
    snprintf(s.kept.bridgeWhy, sizeof s.kept.bridgeWhy, "%.*s", (int)sizeof s.kept.bridgeWhy - 1,
             why);
    kept_write();
    if (s.kept.bridge < CARD_ROUTE_BRIDGE_MAX) {
        say("no Graphics API is judged by that: the next start asks the bridge program again");
    } else {
        ico_diag_log("window: route: no Graphics API is judged by that; the bridge program did not "
                     "serve %d starts in a row and is not asked again until Linux starts anew, or "
                     "the game or the bridge program changes",
                     s.kept.bridge);
    }
}

static void kept_served(void)
{
    if (s.kept.bridge != 0) {
        s.kept.bridge = 0;
        s.kept.bridgeWhy[0] = '\0';
        kept_write();
    }
}

/* --- the facts ------------------------------------------------------------- */

/* the primary nodes' folder (window_soft_test has one of its own) */
#ifndef CARD_ROUTE_DRI
#define CARD_ROUTE_DRI "/dev/dri"
#endif

static void find_card(char *card, size_t size, char *why, size_t whySize)
{
    card[0] = '\0';
    why[0] = '\0';
    for (int i = 0; i < 16; i++) {
        char path[sizeof CARD_ROUTE_DRI + 24];
        struct stat st;
        snprintf(path, sizeof path, CARD_ROUTE_DRI "/card%d", i);
        if (stat(path, &st) != 0 || !S_ISCHR(st.st_mode)) {
            continue;
        }
        const int fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd >= 0) {
            close(fd);
            snprintf(card, size, "%s", path);
            return;
        }
        if (why[0] == '\0') {
            snprintf(why, whySize, "%s: %s", path, strerror(errno));
        }
    }
    if (why[0] == '\0') {
        snprintf(why, whySize, CARD_ROUTE_DRI " holds no card node");
    }
}

static const char *api_name(const char *chosen)
{
    if (chosen == NULL || chosen[0] == '\0') {
        return "";
    }
    if (strcmp(chosen, "gl") == 0) {
        return "opengl";
    }
    if (strcmp(chosen, "gles") == 0) {
        return "opengles";
    }
    if (strcmp(chosen, "vk") == 0) {
        return "vulkan";
    }
    return chosen;
}

static void boot_id(char *out, size_t size)
{
    FILE *f = fopen("/proc/sys/kernel/random/boot_id", "rb");
    out[0] = '\0';
    if (f != NULL) {
        if (fgets(out, (int)size, f) == NULL) {
            out[0] = '\0';
        }
        fclose(f);
        out[strcspn(out, "\r\n")] = '\0';
    }
}

/* --- one check child -------------------------------------------------------- */

static double kv_num(const DgChildResult *r, const char *key)
{
    const char *v = dg_child_get(r, key);
    return v != NULL ? strtod(v, NULL) : 0.0;
}

/* the bridge program's own lines (its file in the logs folder) into the log */
static void bridge_lines(const char *path)
{
    FILE *f = s.logs[0] != '\0' ? fopen(path, "rb") : NULL;
    char line[400];
    int lines = 0;
    while (f != NULL && lines < 24 && fgets(line, sizeof line, f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] != '\0' && strstr(line, "ScopeTimer") == NULL) {
            ico_diag_log("window: route: the bridge program's line: %s", line);
            lines++;
        }
    }
    if (f != NULL) {
        fclose(f);
    }
}

/* the check of api: through a bridge of its own on card, or (card NULL) on
   the usual path; c->unserved: the bridge program did not start or answer */
static void run_check(const char *api, const char *card, int videoOnly, CardRouteCheck *c)
{
    static char self[ICO_PATH_MAX];
    char e1[64], e2[48], bridgeLog[ICO_PATH_MAX + 40], why[300] = "";
    char *argv[2] = {self, NULL};
    char *envSet[4];
    char *envDrop[] = {
        (char *)"WAYLAND_SOCKET",      (char *)"SDL_VIDEODRIVER",    (char *)"SDL_VIDEO_DRIVER",
        (char *)"ICO_RD_RATECARD",     (char *)"ICO_RATECARD_FILE",  (char *)"ICO_RATECARD_VERSION",
        (char *)"ICO_RATECARD_SKIP",   (char *)"ICO_CHECKS_FILE",    (char *)"ICO_RHI_BACKEND",
        (char *)START_GUARD_PROBE_ENV, (char *)CARD_ROUTE_CHECK_ENV, NULL};
    CardBridge b = {-1, -1};
    DgChildSpec spec;
    DgChildResult res;
    int n = 0;

    memset(c, 0, sizeof *c);
    snprintf(c->api, sizeof c->api, "%s", api);
    c->of = ICO_GFX_CHECK_PICTURES;
    {
        const ssize_t len = readlink("/proc/self/exe", self, sizeof self - 1);
        if (len <= 0) {
            snprintf(c->fail, sizeof c->fail, "this program's own file is not known (%s)",
                     strerror(errno));
            return;
        }
        self[len] = '\0';
    }
    snprintf(e1, sizeof e1, CARD_ROUTE_CHECK_ENV "=%s%s", api,
             videoOnly      ? " video"
             : card != NULL ? ""
                            : " fill");
    c->fillOnly = card == NULL;
    envSet[n++] = e1;
    if (card != NULL) {
        snprintf(bridgeLog, sizeof bridgeLog, "%s/" CARD_ROUTE_BRIDGE_LOG, s.logs);
        if (card_bridge_start(s.prog, card, s.logs[0] != '\0' ? bridgeLog : NULL, &b, why,
                              sizeof why) != 0) {
            snprintf(c->fail, sizeof c->fail, "its bridge program did not start: %.240s", why);
            c->unserved = 1;
            return;
        }
        if (!card_bridge_ready(&b, CARD_ROUTE_BRIDGE_READY_MS, why, sizeof why)) {
            char how[96];
            card_bridge_stop(&b, 0, how, sizeof how);
            c->unserved = 1;
            char msg[700];
            snprintf(msg, sizeof msg,
                     "its bridge program (%.160s --client-fd=<n> --force-drm-device=%.60s "
                     "--enable-linux-dmabuf --stable-scaling) did not serve its connection: it "
                     "ended %.200s",
                     s.prog, card, why);
            snprintf(c->fail, sizeof c->fail, "%.*s", (int)sizeof c->fail - 1, msg);
            if (strncmp(why, "it ", 3) == 0) { /* not an end: "it gave no answer ..." */
                snprintf(c->fail, sizeof c->fail,
                         "its bridge program did not serve its connection: %.240s", why);
            }
            bridge_lines(bridgeLog);
            return;
        }
        (void)card_bridge_client_inherit(&b, 1);
        snprintf(e2, sizeof e2, "WAYLAND_SOCKET=%d", b.clientFd);
        envSet[n++] = e2;
    }
    envSet[n] = NULL;
    memset(&spec, 0, sizeof spec);
    spec.argv = argv;
    spec.envSet = envSet;
    spec.envDrop = envDrop;
    spec.firstLimitS = CARD_ROUTE_LIMIT_VIDEO_S;
    spec.keepBytes = 64u * 1024u;
    const int ran = dg_child_run(&spec, &res);
    if (card != NULL) {
        /* the client's end here goes, then the bridge by itself */
        card_bridge_stop(&b, CARD_ROUTE_BRIDGE_END_MS, c->bridgeEnd, sizeof c->bridgeEnd);
    }
    if (ran != 0) {
        snprintf(c->fail, sizeof c->fail, "the check's process did not start: %s", res.notRun);
        dg_child_free(&res);
        return;
    }
    c->ran = 1;
    c->secs = res.secs;
    c->step = card_route_step_of(dg_child_get(&res, "step"));
    {
        const char *dev = dg_child_get(&res, "device"), *fail = dg_child_get(&res, "fail");
        const char *shown = dg_child_get(&res, "present_shown");
        snprintf(c->renderer, sizeof c->renderer, "%s", dev != NULL ? dev : "");
        if (shown == NULL || sscanf(shown, "%d of %d", &c->shown, &c->of) != 2) {
            c->shown = 0;
            c->of = ICO_GFX_CHECK_PICTURES;
        }
        c->pictureMs = kv_num(&res, "present_bare_ms");
        c->rendererMs = kv_num(&res, "renderer_ms");
        c->fillHave = dg_child_get(&res, "fill_ms") != NULL;
        c->fillMs = kv_num(&res, "fill_ms");
        c->sharesHave = dg_child_get(&res, "fill_layers_ms") != NULL &&
                        dg_child_get(&res, "fill_uploads_ms") != NULL;
        c->layersMs = kv_num(&res, "fill_layers_ms");
        c->uploadsMs = kv_num(&res, "fill_uploads_ms");
        if (!c->fillHave && dg_child_get(&res, "fill_fail") != NULL) {
            ico_diag_log("window: route: check of %s: %s", card_route_api_pretty(api),
                         dg_child_get(&res, "fill_fail"));
        }
        c->texaNs = kv_num(&res, "rc_texa");
        c->shadeNs = kv_num(&res, "rc_shade");
        if (fail != NULL) {
            snprintf(c->fail, sizeof c->fail, "%s", fail);
        } else if (!(res.end == DG_END_EXIT && res.status == 0)) {
            (void)dg_child_end_words(&res, c->fail, sizeof c->fail);
        }
    }
    /* a check that did not run to its end: its own last lines into the log,
       and the bridge program's */
    if (c->step < CARD_ROUTE_STEP_MEASURED && res.text != NULL) {
        const char *p = res.text;
        const size_t len = strlen(p);
        if (len > 2400) {
            p += len - 2400;
            p += strcspn(p, "\n");
        }
        while (*p != '\0') {
            const size_t l = strcspn(p, "\n");
            if (l > 0) {
                ico_diag_log("window: route: check of %s: its line: %.*s",
                             card_route_api_pretty(api), (int)(l > 400 ? 400 : l), p);
            }
            p += l;
            if (*p == '\n') {
                p++;
            }
        }
        if (card != NULL) {
            bridge_lines(bridgeLog);
        }
    }
    dg_child_free(&res);
}

/* --- the start's calls ------------------------------------------------------ */

static void route_stop(void)
{
    char how[96];
    const long pid = s.bridge.pid;
    if (pid <= 0 && s.bridge.clientFd < 0) {
        return;
    }
    /* with its client (SDL's connection) gone it ends by itself; else at
       this process's signal.  Collected either way */
    card_bridge_stop(&s.bridge, s.onRoute ? 500 : 0, how, sizeof how);
    if (pid > 0) {
        ico_diag_log("window: route: the bridge program of the game's connection (process %ld) "
                     "ended %s%s",
                     pid, how[0] != '\0' ? how : "by itself with status 0",
                     strcmp(how, "by SIGSEGV") == 0
                         ? " after the game's connection closed (its own fault at SDL's last "
                           "request, wl_output.release, which it has no handler for; nothing "
                           "of the game is lost by it)"
                         : "");
    }
}

/* The route is given up for this start.  shown: SDL or the renderer showed
   that the API does not come up on it, kept so for this Linux; 0: the
   bridge program did not serve, which says nothing about the chip: the
   verdict stays (as if this start had not been on it) and the bridge's
   failure is counted (kept_bridge). */
static void route_drop(const char *why, int shown)
{
    char line[900];
    (void)card_route_line_verdict(s.api, s.card, CARD_ROUTE_NO_END, why, line, sizeof line);
    say(line);
    route_stop();
    if (shown) {
        s.dropped = 1;
        kept_verdict(s.api, CARD_ROUTE_API_NOT, "", why);
    } else {
        CardRouteKeptApi *a = card_route_kept_api(&s.kept, s.api);
        if (a != NULL && a->mark == CARD_ROUTE_MARK_STARTING) {
            a->mark = CARD_ROUTE_MARK_CHECKED;
            a->starts = 0;
        }
        kept_bridge(why);
    }
    s.use = 0;
}

/* the bridge program of the game's own connection, started and asked for
   its answer: 1 running; 0 with the route dropped */
static int bridge_up(void)
{
    char bridgeLog[ICO_PATH_MAX + 40], why[300], w[400];
    snprintf(bridgeLog, sizeof bridgeLog, "%s/" CARD_ROUTE_BRIDGE_LOG, s.logs);
    if (card_bridge_start(s.prog, s.card, s.logs[0] != '\0' ? bridgeLog : NULL, &s.bridge, why,
                          sizeof why) != 0 ||
        !card_bridge_ready(&s.bridge, CARD_ROUTE_BRIDGE_READY_MS, why, sizeof why)) {
        snprintf(w, sizeof w,
                 "the bridge program for the game's own connection did not start "
                 "or did not serve it (%s)",
                 why);
        bridge_lines(bridgeLog);
        route_drop(w, 0);
        return 0;
    }
    if (!s.atexitSet) {
        s.atexitSet = 1;
        (void)atexit(route_stop);
    }
    ico_diag_log("window: route: the bridge program for the game's own Wayland connection is "
                 "running and answers (%s, process %ld, --force-drm-device=%s)",
                 s.prog, s.bridge.pid, s.card);
    return 1;
}

/* the session's Wayland socket answers */
static int session_answers(void)
{
    const char *wl = getenv("WAYLAND_DISPLAY"), *rt = getenv("XDG_RUNTIME_DIR");
    char ws[600];
    return start_guard_wayland_socket(wl != NULL && wl[0] != '\0' ? wl : "wayland-0", rt, ws,
                                      sizeof ws) == 0 &&
           win_bridge_probe_wayland(ws, WIN_BRIDGE_PROBE_MS, NULL) == WB_SOCK_ANSWERS;
}

/* where the kept verdict is and the key it holds for this start */
static void kept_place(const CardRouteFacts *f, char *key, size_t size)
{
    const char *fake = getenv(CARD_ROUTE_FAKE_HOST_ENV);
    char boot[80];
    struct stat st;
    s.fake = fake != NULL && strcmp(fake, "chip") == 0;
    snprintf(s.card, sizeof s.card, "%s", f->card);
    if (ico_host_logs_dir(s.logs, sizeof s.logs) != 0) {
        s.logs[0] = '\0';
    }
    boot_id(boot, sizeof boot);
    if (stat(s.prog, &st) != 0) {
        memset(&st, 0, sizeof st);
    }
    (void)card_route_key(boot, ico_diag_version(), s.prog, (long long)st.st_size,
                         (long long)st.st_mtime, s.card, s.fake, key, size);
}

/* The kept verdict for this start into s.kept: the file's under this
   start's key, else an empty one */
static void kept_load(const CardRouteFacts *f)
{
    char key[sizeof s.kept.key];
    kept_place(f, key, sizeof key);
    if (kept_read(&s.kept) != 0 || strcmp(s.kept.key, key) != 0) {
        memset(&s.kept, 0, sizeof s.kept);
        snprintf(s.kept.key, sizeof s.kept.key, "%s", key);
    }
}

/* What a start on Automatic would do by the route, with the verdicts as
   they stand: the first API it would use or check other than but ("" for
   any), NULL for none.  why: the words when there is nothing at all. */
static const char *route_next(const char *but, char *why, size_t size)
{
    const char *apis[2], *api = NULL;
    CardRouteFacts f = s.facts;
    f.chosen[0] = '\0';
    const int n = card_route_plan(&f, apis, why, size);
    if (n == 0) {
        return NULL;
    }
    switch (card_route_kept_use(&s.kept, s.kept.key, apis, n, &api, why, size)) {
    case CARD_ROUTE_KEPT_USE:
        return strcmp(api, but) != 0 ? api : NULL;
    case CARD_ROUTE_KEPT_CHECK:
        for (int i = 0; i < n; i++) {
            if (!card_route_kept_closed(&s.kept, apis[i]) && strcmp(apis[i], but) != 0) {
                return apis[i];
            }
        }
        return NULL;
    default:
        return NULL;
    }
}

enum { HAVE_VK = 1, HAVE_GL = 2, HAVE_GLES = 4 };

static int have_bit(const char *api)
{
    return strcmp(api, "vulkan") == 0     ? HAVE_VK
           : strcmp(api, "opengl") == 0   ? HAVE_GL
           : strcmp(api, "opengles") == 0 ? HAVE_GLES
                                          : 0;
}

/* card_route_by_hand's answer, with the words of its log line.  Only what is
   known now decides, and neither step promises the chip. */
static CardRouteHand hand_now(const char *now, char *say1, size_t size)
{
    char why[1100] = "";
    const int autoStart = s.startChosen[0] == '\0';
    const int closed = s.facts.access == CARD_ROUTE_ACCESS_CLOSED;

    say1[0] = '\0';
    if (!s.began || s.up[0] == '\0' || s.facts.access == CARD_ROUTE_ACCESS_NO_NODE) {
        return CARD_ROUTE_HAND_NO;
    }
    if (closed) {
        if (s.kept.looked) {
            snprintf(say1, size,
                     "route: a start on Automatic in this Linux looked at all it has and the "
                     "processor drew: no other setting is known to help");
            return CARD_ROUTE_HAND_NO;
        }
        if (s.kept.bridge > 0) {
            snprintf(say1, size,
                     "route: the bridge program did not serve when it was last asked, whatever "
                     "the Graphics API: no other setting is known to help: %s",
                     s.kept.bridgeWhy);
            return CARD_ROUTE_HAND_NO;
        }
        /* what Automatic has that this start did not already try */
        if (route_next(s.tried && !s.worked ? s.startChosen : "", why, sizeof why) == NULL) {
            snprintf(say1, size, "route: Automatic has nothing more to try: %s",
                     why[0] != '\0' ? why : "the one chosen was all of it");
            return CARD_ROUTE_HAND_NO;
        }
    } else if ((autoStart && s.first < 0) || (s.others & ~have_bit(s.up)) == 0) {
        return CARD_ROUTE_HAND_NO; /* Automatic looked in this run, or the build has no other */
    }
    if (now[0] == '\0') {
        if (autoStart && s.first > 0 && strcmp(s.up, s.firstUp) == 0) {
            return CARD_ROUTE_HAND_NO; /* the same API, and the processor now: another card */
        }
        snprintf(say1, size,
                 "the next start may use another Graphics API: Automatic is set, the processor "
                 "draws with %s, and Automatic has more to look at",
                 card_route_api_pretty(s.up));
        return CARD_ROUTE_HAND_NEXT;
    }
    /* set and not up: the next start uses it, unless this one began with it
       on the processor, or it is known to have no way to the chip */
    if (strcmp(now, s.up) != 0 && !(strcmp(now, s.startChosen) == 0 && s.first < 0) &&
        !(closed &&
          (card_route_kept_api(&s.kept, now) == NULL || card_route_kept_closed(&s.kept, now)))) {
        snprintf(say1, size,
                 "the next start may use another Graphics API: %s is set and not in use, the "
                 "processor draws with %s",
                 card_route_api_pretty(now), card_route_api_pretty(s.up));
        return CARD_ROUTE_HAND_NEXT;
    }
    snprintf(say1, size,
             "the Graphics API is set by hand (%s) and the processor draws with %s: Automatic "
             "would check others at a start (the choice is left as it is)",
             card_route_api_pretty(now), card_route_api_pretty(s.up));
    return CARD_ROUTE_HAND_AUTO;
}

CardRouteHand card_route_by_hand(void)
{
    char line[1300];
    const CardRouteHand h =
        hand_now(api_name(ico_config_get_string("video.backend", NULL)), line, sizeof line);
    if (line[0] != '\0' && s.said != (int)h + 1) {
        ico_diag_log("window: %s", line);
        s.said = (int)h + 1;
    }
    return h;
}

const char *card_route_begin(const char *backend, bool (*have)(const char *name))
{
    const IcoGpuAccessFacts *gf = ico_gpu_access_current();
    const char *sdlOld = getenv("SDL_VIDEODRIVER"), *sdlNew = getenv("SDL_VIDEO_DRIVER");
    const char *apis[2], *api = NULL;
    char why[1100], line[1600];
    CardRouteFacts f;
    int n;

    /* a start of its own: nothing of an earlier one in this process */
    route_stop();
    s.use = s.onRoute = s.upSeen = s.markedUp = 0;
    s.now[0] = '\0';
    memset(&f, 0, sizeof f);
    memset(&s.kept, 0, sizeof s.kept);
    s.facts = f;
    s.tried = s.first = s.dropped = s.worked = s.said = 0;
    s.up[0] = s.firstUp[0] = '\0';
    s.began = gf != NULL;
    s.cros = gf != NULL && gf->cros;
    snprintf(s.startChosen, sizeof s.startChosen, "%s",
             api_name(ico_config_get_string("video.backend", NULL)));
    s.others = (have("vulkan") ? HAVE_VK : 0) | (have("opengl") ? HAVE_GL : 0) |
               (have("opengles") ? HAVE_GLES : 0);
    if (!s.cros) {
        return backend;
    }
    f.access = !gf->nodeExists || !gf->nodeChar ? CARD_ROUTE_ACCESS_NO_NODE
               : gf->opened                     ? CARD_ROUTE_ACCESS_OPENABLE
                                                : CARD_ROUTE_ACCESS_CLOSED;
    if (f.access == CARD_ROUTE_ACCESS_CLOSED) {
        find_card(f.card, sizeof f.card, f.cardWhy, sizeof f.cardWhy);
    }
    f.program = win_bridge_program_find(NULL, s.prog, sizeof s.prog);
    snprintf(f.videoAsked, sizeof f.videoAsked, "%s",
             sdlNew != NULL && sdlNew[0] != '\0'   ? sdlNew
             : sdlOld != NULL && sdlOld[0] != '\0' ? sdlOld
                                                   : "");
    snprintf(f.chosen, sizeof f.chosen, "%s", s.startChosen);
    f.haveGl = (s.others & HAVE_GL) != 0;
    f.haveGles = (s.others & HAVE_GLES) != 0;
    f.sessionAnswers = 1; /* asked below, once everything else allows the route */
    n = card_route_plan(&f, apis, why, sizeof why);
    if (n > 0) {
        f.sessionAnswers = session_answers();
        n = card_route_plan(&f, apis, why, sizeof why);
    }
    if (n == 0) {
        if (why[0] != '\0') {
            (void)card_route_line_not_tried(why, line, sizeof line);
            say(line);
        }
        /* the choice alone: what Automatic would do is asked of the
           session and the kept verdict too, for the notice */
        if (card_route_choice_alone(&f, apis, &n)) {
            f.sessionAnswers = session_answers();
            kept_load(&f);
        }
        s.facts = f;
        return backend;
    }
    s.facts = f;
    s.tried = f.chosen[0] != '\0';
    kept_load(&f);
    if (s.kept.bridge >= CARD_ROUTE_BRIDGE_MAX) {
        snprintf(why, sizeof why,
                 "its bridge program did not serve the last %d starts (not asked again until Linux "
                 "starts anew, or the game or the bridge program changes): %s",
                 s.kept.bridge, s.kept.bridgeWhy);
        (void)card_route_line_not_tried(why, line, sizeof line);
        say(line);
        return backend;
    }
    switch (card_route_kept_use(&s.kept, s.kept.key, apis, n, &api, why, sizeof why)) {
    case CARD_ROUTE_KEPT_NOT:
        (void)card_route_line_not_tried(why, line, sizeof line);
        say(line);
        return backend;
    case CARD_ROUTE_KEPT_USE: {
        s.use = 1;
        snprintf(s.api, sizeof s.api, "%s", api);
        char useWhy[1100];
        snprintf(useWhy, sizeof useWhy, "%s", why);
        {
            /* SDL's video start on a bridge of this start, in a process of
               its own before the game's: SDL's Wayland start does not
               survive a bridge that leaves it (it faults inside SDL), and
               the game's own start must never meet that */
            static CardRouteCheck look;
            ico_diag_watchdog_pause(1);
            run_check(api, s.card, 1, &look);
            ico_diag_watchdog_pause(0);
            if (!look.ran || look.step < CARD_ROUTE_STEP_MEASURED || look.fail[0] != '\0') {
                snprintf(why, sizeof why,
                         "SDL's video did not start through a bridge program of this start "
                         "(%.1f s; %.300s%s%.90s), though the check had accepted it: %.500s",
                         look.secs, look.fail[0] != '\0' ? look.fail : "it ended early",
                         look.bridgeEnd[0] != '\0' ? "; its bridge program ended " : "",
                         look.bridgeEnd, card_route_kept_api(&s.kept, api)->why);
                (void)card_route_line_verdict(api, s.card, CARD_ROUTE_NO_END, why, line,
                                              sizeof line);
                say(line);
                s.use = 0;
                if (look.ran) {
                    s.dropped = 1;
                    kept_verdict(api, CARD_ROUTE_API_NOT, "", why);
                } else if (look.unserved) {
                    kept_bridge(look.fail);
                } else {
                    say("nothing is kept of that: the next start tries it again");
                }
                return backend;
            }
            ico_diag_log("window: route: SDL's video started through a bridge program of this "
                         "start in a process of its own (%.1f s)",
                         look.secs);
        }
        (void)card_route_line_verdict(api, s.card, CARD_ROUTE_USE, useWhy, line, sizeof line);
        say(line);
        break;
    }
    default: {
        ico_diag_step("window: start: checking the way to the graphics chip through %s (%d "
                      "graphics API(s), each in a process of its own)",
                      s.card, n);
        ico_diag_watchdog_pause(1);
        for (int i = 0; i < n && !s.use; i++) {
            static CardRouteCheck route, base;
            CardRouteVerdict v;
            if (card_route_kept_closed(&s.kept, apis[i])) {
                ico_diag_log("window: route: %s is not checked again in this Linux: %s",
                             card_route_api_pretty(apis[i]),
                             card_route_kept_api(&s.kept, apis[i])->why);
                continue;
            }
            run_check(apis[i], s.card, 0, &route);
            (void)card_route_line_check(&route, s.card, line, sizeof line);
            say(line);
            v = card_route_judge_first(&route, s.fake, why, sizeof why);
            if (v == CARD_ROUTE_USE) {
                run_check(apis[i], NULL, 0, &base);
                (void)card_route_line_check(&base, NULL, line, sizeof line);
                say(line);
                v = card_route_judge(&route, &base, s.fake, why, sizeof why);
            }
            (void)card_route_line_verdict(apis[i], s.card, v, why, line, sizeof line);
            say(line);
            if (v == CARD_ROUTE_USE) {
                s.use = 1;
                snprintf(s.api, sizeof s.api, "%s", apis[i]);
                kept_verdict(apis[i], CARD_ROUTE_API_USE, route.renderer, why);
            } else if (route.ran) {
                kept_served();
                kept_verdict(apis[i], CARD_ROUTE_API_NOT, route.renderer, why);
            } else {
                /* the check's process or bridge program did not start or
                   answer: nothing is known of the chip, so nothing is
                   kept of the API, and the other would meet the same */
                if (route.unserved) {
                    kept_bridge(route.fail);
                } else {
                    say("nothing is kept of that check: the next start makes it again");
                }
                if (i + 1 < n) {
                    ico_diag_log("window: route: %s is not checked: the same bridge program "
                                 "would be asked",
                                 card_route_api_pretty(apis[i + 1]));
                }
                break;
            }
        }
        ico_diag_watchdog_pause(0);
        if (!s.use) {
            return backend;
        }
        break;
    }
    }
    /* the bridge of the game's own connection before the start's API is
       settled: one that does not come up leaves the start exactly as it is
       without the route */
    if (!bridge_up()) {
        return backend;
    }
    {
        CardRouteKeptApi *a = card_route_kept_api(&s.kept, s.api);
        a->starts = a->mark == CARD_ROUTE_MARK_STARTING ? a->starts + 1 : 1;
        a->mark = CARD_ROUTE_MARK_STARTING;
        kept_write();
    }
    if (f.chosen[0] == '\0' && strcmp(backend, s.api) != 0) {
        ico_diag_log("window: route: Graphics API Automatic starts on %s, the API the route "
                     "was accepted with (not on %s first)",
                     card_route_api_pretty(s.api), card_route_api_pretty(api_name(backend)));
        return s.api;
    }
    return backend;
}

int card_route_before_video(void)
{
    char how[120], fd[24];
    if (!s.use) {
        return 0;
    }
    if (s.onRoute) {
        /* a second video start in one run: the first one's bridge (its
           client, SDL's earlier connection, has left) is collected and a
           new one started */
        route_stop();
        s.onRoute = 0;
        if (!bridge_up()) {
            return 0;
        }
    } else if (!card_bridge_alive(&s.bridge, how, sizeof how)) {
        /* it answered when the start chose its API and has ended since */
        char w[300];
        snprintf(w, sizeof w,
                 "the bridge program for the game's own connection ended before "
                 "SDL's video start (%s)",
                 how);
        route_drop(w, 0);
        return 0;
    }
    snprintf(fd, sizeof fd, "%d", s.bridge.clientFd);
    (void)setenv("WAYLAND_SOCKET", fd, 1);
    if (getenv("WAYLAND_DISPLAY") == NULL) {
        /* SDL's Wayland driver starts only with a display named or a
           Wayland session; the connection is the socket's either way */
        (void)setenv("WAYLAND_DISPLAY", "wayland-0", 1);
    }
    ico_diag_log("window: route: SDL's video starts on Wayland through the game's own bridge "
                 "program (process %ld)",
                 s.bridge.pid);
    return 1;
}

void card_route_after_video(const char *driver)
{
    const int taken = getenv("WAYLAND_SOCKET") == NULL;
    if (!s.use) {
        return;
    }
    if (driver != NULL && strcmp(driver, "wayland") == 0 && taken) {
        s.onRoute = 1;
        s.bridge.clientFd = -1; /* SDL's now */
        kept_served();
        return;
    }
    {
        char w[300];
        snprintf(w, sizeof w, "SDL's video did not come up on Wayland through the bridge (%s%s)",
                 driver != NULL ? "it came up on " : "no video driver started",
                 driver != NULL ? driver : "");
        if (taken) {
            s.bridge.clientFd = -1; /* SDL took and closed it */
        } else {
            (void)unsetenv("WAYLAND_SOCKET");
        }
        route_drop(w, 1);
    }
}

static void route_renderer_up(const char *b, const char *renderer, int reach)
{
    char name[200], how[96];
    if (!s.onRoute) {
        return;
    }
    const CardRouteKeptApi *checked = card_route_kept_api(&s.kept, b);
    const char *was = checked != NULL ? checked->renderer : "";
    const int alive = card_bridge_alive(&s.bridge, how, sizeof how);
    (void)card_route_name(b, s.card, name, sizeof name);
    snprintf(s.now, sizeof s.now, "%s", b);
    s.upSeen = 1;
    if (strcmp(b, "opengl") != 0 && strcmp(b, "opengles") != 0) {
        s.now[0] = '\0';
        ico_diag_log("window: route: the renderer up is %s (%s), which does not go through "
                     "the primary node; the game's window stays on the route's connection",
                     card_route_api_pretty(b), renderer != NULL ? renderer : "no name");
        return;
    }
    ico_diag_log("window: route: in use: %s; the renderer up is %s: %s%s%s%s%s", name,
                 renderer != NULL && renderer[0] != '\0' ? renderer : "not named",
                 reach == ICO_GPU_REACH_CHIP        ? "the graphics chip"
                 : reach == ICO_GPU_REACH_HOST_SOFT ? "the virtual graphics device, ChromeOS's "
                                                      "side drawing with the processor"
                 : reach == ICO_GPU_REACH_PROCESSOR ? "the processor (Mesa did not take the node)"
                                                    : "not known",
                 was[0] != '\0' ? "; at the check it was " : "", was,
                 alive ? "" : "; the bridge program has ended ", alive ? "" : how);
    if (!ico_gpu_reach_reached(reach)) {
        s.dropped = 1;
        kept_verdict(b, CARD_ROUTE_API_NOT, renderer != NULL ? renderer : "",
                     "a start on it drew with the processor: Mesa did not take the node");
        return;
    }
    s.worked = 1;
    if (s.kept.looked) {
        s.kept.looked = 0;
        kept_write();
    }
    if (!s.markedUp && strcmp(b, s.api) == 0) {
        CardRouteKeptApi *a = card_route_kept_api(&s.kept, b);
        s.markedUp = 1;
        a->mark = CARD_ROUTE_MARK_UP;
        a->starts = 0;
        kept_write();
    }
}

void card_route_renderer_up(const char *backend, const char *renderer)
{
    const char *b = api_name(backend);
    const int reach = ico_gpu_reach_of(renderer), start = s.first == 0;
    char why[1100];
    snprintf(s.up, sizeof s.up, "%s", b);
    if (start) {
        s.first = reach == ICO_GPU_REACH_PROCESSOR || reach == ICO_GPU_REACH_HOST_SOFT ? -1 : 1;
        snprintf(s.firstUp, sizeof s.firstUp, "%s", b);
    }
    route_renderer_up(b, renderer, reach);
    /* Automatic ended on the processor: kept, so a choice by hand after it
       is not sent back to Automatic; not while an API that failed in use
       leaves the other for the next start */
    if (start && s.first < 0 && s.startChosen[0] == '\0' && s.kept.key[0] != '\0' &&
        !(s.dropped && route_next("", why, sizeof why) != NULL)) {
        s.kept.looked = 1;
        kept_write();
    }
}

const char *card_route_words(char *buf, size_t n)
{
    if (n == 0) {
        return buf;
    }
    buf[0] = '\0';
    if (s.onRoute && (!s.upSeen || s.now[0] != '\0')) {
        const size_t at = (size_t)snprintf(buf, n, ", route: ");
        if (at < n) {
            (void)card_route_name(s.upSeen ? s.now : s.api, s.card, buf + at, n - at);
        }
    }
    return buf;
}

int card_route_check_child_main(void)
{
    const char *v = getenv(CARD_ROUTE_CHECK_ENV);
    char api[16] = "";
    int fill = 0;
    if (v != NULL) {
        const size_t n = strcspn(v, " ");
        snprintf(api, sizeof api, "%.*s", (int)(n < sizeof api - 1 ? n : sizeof api - 1), v);
        fill = strcmp(v + n, " fill") == 0 ? 1 : strcmp(v + n, " video") == 0 ? 2 : 0;
    }
    if (strcmp(api, "opengl") != 0 && strcmp(api, "opengles") != 0) {
        printf("@@ fail the check's graphics API is not named\n");
        return 2;
    }
    /* the route's check: one black window with the game's title, the only
       thing of the check on screen; the usual path's measure: no window */
    return ico_gfx_check("wayland", api, "ICO",
                         fill == 1   ? ICO_GFX_CHECK_FILL
                         : fill == 2 ? ICO_GFX_CHECK_VIDEO
                                     : ICO_GFX_CHECK_SHORT);
}

#else /* every other build */

CardRouteHand card_route_by_hand(void)
{
    return CARD_ROUTE_HAND_NO;
}

const char *card_route_begin(const char *backend, bool (*have)(const char *name))
{
    (void)have;
    return backend;
}

int card_route_before_video(void)
{
    return 0;
}

void card_route_after_video(const char *driver)
{
    (void)driver;
}

void card_route_renderer_up(const char *backend, const char *renderer)
{
    (void)backend;
    (void)renderer;
}

const char *card_route_words(char *buf, size_t n)
{
    if (n > 0) {
        buf[0] = '\0';
    }
    return buf;
}

int card_route_check_child_main(void)
{
    return 2;
}

#endif
