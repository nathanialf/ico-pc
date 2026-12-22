/*
 * port/platform/test/window_soft_test.c
 *
 * The notice of a start whose pictures the processor draws, from the
 * system's facts to the words shown (window_soft.c, card_route_host.c,
 * card_route.c, gpu_access_linux.c, port/ui/soft_notice.c, issue 243), over
 * a fake root made under argv[1] with fake system calls, a faked [video]
 * backend, a primary node that is a link to /dev/null (CARD_ROUTE_DRI) and
 * a fake bridge program and check child, so no process is started:
 *   - the cases named one by one in main(): Vulkan by hand, OpenGL or
 *     OpenGL ES by hand, what else keeps the way shut, a failure that says
 *     nothing about the chip (no verdict made or replaced), a bridge program
 *     that never answers (asked in two starts, then not), starts that end
 *     before the renderer is up, verdicts of both APIs side by side, an
 *     accepted route dropped, a renderer changed by Apply, Revert and the
 *     countdown (window_switch.c itself, over window_switch_fakes.c), a
 *     setting that is not what is up;
 *   - every state (testStates): access x API at the start x API set now,
 *     applied or only set x each API's kept verdict x what each API does on
 *     the route x the bridge program x the APIs the build has x the APIs with
 *     the chip the usual way.  The box's words are held to what the next
 *     starts then do: one that gives no step only where a start on every
 *     setting draws with the processor; one that names a step only where
 *     that step looks at something and the boxes after it end on the chip
 *     or on one without a step, never round again.
 * CPU only, Linux.  Exit 0 on success, 1 on a failure.
 */
/* the facts are this test's, not the machine's */
#define ico_gpu_access_current real_gpu_access_current
#include "../gpu_access_linux.c"
#undef ico_gpu_access_current

#include <stdarg.h>
#include <stdbool.h>
#include <stdlib.h>

#include "../../diagnose/dg_child.h"
#include "../../test/ico_check.h"
#include "../../ui/popup.h"
#include "../../ui/soft_notice.h"
#include "../../ui/strings.h"
#include "../card_bridge.h"
#include "../card_route.h"
#include "../card_route_host.h"
#include "../gfx_check.h"
#include "../start_guard.h"
#include "../win_bridge.h"
#include "../window_soft.h"
#include "settings.h"
#include "window_switch_fakes.h"

/* --- the fakes ------------------------------------------------------------- */

static IcoGpuAccessFacts s_f;
static char s_base[400], s_log[8192], s_body[400];
static const char *s_chosen; /* [video] backend */
static int s_program, s_session, s_bridges, s_children, s_open;
static int s_serves; /* the bridge program starts and answers */
static int s_silent; /* it starts and never answers */
static int s_waitMs; /* what the waits for its answer would have taken */
static const char *s_version = "test";
static int s_noGles;
static int s_sets;      /* writes to the config: never */
static int s_norun;     /* the check's process does not start */
static int s_passes[2]; /* OpenGL ES, OpenGL: its check passes, the chip drawn on the route */
static int s_slow[2];   /* it passes, and SDL's later start on it (the look) does not */
static int s_usual;     /* bits as kNames: the APIs with the chip the usual way */
static int s_leaves;    /* the bridge answers and ends before SDL's video start */
static int s_noWayland; /* SDL does not come up on Wayland through the bridge */
static char s_renderer[80];
static char s_env[40]; /* the check child's mark: "opengles", "opengl fill" */
static int s_asked[2]; /* children asked on the route, by API */

static const char *const kNames[] = {"vulkan", "opengl", "opengles"};

const IcoGpuAccessFacts *ico_gpu_access_current(void);

const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    return &s_f;
}

const char *ico_config_get_string(const char *path, const char *def)
{
    return strcmp(path, "video.backend") == 0 && s_chosen != NULL ? s_chosen : def;
}

int ico_config_set_string(const char *path, const char *value);

int ico_config_set_string(const char *path, const char *value)
{
    (void)path;
    (void)value;
    s_sets++;
    return 0;
}

void ico_diag_log(const char *fmt, ...)
{
    const size_t at = strlen(s_log);
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(s_log + at, sizeof s_log - at, fmt, ap);
    va_end(ap);
    (void)snprintf(s_log + strlen(s_log), sizeof s_log - strlen(s_log), "\n");
}

void ico_diag_step(const char *fmt, ...)
{
    (void)fmt;
}

void ico_diag_watchdog_pause(int paused)
{
    (void)paused;
}

const char *ico_diag_version(void)
{
    return s_version;
}

int ico_host_logs_dir(char *out, size_t size)
{
    return snprintf(out, size, "%s/logs", s_base) < (int)size ? 0 : -1;
}

int win_bridge_program_find(const char *root, char *out, size_t size)
{
    (void)root;
    snprintf(out, size, "%s", s_program ? "/fake/sommelier" : "");
    return s_program;
}

WbSock win_bridge_probe_wayland(const char *path, int limitMs, double *secs)
{
    (void)path;
    (void)limitMs;
    (void)secs;
    return s_session ? WB_SOCK_ANSWERS : WB_SOCK_NOT_SET;
}

int start_guard_wayland_socket(const char *waylandDisplay, const char *runtimeDir, char *out,
                               size_t size)
{
    (void)waylandDisplay;
    (void)runtimeDir;
    snprintf(out, size, "/fake/wayland-0");
    return 0;
}

int card_bridge_start(const char *program, const char *card, const char *logPath, CardBridge *b,
                      char *why, size_t size)
{
    (void)program;
    (void)card;
    (void)logPath;
    (void)b;
    s_bridges++;
    if (s_serves || s_silent) {
        b->pid = 1;
        b->clientFd = 1;
        return 0;
    }
    snprintf(why, size, "the test's bridge never starts");
    return -1;
}

int card_bridge_client_inherit(const CardBridge *b, int on)
{
    (void)b;
    (void)on;
    return -1;
}

int card_bridge_alive(CardBridge *b, char *how, size_t size)
{
    (void)b;
    snprintf(how, size, "with status 1");
    return s_serves && !s_leaves;
}

int card_bridge_ready(CardBridge *b, int limitMs, char *how, size_t size)
{
    (void)b;
    if (s_silent) {
        s_waitMs += limitMs;
        snprintf(how, size, "it gave no answer in %d s", limitMs / 1000);
        return 0;
    }
    snprintf(how, size, "with status 1");
    return s_serves;
}

void card_bridge_stop(CardBridge *b, int waitMs, char *how, size_t size)
{
    b->pid = b->clientFd = -1;
    (void)waitMs;
    snprintf(how, size, "%s", "");
}

static int esOrGl(const char *env)
{
    return strncmp(env, "opengles", 8) == 0 ? 0 : 1;
}

int dg_child_run(const DgChildSpec *spec, DgChildResult *out)
{
    memset(out, 0, sizeof *out);
    out->end = DG_END_EXIT;
    s_env[0] = '\0';
    for (int i = 0; spec->envSet[i] != NULL; i++) {
        const size_t n = strlen(CARD_ROUTE_CHECK_ENV);
        if (strncmp(spec->envSet[i], CARD_ROUTE_CHECK_ENV "=", n + 1) == 0) {
            snprintf(s_env, sizeof s_env, "%s", spec->envSet[i] + n + 1);
        }
    }
    if (s_norun) {
        return -1;
    }
    s_children++;
    if (strstr(s_env, " fill") == NULL) {
        s_asked[esOrGl(s_env)]++;
    }
    return 0;
}

void dg_child_free(DgChildResult *r)
{
    (void)r;
}

const char *dg_child_get(const DgChildResult *r, const char *key)
{
    (void)r;
    const int fill = strstr(s_env, " fill") != NULL, look = strstr(s_env, " video") != NULL;
    const int a = esOrGl(s_env);
    if (!fill && !(s_passes[a] && !(look && s_slow[a]))) {
        return NULL; /* it ran, and reached no step */
    }
    return strcmp(key, "step") == 0            ? "measured"
           : strcmp(key, "device") == 0        ? (fill ? "llvmpipe (LLVM 19.1.7, 128 bits)"
                                                       : "virgl (Mesa Intel(R) UHD Graphics (JSL))")
           : strcmp(key, "present_shown") == 0 ? "5 of 5"
           : strcmp(key, "fill_ms") == 0       ? (fill ? "33.2" : "2.8")
                                               : NULL;
}

size_t dg_child_end_words(const DgChildResult *r, char *out, size_t size)
{
    (void)r;
    snprintf(out, size, "%s", "");
    return 0;
}

int ico_gfx_check(const char *video, const char *api, const char *title, IcoGfxCheckMode mode)
{
    (void)video;
    (void)api;
    (void)title;
    (void)mode;
    return 2;
}

bool rhi_soft_device(void);

bool rhi_soft_device(void)
{
    return strstr(s_renderer, "llvmpipe") != NULL;
}

const char *rhi_soft_device_name(void);

const char *rhi_soft_device_name(void)
{
    return s_renderer;
}

const char *rhi_adapter_name(void);

const char *rhi_adapter_name(void)
{
    return rhi_soft_device_name();
}

const char *ui_str(UiStrId id)
{
    return ui_strings_en[id];
}

int ui_popup_push_held(const char *title, const char *body, int seconds)
{
    (void)title;
    (void)seconds;
    snprintf(s_body, sizeof s_body, "%s", body);
    return 0;
}

int ui_popup_has_title(const char *title)
{
    (void)title;
    return 0;
}

/* --- the fake root --------------------------------------------------------- */

static int fakeStat(const char *path, int *isChar, unsigned *gid, int *err)
{
    struct stat st;
    if (stat(path, &st) != 0) {
        *err = errno;
        return -1;
    }
    *isChar = 1; /* a file stands for the node */
    *gid = 993;
    return 0;
}

static int fakeOpen(const char *path)
{
    (void)path;
    return s_open ? 0 : EACCES;
}

static unsigned fakeId(void)
{
    return 1000;
}

static int fakeGroups(unsigned *out, int max)
{
    if (max > 0) {
        out[0] = 1000;
    }
    return 1;
}

static const IcoGpuAccessOs kOs = {fakeStat, fakeOpen, fakeId, fakeId, fakeGroups, NULL};

static void put(const char *rel, const char *text)
{
    char p[600];
    snprintf(p, sizeof p, "%s%s", s_base, rel);
    for (char *c = p + strlen(s_base) + 1; *c != '\0'; c++) {
        if (*c == '/') {
            *c = '\0';
            (void)mkdir(p, 0755);
            *c = '/';
        }
    }
    FILE *f = fopen(p, "w");
    if (f == NULL) {
        CHECK(0, "cannot write %s", p);
    }
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

static void drop(const char *rel)
{
    char p[600];
    snprintf(p, sizeof p, "%s%s", s_base, rel);
    (void)unlink(p);
}

/* ChromeOS's Linux (or not), with the render node (or without) */
static void readRoot(int cros, int node, int opens)
{
    if (cros) {
        put("/dev/.container_token", "");
        put("/opt/google/cros-containers/x", "");
    } else {
        drop("/dev/.container_token");
        drop("/opt/google/cros-containers/x");
        char p[600];
        snprintf(p, sizeof p, "%s/opt/google/cros-containers", s_base);
        (void)rmdir(p);
    }
    if (node) {
        put("/dev/dri/renderD128", "");
    } else {
        drop("/dev/dri/renderD128");
    }
    s_open = opens;
    ico_gpu_access_read(s_base, &kOs, &s_f);
}

/* the primary node: a character device this test may open */
static void primary(int there)
{
    drop("/dev/dri/card0"); /* CARD_ROUTE_DRI is this folder (CMakeLists.txt) */
    if (there) {
        char p[600];
        snprintf(p, sizeof p, "%s/dev/dri/card0", s_base);
        CHECK(symlink("/dev/null", p) == 0, "link %s: %s", p, strerror(errno));
    }
}

static bool haveAll(const char *name)
{
    return !(s_noGles && strcmp(name, "opengles") == 0);
}

static int bitOf(const char *api)
{
    for (int i = 0; i < 3; i++) {
        if (strcmp(api, kNames[i]) == 0) {
            return 1 << i;
        }
    }
    return 0;
}

static const char *pretty(const char *api) /* the config's other spellings */
{
    return strcmp(api, "vk") == 0     ? "vulkan"
           : strcmp(api, "gl") == 0   ? "opengl"
           : strcmp(api, "gles") == 0 ? "opengles"
                                      : api;
}

static int s_route, s_tries; /* the window is on the route; the APIs the start looked at */
static const char *s_auto;   /* the renderer Automatic started, NULL by hand */

/* api comes up: the chip or the processor, as the world has it */
void switch_fake_reopened(const char *api)
{
    const int onIt = s_route && strcmp(api, "vulkan") != 0;
    const int chip = onIt ? s_passes[esOrGl(api)] : (s_usual & bitOf(api)) != 0;
    snprintf(s_renderer, sizeof s_renderer, "%s",
             !chip  ? "llvmpipe (LLVM 19.1.7, 128 bits)"
             : onIt ? "virgl (Mesa Intel(R) UHD Graphics (JSL))"
                    : "Mesa Intel(R) UHD Graphics (JSL)");
}

/* [video] backend is ignored: the start guard passes it over, or it did not
   start and Vulkan came up in its place */
static int s_passedOver;
/* the start ends before its renderer is up */
static int s_cut;

/* a whole start with [video] backend chosen, up to its renderer; 1 with
   the chip.  Automatic off the route walks as window_host.c does: the
   first API with the chip, else Vulkan again */
static int run(const char *chosen)
{
    const char *hand = pretty(chosen);
    const char *b = hand[0] != '\0' ? hand : "vulkan";
    s_chosen = chosen;
    s_log[0] = s_body[0] = '\0';
    s_tries = 0;
    const int asked = s_asked[0] + s_asked[1], bridges = s_bridges;
    b = card_route_begin(b, haveAll);
    CHECK(hand[0] == '\0' || strcmp(b, hand) == 0, "the choice %s stays (%s)", hand, b);
    s_route = card_route_before_video();
    if (s_route && !s_noWayland) {
        (void)unsetenv("WAYLAND_SOCKET"); /* SDL took it */
    }
    card_route_after_video(s_route && !s_noWayland ? "wayland" : "x11");
    (void)unsetenv("WAYLAND_SOCKET");
    (void)unsetenv("WAYLAND_DISPLAY");
    s_route = s_route && !s_noWayland;
    s_tries += s_asked[0] + s_asked[1] - asked > 0 || s_bridges > bridges;
    if (s_cut) {
        return 0;
    }
    if (hand[0] == '\0' && !(s_route && s_passes[esOrGl(b)])) {
        b = "vulkan";
        for (int i = 0; i < 3; i++) {
            if (haveAll(kNames[i])) {
                s_tries += i > 0;
                if (s_usual & (1 << i)) {
                    b = kNames[i];
                    break;
                }
            }
        }
    }
    if (hand[0] != '\0' && (!haveAll(b) || s_passedOver)) {
        b = "vulkan";
    }
    s_auto = hand[0] == '\0' ? b : NULL;
    switch_fake_reopened(b);
    switch_fake_world(b, s_noGles);
    card_route_renderer_up(b, s_renderer);
    return !rhi_soft_device();
}

/* Options > Graphics: the value set, and with apply the renderer changed by
   window_switch.c itself (Automatic: what it started this run, else Vulkan,
   as settings.c asks); 1 with the chip */
static int set(const char *chosen, int apply)
{
    s_chosen = chosen;
    if (!apply) {
        return !rhi_soft_device();
    }
    const char *api = pretty(chosen);
    CHECK(switch_fake(api[0] != '\0'   ? api
                      : s_auto != NULL ? s_auto
                                       : "vulkan",
                      UI_GFX_WHY_APPLY) == UI_GFX_SWITCH_DONE,
          "\"%s\" applied", chosen);
    return !rhi_soft_device();
}

static const char *box(void)
{
    s_body[0] = '\0';
    window_soft_again();
    return s_body;
}

/* the whole start, then the row in Options */
static void start(const char *chosen)
{
    (void)run(chosen);
    (void)box();
}

#define HAS(text, part)                                                                            \
    CHECK(strstr((text), (part)) != NULL, "\"%s\" is not in:\n%s", (part), (text))
#define LACKS(text, part) CHECK(strstr((text), (part)) == NULL, "\"%s\" is in:\n%s", (part), (text))
#define BOX(id, what)                                                                              \
    CHECK(strcmp(box(), ui_strings_en[id]) == 0, "%s: \"%s\"\nthe log:\n%s", what, s_body, s_log)

static void forget(void)
{
    drop("/logs/" CARD_ROUTE_FILE);
}

/* the kept file's text ("" none) */
static const char *kept(char *out, size_t size)
{
    char p[600];
    snprintf(p, sizeof p, "%s/logs/" CARD_ROUTE_FILE, s_base);
    FILE *f = fopen(p, "r");
    size_t n = 0;
    if (f != NULL) {
        n = fread(out, 1, size - 1, f);
        fclose(f);
    }
    out[n] = '\0';
    return out;
}

static void world(int es, int gl, int serves)
{
    s_passes[0] = es;
    s_passes[1] = gl;
    s_slow[0] = s_slow[1] = 0;
    s_serves = serves;
    s_norun = s_leaves = s_noWayland = s_usual = s_silent = s_passedOver = s_cut = 0;
}

/* a failure that says nothing about the chip: no verdict of an API made or
   touched, the next start looks again */
static void testTransient(void)
{
    char a[4096], b[4096];
    /* the check's process does not start */
    forget();
    world(1, 1, 1);
    CHECK(run("") == 1, "Automatic: the chip");
    HAS(kept(a, sizeof a), "opengles verdict use");
    s_norun = 1;
    start("opengl");
    BOX(UI_STR_SOFT_CHOSEN, "OpenGL by hand, the check not run");
    CHECK(strcmp(a, kept(b, sizeof b)) == 0, "the file as it was:\n%s", b);
    HAS(s_log, "nothing is kept of that check");
    CHECK(run("") == 0, "Automatic, no process this time");
    BOX(UI_STR_SOFT_NO_GROUP, "Automatic looked");
    HAS(kept(b, sizeof b), "opengles verdict use");
    start("vulkan");
    BOX(UI_STR_SOFT_NO_GROUP, "Automatic had looked in this Linux: not sent back to it");
    s_norun = 0;
    CHECK(run("") == 1, "and the next start on Automatic is on the chip");
    start("vulkan");
    BOX(UI_STR_SOFT_CHOSEN, "Automatic had the chip since");
    /* the bridge program: known to serve no Graphics API this time */
    forget();
    CHECK(run("") == 1, "Automatic: the chip");
    s_serves = 0;
    start("opengl");
    BOX(UI_STR_SOFT_NO_GROUP, "OpenGL by hand, no bridge: Automatic would ask the same one");
    HAS(s_log, "the bridge program did not serve when it was last asked");
    HAS(kept(b, sizeof b), "opengles verdict use");
    HAS(b, "opengl verdict unknown");
    HAS(b, "bridge unserved 1\n");
    s_serves = 1;
    CHECK(run("") == 1, "Automatic again: the chip, as before");
    HAS(kept(b, sizeof b), "bridge unserved 0\n");
    s_serves = 0;
    CHECK(run("") == 0, "its later start without the bridge");
    BOX(UI_STR_SOFT_NO_GROUP, "Automatic looked");
    start("vulkan");
    BOX(UI_STR_SOFT_NO_GROUP, "Vulkan after that is not sent back to Automatic");
    HAS(s_log, "a start on Automatic in this Linux looked at all it has");
    s_serves = 1;
    CHECK(run("opengl") == 1, "OpenGL by hand on the chip");
    HAS(kept(b, sizeof b), "automatic looked 0\n");
}

/* a bridge program that does not serve is asked in two starts in a row and
   then left alone; the waits by a clock of the test's own */
static void testBridge(void)
{
    static const char *const kStarts[] = {"", "opengl", "opengles", ""};
    char b[4096];
    for (int accepted = 0; accepted < 2; accepted++) {
        forget();
        world(1, 1, 1);
        if (accepted) {
            CHECK(run("") == 1, "accepted before");
        }
        s_silent = 1;
        s_waitMs = 0;
        const int asked = s_bridges;
        for (int i = 0; i < 8; i++) {
            start(kStarts[i % 4]);
            BOX(UI_STR_SOFT_NO_GROUP, "a bridge that never answers");
            const int n = i + 1 < CARD_ROUTE_BRIDGE_MAX ? i + 1 : CARD_ROUTE_BRIDGE_MAX;
            CHECK(s_bridges - asked == n && s_waitMs == n * 10000,
                  "start %d: asked %d times, %d ms", i, s_bridges - asked, s_waitMs);
        }
        HAS(s_log, "did not serve the last 2 starts (not asked again until Linux starts anew");
        HAS(kept(b, sizeof b), accepted ? "opengles verdict use" : "opengles verdict unknown");
        s_silent = 0;
        CHECK(run("") == 0, "it is not asked again in this Linux");
        s_version = "another";
        CHECK(run("") == 1, "another version asks again, and has the chip");
        s_version = "test";
    }
    /* not in a row: always asked again */
    forget();
    world(1, 1, 1);
    for (int i = 0; i < 6; i++) {
        s_silent = i % 2 == 0;
        CHECK(run("") == !s_silent, "start %d", i);
    }
    /* it answers and ends before SDL's video start */
    s_silent = 0;
    s_leaves = 1;
    for (int i = 0; i < 4; i++) {
        const int asked = s_bridges;
        CHECK(run("") == 0, "start %d without its bridge", i);
        CHECK((s_bridges > asked) == (i < CARD_ROUTE_BRIDGE_MAX), "start %d", i);
        HAS(kept(b, sizeof b), "opengles verdict use\nopengles mark checked\nopengles starts 0");
    }
}

/* starts on the route that end before the renderer is up */
static void testCut(void)
{
    char t[4096];
    forget();
    world(1, 1, 1);
    s_cut = 1;
    for (int i = 1; i <= CARD_ROUTE_STARTS_MAX; i++) {
        (void)run("");
        char want[80];
        snprintf(want, sizeof want, "opengles mark starting\nopengles starts %d\n", i);
        HAS(kept(t, sizeof t), want);
    }
    s_cut = 0;
    const int es = s_asked[0];
    CHECK(run("") == 1 && strcmp(switch_fake_running(), "opengl") == 0 && s_asked[0] == es,
          "the third start leaves OpenGL ES alone and takes OpenGL (%s)", switch_fake_running());
    /* one alone is forgotten once a start comes up */
    forget();
    s_cut = 1;
    (void)run("");
    s_cut = 0;
    CHECK(run("") == 1, "the next start comes up");
    HAS(kept(t, sizeof t), "opengles mark up\nopengles starts 0\n");
}

/* each API's verdict beside the other's */
static void testBoth(void)
{
    char t[4096];
    forget();
    world(0, 1, 1);
    start("opengles");
    BOX(UI_STR_SOFT_CHOSEN, "OpenGL ES by hand, declined");
    CHECK(run("opengl") == 1, "OpenGL by hand, accepted");
    HAS(kept(t, sizeof t), "opengles verdict not");
    HAS(t, "opengl verdict use");
    const int es = s_asked[0];
    CHECK(run("") == 1 && s_asked[0] == es, "Automatic: on OpenGL, OpenGL ES not asked again");
    /* the accepted one dropped: SDL does not come up on Wayland */
    s_noWayland = 1;
    start("opengl");
    BOX(UI_STR_SOFT_NO_GROUP, "both declined by now");
    HAS(kept(t, sizeof t), "opengles verdict not");
    HAS(t, "opengl verdict not");
    s_noWayland = 0;
    const int asked = s_asked[0] + s_asked[1];
    start("");
    CHECK(s_asked[0] + s_asked[1] == asked, "no check window on a later start");
    BOX(UI_STR_SOFT_NO_GROUP, "Automatic, both declined");
    /* the renderer turns out the processor's */
    forget();
    world(1, 0, 1);
    CHECK(run("") == 1, "Automatic on OpenGL ES");
    CHECK(set("opengl", 1) == 0, "OpenGL applied: the processor");
    HAS(kept(t, sizeof t), "opengles verdict use");
    HAS(t, "opengl verdict not");
    BOX(UI_STR_SOFT_CHOSEN, "OpenGL applied, the processor's");
    /* the later look at an accepted one fails: Automatic has the other */
    forget();
    world(1, 1, 1);
    CHECK(run("") == 1, "Automatic on OpenGL ES");
    s_slow[0] = 1;
    CHECK(run("") == 0, "its later start fails");
    BOX(UI_STR_SOFT_NEXT, "the next start has OpenGL to look at");
    HAS(kept(t, sizeof t), "automatic looked 0\n");
    CHECK(run("") == 1, "and takes it");
    HAS(kept(t, sizeof t), "opengles verdict not");
}

/* the renderer changed and the setting changed in the same run */
static void testSwitch(void)
{
    static const char *const kFrom[] = {"", "opengl"};
    for (size_t i = 0; i < 2; i++) {
        forget();
        world(1, 1, 1);
        CHECK(run(kFrom[i]) == 1, "from \"%s\": the chip", kFrom[i]);
        CHECK(box()[0] == '\0', "no box on the chip");
        CHECK(set("vulkan", 1) == 0, "Vulkan applied: the processor");
        BOX(UI_STR_SOFT_CHOSEN, "Vulkan applied on the route");
        HAS(s_log, "set by hand (Vulkan) and the processor draws with Vulkan");
        (void)set("opengl", 0);
        BOX(UI_STR_SOFT_NEXT, "OpenGL set again, not applied");
        HAS(s_log, "OpenGL is set and not in use, the processor draws with Vulkan");
        (void)set("", 0);
        BOX(UI_STR_SOFT_NEXT, "Automatic set, not applied");
        if (set("", 1) == 0) { /* by hand at the start: Automatic starts Vulkan */
            BOX(UI_STR_SOFT_NEXT, "Automatic applied");
        }
        CHECK(run("") == 1, "started again: the chip");
    }
    forget();
    start("vulkan");
    BOX(UI_STR_SOFT_CHOSEN, "Vulkan at the start");
    (void)set("", 1);
    BOX(UI_STR_SOFT_NEXT, "Automatic applied after Vulkan at the start");
    /* a setting that is known to have no way to the chip is not a reason to
       start again: Vulkan, and an API declined in this Linux */
    forget();
    world(0, 1, 1);
    start("opengles");
    (void)set("vulkan", 0);
    BOX(UI_STR_SOFT_CHOSEN, "Vulkan set, not applied, the node closed");
    (void)set("opengl", 0);
    BOX(UI_STR_SOFT_NEXT, "OpenGL set, not looked at yet");
    start("vulkan");
    (void)set("opengles", 0);
    BOX(UI_STR_SOFT_CHOSEN, "OpenGL ES set, declined before");
}

/* a Linux that is not ChromeOS's: the box speaks of the renderer that is up,
   which window_switch.c names after an apply, a revert and a timeout */
static void testUp(void)
{
    static const int kBack[] = {UI_GFX_WHY_REVERT, UI_GFX_WHY_TIMEOUT};
    forget();
    readRoot(0, 1, 0);
    /* a working Vulkan, the start on OpenGL by hand, on the processor */
    world(0, 0, 1);
    s_usual = 1;
    start("opengl");
    BOX(UI_STR_SOFT_CHOSEN, "OpenGL by hand");
    (void)set("vulkan", 0);
    BOX(UI_STR_SOFT_NEXT, "the row on Vulkan, never tried");
    LACKS(s_log, "draws with Vulkan");
    CHECK(run("vulkan") == 1, "which has the chip");
    /* the choice at the start did not come up: Vulkan did in its place */
    s_usual = 0;
    s_passedOver = 1;
    start("opengl");
    BOX(UI_STR_SOFT_CHOSEN, "OpenGL set, Vulkan up");
    HAS(s_log, "set by hand (OpenGL) and the processor draws with Vulkan");
    s_passedOver = 0;
    /* Vulkan kept, OpenGL on trial and back */
    s_usual = 4;
    for (size_t i = 0; i < 2; i++) {
        CHECK(run("") == 1, "Automatic: OpenGL ES");
        (void)set("vulkan", 1);
        BOX(UI_STR_SOFT_CHOSEN, "Vulkan kept");
        CHECK(switch_fake("opengl", UI_GFX_WHY_APPLY) == UI_GFX_SWITCH_DONE, "OpenGL on trial");
        BOX(UI_STR_SOFT_NEXT, "OpenGL up, Vulkan still the setting");
        CHECK(switch_fake("vulkan", kBack[i]) == UI_GFX_SWITCH_DONE, "back");
        BOX(UI_STR_SOFT_CHOSEN, "Vulkan up again");
        /* one that does not start: Vulkan stays the one up */
        switch_fake_fails(1);
        CHECK(switch_fake("opengl", UI_GFX_WHY_APPLY) == UI_GFX_SWITCH_FAILED, "no OpenGL");
        BOX(UI_STR_SOFT_CHOSEN, "Vulkan up as before");
    }
    /* the same API on a card the processor stands for: no step known */
    s_usual = 1;
    CHECK(run("") == 1, "Automatic: Vulkan");
    s_usual = 0;
    CHECK(switch_fake("vulkan", UI_GFX_WHY_APPLY) == UI_GFX_SWITCH_DONE, "another card");
    BOX(UI_STR_SOFT_GENERIC, "Automatic and Vulkan as at the start, the processor now");
    readRoot(1, 1, 0);
}

/* --- every state ----------------------------------------------------------- */

static int anyChip(void) /* a start on some setting draws with the chip */
{
    char t[4096];
    int any = 0;
    kept(t, sizeof t);
    for (int c = 0; c < 4 && !any; c++) {
        any = (c == 0 || haveAll(kNames[c - 1])) && run(c == 0 ? "" : kNames[c - 1]);
        put("/logs/" CARD_ROUTE_FILE, t);
    }
    return any;
}

static int isBox(UiStrId id)
{
    return strcmp(s_body, ui_strings_en[id]) == 0;
}

/* The box's step taken, and the next box's: every step looks at something,
   and the way ends on the chip or on a box that says it did not work.
   After that, with the render node closed, a choice by hand is not sent to
   Automatic again. */
static void follow(int c, const char *set1, int closed, const char *what)
{
    int next = c == UI_SOFT_NEXT;
    const char *setting = next ? set1 : "";
    for (int i = 0; i < 4; i++) {
        const int chip = run(setting);
        CHECK(setting[0] != '\0' || chip || s_tries > 0, "%s: step %d: Automatic looked at nothing",
              what, i);
        if (chip) {
            return;
        }
        (void)box();
        if (!isBox(UI_STR_SOFT_CHOSEN) && !isBox(UI_STR_SOFT_NEXT)) {
            if (closed) {
                CHECK(!anyChip(), "%s: a setting has the chip", what);
                (void)run("vulkan");
                (void)box();
                CHECK(isBox(UI_STR_SOFT_NO_GROUP), "%s: sent round again: %s", what, s_body);
            }
            return;
        }
        next = isBox(UI_STR_SOFT_NEXT);
        setting = next ? setting : "";
    }
    CHECK(0, "%s: the steps do not end", what);
}

static void testStates(void)
{
    static const char *const kSet[] = {"", "vulkan", "opengl", "opengles"};
    static const char *const kAccess[] = {"not ChromeOS", "no node", "openable", "closed"};
    static const char *const kVerdict[] = {"unknown", "use", "not"};
    int seen[4][UI_SOFT_CASES], boxes = 0;
    char key[600] = "", t[4096];

    memset(seen, 0, sizeof seen);
    for (int access = 0; access < 4; access++) {
        const int closed = access == 3;
        readRoot(access > 0, access != 1, access == 2);
        if (closed) { /* the key of this Linux, from a file the game wrote */
            forget();
            world(1, 1, 1);
            (void)run("");
            kept(t, sizeof t);
            const char *k = strstr(t, "key ");
            CHECK(k != NULL, "a kept file");
            snprintf(key, sizeof key, "%.*s", k != NULL ? (int)strcspn(k, "\n") : 0,
                     k != NULL ? k : "");
        }
        /* the world: closed: each API on the route and the bridge; else the
           APIs with the chip the usual way */
        for (int w = 0; w < 8; w++) {
            if (access == 1 && w > 0) {
                break; /* no device: no chip */
            }
            for (int v = 0; v < (closed ? 9 : 1); v++) {
                for (int st = 0; st < 4; st++) {
                    for (int now = 0; now < 8; now++) { /* set; set and applied */
                        for (int build = 0; build < 2; build++) {
                            s_noGles = build;
                            forget();
                            world(closed && (w & 1), closed && (w & 2), !(closed && (w & 4)));
                            s_usual = closed ? 0 : w;
                            if (closed && v > 0) {
                                char file[1200];
                                snprintf(file, sizeof file,
                                         "ico card route 2\n%s\nopengles verdict %s\nopengles mark "
                                         "checked\nopengl verdict %s\nopengl mark checked\n",
                                         key, kVerdict[v % 3], kVerdict[v / 3]);
                                put("/logs/" CARD_ROUTE_FILE, file);
                            }
                            if ((st > 0 && !haveAll(kSet[st])) ||
                                (now % 4 > 0 && !haveAll(kSet[now % 4]))) {
                                continue;
                            }
                            (void)run(kSet[st]);
                            if (set(kSet[now % 4], now / 4)) {
                                continue; /* the chip: no box */
                            }
                            char words[400];
                            snprintf(words, sizeof words, "%s", box());
                            int c = 0;
                            for (int i = 0; i < UI_SOFT_CASES; i++) {
                                char b[400];
                                c = strcmp(words,
                                           ui_soft_notice_body((UiSoftCase)i, b, sizeof b)) == 0
                                        ? i
                                        : c;
                            }
                            char what[300];
                            snprintf(
                                what, sizeof what,
                                "%s, world %d, kept es %s gl %s, started on \"%s\", now \"%s\"%s, "
                                "build %d: case %d",
                                kAccess[access], w, kVerdict[v % 3], kVerdict[v / 3], kSet[st],
                                kSet[now % 4], now / 4 ? " applied" : "", build, c);
                            seen[access][c]++;
                            boxes++;
                            const int step = c == UI_SOFT_CHOSEN || c == UI_SOFT_NEXT;
                            CHECK((c == UI_SOFT_NO_NODE) == (access == 1), "%s", what);
                            if (step) {
                                CHECK(c != UI_SOFT_CHOSEN || now % 4 > 0, "%s: chosen by hand",
                                      what);
                                follow(c, kSet[now % 4], closed, what);
                            } else {
                                CHECK(!anyChip(), "%s: a setting has the chip", what);
                            }
                        }
                    }
                }
            }
        }
    }
    s_noGles = 0;
    for (int a = 0; a < 4; a++) {
        printf("window_soft_test: %s:", kAccess[a]);
        for (int c = 0; c < UI_SOFT_CASES; c++) {
            printf(" %d", seen[a][c]);
        }
        printf("\n");
    }
    printf("window_soft_test: %d boxes held to what the next starts do\n", boxes);
}

int main(int argc, char **argv)
{
    static const char *const kVulkan[] = {"vulkan", "vk"};

    if (argc > 1) {
        CHECK(chdir(argv[1]) == 0, "%s: %s", argv[1], strerror(errno));
    }
    snprintf(s_base, sizeof s_base, "window_soft_root"); /* CARD_ROUTE_DRI is under it */
    (void)mkdir(s_base, 0755);
    (void)unsetenv("SDL_VIDEODRIVER");
    (void)unsetenv("SDL_VIDEO_DRIVER");
    (void)unsetenv(CARD_ROUTE_FAKE_HOST_ENV);
    put("/etc/passwd", "player:x:1000:1000::/home/player:/bin/bash\n");
    put("/etc/group", "render:x:993:\n");
    put("/logs/" CARD_ROUTE_FILE, "");
    forget(); /* no verdict of an earlier run */
    s_program = s_session = 1;

    /* the closed node, Vulkan by hand */
    readRoot(1, 1, 0);
    CHECK(s_f.kase == ICO_GPU_ACCESS_NO_GROUP, "the facts: %d", (int)s_f.kase);
    primary(1);
    world(1, 1, 1);
    for (size_t i = 0; i < sizeof kVulkan / sizeof kVulkan[0]; i++) {
        start(kVulkan[i]);
        HAS(s_log, "is not tried: the Graphics API chosen is Vulkan");
        HAS(s_log, "Automatic would check others at a start");
        BOX(UI_STR_SOFT_CHOSEN, "Vulkan by hand");
    }
    /* the start's own notice, once a run */
    s_body[0] = '\0';
    window_soft_start("vulkan");
    CHECK(strcmp(s_body, ui_strings_en[UI_STR_SOFT_CHOSEN]) == 0, "at the start: %s", s_body);
    CHECK(s_bridges == 0 && s_children == 0, "nothing was started (%d, %d)", s_bridges, s_children);

    /* what else keeps the way shut: Automatic would not help */
    s_program = 0;
    start("vulkan");
    BOX(UI_STR_SOFT_NO_GROUP, "no program");
    s_program = 1;
    s_session = 0;
    start("vulkan");
    BOX(UI_STR_SOFT_NO_GROUP, "no session");
    HAS(s_log, "Automatic has nothing more to try: the session's Wayland socket");
    s_session = 1;
    primary(0);
    start("vulkan");
    BOX(UI_STR_SOFT_NO_GROUP, "no card");
    primary(1);

    /* Automatic: both tried, declined, and kept so */
    world(0, 0, 1);
    start("");
    CHECK(s_children == 2, "Automatic: both tried (%d)", s_children);
    BOX(UI_STR_SOFT_NO_GROUP, "Automatic");
    LACKS(s_log, "set by hand");
    start("vulkan");
    BOX(UI_STR_SOFT_NO_GROUP, "Vulkan after Automatic was declined");
    HAS(s_log, "a start on Automatic in this Linux looked at all it has");
    start("opengl");
    BOX(UI_STR_SOFT_NO_GROUP, "OpenGL after Automatic was declined");
    forget();

    /* OpenGL or OpenGL ES by hand, tried alone and declined */
    static const struct {
        const char *chosen, *own;
    } kGl[] = {
        {"opengl", "OpenGL"}, {"gl", "OpenGL"}, {"opengles", "OpenGL ES"}, {"gles", "OpenGL ES"}};

    for (size_t i = 0; i < sizeof kGl / sizeof kGl[0]; i++) {
        char want[160];
        snprintf(want, sizeof want, "set by hand (%s) and the processor draws with %s", kGl[i].own,
                 kGl[i].own);
        for (int again = 0; again < 2; again++) { /* checked, then the kept verdict */
            const int before = s_children;
            start(kGl[i].chosen);
            CHECK((s_children > before) == (again == 0), "%s, start %d: %d children", kGl[i].chosen,
                  again, s_children - before);
            BOX(UI_STR_SOFT_CHOSEN, kGl[i].chosen);
            HAS(s_log, want);
        }
        forget();
    }
    /* both declined by hand, one after the other */
    start("opengl");
    start("opengles");
    BOX(UI_STR_SOFT_NO_GROUP, "the second declined too");
    HAS(s_log, "Automatic has nothing more to try: checked earlier in this Linux");
    {
        const int before = s_children;
        start("");
        CHECK(s_children == before, "Automatic after both checks nothing");
        BOX(UI_STR_SOFT_NO_GROUP, "Automatic after both");
    }
    forget();
    /* a build with the one API */
    s_noGles = 1;
    start("opengl");
    BOX(UI_STR_SOFT_NO_GROUP, "no OpenGL ES in the build");
    s_noGles = 0;

    testTransient();
    testBridge();
    testCut();
    testBoth();
    testSwitch();
    testUp();

    /* no device from ChromeOS; a node that opens; not ChromeOS */
    forget();
    world(0, 0, 1);
    readRoot(1, 0, 0);
    start("vulkan");
    BOX(UI_STR_SOFT_NO_NODE, "no node");
    for (int cros = 1; cros >= 0; cros--) {
        const UiStrId plain = cros ? UI_STR_SOFT_UNKNOWN : UI_STR_SOFT_GENERIC;
        readRoot(cros, 1, cros);
        CHECK(s_f.cros == cros, "ChromeOS %d", cros);
        start("vulkan");
        BOX(UI_STR_SOFT_CHOSEN, "Vulkan by hand, Automatic has others to look at");
        LACKS(s_body, "Chromebook");
        start("");
        BOX(plain, "Automatic looked at every one");
        (void)set("opengl", 1);
        BOX(plain, "and one applied after that");
        if (!cros) {
            LACKS(s_log, "route");
        }
    }
    testStates();
    CHECK(s_sets == 0, "the config was written %d times", s_sets);
    return ico_check_summary("window_soft");
}
