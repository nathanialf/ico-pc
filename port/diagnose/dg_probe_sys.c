/*
 * port/diagnose/dg_probe_sys.c
 *
 * The probes without SDL or the renderer (dg_probe.h): the kernel's
 * graphics drivers behind /dev/dri, the X server, the Wayland compositor
 * and the system's graphics and sound libraries.  Each runs in a child of
 * its own: a library that ends its process (Xlib on a broken connection
 * calls exit) or a driver call that hangs ends only that child.
 *
 * The X11 and Wayland libraries are opened at run time (dlopen), as SDL
 * opens them, so the program needs neither to start.
 */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE /* pipe2, CPU_COUNT, dladdr, nftw's FTW_DEPTH, setenv */
#endif
#include "dg_probe.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <unistd.h>

void dg_out_stage(const char *name, double limitS)
{
    printf("@@stage %s %.0f\n", name, limitS);
    fflush(stdout);
}

void dg_out_kv(const char *key, const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    /* one line: a newline in a value (a driver's message) becomes a space */
    for (char *p = buf; *p != '\0'; p++) {
        if (*p == '\n' || *p == '\r') {
            *p = ' ';
        }
    }
    printf("@@ %s %s\n", key, buf);
    fflush(stdout);
}

/* --- /dev/dri: the kernel driver's name and the virtual GPU's 3D --------- */

/* The kernel's DRM interface (linux/include/uapi/drm/drm.h: struct
   drm_version, DRM_IOCTL_VERSION = DRM_IOWR(0x00, struct drm_version);
   drm/virtgpu_drm.h: DRM_IOCTL_VIRTGPU_GETPARAM = DRM_IOWR(DRM_COMMAND_BASE
   0x40 + 0x03, struct drm_virtgpu_getparam), its parameters 1 to 8), written
   out here so no kernel header is needed to build. */
struct dg_drm_version {
    int major, minor, patch;
    size_t nameLen;
    char *name;
    size_t dateLen;
    char *date;
    size_t descLen;
    char *desc;
};

struct dg_virtgpu_getparam {
    uint64_t param;
    uint64_t value; /* a pointer to an int the kernel fills */
};

#define DG_DRM_IOCTL_VERSION _IOWR('d', 0x00, struct dg_drm_version)
#define DG_VIRTGPU_GETPARAM _IOWR('d', 0x40 + 0x03, struct dg_virtgpu_getparam)

static const char *const k_virtParams[] = {
    NULL,           "3d_features",  "capset_query_fix",     "resource_blob",       "host_visible",
    "cross_device", "context_init", "supported_capset_ids", "explicit_debug_name",
};

/* the capability sets a virtual GPU's host offers (linux/virtio_gpu.h:
   VIRTIO_GPU_CAPSET_VIRGL 1, VIRGL2 2, 3 gfxstream's, VENUS 4, 5 crosvm's
   cross-domain (rutabaga's RUTABAGA_CAPSET_CROSS_DOMAIN), DRM 6) */
static void capset_words(unsigned mask, char *out, size_t size)
{
    static const char *const names[] = {"",      "virgl",        "virgl2", "gfxstream-vulkan",
                                        "venus", "cross-domain", "drm"};
    size_t at = 0;
    out[0] = '\0';
    for (unsigned i = 0; i < 32; i++) {
        if (mask & (1u << i)) {
            const int n = snprintf(
                out + at, size - at, "%s%s", at ? ", " : "",
                i < sizeof names / sizeof names[0] && names[i][0] != '\0' ? names[i] : "other");
            if (n < 0 || (size_t)n >= size - at) {
                break;
            }
            at += (size_t)n;
        }
    }
    if (at == 0) {
        snprintf(out, size, "none");
    }
}

int dg_probe_drm(void)
{
    DIR *d;
    struct dirent *e;
    int n = 0;
    dg_out_stage("nodes", 10);
    d = opendir("/dev/dri");
    if (d == NULL) {
        dg_out_kv("dri", "none (%s)", strerror(errno));
        return 0;
    }
    while ((e = readdir(d)) != NULL) {
        char path[300], name[64] = "", date[64] = "", desc[128] = "";
        struct dg_drm_version v;
        int fd;
        if (strncmp(e->d_name, "renderD", 7) != 0 && strncmp(e->d_name, "card", 4) != 0) {
            continue;
        }
        snprintf(path, sizeof path, "/dev/dri/%s", e->d_name);
        n++;
        fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd < 0) {
            const int err = errno;
            fd = open(path, O_RDONLY | O_CLOEXEC);
            if (fd < 0) {
                dg_out_kv("node", "%s: does not open (%s)", e->d_name, strerror(err));
                continue;
            }
            dg_out_kv("node", "%s: opens for reading only (read and write: %s)", e->d_name,
                      strerror(err));
        }
        memset(&v, 0, sizeof v);
        v.nameLen = sizeof name - 1;
        v.name = name;
        v.dateLen = sizeof date - 1;
        v.date = date;
        v.descLen = sizeof desc - 1;
        v.desc = desc;
        if (ioctl(fd, DG_DRM_IOCTL_VERSION, &v) != 0) {
            dg_out_kv("node", "%s: opens; its driver's version not read (%s)", e->d_name,
                      strerror(errno));
            close(fd);
            continue;
        }
        name[sizeof name - 1] = date[sizeof date - 1] = desc[sizeof desc - 1] = '\0';
        dg_out_kv("node", "%s: opens; kernel driver %s %d.%d.%d (%s, %s)", e->d_name, name, v.major,
                  v.minor, v.patch, desc, date);
        if (strncmp(e->d_name, "renderD", 7) == 0) {
            dg_out_kv("render_driver", "%s", name);
        }
        if (strcmp(name, "virtio_gpu") == 0) {
            char line[512];
            size_t at = 0;
            unsigned capsets = 0;
            int haveCapsets = 0;
            line[0] = '\0';
            for (unsigned p = 1; p < sizeof k_virtParams / sizeof k_virtParams[0]; p++) {
                int value = 0;
                struct dg_virtgpu_getparam gp = {p, (uint64_t)(uintptr_t)&value};
                const int r = ioctl(fd, DG_VIRTGPU_GETPARAM, &gp);
                const int w = snprintf(line + at, sizeof line - at, "%s%s %s", at ? ", " : "",
                                       k_virtParams[p],
                                       r == 0 ? (value ? "yes" : "no") : "not asked (old kernel)");
                if (w > 0 && (size_t)w < sizeof line - at) {
                    at += (size_t)w;
                }
                if (p == 7 && r == 0) {
                    capsets = (unsigned)value;
                    haveCapsets = 1;
                }
            }
            dg_out_kv("virtgpu", "%s: %s", e->d_name, line);
            if (haveCapsets) {
                char cw[160];
                capset_words(capsets, cw, sizeof cw);
                dg_out_kv("capsets", "%s (mask 0x%x)", cw, capsets);
            }
        }
        close(fd);
    }
    closedir(d);
    dg_out_kv("nodes", "%d", n);
    return 0;
}

/* --- X11: the server's vendor, version and extensions ------------------- */

typedef void *(*XOpenDisplayFn)(const char *);
typedef char *(*XDisplayStringFn)(void *);
typedef char *(*XServerVendorFn)(void *);
typedef int (*XVendorReleaseFn)(void *);
typedef char **(*XListExtensionsFn)(void *, int *);
typedef int (*XFreeExtensionListFn)(char **);
typedef int (*XCloseDisplayFn)(void *);
typedef int (*XProtocolFn)(void *);

int dg_probe_x11(void)
{
    void *lib, *dpy;
    dg_out_stage("library", 10);
    lib = dlopen("libX11.so.6", RTLD_NOW | RTLD_LOCAL);
    if (lib == NULL) {
        dg_out_kv("x11", "the X11 library does not load: %s", dlerror());
        return 3;
    }
    XOpenDisplayFn openFn = (XOpenDisplayFn)dlsym(lib, "XOpenDisplay");
    XServerVendorFn vendorFn = (XServerVendorFn)dlsym(lib, "XServerVendor");
    XVendorReleaseFn releaseFn = (XVendorReleaseFn)dlsym(lib, "XVendorRelease");
    XListExtensionsFn listFn = (XListExtensionsFn)dlsym(lib, "XListExtensions");
    XFreeExtensionListFn freeFn = (XFreeExtensionListFn)dlsym(lib, "XFreeExtensionList");
    XCloseDisplayFn closeFn = (XCloseDisplayFn)dlsym(lib, "XCloseDisplay");
    XDisplayStringFn stringFn = (XDisplayStringFn)dlsym(lib, "XDisplayString");
    XProtocolFn protoFn = (XProtocolFn)dlsym(lib, "XProtocolVersion");
    if (openFn == NULL || vendorFn == NULL || releaseFn == NULL || listFn == NULL ||
        closeFn == NULL) {
        dg_out_kv("x11", "the X11 library lacks a function this check needs");
        return 3;
    }
    dg_out_stage("connect", 10);
    dpy = openFn(NULL);
    if (dpy == NULL) {
        const char *disp = getenv("DISPLAY");
        dg_out_kv("x11", "no connection to the X server (DISPLAY %s)",
                  disp != NULL ? disp : "not set");
        return 2;
    }
    dg_out_kv("x11_display", "%s", stringFn != NULL ? stringFn(dpy) : "?");
    dg_out_kv("x11_vendor", "%s", vendorFn(dpy));
    dg_out_kv("x11_release", "%d", releaseFn(dpy));
    if (protoFn != NULL) {
        dg_out_kv("x11_protocol", "%d", protoFn(dpy));
    }
    dg_out_stage("extensions", 10);
    {
        int count = 0;
        char **ext = listFn(dpy, &count);
        char line[1000];
        size_t at = 0;
        line[0] = '\0';
        for (int i = 0; ext != NULL && i < count; i++) {
            const int w = snprintf(line + at, sizeof line - at, "%s%s", at ? " " : "", ext[i]);
            if (w < 0 || (size_t)w >= sizeof line - at) {
                break;
            }
            at += (size_t)w;
        }
        dg_out_kv("x11_extensions", "%d: %s", count, line);
        static const char *const want[] = {"DRI3",  "Present",        "GLX", "XWAYLAND", "MIT-SHM",
                                           "RANDR", "XInputExtension"};
        for (size_t k = 0; k < sizeof want / sizeof want[0]; k++) {
            int has = 0;
            for (int i = 0; ext != NULL && i < count; i++) {
                has |= strcmp(ext[i], want[k]) == 0;
            }
            dg_out_kv("x11_has", "%s %s", want[k], has ? "yes" : "no");
        }
        if (ext != NULL && freeFn != NULL) {
            freeFn(ext);
        }
    }
    closeFn(dpy);
    dg_out_kv("x11", "connected");
    return 0;
}

/* --- Wayland: the compositor's globals ----------------------------------- */

/* libwayland-client's calls, by name: wl_display_get_registry is an inline
   of wayland-client-protocol.h that sends WL_DISPLAY_GET_REGISTRY (opcode
   1) through wl_proxy_marshal_flags (libwayland 1.20 and later) or
   wl_proxy_marshal_constructor (earlier) with wl_registry_interface */
typedef void *(*WlConnectFn)(const char *);
typedef void (*WlDisconnectFn)(void *);
typedef int (*WlRoundtripFn)(void *);
typedef uint32_t (*WlProxyVersionFn)(void *);
typedef void *(*WlMarshalFlagsFn)(void *, uint32_t, const void *, uint32_t, uint32_t, ...);
typedef void *(*WlMarshalCtorFn)(void *, uint32_t, const void *, ...);
typedef int (*WlAddListenerFn)(void *, void (**)(void), void *);

typedef struct WlGlobals {
    int count;
    char line[1600];
    size_t at;
} WlGlobals;

static void wl_global(void *data, void *registry, uint32_t name, const char *iface,
                      uint32_t version)
{
    WlGlobals *g = data;
    (void)registry;
    (void)name;
    g->count++;
    const int w = snprintf(g->line + g->at, sizeof g->line - g->at, "%s%s v%u", g->at ? ", " : "",
                           iface, version);
    if (w > 0 && (size_t)w < sizeof g->line - g->at) {
        g->at += (size_t)w;
    }
    if (strcmp(iface, "wl_drm") == 0 || strcmp(iface, "zwp_linux_dmabuf_v1") == 0 ||
        strcmp(iface, "wl_shm") == 0 || strcmp(iface, "wp_presentation") == 0 ||
        strcmp(iface, "wp_fifo_manager_v1") == 0 || strncmp(iface, "zcr_", 4) == 0 ||
        strncmp(iface, "zaura", 5) == 0 || strcmp(iface, "xdg_wm_base") == 0 ||
        strcmp(iface, "wp_viewporter") == 0 || strcmp(iface, "zxdg_decoration_manager_v1") == 0) {
        dg_out_kv("wl_has", "%s v%u", iface, version);
    }
}

static void wl_global_remove(void *data, void *registry, uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

int dg_probe_wayland(void)
{
    void *lib, *dpy, *reg;
    WlGlobals g;
    void (*listener[2])(void) = {(void (*)(void))wl_global, (void (*)(void))wl_global_remove};
    memset(&g, 0, sizeof g);
    dg_out_stage("library", 10);
    lib = dlopen("libwayland-client.so.0", RTLD_NOW | RTLD_LOCAL);
    if (lib == NULL) {
        dg_out_kv("wayland", "the Wayland library does not load: %s", dlerror());
        return 3;
    }
    WlConnectFn connectFn = (WlConnectFn)dlsym(lib, "wl_display_connect");
    WlDisconnectFn disconnectFn = (WlDisconnectFn)dlsym(lib, "wl_display_disconnect");
    WlRoundtripFn roundtripFn = (WlRoundtripFn)dlsym(lib, "wl_display_roundtrip");
    WlProxyVersionFn versionFn = (WlProxyVersionFn)dlsym(lib, "wl_proxy_get_version");
    WlMarshalFlagsFn flagsFn = (WlMarshalFlagsFn)dlsym(lib, "wl_proxy_marshal_flags");
    WlMarshalCtorFn ctorFn = (WlMarshalCtorFn)dlsym(lib, "wl_proxy_marshal_constructor");
    WlAddListenerFn addFn = (WlAddListenerFn)dlsym(lib, "wl_proxy_add_listener");
    const void *regIface = dlsym(lib, "wl_registry_interface");
    if (connectFn == NULL || roundtripFn == NULL || addFn == NULL || regIface == NULL ||
        (flagsFn == NULL && ctorFn == NULL)) {
        dg_out_kv("wayland", "the Wayland library lacks a function this check needs");
        return 3;
    }
    dg_out_stage("connect", 10);
    dpy = connectFn(NULL);
    if (dpy == NULL) {
        const char *w = getenv("WAYLAND_DISPLAY");
        dg_out_kv("wayland", "no connection to the compositor (WAYLAND_DISPLAY %s: %s)",
                  w != NULL ? w : "not set", strerror(errno));
        return 2;
    }
    dg_out_stage("globals", 10);
    if (flagsFn != NULL && versionFn != NULL) {
        reg = flagsFn(dpy, 1, regIface, versionFn(dpy), 0, NULL);
    } else {
        reg = ctorFn(dpy, 1, regIface, NULL);
    }
    if (reg == NULL || addFn(reg, listener, &g) != 0) {
        dg_out_kv("wayland", "connected; its registry not read");
        disconnectFn(dpy);
        return 2;
    }
    if (roundtripFn(dpy) < 0) {
        dg_out_kv("wayland", "connected; the registry's round trip failed (%s)", strerror(errno));
        disconnectFn(dpy);
        return 2;
    }
    dg_out_kv("wl_globals", "%d: %s", g.count, g.line);
    dg_out_kv("wayland", "connected");
    if (disconnectFn != NULL) {
        disconnectFn(dpy);
    }
    return 0;
}

/* --- the libraries a start loads, and their versions ------------------- */

static const char *const k_libs[] = {
    "libvulkan.so.1",      "libEGL.so.1",          "libGL.so.1",       "libGLX.so.0",
    "libGLESv2.so.2",      "libgbm.so.1",          "libdrm.so.2",      "libX11.so.6",
    "libX11-xcb.so.1",     "libxcb.so.1",          "libxcb-dri3.so.0", "libwayland-client.so.0",
    "libwayland-egl.so.1", "libxkbcommon.so.0",    "libdecor-0.so.0",  "libasound.so.2",
    "libpulse.so.0",       "libpipewire-0.3.so.0", "libdbus-1.so.3",   "libudev.so.1",
};

/* the file a loaded library came from, by /proc/self/maps (its link
   resolved: libvulkan.so.1 -> libvulkan.so.1.4.309) */
static int lib_file(void *handle, const char *soname, char *out, size_t size)
{
    void *sym = NULL;
    Dl_info info;
    (void)soname;
    /* any symbol of the library itself names its file through dladdr */
    static const char *const probes[] = {"vkGetInstanceProcAddr",
                                         "eglGetProcAddress",
                                         "glXGetProcAddress",
                                         "glGetString",
                                         "gbm_create_device",
                                         "drmGetVersion",
                                         "XOpenDisplay",
                                         "XGetXCBConnection",
                                         "xcb_connect",
                                         "xcb_dri3_id",
                                         "wl_display_connect",
                                         "wl_egl_window_create",
                                         "xkb_context_new",
                                         "libdecor_new",
                                         "snd_pcm_open",
                                         "pa_context_new",
                                         "pw_init",
                                         "dbus_bus_get",
                                         "udev_new"};
    for (size_t i = 0; i < sizeof probes / sizeof probes[0] && sym == NULL; i++) {
        sym = dlsym(handle, probes[i]);
    }
    if (sym == NULL || dladdr(sym, &info) == 0 || info.dli_fname == NULL) {
        snprintf(out, size, "loaded (its file not named)");
        return -1;
    }
    char real[512];
    if (realpath(info.dli_fname, real) == NULL) {
        snprintf(real, sizeof real, "%s", info.dli_fname);
    }
    snprintf(out, size, "%s", real);
    return 0;
}

typedef int32_t (*VkEnumVersionFn)(uint32_t *);
typedef void *(*VkGetProcFn)(void *, const char *);
typedef const char *(*EglQueryStringFn)(void *, int);

int dg_probe_libs(void)
{
    dg_out_stage("load", 20);
    for (size_t i = 0; i < sizeof k_libs / sizeof k_libs[0]; i++) {
        void *h = dlopen(k_libs[i], RTLD_LAZY | RTLD_LOCAL);
        char file[512];
        if (h == NULL) {
            dg_out_kv("lib", "%s: not found", k_libs[i]);
            continue;
        }
        (void)lib_file(h, k_libs[i], file, sizeof file);
        dg_out_kv("lib", "%s: %s", k_libs[i], file);
        if (strcmp(k_libs[i], "libvulkan.so.1") == 0) {
            VkGetProcFn gp = (VkGetProcFn)dlsym(h, "vkGetInstanceProcAddr");
            VkEnumVersionFn ev =
                gp != NULL ? (VkEnumVersionFn)gp(NULL, "vkEnumerateInstanceVersion") : NULL;
            uint32_t v = 0;
            if (ev != NULL && ev(&v) == 0) {
                dg_out_kv("vulkan_loader", "Vulkan %u.%u.%u", (v >> 22) & 0x7Fu, (v >> 12) & 0x3FFu,
                          v & 0xFFFu);
            } else {
                dg_out_kv("vulkan_loader", "Vulkan 1.0 (no vkEnumerateInstanceVersion)");
            }
        }
        if (strcmp(k_libs[i], "libEGL.so.1") == 0) {
            EglQueryStringFn qs = (EglQueryStringFn)dlsym(h, "eglQueryString");
            /* EGL_NO_DISPLAY with EGL_EXTENSIONS (0x3055): the client's
               extensions, which name the platforms (x11, wayland, surfaceless,
               device); EGL_VERSION 0x3054 */
            const char *ext = qs != NULL ? qs(NULL, 0x3055) : NULL;
            const char *ver = qs != NULL ? qs(NULL, 0x3054) : NULL;
            dg_out_kv("egl_client", "version %s; extensions %s", ver != NULL ? ver : "not given",
                      ext != NULL ? ext : "none");
        }
    }
    return 0;
}
