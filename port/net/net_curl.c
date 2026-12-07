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
 * Quitting never waits on the network: the transfer runs through libcurl's
 * multi interface, waited on in slices of ICO_NET_STOP_POLL_MS
 * (curl_multi_poll "blocks until activity is detected on at least one of
 * the handles or timeout_ms has passed", and waits timeout_ms even with no
 * file descriptor: https://curl.se/libcurl/c/curl_multi_poll.html, added in
 * 7.66.0), the stop checked between slices.  A name lookup in flight is the
 * one step that could hold the stop: so the library must resolve
 * asynchronously (CURL_VERSION_ASYNCHDNS; a build without it times a lookup
 * out with SIGALRM only, which CURLOPT_NOSIGNAL turns off:
 * https://curl.se/libcurl/c/CURLOPT_CONNECTTIMEOUT_MS.html), and
 * CURLOPT_QUICK_EXIT (7.87.0, https://curl.se/libcurl/c/CURLOPT_QUICK_EXIT.html)
 * makes removing the transfer forget a resolver thread still blocked
 * instead of waiting for it (lib/asyn-thread.c Curl_resolver_kill, which
 * waits for the thread unless quick_exit is 1, and destroy_async_data,
 * which detaches a thread still in the resolve call:
 * https://github.com/curl/curl/blob/curl-8_11_1/lib/asyn-thread.c#L546-L558
 * and #L406-L419).  A libcurl older than 7.87.0 or without asynchronous
 * lookups is not used (one log line says why).
 *
 * No libcurl header is needed: the few option numbers and the two
 * structures read are libcurl's stable ABI, copied from include/curl/curl.h
 * and include/curl/multi.h
 * (https://github.com/curl/curl/blob/curl-8_11_1/include/curl/curl.h).
 */
#include "net_backend.h"

#include <dlfcn.h>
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
#define C_FOLLOWLOCATION 52
#define C_POSTFIELDSIZE 60
#define C_SSL_VERIFYPEER 64
#define C_HTTPGET 80
#define C_SSL_VERIFYHOST 81
#define C_NOSIGNAL 99
#define C_TIMEOUT_MS 155
#define C_CONNECTTIMEOUT_MS 156
#define C_PROTOCOLS_STR 10318         /* 7.85.0 */
#define C_QUICK_EXIT 322              /* 7.87.0 */
#define C_INFO_RESPONSE_CODE 0x200002 /* CURLINFO_LONG + 2 */
#define C_GLOBAL_DEFAULT 3L
#define C_ERROR_SIZE 256
#define C_VERSION_FIRST 0 /* CURLVERSION_FIRST: the fields read below */
#define C_VERSION_ASYNCHDNS (1 << 7)
#define C_VERSION_MIN 0x075700u /* 7.87.0 */
#define C_MSG_DONE 1            /* CURLMSG_DONE */
/* CURLcode values */
#define C_E_OK 0
#define C_E_UNSUPPORTED_PROTOCOL 1
#define C_E_WRITE_ERROR 23
#define C_E_OUT_OF_MEMORY 27

typedef void CURL;
typedef void CURLM;
struct curl_slist;

/* curl.h struct curl_version_info_data, its CURLVERSION_FIRST fields */
typedef struct CVersionInfo {
    int age;
    const char *version;
    unsigned int version_num;
    const char *host;
    int features;
} CVersionInfo;

/* multi.h struct CURLMsg */
typedef struct CMsg {
    int msg;
    CURL *easy_handle;

    union {
        void *whatever;
        int result;
    } data;
} CMsg;

typedef int (*FnGlobalInit)(long);
typedef CVersionInfo *(*FnVersionInfo)(int);
typedef CURL *(*FnEasyInit)(void);
typedef int (*FnEasySetopt)(CURL *, int, ...);
typedef int (*FnEasyGetinfo)(CURL *, int, ...);
typedef void (*FnEasyCleanup)(CURL *);
typedef const char *(*FnEasyStrerror)(int);
typedef struct curl_slist *(*FnSlistAppend)(struct curl_slist *, const char *);
typedef void (*FnSlistFreeAll)(struct curl_slist *);
typedef CURLM *(*FnMultiInit)(void);
typedef int (*FnMultiHandle)(CURLM *, CURL *);
typedef int (*FnMultiPerform)(CURLM *, int *);
typedef int (*FnMultiPoll)(CURLM *, void *, unsigned int, int, int *);
typedef CMsg *(*FnMultiInfoRead)(CURLM *, int *);
typedef int (*FnMultiCleanup)(CURLM *);

typedef struct CurlLib {
    void *dl;
    FnEasyInit easy_init;
    FnEasySetopt setopt;
    FnEasyGetinfo getinfo;
    FnEasyCleanup cleanup;
    FnEasyStrerror strerror_;
    FnSlistAppend slist_append;
    FnSlistFreeAll slist_free_all;
    FnMultiInit multi_init;
    FnMultiHandle multi_add;
    FnMultiHandle multi_remove;
    FnMultiPerform multi_perform;
    FnMultiPoll multi_poll;
    FnMultiInfoRead multi_info_read;
    FnMultiCleanup multi_cleanup;
} CurlLib;

/* the names libcurl's runtime package installs (libcurl4 / libcurl4t64 on
   Debian and Ubuntu, curl on Arch, libcurl on Fedora: libcurl.so.4; the
   GnuTLS flavour Debian and Ubuntu also ship) */
static const char *const k_sonames[] = {"libcurl.so.4", "libcurl-gnutls.so.4"};

static void *curl_open(char *why, size_t n)
{
    CurlLib *L;
    void *dl = NULL;
    const char *soname = NULL;
    FnGlobalInit global_init;
    FnVersionInfo version_info;
    CVersionInfo *vi;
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
    global_init = (FnGlobalInit)dlsym(dl, "curl_global_init");
    version_info = (FnVersionInfo)dlsym(dl, "curl_version_info");
    L->easy_init = (FnEasyInit)dlsym(dl, "curl_easy_init");
    L->setopt = (FnEasySetopt)dlsym(dl, "curl_easy_setopt");
    L->getinfo = (FnEasyGetinfo)dlsym(dl, "curl_easy_getinfo");
    L->cleanup = (FnEasyCleanup)dlsym(dl, "curl_easy_cleanup");
    L->strerror_ = (FnEasyStrerror)dlsym(dl, "curl_easy_strerror");
    L->slist_append = (FnSlistAppend)dlsym(dl, "curl_slist_append");
    L->slist_free_all = (FnSlistFreeAll)dlsym(dl, "curl_slist_free_all");
    L->multi_init = (FnMultiInit)dlsym(dl, "curl_multi_init");
    L->multi_add = (FnMultiHandle)dlsym(dl, "curl_multi_add_handle");
    L->multi_remove = (FnMultiHandle)dlsym(dl, "curl_multi_remove_handle");
    L->multi_perform = (FnMultiPerform)dlsym(dl, "curl_multi_perform");
    L->multi_poll = (FnMultiPoll)dlsym(dl, "curl_multi_poll");
    L->multi_info_read = (FnMultiInfoRead)dlsym(dl, "curl_multi_info_read");
    L->multi_cleanup = (FnMultiCleanup)dlsym(dl, "curl_multi_cleanup");
    vi = version_info != NULL ? version_info(C_VERSION_FIRST) : NULL;
    if (global_init == NULL || vi == NULL || L->easy_init == NULL || L->setopt == NULL ||
        L->getinfo == NULL || L->cleanup == NULL || L->strerror_ == NULL ||
        L->slist_append == NULL || L->slist_free_all == NULL || L->multi_init == NULL ||
        L->multi_add == NULL || L->multi_remove == NULL || L->multi_perform == NULL ||
        L->multi_poll == NULL || L->multi_info_read == NULL || L->multi_cleanup == NULL) {
        snprintf(why, n, "%s lacks a function the port needs", soname);
        dlclose(dl);
        free(L);
        return NULL;
    }
    /* a stop must never wait on a name lookup (the file's comment) */
    if (vi->version_num < C_VERSION_MIN || (vi->features & C_VERSION_ASYNCHDNS) == 0) {
        snprintf(why, n, "%s is %s%s; the port needs 7.87.0 or later with asynchronous lookups",
                 soname, vi->version != NULL ? vi->version : "?",
                 (vi->features & C_VERSION_ASYNCHDNS) == 0 ? " without asynchronous lookups" : "");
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
    fprintf(stderr, "net: %s loaded (libcurl %s, %s)\n", soname,
            vi->version != NULL ? vi->version : "?", vi->host != NULL ? vi->host : "?");
    return L;
}

static void curl_close(void *ctx)
{
    /* libcurl stays loaded: curl_global_cleanup and dlclose are not safe
       while its TLS library may still hold process-wide state */
    free(ctx);
}

static size_t on_write(char *data, size_t size, size_t nmemb, void *arg)
{
    IcoNetResult *out = (IcoNetResult *)arg;
    size_t len = size * nmemb;

    if (ico_net_body_append(out, data, len) != 0) {
        return 0; /* stops the transfer: CURLE_WRITE_ERROR */
    }
    return len;
}

static void curl_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                         IcoNetResult *out)
{
    CurlLib *L = (CurlLib *)ctx;
    CURL *h = L->easy_init();
    CURLM *m = L->multi_init();
    struct curl_slist *hdrs = NULL;
    char errbuf[C_ERROR_SIZE];
    long status = 0;
    int rc = -1;
    int running = 1;
    int stopped = 0;
    int added = 0;
#ifdef ICO_NET_TEST_LOOPBACK
    const char *protos = "http,https";
#else
    const char *protos = "https";
#endif

    if (h == NULL || m == NULL) {
        ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: no handle");
        goto done;
    }
    errbuf[0] = '\0';
    L->setopt(h, C_URL, job->url);
    if (L->setopt(h, C_PROTOCOLS_STR, protos) != C_E_OK) {
        ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: the protocols could not be limited");
        goto done;
    }
    L->setopt(h, C_QUICK_EXIT, 1L);
    L->setopt(h, C_FOLLOWLOCATION, 0L);
    L->setopt(h, C_SSL_VERIFYPEER, 1L);
    L->setopt(h, C_SSL_VERIFYHOST, 2L);
    L->setopt(h, C_NOSIGNAL, 1L);
    L->setopt(h, C_CONNECTTIMEOUT_MS, (long)ICO_NET_CONNECT_TIMEOUT_MS);
    L->setopt(h, C_TIMEOUT_MS, (long)ICO_NET_TIMEOUT_MS);
    L->setopt(h, C_ERRORBUFFER, errbuf);
    L->setopt(h, C_USERAGENT, job->user_agent);
    L->setopt(h, C_WRITEFUNCTION, on_write);
    L->setopt(h, C_WRITEDATA, out);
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
    if (L->multi_add(m, h) != 0) {
        ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: the transfer could not start");
        goto done;
    }
    added = 1;

    /* the transfer, in slices of at most ICO_NET_STOP_POLL_MS */
    for (;;) {
        if (L->multi_perform(m, &running) != 0) {
            ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: the transfer failed to run");
            goto done;
        }
        if (running == 0) {
            break;
        }
        if (stop(stop_arg)) {
            stopped = 1;
            break;
        }
        if (L->multi_poll(m, NULL, 0, ICO_NET_STOP_POLL_MS, NULL) != 0) {
            ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: the transfer failed to wait");
            goto done;
        }
    }
    if (stopped) {
        ico_net_fail(out, ICO_NET_E_CLOSED, "the network layer is shutting down");
        goto done;
    }
    for (;;) {
        int left = 0;
        CMsg *msg = L->multi_info_read(m, &left);

        if (msg == NULL) {
            break;
        }
        if (msg->msg == C_MSG_DONE && msg->easy_handle == h) {
            rc = msg->data.result;
        }
    }
    if (rc == C_E_OK) {
        L->getinfo(h, C_INFO_RESPONSE_CODE, &status);
        out->error = ICO_NET_OK;
        out->status = (int)status;
        if (out->body == NULL) {
            ico_net_body_append(out, "", 0);
        }
    } else if (rc == C_E_WRITE_ERROR && out->error != ICO_NET_OK) {
        /* the body helper said why (too large, out of memory) */
    } else if (rc == C_E_UNSUPPORTED_PROTOCOL) {
        ico_net_fail(out, ICO_NET_E_REFUSED, "libcurl: %s", L->strerror_(rc));
    } else if (rc == C_E_OUT_OF_MEMORY || rc == -1) {
        ico_net_fail(out, ICO_NET_E_FAILED, "libcurl: %s",
                     rc == -1 ? "the transfer did not report its end" : L->strerror_(rc));
    } else {
        /* lookup, connection, TLS (including a certificate that does not
           check out), timeouts, a cut connection: no answer */
        ico_net_fail(out, ICO_NET_E_TRANSPORT, "%s (curl %d)",
                     errbuf[0] != '\0' ? errbuf : L->strerror_(rc), rc);
    }

done:
    /* removing a transfer mid-way closes its connection; with
       CURLOPT_QUICK_EXIT a resolver thread still blocked is forgotten, not
       waited for */
    if (added) {
        L->multi_remove(m, h);
    }
    if (hdrs != NULL) {
        L->slist_free_all(hdrs);
    }
    if (h != NULL) {
        L->cleanup(h);
    }
    if (m != NULL) {
        L->multi_cleanup(m);
    }
}

static const IcoNetBackend k_curl = {"libcurl", ICO_NET_STOP_POLL_MS, curl_open, curl_perform,
                                     curl_close};

const IcoNetBackend *ico_net_platform_backend(void)
{
    return &k_curl;
}
