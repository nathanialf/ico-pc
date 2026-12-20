/*
 * port/platform/test/gpu_fix_linux_test.c
 *
 * The one-press fix for the graphics device's group in ChromeOS's Linux
 * environment (gpu_fix_linux.c, issue 243) over facts made here, fake
 * roots under argv[1] (sudo and usermod as empty executable files) and a
 * fake runner that records what it was asked to run.  No test runs sudo or
 * usermod: the real runner is driven with /bin/sh alone.
 *   cases     every access case but "not in the group", and the group case
 *             off ChromeOS: nothing offered, nothing run;
 *   names     a group or user name the command may not carry: nothing
 *             offered, nothing run; ico_gpu_fix_name_ok's edges;
 *   nosudo    no sudo or no usermod under the root: nothing offered,
 *             nothing run;
 *   password  `sudo -n true` (exactly that argv) fails or does not start:
 *             nothing offered; it succeeds: offered, the command shown;
 *   gate      the plan offered and the button not pressed (0, 2, -1):
 *             nothing run; a plan that offers nothing with the button: not
 *             run either;
 *   apply     the button: the runner gets exactly sudo -n usermod -aG
 *             <group> <user>, once; status 0 is done, another status or a
 *             runner that did not start is failed, with its words;
 *   runner    the real runner: an exit status and the first line of the
 *             error output kept, a program that is not there is 127;
 *   env       the environment's driver settings and the Vulkan drivers
 *             listed (gpu_access_linux.c ico_gpu_access_env_text).
 * CPU only, Linux.  Exit 0 on success, 1 on a failure.
 */
#include "../gpu_fix_linux.h"
#include "../../test/ico_check.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* --- the fake runner ------------------------------------------------------- */

static int s_calls;
static char s_argv[8][8][64]; /* the calls' argv (8 words of up to 63 bytes) */
static int s_argc[8];
static int s_probeStatus; /* what `sudo -n true` ends with */
static int s_probeStarts = 1;
static int s_fixStatus;
static int s_fixStarts = 1;

static int fakeRun(const char *const argv[], int *status, char *err, size_t errSize)
{
    const int k = s_calls < 8 ? s_calls : 7;
    int n = 0;

    for (; argv[n] != NULL && n < 8; n++) {
        snprintf(s_argv[k][n], sizeof s_argv[k][n], "%s", argv[n]);
    }
    s_argc[k] = n;
    s_calls++;
    const int probe = n == 3 && strcmp(argv[2], "true") == 0;
    if (!(probe ? s_probeStarts : s_fixStarts)) {
        *status = -1;
        snprintf(err, errSize, "could not start: fake");
        return -1;
    }
    *status = probe ? s_probeStatus : s_fixStatus;
    snprintf(err, errSize, "%s", *status != 0 ? "fake: a refusal" : "");
    return 0;
}

static void resetRunner(void)
{
    s_calls = 0;
    memset(s_argc, 0, sizeof s_argc);
    s_probeStatus = 0;
    s_probeStarts = 1;
    s_fixStatus = 0;
    s_fixStarts = 1;
}

static int argvIs(int call, const char *const want[])
{
    int n = 0;

    for (; want[n] != NULL; n++) {
        if (n >= s_argc[call] || strcmp(s_argv[call][n], want[n]) != 0) {
            return 0;
        }
    }
    return n == s_argc[call];
}

/* --- the fake roots -------------------------------------------------------- */

static char s_base[512];

static void mkdirs(const char *path)
{
    char p[1024];
    snprintf(p, sizeof p, "%s", path);
    for (char *s = p + 1; *s != '\0'; s++) {
        if (*s == '/') {
            *s = '\0';
            (void)mkdir(p, 0755);
            *s = '/';
        }
    }
    (void)mkdir(p, 0755);
}

static void put(const char *root, const char *rel, const char *text, int exec)
{
    char p[1024], dir[1024];
    snprintf(p, sizeof p, "%s%s", root, rel);
    snprintf(dir, sizeof dir, "%s", p);
    char *slash = strrchr(dir, '/');
    if (slash != NULL) {
        *slash = '\0';
        mkdirs(dir);
    }
    FILE *fp = fopen(p, "w");
    if (fp != NULL) {
        fputs(text, fp);
        fclose(fp);
    }
    (void)chmod(p, exec ? 0755 : 0644);
}

/* a root with sudo and usermod (both, one of them, or none) */
static const char *makeRoot(const char *name, int sudo, int usermod)
{
    static char root[8][600];
    static int next;
    char *r = root[next++ % 8];

    snprintf(r, 600, "%s/gpu_fix_test/%s", s_base, name);
    mkdirs(r);
    if (sudo) {
        put(r, ICO_GPU_FIX_SUDO, "", 1);
    }
    if (usermod) {
        put(r, ICO_GPU_FIX_USERMOD, "", 1);
    }
    return r;
}

/* the facts of a ChromeOS start whose user is not in the node's group */
static IcoGpuAccessFacts noGroupFacts(void)
{
    IcoGpuAccessFacts f;

    memset(&f, 0, sizeof f);
    f.cros = 1;
    f.crosNew = 1;
    f.nodeExists = 1;
    f.nodeChar = 1;
    f.nodeGid = 993;
    snprintf(f.nodeGroup, sizeof f.nodeGroup, "render");
    f.uid = 1000;
    snprintf(f.user, sizeof f.user, "alice");
    f.holdsKnown = 1;
    f.kase = ICO_GPU_ACCESS_NO_GROUP;
    return f;
}

/* --- the cases ------------------------------------------------------------- */

static void testCases(void)
{
    const char *root = makeRoot("cases", 1, 1);
    const IcoGpuAccessCase others[] = {ICO_GPU_ACCESS_NOT_CROS, ICO_GPU_ACCESS_NO_NODE,
                                       ICO_GPU_ACCESS_NOT_LIVE, ICO_GPU_ACCESS_DENIED,
                                       ICO_GPU_ACCESS_OPENABLE, ICO_GPU_ACCESS_GROUPS_UNREAD};
    IcoGpuFixPlan p;

    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        IcoGpuAccessFacts f = noGroupFacts();
        f.kase = others[i];
        resetRunner();
        ico_gpu_fix_plan(&f, root, fakeRun, &p);
        CHECK(p.offer == ICO_GPU_FIX_NOT_HERE && s_calls == 0, "case %d: offer %d, %d runs",
              (int)others[i], (int)p.offer, s_calls);
    }
    /* the group case off ChromeOS (an ordinary Linux desktop) */
    IcoGpuAccessFacts f = noGroupFacts();
    f.cros = 0;
    resetRunner();
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    CHECK(p.offer == ICO_GPU_FIX_NOT_HERE && s_calls == 0, "off ChromeOS: offer %d, %d runs",
          (int)p.offer, s_calls);
    resetRunner();
    ico_gpu_fix_plan(NULL, root, fakeRun, &p);
    CHECK(p.offer == ICO_GPU_FIX_NOT_HERE && s_calls == 0, "no facts: offer %d", (int)p.offer);
}

static void testNames(void)
{
    const char *root = makeRoot("names", 1, 1);
    const char *bad[] = {"",      "-g",  "ren der",   "a;b",
                         "$USER", "a/b", "r\xc3\xa9", "abcdefghijklmnopqrstuvwxyz0123456"};
    const char *good[] = {"render", "video", "_x", "a.b-c_9", "abcdefghijklmnopqrstuvwxyz012345"};
    IcoGpuFixPlan p;

    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        CHECK(!ico_gpu_fix_name_ok(bad[i]), "\"%s\" taken", bad[i]);
        IcoGpuAccessFacts f = noGroupFacts();
        snprintf(f.nodeGroup, sizeof f.nodeGroup, "%s", bad[i]);
        resetRunner();
        ico_gpu_fix_plan(&f, root, fakeRun, &p);
        CHECK(p.offer == ICO_GPU_FIX_BAD_NAME && s_calls == 0, "group \"%s\": offer %d, %d runs",
              bad[i], (int)p.offer, s_calls);
        f = noGroupFacts();
        snprintf(f.user, sizeof f.user, "%s", bad[i]);
        resetRunner();
        ico_gpu_fix_plan(&f, root, fakeRun, &p);
        CHECK(p.offer == ICO_GPU_FIX_BAD_NAME && s_calls == 0, "user \"%s\": offer %d, %d runs",
              bad[i], (int)p.offer, s_calls);
    }
    for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) {
        CHECK(ico_gpu_fix_name_ok(good[i]), "\"%s\" refused", good[i]);
    }
    CHECK(!ico_gpu_fix_name_ok(NULL), "NULL taken");
}

static void testNoSudo(void)
{
    const char *roots[] = {makeRoot("none", 0, 0), makeRoot("sudo-only", 1, 0),
                           makeRoot("usermod-only", 0, 1)};
    IcoGpuFixPlan p;

    for (int i = 0; i < 3; i++) {
        IcoGpuAccessFacts f = noGroupFacts();
        resetRunner();
        ico_gpu_fix_plan(&f, roots[i], fakeRun, &p);
        CHECK(p.offer == ICO_GPU_FIX_NO_SUDO && s_calls == 0, "root %d: offer %d, %d runs", i,
              (int)p.offer, s_calls);
    }
    /* sudo there but not executable */
    const char *r = makeRoot("sudo-not-exec", 0, 1);
    put(r, ICO_GPU_FIX_SUDO, "", 0);
    IcoGpuAccessFacts f = noGroupFacts();
    resetRunner();
    ico_gpu_fix_plan(&f, r, fakeRun, &p);
    CHECK(p.offer == ICO_GPU_FIX_NO_SUDO && s_calls == 0, "sudo not executable: offer %d",
          (int)p.offer);
}

static void testPassword(void)
{
    const char *root = makeRoot("password", 1, 1);
    const char *const probe[] = {ICO_GPU_FIX_SUDO, "-n", "true", NULL};
    IcoGpuAccessFacts f = noGroupFacts();
    IcoGpuFixPlan p;

    resetRunner();
    s_probeStatus = 1; /* sudo: a password is required */
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    CHECK(p.offer == ICO_GPU_FIX_SUDO_PASSWORD && s_calls == 1 && argvIs(0, probe) &&
              p.probeStatus == 1,
          "password: offer %d, %d runs, status %d", (int)p.offer, s_calls, p.probeStatus);
    resetRunner();
    s_probeStarts = 0;
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    CHECK(p.offer == ICO_GPU_FIX_SUDO_PASSWORD && p.probeStatus == -1 &&
              strstr(p.probeErr, "could not start") != NULL,
          "not started: offer %d, status %d, \"%s\"", (int)p.offer, p.probeStatus, p.probeErr);
    resetRunner();
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    CHECK(p.offer == ICO_GPU_FIX_OFFER && s_calls == 1 && argvIs(0, probe) && p.probeStatus == 0,
          "no password: offer %d, %d runs", (int)p.offer, s_calls);
    CHECK_STR(p.shown, "sudo usermod -aG render alice");
}

static void testGate(void)
{
    const char *root = makeRoot("gate", 1, 1);
    IcoGpuAccessFacts f = noGroupFacts();
    IcoGpuFixPlan p;
    char err[160];
    int status = 7;
    const int notPressed[] = {0, 2, -1};

    resetRunner();
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    for (int i = 0; i < 3; i++) {
        const IcoGpuFixResult r =
            ico_gpu_fix_apply(&p, notPressed[i], fakeRun, &status, err, sizeof err);
        CHECK(r == ICO_GPU_FIX_NOT_CONFIRMED && s_calls == 1 && status == -1 && err[0] == '\0',
              "button %d: result %d, %d runs (the probe alone), status %d", notPressed[i], (int)r,
              s_calls, status);
    }
    /* a plan that offers nothing: the button runs nothing either */
    resetRunner();
    s_probeStatus = 1;
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    const IcoGpuFixResult r = ico_gpu_fix_apply(&p, 1, fakeRun, &status, err, sizeof err);
    CHECK(r == ICO_GPU_FIX_NOT_OFFERED && s_calls == 1, "not offered: result %d, %d runs", (int)r,
          s_calls);
    const char *argv[7];
    CHECK(ico_gpu_fix_argv(&p, argv) == -1, "argv for a plan that offers nothing");
    CHECK(ico_gpu_fix_apply(NULL, 1, fakeRun, &status, err, sizeof err) == ICO_GPU_FIX_NOT_OFFERED,
          "no plan");
}

static void testApply(void)
{
    const char *root = makeRoot("apply", 1, 1);
    const char *const want[] = {ICO_GPU_FIX_SUDO, "-n", ICO_GPU_FIX_USERMOD, "-aG", "render",
                                "alice",          NULL};
    IcoGpuAccessFacts f = noGroupFacts();
    IcoGpuFixPlan p;
    char err[160];
    int status;

    resetRunner();
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    IcoGpuFixResult r = ico_gpu_fix_apply(&p, 1, fakeRun, &status, err, sizeof err);
    CHECK(r == ICO_GPU_FIX_DONE && status == 0 && s_calls == 2 && argvIs(1, want),
          "done: result %d, status %d, %d runs", (int)r, status, s_calls);
    resetRunner();
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    s_fixStatus = 6; /* usermod: the group does not exist */
    r = ico_gpu_fix_apply(&p, 1, fakeRun, &status, err, sizeof err);
    CHECK(r == ICO_GPU_FIX_FAILED && status == 6 && strcmp(err, "fake: a refusal") == 0,
          "failed: result %d, status %d, \"%s\"", (int)r, status, err);
    resetRunner();
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    s_fixStarts = 0;
    r = ico_gpu_fix_apply(&p, 1, fakeRun, &status, err, sizeof err);
    CHECK(r == ICO_GPU_FIX_FAILED && status == -1 && strstr(err, "could not start") != NULL,
          "not started: result %d, status %d, \"%s\"", (int)r, status, err);
    /* another group's name is carried as it is */
    f = noGroupFacts();
    snprintf(f.nodeGroup, sizeof f.nodeGroup, "video");
    resetRunner();
    ico_gpu_fix_plan(&f, root, fakeRun, &p);
    (void)ico_gpu_fix_apply(&p, 1, fakeRun, &status, err, sizeof err);
    const char *const wantVideo[] = {ICO_GPU_FIX_SUDO, "-n", ICO_GPU_FIX_USERMOD, "-aG", "video",
                                     "alice",          NULL};
    CHECK(argvIs(1, wantVideo), "the node's group by name");
    for (int i = 0; i < ICO_GPU_FIX_OFFERS; i++) {
        CHECK(strcmp(ico_gpu_fix_offer_name((IcoGpuFixOffer)i), "?") != 0, "offer %d unnamed", i);
    }
    for (int i = 0; i < ICO_GPU_FIX_RESULTS; i++) {
        CHECK(strcmp(ico_gpu_fix_result_name((IcoGpuFixResult)i), "?") != 0, "result %d unnamed",
              i);
    }
}

static void testRunner(void)
{
    const char *const fails[] = {"/bin/sh", "-c", "echo first words >&2; echo second >&2; exit 3",
                                 NULL};
    const char *const ok[] = {"/bin/sh", "-c", "exit 0", NULL};
    const char *const missing[] = {"/nonexistent/gpu_fix_test_program", NULL};
    char err[64];
    int status = 0;

    CHECK(ico_gpu_fix_run_real(fails, &status, err, sizeof err) == 0 && status == 3, "status %d",
          status);
    CHECK_STR(err, "first words");
    CHECK(ico_gpu_fix_run_real(ok, &status, err, sizeof err) == 0 && status == 0 && err[0] == '\0',
          "ok: status %d \"%s\"", status, err);
    CHECK(ico_gpu_fix_run_real(missing, &status, err, sizeof err) == 0 && status == 127,
          "missing: status %d", status);
}

static const char *fakeEnv(const char *name)
{
    if (strcmp(name, "LIBGL_ALWAYS_SOFTWARE") == 0) {
        return "1";
    }
    if (strcmp(name, "VK_DRIVER_FILES") == 0) {
        return "/usr/share/vulkan/icd.d/lvp_icd.json";
    }
    return NULL;
}

static const char *noEnv(const char *name)
{
    (void)name;
    return NULL;
}

static void testEnv(void)
{
    const char *root = makeRoot("env", 0, 0);
    char out[1024];

    put(root, "/usr/share/vulkan/icd.d/virtio_icd.json", "{}", 0);
    put(root, "/usr/share/vulkan/icd.d/lvp_icd.json", "{}", 0);
    put(root, "/usr/share/vulkan/icd.d/README", "", 0);
    ico_gpu_access_env_text(root, fakeEnv, out, sizeof out);
    CHECK_STR(out, "the driver settings in the environment: LIBGL_ALWAYS_SOFTWARE=\"1\", "
                   "VK_DRIVER_FILES=\"/usr/share/vulkan/icd.d/lvp_icd.json\"; Vulkan drivers "
                   "listed: /usr/share/vulkan/icd.d/lvp_icd.json, "
                   "/usr/share/vulkan/icd.d/virtio_icd.json");
    const char *empty = makeRoot("env-empty", 0, 0);
    ico_gpu_access_env_text(empty, noEnv, out, sizeof out);
    CHECK_STR(out, "the driver settings in the environment: none; Vulkan drivers listed: none");
    char small[16];
    ico_gpu_access_env_text(root, fakeEnv, small, sizeof small);
    CHECK(strlen(small) < sizeof small, "cut at its buffer");
}

int main(int argc, char **argv)
{
    snprintf(s_base, sizeof s_base, "%s", argc > 1 ? argv[1] : ".");
    testCases();
    testNames();
    testNoSudo();
    testPassword();
    testGate();
    testApply();
    testRunner();
    testEnv();
    return ico_check_summary("gpu_fix_linux");
}
