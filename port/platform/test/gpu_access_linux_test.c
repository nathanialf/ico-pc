/*
 * port/platform/test/gpu_access_linux_test.c
 *
 * The graphics device's access on Linux (gpu_access_linux.c, issue 243)
 * over fake roots made under argv[1], with fake system calls (the node's
 * stat and open, the process's user and groups):
 *   notcros   no ChromeOS marks: ICO_GPU_ACCESS_NOT_CROS, the node's facts
 *             still read (openable), the summary without ChromeOS;
 *   nonode    ChromeOS's newer kind (cros-containers and the Baguette
 *             profile file) with no /dev/dri: ICO_GPU_ACCESS_NO_NODE, and
 *             with a /dev/dri holding card0 alone the same;
 *   nogroup   the node a character device of group render (993), the open
 *             refused, the user in neither the process's groups nor the
 *             database's render line: ICO_GPU_ACCESS_NO_GROUP, the log
 *             line naming the group, the refusal and every node;
 *   notlive   the same with the user listed in render's members (usermod
 *             -aG done, Linux not started again): ICO_GPU_ACCESS_NOT_LIVE;
 *             and listed through its first group in passwd too;
 *   openable  the process holds render and the open succeeds:
 *             ICO_GPU_ACCESS_OPENABLE (the container kind, by its token);
 *   denied    the process holds render and the open is still refused:
 *             ICO_GPU_ACCESS_DENIED;
 *   many      a process with 70 groups, the node's the 68th: asked of
 *             every group the process holds it (ICO_GPU_ACCESS_DENIED when
 *             the open is still refused, never no-group); with
 *             only the first 64 known, or the groups not read at all,
 *             ICO_GPU_ACCESS_GROUPS_UNREAD and "could not be determined";
 *             the real calls read every group of this process;
 *   bridge    ChromeOS's window bridge units: both template files found
 *             in systemd's user unit folders, one alone or none not;
 *   names     every case has a name; the text never runs past its buffer;
 *   env       the second log line (ico_gpu_access_env_text): the driver
 *             settings in the environment and the Vulkan drivers listed,
 *             exactly; none of either; a 16-byte buffer.
 * CPU only, Linux.  Exit 0 on success, 1 on a failure.
 */
#include "../gpu_access_linux.h"
#include "../../test/ico_check.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* --- the fakes ------------------------------------------------------------- */

static int s_nodeIsChar = 1;
static unsigned s_nodeGid = 993;
static int s_openErr = EACCES;
static unsigned s_uid = 1000, s_egid = 1000;
static unsigned s_groups[80] = {1000, 24, 27};
static int s_groupCount = 3;
static int s_groupsFail; /* the groups cannot be read */

/* a file under the fake root stands for the node: its group and kind are
   the fake's */
static int fakeStat(const char *path, int *isChar, unsigned *gid, int *err)
{
    struct stat st;

    if (stat(path, &st) != 0) {
        *err = errno;
        return -1;
    }
    *isChar = s_nodeIsChar;
    *gid = s_nodeGid;
    *err = 0;
    return 0;
}

static int fakeOpen(const char *path)
{
    (void)path;
    return s_openErr;
}

static unsigned fakeUid(void)
{
    return s_uid;
}

static unsigned fakeEgid(void)
{
    return s_egid;
}

/* the first max, and the count the process holds (the real call's
   contract) */
static int fakeGroups(unsigned *out, int max)
{
    if (s_groupsFail) {
        return -1;
    }
    for (int i = 0; i < s_groupCount && i < max; i++) {
        out[i] = s_groups[i];
    }
    return s_groupCount;
}

static int fakeInGroups(unsigned gid)
{
    if (s_groupsFail) {
        return -1;
    }
    for (int i = 0; i < s_groupCount; i++) {
        if (s_groups[i] == gid) {
            return 1;
        }
    }
    return 0;
}

/* without in_groups: answered from the first ICO_GPU_ACCESS_MAX_GROUPS */
static const IcoGpuAccessOs kFake = {fakeStat, fakeOpen, fakeUid, fakeEgid, fakeGroups, NULL};
/* with it: every group asked */
static const IcoGpuAccessOs kFakeAll = {fakeStat, fakeOpen,   fakeUid,
                                        fakeEgid, fakeGroups, fakeInGroups};

/* --- the fake roots ---------------------------------------------------------- */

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

static void put(const char *root, const char *rel, const char *text)
{
    char p[1024], dir[1024];
    snprintf(p, sizeof p, "%s%s", root, rel);
    snprintf(dir, sizeof dir, "%s", p);
    char *slash = strrchr(dir, '/');
    if (slash != NULL) {
        *slash = '\0';
        mkdirs(dir);
    }
    FILE *f = fopen(p, "w");
    CHECK(f != NULL, "cannot write %s", p);
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

/* a new fake root named name, with the passwd and group files */
static void root(char *out, size_t n, const char *name, const char *renderLine)
{
    char cmd[1200];
    snprintf(out, n, "%s/gpu_access_%s_%d", s_base, name, (int)getpid());
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", out);
    const int rc = system(cmd);
    (void)rc;
    mkdirs(out);
    put(out, "/etc/passwd",
        "root:x:0:0:root:/root:/bin/bash\n"
        "# a comment line\n"
        "player:x:1000:1000:Player,,,:/home/player:/bin/bash\n");
    char group[512];
    snprintf(group, sizeof group,
             "root:x:0:\nvideo:x:44:player\nplayer:x:1000:\n%s\nsudo:x:27:player\n", renderLine);
    put(out, "/etc/group", group);
}

static void cleanup(const char *path)
{
    char cmd[1200];
    snprintf(cmd, sizeof cmd, "rm -rf '%s'", path);
    const int rc = system(cmd);
    (void)rc;
}

static void defaults(void)
{
    s_nodeIsChar = 1;
    s_nodeGid = 993;
    s_openErr = EACCES;
    s_uid = 1000;
    s_egid = 1000;
    s_groups[0] = 1000;
    s_groups[1] = 24;
    s_groups[2] = 27;
    s_groupCount = 3;
    s_groupsFail = 0;
}

static void testNotCros(void)
{
    char r[700], text[1536], sum[256];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "notcros", "render:x:993:player");
    put(r, "/dev/dri/renderD128", "");
    put(r, "/dev/dri/card1", "");
    s_openErr = 0;
    s_groups[s_groupCount++] = 993;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NOT_CROS, "%d", (int)f.kase);
    CHECK(!f.cros && !f.crosNew);
    CHECK(f.opened && f.holds && f.listed);
    CHECK_STR(f.nodes, "card1 renderD128");
    ico_gpu_access_text(&f, text, sizeof text);
    CHECK(strncmp(text, "not ChromeOS's Linux environment; /dev/dri: card1 renderD128; ", 62) == 0,
          "%s", text);
    CHECK(strstr(text, "opened for reading and writing") != NULL, "%s", text);
    CHECK(strstr(text, "case: not ChromeOS's Linux environment") != NULL, "%s", text);
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum), "renderD128 openable");
    cleanup(r);
}

static void testNoNode(void)
{
    char r[700], text[1536], sum[256];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "nonode", "render:x:993:");
    put(r, "/opt/google/cros-containers/bin/sommelier", "");
    put(r, "/etc/profile.d/10-baguette-envs.sh", "");
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NO_NODE, "%d", (int)f.kase);
    CHECK(f.cros && f.crosNew && !f.driDir && !f.nodeExists);
    ico_gpu_access_text(&f, text, sizeof text);
    CHECK(strstr(text, "ChromeOS's Linux environment, the newer kind without a container (found: "
                       "/opt/google/cros-containers, /etc/profile.d/10-baguette-envs.sh); "
                       "/dev/dri: missing; /dev/dri/renderD128: missing (") != NULL,
          "%s", text);
    CHECK(strstr(text, "case: no graphics device node") != NULL, "%s", text);
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum),
              "ChromeOS Linux (newer kind), no renderD128 (/dev/dri: missing)");
    /* a /dev/dri with a card node alone */
    put(r, "/dev/dri/card0", "");
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NO_NODE && f.driDir);
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum),
              "ChromeOS Linux (newer kind), no renderD128 (/dev/dri: card0)");
    /* a renderD128 that is not a character device counts as none */
    put(r, "/dev/dri/renderD128", "");
    s_nodeIsChar = 0;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NO_NODE && f.nodeExists && !f.nodeChar);
    cleanup(r);
}

static void testNoGroup(void)
{
    char r[700], text[1536], sum[256];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "nogroup", "render:x:993:");
    put(r, "/opt/google/cros-containers/bin/sommelier", "");
    put(r, "/etc/profile.d/10-baguette-envs.sh", "");
    put(r, "/dev/dri/renderD128", "");
    put(r, "/dev/dri/card0", "");
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NO_GROUP, "%d", (int)f.kase);
    CHECK(!f.opened && !f.holds && !f.listed && f.openErr == EACCES);
    CHECK_STR(f.nodeGroup, "render");
    CHECK_STR(f.user, "player");
    ico_gpu_access_text(&f, text, sizeof text);
    CHECK(strstr(text, "/dev/dri: card0 renderD128; /dev/dri/renderD128: a character device, "
                       "group render (gid 993), not opened (") != NULL,
          "%s", text);
    CHECK(strstr(text, "this process: user 1000 (player), group 1000, groups 1000 24 27; holds the "
                       "node's group: no; the group database lists the user in it: no; case: "
                       "the node is not openable: the user is not in its group") != NULL,
          "%s", text);
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum),
              "ChromeOS Linux (newer kind), renderD128 not openable, group render not held");
    /* a gid the database does not name */
    s_nodeGid = 4242;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NO_GROUP && f.nodeGroup[0] == '\0');
    ico_gpu_access_text(&f, text, sizeof text);
    CHECK(strstr(text, "group gid 4242 (not in the group database)") != NULL, "%s", text);
    cleanup(r);
}

static void testNotLive(void)
{
    char r[700], sum[256];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "notlive", "render:x:993:someone,player");
    put(r, "/opt/google/cros-containers/bin/sommelier", "");
    put(r, "/dev/dri/renderD128", "");
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NOT_LIVE, "%d", (int)f.kase);
    CHECK(f.cros && !f.crosNew && f.listed && !f.holds);
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum),
              "ChromeOS Linux (container), renderD128 not openable, group render not held "
              "(added, not live)");
    cleanup(r);

    /* a name that only starts like the user's is not the user */
    root(r, sizeof r, "notlive2", "render:x:993:player2");
    put(r, "/opt/google/cros-containers/bin/sommelier", "");
    put(r, "/dev/dri/renderD128", "");
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NO_GROUP, "%d", (int)f.kase);
    cleanup(r);

    /* the node's group the user's first group in passwd */
    root(r, sizeof r, "notlive3", "render:x:993:");
    put(r, "/opt/google/cros-containers/bin/sommelier", "");
    put(r, "/dev/dri/renderD128", "");
    s_nodeGid = 1000;
    s_egid = 50;
    s_groups[0] = 50;
    s_groupCount = 1;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NOT_LIVE, "%d", (int)f.kase);
    CHECK_STR(f.nodeGroup, "player");
    cleanup(r);
}

static void testOpenable(void)
{
    char r[700], sum[256];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "openable", "render:x:993:player");
    put(r, "/dev/.container_token", "");
    put(r, "/dev/dri/renderD128", "");
    s_groups[s_groupCount++] = 993;
    s_openErr = 0;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_OPENABLE, "%d", (int)f.kase);
    CHECK(f.cros && !f.crosNew && f.holds && f.opened);
    CHECK_STR(f.crosWhy, "/dev/.container_token");
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum),
              "ChromeOS Linux (container), renderD128 openable");
    cleanup(r);
}

static void testDenied(void)
{
    char r[700], sum[256];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "denied", "render:x:993:player");
    put(r, "/dev/.container_token", "");
    put(r, "/dev/dri/renderD128", "");
    s_egid = 993;
    s_openErr = EPERM;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_DENIED, "%d", (int)f.kase);
    CHECK(f.holds && !f.opened && f.openErr == EPERM);
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum),
              "ChromeOS Linux (container), renderD128 not openable, group render held");
    cleanup(r);
}

/* more groups than the facts keep (64): the node's group is the 68th of 70 */
static void testManyGroups(void)
{
    char r[700], text[2048], sum[256];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "many", "render:x:993:");
    put(r, "/opt/google/cros-containers/bin/sommelier", "");
    put(r, "/dev/dri/renderD128", "");
    s_groupCount = 70;
    for (int i = 0; i < 70; i++) {
        s_groups[i] = 2000u + (unsigned)i;
    }
    s_groups[67] = 993;
    /* every group asked: held, so the refused open is not the group's
       (before, getgroups failed on such a user, no group was seen and the
       case was no-group) */
    ico_gpu_access_read(r, &kFakeAll, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_DENIED && f.holds && f.holdsKnown, "%d %d %d", (int)f.kase,
          f.holds, f.holdsKnown);
    CHECK(f.groupCount == ICO_GPU_ACCESS_MAX_GROUPS && f.groupTotal == 70, "%d %d", f.groupCount,
          f.groupTotal);
    ico_gpu_access_text(&f, text, sizeof text);
    CHECK(strstr(text, " 2063 and 6 more (70 in all); holds the node's group: yes;") != NULL, "%s",
          text);
    /* every group asked and the node's is none of them: no-group */
    s_groups[67] = 2067;
    ico_gpu_access_read(r, &kFakeAll, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_NO_GROUP && !f.holds && f.holdsKnown, "%d", (int)f.kase);
    /* among the first 64: held without asking further */
    s_groups[5] = 993;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_DENIED && f.holds && f.holdsKnown, "%d", (int)f.kase);
    s_groups[5] = 2005;
    /* only the first 64 known and the node's not among them: not guessed */
    s_groups[67] = 993;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_GROUPS_UNREAD && !f.holds && !f.holdsKnown, "%d", (int)f.kase);
    ico_gpu_access_text(&f, text, sizeof text);
    CHECK(strstr(text, "holds the node's group: could not be determined;") != NULL &&
              strstr(text, "case: the node is not openable, and whether the process holds its "
                           "group could not be determined") != NULL,
          "%s", text);
    CHECK_STR(ico_gpu_access_summary(&f, sum, sizeof sum),
              "ChromeOS Linux (container), renderD128 not openable, group render not known to be "
              "held (its groups could not all be read)");
    /* the groups not read at all: the same, with or without the full ask */
    s_groupsFail = 1;
    for (int k = 0; k < 2; k++) {
        ico_gpu_access_read(r, k ? &kFakeAll : &kFake, &f);
        CHECK(f.kase == ICO_GPU_ACCESS_GROUPS_UNREAD && f.groupCount == 0 && f.groupTotal == -1,
              "%d: %d %d %d", k, (int)f.kase, f.groupCount, f.groupTotal);
        ico_gpu_access_text(&f, text, sizeof text);
        CHECK(strstr(text, "groups not read (getgroups failed); holds the node's group: could "
                           "not be determined;") != NULL,
              "%s", text);
    }
    /* the effective group is known without the list */
    s_egid = 993;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_DENIED && f.holds && f.holdsKnown, "%d", (int)f.kase);
    /* an open that succeeds needs no group */
    s_egid = 1000;
    s_openErr = 0;
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.kase == ICO_GPU_ACCESS_OPENABLE, "%d", (int)f.kase);
    cleanup(r);

    /* the real calls on this process: the count getgroups reports whatever
       the room given, and each group of the list found by the full ask */
    {
        const IcoGpuAccessOs *os = ico_gpu_access_os_real();
        unsigned one[1] = {0}, some[ICO_GPU_ACCESS_MAX_GROUPS];
        const int want = getgroups(0, NULL);
        const int total1 = os->groups(one, 1);
        const int total = os->groups(some, ICO_GPU_ACCESS_MAX_GROUPS);

        CHECK(os->in_groups != NULL && total1 == want && total == want, "%d %d %d", total1, total,
              want);
        for (int i = 0; i < total && i < ICO_GPU_ACCESS_MAX_GROUPS; i++) {
            CHECK(os->in_groups(some[i]) == 1, "group %u", some[i]);
        }
    }
}

/* ChromeOS's window bridge units (ico_gpu_access_bridge_units): both
   template files, in any of systemd's user unit folders; one alone, or
   none, is not the bridge */
static void testBridgeUnits(void)
{
    char r[700];

    root(r, sizeof r, "bridge_none", "render:x:993:");
    CHECK(ico_gpu_access_bridge_units(r) == 0, "no unit files");
    put(r, "/usr/lib/systemd/user/sommelier@.service", "[Unit]\n");
    CHECK(ico_gpu_access_bridge_units(r) == 0, "the Wayland unit alone");
    put(r, "/usr/lib/systemd/user/sommelier-x@.service", "[Unit]\n");
    CHECK(ico_gpu_access_bridge_units(r) == 1, "both, where the package puts them");
    cleanup(r);
    root(r, sizeof r, "bridge_split", "render:x:993:");
    put(r, "/lib/systemd/user/sommelier@.service", "[Unit]\n");
    put(r, "/etc/systemd/user/sommelier-x@.service", "[Unit]\n");
    CHECK(ico_gpu_access_bridge_units(r) == 1, "in two of the folders");
    CHECK(strcmp(ICO_GPU_ACCESS_BRIDGE_WL, "sommelier@0.service") == 0 &&
              strcmp(ICO_GPU_ACCESS_BRIDGE_X, "sommelier-x@0.service") == 0,
          "the units' names");
    cleanup(r);
}

static void testNames(void)
{
    char r[700], small[24];
    IcoGpuAccessFacts f;

    for (int c = 0; c < (int)ICO_GPU_ACCESS_CASES; c++) {
        const char *n = ico_gpu_access_case_name((IcoGpuAccessCase)c);
        CHECK(n != NULL && n[0] != '\0' && strcmp(n, "?") != 0, "case %d", c);
    }
    defaults();
    root(r, sizeof r, "names", "render:x:993:");
    ico_gpu_access_read(r, &kFake, &f);
    memset(small, 'x', sizeof small);
    ico_gpu_access_text(&f, small, 16);
    CHECK(strlen(small) == 15 && small[16] == 'x');
    ico_gpu_access_summary(&f, small, 8);
    CHECK(strlen(small) == 7);
    cleanup(r);
    /* the real calls are there for the game */
    CHECK(ico_gpu_access_os_real() != NULL && ico_gpu_access_os_real()->open_rw != NULL);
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
    char r[700], empty[700], out[1024];

    root(r, sizeof r, "env", "render:x:993:");
    put(r, "/usr/share/vulkan/icd.d/virtio_icd.json", "{}");
    put(r, "/usr/share/vulkan/icd.d/lvp_icd.json", "{}");
    put(r, "/usr/share/vulkan/icd.d/README", "");
    ico_gpu_access_env_text(r, fakeEnv, out, sizeof out);
    CHECK_STR(out, "the driver settings in the environment: LIBGL_ALWAYS_SOFTWARE=\"1\", "
                   "VK_DRIVER_FILES=\"/usr/share/vulkan/icd.d/lvp_icd.json\"; Vulkan drivers "
                   "listed: /usr/share/vulkan/icd.d/lvp_icd.json, "
                   "/usr/share/vulkan/icd.d/virtio_icd.json");
    root(empty, sizeof empty, "env-empty", "render:x:993:");
    ico_gpu_access_env_text(empty, noEnv, out, sizeof out);
    CHECK_STR(out, "the driver settings in the environment: none; Vulkan drivers listed: none");
    char small[16];
    ico_gpu_access_env_text(r, fakeEnv, small, sizeof small);
    CHECK(strlen(small) < sizeof small, "cut at its buffer");
    cleanup(r);
    cleanup(empty);
}

/* whether ChromeOS's Files app hides the dumps folder: only on ChromeOS's
   Linux environment (fake roots), only under a dot folder */
static void testFilesHidden(void)
{
    static const char kUser[] = "/home/player/.local/share/ico-pc/ico-pc/dumps";
    char r[700];
    IcoGpuAccessFacts f;

    defaults();
    root(r, sizeof r, "files-plain", "render:x:993:player");
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(!f.cros && !ico_gpu_access_files_hidden(&f, kUser), "a plain Linux: no sentence");
    cleanup(r);
    root(r, sizeof r, "files-cros", "render:x:993:player");
    put(r, "/opt/google/cros-containers/bin/sommelier", "");
    ico_gpu_access_read(r, &kFake, &f);
    CHECK(f.cros && ico_gpu_access_files_hidden(&f, kUser), "under ~/.local");
    CHECK(ico_gpu_access_files_hidden(&f, ".config/dumps"), "a dot folder first");
    CHECK(!ico_gpu_access_files_hidden(&f, "/home/player/ico-pc-v0.12.7/user/dumps"),
          "a dot inside a name");
    CHECK(!ico_gpu_access_files_hidden(&f, "/home/player/./ico-pc/../games/dumps"), ". and ..");
    CHECK(!ico_gpu_access_files_hidden(&f, "") && !ico_gpu_access_files_hidden(&f, NULL) &&
              !ico_gpu_access_files_hidden(NULL, kUser),
          "nothing to go by");
    cleanup(r);
}

int main(int argc, char **argv)
{
    snprintf(s_base, sizeof s_base, "%s", argc > 1 ? argv[1] : ".");
    testNotCros();
    testNoNode();
    testNoGroup();
    testNotLive();
    testOpenable();
    testDenied();
    testManyGroups();
    testBridgeUnits();
    testNames();
    testEnv();
    testFilesHidden();
    return ico_check_summary("gpu_access_linux");
}
