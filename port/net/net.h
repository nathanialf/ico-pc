/*
 * port/net/net.h
 *
 * The port's one network path: HTTPS requests to RetroAchievements, one
 * after another on a worker thread, answered on the caller's thread
 * (docs/port/RA.md, "The network layer").
 *
 *   - Only https:// URLs whose host is retroachievements.org or one of its
 *     subdomains are sent; anything else is answered ICO_NET_E_REFUSED
 *     without touching the network.  No redirect is followed.
 *   - TLS and its certificate check are the operating system's (WinHTTP on
 *     Windows, the system's libcurl loaded at run time on Linux,
 *     HttpsURLConnection on Android, NSURLSession on macOS and iOS); the
 *     check is never switched off.  Without one (Linux without a usable
 *     libcurl) every request is answered ICO_NET_E_UNAVAILABLE.
 *   - ico_net_submit copies its strings; the reply comes from ico_net_pump
 *     on the thread that calls it, exactly once per accepted request, or
 *     from ico_net_destroy (ICO_NET_E_CLOSED for those that never ran).
 *
 * The program uses it through port/ra/ra_host.c only, once someone signs in
 * to RetroAchievements or an account is kept; there is no config key.
 */
#ifndef ICO_PORT_NET_H
#define ICO_PORT_NET_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The largest reply body kept: a longer one is dropped (logged, answered
   ICO_NET_E_TOO_LARGE).  A RetroAchievements set's JSON is far smaller. */
#define ICO_NET_REPLY_MAX (4u * 1024u * 1024u)
/* Name lookup and connection, then the whole request: a request that
   takes longer is answered ICO_NET_E_TRANSPORT. */
#define ICO_NET_CONNECT_TIMEOUT_MS 10000
#define ICO_NET_TIMEOUT_MS 30000
/* Quitting never waits on the network.  A request in flight is waited on in
   slices of ICO_NET_STOP_POLL_MS, the stop checked between them (libcurl's
   curl_multi_poll, WinHTTP's completion event), and abandoned at the next
   one.  Windows then waits up to ICO_NET_CANCEL_WAIT_MS for WinHTTP's
   word that the cancelled request's memory is no longer used
   (WINHTTP_CALLBACK_STATUS_HANDLE_CLOSING); past that the memory is left
   allocated (logged) rather than waited on.  ico_net_exit_wait_ms gives the
   backend's bound: ICO_NET_STOP_POLL_MS with libcurl,
   ICO_NET_STOP_POLL_MS + ICO_NET_CANCEL_WAIT_MS with WinHTTP. */
#define ICO_NET_STOP_POLL_MS 50
#define ICO_NET_CANCEL_WAIT_MS 1000
/* The only host the layer talks to (and its subdomains) */
#define ICO_NET_HOST "retroachievements.org"

enum {
    ICO_NET_OK = 0,        /* status and body are the server's */
    ICO_NET_E_TRANSPORT,   /* no answer (lookup, connection, TLS, timeout): may work later */
    ICO_NET_E_REFUSED,     /* not sent: not https, or not RetroAchievements' host */
    ICO_NET_E_UNAVAILABLE, /* not sent: this system has no HTTPS backend */
    ICO_NET_E_TOO_LARGE,   /* the body passed ICO_NET_REPLY_MAX */
    ICO_NET_E_CLOSED,      /* the layer shut down before the request ran */
    ICO_NET_E_FAILED       /* any other failure (out of memory, the backend's own) */
};

typedef struct IcoNetReply {
    int error;        /* ICO_NET_OK or an ICO_NET_E_ value */
    int status;       /* the HTTP status with ICO_NET_OK, else 0 */
    const char *body; /* the body (NUL after it), or the error's text */
    size_t body_len;
} IcoNetReply;

/* Runs on the thread that calls ico_net_pump (or ico_net_destroy); reply
   and its body live for the call only.  It may submit again. */
typedef void (*IcoNetDoneFn)(void *userdata, const IcoNetReply *reply);

typedef struct IcoNet IcoNet;

/* The platform's backend; logs whether HTTPS is available.  NULL only when
   out of memory.  Without a backend the queue still answers every request
   (ICO_NET_E_UNAVAILABLE) and the program is otherwise unaffected. */
IcoNet *ico_net_create(void);
/* 1 when requests can be sent */
int ico_net_available(const IcoNet *net);
/* the backend's name ("winhttp", "libcurl", "HttpsURLConnection",
   "NSURLSession", "none") */
const char *ico_net_backend(const IcoNet *net);
/* the most ico_net_destroy waits for a request in flight, in ms (0 without
   a backend) */
unsigned int ico_net_exit_wait_ms(const IcoNet *net);

/* Queues one request: post_data NULL is a GET, else a POST of strlen bytes
   with content_type (NULL: application/x-www-form-urlencoded).  Every string
   is copied.  0: done will run exactly once.  -1: out of memory, done will
   never run (the caller answers itself). */
int ico_net_submit(IcoNet *net, const char *url, const char *post_data, const char *content_type,
                   const char *user_agent, IcoNetDoneFn done, void *userdata);

/* Delivers the finished replies on this thread; the number delivered */
int ico_net_pump(IcoNet *net);

/* Requests not yet answered (queued, on the wire, or waiting for a pump) */
unsigned int ico_net_pending(const IcoNet *net);

/* Stops the worker (a request in flight is abandoned within
   ico_net_exit_wait_ms), joins it, answers every request still unanswered
   (finished ones with their reply, the rest ICO_NET_E_CLOSED, also those
   submitted from a callback meanwhile), then frees. */
void ico_net_destroy(IcoNet *net);

#ifdef __ANDROID__
/* Android: finds the app's Java class for HTTPS (net_android.c) and keeps
   it for the run.  Call at start on the program's main thread, on its own
   stack (not from a game fiber: Java refuses calls made there); a queue
   made later, from anywhere, then needs no Java call to open.  0, or -1
   (ico_net_android_prepare_why says why; a later queue's open tries
   again where it can).  Logs the success. */
int ico_net_android_prepare(void);
const char *ico_net_android_prepare_why(void);
#endif

/* 1 when url is https:// with RetroAchievements' host (the shipped rule) */
int ico_net_url_allowed(const char *url);

/* Operating system name and version for the User-Agent: "Windows 11",
   "Windows 10", "Linux 6.14" (kernel major.minor only), "Android 13"
   (ro.build.version.release, the property Build.VERSION.RELEASE reads),
   "macOS 15.2" and "iOS 18.1" (NSProcessInfo operatingSystemVersion,
   major.minor); platform as given when the version cannot be read.  No host
   name, no device model, no architecture, no user data.  The length. */
size_t ico_os_text(char *out, size_t n, const char *platform);

/* "<name> <major>[.<minor>]" from the leading numbers of release ("8.1.0"
   gives "Android 8.1", "13" gives "Android 13", "18.1.1" "iOS 18.1"); the
   rest of release is ignored.  0 (out "") when release does not start with
   a digit, name is not printable ASCII or the text does not fit; else the
   length. */
size_t ico_os_version_text(char *out, size_t n, const char *name, const char *release);

#ifdef __cplusplus
}
#endif

#endif
