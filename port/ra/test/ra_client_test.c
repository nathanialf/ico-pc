/*
 * port/ra/test/ra_client_test.c
 *
 * The casual-only RetroAchievements client (ra_client.h) against a fake
 * server behind its send seam: no network, no game, no files but the
 * wrapper's own header (argv[1]).  The fake answers sign-in, the game's set
 * (two achievements on a served story-flag byte and the served play-time
 * word, one on an address the port does not serve), the session, the
 * unlocks and the ping, in rcheevos's JSON.  The fake memory serves two of
 * the European disc's peek rows as ico_gs_peek does (port/game/gamestate.c).
 *
 * Checks: every unlock is requested once; every request's h field is 0 and
 * at least the session and both unlocks carried one; the User-Agent's form
 * on every request; the unserved address is listed once however often it is
 * read; the hardcore check refuses h=1 in a body or a URL; the header offers
 * no way to hardcore; ico_ra_destroy ends what rc_client still had scheduled
 * (a set's load answered with no frame after it, an unlock waiting for its
 * next try) with no request and no memory read.
 */
#include "ra_client.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int s_fail;
#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                           \
            s_fail++;                                                                              \
        }                                                                                          \
    } while (0)

/* --- the fake memory: two European peek rows ----------------------------- */

#define GFLAGS_ADDR 0x002A50C0u /* gflags, 50 bytes */
#define GFLAGS_BYTES 50u
#define PREVIEW_ADDR 0x0029B9D0u /* IosMcPreviewInfo, 6 words */
#define PREVIEW_BYTES 24u
#define STORY_BYTE 0x002A50C5u
#define PLAY_TIME 0x0029B9D8u /* IosMcPreviewInfo[2], the play time in frames */
#define UNSERVED 0x0028FE74u  /* inside no row */

static unsigned char s_gflags[GFLAGS_BYTES];
static unsigned char s_preview[PREVIEW_BYTES];
static unsigned int s_peeks;

static int fake_peek(unsigned int addr, unsigned int size, unsigned int *out)
{
    const unsigned char *base = NULL;
    unsigned int b;

    s_peeks++;
    if (out == NULL || (size != 1 && size != 2 && size != 4)) {
        return -1;
    }
    if (addr >= GFLAGS_ADDR && addr - GFLAGS_ADDR + size <= GFLAGS_BYTES) {
        base = s_gflags + (addr - GFLAGS_ADDR);
    } else if (addr >= PREVIEW_ADDR && addr - PREVIEW_ADDR + size <= PREVIEW_BYTES) {
        base = s_preview + (addr - PREVIEW_ADDR);
    } else {
        return -1;
    }
    *out = 0;
    for (b = 0; b < size; b++) {
        *out |= (unsigned int)base[b] << (8 * b);
    }
    return 0;
}

/* --- the fake server ---------------------------------------------------------- */

static const char k_login[] = "{\"Success\":true,\"User\":\"Tester\",\"Token\":\"TestToken\","
                              "\"Score\":0,\"SoftcoreScore\":0,\"Messages\":0}";
static const char k_set[] =
    "{\"Success\":true,\"GameId\":1319,\"Title\":\"ICO\",\"ConsoleId\":21,"
    "\"ImageIconUrl\":\"http://server/Images/0.png\",\"RichPresenceGameId\":1319,"
    "\"RichPresencePatch\":\"\",\"Sets\":[{\"AchievementSetId\":1,\"GameId\":1319,"
    "\"Title\":null,\"Type\":\"core\",\"ImageIconUrl\":\"http://server/Images/0.png\","
    "\"Achievements\":["
    "{\"ID\":101,\"Title\":\"Story flag\",\"Description\":\"d\",\"Flags\":3,\"Points\":5,"
    "\"MemAddr\":\"0xH2a50c5=1\",\"Author\":\"t\",\"BadgeName\":\"00001\","
    "\"Created\":1367266583,\"Modified\":1376929305},"
    "{\"ID\":102,\"Title\":\"Unserved\",\"Description\":\"d\",\"Flags\":3,\"Points\":5,"
    "\"MemAddr\":\"0xH28fe74=1\",\"Author\":\"t\",\"BadgeName\":\"00002\","
    "\"Created\":1367266583,\"Modified\":1376929305},"
    "{\"ID\":103,\"Title\":\"Play time\",\"Description\":\"d\",\"Flags\":3,\"Points\":5,"
    "\"MemAddr\":\"0xX29b9d8>=12345\",\"Author\":\"t\",\"BadgeName\":\"00003\","
    "\"Created\":1367266583,\"Modified\":1376929305}"
    "],\"Leaderboards\":[{\"ID\":7,\"Title\":\"Run\",\"Description\":\"d\","
    "\"Mem\":\"STA:0xH2a50c6=1::CAN:0=1::SUB:0xH2a50c6=2::VAL:0xX29b9d8\","
    "\"Format\":\"FRAMES\"}]}]}";
static const char k_session[] = "{\"Success\":true,\"Unlocks\":[],\"HardcoreUnlocks\":[]}";
/* the unlock's answer names the achievement (fake_send fills %ld) */
static const char k_award[] = "{\"Success\":true,\"Score\":5,\"SoftcoreScore\":5,"
                              "\"AchievementID\":%ld,\"AchievementsRemaining\":1}";
static const char k_ok[] = "{\"Success\":true}";

static int s_requests;
static int s_login, s_sets, s_session, s_awards[4], s_pings, s_lboard, s_other;
static int s_h_fields, s_h_nonzero, s_ua_bad;
static char s_expect_ua[ICO_RA_USER_AGENT_MAX];
static char s_last_sets[512];
static char s_award_body[160];
static int s_award_no_answer; /* the unlocks get no answer (check_end) */

/* the value of field key in an '&'-separated body ("" absent) */
static void field(const char *body, const char *key, char *out, size_t n)
{
    size_t kl = strlen(key);
    const char *p = body;

    out[0] = '\0';
    while (p != NULL && *p != '\0') {
        const char *amp = strchr(p, '&');
        size_t len = amp != NULL ? (size_t)(amp - p) : strlen(p);

        if (len > kl && strncmp(p, key, kl) == 0 && p[kl] == '=') {
            size_t v = len - kl - 1;

            if (v >= n) {
                v = n - 1;
            }
            memcpy(out, p + kl + 1, v);
            out[v] = '\0';
            return;
        }
        p = amp != NULL ? amp + 1 : NULL;
    }
}

static int count_h(const char *body)
{
    const char *p = body;
    int n = 0;

    while (p != NULL && *p != '\0') {
        if (p[0] == 'h' && p[1] == '=') {
            n++;
            s_h_fields++;
            if (!(p[2] == '0' && (p[3] == '&' || p[3] == '\0'))) {
                s_h_nonzero++;
            }
        }
        p = strchr(p, '&');
        if (p != NULL) {
            p++;
        }
    }
    return n;
}

static void fake_send(void *user, const IcoRaRequest *req, IcoRaReply *reply)
{
    char r[32], a[16];
    const char *body = k_ok;

    (void)user;
    s_requests++;
    if (req->user_agent == NULL || strcmp(req->user_agent, s_expect_ua) != 0) {
        s_ua_bad++;
    }
    if (req->post_data == NULL) {
        s_other++;
        ico_ra_reply(reply, 404, "", 0);
        return;
    }
    count_h(req->post_data);
    field(req->post_data, "r", r, sizeof(r));
    if (strcmp(r, "login2") == 0) {
        s_login++;
        body = k_login;
    } else if (strcmp(r, "achievementsets") == 0) {
        s_sets++;
        snprintf(s_last_sets, sizeof(s_last_sets), "%s", req->post_data);
        body = k_set;
    } else if (strcmp(r, "startsession") == 0) {
        s_session++;
        body = k_session;
    } else if (strcmp(r, "awardachievement") == 0) {
        long id;

        field(req->post_data, "a", a, sizeof(a));
        id = strtol(a, NULL, 10);
        if (id >= 101 && id <= 103) {
            s_awards[id - 100]++;
        }
        if (s_award_no_answer) {
            static const char none[] = "the test's server: no answer";

            ico_ra_reply(reply, ICO_RA_REPLY_RETRY, none, sizeof(none) - 1);
            return;
        }
        snprintf(s_award_body, sizeof(s_award_body), k_award, id);
        body = s_award_body;
    } else if (strcmp(r, "ping") == 0) {
        s_pings++;
    } else if (strcmp(r, "submitlbentry") == 0) {
        s_lboard++;
    } else {
        s_other++;
    }
    ico_ra_reply(reply, 200, body, strlen(body));
}

/* --- the callbacks ------------------------------------------------------------- */

static int s_done_calls, s_done_ok;

static void done(void *user, int ok, const char *error)
{
    (void)user;
    s_done_calls++;
    s_done_ok += ok;
    if (!ok) {
        fprintf(stderr, "done: %s\n", error != NULL ? error : "?");
    }
}

static int s_unlock_events[4];
static int s_error_events[4], s_waiting_events;

static void on_event(void *user, const IcoRaEvent *ev)
{
    (void)user;
    if (ev->kind == ICO_RA_EV_UNLOCK && ev->id >= 101 && ev->id <= 103) {
        s_unlock_events[ev->id - 100]++;
    }
    if (ev->kind == ICO_RA_EV_SERVER_ERROR && ev->id >= 101 && ev->id <= 103) {
        s_error_events[ev->id - 100]++;
    }
    if (ev->kind == ICO_RA_EV_DISCONNECTED) {
        s_waiting_events++;
    }
}

/* --- the checks ------------------------------------------------------------------ */

static void check_user_agent_format(void)
{
    char ua[ICO_RA_USER_AGENT_MAX];
    size_t n;

    n = ico_ra_user_agent_format(ua, sizeof(ua), "v0.12.2", "Linux x64", "rcheevos/12.5");
    CHECK(strcmp(ua, "ICO-PC/0.12.2 (Linux x64) rcheevos/12.5") == 0);
    CHECK(n == strlen(ua));
    ico_ra_user_agent_format(ua, sizeof(ua), "", "Windows x64", "rcheevos/12.5");
    CHECK(strcmp(ua, "ICO-PC/0.0.0-dev (Windows x64) rcheevos/12.5") == 0);
    ico_ra_user_agent_format(ua, sizeof(ua), NULL, NULL, NULL);
    CHECK(strcmp(ua, "ICO-PC/0.0.0-dev") == 0);
    ico_ra_user_agent_format(ua, sizeof(ua), "v0.12.2-rc1 (x)", "Android (arm64)", "c");
    CHECK(strcmp(ua, "ICO-PC/0.12.2-rc1--x- (Android -arm64-) c") == 0);
    /* a short buffer: cut and ended, the full length returned */
    n = ico_ra_user_agent_format(ua, 8, "1.2.3", "Linux x64", NULL);
    CHECK(strcmp(ua, "ICO-PC/") == 0);
    CHECK(n == strlen("ICO-PC/1.2.3 (Linux x64)"));
}

static void check_hardcore_guard(void)
{
    CHECK(ico_ra_request_is_hardcore(NULL, "r=awardachievement&u=a&t=b&a=1&h=1&m=x") == 1);
    CHECK(ico_ra_request_is_hardcore(NULL, "r=awardachievement&u=a&t=b&a=1&h=0&m=x") == 0);
    CHECK(ico_ra_request_is_hardcore(NULL, "h=1") == 1);
    CHECK(ico_ra_request_is_hardcore(NULL, "h=01") == 1);
    CHECK(ico_ra_request_is_hardcore(NULL, "a=1&h=") == 1);
    CHECK(ico_ra_request_is_hardcore(NULL, "a=1&h") == 1);
    CHECK(ico_ra_request_is_hardcore(NULL, "hh=1&xh=1&m=h%3D1") == 0);
    CHECK(ico_ra_request_is_hardcore("https://x/dorequest.php?r=ping&h=1", NULL) == 1);
    CHECK(ico_ra_request_is_hardcore("https://x/dorequest.php?r=ping&h=0#h=1", NULL) == 0);
    CHECK(ico_ra_request_is_hardcore("https://x/dorequest.php", "r=login2&u=a&p=b") == 0);
}

/* the wrapper's header names no rc_client type and no hardcore switch */
static void check_no_hardcore_api(const char *header)
{
    static const char *const banned[] = {"rc_client_t", "rc_client.h", "set_hardcore",
                                         "hardcore_enabled", "ico_ra_rc_client"};
    FILE *f = fopen(header, "rb");
    char *text;
    long len;
    size_t i;

    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    fseek(f, 0, SEEK_END);
    len = ftell(f);
    fseek(f, 0, SEEK_SET);
    text = (char *)calloc(1, (size_t)len + 1);
    CHECK(text != NULL && fread(text, 1, (size_t)len, f) == (size_t)len);
    fclose(f);
    CHECK(text != NULL && strstr(text, "ico_ra_create") != NULL); /* the right file */
    for (i = 0; text != NULL && i < sizeof(banned) / sizeof(banned[0]); i++) {
        if (strstr(text, banned[i]) != NULL) {
            fprintf(stderr, "FAIL: ra_client.h names %s\n", banned[i]);
            s_fail++;
        }
    }
    free(text);
}

static void frames(IcoRa *ra, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        ico_ra_frame(ra);
    }
}

static void check_session(void)
{
    IcoRaHost host;
    IcoRa *ra;
    unsigned int reads_before;
    size_t progress;

    memset(&host, 0, sizeof(host));
    CHECK(ico_ra_create(&host) == NULL); /* no peek, no send */
    host.peek = fake_peek;
    host.send = fake_send;
    host.event = on_event;
    host.version = "v0.12.2";
    host.os = "Linux x64";
    ra = ico_ra_create(&host);
    CHECK(ra != NULL);
    if (ra == NULL) {
        return;
    }
    snprintf(s_expect_ua, sizeof(s_expect_ua), "%s", ico_ra_user_agent(ra));
    CHECK(strncmp(s_expect_ua, "ICO-PC/0.12.2 (Linux x64) rcheevos/",
                  strlen("ICO-PC/0.12.2 (Linux x64) rcheevos/")) == 0);
    printf("ra_client_test: User-Agent %s\n", s_expect_ua);

    /* sign-in with a password, then the token is what to keep */
    CHECK(ico_ra_login_password(ra, "Tester", "secret", done, NULL) == 0);
    CHECK(s_login == 1 && s_done_calls == 1 && s_done_ok == 1);
    CHECK(ico_ra_user_name(ra) != NULL && strcmp(ico_ra_user_name(ra), "Tester") == 0);
    CHECK(ico_ra_user_token(ra) != NULL && strcmp(ico_ra_user_token(ra), "TestToken") == 0);

    /* the set: no memory is read until a frame or idle */
    s_peeks = 0;
    CHECK(ico_ra_load_game(ra, "0123456789abcdef0123456789abcdef", done, NULL) == 0);
    CHECK(s_sets == 1 && s_session == 1);
    CHECK(strstr(s_last_sets, "m=0123456789abcdef0123456789abcdef") != NULL);
    CHECK(s_peeks == 0);
    CHECK(s_done_calls == 1); /* waits for the game's thread */
    ico_ra_idle(ra);
    CHECK(s_done_calls == 2 && s_done_ok == 2);
    CHECK(s_peeks > 0);

    /* the unserved address: listed once, at the load's check */
    CHECK(ico_ra_unserved_count(ra) == 1);
    CHECK(ico_ra_unserved_address(ra, 0) == UNSERVED);
    CHECK(ico_ra_unserved_address(ra, 1) == 0);
    reads_before = ico_ra_unserved_reads(ra);
    CHECK(reads_before >= 1);

    /* the flag and the play time start false, then come true */
    frames(ra, 5);
    CHECK(s_awards[1] == 0 && s_awards[3] == 0);
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
    frames(ra, 2);
    CHECK(s_awards[1] == 1 && s_unlock_events[1] == 1);
    s_preview[PLAY_TIME - PREVIEW_ADDR + 0] = 0x39; /* 12345 = 0x3039 */
    s_preview[PLAY_TIME - PREVIEW_ADDR + 1] = 0x30;
    frames(ra, 2);
    CHECK(s_awards[3] == 1 && s_unlock_events[3] == 1);
    /* still true: no second request; the unserved one never asks */
    frames(ra, 30);
    CHECK(s_awards[1] == 1 && s_awards[3] == 1);
    CHECK(s_awards[2] == 0 && s_unlock_events[2] == 0);
    CHECK(ico_ra_unserved_count(ra) == 1);

    /* the leaderboard is neither run nor sent in casual mode */
    s_gflags[0x2A50C6u - GFLAGS_ADDR] = 1;
    frames(ra, 3);
    s_gflags[0x2A50C6u - GFLAGS_ADDR] = 2;
    frames(ra, 3);
    CHECK(s_lboard == 0);

    /* every request: h is 0, and the session and both unlocks carried one */
    CHECK(s_h_nonzero == 0);
    CHECK(s_h_fields >= 3);
    CHECK(s_ua_bad == 0);
    CHECK(s_other == 0); /* no request the fake does not know */
    CHECK(ico_ra_refused(ra) == 0);

    progress = ico_ra_progress_size(ra);
    CHECK(progress > 0);
    printf("ra_client_test: %d requests (login %d, set %d, session %d, unlocks %d, pings %d), "
           "%d h fields all 0; unserved 0x%08X (%u reads); progress %u bytes for 3 achievements, "
           "1 leaderboard\n",
           s_requests, s_login, s_sets, s_session, s_awards[1] + s_awards[2] + s_awards[3], s_pings,
           s_h_fields, ico_ra_unserved_address(ra, 0), ico_ra_unserved_reads(ra),
           (unsigned)progress);

    ico_ra_unload_game(ra);
    CHECK(ico_ra_progress_size(ra) == 0);
    ico_ra_destroy(ra);

    /* a later start signs in with the token kept */
    ra = ico_ra_create(&host);
    CHECK(ra != NULL);
    if (ra != NULL) {
        CHECK(ico_ra_login_token(ra, "Tester", "TestToken", done, NULL) == 0);
        CHECK(s_login == 2 && s_done_calls == 3 && s_done_ok == 3);
        CHECK(ico_ra_user_token(ra) != NULL && strcmp(ico_ra_user_token(ra), "TestToken") == 0);
        ico_ra_destroy(ra);
    }
}

/* The end with work rc_client had scheduled for a later frame or idle,
   which rc_client_destroy does not free (a sanitizer build's leak check at
   exit names it): ico_ra_destroy ends it, sends nothing, reads nothing. */
static void check_end(void)
{
    IcoRaHost host;
    IcoRa *ra;
    int calls, ok, requests;

    memset(&host, 0, sizeof(host));
    host.peek = fake_peek;
    host.send = fake_send;
    host.event = on_event;
    host.version = "v0.12.2";
    host.os = "Linux x64";
    memset(s_gflags, 0, sizeof(s_gflags));
    memset(s_preview, 0, sizeof(s_preview));

    /* a set's load with every answer in and no frame or idle after: its
       done function runs once, with 0, at the end */
    ra = ico_ra_create(&host);
    CHECK(ra != NULL);
    if (ra == NULL) {
        return;
    }
    CHECK(ico_ra_login_token(ra, "Tester", "TestToken", done, NULL) == 0);
    calls = s_done_calls;
    ok = s_done_ok;
    CHECK(ico_ra_load_game(ra, "0123456789abcdef0123456789abcdef", done, NULL) == 0);
    CHECK(s_done_calls == calls); /* waits for the game's thread */
    requests = s_requests;
    s_peeks = 0;
    ico_ra_destroy(ra);
    CHECK(s_done_calls == calls + 1 && s_done_ok == ok);
    CHECK(s_requests == requests && s_peeks == 0);

    /* an unlock with no answer: asked twice at once, then waiting for its
       next try; the end gives it up with one event and no third request */
    ra = ico_ra_create(&host);
    CHECK(ra != NULL);
    if (ra == NULL) {
        return;
    }
    CHECK(ico_ra_login_token(ra, "Tester", "TestToken", done, NULL) == 0);
    CHECK(ico_ra_load_game(ra, "0123456789abcdef0123456789abcdef", done, NULL) == 0);
    ico_ra_idle(ra);
    frames(ra, 5);
    s_award_no_answer = 1;
    requests = s_awards[1];
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
    frames(ra, 2);
    CHECK(s_awards[1] == requests + 2 && s_waiting_events == 1 && s_error_events[1] == 0);
    requests = s_requests;
    ico_ra_destroy(ra);
    CHECK(s_error_events[1] == 1);
    CHECK(s_requests == requests);
    s_award_no_answer = 0;
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: ra_client_test <port/ra/ra_client.h>\n");
        return 2;
    }
    check_user_agent_format();
    check_hardcore_guard();
    check_no_hardcore_api(argv[1]);
    check_session();
    check_end();
    if (s_fail != 0) {
        fprintf(stderr, "ra_client_test: %d failed\n", s_fail);
        return 1;
    }
    printf("ra_client_test: ok\n");
    return 0;
}
