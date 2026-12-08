/*
 * port/net/net_backend.h
 *
 * Inside port/net: the interface every platform backend implements
 * (net_winhttp.c, net_curl.c, net_android.c, net_apple.m, net_stub.c), and
 * the helpers they share.  A backend's perform runs on the queue's worker
 * thread, one request at a time.
 */
#ifndef ICO_PORT_NET_BACKEND_H
#define ICO_PORT_NET_BACKEND_H

#include <stddef.h>

#include "net.h"

typedef struct IcoNetJobView {
    const char *url;
    const char *post_data; /* NULL: GET */
    size_t post_len;
    const char *content_type; /* set when post_data is */
    const char *user_agent;
} IcoNetJobView;

typedef struct IcoNetResult {
    int error;  /* ICO_NET_OK or ICO_NET_E_ */
    int status; /* HTTP status with ICO_NET_OK */
    char *body; /* malloc'd, NUL after it; the queue frees it */
    size_t len;
    size_t cap;
    char msg[160]; /* the error's text */
} IcoNetResult;

/* asks whether the queue is shutting down: perform asks at least every
   ICO_NET_STOP_POLL_MS while a request is in flight and then returns
   within its exit_wait_ms */
typedef int (*IcoNetStopFn)(void *arg);

typedef struct IcoNetBackend {
    const char *name;
    /* the most perform takes to return once stop says so (net.h) */
    unsigned int exit_wait_ms;
    /* NULL: unavailable, with the reason in why (one log line says it) */
    void *(*open)(char *why, size_t n);
    void (*perform)(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *stop_arg,
                    IcoNetResult *out);
    void (*close)(void *ctx);
} IcoNetBackend;

/* the backend this build has (one per platform, chosen by CMake) */
const IcoNetBackend *ico_net_platform_backend(void);

/* A queue over another backend (tests: a fake that never touches the
   network).  The URL rule still applies before perform. */
IcoNet *ico_net_create_with(const IcoNetBackend *backend);

/* Appends to out->body; -1 (and out->error ICO_NET_E_TOO_LARGE, or
   ICO_NET_E_FAILED when out of memory) when it would pass
   ICO_NET_REPLY_MAX: the backend stops reading. */
int ico_net_body_append(IcoNetResult *out, const void *data, size_t len);

/* sets out->error and out->msg (printf style) */
void ico_net_fail(IcoNetResult *out, int error, const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 3, 4)))
#endif
    ;

/* the URL's host for logs (no path, no query), into out */
void ico_net_url_host(const char *url, char *out, size_t n);

/* 1 when s is not NULL and every byte of it is printable ASCII (0x20 to
   0x7e): what the Android and Apple backends hand their system's HTTP
   classes as a URL or a header's value (Java's modified UTF-8, NSString) */
int ico_net_header_ok(const char *s);

#ifdef __APPLE__
/* "macOS 15.2" or "iOS 18.1" from NSProcessInfo (net_apple.m): 1, or 0 */
int ico_net_apple_os_text(char *out, size_t n);
#endif

#endif
