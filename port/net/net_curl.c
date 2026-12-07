/*
 * port/net/net_curl.c
 *
 * Linux: the system's libcurl, loaded at run time (net_backend.h).  The
 * Linux package needs nothing beyond SDL3, the C library and libvulkan
 * (tools/package_linux.sh checks the program's NEEDED list), the way SDL3
 * loads the sound servers by name: libcurl is looked up when the network
 * layer starts; without it RetroAchievements is unavailable (one log line)
 * and nothing else changes.  TLS, its certificate store and the check are
 * libcurl's own as the system configured it; nothing here turns the check
 * off (CURLOPT_SSL_VERIFYPEER and CURLOPT_SSL_VERIFYHOST are set to their
 * defaults, 1 and 2, explicitly).
 *
 * No libcurl header is needed: the few option numbers are libcurl's stable
 * ABI, copied from include/curl/curl.h
 * (https://github.com/curl/curl/blob/curl-8_11_1/include/curl/curl.h).
 */
#include "net_backend.h"

#include <dlfcn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* include/curl/curl.h: CURLOPTTYPE_LONG 0, _OBJECTPOINT 10000,
   _FUNCTIONPOINT 20000 (+ the option's number) */
#define C_WRITEDATA 10001
#define C_URL 10002
#define C_ERRORBUFFER 10010
#define C_WRITEFUNCTION 20011
#define C_POSTFIELDS 10015
#define C_USERAGENT 10018
#define C_HTTPHEADER 10023
#define C_NOPROGRESS 43
#define C_FOLLOWLOCATION 52
#define C_XFERINFODATA 10057
#define C_POSTFIELDSIZE 60
#define C_SSL_VERIFYPEER 64
#define C_HTTPGET 80
#define C_SSL_VERIFYHOST 81
#define C_NOSIGNAL 99
#define C_TIMEOUT_MS 155
#define C_CONNECTTIMEOUT_MS 156
#define C_PROTOCOLS 181 /* a bit mask; before 7.85.0 the only form */
#define C_XFERINFOFUNCTION 20219
#define C_PROTOCOLS_STR 10318 /* 7.85.0 and later */
#define C_PROTO_HTTP 1L
#define C_PROTO_HTTPS 2L
#define C_INFO_RESPONSE_CODE 0x200002 /* CURLINFO_LONG + 2 */
#define C_GLOBAL_DEFAULT 3L
#define C_ERROR_SIZE 256
/* CURLcode values */
#define C_E_OK 0
#define C_E_UNSUPPORTED_PROTOCOL 1
#define C_E_WRITE_ERROR 23
#define C_E_OUT_OF_MEMORY 27
#define C_E_ABORTED_BY_CALLBACK 42

typedef void CURL;
struct curl_slist;
typedef int (*FnGlobalInit)(long);
typedef CURL *(*FnEasyInit)(void);
typedef int (*FnEasySetopt)(CURL *, int, ...);
typedef int (*FnEasyPerform)(CURL *);
typedef int (*FnEasyGetinfo)(CURL *, int, ...);
typedef void (*FnEasyCleanup)(CURL *);
typedef const char *(*FnEasyStrerror)(int);
typedef struct curl_slist *(*FnSlistAppend)(struct curl_slist *, const char *);
typedef void (*FnSlistFreeAll)(struct curl_slist *);
typedef char *(*FnVersion)(void);

typedef struct CurlLib {
    void *dl;
    const char *soname;
    FnEasyInit easy_init;
    FnEasySetopt setopt;
    FnEasyPerform perform;
    FnEasyGetinfo getinfo;
    FnEasyCleanup cleanup;
    FnEasyStrerror strerror_;
    FnSlistAppend slist_append;
    FnSlistFreeAll slist_free_all;
} CurlLib;

/* the names libcurl's runtime package installs (libcurl4 / libcurl4t64 on
   Debian and Ubuntu, curl on Arch, libcurl on Fedora: libcurl.so.4; the
   GnuTLS flavour Debian and Ubuntu also ship) */
static const char *const k_sonames[] = {"libcurl.so.4", "libcurl-gnutls.so.4"};

static void *sym(void *dl, const char *name)
{
    return dlsym(dl, name);
}

static void *curl_open(char *why, size_t n)
{
    CurlLib *L;
    void *dl = NULL;
    const char *soname = NULL;
    FnGlobalInit global_init;
    FnVersion version;
    size_t i;

    for (i = 0; i < sizeof(k_sonames) / sizeof(k_sonames[0]) && dl == NULL; i++) {
        dl = dlopen(k_sonames[i], RTLD_NOW | RTLD_LOCAL);
        soname = k_sonames[i];
    }
    if (dl == NULL) {
        snprintf(why, n, "libcurl (libcurl.so.4) is not installed");
        return NULL;
    }
    L = (CurlLib *)calloc(1, sizeof(*L));
    if (L == NULL) {
        snprintf(why, n, "out of memory");
        dlclose(dl);
        return NULL;
    }
    L->dl = dl;
    L->soname = soname;
    global_init = (FnGlobalInit)sym(dl, "curl_global_init");
    version = (FnVersion)sym(dl, "curl_version");
    L->easy_init = (FnEasyInit)sym(dl, "curl_easy_init");
    L->setopt = (FnEasySetopt)sym(dl, "curl_easy_setopt");
    L->perform = (FnEasyPerform)sym(dl, "curl_easy_perform");
    L->getinfo = (FnEasyGetinfo)sym(dl, "curl_easy_getinfo");
    L->cleanup = (FnEasyCleanup)sym(dl, "curl_easy_cleanup");
    L->strerror_ = (FnEasyStrerror)sym(dl, "curl_easy_strerror");
    L->slist_append = (FnSlistAppend)sym(dl, "curl_slist_append");
    L->slist_free_all = (FnSlistFreeAll)sym(dl, "curl_slist_free_all");
    if (global_init == NULL || L->easy_init == NULL || L->setopt == NULL || L->perform == NULL ||
        L->getinfo == NULL || L->cleanup == NULL || L->strerror_ == NULL ||
        L->slist_append == NULL || L->slist_free_all == NULL) {
        snprintf(why, n, "%s lacks a function the port needs", soname);
        dlclose(dl);
        free(L);
        return NULL;
    }
    /* once, on the thread that starts the layer, before the worker exists
       (curl_global_init is not thread-safe before 7.84.0) */
    if (global_init(C_GLOBAL_DEFAULT) != C_E_OK) {
        snprintf(why, n, "%s did not start", soname);
        dlclose(dl);
        free(L);
        return NULL;
    }
    fprintf(stderr, "net: %s loaded (%s)\n", soname, version != NULL ? version() : "?");
    return L;
}

static void curl_close(void *ctx)
{
    /* libcurl stays loaded: curl_global_cleanup and dlclose are not safe
       while its TLS library may still hold process-wide state */
    free(ctx);
}

typedef struct CurlXfer {
    IcoNetResult *out;
    IcoNetStopFn stop;
    void *stop_arg;
    int stopped;
} CurlXfer;

static size_t on_write(char *data, size_t size, size_t nmemb, void *arg)
{
    CurlXfer *x = (CurlXfer *)arg;
    size_t len = size * nmemb;

    if (ico_net_body_append(x->out, data, len) != 0) {
        return 0; /* stops the transfer: CURLE_WRITE_ERROR */
    }
    return len;
}

static int on_progress(void *arg, int64_t dltotal, int64_t dlnow, int64_t ultotal, int64_t ulnow)
{
    CurlXfer *x = (CurlXfer *)arg;

    (void)dltotal;
    (void)dlnow;
    (void)ultotal;
    (void)ulnow;
    if (x->stop(x->stop_arg)) {
        x->stopped = 1;
        return 1; /* CURLE_ABORTED_BY_CALLBACK */
    }
    return 0;
}

static void curl_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                         IcoNetResult *out)
{
    CurlLib *L = (CurlLib *)ctx;
    CURL *h = L->easy_init();
    struct curl_slist *hdrs = NULL;
    char errbuf[C_ERROR_SIZE];
    CurlXfer x;
    long status = 0;
    int rc;
#ifdef ICO_NET_TEST_LOOPBACK
    const char *protos = "http,https";
    const long proto_mask = C_PROTO_HTTP | C_PROTO_HTTPS;
#else
    const char *protos = "https";
    const long proto_mask = C_PROTO_HTTPS;
#endif

    if (h == NULL) {
        ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: no handle");
        return;
    }
    memset(&x, 0, sizeof(x));
    x.out = out;
    x.stop = stop;
    x.stop_arg = stop_arg;
    errbuf[0] = '\0';
    L->setopt(h, C_URL, job->url);
    if (L->setopt(h, C_PROTOCOLS_STR, protos) != C_E_OK) {
        L->setopt(h, C_PROTOCOLS, proto_mask);
    }
    L->setopt(h, C_FOLLOWLOCATION, 0L);
    L->setopt(h, C_SSL_VERIFYPEER, 1L);
    L->setopt(h, C_SSL_VERIFYHOST, 2L);
    L->setopt(h, C_NOSIGNAL, 1L);
    L->setopt(h, C_CONNECTTIMEOUT_MS, (long)ICO_NET_CONNECT_TIMEOUT_MS);
    L->setopt(h, C_TIMEOUT_MS, (long)ICO_NET_TIMEOUT_MS);
    L->setopt(h, C_ERRORBUFFER, errbuf);
    L->setopt(h, C_USERAGENT, job->user_agent);
    L->setopt(h, C_WRITEFUNCTION, on_write);
    L->setopt(h, C_WRITEDATA, &x);
    L->setopt(h, C_NOPROGRESS, 0L);
    L->setopt(h, C_XFERINFOFUNCTION, on_progress);
    L->setopt(h, C_XFERINFODATA, &x);
    if (job->post_data != NULL) {
        char ct[256];

        snprintf(ct, sizeof(ct), "Content-Type: %s", job->content_type);
        hdrs = L->slist_append(NULL, ct);
        /* no "Expect: 100-continue" round trip */
        if (hdrs != NULL) {
            struct curl_slist *more = L->slist_append(hdrs, "Expect:");

            if (more != NULL) {
                hdrs = more;
            }
        }
        L->setopt(h, C_HTTPHEADER, hdrs);
        L->setopt(h, C_POSTFIELDSIZE, (long)job->post_len);
        L->setopt(h, C_POSTFIELDS, job->post_data);
    } else {
        L->setopt(h, C_HTTPGET, 1L);
    }
    rc = L->perform(h);
    if (rc == C_E_OK) {
        L->getinfo(h, C_INFO_RESPONSE_CODE, &status);
        out->error = ICO_NET_OK;
        out->status = (int)status;
        if (out->body == NULL) {
            ico_net_body_append(out, "", 0);
        }
    } else if (rc == C_E_ABORTED_BY_CALLBACK && x.stopped) {
        ico_net_fail(out, ICO_NET_E_CLOSED, "the network layer is shutting down");
    } else if (rc == C_E_WRITE_ERROR && out->error != ICO_NET_OK) {
        /* the body helper said why (too large, out of memory) */
    } else if (rc == C_E_UNSUPPORTED_PROTOCOL) {
        ico_net_fail(out, ICO_NET_E_REFUSED, "libcurl: %s", L->strerror_(rc));
    } else if (rc == C_E_OUT_OF_MEMORY) {
        ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: %s", L->strerror_(rc));
    } else {
        /* lookup, connection, TLS (including a certificate that does not
           check out), timeouts, a cut connection: no answer */
        ico_net_fail(out, ICO_NET_E_TRANSPORT, "%s (curl %d)",
                     errbuf[0] != '\0' ? errbuf : L->strerror_(rc), rc);
    }
    if (hdrs != NULL) {
        L->slist_free_all(hdrs);
    }
    L->cleanup(h);
}

static const IcoNetBackend k_curl = {"libcurl", curl_open, curl_perform, curl_close};

const IcoNetBackend *ico_net_platform_backend(void)
{
    return &k_curl;
}
