/*
 * port/ra/test/ra_net_test.c
 *
 * rc_client's server calls through the network layer's queue
 * (port/ra/ra_net.c, port/net/net_queue.c), with a fake backend in this
 * process that never touches the network: it answers sign-in by the POST
 * body and records what it was given.
 *
 * Asserts: the request reaches the backend with RetroAchievements' URL, the
 * form body, its content type and the client's User-Agent; the answer
 * reaches rc_client only from ico_net_pump (never inside the send); the
 * status mapping (HTTP status as is, no answer -> retryable, refused /
 * unavailable / too large / closed / failed -> not retried); a request the
 * backend could not deliver (no answer) fails the sign-in; shutdown in the
 * documented order (ico_net_destroy, then ico_ra_destroy) answers the open
 * sign-in exactly once; the operating system text ("Linux <major>.<minor>"
 * on Linux, no host name) and the User-Agent built from it; the Android and
 * Apple system parts (ico_os_version_text: "Android 13", "Android 8.1" of
 * "8.1.0", "macOS 15.2", "iOS 18.1"; a code name, an empty or non-ASCII
 * text refused) and the User-Agents they make, printable ASCII.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#if defined(__linux__) && !defined(__ANDROID__)
#include <sys/utsname.h>
#endif

#include "net.h"
#include "net_backend.h"
#include "ra_net.h"

static int g_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "ra_net_test: %s:%d: %s\n", __FILE__, __LINE__, #c);                   \
            g_fail = 1;                                                                            \
        }                                                                                          \
    } while (0)

static int fake_peek(unsigned int addr, unsigned int size, unsigned int *out)
{
    (void)addr;
    (void)size;
    (void)out;
    return -1;
}

/* --- the fake backend: runs on the queue's worker ------------------------- */

static const char k_login[] = "{\"Success\":true,\"User\":\"Tester\",\"Token\":\"TestToken\","
                              "\"Score\":0,\"SoftcoreScore\":0,\"Messages\":0}";

static struct {
    int performed;
    int mode; /* 0 answer, 1 no answer (transport), 2 hold until the stop */
    char url[128];
    char post[256];
    char ctype[128];
    char ua[256];
} B;

static void *fake_open(char *why, size_t n)
{
    static int ctx;

    (void)why;
    (void)n;
    return &ctx;
}

static void fake_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *arg,
                         IcoNetResult *out)
{
    (void)ctx;
    B.performed++;
    snprintf(B.url, sizeof(B.url), "%s", job->url);
    snprintf(B.post, sizeof(B.post), "%s", job->post_data != NULL ? job->post_data : "");
    snprintf(B.ctype, sizeof(B.ctype), "%s", job->content_type != NULL ? job->content_type : "");
    snprintf(B.ua, sizeof(B.ua), "%s", job->user_agent);
    if (B.mode == 1) {
        ico_net_fail(out, ICO_NET_E_TRANSPORT, "the test's backend: no answer");
        return;
    }
    if (B.mode == 2) {
        struct timespec ts = {0, 1000000};

        while (!stop(arg)) {
            nanosleep(&ts, NULL);
        }
        ico_net_fail(out, ICO_NET_E_CLOSED, "the test's backend: stopped");
        return;
    }
    if (job->post_data != NULL && strncmp(job->post_data, "r=login2&", 9) == 0) {
        if (ico_net_body_append(out, k_login, sizeof(k_login) - 1) == 0) {
            out->error = ICO_NET_OK;
            out->status = 200;
        }
        return;
    }
    ico_net_fail(out, ICO_NET_E_FAILED, "the test's backend: unexpected request");
}

static void fake_close(void *ctx)
{
    (void)ctx;
}

static const IcoNetBackend k_fake = {"test-fake", ICO_NET_STOP_POLL_MS, fake_open, fake_perform,
                                     fake_close};

/* --- the client ---------------------------------------------------------------- */

static int g_done_calls;
static int g_done_ok;

static void on_login(void *user, int ok, const char *error)
{
    (void)user;
    (void)error;
    g_done_calls++;
    g_done_ok = ok;
}

static void pump_until_done(IcoNet *net, IcoRa *ra, int want)
{
    struct timespec ts = {0, 1000000};
    int i;

    /* at most about 5 s */
    for (i = 0; i < 5000 && g_done_calls < want; i++) {
        ico_net_pump(net);
        ico_ra_idle(ra);
        if (g_done_calls < want) {
            nanosleep(&ts, NULL);
        }
    }
}

static void mapping(void)
{
    IcoNetReply r;

    memset(&r, 0, sizeof(r));
    r.error = ICO_NET_OK;
    r.status = 200;
    CHECK(ico_ra_net_status(&r) == 200);
    r.status = 503;
    CHECK(ico_ra_net_status(&r) == 503);
    r.status = 0;
    r.error = ICO_NET_E_TRANSPORT;
    CHECK(ico_ra_net_status(&r) == ICO_RA_REPLY_RETRY);
    r.error = ICO_NET_E_REFUSED;
    CHECK(ico_ra_net_status(&r) == ICO_RA_REPLY_FAILED);
    r.error = ICO_NET_E_UNAVAILABLE;
    CHECK(ico_ra_net_status(&r) == ICO_RA_REPLY_FAILED);
    r.error = ICO_NET_E_TOO_LARGE;
    CHECK(ico_ra_net_status(&r) == ICO_RA_REPLY_FAILED);
    r.error = ICO_NET_E_CLOSED;
    CHECK(ico_ra_net_status(&r) == ICO_RA_REPLY_FAILED);
    r.error = ICO_NET_E_FAILED;
    CHECK(ico_ra_net_status(&r) == ICO_RA_REPLY_FAILED);
}

static void os_text(char *os, size_t n)
{
    size_t len = ico_os_text(os, n, "Linux x64");

    CHECK(len == strlen(os) && len > 0);
#if defined(__linux__) && !defined(__ANDROID__)
    {
        struct utsname u;
        unsigned int a = 0, b = 0;
        char tail[8];

        CHECK(sscanf(os, "Linux %u.%u%7s", &a, &b, tail) == 2);
        CHECK(uname(&u) == 0 && strstr(os, u.nodename) == NULL);
    }
#endif
    CHECK(ico_os_text(os, 4, "x") < 4 && strlen(os) < 4);
    ico_os_text(os, n, "Linux x64");
}

/* the Android and Apple system parts (os_text.c ico_os_version_text, fed by
   ro.build.version.release and NSProcessInfo on the device) and the
   User-Agent they make: name and major[.minor], no architecture, no model,
   printable ASCII */
static void os_version_text(void)
{
    static const struct {
        const char *name, *release, *want;
    } k[] = {
        {"Android", "13", "Android 13"},
        {"Android", "8.1.0", "Android 8.1"},
        {"Android", "16", "Android 16"},
        {"Android", "14 beta", "Android 14"},
        {"macOS", "15.2", "macOS 15.2"},
        {"macOS", "26.0", "macOS 26.0"},
        {"iOS", "18.1.1", "iOS 18.1"},
        {"Android", "UpsideDownCake", ""},
        {"Android", "", ""},
        {"Android", NULL, ""},
        {"An\xc3\xa9", "13", ""},
        {"Android\r\nX-Evil:", "13", ""},
    };

    char out[64], ua[ICO_RA_USER_AGENT_MAX];
    size_t i;

    for (i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        size_t len = ico_os_version_text(out, sizeof(out), k[i].name, k[i].release);

        CHECK(strcmp(out, k[i].want) == 0 && len == strlen(out));
        CHECK(ico_net_header_ok(out));
    }
    CHECK(ico_os_version_text(out, 6, "Android", "13") == 0 && out[0] == '\0');
    ico_os_version_text(out, sizeof(out), "Android", "13");
    ico_ra_user_agent_format(ua, sizeof(ua), "v0.12.2", out, "rcheevos/12.5");
    CHECK(strcmp(ua, "ICO-PC/0.12.2 (Android 13) rcheevos/12.5") == 0 && ico_net_header_ok(ua));
    ico_os_version_text(out, sizeof(out), "macOS", "15.2");
    ico_ra_user_agent_format(ua, sizeof(ua), "v0.12.2", out, "rcheevos/12.5");
    CHECK(strcmp(ua, "ICO-PC/0.12.2 (macOS 15.2) rcheevos/12.5") == 0);
    ico_os_version_text(out, sizeof(out), "iOS", "18.1");
    ico_ra_user_agent_format(ua, sizeof(ua), "v0.12.2", out, "rcheevos/12.5");
    CHECK(strcmp(ua, "ICO-PC/0.12.2 (iOS 18.1) rcheevos/12.5") == 0);
}

int main(void)
{
    IcoRaHost host;
    IcoNet *net;
    IcoRa *ra;
    char os[64];
    char want_ua[ICO_RA_USER_AGENT_MAX];

    setvbuf(stderr, NULL, _IONBF, 0);
    mapping();
    os_text(os, sizeof(os));
    os_version_text();

    net = ico_net_create_with(&k_fake);
    CHECK(net != NULL && ico_net_available(net) && strcmp(ico_net_backend(net), "test-fake") == 0);
    if (net == NULL || strcmp(ico_net_backend(net), "test-fake") != 0) {
        return 1; /* never a real backend here */
    }
    memset(&host, 0, sizeof(host));
    host.peek = fake_peek;
    host.send = ico_ra_net_send;
    host.send_user = net;
    host.version = "v0.12.2";
    host.os = os;
    ra = ico_ra_create(&host);
    CHECK(ra != NULL);
    if (ra == NULL) {
        return 1;
    }
    snprintf(want_ua, sizeof(want_ua), "ICO-PC/0.12.2 (%s) ", os);
    CHECK(strncmp(ico_ra_user_agent(ra), want_ua, strlen(want_ua)) == 0);

    /* 1. sign-in through the queue: answered from the pump only */
    CHECK(ico_ra_login_password(ra, "Tester", "pw", on_login, NULL) == 0);
    CHECK(g_done_calls == 0);
    pump_until_done(net, ra, 1);
    CHECK(g_done_calls == 1 && g_done_ok == 1);
    CHECK(B.performed == 1);
    CHECK(strcmp(B.url, "https://retroachievements.org/dorequest.php") == 0);
    CHECK(strncmp(B.post, "r=login2&u=Tester&p=pw", 22) == 0);
    CHECK(strcmp(B.ctype, "application/x-www-form-urlencoded") == 0);
    CHECK(strcmp(B.ua, ico_ra_user_agent(ra)) == 0);
    CHECK(ico_ra_user_name(ra) != NULL && strcmp(ico_ra_user_name(ra), "Tester") == 0);
    CHECK(ico_net_pending(net) == 0);

    /* 2. no answer: the sign-in fails (retryable status, rc_client's call) */
    B.mode = 1;
    CHECK(ico_ra_login_token(ra, "Tester", "TestToken", on_login, NULL) == 0);
    pump_until_done(net, ra, 2);
    CHECK(g_done_calls == 2 && g_done_ok == 0);
    CHECK(ico_net_pending(net) == 0);
    B.mode = 0;

    /* 3. shutdown in order with a sign-in open (the backend holds it until
       the stop, or it never started): answered once, then the client goes */
    B.mode = 2;
    CHECK(ico_ra_login_token(ra, "Tester", "TestToken", on_login, NULL) == 0);
    ico_net_destroy(net);
    CHECK(g_done_calls == 3 && g_done_ok == 0);
    ico_ra_destroy(ra);
    CHECK(g_done_calls == 3);

    if (g_fail) {
        return 1;
    }
    printf("ra_net_test: sign-in through the queue (%d requests at the backend), the no-answer "
           "and shutdown answers once each; User-Agent %s\n",
           B.performed, want_ua);
    return 0;
}
