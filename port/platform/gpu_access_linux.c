/*
 * port/platform/gpu_access_linux.c: see gpu_access_linux.h.
 */
#include "gpu_access_linux.h"

#if ICO_GPU_ACCESS_BUILD

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define GA_PATH 1024

/* --- the real calls ------------------------------------------------------- */

static int realStat(const char *path, int *isChar, unsigned *gid, int *err)
{
    struct stat st;

    if (stat(path, &st) != 0) {
        *err = errno;
        return -1;
    }
    *isChar = S_ISCHR(st.st_mode) ? 1 : 0;
    *gid = (unsigned)st.st_gid;
    *err = 0;
    return 0;
}

static int realOpen(const char *path)
{
    const int fd = open(path, O_RDWR | O_CLOEXEC);

    if (fd < 0) {
        return errno != 0 ? errno : EACCES;
    }
    close(fd);
    return 0;
}

static unsigned realUid(void)
{
    return (unsigned)getuid();
}

static unsigned realEgid(void)
{
    return (unsigned)getegid();
}

/* every supplementary group of the process in a buffer of the count
   getgroups reports (a fixed one fails with EINVAL on a user with more
   groups than it holds); *n the count, NULL with *n 0 for none, NULL with
   *n -1 when they could not be read.  The caller frees it. */
static gid_t *allGroups(int *n)
{
    *n = -1;
    for (int tries = 0; tries < 3; tries++) {
        const int want = getgroups(0, NULL);
        if (want < 0) {
            return NULL;
        }
        if (want == 0) {
            *n = 0;
            return NULL;
        }
        gid_t *g = malloc((size_t)want * sizeof *g);
        if (g == NULL) {
            return NULL;
        }
        const int got = getgroups(want, g);
        if (got >= 0) {
            *n = got;
            return g;
        }
        free(g); /* the list grew between the two calls: once more */
    }
    return NULL;
}

static int realGroups(unsigned *out, int max)
{
    int n;
    gid_t *g = allGroups(&n);

    for (int i = 0; i < n && i < max; i++) {
        out[i] = (unsigned)g[i];
    }
    free(g);
    return n;
}

static int realInGroups(unsigned gid)
{
    int n, in = 0;
    gid_t *g = allGroups(&n);

    for (int i = 0; i < n && !in; i++) {
        in = (unsigned)g[i] == gid;
    }
    free(g);
    return n < 0 ? -1 : in;
}

static const IcoGpuAccessOs s_real = {realStat, realOpen,   realUid,
                                      realEgid, realGroups, realInGroups};

const IcoGpuAccessOs *ico_gpu_access_os_real(void)
{
    return &s_real;
}

/* --- the files under the root ---------------------------------------------- */

static void joinRoot(char *out, size_t n, const char *root, const char *path)
{
    size_t r = root != NULL ? strlen(root) : 0;

    while (r > 0 && root[r - 1] == '/') {
        r--;
    }
    snprintf(out, n, "%.*s%s", (int)r, root != NULL ? root : "", path);
}

static int exists(const char *root, const char *path)
{
    char p[GA_PATH];
    struct stat st;

    joinRoot(p, sizeof p, root, path);
    return lstat(p, &st) == 0;
}

/* the field'th ':'-separated field of line (0 first) into out, 0 or -1 */
static int field(const char *line, int index, char *out, size_t n)
{
    const char *s = line;

    for (int i = 0; i < index; i++) {
        s = strchr(s, ':');
        if (s == NULL) {
            return -1;
        }
        s++;
    }
    size_t len = strcspn(s, ":\n");
    if (len >= n) {
        len = n - 1;
    }
    memcpy(out, s, len);
    out[len] = '\0';
    return 0;
}

/* <root>/etc/passwd: the name and first group of uid; 0 found */
static int passwdUser(const char *root, unsigned uid, char *name, size_t n, unsigned *gid)
{
    char p[GA_PATH], line[1024], f[64];
    FILE *fp;
    int found = -1;

    joinRoot(p, sizeof p, root, "/etc/passwd");
    fp = fopen(p, "r");
    if (fp == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, fp) != NULL) {
        if (line[0] == '#' || field(line, 2, f, sizeof f) != 0 ||
            strtoul(f, NULL, 10) != (unsigned long)uid) {
            continue;
        }
        (void)field(line, 0, name, n);
        if (field(line, 3, f, sizeof f) == 0) {
            *gid = (unsigned)strtoul(f, NULL, 10);
        }
        found = 0;
        break;
    }
    fclose(fp);
    return found;
}

/* whether user is a word of the comma list members */
static int inList(const char *members, const char *user)
{
    const size_t u = strlen(user);
    const char *s = members;

    if (u == 0) {
        return 0;
    }
    while (*s != '\0') {
        const size_t len = strcspn(s, ",\n");
        if (len == u && strncmp(s, user, u) == 0) {
            return 1;
        }
        s += len;
        if (*s == ',') {
            s++;
        } else {
            break;
        }
    }
    return 0;
}

/* <root>/etc/group: gid's name, and whether user is in its member list */
static void groupEntry(const char *root, unsigned gid, const char *user, char *name, size_t n,
                       int *member)
{
    char p[GA_PATH], line[4096], f[64], members[4000];
    FILE *fp;

    name[0] = '\0';
    *member = 0;
    joinRoot(p, sizeof p, root, "/etc/group");
    fp = fopen(p, "r");
    if (fp == NULL) {
        return;
    }
    while (fgets(line, sizeof line, fp) != NULL) {
        if (line[0] == '#' || field(line, 2, f, sizeof f) != 0 || f[0] == '\0' ||
            strtoul(f, NULL, 10) != (unsigned long)gid) {
            continue;
        }
        (void)field(line, 0, name, n);
        if (field(line, 3, members, sizeof members) == 0) {
            *member = inList(members, user);
        }
        break;
    }
    fclose(fp);
}

static int cmpName(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

/* every renderD* and card* in <root>/dev/dri, sorted, space-separated */
static void listNodes(const char *root, IcoGpuAccessFacts *f)
{
    char p[GA_PATH];
    char names[24][32];
    int n = 0;
    DIR *d;
    struct dirent *e;

    joinRoot(p, sizeof p, root, "/dev/dri");
    d = opendir(p);
    f->driDir = d != NULL;
    if (d == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL && n < 24) {
        /* a longer name is no device node of this kind: left out */
        if ((strncmp(e->d_name, "renderD", 7) == 0 || strncmp(e->d_name, "card", 4) == 0) &&
            strlen(e->d_name) < sizeof names[0]) {
            memcpy(names[n++], e->d_name, strlen(e->d_name) + 1);
        }
    }
    closedir(d);
    qsort(names, (size_t)n, sizeof names[0], cmpName);
    size_t at = 0;
    for (int i = 0; i < n && at + 1 < sizeof f->nodes; i++) {
        const int w =
            snprintf(f->nodes + at, sizeof f->nodes - at, "%s%s", i > 0 ? " " : "", names[i]);
        if (w < 0) {
            break;
        }
        at += (size_t)w < sizeof f->nodes - at ? (size_t)w : sizeof f->nodes - at - 1;
    }
}

void ico_gpu_access_read(const char *root, const IcoGpuAccessOs *os, IcoGpuAccessFacts *f)
{
    char p[GA_PATH];
    unsigned firstGid = 0;
    int haveFirst;

    memset(f, 0, sizeof *f);
    if (root == NULL || root[0] == '\0') {
        root = "/";
    }
    int (*statFn)(const char *, int *, unsigned *, int *) =
        os != NULL && os->stat_node != NULL ? os->stat_node : realStat;
    int (*openFn)(const char *) = os != NULL && os->open_rw != NULL ? os->open_rw : realOpen;
    unsigned (*uidFn)(void) = os != NULL && os->uid != NULL ? os->uid : realUid;
    unsigned (*egidFn)(void) = os != NULL && os->egid != NULL ? os->egid : realEgid;
    int (*groupsFn)(unsigned *, int) = os != NULL && os->groups != NULL ? os->groups : realGroups;
    /* the test's own groups() answers for its in_groups too */
    int (*inFn)(unsigned) =
        os != NULL && (os->in_groups != NULL || os->groups != NULL) ? os->in_groups : realInGroups;

    /* ChromeOS's Linux environment and its kind */
    {
        const int tools = exists(root, "/opt/google/cros-containers");
        const int token = exists(root, "/dev/.container_token");
        const int baguette = exists(root, "/etc/profile.d/10-baguette-envs.sh");

        f->cros = tools || token;
        f->crosNew = f->cros && baguette;
        snprintf(f->crosWhy, sizeof f->crosWhy, "%s%s%s%s%s",
                 tools ? "/opt/google/cros-containers" : "", tools && token ? ", " : "",
                 token ? "/dev/.container_token" : "", (tools || token) && baguette ? ", " : "",
                 baguette ? "/etc/profile.d/10-baguette-envs.sh" : "");
    }
    listNodes(root, f);

    /* the process */
    f->uid = uidFn();
    f->egid = egidFn();
    f->groupTotal = groupsFn(f->groups, ICO_GPU_ACCESS_MAX_GROUPS);
    f->groupCount = f->groupTotal < 0                           ? 0
                    : f->groupTotal > ICO_GPU_ACCESS_MAX_GROUPS ? ICO_GPU_ACCESS_MAX_GROUPS
                                                                : f->groupTotal;
    haveFirst = passwdUser(root, f->uid, f->user, sizeof f->user, &firstGid) == 0;

    /* the node */
    joinRoot(p, sizeof p, root, ICO_GPU_ACCESS_NODE);
    {
        int isChar = 0, err = 0;
        unsigned gid = 0;

        if (statFn(p, &isChar, &gid, &err) == 0) {
            int member = 0;

            f->nodeExists = 1;
            f->nodeChar = isChar;
            f->nodeGid = gid;
            groupEntry(root, gid, f->user, f->nodeGroup, sizeof f->nodeGroup, &member);
            f->holds = f->egid == gid;
            for (int i = 0; i < f->groupCount && !f->holds; i++) {
                f->holds = f->groups[i] == gid;
            }
            f->holdsKnown = 1;
            if (!f->holds) {
                /* not the effective group nor among those kept: every
                   group asked, or not known when they were not all read */
                const int in = inFn != NULL                    ? inFn(gid)
                               : f->groupTotal < 0             ? -1
                               : f->groupTotal > f->groupCount ? -1
                                                               : 0;
                f->holds = in > 0;
                f->holdsKnown = in >= 0;
            }
            f->listed = member || (haveFirst && firstGid == gid);
            if (isChar) {
                f->openErr = openFn(p);
                f->opened = f->openErr == 0;
            }
        } else {
            f->nodeErr = err;
        }
    }

    /* the case */
    if (!f->cros) {
        f->kase = ICO_GPU_ACCESS_NOT_CROS;
    } else if (!f->nodeExists || !f->nodeChar) {
        f->kase = ICO_GPU_ACCESS_NO_NODE;
    } else if (f->opened) {
        f->kase = ICO_GPU_ACCESS_OPENABLE;
    } else if (!f->holdsKnown) {
        f->kase = ICO_GPU_ACCESS_GROUPS_UNREAD; /* never a guessed "not in its group" */
    } else if (!f->holds && f->listed) {
        f->kase = ICO_GPU_ACCESS_NOT_LIVE;
    } else if (!f->holds) {
        f->kase = ICO_GPU_ACCESS_NO_GROUP;
    } else {
        f->kase = ICO_GPU_ACCESS_DENIED;
    }
}

int ico_gpu_access_bridge_units(const char *root)
{
    static const char *const dirs[] = {"/usr/lib/systemd/user", "/lib/systemd/user",
                                       "/etc/systemd/user"};
    int wl = 0, x = 0;

    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; i++) {
        char p[GA_PATH];

        snprintf(p, sizeof p, "%s/sommelier@.service", dirs[i]);
        wl |= exists(root, p);
        snprintf(p, sizeof p, "%s/sommelier-x@.service", dirs[i]);
        x |= exists(root, p);
    }
    return wl && x;
}

const char *ico_gpu_access_case_name(IcoGpuAccessCase c)
{
    switch (c) {
    case ICO_GPU_ACCESS_NOT_CROS:
        return "not ChromeOS's Linux environment";
    case ICO_GPU_ACCESS_NO_NODE:
        return "no graphics device node (ChromeOS does not give Linux the graphics chip)";
    case ICO_GPU_ACCESS_NO_GROUP:
        return "the node is not openable: the user is not in its group";
    case ICO_GPU_ACCESS_NOT_LIVE:
        return "the user was added to the node's group, and Linux has not been shut down since";
    case ICO_GPU_ACCESS_DENIED:
        return "the node is not openable, and not for its group";
    case ICO_GPU_ACCESS_OPENABLE:
        return "the node is openable";
    case ICO_GPU_ACCESS_GROUPS_UNREAD:
        return "the node is not openable, and whether the process holds its group could not be "
               "determined (its groups could not all be read)";
    default:
        return "?";
    }
}

/* "render (gid 993)" or "gid 993" */
static void groupText(const IcoGpuAccessFacts *f, char *out, size_t n)
{
    if (f->nodeGroup[0] != '\0') {
        snprintf(out, n, "%s (gid %u)", f->nodeGroup, f->nodeGid);
    } else {
        snprintf(out, n, "gid %u (not in the group database)", f->nodeGid);
    }
}

const char *ico_gpu_access_text(const IcoGpuAccessFacts *f, char *out, size_t size)
{
    char node[256], groups[ICO_GPU_ACCESS_MAX_GROUPS * 12 + 64], grp[96];
    size_t at = 0;

    if (size == 0) {
        return out;
    }
    for (int i = 0; i < f->groupCount && at + 1 < sizeof groups; i++) {
        const int w =
            snprintf(groups + at, sizeof groups - at, "%s%u", i > 0 ? " " : "", f->groups[i]);
        if (w < 0) {
            break;
        }
        at += (size_t)w < sizeof groups - at ? (size_t)w : sizeof groups - at - 1;
    }
    if (f->groupTotal < 0) {
        snprintf(groups, sizeof groups, "not read (getgroups failed)");
    } else if (at == 0) {
        snprintf(groups, sizeof groups, "none");
    } else if (f->groupTotal > f->groupCount && at < sizeof groups) {
        snprintf(groups + at, sizeof groups - at, " and %d more (%d in all)",
                 f->groupTotal - f->groupCount, f->groupTotal);
    }
    groupText(f, grp, sizeof grp);
    if (!f->nodeExists) {
        snprintf(node, sizeof node, "%s: missing (%s)", ICO_GPU_ACCESS_NODE,
                 f->nodeErr != 0 ? strerror(f->nodeErr) : "not found");
    } else if (!f->nodeChar) {
        snprintf(node, sizeof node, "%s: not a character device, group %s", ICO_GPU_ACCESS_NODE,
                 grp);
    } else if (f->opened) {
        snprintf(node, sizeof node,
                 "%s: a character device, group %s, opened for reading and "
                 "writing",
                 ICO_GPU_ACCESS_NODE, grp);
    } else {
        snprintf(node, sizeof node, "%s: a character device, group %s, not opened (%s)",
                 ICO_GPU_ACCESS_NODE, grp, strerror(f->openErr));
    }
    char where[192];
    snprintf(where, sizeof where, "%s%s%s%s",
             !f->cros     ? "not ChromeOS's Linux environment"
             : f->crosNew ? "ChromeOS's Linux environment, the newer kind without a container"
                          : "ChromeOS's Linux environment, the container kind",
             f->crosWhy[0] != '\0' ? " (found: " : "", f->crosWhy,
             f->crosWhy[0] != '\0' ? ")" : "");
    snprintf(out, size,
             "%s; /dev/dri: %s; %s; this process: user %u%s%s%s, group %u, groups %s; holds the "
             "node's group: %s; the group database lists the user in it: %s; case: %s",
             where,
             !f->driDir            ? "missing"
             : f->nodes[0] != '\0' ? f->nodes
                                   : "empty",
             node, f->uid, f->user[0] != '\0' ? " (" : "", f->user, f->user[0] != '\0' ? ")" : "",
             f->egid, groups,
             !f->nodeExists  ? "no node"
             : f->holds      ? "yes"
             : f->holdsKnown ? "no"
                             : "could not be determined",
             !f->nodeExists ? "no node"
             : f->listed    ? "yes"
                            : "no",
             ico_gpu_access_case_name(f->kase));
    return out;
}

const char *ico_gpu_access_summary(const IcoGpuAccessFacts *f, char *out, size_t size)
{
    const char *where =
        f->cros ? (f->crosNew ? "ChromeOS Linux (newer kind), " : "ChromeOS Linux (container), ")
                : "";
    const char *group = f->nodeGroup[0] != '\0' ? f->nodeGroup : "of the node";

    if (size == 0) {
        return out;
    }
    if (!f->nodeExists || !f->nodeChar) {
        snprintf(out, size, "%sno renderD128 (/dev/dri: %s)", where,
                 !f->driDir            ? "missing"
                 : f->nodes[0] != '\0' ? f->nodes
                                       : "empty");
    } else if (f->opened) {
        snprintf(out, size, "%srenderD128 openable", where);
    } else {
        snprintf(out, size, "%srenderD128 not openable, group %s %s%s", where, group,
                 f->holds        ? "held"
                 : f->holdsKnown ? "not held"
                                 : "not known to be held (its groups could not all be read)",
                 !f->holds && f->holdsKnown && f->listed ? " (added, not live)" : "");
    }
    return out;
}

/* the Mesa and Vulkan loader settings that pick a driver, and the Vulkan
   drivers the loader can list (their .json names in the system's folders) */
static const char *const s_envNames[] = {
    "LIBGL_ALWAYS_SOFTWARE", "GALLIUM_DRIVER",   "MESA_LOADER_DRIVER_OVERRIDE",
    "VK_DRIVER_FILES",       "VK_ICD_FILENAMES", "MESA_VK_DEVICE_SELECT",
};

static void icdNames(const char *root, const char *dir, char *out, size_t n, size_t *at)
{
    char p[GA_PATH];
    char names[24][64];
    int k = 0;
    DIR *d;
    struct dirent *e;

    joinRoot(p, sizeof p, root, dir);
    d = opendir(p);
    if (d == NULL) {
        return;
    }
    while ((e = readdir(d)) != NULL && k < 24) {
        const size_t len = strlen(e->d_name);
        if (len > 5 && len < sizeof names[0] && strcmp(e->d_name + len - 5, ".json") == 0) {
            memcpy(names[k++], e->d_name, len + 1);
        }
    }
    closedir(d);
    qsort(names, (size_t)k, sizeof names[0], cmpName);
    for (int i = 0; i < k && *at + 1 < n; i++) {
        const int w = snprintf(out + *at, n - *at, "%s%s%s", *at > 0 ? ", " : "", dir, "/");
        if (w < 0 || (size_t)w >= n - *at) {
            break;
        }
        *at += (size_t)w;
        const int w2 = snprintf(out + *at, n - *at, "%s", names[i]);
        if (w2 < 0 || (size_t)w2 >= n - *at) {
            out[*at] = '\0';
            break;
        }
        *at += (size_t)w2;
    }
}

const char *ico_gpu_access_env_text(const char *root, const char *(*getenvFn)(const char *),
                                    char *out, size_t size)
{
    char env[512] = "", icd[768] = "";
    size_t at = 0, ia = 0;

    if (size == 0) {
        return out;
    }
    if (root == NULL || root[0] == '\0') {
        root = "/";
    }
    for (size_t i = 0; i < sizeof s_envNames / sizeof s_envNames[0]; i++) {
        const char *v = getenvFn != NULL ? getenvFn(s_envNames[i]) : NULL;
        if (v == NULL) {
            continue;
        }
        const int w = snprintf(env + at, sizeof env - at, "%s%s=\"%.64s\"", at > 0 ? ", " : "",
                               s_envNames[i], v);
        if (w < 0 || (size_t)w >= sizeof env - at) {
            break;
        }
        at += (size_t)w;
    }
    icdNames(root, "/usr/share/vulkan/icd.d", icd, sizeof icd, &ia);
    icdNames(root, "/etc/vulkan/icd.d", icd, sizeof icd, &ia);
    snprintf(out, size, "the driver settings in the environment: %s; Vulkan drivers listed: %s",
             at > 0 ? env : "none", ia > 0 ? icd : "none");
    return out;
}

static const char *realGetenv(const char *name)
{
    return getenv(name);
}

int ico_gpu_access_files_hidden(const IcoGpuAccessFacts *f, const char *path)
{
    if (f == NULL || !f->cros || path == NULL) {
        return 0;
    }
    for (const char *p = path; *p != '\0';) {
        const size_t n = strcspn(p, "/");
        if (n > 1 && p[0] == '.' && !(n == 2 && p[1] == '.')) {
            return 1;
        }
        p += n;
        p += *p == '/';
    }
    return 0;
}

static IcoGpuAccessFacts s_facts;
static int s_read;

void ico_gpu_access_start(void)
{
    char line[1536];

    if (s_read) {
        return;
    }
    s_read = 1;
    ico_gpu_access_read("/", NULL, &s_facts);
    fprintf(stderr, "ico_pc: graphics device access: %s\n",
            ico_gpu_access_text(&s_facts, line, sizeof line));
    fprintf(stderr, "ico_pc: graphics device access: %s\n",
            ico_gpu_access_env_text("/", realGetenv, line, sizeof line));
}

const IcoGpuAccessFacts *ico_gpu_access_current(void)
{
    return s_read ? &s_facts : NULL;
}

#endif /* ICO_GPU_ACCESS_BUILD */
