/*
 * port/net/net_queue.c
 *
 * The request queue (net.h): copies each request, a worker thread performs
 * them one after another through the platform's backend, ico_net_pump
 * hands the replies back on the caller's thread.  Built twice: ico_net for
 * the program, and ico_net_loopback for port/net/test alone, where
 * ICO_NET_TEST_LOOPBACK also lets plain http to 127.0.0.1 through (the
 * program's library has no such path compiled in).
 */
#include "net_backend.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"

typedef struct NetJob {
    struct NetJob *next;
    char *url;
    char *post;
    size_t post_len;
    char *ctype;
    char *ua;
    IcoNetDoneFn done;
    void *userdata;
    IcoNetResult res;
} NetJob;

struct IcoNet {
    const IcoNetBackend *be;
    void *ctx; /* the backend's; NULL: unavailable */
    IcoThread *th;
    IcoMutex *m;
    IcoCond *c;
    NetJob *todo, *todo_tail;
    NetJob *done, *done_tail;
    int stopping;
    int busy; /* the worker is in the backend's perform */
    int closed;
    int first_sent; /* the worker's: the first request's line was logged */
    unsigned int pending;
};

/* --- the URL rule ---------------------------------------------------------- */

void ico_net_url_host(const char *url, char *out, size_t n)
{
    const char *h = url != NULL ? strstr(url, "://") : NULL;
    size_t i = 0;

    if (n == 0) {
        return;
    }
    if (h != NULL) {
        h += 3;
        while (h[i] != '\0' && h[i] != '/' && h[i] != '?' && h[i] != '#' && i + 1 < n) {
            out[i] = h[i];
            i++;
        }
    }
    out[i] = '\0';
}

static int ends_with_ci(const char *s, size_t len, const char *tail)
{
    size_t t = strlen(tail);
    size_t i;

    if (len < t) {
        return 0;
    }
    for (i = 0; i < t; i++) {
        if (tolower((unsigned char)s[len - t + i]) != tail[i]) {
            return 0;
        }
    }
    return 1;
}

int ico_net_url_allowed(const char *url)
{
    const char *h;
    size_t len = 0;
    size_t i;

    if (url == NULL) {
        return 0;
    }
    for (i = 0; i < 8; i++) {
        if (url[i] == '\0' || tolower((unsigned char)url[i]) != "https://"[i]) {
            return 0;
        }
    }
    h = url + 8;
    /* the host runs to the path, the query or the fragment; a port is not
       allowed, nor user information ('@'), nor anything but a host name's
       characters */
    while (h[len] != '\0' && h[len] != '/' && h[len] != '?' && h[len] != '#') {
        unsigned char c = (unsigned char)h[len];

        if (!(isalnum(c) || c == '-' || c == '.')) {
            return 0;
        }
        len++;
    }
    for (i = 0; url[i] != '\0'; i++) {
        if ((unsigned char)url[i] <= ' ' || url[i] == 0x7f) {
            return 0; /* no spaces or control characters anywhere */
        }
    }
    if (len == sizeof(ICO_NET_HOST) - 1 && ends_with_ci(h, len, ICO_NET_HOST)) {
        return 1;
    }
    return len > sizeof(ICO_NET_HOST) && h[len - sizeof(ICO_NET_HOST)] == '.' &&
           ends_with_ci(h, len, ICO_NET_HOST);
}

int ico_net_header_ok(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    for (; *s != '\0'; s++) {
        if ((unsigned char)*s < 0x20 || (unsigned char)*s > 0x7e) {
            return 0;
        }
    }
    return 1;
}

#ifdef ICO_NET_TEST_LOOPBACK
/* the test seam: plain http to the test's own server on 127.0.0.1 */
static int loopback_allowed(const char *url)
{
    static const char pre[] = "http://127.0.0.1:";
    size_t i;

    if (strncmp(url, pre, sizeof(pre) - 1) != 0) {
        return 0;
    }
    for (i = sizeof(pre) - 1; url[i] >= '0' && url[i] <= '9'; i++) {}
    return i > sizeof(pre) - 1 && (url[i] == '/' || url[i] == '\0');
}
#endif

static int url_ok(const char *url)
{
#ifdef ICO_NET_TEST_LOOPBACK
    if (url != NULL && loopback_allowed(url)) {
        return 1;
    }
#endif
    return ico_net_url_allowed(url);
}

/* --- results ---------------------------------------------------------------- */

int ico_net_body_append(IcoNetResult *out, const void *data, size_t len)
{
    if (len > ICO_NET_REPLY_MAX - out->len) {
        ico_net_fail(out, ICO_NET_E_TOO_LARGE, "the reply passed %u bytes",
                     (unsigned)ICO_NET_REPLY_MAX);
        return -1;
    }
    if (out->len + len + 1 > out->cap) {
        size_t cap = out->cap != 0 ? out->cap : 16384;
        char *b;

        while (cap < out->len + len + 1) {
            cap *= 2;
        }
        if (cap > ICO_NET_REPLY_MAX + 1) {
            cap = ICO_NET_REPLY_MAX + 1;
        }
        b = (char *)realloc(out->body, cap);
        if (b == NULL) {
            ico_net_fail(out, ICO_NET_E_FAILED, "out of memory for the reply");
            return -1;
        }
        out->body = b;
        out->cap = cap;
    }
    if (len != 0) {
        memcpy(out->body + out->len, data, len);
    }
    out->len += len;
    out->body[out->len] = '\0';
    return 0;
}

void ico_net_fail(IcoNetResult *out, int error, const char *fmt, ...)
{
    va_list ap;

    out->error = error;
    out->status = 0;
    va_start(ap, fmt);
    vsnprintf(out->msg, sizeof(out->msg), fmt, ap);
    va_end(ap);
}

/* --- the queue ---------------------------------------------------------------- */

static char *dup_line(const char *s)
{
    size_t n = strlen(s);
    char *d = (char *)malloc(n + 1);
    size_t i;

    if (d == NULL) {
        return NULL;
    }
    /* a header value never carries a line break */
    for (i = 0; i < n; i++) {
        d[i] = (s[i] == '\r' || s[i] == '\n') ? ' ' : s[i];
    }
    d[n] = '\0';
    return d;
}

static char *dup_bytes(const char *s, size_t n)
{
    char *d = (char *)malloc(n + 1);

    if (d != NULL) {
        memcpy(d, s, n);
        d[n] = '\0';
    }
    return d;
}

/* n bytes at p set to 0 through a volatile pointer, so the stores are not
   dropped as dead before the free */
static void wipe(void *p, size_t n)
{
    volatile unsigned char *v = (volatile unsigned char *)p;

    while (p != NULL && n-- > 0) {
        *v++ = 0;
    }
}

static void job_free(NetJob *j)
{
    free(j->url);
    /* the body holds the sign-in's password or the token: not left in the
       heap's free memory */
    wipe(j->post, j->post_len);
    free(j->post);
    free(j->ctype);
    free(j->ua);
    free(j->res.body);
    free(j);
}

/* the mutex is held */
static void push_done(IcoNet *net, NetJob *j)
{
    j->next = NULL;
    if (net->done_tail != NULL) {
        net->done_tail->next = j;
    } else {
        net->done = j;
    }
    net->done_tail = j;
}

static int stop_asked(void *arg)
{
    IcoNet *net = (IcoNet *)arg;
    int s;

    ico_mutex_lock(net->m);
    s = net->stopping;
    ico_mutex_unlock(net->m);
    return s;
}

static void worker(void *arg)
{
    IcoNet *net = (IcoNet *)arg;

    ico_mutex_lock(net->m);
    for (;;) {
        NetJob *j;
        IcoNetJobView v;

        while (!net->stopping && net->todo == NULL) {
            ico_cond_wait(net->c, net->m);
        }
        if (net->stopping) {
            break;
        }
        j = net->todo;
        net->busy = 1;
        net->todo = j->next;
        if (net->todo == NULL) {
            net->todo_tail = NULL;
        }
        ico_mutex_unlock(net->m);

        if (!net->first_sent) {
            char host[128];

            /* one line, so a log shows which backend the requests took */
            net->first_sent = 1;
            ico_net_url_host(j->url, host, sizeof(host));
            fprintf(stderr, "net: the first request (to %s) goes out through %s\n", host,
                    net->be->name);
        }
        v.url = j->url;
        v.post_data = j->post;
        v.post_len = j->post_len;
        v.content_type = j->ctype;
        v.user_agent = j->ua;
        net->be->perform(net->ctx, &v, stop_asked, net, &j->res);
        if (j->res.error != ICO_NET_OK) {
            char host[128];

            ico_net_url_host(j->url, host, sizeof(host));
            if (j->res.error == ICO_NET_E_TOO_LARGE) {
                fprintf(stderr,
                        "net: a reply from %s passed %u bytes (the most kept) and was dropped\n",
                        host, (unsigned)ICO_NET_REPLY_MAX);
            } else if (j->res.error != ICO_NET_E_CLOSED) {
                fprintf(stderr, "net: %s: no answer: %s\n", host, j->res.msg);
            }
            free(j->res.body);
            j->res.body = NULL;
            j->res.len = 0;
            j->res.cap = 0;
        }
        ico_mutex_lock(net->m);
        net->busy = 0;
        push_done(net, j);
    }
    ico_mutex_unlock(net->m);
}

IcoNet *ico_net_create_with(const IcoNetBackend *backend)
{
    IcoNet *net = (IcoNet *)calloc(1, sizeof(*net));
    char why[256];

    if (net == NULL) {
        return NULL;
    }
    net->be = backend;
    net->m = ico_mutex_create();
    net->c = ico_cond_create();
    if (net->m == NULL || net->c == NULL) {
        if (net->m != NULL) {
            ico_mutex_destroy(net->m);
        }
        if (net->c != NULL) {
            ico_cond_destroy(net->c);
        }
        free(net);
        return NULL;
    }
    why[0] = '\0';
    net->ctx = backend->open(why, sizeof(why));
    if (net->ctx != NULL) {
        net->th = ico_thread_create(worker, net);
        if (net->th == NULL) {
            backend->close(net->ctx);
            net->ctx = NULL;
            snprintf(why, sizeof(why), "no thread for the requests");
        }
    }
    if (net->ctx != NULL) {
        fprintf(stderr,
                "net: HTTPS through %s (the system's TLS), to %s only; quitting waits at most %u "
                "ms for a request in flight\n",
                backend->name, ICO_NET_HOST, backend->exit_wait_ms);
    } else {
        fprintf(stderr,
                "net: no HTTPS on this system (%s): RetroAchievements is unavailable, the game "
                "is unaffected\n",
                why[0] != '\0' ? why : backend->name);
    }
    return net;
}

IcoNet *ico_net_create(void)
{
    return ico_net_create_with(ico_net_platform_backend());
}

int ico_net_available(const IcoNet *net)
{
    return net != NULL && net->ctx != NULL;
}

unsigned int ico_net_exit_wait_ms(const IcoNet *net)
{
    return net != NULL && net->ctx != NULL ? net->be->exit_wait_ms : 0;
}

const char *ico_net_backend(const IcoNet *net)
{
    return net != NULL ? net->be->name : "none";
}

int ico_net_submit(IcoNet *net, const char *url, const char *post_data, const char *content_type,
                   const char *user_agent, IcoNetDoneFn done, void *userdata)
{
    NetJob *j;

    if (net == NULL || url == NULL || done == NULL) {
        return -1;
    }
    j = (NetJob *)calloc(1, sizeof(*j));
    if (j == NULL) {
        return -1;
    }
    j->url = dup_bytes(url, strlen(url));
    j->ua = dup_line(user_agent != NULL ? user_agent : "");
    if (post_data != NULL) {
        j->post_len = strlen(post_data);
        j->post = dup_bytes(post_data, j->post_len);
        j->ctype =
            dup_line(content_type != NULL ? content_type : "application/x-www-form-urlencoded");
    }
    if (j->url == NULL || j->ua == NULL ||
        (post_data != NULL && (j->post == NULL || j->ctype == NULL))) {
        job_free(j);
        return -1;
    }
    j->done = done;
    j->userdata = userdata;

    ico_mutex_lock(net->m);
    net->pending++;
    if (!url_ok(url)) {
        char host[128];

        ico_net_url_host(url, host, sizeof(host));
        ico_net_fail(&j->res, ICO_NET_E_REFUSED, "refused: only https to %s is sent", ICO_NET_HOST);
        fprintf(stderr, "net: refused a request to %s (only https to %s is sent; not sent)\n",
                host[0] != '\0' ? host : "(no host)", ICO_NET_HOST);
        push_done(net, j);
    } else if (net->closed) {
        ico_net_fail(&j->res, ICO_NET_E_CLOSED, "the network layer is shutting down");
        push_done(net, j);
    } else if (net->ctx == NULL) {
        ico_net_fail(&j->res, ICO_NET_E_UNAVAILABLE, "no HTTPS on this system");
        push_done(net, j);
    } else {
        j->next = NULL;
        if (net->todo_tail != NULL) {
            net->todo_tail->next = j;
        } else {
            net->todo = j;
        }
        net->todo_tail = j;
        ico_cond_broadcast(net->c);
    }
    ico_mutex_unlock(net->m);
    return 0;
}

int ico_net_pump(IcoNet *net)
{
    NetJob *list;
    int n = 0;

    if (net == NULL) {
        return 0;
    }
    ico_mutex_lock(net->m);
    list = net->done;
    net->done = NULL;
    net->done_tail = NULL;
    ico_mutex_unlock(net->m);

    while (list != NULL) {
        NetJob *j = list;
        IcoNetReply r;

        list = j->next;
        r.error = j->res.error;
        r.status = j->res.error == ICO_NET_OK ? j->res.status : 0;
        if (j->res.error == ICO_NET_OK) {
            r.body = j->res.body != NULL ? j->res.body : "";
            r.body_len = j->res.body != NULL ? j->res.len : 0;
        } else {
            r.body = j->res.msg;
            r.body_len = strlen(j->res.msg);
        }
        j->done(j->userdata, &r);
        job_free(j);
        ico_mutex_lock(net->m);
        net->pending--;
        ico_mutex_unlock(net->m);
        n++;
    }
    return n;
}

unsigned int ico_net_pending(const IcoNet *net)
{
    unsigned int n;

    if (net == NULL) {
        return 0;
    }
    ico_mutex_lock(net->m);
    n = net->pending;
    ico_mutex_unlock(net->m);
    return n;
}

void ico_net_destroy(IcoNet *net)
{
    int busy;
    double t0;

    if (net == NULL) {
        return;
    }
    ico_mutex_lock(net->m);
    net->stopping = 1;
    net->closed = 1;
    busy = net->busy;
    ico_cond_broadcast(net->c);
    ico_mutex_unlock(net->m);
    t0 = ico_thread_now_ms();
    if (net->th != NULL) {
        ico_thread_join(net->th);
        net->th = NULL;
    }
    if (busy) {
        fprintf(stderr,
                "net: a request in flight was abandoned at shutdown: stopped in %.0f ms (at most "
                "%u)\n",
                ico_thread_now_ms() - t0, net->be->exit_wait_ms);
    }
    if (net->ctx != NULL) {
        net->be->close(net->ctx);
        net->ctx = NULL;
    }
    /* what never ran is answered "closed"; a callback that submits again
       gets "closed" too, at the next round */
    for (;;) {
        ico_mutex_lock(net->m);
        while (net->todo != NULL) {
            NetJob *j = net->todo;

            net->todo = j->next;
            ico_net_fail(&j->res, ICO_NET_E_CLOSED, "the network layer is shutting down");
            push_done(net, j);
        }
        net->todo_tail = NULL;
        ico_mutex_unlock(net->m);
        if (ico_net_pump(net) == 0) {
            break;
        }
    }
    ico_cond_destroy(net->c);
    ico_mutex_destroy(net->m);
    free(net);
}
