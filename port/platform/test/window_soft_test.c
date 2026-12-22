/*
 * port/platform/test/window_soft_test.c
 *
 * The notice of a start whose pictures the processor draws, from the
 * system's facts to the words shown (window_soft.c, card_route_host.c,
 * card_route.c, gpu_access_linux.c, port/ui/soft_notice.c, issue 243), over
 * a fake root made under argv[1] with fake system calls, a faked [video]
 * backend, a primary node that is a link to /dev/null (CARD_ROUTE_DRI) and
 * a bridge program that never starts, so no check child runs:
 *   - ChromeOS's Linux, the render node closed, Vulkan chosen by hand (each
 *     spelling the config takes): the way is not tried, the log names the
 *     choice as the reason, and the notice at the start and from Options
 *     names Automatic and does not say that no setting helps; the backend
 *     and the config stay as they are;
 *   - the same on Automatic: the way is tried (its bridge fails here) and
 *     the notice is the one that asks for the log;
 *   - Vulkan chosen after that, in the same Linux: Automatic's way is known
 *     to be declined, so the notice does not send the player to it;
 *   - Vulkan chosen with no bridge program, a session that does not answer,
 *     or no primary node: the same;
 *   - Vulkan chosen where ChromeOS gives no device: the flag's steps;
 *   - a render node that opens: not known;
 *   - not ChromeOS: the general words, nothing logged of the way.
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

/* --- the fakes ------------------------------------------------------------- */

static IcoGpuAccessFacts s_f;
static char s_base[400], s_log[8192], s_body[400];
static const char *s_chosen; /* [video] backend */
static int s_program, s_session, s_bridges, s_children, s_open;

const IcoGpuAccessFacts *ico_gpu_access_current(void);

const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    return &s_f;
}

const char *ico_config_get_string(const char *path, const char *def)
{
    return strcmp(path, "video.backend") == 0 && s_chosen != NULL ? s_chosen : def;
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
    return "test";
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
    snprintf(how, size, "never started");
    return 0;
}

int card_bridge_ready(CardBridge *b, int limitMs, char *how, size_t size)
{
    (void)limitMs;
    return card_bridge_alive(b, how, size);
}

void card_bridge_stop(CardBridge *b, int waitMs, char *how, size_t size)
{
    (void)b;
    (void)waitMs;
    snprintf(how, size, "%s", "");
}

int dg_child_run(const DgChildSpec *spec, DgChildResult *out)
{
    (void)spec;
    memset(out, 0, sizeof *out);
    s_children++;
    return -1;
}

void dg_child_free(DgChildResult *r)
{
    (void)r;
}

const char *dg_child_get(const DgChildResult *r, const char *key)
{
    (void)r;
    (void)key;
    return NULL;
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
    return true;
}

const char *rhi_soft_device_name(void);

const char *rhi_soft_device_name(void)
{
    return "llvmpipe (LLVM 19.1.7, 128 bits)";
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
    CHECK(f != NULL, "cannot write %s", p);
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
    (void)name;
    return true;
}

/* one start with [video] backend chosen, then the row in Options */
static void start(const char *chosen)
{
    const char *backend = chosen != NULL && chosen[0] != '\0' ? chosen : "vulkan";
    s_chosen = chosen;
    s_log[0] = s_body[0] = '\0';
    CHECK(strcmp(card_route_begin(backend, haveAll), backend) == 0, "the backend stays %s",
          backend);
    window_soft_again();
}

#define HAS(text, part)                                                                            \
    CHECK(strstr((text), (part)) != NULL, "\"%s\" is not in:\n%s", (part), (text))
#define LACKS(text, part) CHECK(strstr((text), (part)) == NULL, "\"%s\" is in:\n%s", (part), (text))

int main(int argc, char **argv)
{
    static const char *const kVulkan[] = {"vulkan", "vk"};
    const char *chosenWords = ui_strings_en[UI_STR_SOFT_CHOSEN];
    const char *logWords = ui_strings_en[UI_STR_SOFT_NO_GROUP];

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
    drop("/logs/" CARD_ROUTE_FILE); /* no verdict of an earlier run */
    s_program = s_session = 1;

    /* the closed node, Vulkan by hand */
    readRoot(1, 1, 0);
    CHECK(s_f.kase == ICO_GPU_ACCESS_NO_GROUP, "the facts: %d", (int)s_f.kase);
    primary(1);
    for (size_t i = 0; i < sizeof kVulkan / sizeof kVulkan[0]; i++) {
        start(kVulkan[i]);
        HAS(s_log, "is not tried: the Graphics API chosen is Vulkan");
        HAS(s_log, "the Graphics API chosen is the one reason");
        CHECK(card_route_by_hand() == 1, "%s: by hand", kVulkan[i]);
        CHECK(strcmp(s_body, chosenWords) == 0, "%s: %s", kVulkan[i], s_body);
        LACKS(s_body, "No setting");
        CHECK(strcmp(s_chosen, kVulkan[i]) == 0, "the choice stays");
    }
    /* the start's own notice, once a run */
    s_body[0] = '\0';
    window_soft_start("Vulkan");
    CHECK(strcmp(s_body, chosenWords) == 0, "at the start: %s", s_body);
    CHECK(s_bridges == 0 && s_children == 0, "nothing was started (%d, %d)", s_bridges, s_children);

    /* what else keeps the way shut: Automatic would not help */
    s_program = 0;
    start("vulkan");
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, logWords) == 0, "no program: %s", s_body);
    s_program = 1;
    s_session = 0;
    start("vulkan");
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, logWords) == 0, "no session: %s", s_body);
    HAS(s_log, "Graphics API Automatic would not try it either: the session's Wayland socket");
    s_session = 1;
    primary(0);
    start("vulkan");
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, logWords) == 0, "no card: %s", s_body);
    primary(1);

    /* Automatic: tried, declined, and kept so */
    start("");
    CHECK(s_bridges > 0, "Automatic: tried");
    CHECK(s_children == 0, "no child without a bridge (%d)", s_children);
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, logWords) == 0, "Automatic: %s", s_body);
    LACKS(s_log, "Graphics API chosen");
    start("vulkan");
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, logWords) == 0,
          "Vulkan after Automatic was declined: %s", s_body);
    HAS(s_log, "Graphics API Automatic would not try it either: checked earlier in this Linux");
    drop("/logs/" CARD_ROUTE_FILE);

    /* no device from ChromeOS; a node that opens; not ChromeOS */
    readRoot(1, 0, 0);
    start("vulkan");
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, ui_strings_en[UI_STR_SOFT_NO_NODE]) == 0,
          "no node: %s", s_body);
    readRoot(1, 1, 1);
    start("vulkan");
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, ui_strings_en[UI_STR_SOFT_UNKNOWN]) == 0,
          "openable: %s", s_body);
    readRoot(0, 1, 0);
    CHECK(!s_f.cros, "not ChromeOS");
    start("vulkan");
    CHECK(card_route_by_hand() == 0 && strcmp(s_body, ui_strings_en[UI_STR_SOFT_GENERIC]) == 0,
          "not ChromeOS: %s", s_body);
    LACKS(s_log, "route");
    return ico_check_summary("window_soft");
}
