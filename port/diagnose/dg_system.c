/*
 * port/diagnose/dg_system.c
 *
 * The system facts read in the program's own process (dg_system.h).
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include "dg_system.h"

#include "dg_verdict.h" /* the sockets' states and the uptime's words, for the summary */

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <gnu/libc-version.h>
#include <grp.h>
#include <pwd.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/un.h>
#include <sys/utsname.h>
#include <unistd.h>

#include "start_guard.h" /* the session's socket paths, as the game reads them */

static const char *env_get(const char *name)
{
    return getenv(name);
}

static long read_file(const char *path, char *buf, size_t size)
{
    const int fd = open(path, O_RDONLY | O_CLOEXEC);
    long n = 0;
    if (fd < 0) {
        buf[0] = '\0';
        return -1;
    }
    while ((size_t)n < size - 1) {
        const ssize_t got = read(fd, buf + n, size - 1 - (size_t)n);
        if (got <= 0) {
            break;
        }
        n += got;
    }
    close(fd);
    buf[n] = '\0';
    return n;
}

/* the first line of a file, trimmed ("" when unreadable) */
static const char *first_line(const char *path, char *buf, size_t size)
{
    if (read_file(path, buf, size) < 0) {
        return "";
    }
    buf[strcspn(buf, "\n")] = '\0';
    return buf;
}

/* the value of "key=" or "key:" in a text, quotes taken off */
static const char *field(const char *text, const char *key, char sep, char *out, size_t size)
{
    const size_t kl = strlen(key);
    out[0] = '\0';
    for (const char *p = text; p != NULL && *p != '\0';) {
        if (strncmp(p, key, kl) == 0) {
            const char *v = p + kl;
            while (*v == ' ' || *v == '\t') {
                v++;
            }
            if (*v == sep) {
                v++;
                while (*v == ' ' || *v == '\t' || *v == '"') {
                    v++;
                }
                size_t n = strcspn(v, "\n");
                while (n > 0 && (v[n - 1] == '"' || v[n - 1] == ' ')) {
                    n--;
                }
                snprintf(out, size, "%.*s", (int)n, v);
                return out;
            }
        }
        p = strchr(p, '\n');
        if (p != NULL) {
            p++;
        }
    }
    return out;
}

void dg_system_brief(char *out, size_t size)
{
    char os[4096], name[160];
    struct utsname u;
    (void)read_file("/etc/os-release", os, sizeof os);
    field(os, "PRETTY_NAME", '=', name, sizeof name);
    if (uname(&u) != 0) {
        snprintf(u.machine, sizeof u.machine, "?");
    }
    snprintf(out, size, "%s, glibc %s, %s", u.machine, gnu_get_libc_version(),
             name[0] != '\0' ? name : "an unnamed Linux");
}

/* --- section A --------------------------------------------------------- */

static void cpu_lines(DgReport *r)
{
    static char info[1 << 16];
    char model[160], flags[4096];
    int procs = 0;
    (void)read_file("/proc/cpuinfo", info, sizeof info);
    field(info, "model name", ':', model, sizeof model);
    field(info, "flags", ':', flags, sizeof flags);
    for (const char *p = info; (p = strstr(p, "processor")) != NULL; p++) {
        if (p == info || p[-1] == '\n') {
            procs++;
        }
    }
    dg_report_line(r, "processor: %s", model[0] != '\0' ? model : "not named");
    {
        static const char *const want[] = {"sse4_2", "avx",     "avx2",      "fma",
                                           "f16c",   "avx512f", "hypervisor"};
        char line[256];
        size_t at = 0;
        line[0] = '\0';
        for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
            char pat[32];
            int has;
            snprintf(pat, sizeof pat, " %s ", want[i]);
            {
                char padded[4100];
                snprintf(padded, sizeof padded, " %s ", flags);
                has = strstr(padded, pat) != NULL;
            }
            const int w = snprintf(line + at, sizeof line - at, "%s%s %s", at ? ", " : "", want[i],
                                   has ? "yes" : "no");
            if (w > 0 && (size_t)w < sizeof line - at) {
                at += (size_t)w;
            }
        }
        dg_report_line(r, "processor features: %s", line);
    }
    {
        /* the processors this process may use, as the kernel lists them
           (port/platform has a sched.h of its own, so not sched_getaffinity) */
        static char st[8192];
        char allowed[256];
        (void)read_file("/proc/self/status", st, sizeof st);
        field(st, "Cpus_allowed_list", ':', allowed, sizeof allowed);
        dg_report_line(r, "processors: %d listed, %ld online, this process may use %s", procs,
                       sysconf(_SC_NPROCESSORS_ONLN), allowed[0] ? allowed : "(not known)");
    }
    {
        char q[128];
        if (read_file("/sys/fs/cgroup/cpu.max", q, sizeof q) > 0) {
            q[strcspn(q, "\n")] = '\0';
            dg_report_line(r, "processor quota (cgroup cpu.max): %s", q);
        }
        if (read_file("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", q, sizeof q) > 0) {
            dg_report_line(r, "processor 0's highest clock: %.0f MHz", atof(q) / 1000.0);
        }
    }
}

static void memory_lines(DgReport *r)
{
    char mi[8192], v[64];
    (void)read_file("/proc/meminfo", mi, sizeof mi);
    dg_report_line(r, "memory: total %s, available %s, swap %s",
                   field(mi, "MemTotal", ':', v, sizeof v),
                   field(mi, "MemAvailable", ':', (char[64]){0}, 64),
                   field(mi, "SwapTotal", ':', (char[64]){0}, 64));
}

/* the packages a start depends on, from dpkg's own record (no package
   manager is run) */
static void package_lines(DgReport *r)
{
    static const char *const want[] = {
        "libc6",
        "libgl1-mesa-dri",
        "mesa-libgallium",
        "mesa-vulkan-drivers",
        "libegl-mesa0",
        "libglx-mesa0",
        "libgbm1",
        "libvulkan1",
        "libwayland-client0",
        "libx11-6",
        "libxcb1",
        "libdrm2",
        "xwayland",
        "libxkbcommon0",
        "libdecor-0-0",
        "pipewire",
        "pulseaudio",
        "libasound2t64",
        "libasound2",
        "cros-garcon",
        "cros-sommelier",
        "cros-guest-tools",
        "cros-sommelier-config",
        "weston",
    };
    FILE *f = fopen("/var/lib/dpkg/status", "r");
    char line[512], pkg[128] = "", ver[128] = "", status[128] = "";
    char found[sizeof want / sizeof want[0]][160];
    memset(found, 0, sizeof found);
    if (f == NULL) {
        dg_report_line(r, "packages: no dpkg record (%s)", strerror(errno));
        return;
    }
    for (;;) {
        const int end = fgets(line, sizeof line, f) == NULL;
        if (end || line[0] == '\n') {
            if (pkg[0] != '\0' && strstr(status, "installed") != NULL &&
                strstr(status, "not-installed") == NULL) {
                for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
                    const size_t pl = strcspn(pkg, ":");
                    if (strlen(want[i]) == pl && strncmp(want[i], pkg, pl) == 0 &&
                        found[i][0] == '\0') {
                        snprintf(found[i], sizeof found[i], "%s", ver);
                    }
                }
            }
            pkg[0] = ver[0] = status[0] = '\0';
            if (end) {
                break;
            }
            continue;
        }
        line[strcspn(line, "\n")] = '\0';
        if (strncmp(line, "Package: ", 9) == 0) {
            snprintf(pkg, sizeof pkg, "%.*s", (int)sizeof pkg - 1, line + 9);
        } else if (strncmp(line, "Version: ", 9) == 0) {
            snprintf(ver, sizeof ver, "%.*s", (int)sizeof ver - 1, line + 9);
        } else if (strncmp(line, "Status: ", 8) == 0) {
            snprintf(status, sizeof status, "%.*s", (int)sizeof status - 1, line + 8);
        }
    }
    fclose(f);
    for (size_t i = 0; i < sizeof want / sizeof want[0]; i++) {
        dg_report_line(r, "package %s: %s", want[i],
                       found[i][0] != '\0' ? found[i] : "not installed");
    }
}

/* the .json files of a folder, by name, on one line */
static void json_files(DgReport *r, const char *what, const char *dir)
{
    DIR *d = opendir(dir);
    struct dirent *e;
    char line[1024];
    size_t at = 0;
    if (d == NULL) {
        return;
    }
    line[0] = '\0';
    while ((e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.') {
            continue;
        }
        const int w = snprintf(line + at, sizeof line - at, "%s%s", at ? ", " : "", e->d_name);
        if (w > 0 && (size_t)w < sizeof line - at) {
            at += (size_t)w;
        }
    }
    closedir(d);
    dg_report_line(r, "%s in %s: %s", what, dir, at ? line : "none");
}

static void driver_files(DgReport *r)
{
    static const char *const icd[] = {"/usr/share/vulkan/icd.d", "/etc/vulkan/icd.d",
                                      "/usr/local/share/vulkan/icd.d"};
    static const char *const implicit[] = {"/usr/share/vulkan/implicit_layer.d",
                                           "/etc/vulkan/implicit_layer.d"};
    static const char *const explicit_[] = {"/usr/share/vulkan/explicit_layer.d",
                                            "/etc/vulkan/explicit_layer.d"};
    for (size_t i = 0; i < sizeof icd / sizeof icd[0]; i++) {
        json_files(r, "Vulkan drivers", icd[i]);
    }
    for (size_t i = 0; i < sizeof implicit / sizeof implicit[0]; i++) {
        json_files(r, "Vulkan implicit layers", implicit[i]);
    }
    for (size_t i = 0; i < sizeof explicit_ / sizeof explicit_[0]; i++) {
        json_files(r, "Vulkan explicit layers", explicit_[i]);
    }
    json_files(r, "EGL vendors", "/usr/share/glvnd/egl_vendor.d");
    /* Mesa's drivers by file name (virtio_gpu_dri.so is ChromeOS's virgl,
       swrast_dri.so and libgallium the processor's) */
    json_files(r, "Mesa DRI drivers", "/usr/lib/x86_64-linux-gnu/dri");
    json_files(r, "Mesa DRI drivers", "/usr/lib64/dri");
    json_files(r, "Mesa DRI drivers", "/usr/lib/dri");
}

static void env_lines(DgReport *r)
{
    /* the display, sound and driver settings: their values (none is a
       personal path) */
    static const char *const shown[] = {
        "DISPLAY",
        "WAYLAND_DISPLAY",
        "XDG_SESSION_TYPE",
        "XDG_CURRENT_DESKTOP",
        "XDG_SESSION_DESKTOP",
        "SDL_VIDEODRIVER",
        "SDL_VIDEO_DRIVER",
        "SDL_AUDIODRIVER",
        "SDL_AUDIO_DRIVER",
        "LIBGL_ALWAYS_SOFTWARE",
        "LIBGL_ALWAYS_INDIRECT",
        "GALLIUM_DRIVER",
        "MESA_LOADER_DRIVER_OVERRIDE",
        "MESA_GL_VERSION_OVERRIDE",
        "MESA_VK_DEVICE_SELECT",
        "MESA_D3D12_DEFAULT_ADAPTER_NAME",
        "VK_DRIVER_FILES",
        "VK_ICD_FILENAMES",
        "VK_ADD_DRIVER_FILES",
        "VK_LOADER_LAYERS_ENABLE",
        "VK_LOADER_LAYERS_DISABLE",
        "VK_INSTANCE_LAYERS",
        "__GLX_VENDOR_LIBRARY_NAME",
        "__EGL_VENDOR_LIBRARY_FILENAMES",
        "EGL_PLATFORM",
        "LP_NUM_THREADS",
        "LP_NATIVE_VECTOR_WIDTH",
        "SOMMELIER_VERSION",
        "SOMMELIER_DRM_DEVICE",
        "SOMMELIER_GLAMOR",
        "WSL_DISTRO_NAME",
        "LANG",
    };
    /* set or not only (their values can be personal paths) */
    static const char *const presence[] = {"XDG_RUNTIME_DIR",       "DBUS_SESSION_BUS_ADDRESS",
                                           "LD_LIBRARY_PATH",       "LD_PRELOAD",
                                           "MESA_SHADER_CACHE_DIR", "XDG_CACHE_HOME"};
    for (size_t i = 0; i < sizeof shown / sizeof shown[0]; i++) {
        const char *v = getenv(shown[i]);
        dg_report_line(r, "environment %s: %s%s%s", shown[i], v != NULL ? "\"" : "not set",
                       v != NULL ? v : "", v != NULL ? "\"" : "");
    }
    for (size_t i = 0; i < sizeof presence / sizeof presence[0]; i++) {
        dg_report_line(r, "environment %s: %s", presence[i],
                       getenv(presence[i]) ? "set" : "not set");
    }
}

void dg_system_write(DgReport *r, DgSysFacts *f)
{
    struct utsname u;
    char buf[4096], v[256];
    dg_report_section(r, "A. The system");
    if (uname(&u) == 0) {
        dg_report_line(r, "kernel: %s %s %s (%s)", u.sysname, u.release, u.machine, u.version);
    }
    (void)read_file("/etc/os-release", buf, sizeof buf);
    dg_report_line(r, "distribution: %s (/etc/debian_version %s)",
                   field(buf, "PRETTY_NAME", '=', v, sizeof v),
                   first_line("/etc/debian_version", (char[64]){0}, 64));
    dg_report_line(r, "C library: glibc %s", gnu_get_libc_version());
    cpu_lines(r);
    memory_lines(r);
    {
        /* in hours and minutes too: how long Linux has run without a
           restart decided issue 243's report (its window system had worked
           earlier in the same boot) */
        char up[64] = "", boot[64], words[48];
        (void)read_file("/proc/uptime", up, sizeof up);
        f->upS = atof(up);
        (void)dg_uptime_words(f->upS, words, sizeof words);
        dg_report_line(r, "Linux up for %.0f s (%s%sboot id %.8s)", f->upS, words,
                       words[0] != '\0' ? "; " : "",
                       first_line("/proc/sys/kernel/random/boot_id", boot, sizeof boot));
    }
    /* ChromeOS: the game's marks (gpu_access_linux.c) and its milestone */
    {
        char ms[64], apt[512];
        dg_report_line(r, "ChromeOS: /dev/.cros_milestone %s",
                       read_file("/dev/.cros_milestone", ms, sizeof ms) > 0
                           ? (ms[strcspn(ms, "\n")] = '\0', ms)
                           : "not there");
        if (read_file("/etc/apt/sources.list.d/cros.list", apt, sizeof apt) > 0) {
            apt[strcspn(apt, "\n")] = '\0';
            dg_report_line(r, "ChromeOS: the guest tools' source: %s", apt);
        }
    }
    {
        char pv[512];
        first_line("/proc/version", pv, sizeof pv);
        f->wsl = strstr(pv, "microsoft") != NULL || strstr(pv, "Microsoft") != NULL;
        dg_report_line(r, "/proc/version: %s", pv);
    }
    package_lines(r);
    driver_files(r);
    env_lines(r);
    f->videoAsked = getenv("SDL_VIDEODRIVER") != NULL || getenv("SDL_VIDEO_DRIVER") != NULL;
    dg_report_sync(r);
}

/* --- section B (the parts read here) ----------------------------------- */

/* this user's login name, for dg_name_shown only: it is never written ("" not
   in the database) */
static const char *own_name(void)
{
    static char name[64];
    static int read;
    if (!read) {
        const struct passwd *pw = getpwuid(getuid());
        snprintf(name, sizeof name, "%s", pw != NULL ? pw->pw_name : "");
        read = 1;
    }
    return name;
}

/* a group's name; the user's own group, which carries the user's name, by
   its number */
static const char *group_name(gid_t g, char *buf, size_t size)
{
    const struct group *gr = getgrgid(g);
    if (gr != NULL) {
        char own[48];
        snprintf(own, sizeof own, "%u (this user's own group)", (unsigned)g);
        snprintf(buf, size, "%s", dg_name_shown(gr->gr_name, own_name(), own));
    } else {
        snprintf(buf, size, "%u", (unsigned)g);
    }
    return buf;
}

static void dri_entries(DgReport *r, DgSysFacts *f)
{
    DIR *d = opendir("/dev/dri");
    struct dirent *e;
    if (d == NULL) {
        dg_report_line(r, "/dev/dri: not there (%s)", strerror(errno));
        return;
    }
    while ((e = readdir(d)) != NULL) {
        char path[300], g[64], o[64], drv[300], link[512], sys[300];
        struct stat st;
        if (e->d_name[0] == '.') {
            continue;
        }
        snprintf(path, sizeof path, "/dev/dri/%s", e->d_name);
        if (lstat(path, &st) != 0) {
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            dg_report_line(r, "/dev/dri/%s: a folder", e->d_name);
            continue;
        }
        {
            const struct passwd *pw = getpwuid(st.st_uid);
            snprintf(o, sizeof o, "%s",
                     pw != NULL ? dg_name_shown(pw->pw_name, own_name(), "this user") : "?");
        }
        const int fd = open(path, O_RDWR | O_CLOEXEC);
        const int err = fd < 0 ? errno : 0;
        if (fd >= 0) {
            close(fd);
        }
        drv[0] = '\0';
        snprintf(sys, sizeof sys, "/sys/class/drm/%s/device/driver", e->d_name);
        {
            const ssize_t n = readlink(sys, link, sizeof link - 1);
            if (n > 0) {
                link[n] = '\0';
                const char *b = strrchr(link, '/');
                snprintf(drv, sizeof drv, "%.*s", (int)sizeof drv - 1, b != NULL ? b + 1 : link);
            }
        }
        dg_report_line(r,
                       "/dev/dri/%s: %s %u:%u, owner %s, group %s, mode %04o; opens for "
                       "reading and writing: %s; its kernel driver (by /sys): %s",
                       e->d_name, S_ISCHR(st.st_mode) ? "character device" : "not a device",
                       major(st.st_rdev), minor(st.st_rdev), o, group_name(st.st_gid, g, sizeof g),
                       (unsigned)(st.st_mode & 07777), fd >= 0 ? "yes" : strerror(err),
                       drv[0] != '\0' ? drv : "not named");
        if (strcmp(e->d_name, "renderD128") == 0) {
            snprintf(f->renderDriver, sizeof f->renderDriver, "%.*s",
                     (int)sizeof f->renderDriver - 1, drv);
        }
    }
    closedir(d);
    /* by-path's links: which bus each node is on */
    d = opendir("/dev/dri/by-path");
    if (d != NULL) {
        while ((e = readdir(d)) != NULL) {
            char p[600], t[300];
            if (e->d_name[0] == '.') {
                continue;
            }
            snprintf(p, sizeof p, "/dev/dri/by-path/%s", e->d_name);
            const ssize_t n = readlink(p, t, sizeof t - 1);
            t[n > 0 ? n : 0] = '\0';
            dg_report_line(r, "/dev/dri/by-path/%s -> %s", e->d_name, t);
        }
        closedir(d);
    }
}

/* the virtio GPU's features as the kernel took them: /sys/bus/virtio's
   device 16 (VIRTIO_ID_GPU), its "features" a string of bits, bit 0
   VIRTIO_GPU_F_VIRGL, 3 RESOURCE_BLOB, 4 CONTEXT_INIT (linux/virtio_gpu.h) */
static void virtio_lines(DgReport *r, DgSysFacts *f)
{
    DIR *d = opendir("/sys/bus/virtio/devices");
    struct dirent *e;
    int gpus = 0;
    f->virgl = -1;
    if (d == NULL) {
        dg_report_line(r, "virtio devices: none listed");
        return;
    }
    while ((e = readdir(d)) != NULL) {
        char p[400], id[32], feat[256];
        if (e->d_name[0] == '.') {
            continue;
        }
        snprintf(p, sizeof p, "/sys/bus/virtio/devices/%s/device", e->d_name);
        if (read_file(p, id, sizeof id) <= 0 || strtol(id, NULL, 0) != 16) {
            continue;
        }
        gpus++;
        snprintf(p, sizeof p, "/sys/bus/virtio/devices/%s/features", e->d_name);
        if (read_file(p, feat, sizeof feat) <= 0) {
            dg_report_line(r, "virtio GPU %s: its features not readable", e->d_name);
            continue;
        }
        feat[strcspn(feat, "\n")] = '\0';
        const size_t n = strlen(feat);
        const int virgl = n > 0 && feat[0] == '1';
        dg_report_line(r,
                       "virtio GPU %s: virgl (3D through OpenGL on the host) %s, resource blobs "
                       "%s, context types %s (the features bits %s)",
                       e->d_name, virgl ? "yes" : "no", n > 3 && feat[3] == '1' ? "yes" : "no",
                       n > 4 && feat[4] == '1' ? "yes" : "no", feat);
        f->virgl = virgl;
    }
    closedir(d);
    if (gpus == 0) {
        dg_report_line(r, "virtio GPU: none (no virtual graphics device in this system)");
    }
}

/* a unix socket: answers, refuses (why), is missing (start_guard_host.c's
   check, here for the report) */
static const char *sock_words(const char *path, int abstract, char *buf, size_t size)
{
    struct sockaddr_un a;
    struct stat st;
    const size_t len = strlen(path);
    if (len == 0 || len >= sizeof a.sun_path - 1) {
        return "is not checked";
    }
    if (!abstract && (stat(path, &st) != 0 || !S_ISSOCK(st.st_mode))) {
        return "is missing";
    }
    memset(&a, 0, sizeof a);
    a.sun_family = AF_UNIX;
    memcpy(a.sun_path + (abstract ? 1 : 0), path, len);
    const int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return "is not checked";
    }
    const socklen_t al = abstract ? (socklen_t)(offsetof(struct sockaddr_un, sun_path) + len + 1)
                                  : (socklen_t)sizeof a;
    if (connect(fd, (struct sockaddr *)&a, al) != 0) {
        snprintf(buf, size, "refuses (%s)", strerror(errno));
        close(fd);
        return buf;
    }
    close(fd);
    return "answers";
}

/* sock_words' answer as the summary's fact (dg_verdict.h) */
static int sock_state(const char *words)
{
    return strcmp(words, "answers") == 0          ? DG_SOCK_ANSWERS
           : strcmp(words, "is not checked") == 0 ? DG_SOCK_UNKNOWN
                                                  : DG_SOCK_DEAD;
}

static void session_lines(DgReport *r, DgSysFacts *f)
{
    const char *display = getenv("DISPLAY"), *wl = getenv("WAYLAND_DISPLAY");
    const char *rt = getenv("XDG_RUNTIME_DIR"), *bus = getenv("DBUS_SESSION_BUS_ADDRESS");
    char p[600], b[128];
    int abs = 0;
    if (display == NULL) {
        dg_report_line(r, "session: DISPLAY not set");
    } else if (start_guard_x_socket(display, p, sizeof p) != 0 || p[0] == '\0') {
        dg_report_line(r, "session: DISPLAY %s (a network display or not understood: not checked)",
                       display);
    } else {
        char b2[128];
        const char *abstract = sock_words(p, 1, b, sizeof b);
        const char *file = sock_words(p, 0, b2, sizeof b2);
        const int sa = sock_state(abstract), sf = sock_state(file);
        dg_report_line(r, "session: DISPLAY %s: its abstract socket %s; its socket file %s %s",
                       display, abstract, p, file);
        /* Xlib takes either: dead only when neither answers */
        f->xSocket = sa == DG_SOCK_ANSWERS || sf == DG_SOCK_ANSWERS ? DG_SOCK_ANSWERS
                     : sa == DG_SOCK_DEAD && sf == DG_SOCK_DEAD     ? DG_SOCK_DEAD
                                                                    : DG_SOCK_UNKNOWN;
    }
    if (wl == NULL) {
        dg_report_line(r, "session: WAYLAND_DISPLAY not set");
    } else if (start_guard_wayland_socket(wl, rt, p, sizeof p) != 0) {
        dg_report_line(r, "session: WAYLAND_DISPLAY %s (no XDG_RUNTIME_DIR to find it in)", wl);
    } else {
        const char *words = sock_words(p, 0, b, sizeof b);
        /* "answers" here is connect() alone: whether the compositor then
           answers a question is the bridge's and the Wayland probe's rows */
        dg_report_line(r, "session: WAYLAND_DISPLAY %s: its socket %s",
                       wl[0] == '/' ? "a path" : wl,
                       strcmp(words, "answers") == 0 ? "takes a connection" : words);
        f->wlSocket = sock_state(words);
    }
    if (bus == NULL) {
        dg_report_line(r, "session: DBUS_SESSION_BUS_ADDRESS not set");
    } else if (start_guard_dbus_socket(bus, p, sizeof p, &abs) != 0 || p[0] == '\0') {
        dg_report_line(r, "session: the session bus: not a unix socket (not checked)");
    } else {
        dg_report_line(r, "session: the session bus's %ssocket %s", abs ? "abstract " : "",
                       sock_words(p, abs, b, sizeof b));
    }
    /* the X servers' sockets there are (an Xwayland behind ChromeOS's
       bridge listens on X0 and maybe X1) */
    {
        DIR *d = opendir("/tmp/.X11-unix");
        struct dirent *e;
        char line[512];
        size_t at = 0;
        line[0] = '\0';
        if (d != NULL) {
            while ((e = readdir(d)) != NULL) {
                if (e->d_name[0] == '.') {
                    continue;
                }
                const int w =
                    snprintf(line + at, sizeof line - at, "%s%s", at ? ", " : "", e->d_name);
                if (w > 0 && (size_t)w < sizeof line - at) {
                    at += (size_t)w;
                }
            }
            closedir(d);
        }
        dg_report_line(r, "session: /tmp/.X11-unix holds: %s", at ? line : "nothing");
    }
}

/* a path's kind, owner, group and mode in a few words */
static void stat_line(DgReport *r, const char *what, const char *path)
{
    struct stat st;
    if (lstat(path, &st) != 0) {
        dg_report_line(r, "bridge: %s: not there (%s)", what, strerror(errno));
        return;
    }
    dg_report_line(r, "bridge: %s: %s, owner %s (uid %u), group %u, mode %04o", what,
                   S_ISSOCK(st.st_mode)  ? "a socket"
                   : S_ISCHR(st.st_mode) ? "a character device"
                   : S_ISLNK(st.st_mode) ? "a link"
                   : S_ISDIR(st.st_mode) ? "a folder"
                                         : "a file",
                   st.st_uid == getuid() ? "this user"
                   : st.st_uid == 0      ? "root"
                                         : "another user",
                   (unsigned)st.st_uid, (unsigned)st.st_gid, (unsigned)st.st_mode & 07777u);
}

/* the name a process goes by: "sommelier" or "Xwayland" when its comm or one
   of its first arguments' file names starts with it (ChromeOS runs its own
   programs through a loader of its own, so comm may be the loader's), else
   NULL */
static const char *bridge_proc_name(const char *comm, const char *cmdline, size_t len)
{
    static const char *const names[] = {"sommelier", "Xwayland"};
    for (size_t k = 0; k < sizeof names / sizeof names[0]; k++) {
        const size_t nl = strlen(names[k]);
        if (strncmp(comm, names[k], nl) == 0) {
            return names[k];
        }
        int arg = 0;
        for (size_t at = 0; at < len && arg < 4; arg++) {
            const char *a = cmdline + at;
            const char *base = strrchr(a, '/');
            base = base != NULL ? base + 1 : a;
            if (strncmp(base, names[k], nl) == 0) {
                return names[k];
            }
            at += strlen(a) + 1;
        }
    }
    return NULL;
}

void dg_bridge_write(DgReport *r, DgSysFacts *f)
{
    const char *rt = getenv("XDG_RUNTIME_DIR"), *wl = getenv("WAYLAND_DISPLAY");
    char p[600];
    DIR *d;
    struct dirent *e;
    const long tick = sysconf(_SC_CLK_TCK);
    f->bridgeProcs = -1;
    f->bridgeProcsHeld = 0;
    if (!f->access.cros) {
        dg_report_line(r, "bridge: not ChromeOS's Linux environment: its window bridge "
                          "(sommelier) is not looked for");
        return;
    }
    f->bridgeFiles = ico_gpu_access_bridge_units("/");
    dg_report_line(r,
                   "bridge: the units' files (sommelier@.service and sommelier-x@.service in "
                   "systemd's user unit folders): %s",
                   f->bridgeFiles ? "both there" : "not both there");
    stat_line(r, "/dev/wl0", "/dev/wl0");
    if (wl != NULL && start_guard_wayland_socket(wl, rt, p, sizeof p) == 0) {
        stat_line(r, "the Wayland socket's file", p);
    }
    d = opendir("/proc");
    if (d == NULL) {
        dg_report_line(r, "bridge: /proc not readable (%s)", strerror(errno));
        return;
    }
    f->bridgeProcs = 0;
    while ((e = readdir(d)) != NULL) {
        char path[64], comm[64], cmd[512], stat[1024];
        const char *name;
        char state = '?';
        unsigned long long ticks = 0;
        if (e->d_name[0] < '0' || e->d_name[0] > '9' || strlen(e->d_name) > 10) {
            continue;
        }
        snprintf(path, sizeof path, "/proc/%.10s/comm", e->d_name);
        if (read_file(path, comm, sizeof comm) < 0) {
            continue;
        }
        comm[strcspn(comm, "\n")] = '\0';
        snprintf(path, sizeof path, "/proc/%.10s/cmdline", e->d_name);
        memset(cmd, 0, sizeof cmd);
        long cl = read_file(path, cmd, sizeof cmd - 1);
        if (cl < 0) {
            cl = 0;
        }
        name = bridge_proc_name(comm, cmd, (size_t)cl);
        if (name == NULL) {
            continue;
        }
        snprintf(path, sizeof path, "/proc/%.10s/stat", e->d_name);
        if (read_file(path, stat, sizeof stat) < 0 ||
            start_guard_stat_fields(stat, &state, &ticks) != 0) {
            state = '?';
        }
        const int held = state == 'T' || state == 't' || state == 'Z';
        if (strcmp(name, "sommelier") == 0) {
            f->bridgeProcs++;
            f->bridgeProcsHeld += held;
        }
        dg_report_line(r,
                       "bridge: process %s (%s, pid %s): state %c (%s), started %.0f s after "
                       "Linux did",
                       name, comm, e->d_name, state,
                       state == 'R'   ? "running"
                       : state == 'S' ? "sleeping, as a waiting program is"
                       : state == 'D' ? "waiting on the disk or a device, not interruptible"
                       : state == 'Z' ? "ended and not collected: a zombie"
                       : state == 'T' || state == 't' ? "stopped"
                       : state == 'I'                 ? "idle"
                                                      : "not read",
                       tick > 0 ? (double)ticks / (double)tick : 0.0);
    }
    closedir(d);
    if (f->bridgeProcs == 0) {
        dg_report_line(r, "bridge: no process named sommelier is running");
    }
    dg_report_sync(r);
}

void dg_access_write(DgReport *r, DgSysFacts *f)
{
    char text[2048];
    dg_report_section(r, "B. The graphics device and the window systems");
    ico_gpu_access_read("/", NULL, &f->access);
    {
        /* the game's line names the user (its log stays on the player's
           computer); this report is attached to a public issue, so the
           number stays and the name does not */
        IcoGpuAccessFacts shown = f->access;
        if (shown.user[0] != '\0') {
            snprintf(shown.user, sizeof shown.user, "this user");
        }
        dg_report_line(r, "graphics device access (the game's line, the user's name left out): %s",
                       ico_gpu_access_text(&shown, text, sizeof text));
    }
    dg_report_line(r, "graphics device access (the game's second line): %s",
                   ico_gpu_access_env_text("/", env_get, text, sizeof text));
    {
        gid_t gs[64];
        const int n = getgroups(64, gs);
        char line[1024], g[64];
        size_t at = 0;
        line[0] = '\0';
        for (int i = 0; i < n; i++) {
            const int w = snprintf(line + at, sizeof line - at, "%s%s", at ? " " : "",
                                   group_name(gs[i], g, sizeof g));
            if (w > 0 && (size_t)w < sizeof line - at) {
                at += (size_t)w;
            }
        }
        dg_report_line(r, "this process's groups: %s", n > 0 ? line : "none read");
    }
    dri_entries(r, f);
    virtio_lines(r, f);
    session_lines(r, f);
    dg_report_sync(r);
}
