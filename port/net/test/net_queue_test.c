/*
 * port/net/test/net_queue_test.c
 *
 * The network layer's queue (port/net/net.h) with the system's libcurl
 * against a small HTTP server inside this process on 127.0.0.1 (the test
 * seam: ico_net_loopback lets plain http to 127.0.0.1 through; the
 * program's ico_net does not).  No request leaves the machine: the only
 * URLs submitted are the loopback server's, and ones the URL rule refuses
 * before any lookup.
 *
 * Asserts: a POST's body, Content-Type and User-Agent as the server got
 * them (no Expect header, a line break in the User-Agent never splits it
 * into a second header), a GET, an HTTP status passed through, a 1 MiB
 * reply whole, a reply one byte over ICO_NET_REPLY_MAX dropped as too
 * large, a refused connection answered ICO_NET_E_TRANSPORT (retryable),
 * the URL rule (http, other hosts, a port, user information refused with
 * no connection), shutdown with one request on the wire whose reply the
 * server holds open and three queued (all answered ICO_NET_E_CLOSED once,
 * a submit from inside a callback during shutdown answered too; three
 * rounds, ico_net_destroy returning within ICO_NET_STOP_POLL_MS plus
 * scheduling slack at the quickest, not held under sanitizers), a queue without a backend
 * answering ICO_NET_E_UNAVAILABLE, and every callback exactly once.
 *
 * Before libcurl, on every Linux host: the URL rule's and the header rule's
 * cases (ico_net_header_ok: printable ASCII only, what the Android and
 * Apple backends hand their system's classes), the reply ceiling of
 * ico_net_body_append that every backend appends through (exactly
 * ICO_NET_REPLY_MAX kept, one byte more refused), and shutdown through a
 * fake backend that waits in ICO_NET_STOP_POLL_MS slices as the Android
 * and Apple backends do (one request held, two queued: all answered
 * ICO_NET_E_CLOSED once, destroy within the bound plus slack).
 *
 * Exit 77 (skipped) when the system has no libcurl, after those.
 */
#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include "ico_thread.h"
#include "net.h"
#include "net_backend.h"

static int g_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "net_queue_test: %s:%d: %s\n", __FILE__, __LINE__, #c);                \
            g_fail = 1;                                                                            \
        }                                                                                          \
    } while (0)

/* --- the loopback server --------------------------------------------------- */

#define BIG_BYTES (1024u * 1024u)
#define SHUT_ROUNDS 3
#define SHUT_SLACK_MS 250.0

#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define SANITIZED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer) ||                         \
    __has_feature(undefined_behavior_sanitizer)
#define SANITIZED 1
#endif
#endif
#ifndef SANITIZED
#define SANITIZED 0
#endif
#define MAX_SEEN 32

typedef struct Seen {
    char method[8];
    char path[64];
    char ua[256];
    char ctype[128];
    int expect;
    int x_evil;
    size_t content_length;
    char *body;
    size_t body_len;
} Seen;

static struct {
    int fd;
    unsigned short port;
    IcoThread *th;
    IcoMutex *m;
    int stop;
    int holds; /* /hold requests begun */
    int seen_n;
    Seen seen[MAX_SEEN];
} S;

static int srv_stop(void)
{
    int s;

    ico_mutex_lock(S.m);
    s = S.stop;
    ico_mutex_unlock(S.m);
    return s;
}

static void send_all(int c, const char *p, size_t n)
{
    while (n > 0) {
        ssize_t w = send(c, p, n, MSG_NOSIGNAL);

        if (w <= 0) {
            return; /* the client went away (the too-large case) */
        }
        p += w;
        n -= (size_t)w;
    }
}

static void respond(int c, int status, const char *body, size_t len)
{
    char h[256];
    int hn = snprintf(h, sizeof(h),
                      "HTTP/1.1 %d X\r\nContent-Type: text/plain\r\nContent-Length: %zu\r\n"
                      "Connection: close\r\n\r\n",
                      status, len);

    send_all(c, h, (size_t)hn);
    send_all(c, body, len);
}

static const char *header_value(const char *head, const char *name, char *out, size_t n)
{
    const char *p = head;
    size_t nl = strlen(name);

    out[0] = '\0';
    while ((p = strstr(p, "\r\n")) != NULL) {
        p += 2;
        if (strncasecmp(p, name, nl) == 0 && p[nl] == ':') {
            const char *v = p + nl + 1;
            size_t i = 0;

            while (*v == ' ') {
                v++;
            }
            while (v[i] != '\r' && v[i] != '\0' && i + 1 < n) {
                out[i] = v[i];
                i++;
            }
            out[i] = '\0';
            return out;
        }
    }
    return NULL;
}

static void serve(int c)
{
    char head[8192];
    size_t hn = 0;
    char *end = NULL;
    Seen sn;
    char v[256];
    char *body;
    size_t have;

    memset(&sn, 0, sizeof(sn));
    while (hn + 1 < sizeof(head)) {
        ssize_t r = recv(c, head + hn, sizeof(head) - 1 - hn, 0);

        if (r <= 0) {
            return;
        }
        hn += (size_t)r;
        head[hn] = '\0';
        end = strstr(head, "\r\n\r\n");
        if (end != NULL) {
            break;
        }
    }
    if (end == NULL) {
        return;
    }
    sscanf(head, "%7s %63s", sn.method, sn.path);
    header_value(head, "User-Agent", sn.ua, sizeof(sn.ua));
    header_value(head, "Content-Type", sn.ctype, sizeof(sn.ctype));
    sn.expect = header_value(head, "Expect", v, sizeof(v)) != NULL;
    sn.x_evil = header_value(head, "X-Evil", v, sizeof(v)) != NULL;
    if (header_value(head, "Content-Length", v, sizeof(v)) != NULL) {
        sn.content_length = (size_t)strtoul(v, NULL, 10);
    }
    body = (char *)malloc(sn.content_length + 1);
    have = hn - (size_t)(end + 4 - head);
    if (body == NULL) {
        return;
    }
    memcpy(body, end + 4, have < sn.content_length ? have : sn.content_length);
    while (have < sn.content_length) {
        ssize_t r = recv(c, body + have, sn.content_length - have, 0);

        if (r <= 0) {
            break;
        }
        have += (size_t)r;
    }
    body[have < sn.content_length ? have : sn.content_length] = '\0';
    sn.body = body;
    sn.body_len = have < sn.content_length ? have : sn.content_length;

    ico_mutex_lock(S.m);
    if (S.seen_n < MAX_SEEN) {
        S.seen[S.seen_n++] = sn;
    } else {
        free(sn.body);
    }
    ico_mutex_unlock(S.m);

    if (strcmp(sn.path, "/echo") == 0) {
        char out[512];
        int n = snprintf(out, sizeof(out), "ok %zu", sn.body_len);

        respond(c, 200, out, (size_t)n);
    } else if (strcmp(sn.path, "/teapot") == 0) {
        respond(c, 418, "teapot", 6);
    } else if (strcmp(sn.path, "/big") == 0 || strcmp(sn.path, "/huge") == 0) {
        size_t len = sn.path[1] == 'b' ? BIG_BYTES : (size_t)ICO_NET_REPLY_MAX + 1;
        char *b = (char *)malloc(len);
        size_t i;

        if (b != NULL) {
            for (i = 0; i < len; i++) {
                b[i] = (char)('a' + (i * 7u) % 26u);
            }
            respond(c, 200, b, len);
            free(b);
        }
    } else if (strcmp(sn.path, "/hold") == 0) {
        /* no answer: the client gives up (shutdown) or the test ends */
        ico_mutex_lock(S.m);
        S.holds++;
        ico_mutex_unlock(S.m);
        while (!srv_stop()) {
            struct pollfd p = {c, POLLIN, 0};
            char tmp[64];

            if (poll(&p, 1, 20) > 0 && recv(c, tmp, sizeof(tmp), 0) <= 0) {
                break; /* the client closed */
            }
        }
    } else {
        respond(c, 404, "no", 2);
    }
}

static void srv_main(void *arg)
{
    (void)arg;
    while (!srv_stop()) {
        struct pollfd p = {S.fd, POLLIN, 0};

        if (poll(&p, 1, 20) > 0) {
            int c = accept(S.fd, NULL, NULL);

            if (c >= 0) {
                serve(c);
                close(c);
            }
        }
    }
}

static int srv_start(void)
{
    struct sockaddr_in a;
    socklen_t al = sizeof(a);
    int one = 1;

    S.m = ico_mutex_create();
    S.fd = socket(AF_INET, SOCK_STREAM, 0);
    if (S.m == NULL || S.fd < 0) {
        return -1;
    }
    setsockopt(S.fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = 0;
    if (bind(S.fd, (struct sockaddr *)&a, sizeof(a)) != 0 || listen(S.fd, 8) != 0 ||
        getsockname(S.fd, (struct sockaddr *)&a, &al) != 0) {
        return -1;
    }
    S.port = ntohs(a.sin_port);
    S.th = ico_thread_create(srv_main, NULL);
    return S.th != NULL ? 0 : -1;
}

static void srv_end(void)
{
    int i;

    ico_mutex_lock(S.m);
    S.stop = 1;
    ico_mutex_unlock(S.m);
    ico_thread_join(S.th);
    close(S.fd);
    for (i = 0; i < S.seen_n; i++) {
        free(S.seen[i].body);
    }
    ico_mutex_destroy(S.m);
}

static int srv_seen(void)
{
    int n;

    ico_mutex_lock(S.m);
    n = S.seen_n;
    ico_mutex_unlock(S.m);
    return n;
}

static int srv_holds(void)
{
    int h;

    ico_mutex_lock(S.m);
    h = S.holds;
    ico_mutex_unlock(S.m);
    return h;
}

/* a port on 127.0.0.1 nothing listens on */
static unsigned short closed_port(void)
{
    struct sockaddr_in a;
    socklen_t al = sizeof(a);
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    unsigned short port = 0;

    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (fd >= 0 && bind(fd, (struct sockaddr *)&a, sizeof(a)) == 0 &&
        getsockname(fd, (struct sockaddr *)&a, &al) == 0) {
        port = ntohs(a.sin_port);
    }
    if (fd >= 0) {
        close(fd);
    }
    return port;
}

/* --- the client side ----------------------------------------------------------- */

#define MAX_REQ 32

typedef struct Got {
    int calls;
    int error;
    int status;
    size_t len;
    int body_ok; /* the big reply's bytes as sent */
    char text[256];
} Got;

static Got g_got[MAX_REQ];
static IcoNet *g_resubmit_net; /* a callback during shutdown submits once more */
static int g_resubmitted;

static void on_done(void *userdata, const IcoNetReply *r)
{
    Got *g = (Got *)userdata;
    size_t i;

    g->calls++;
    g->error = r->error;
    g->status = r->status;
    g->len = r->body_len;
    snprintf(g->text, sizeof(g->text), "%.*s", (int)(r->body_len < 200 ? r->body_len : 200),
             r->body);
    g->body_ok = r->body[r->body_len] == '\0';
    for (i = 0; i < r->body_len && g->body_ok && r->body_len == BIG_BYTES; i++) {
        if (r->body[i] != (char)('a' + (i * 7u) % 26u)) {
            g->body_ok = 0;
        }
    }
    if (g_resubmit_net != NULL && !g_resubmitted) {
        g_resubmitted = 1;
        if (ico_net_submit(g_resubmit_net, "http://127.0.0.1:1/never", NULL, NULL, "ua", on_done,
                           &g_got[MAX_REQ - 1]) != 0) {
            g_got[MAX_REQ - 1].calls = -100;
        }
    }
}

static double now_ms(void)
{
    return ico_thread_now_ms();
}

static void pump_until(IcoNet *net, int want_calls_total, double limit_ms)
{
    double t0 = now_ms();
    struct timespec ts = {0, 1000000};

    for (;;) {
        int i, total = 0;

        ico_net_pump(net);
        for (i = 0; i < MAX_REQ; i++) {
            total += g_got[i].calls;
        }
        if (total >= want_calls_total || now_ms() - t0 > limit_ms) {
            return;
        }
        nanosleep(&ts, NULL);
    }
}

static void *unavail_open(char *why, size_t n)
{
    snprintf(why, n, "the test's backend without HTTPS");
    return NULL;
}

static void unavail_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *arg,
                            IcoNetResult *out)
{
    (void)ctx;
    (void)job;
    (void)stop;
    (void)arg;
    (void)out;
}

static void unavail_close(void *ctx)
{
    (void)ctx;
}

/* --- a backend in the pattern of the Android and Apple ones (net_android.c,
   net_apple.m): the request runs elsewhere (here it never ends), perform
   waits on it in ICO_NET_STOP_POLL_MS slices and checks the stop between
   them, answering ICO_NET_E_CLOSED at the first one that says so --- */

static int s_slices_entered;

static void *slices_open(char *why, size_t n)
{
    (void)why;
    (void)n;
    return &s_slices_entered;
}

static void slices_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *arg,
                           IcoNetResult *out)
{
    struct timespec ts = {0, ICO_NET_STOP_POLL_MS * 1000000L};

    (void)ctx;
    (void)job;
    __atomic_store_n(&s_slices_entered, 1, __ATOMIC_SEQ_CST);
    for (;;) {
        if (stop(arg)) {
            ico_net_fail(out, ICO_NET_E_CLOSED, "the network layer is shutting down");
            return;
        }
        nanosleep(&ts, NULL); /* the backend's wait for its request, one slice */
    }
}

static void slices_close(void *ctx)
{
    (void)ctx;
}

/* the queue's stop reaches a backend that waits in slices: destroy returns
   within the bound, every request answered "closed" once; returns the
   destroy's time in ms */
static double sliced_shutdown(void)
{
    static const IcoNetBackend slices = {"test-slices", ICO_NET_STOP_POLL_MS, slices_open,
                                         slices_perform, slices_close};
    IcoNet *net = ico_net_create_with(&slices);
    struct timespec ts = {0, 1000000};
    double t0, ms = -1;
    int i;

    memset(g_got, 0, sizeof(g_got));
    __atomic_store_n(&s_slices_entered, 0, __ATOMIC_SEQ_CST);
    CHECK(net != NULL && ico_net_available(net));
    if (net == NULL) {
        return -1;
    }
    CHECK(ico_net_exit_wait_ms(net) == ICO_NET_STOP_POLL_MS);
    for (i = 0; i < 3; i++) {
        CHECK(ico_net_submit(net, "https://retroachievements.org/dorequest.php", "r=ping", NULL,
                             "ua", on_done, &g_got[i]) == 0);
    }
    t0 = now_ms();
    while (!__atomic_load_n(&s_slices_entered, __ATOMIC_SEQ_CST) && now_ms() - t0 < 5000) {
        nanosleep(&ts, NULL);
    }
    CHECK(__atomic_load_n(&s_slices_entered, __ATOMIC_SEQ_CST));
    CHECK(ico_net_pending(net) == 3);
    t0 = now_ms();
    ico_net_destroy(net);
    ms = now_ms() - t0;
    for (i = 0; i < 3; i++) {
        CHECK(g_got[i].calls == 1 && g_got[i].error == ICO_NET_E_CLOSED);
    }
    CHECK(ms < 5000);
#if !SANITIZED
    CHECK(ms <= (double)ICO_NET_STOP_POLL_MS + SHUT_SLACK_MS);
#endif
    memset(g_got, 0, sizeof(g_got));
    return ms;
}

/* the reply ceiling every backend appends through (ico_net_body_append) */
static void body_rule(void)
{
    static char chunk[65536];
    IcoNetResult r;
    size_t total = 0;

    memset(&r, 0, sizeof(r));
    memset(chunk, 'x', sizeof(chunk));
    CHECK(ico_net_body_append(&r, "", 0) == 0 && r.body != NULL && r.len == 0 && r.body[0] == '\0');
    while (total + sizeof(chunk) <= ICO_NET_REPLY_MAX) {
        if (ico_net_body_append(&r, chunk, sizeof(chunk)) != 0) {
            break;
        }
        total += sizeof(chunk);
    }
    CHECK(total == ICO_NET_REPLY_MAX && r.len == ICO_NET_REPLY_MAX && r.error == ICO_NET_OK);
    CHECK(r.body != NULL && r.body[r.len] == '\0');
    CHECK(ico_net_body_append(&r, "", 0) == 0); /* exactly the ceiling is kept */
    CHECK(ico_net_body_append(&r, "y", 1) == -1 && r.error == ICO_NET_E_TOO_LARGE);
    CHECK(r.len == ICO_NET_REPLY_MAX);
    free(r.body);
}

static void url_rule(void)
{
    CHECK(ico_net_url_allowed("https://retroachievements.org/dorequest.php"));
    CHECK(ico_net_url_allowed("HTTPS://RetroAchievements.org/dorequest.php?r=x"));
    CHECK(ico_net_url_allowed("https://media.retroachievements.org/Badge/1.png"));
    CHECK(ico_net_url_allowed("https://retroachievements.org"));
    CHECK(!ico_net_url_allowed("http://retroachievements.org/dorequest.php"));
    CHECK(!ico_net_url_allowed("https://retroachievements.org:8443/dorequest.php"));
    CHECK(!ico_net_url_allowed("https://evilretroachievements.org/"));
    CHECK(!ico_net_url_allowed("https://retroachievements.org.example.com/"));
    CHECK(!ico_net_url_allowed("https://user@retroachievements.org/"));
    CHECK(!ico_net_url_allowed("https://retroachievements.org/a b"));
    CHECK(!ico_net_url_allowed("https://127.0.0.1/"));
    CHECK(!ico_net_url_allowed("http://127.0.0.1:8080/"));
    CHECK(!ico_net_url_allowed("ftp://retroachievements.org/"));
    CHECK(!ico_net_url_allowed(""));
    CHECK(!ico_net_url_allowed(NULL));

    /* what the Android and Apple backends hand their system's classes as
       a URL or a header's value: printable ASCII only */
    CHECK(ico_net_header_ok("ICO-PC/0.12.2 (Android arm64) rcheevos/12.5"));
    CHECK(ico_net_header_ok("application/x-www-form-urlencoded"));
    CHECK(ico_net_header_ok("https://retroachievements.org/dorequest.php?r=x&u=A~b"));
    CHECK(ico_net_header_ok(""));
    CHECK(!ico_net_header_ok(NULL));
    CHECK(!ico_net_header_ok("ICO-PC/1 (x)\r\nX-Evil: 1"));
    CHECK(!ico_net_header_ok("tab\there"));
    CHECK(!ico_net_header_ok("del\x7f"));
    CHECK(!ico_net_header_ok("caf\xc3\xa9"));
}

int main(void)
{
    static const IcoNetBackend unavail = {"test-none", 0, unavail_open, unavail_perform,
                                          unavail_close};
    IcoNet *net;
    char url[128];
    char *post;
    size_t post_len = 100000;
    unsigned short dead;
    int seen0, i, total;
    double t0, shut_ms = 0, best_ms, sliced_ms;
    unsigned int bound_ms = 0;
    int round;
    char ua[128];

    setvbuf(stderr, NULL, _IONBF, 0);
    url_rule();
    body_rule();
    sliced_ms = sliced_shutdown();

    /* without a backend: answered, nothing sent */
    net = ico_net_create_with(&unavail);
    CHECK(net != NULL && !ico_net_available(net));
    CHECK(ico_net_submit(net, "https://retroachievements.org/dorequest.php", "r=login2", NULL, "ua",
                         on_done, &g_got[0]) == 0);
    pump_until(net, 1, 1000);
    CHECK(g_got[0].calls == 1 && g_got[0].error == ICO_NET_E_UNAVAILABLE);
    ico_net_destroy(net);
    memset(g_got, 0, sizeof(g_got));

    net = ico_net_create();
    if (net == NULL) {
        fprintf(stderr, "net_queue_test: out of memory\n");
        return 1;
    }
    if (!ico_net_available(net)) {
        printf("net_queue_test: skipped: no libcurl on this system (backend %s); the rules, "
               "the ceiling and the sliced shutdown (%.0f ms) passed\n",
               ico_net_backend(net), sliced_ms);
        ico_net_destroy(net);
        return g_fail ? 1 : 77;
    }
    CHECK(strcmp(ico_net_backend(net), "libcurl") == 0);
    if (srv_start() != 0) {
        fprintf(stderr, "net_queue_test: no loopback server\n");
        return 1;
    }

    /* 0: a POST, its body, type and User-Agent */
    post = (char *)malloc(post_len + 1);
    if (post == NULL) {
        return 1;
    }
    for (i = 0; i < (int)post_len; i++) {
        post[i] = (char)('A' + i % 26);
    }
    post[post_len] = '\0';
    memcpy(post, "r=login2&u=Tester&", 18);
    snprintf(url, sizeof(url), "http://127.0.0.1:%u/echo", S.port);
    CHECK(ico_net_submit(net, url, post, NULL, "ICO-PC/0.0.0-dev (Linux 6.1) rcheevos/12.5",
                         on_done, &g_got[0]) == 0);
    /* 1: a GET with a line break in its User-Agent */
    CHECK(ico_net_submit(net, url, NULL, NULL, "ICO-PC/1 (x)\r\nX-Evil: 1", on_done, &g_got[1]) ==
          0);
    /* 2: an HTTP status passed through */
    snprintf(url, sizeof(url), "http://127.0.0.1:%u/teapot", S.port);
    CHECK(ico_net_submit(net, url, "r=x", "text/plain", "ua", on_done, &g_got[2]) == 0);
    /* 3: a large reply */
    snprintf(url, sizeof(url), "http://127.0.0.1:%u/big", S.port);
    CHECK(ico_net_submit(net, url, NULL, NULL, "ua", on_done, &g_got[3]) == 0);
    /* 4: one byte over the ceiling */
    snprintf(url, sizeof(url), "http://127.0.0.1:%u/huge", S.port);
    CHECK(ico_net_submit(net, url, NULL, NULL, "ua", on_done, &g_got[4]) == 0);
    /* 5: a refused connection */
    dead = closed_port();
    CHECK(dead != 0);
    snprintf(url, sizeof(url), "http://127.0.0.1:%u/echo", dead);
    CHECK(ico_net_submit(net, url, "r=x", NULL, "ua", on_done, &g_got[5]) == 0);
    /* 6-9: refused by the rule, before any lookup or connection */
    CHECK(ico_net_submit(net, "http://example.invalid/", NULL, NULL, "ua", on_done, &g_got[6]) ==
          0);
    CHECK(ico_net_submit(net, "https://example.invalid/dorequest.php", "r=x", NULL, "ua", on_done,
                         &g_got[7]) == 0);
    CHECK(ico_net_submit(net, "https://retroachievements.org.invalid/", NULL, NULL, "ua", on_done,
                         &g_got[8]) == 0);
    CHECK(ico_net_submit(net, "http://127.0.0.2:80/", NULL, NULL, "ua", on_done, &g_got[9]) == 0);

    pump_until(net, 10, 10000);
    free(post);
    CHECK(ico_net_pending(net) == 0);

    CHECK(g_got[0].error == ICO_NET_OK && g_got[0].status == 200);
    CHECK(strcmp(g_got[0].text, "ok 100000") == 0);
    CHECK(g_got[1].error == ICO_NET_OK && g_got[1].status == 200 &&
          strcmp(g_got[1].text, "ok 0") == 0);
    CHECK(g_got[2].error == ICO_NET_OK && g_got[2].status == 418 &&
          strcmp(g_got[2].text, "teapot") == 0);
    CHECK(g_got[3].error == ICO_NET_OK && g_got[3].len == BIG_BYTES && g_got[3].body_ok);
    CHECK(g_got[4].error == ICO_NET_E_TOO_LARGE && g_got[4].status == 0);
    CHECK(g_got[5].error == ICO_NET_E_TRANSPORT && g_got[5].status == 0);
    for (i = 6; i <= 9; i++) {
        CHECK(g_got[i].error == ICO_NET_E_REFUSED);
    }
    /* what the server got: only the five loopback requests that reached it */
    CHECK(srv_seen() == 5);
    if (srv_seen() >= 5) {
        Seen *a = &S.seen[0];
        Seen *b = &S.seen[1];
        Seen *c = &S.seen[2];

        CHECK(strcmp(a->method, "POST") == 0 && strcmp(a->path, "/echo") == 0);
        CHECK(a->body_len == post_len && memcmp(a->body, "r=login2&u=Tester&", 18) == 0 &&
              a->body[post_len - 1] == (char)('A' + (post_len - 1) % 26));
        CHECK(strcmp(a->ctype, "application/x-www-form-urlencoded") == 0);
        CHECK(strcmp(a->ua, "ICO-PC/0.0.0-dev (Linux 6.1) rcheevos/12.5") == 0);
        CHECK(!a->expect);
        CHECK(strcmp(b->method, "GET") == 0 && b->body_len == 0);
        CHECK(strcmp(b->ua, "ICO-PC/1 (x)  X-Evil: 1") == 0 && !b->x_evil);
        CHECK(strcmp(c->ctype, "text/plain") == 0 && strcmp(c->body, "r=x") == 0);
        snprintf(ua, sizeof(ua), "%s", S.seen[3].path);
        CHECK(strcmp(ua, "/big") == 0 && strcmp(S.seen[4].path, "/huge") == 0);
    }

    CHECK(ico_net_pending(net) == 0);
    ico_net_destroy(net);

    /* shutdown: one request on the wire (the server holds its reply open),
       three queued; destroy returns within the backend's bound and answers
       each once.  Three rounds, the quickest held against the bound (the
       earlier progress-callback form took about a second here: libcurl
       calls that callback about once a second while nothing arrives). */
    best_ms = 1e9;
    for (round = 0; round < SHUT_ROUNDS; round++) {
        int holds0;

        memset(g_got, 0, sizeof(g_got));
        g_resubmitted = 0;
        net = ico_net_create();
        CHECK(net != NULL && ico_net_available(net));
        if (net == NULL) {
            break;
        }
        seen0 = srv_seen();
        holds0 = srv_holds();
        snprintf(url, sizeof(url), "http://127.0.0.1:%u/hold", S.port);
        CHECK(ico_net_submit(net, url, "r=x", NULL, "ua", on_done, &g_got[0]) == 0);
        snprintf(url, sizeof(url), "http://127.0.0.1:%u/echo", S.port);
        for (i = 1; i <= 3; i++) {
            CHECK(ico_net_submit(net, url, "r=x", NULL, "ua", on_done, &g_got[i]) == 0);
        }
        t0 = now_ms();
        while (srv_holds() == holds0 && now_ms() - t0 < 5000) {
            struct timespec ts = {0, 1000000};

            nanosleep(&ts, NULL);
        }
        CHECK(srv_holds() == holds0 + 1);
        CHECK(ico_net_pending(net) == 4);
        bound_ms = ico_net_exit_wait_ms(net);
        CHECK(bound_ms == ICO_NET_STOP_POLL_MS);
        g_resubmit_net = net;
        t0 = now_ms();
        ico_net_destroy(net);
        shut_ms = now_ms() - t0;
        g_resubmit_net = NULL;
        if (shut_ms < best_ms) {
            best_ms = shut_ms;
        }
        for (i = 0; i <= 3; i++) {
            CHECK(g_got[i].calls == 1 && g_got[i].error == ICO_NET_E_CLOSED);
        }
        CHECK(g_resubmitted && g_got[MAX_REQ - 1].calls == 1 &&
              g_got[MAX_REQ - 1].error == ICO_NET_E_CLOSED);
        CHECK(srv_seen() == seen0 + 1); /* the queued three never reached it */
        CHECK(shut_ms < 5000.0);        /* any build, any load */
        total = 0;
        for (i = 0; i < MAX_REQ; i++) {
            CHECK(g_got[i].calls == 0 || g_got[i].calls == 1);
            total += g_got[i].calls;
        }
        CHECK(total == 5);
    }
#if !SANITIZED
    /* the bound plus scheduling slack; not held under sanitizers */
    CHECK(best_ms <= (double)ICO_NET_STOP_POLL_MS + SHUT_SLACK_MS);
#endif
    srv_end();

    if (g_fail) {
        return 1;
    }
    printf("net_queue_test: libcurl over loopback: 10 requests (5 sent, 4 refused by the rule, "
           "1 refused connection), a %u-byte reply whole, one over %u dropped; shutdown "
           "with a reply held open answered 5 in %.0f ms at best of %d (bound %u ms); a sliced "
           "backend's shutdown answered 3 in %.0f ms\n",
           BIG_BYTES, (unsigned)ICO_NET_REPLY_MAX, best_ms, SHUT_ROUNDS, bound_ms, sliced_ms);
    return 0;
}
