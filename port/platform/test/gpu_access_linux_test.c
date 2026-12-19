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
 *   names     every case has a name; the text never runs past its buffer.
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
static unsigned s_groups[8] = {1000, 24, 27};
static int s_groupCount = 3;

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

static int fakeGroups(unsigned *out, int max)
{
    int k = 0;
    for (int i = 0; i < s_groupCount && k < max; i++) {
        out[k++] = s_groups[i];
    }
    return k;
}

static const IcoGpuAccessOs kFake = {fakeStat, fakeOpen, fakeUid, fakeEgid, fakeGroups};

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

int main(int argc, char **argv)
{
    snprintf(s_base, sizeof s_base, "%s", argc > 1 ? argv[1] : ".");
    testNotCros();
    testNoNode();
    testNoGroup();
    testNotLive();
    testOpenable();
    testDenied();
    testNames();
    return ico_check_summary("gpu_access_linux");
}
