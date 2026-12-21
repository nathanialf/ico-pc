/*
 * port/ra/test/ra_host_test.c
 *
 * RetroAchievements in the running game (port/ra/ra_host.c) with a fake
 * network backend in this process that never touches the network, a fake
 * disc hash, a fake popup and two of the European disc's peek rows; the
 * account's file in a folder of the test's own (argv[1]).
 *
 * Checks: a platform without a backend is UNAVAILABLE and makes nothing;
 * signed out with no file, nothing is made and nothing is sent over many
 * vsyncs; a password sign-in sends the password once, writes the user name
 * and the token (owner-only on POSIX) and never the password; the set loads
 * and its addresses are summed up (one not served); an unlock raises one
 * notice with the server's title and description; the progress goes into
 * the save state's block and back (hit counts restored), and a state
 * without the block starts the conditions over; sign-out deletes the file,
 * ends the session and sends nothing more; a disc the server does not know
 * ends as UNKNOWN; a kept token signs in at start; a token without an
 * answer keeps the file and is tried again after ICO_RA_HOST_RETRY_MS; a
 * refused token deletes the file and signs out; shutdown with a request
 * held on the wire returns and frees in order, and so does shutdown as the
 * set's last answer arrives (rc_client has then queued the set for a frame
 * that never comes: a sanitizer build's leak check at exit is what fails).
 * The whole log (stderr, to a file, rcheevos at every level) never holds
 * the password, the token or a request body, and names the user only in
 * the sign-in line.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifndef _WIN32
#include <errno.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

#include "host_fs.h"
#include "ico_thread.h"
#include "net.h"
#include "net_backend.h"
#include "ra_account.h"
#include "ra_host.h"
#include "ra_host_port.h"
#include "../../platform/state_file.h"     /* the save state file, as state_host.c writes it */
#include "../../platform/state_registry.h" /* the blocks a state carries */

static int g_fail;

#define CHECK(c)                                                                                   \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("ra_host_test: FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                      \
            g_fail++;                                                                              \
        }                                                                                          \
    } while (0)

#define PASSWORD "pw-SECRET-1"
#define TOKEN "TestToken-SECRET"
#define HASH "0123456789abcdef0123456789abcdef"

/* --- the fake memory: two European peek rows (gamestate.c) ---------------------- */

#define GFLAGS_ADDR 0x002A50C0u
#define GFLAGS_BYTES 50u
#define PREVIEW_ADDR 0x0029B9D0u
#define PREVIEW_BYTES 24u
#define STORY_BYTE 0x002A50C5u /* achievement 201 */
#define COUNT_BYTE 0x002A50C6u /* achievement 202: true for 10 frames */
/* stageMgrMsg.stage, the European row port/game/gamestate.c serves (a
   4-byte word); the set reads its low byte, "Map ID" (achievement 203) */
#define STAGE_ADDR 0x0028FE74u
#define STAGE_BYTES 4u
#define MAP_STAGE 59u
/* gflags' last byte: achievement 204 reads 16 bits there, one past the row */
#define FLAGS_LAST 0x002A50F1u
#define UNSERVED_ADDR 0x00100000u /* achievement 205: never served */

static unsigned char s_gflags[GFLAGS_BYTES];
static unsigned char s_preview[PREVIEW_BYTES];
static unsigned char s_stage[STAGE_BYTES];

static int fake_peek(unsigned int addr, unsigned int size, unsigned int *out)
{
    const unsigned char *base = NULL;
    unsigned int b;

    if (out == NULL || (size != 1 && size != 2 && size != 4)) {
        return -1;
    }
    if (addr >= GFLAGS_ADDR && addr - GFLAGS_ADDR + size <= GFLAGS_BYTES) {
        base = s_gflags + (addr - GFLAGS_ADDR);
    } else if (addr >= PREVIEW_ADDR && addr - PREVIEW_ADDR + size <= PREVIEW_BYTES) {
        base = s_preview + (addr - PREVIEW_ADDR);
    } else if (addr >= STAGE_ADDR && addr - STAGE_ADDR + size <= STAGE_BYTES) {
        base = s_stage + (addr - STAGE_ADDR);
    } else {
        return -1;
    }
    *out = 0;
    for (b = 0; b < size; b++) {
        *out |= (unsigned int)base[b] << (8 * b);
    }
    return 0;
}

/* --- the fake server, on the queue's worker ------------------------------------------ */

static const char k_login[] = "{\"Success\":true,\"User\":\"Tester\",\"Token\":\"" TOKEN "\","
                              "\"Score\":0,\"SoftcoreScore\":0,\"Messages\":0}";
static const char k_refused[] = "{\"Success\":false,\"Error\":\"Invalid user/token combination.\","
                                "\"Code\":\"invalid_credentials\"}";
static const char k_unknown[] = "{\"Success\":false,\"Error\":\"Unknown game\",\"Code\":"
                                "\"not_found\"}";
static const char k_set[] =
    "{\"Success\":true,\"GameId\":1319,\"Title\":\"ICO\",\"ConsoleId\":21,"
    "\"ImageIconUrl\":\"http://server/Images/0.png\",\"RichPresenceGameId\":1319,"
    "\"RichPresencePatch\":\"\",\"Sets\":[{\"AchievementSetId\":1,\"GameId\":1319,"
    "\"Title\":null,\"Type\":\"core\",\"ImageIconUrl\":\"http://server/Images/0.png\","
    "\"Achievements\":["
    "{\"ID\":201,\"Title\":\"Story flag\",\"Description\":\"Raise the story flag\",\"Flags\":3,"
    "\"Points\":5,\"MemAddr\":\"0xH2a50c5=1\",\"Author\":\"t\",\"BadgeName\":\"00001\","
    "\"Created\":1367266583,\"Modified\":1376929305},"
    "{\"ID\":202,\"Title\":\"Ten frames\",\"Description\":\"Hold the flag for ten frames\","
    "\"Flags\":3,\"Points\":5,\"MemAddr\":\"0xH2a50c6=1.10.\",\"Author\":\"t\","
    "\"BadgeName\":\"00002\",\"Created\":1367266583,\"Modified\":1376929305},"
    "{\"ID\":203,\"Title\":\"Map ID\",\"Description\":\"Reach room 59\",\"Flags\":3,"
    "\"Points\":5,\"MemAddr\":\"0xH28fe74=59\",\"Author\":\"t\",\"BadgeName\":\"00003\","
    "\"Created\":1367266583,\"Modified\":1376929305},"
    "{\"ID\":204,\"Title\":\"Past the row\",\"Description\":\"d\",\"Flags\":3,\"Points\":5,"
    "\"MemAddr\":\"0x2a50f1=1\",\"Author\":\"t\",\"BadgeName\":\"00004\","
    "\"Created\":1367266583,\"Modified\":1376929305},"
    "{\"ID\":205,\"Title\":\"Unserved\",\"Description\":\"d\",\"Flags\":3,\"Points\":5,"
    "\"MemAddr\":\"0xH100000=1\",\"Author\":\"t\",\"BadgeName\":\"00005\","
    "\"Created\":1367266583,\"Modified\":1376929305}"
    "],\"Leaderboards\":[]}]}";
static const char k_session[] = "{\"Success\":true,\"Unlocks\":[],\"HardcoreUnlocks\":[]}";
/* the account with two of the set's five unlocked: 202 casual, 203 in
   hardcore by another client (carried_over) */
static const char k_session_two[] =
    "{\"Success\":true,\"Unlocks\":[{\"ID\":202,\"When\":1759665600}],"
    "\"HardcoreUnlocks\":[{\"ID\":203,\"When\":1759665700}]}";
static const char *s_session = k_session;
static const char k_award[] = "{\"Success\":true,\"Score\":5,\"SoftcoreScore\":5,"
                              "\"AchievementID\":%ld,\"AchievementsRemaining\":1}";
static const char k_ok[] = "{\"Success\":true}";

enum { TOKEN_OK = 0, TOKEN_REFUSED, TOKEN_NO_ANSWER };

static IcoMutex *s_m;

static struct {
    int opens, closes, performed;
    int token_mode, set_unknown, hold_sets, hold_sessions;
    int pw_logins, token_logins, sets, sessions, awards[6], pings, other, held, held_sessions;
    int password_seen; /* the password reached the backend */
    char last_post[512];
} B;

static void *fake_open(char *why, size_t n)
{
    static int ctx;

    (void)why;
    (void)n;
    ico_mutex_lock(s_m);
    B.opens++;
    ico_mutex_unlock(s_m);
    return &ctx;
}

static void fake_close(void *ctx)
{
    (void)ctx;
    ico_mutex_lock(s_m);
    B.closes++;
    ico_mutex_unlock(s_m);
}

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

static void answer(IcoNetResult *out, int status, const char *body)
{
    if (ico_net_body_append(out, body, strlen(body)) == 0) {
        out->error = ICO_NET_OK;
        out->status = status;
    }
}

static void fake_perform(void *ctx, const IcoNetJobView *job, IcoNetStopFn stop, void *arg,
                         IcoNetResult *out)
{
    char r[32], a[16], award[200];
    const char *post = job->post_data != NULL ? job->post_data : "";
    int mode, hold, unknown;

    (void)ctx;
    ico_mutex_lock(s_m);
    B.performed++;
    snprintf(B.last_post, sizeof(B.last_post), "%s", post);
    mode = B.token_mode;
    hold = B.hold_sets;
    unknown = B.set_unknown;
    if (strstr(post, PASSWORD) != NULL) {
        B.password_seen++;
    }
    ico_mutex_unlock(s_m);
    field(post, "r", r, sizeof(r));
    if (strcmp(r, "login2") == 0) {
        char t[64];

        field(post, "t", t, sizeof(t));
        ico_mutex_lock(s_m);
        if (t[0] != '\0') {
            B.token_logins++;
        } else {
            B.pw_logins++;
        }
        ico_mutex_unlock(s_m);
        if (t[0] != '\0' && mode == TOKEN_NO_ANSWER) {
            ico_net_fail(out, ICO_NET_E_TRANSPORT, "the test's backend: no answer");
        } else if (t[0] != '\0' && mode == TOKEN_REFUSED) {
            answer(out, 401, k_refused);
        } else {
            answer(out, 200, k_login);
        }
        return;
    }
    if (strcmp(r, "achievementsets") == 0) {
        ico_mutex_lock(s_m);
        B.sets++;
        ico_mutex_unlock(s_m);
        if (hold) {
            struct timespec ts = {0, 1000000};

            ico_mutex_lock(s_m);
            B.held++;
            ico_mutex_unlock(s_m);
            while (!stop(arg)) {
                nanosleep(&ts, NULL);
            }
            ico_net_fail(out, ICO_NET_E_CLOSED, "the test's backend: stopped");
            return;
        }
        if (unknown) {
            answer(out, 404, k_unknown);
        } else {
            answer(out, 200, k_set);
        }
        return;
    }
    ico_mutex_lock(s_m);
    if (strcmp(r, "startsession") == 0) {
        const int wait = B.hold_sessions;

        B.sessions++;
        B.held_sessions += wait;
        ico_mutex_unlock(s_m);
        if (wait) {
            /* the answer arrives as the queue stops (shutdown_as_set_answers) */
            struct timespec ts = {0, 1000000};

            while (!stop(arg)) {
                nanosleep(&ts, NULL);
            }
        }
        answer(out, 200, s_session);
        return;
    }
    if (strcmp(r, "awardachievement") == 0) {
        long id;

        field(post, "a", a, sizeof(a));
        id = strtol(a, NULL, 10);
        if (id >= 201 && id <= 205) {
            B.awards[id - 200]++;
        }
        ico_mutex_unlock(s_m);
        snprintf(award, sizeof(award), k_award, id);
        answer(out, 200, award);
        return;
    }
    if (strcmp(r, "ping") == 0) {
        B.pings++;
    } else {
        B.other++;
    }
    ico_mutex_unlock(s_m);
    answer(out, 200, k_ok);
}

static const IcoNetBackend k_fake = {"test-fake", ICO_NET_STOP_POLL_MS, fake_open, fake_perform,
                                     fake_close};

static void *none_open(char *why, size_t n)
{
    snprintf(why, n, "the test's platform has none");
    return NULL;
}

static const IcoNetBackend k_none = {"none", 0, none_open, fake_perform, fake_close};

/* a backend whose open fails while s_open_fails is above 0 (each failure
   counts it down), as the Android one did when it was opened from the
   game's Main fiber: the host must try again, not stay unavailable */
static int s_open_fails;

static void *flaky_open(char *why, size_t n)
{
    if (s_open_fails > 0) {
        s_open_fails--;
        snprintf(why, n, "the test's backend did not open (%d more)", s_open_fails);
        return NULL;
    }
    return fake_open(why, n);
}

static const IcoNetBackend k_flaky = {"test-flaky", ICO_NET_STOP_POLL_MS, flaky_open, fake_perform,
                                      fake_close};

static int counter(const int *p)
{
    int v;

    ico_mutex_lock(s_m);
    v = *p;
    ico_mutex_unlock(s_m);
    return v;
}

/* --- the fake program --------------------------------------------------------------------- */

static double s_now;

static double fake_now(void)
{
    return s_now;
}

static int s_hash_calls;

static int fake_hash(char out[33], char *why, size_t n)
{
    (void)why;
    (void)n;
    s_hash_calls++;
    memcpy(out, HASH, 33);
    return 0;
}

static int s_notices;
static unsigned int s_notice_id;
static char s_notice_title[128], s_notice_body[384];

static int fake_notice(unsigned int id, const char *title, const char *body)
{
    s_notices++;
    s_notice_id = id;
    snprintf(s_notice_title, sizeof(s_notice_title), "%s", title);
    snprintf(s_notice_body, sizeof(s_notice_body), "%s", body);
    return 0;
}

/* the port's list for the merged rows: none but in merged_rows */
static unsigned s_local_n;
static const IcoRaHostLocal k_local[3] = {
    {201, 5, "Port title 201", "Port text 201", 1, 1759665600LL, 754, 1},
    {205, 1, "Port title 205", "Port text 205", 0, 0, 0, 0},
    {999, 7, "Port title 999", "Port text 999", 0, 0, 0, 0},
};

static unsigned fake_local_count(void)
{
    return s_local_n;
}

static int fake_local_row(unsigned i, IcoRaHostLocal *out)
{
    if (i >= s_local_n || i >= 3) {
        return 0;
    }
    *out = k_local[i];
    return 1;
}

/* the account's unlocks the host hands the port's list at the set's load */
static int s_carry_calls;
static unsigned s_carry_n, s_carry_ids[8];
static long long s_carry_times[8];

static void fake_account_unlocks(const unsigned *ids, const long long *times, unsigned n)
{
    s_carry_calls++;
    s_carry_n = n;
    for (unsigned i = 0; i < n && i < 8; i++) {
        s_carry_ids[i] = ids[i];
        s_carry_times[i] = times[i];
    }
}

static char s_dir[600];
static char s_path[700];
static unsigned int s_main, s_vsync;

static void start(const IcoNetBackend *backend)
{
    IcoRaHostEnv env;

    memset(&env, 0, sizeof(env));
    env.peek = fake_peek;
    env.backend = backend;
    env.dir = s_dir;
    env.version = "v0.12.2";
    env.platform = "Linux x64";
    env.disc_hash = fake_hash;
    env.notice = fake_notice;
    env.local_count = fake_local_count;
    env.local_row = fake_local_row;
    env.account_unlocks = fake_account_unlocks;
    env.now_ms = fake_now;
    env.log_all = 1;
    ico_ra_host_start(&env);
}

static IcoRaHostStatus status(void)
{
    IcoRaHostStatus st;

    ico_ra_host_status(&st);
    return st;
}

/* one Main tick of two vsyncs (the European disc's 25 Hz): two frames */
static void tick(void)
{
    s_vsync++;
    ico_ra_host_vsync(s_main, s_vsync);
    s_vsync++;
    s_main++;
    ico_ra_host_vsync(s_main, s_vsync);
}

static void ticks(int n)
{
    while (n-- > 0) {
        tick();
    }
}

/* vsyncs until cond (an expression on st) holds, at most about 5 s */
#define UNTIL(cond)                                                                                \
    do {                                                                                           \
        struct timespec ts_ = {0, 1000000};                                                        \
        IcoRaHostStatus st;                                                                        \
        int i_;                                                                                    \
        for (i_ = 0; i_ < 5000; i_++) {                                                            \
            tick();                                                                                \
            st = status();                                                                         \
            if (cond) {                                                                            \
                break;                                                                             \
            }                                                                                      \
            nanosleep(&ts_, NULL);                                                                 \
        }                                                                                          \
        st = status();                                                                             \
        (void)st;                                                                                  \
        CHECK(cond);                                                                               \
    } while (0)

static int file_has(const char *path, const char *text)
{
    static char buf[1 << 20];
    FILE *f = ico_fopen(path, "rb");
    size_t n;

    if (f == NULL) {
        return 0;
    }
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    return strstr(buf, text) != NULL;
}

/* --- the cases ----------------------------------------------------------------------------- */

static void unavailable(void)
{
    IcoRaHostStatus st;

    start(&k_none);
    st = status();
    CHECK(st.state == ICO_RA_HOST_UNAVAILABLE && st.message[0] != '\0');
    ico_ra_host_sign_in("Tester", PASSWORD); /* ignored */
    ticks(20);
    st = status();
    CHECK(st.state == ICO_RA_HOST_UNAVAILABLE);
    CHECK(!ico_ra_host_session_open());
    CHECK(B.opens == 0 && B.performed == 0);
    ico_ra_host_shutdown();
}

static void signed_out_sends_nothing(void)
{
    IcoRaHostStatus st;

    start(&k_fake);
    st = status();
    CHECK(st.state == ICO_RA_HOST_SIGNED_OUT && st.game == ICO_RA_GAME_NONE);
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
    ticks(300);
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_state_pack();
    CHECK(!ico_ra_host_session_open());
    CHECK(counter(&B.opens) == 0 &&
          counter(&B.performed) == 0); /* no queue, no thread, no request */
    CHECK(s_hash_calls == 0 && s_notices == 0);
    ico_ra_host_sign_out(); /* nothing to forget: still nothing made */
    CHECK(!ico_ra_host_session_open() && counter(&B.opens) == 0);
    ico_ra_host_shutdown();
}

static unsigned char s_saved[ICO_RA_HOST_PROGRESS_BYTES];

static void save_block(void)
{
    size_t n = 0;
    void *p = ico_ra_host_state_block(&n);

    CHECK(n == sizeof(s_saved));
    ico_ra_host_state_pack();
    memcpy(s_saved, p, sizeof(s_saved));
}

static void load_block(int absent)
{
    size_t n = 0;
    void *p = ico_ra_host_state_block(&n);

    /* the registry puts the block back, then the load's hook runs */
    memcpy(p, s_saved, sizeof(s_saved));
    ico_ra_host_state_loaded(absent);
}

/* one Main tick of one vsync: one frame */
static void frame(void)
{
    s_vsync++;
    s_main++;
    ico_ra_host_vsync(s_main, s_vsync);
}

static void frames(int n)
{
    while (n-- > 0) {
        frame();
    }
}

static void password_session(void)
{
    IcoRaAccount a;
    int r;

    start(&k_fake);
    ico_ra_host_sign_in("Tester", PASSWORD);
    {
        IcoRaHostStatus st = status();

        CHECK(st.state == ICO_RA_HOST_SIGNING_IN && strcmp(st.user, "Tester") == 0);
    }
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    CHECK(strcmp(status().user, "Tester") == 0);
    CHECK(counter(&B.pw_logins) == 1 && counter(&B.password_seen) == 1);
    /* the file: the name and the token, never the password */
    r = ico_ra_account_read(s_path, &a, NULL, 0);
    CHECK(r == 0 && strcmp(a.user, "Tester") == 0 && strcmp(a.token, TOKEN) == 0);
    CHECK(!file_has(s_path, PASSWORD) && file_has(s_path, "token = " TOKEN));
#ifndef _WIN32
    {
        struct stat sb;

        CHECK(stat(s_path, &sb) == 0 && (sb.st_mode & 077) == 0);
    }
#endif
    /* the set, once signed in and the game runs */
    UNTIL(st.game == ICO_RA_GAME_READY);
    CHECK(s_hash_calls == 1);
    {
        IcoRaHostStatus st = status();

        /* the load's check: 205's address is not served (204's first
           byte is; its 16-bit read in a frame, which may already have run
           in the vsync that finished the load, is the second) */
        CHECK(st.total == 5 && st.unlocked == 0 && st.unserved >= 1 && st.unserved <= 2);
    }

    /* an unlock: one notice, the server's words, one request (rcheevos
       holds a new trigger until it has been false once: frames with the
       flags clear first) */
    ticks(2);
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
    ticks(2);
    CHECK(s_notices == 1);
    CHECK(strcmp(s_notice_title, "Story flag") == 0);
    CHECK(strcmp(s_notice_body, "Raise the story flag") == 0);
    UNTIL(counter(&B.awards[1]) == 1);
    ticks(30);
    CHECK(s_notices == 1 && counter(&B.awards[1]) == 1);
    CHECK(status().unlocked == 1);

    /* progress: 4 of the 10 frames, saved; 3 more; the save put back (the
       first vsync after a load takes the Main tick as it is: no frame) */
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 1;
    frames(4);
    save_block();
    frames(3);
    load_block(0);
    frame();
    frames(5); /* 9 with the state's 4: not yet */
    CHECK(s_notices == 1);
    frame(); /* the 10th */
    CHECK(s_notices == 2 && strcmp(s_notice_title, "Ten frames") == 0);
    CHECK(strcmp(s_notice_body, "Hold the flag for ten frames") == 0);
    UNTIL(counter(&B.awards[2]) == 1);

    /* "Map ID": the set's 8-bit read of the stage word, served from the
       4-byte row, active from the load and fired by the stage */
    s_stage[0] = (unsigned char)MAP_STAGE;
    ticks(1);
    CHECK(s_notices == 3 && strcmp(s_notice_title, "Map ID") == 0);
    UNTIL(counter(&B.awards[3]) == 1);
    s_stage[0] = 0;
    /* 204 (16 bits past gflags' end, switched off at the first frame's
       short read) and 205 (switched off at the load) never fire; the
       first frame's short read counts as a second unserved address */
    s_gflags[FLAGS_LAST - GFLAGS_ADDR] = 1;
    ticks(5);
    s_gflags[FLAGS_LAST - GFLAGS_ADDR] = 0;
    CHECK(counter(&B.awards[4]) == 0 && counter(&B.awards[5]) == 0);
    CHECK(s_notices == 3 && status().unserved == 2);

    /* sign-out: the file goes, the session ends, nothing more is sent */
    ico_ra_host_sign_out();
    CHECK(ico_path_kind(s_path, NULL, NULL) < 0);
    CHECK(!ico_ra_host_session_open());
    CHECK(status().state == ICO_RA_HOST_SIGNED_OUT && status().user[0] == '\0');
    {
        const int before = counter(&B.performed);

        s_gflags[STORY_BYTE - GFLAGS_ADDR] = 0;
        ticks(100);
        s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
        ticks(100);
        CHECK(counter(&B.performed) == before);
    }
    CHECK(counter(&B.closes) == counter(&B.opens));
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 0;
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_shutdown();
}

static void write_account(void);

static void progress_absent_then_present(void)
{
    int before;

    /* a new session, with a kept account (one file write fewer than a
       password): the fake's session reports no unlocks, so 202 counts
       again */
    write_account();
    start(&k_fake);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN && st.game == ICO_RA_GAME_READY);
    before = s_notices;
    ticks(2); /* false once: the trigger counts from here */
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 1;
    frames(6);
    save_block();
    /* another build's state without the block: the hit count starts over
       from 0 (rc_reset_trigger; the trigger's WAITING state holds back only
       a trigger that is true as a whole, and this one is not before its
       10th hit, so it counts again at once: trigger.c rc_evaluate_trigger).
       Kept, the 6 hits would unlock at the 4th true frame; reset, 9 true
       frames unlock nothing */
    load_block(1);
    frame(); /* the first vsync after a load: no frame */
    frames(9);
    CHECK(s_notices == before);
    /* this build's state with the block: 6 counted, 4 to go */
    load_block(0);
    frame();
    frames(3);
    CHECK(s_notices == before);
    frame();
    CHECK(s_notices == before + 1 && strcmp(s_notice_title, "Ten frames") == 0);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_shutdown(); /* the account stays for the cases below */
}

/* --- a whole state file with the block (the owner's "new states work
   going forward") -------------------------------------------------------------------
   The harness is the save state file's own (state_file.h, as
   port/game/state_host.c uses it and port/game/test/state_host_test.c
   tests it) over the registry (state_registry.h): the registered blocks
   packed back to back into the "reg" section as state_host.c pack_reg_to
   does, written by the writer thread, read back, the header checked
   against this run's, the blocks put back as unpack_reg does (same build:
   back to back), then the load's hook.  The game's own sections (arena,
   game data, fibers) need the game and are not part of it: state_host
   loads them before the blocks and they do not touch this block. */

static unsigned char s_before[32], s_after[16];

/* the registry as the program has it around the block: one block before,
   the block (when with_block), one after */
static void registry(int with_block)
{
    size_t n = 0;
    void *p = ico_ra_host_state_block(&n);

    ico_state_registry_reset();
    CHECK(ico_state_register("test.before", s_before, sizeof(s_before), 0) == 0);
    if (with_block) {
        /* as ra_host_live.c ico_ra_host_state_register */
        CHECK(ico_state_register(ICO_RA_HOST_STATE_BLOCK, p, n, ICO_STATE_FRESH) == 0);
    }
    CHECK(ico_state_register("test.after", s_after, sizeof(s_after), 0) == 0);
}

static size_t reg_total(void)
{
    size_t t = 0;

    for (int i = 0; i < ico_state_registry_count(); i++) {
        t += ico_state_registry_entry(i)->n;
    }
    return t;
}

static void this_run(IcoStateHeader *h)
{
    ico_state_header_init(h, "ra_host_test");
    snprintf(h->disc, sizeof(h->disc), "pal");
    snprintf(h->keys, sizeof(h->keys), "gameplay.mirror=false\n");
}

static unsigned char *s_reg_in;
static size_t s_reg_in_n, s_reg_got;

static void *want_reg(void *user, const IcoStateSectionInfo *si)
{
    (void)user;
    if (strcmp(si->name, "reg") != 0 || si->raw_bytes > s_reg_in_n) {
        return NULL;
    }
    s_reg_got = (size_t)si->raw_bytes;
    return s_reg_in;
}

/* a save: the block packed (copy_live), the blocks into "reg", the file */
static void state_save(const char *path)
{
    IcoStateHeader h;
    IcoStateSection sec;
    IcoStateWriteResult w;
    const size_t total = reg_total();
    unsigned char *reg = (unsigned char *)malloc(total);
    size_t at = 0;

    CHECK(reg != NULL);
    if (reg == NULL) {
        return;
    }
    ico_ra_host_state_pack();
    for (int i = 0; i < ico_state_registry_count(); i++) {
        const IcoStateEntry *e = ico_state_registry_entry(i);

        memcpy(reg + at, e->p, e->n);
        at += e->n;
    }
    this_run(&h);
    memset(&sec, 0, sizeof(sec));
    sec.name = "reg";
    sec.data = reg;
    sec.bytes = total;
    CHECK(ico_state_file_write(path, &h, &sec, 1) == ICO_STATE_OK);
    CHECK(ico_state_file_flush(&w) == 1 && w.result == ICO_STATE_OK);
    free(reg);
}

/* a load in this build: the file read, its header this run's (else the
   result: another build's state goes through state_xbuild.c), the blocks
   put back, the hook; ICO_STATE_OK or the refusal */
static IcoStateResult state_load(const char *path)
{
    IcoStateHeader saved, now;
    IcoStateResult r;
    char detail[128];
    size_t at = 0;

    s_reg_in_n = reg_total();
    s_reg_in = (unsigned char *)malloc(s_reg_in_n);
    s_reg_got = 0;
    if (s_reg_in == NULL) {
        return ICO_STATE_IO;
    }
    r = ico_state_file_read(path, &saved, want_reg, NULL);
    if (r == ICO_STATE_OK) {
        this_run(&now);
        r = ico_state_header_check(&saved, &now, detail, sizeof(detail));
    }
    if (r == ICO_STATE_OK && s_reg_got != s_reg_in_n) {
        r = ICO_STATE_BAD_FILE;
    }
    if (r == ICO_STATE_OK) {
        for (int i = 0; i < ico_state_registry_count(); i++) {
            const IcoStateEntry *e = ico_state_registry_entry(i);

            memcpy(e->p, s_reg_in + at, e->n);
            at += e->n;
        }
        ico_ra_host_state_loaded(0);
    }
    free(s_reg_in);
    s_reg_in = NULL;
    return r;
}

static void state_file_round_trip(void)
{
    static unsigned char saved_block[ICO_RA_HOST_PROGRESS_BYTES];
    char path[720], path_out[720], path_old[720];
    size_t n = 0;
    unsigned char *blk = (unsigned char *)ico_ra_host_state_block(&n);
    const IcoStateEntry *e;
    int before;

    /* the name and size every v0.12.2 state carries (ra_host_port.h: keep
       both, or those states fall back to their checkpoint) */
    CHECK(strcmp(ICO_RA_HOST_STATE_BLOCK, "ra.progress") == 0);
    CHECK(ICO_RA_HOST_PROGRESS_BYTES == 65536u && n == 65536u);
    snprintf(path, sizeof(path), "%s/ra_state_in.ics", s_dir);
    snprintf(path_out, sizeof(path_out), "%s/ra_state_out.ics", s_dir);
    snprintf(path_old, sizeof(path_old), "%s/ra_state_old.ics", s_dir);
    memset(s_before, 0x5A, sizeof(s_before));
    memset(s_after, 0xA5, sizeof(s_after));
    registry(1);
    e = ico_state_registry_entry(1);
    /* FRESH without SCAN or AUDIO: what state_xbuild.c's absent rule needs */
    CHECK(e != NULL && strcmp(e->name, ICO_RA_HOST_STATE_BLOCK) == 0 &&
          e->n == ICO_RA_HOST_PROGRESS_BYTES && e->flags == ICO_STATE_FRESH);

    /* (1) signed in, 202 ("Ten frames") at 6 of its 10 hits: saved, 3 more
       frames, loaded: the block back byte for byte, rc_client's progress
       the saved one (packed again it is the same bytes), the other blocks
       back, then 4 more true frames unlock it, not 1 */
    write_account();
    start(&k_fake);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN && st.game == ICO_RA_GAME_READY);
    before = s_notices;
    ticks(2);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 1;
    frames(6);
    state_save(path);
    memcpy(saved_block, blk, sizeof(saved_block));
    CHECK(memcmp(saved_block, "ICORAPR1", 8) == 0 && saved_block[12] != 0);
    frames(3);
    memset(s_before, 0, sizeof(s_before));
    CHECK(state_load(path) == ICO_STATE_OK);
    CHECK(memcmp(blk, saved_block, sizeof(saved_block)) == 0 && s_before[0] == 0x5A &&
          s_after[15] == 0xA5);
    ico_ra_host_state_pack();
    CHECK(memcmp(blk, saved_block, sizeof(saved_block)) == 0);
    frame(); /* the first vsync after a load: no frame */
    frames(3);
    CHECK(s_notices == before);
    frame();
    CHECK(s_notices == before + 1 && strcmp(s_notice_title, "Ten frames") == 0);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 0;

    /* (2) a state of this account mid-progress loaded signed out: loads
       (the block is put back and left: no client to give it to) */
    ticks(2);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 1;
    frames(6);
    state_save(path_out);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_sign_out();
    tick();
    before = s_notices;
    CHECK(state_load(path_out) == ICO_STATE_OK);
    tick();
    CHECK(status().state == ICO_RA_HOST_SIGNED_OUT && s_notices == before);
    /* a state saved signed out: the block there, holding none */
    state_save(path_out);
    CHECK(memcmp(blk, "ICORAPR1", 8) == 0 && blk[12] == 0 && blk[13] == 0);
    /* loaded signed in, the set loaded: loads; the conditions start over
       (a new session: 202 locked again, its 6 hits not put back, 9 true
       frames unlock nothing) */
    ico_ra_host_sign_in("Tester", PASSWORD);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN && st.game == ICO_RA_GAME_READY);
    before = s_notices;
    ticks(2);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 1;
    frames(6);
    CHECK(state_load(path_out) == ICO_STATE_OK);
    frame();
    frames(9);
    CHECK(s_notices == before && status().state == ICO_RA_HOST_SIGNED_IN);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 0;

    /* (3) a state from before the block (v0.12.1): its registry had no
       "ra.progress"; the block list is part of the build id, so it is
       another build's state here (state_xbuild.c matches blocks by name:
       a FRESH one the state lacks keeps this run's bytes, checked above);
       the load's hook with absent 1 starts the conditions over, no
       refusal */
    registry(0);
    state_save(path_old);
    registry(1);
    CHECK(state_load(path_old) == ICO_STATE_OTHER_BUILD);
    ticks(2);
    /* case (2) left 9 hits on "Ten frames": cleared first, or the 6 true
       frames below unlock it before the load under test */
    ico_ra_host_state_loaded(1);
    frame();
    before = s_notices;
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 1;
    frames(6);
    ico_ra_host_state_loaded(1);
    frame();
    frames(9);
    CHECK(s_notices == before && status().state == ICO_RA_HOST_SIGNED_IN);
    s_gflags[COUNT_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_shutdown();
    ico_state_registry_reset();
    remove(path);
    remove(path_out);
    remove(path_old);
}

static void unknown_disc(void)
{
    IcoRaHostStatus st;

    B.set_unknown = 1;
    start(&k_fake); /* the kept account */
    UNTIL(st.game == ICO_RA_GAME_UNKNOWN);
    st = status();
    CHECK(st.state == ICO_RA_HOST_SIGNED_IN && st.message[0] != '\0');
    CHECK(st.total == 0 && st.unlocked == 0);
    ico_ra_host_shutdown();
    B.set_unknown = 0;
}

static void write_account(void)
{
    IcoRaAccount a;

    memset(&a, 0, sizeof(a));
    snprintf(a.user, sizeof(a.user), "Tester");
    snprintf(a.token, sizeof(a.token), "%s", TOKEN);
    CHECK(ico_ra_account_write(s_path, &a, NULL, 0) == 0);
}

static void kept_token(void)
{
    const int logins = counter(&B.token_logins);

    CHECK(ico_path_kind(s_path, NULL, NULL) == 0); /* kept from the cases above */
    start(&k_fake);
    CHECK(status().state == ICO_RA_HOST_SIGNING_IN && ico_ra_host_session_open());
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN && st.game == ICO_RA_GAME_READY);
    CHECK(counter(&B.token_logins) == logins + 1);
    CHECK(file_has(s_path, "token = " TOKEN));
    ico_ra_host_shutdown();
    CHECK(!ico_ra_host_session_open());
    CHECK(ico_path_kind(s_path, NULL, NULL) == 0); /* the end keeps the account */
}

static void token_no_answer(void)
{
    const int logins = counter(&B.token_logins);

    B.token_mode = TOKEN_NO_ANSWER;
    s_now = 1000.0;
    start(&k_fake);
    UNTIL(st.state == ICO_RA_HOST_FAILED);
    CHECK(status().message[0] != '\0');
    CHECK(ico_path_kind(s_path, NULL, NULL) == 0); /* kept */
    CHECK(counter(&B.token_logins) == logins + 1);
    s_now += ICO_RA_HOST_RETRY_MS - 1000.0;
    ticks(50);
    CHECK(counter(&B.token_logins) == logins + 1); /* not yet */
    B.token_mode = TOKEN_OK;
    s_now += 2000.0;
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    CHECK(counter(&B.token_logins) == logins + 2);
    ico_ra_host_shutdown();
}

/* the kept account's queue does not open at start: FAILED (not
   UNAVAILABLE), the file kept, nothing made; after ICO_RA_HOST_RETRY_MS
   the queue opens and the token signs in */
static void kept_open_fails(void)
{
    const int logins = counter(&B.token_logins);
    const int opens = counter(&B.opens);

    CHECK(ico_path_kind(s_path, NULL, NULL) == 0); /* kept from the cases above */
    s_now = 5000.0;
    s_open_fails = 1;
    start(&k_flaky);
    CHECK(status().state == ICO_RA_HOST_FAILED && status().message[0] != '\0');
    CHECK(!ico_ra_host_session_open() && counter(&B.opens) == opens);
    ticks(50);
    CHECK(status().state == ICO_RA_HOST_FAILED && !ico_ra_host_session_open());
    CHECK(ico_path_kind(s_path, NULL, NULL) == 0); /* kept */
    s_now += ICO_RA_HOST_RETRY_MS + 1000.0;
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    CHECK(counter(&B.token_logins) == logins + 1 && counter(&B.opens) == opens + 1);
    ico_ra_host_shutdown();
}

/* a sign-in whose queue does not open: FAILED with a message, the fields
   offered again; the next sign-in opens it and signs in (no restart) */
static void sign_in_open_fails(void)
{
    const int logins = counter(&B.pw_logins);
    const int opens = counter(&B.opens);
    const int performed = counter(&B.performed);

    CHECK(ico_path_kind(s_path, NULL, NULL) < 0); /* none kept (token_refused) */
    s_open_fails = 1;
    start(&k_flaky);
    CHECK(status().state == ICO_RA_HOST_SIGNED_OUT);
    ico_ra_host_sign_in("Tester", PASSWORD);
    CHECK(status().state == ICO_RA_HOST_FAILED && status().message[0] != '\0');
    CHECK(!ico_ra_host_session_open() && counter(&B.opens) == opens);
    ticks(10);
    CHECK(counter(&B.performed) == performed && !ico_ra_host_session_open());
    ico_ra_host_sign_in("Tester", PASSWORD); /* again: the backend opens now */
    CHECK(status().state == ICO_RA_HOST_SIGNING_IN && counter(&B.opens) == opens + 1);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    CHECK(counter(&B.pw_logins) == logins + 1);
    ico_ra_host_sign_out();
    CHECK(ico_path_kind(s_path, NULL, NULL) < 0);
    ico_ra_host_shutdown();
}

static void token_refused(void)
{
    int before;

    B.token_mode = TOKEN_REFUSED;
    start(&k_fake);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_OUT);
    CHECK(ico_path_kind(s_path, NULL, NULL) < 0); /* deleted */
    ticks(2);
    CHECK(!ico_ra_host_session_open());
    before = counter(&B.performed);
    ticks(100);
    CHECK(counter(&B.performed) == before);
    ico_ra_host_shutdown();
    B.token_mode = TOKEN_OK;
}

static void shutdown_in_flight(void)
{
    struct timespec ts = {0, 1000000};
    double t0;
    int i;

    write_account();
    B.hold_sets = 1;
    start(&k_fake);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN && st.game == ICO_RA_GAME_LOADING);
    for (i = 0; i < 5000 && counter(&B.held) == 0; i++) {
        nanosleep(&ts, NULL);
    }
    CHECK(counter(&B.held) == 1);
    t0 = ico_thread_now_ms();
    ico_ra_host_shutdown(); /* the queue (it answers the held request), then the client */
    CHECK(ico_thread_now_ms() - t0 < 5000.0);
    CHECK(!ico_ra_host_session_open());
    CHECK(counter(&B.closes) == counter(&B.opens));
    B.hold_sets = 0;
    ico_ra_host_sign_out(); /* not started: nothing */
    CHECK(ico_path_kind(s_path, NULL, NULL) == 0);
    (void)ico_ra_account_remove(s_path);
}

/* The set's last answer arrives as the queue stops: ico_net_destroy hands
   it to rc_client, which queues the set for the next frame or idle
   (rc_client_queue_activate_game), and none comes.  ico_ra_destroy ends
   that load and frees it; rc_client_destroy alone left the set's eight
   allocations behind, which a sanitizer build reports at exit (the runs
   where a sign-in's shutdown met the answer by chance: CI's asan suite,
   run 50640419981). */
static void shutdown_as_set_answers(void)
{
    struct timespec ts = {0, 1000000};
    const int sets = counter(&B.sets);
    int i;

    write_account();
    B.hold_sessions = 1;
    start(&k_fake);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN && st.game == ICO_RA_GAME_LOADING);
    /* the set's own answer is taken at a vsync, which asks for the session:
       that answer is held */
    for (i = 0; i < 5000 && counter(&B.held_sessions) == 0; i++) {
        tick();
        nanosleep(&ts, NULL);
    }
    CHECK(counter(&B.held_sessions) == 1 && counter(&B.sets) == sets + 1);
    ticks(2);
    CHECK(status().game == ICO_RA_GAME_LOADING);
    ico_ra_host_shutdown();
    CHECK(!ico_ra_host_session_open());
    CHECK(counter(&B.closes) == counter(&B.opens));
    B.hold_sessions = 0;
    (void)ico_ra_account_remove(s_path);
}

/* the log: no password, no token, no request body; the user only in the
   sign-in line */
static void check_log(const char *log)
{
    static char buf[1 << 22];
    FILE *f = ico_fopen(log, "rb");
    size_t n;
    char *line;
    int signed_in = 0;

    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    n = fread(buf, 1, sizeof(buf) - 1, f);
    fclose(f);
    buf[n] = '\0';
    CHECK(n > 0 && n < sizeof(buf) - 1);
    CHECK(strstr(buf, PASSWORD) == NULL);
    CHECK(strstr(buf, TOKEN) == NULL);
    CHECK(strstr(buf, "r=login2") == NULL && strstr(buf, "&p=") == NULL &&
          strstr(buf, "&t=") == NULL);
    CHECK(strstr(buf, "ra: rcheevos: ") != NULL); /* rcheevos's own lines are in it */
    /* the load's summary: every address with its bytes and whether
       served; four achievements checked, one switched off at the load */
    CHECK(strstr(buf,
                 "ra: the set reads 5 addresses, the port serves 3 of them (each with the "
                 "bytes a frame reads; one not served switches its achievements off):") != NULL);
    CHECK(strstr(buf, " 0x0028FE74 1 B,") != NULL || strstr(buf, " 0x0028FE74 1 B\n") != NULL);
    CHECK(strstr(buf, " 0x002A50F1 2 B not served") != NULL);
    CHECK(strstr(buf, " 0x00100000 1 B not served") != NULL);
    /* 204 is switched off by its first frame's short read: after the
       summary, or already in the frame that finished the load */
    CHECK(strstr(buf, "5 achievements, 0 unlocked by this account; 4 checked, 1 switched off") !=
              NULL ||
          strstr(buf, "5 achievements, 0 unlocked by this account; 3 checked, 2 switched off") !=
              NULL);
    /* rcheevos's own words for the two switched off: 205 at the load, 204
       at the first frame's short read; 203 never */
    CHECK(strstr(buf, "ra: rcheevos: Disabled achievement 205. Invalid address 100000") != NULL);
    CHECK(strstr(buf, "ra: rcheevos: Disabled achievement 204. Invalid address 2A50F1") != NULL);
    CHECK(strstr(buf, "Disabled achievement 203") == NULL);
    CHECK(strstr(buf, "ra: the disc's RetroAchievements hash: " HASH) != NULL);
    /* the backend a queue's first request went through, named once */
    CHECK(strstr(buf, "net: the first request (to retroachievements.org) goes out through "
                      "test-fake\n") != NULL);
    /* a backend that did not open: said, and tried again */
    CHECK(strstr(buf, "net: no HTTPS on this system (the test's backend did not open (0 "
                      "more))") != NULL);
    CHECK(strstr(buf, "ra: the network layer did not open (the line above says why; ") != NULL);
    CHECK(strstr(buf, "ra: the account is kept; the queue is tried again in ") != NULL);
    for (line = strtok(buf, "\n"); line != NULL; line = strtok(NULL, "\n")) {
        if (strstr(line, "Tester") != NULL) {
            if (strcmp(line, "ra: signed in as Tester") == 0) {
                signed_in++;
            } else {
                printf("ra_host_test: FAIL: the user named outside the sign-in line: %s\n", line);
                g_fail++;
            }
        }
    }
    CHECK(signed_in >= 5);
}

/* the set's achievements for Options > Achievements: none before the
   set, the three after it with the server's texts and points, locked; an
   unlock shows at the next vsync; past the end nothing; signed out none */
static const IcoRaHostAch *ach_by_id(unsigned id, IcoRaHostAch *out)
{
    unsigned i;

    for (i = 0; i < ico_ra_host_achievement_count(); i++) {
        if (ico_ra_host_achievement(i, out) && out->id == id) {
            return out;
        }
    }
    return NULL;
}

/* the copy's count and each entry's id and state, on a failure */
static int ach_list_is(unsigned want, int line)
{
    const unsigned n = ico_ra_host_achievement_count();
    IcoRaHostAch a;
    unsigned i;

    if (n == want) {
        return 1;
    }
    printf("ra_host_test: line %d: %u achievements in the copy, wanted %u:", line, n, want);
    for (i = 0; i < n; i++) {
        if (ico_ra_host_achievement(i, &a)) {
            printf(" %u/%d", a.id, (int)a.state);
        }
    }
    printf(" (id/state: 0 locked, 1 unlocked, 2 not checked)\n");
    return 0;
}

/* the set's achievements for Options > Achievements: none before the set;
   then all five of the fake set's (rc_client's core list), the server's
   texts and points, 205 not checked from the load (its address is never
   served), 204 not checked from the first frame (its short read), the rest
   locked; an unlock shows at the next vsync; past the end nothing; signed
   out none */
static void snapshot_list(void)
{
    IcoRaHostAch a;

    start(&k_fake);
    CHECK(ico_ra_host_achievement_count() == 0);
    ico_ra_host_sign_in("Tester", PASSWORD);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    UNTIL(st.game == ICO_RA_GAME_READY);
    tick();
    CHECK(ach_list_is(status().total, __LINE__) && status().total == 5);
    CHECK(ach_by_id(201, &a) != NULL && strcmp(a.title, "Story flag") == 0 &&
          strcmp(a.description, "Raise the story flag") == 0 && a.points == 5 &&
          a.state == ICO_RA_HOST_ACH_LOCKED);
    CHECK(ach_by_id(202, &a) != NULL && strcmp(a.title, "Ten frames") == 0 &&
          a.state == ICO_RA_HOST_ACH_LOCKED);
    CHECK(ach_by_id(203, &a) != NULL && a.state == ICO_RA_HOST_ACH_LOCKED);
    CHECK(ach_by_id(205, &a) != NULL && a.state == ICO_RA_HOST_ACH_UNSUPPORTED);
    CHECK(ico_ra_host_achievement(5, &a) == 0 && a.id == 0 && a.title[0] == '\0');
    CHECK(ico_ra_host_achievement(0, NULL) == 0);
    /* an unlock: unlocked at the next vsync, the others still locked; 204
       not checked once a frame has read it */
    ticks(2);
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
    ticks(2);
    UNTIL(st.unlocked == 1);
    tick();
    CHECK(ach_by_id(201, &a) != NULL && a.state == ICO_RA_HOST_ACH_UNLOCKED);
    CHECK(ach_by_id(202, &a) != NULL && a.state == ICO_RA_HOST_ACH_LOCKED);
    CHECK(ach_by_id(204, &a) != NULL && a.state == ICO_RA_HOST_ACH_UNSUPPORTED);
    CHECK(ach_list_is(5, __LINE__));
    /* signed out: none */
    ico_ra_host_sign_out();
    CHECK(ach_list_is(0, __LINE__));
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_shutdown();
    CHECK(ach_list_is(0, __LINE__));
}

/* the merged rows: one per row of the port's list, in its order, signed
   out too (the port's texts, not signed in); signed in with the set: the
   server's texts and points for an id the set has, RetroAchievements'
   state beside the port's own mark, an id rc_client does not check (205)
   and one the set has not (999) not checked; the unlock's notice carries
   its id; signed out again: not signed in */
static int row_is(unsigned i, unsigned id, IcoRaHostRowRa ra, int server, int line)
{
    IcoRaHostRow r;

    if (ico_ra_host_row(i, &r) && r.ra_id == id && r.ra == ra && r.text_from_server == server) {
        return 1;
    }
    printf("ra_host_test: line %d: row %u is id %u, RetroAchievements %d, server text %d; wanted "
           "%u, %d, %d\n",
           line, i, r.ra_id, (int)r.ra, r.text_from_server, id, (int)ra, server);
    return 0;
}

static void merged_rows(void)
{
    IcoRaHostRow r;

    s_local_n = 3;
    start(&k_fake);
    CHECK(ico_ra_host_row_count() == 3);
    CHECK(row_is(0, 201, ICO_RA_HOST_ROW_NOT_SIGNED_IN, 0, __LINE__));
    CHECK(row_is(2, 999, ICO_RA_HOST_ROW_NOT_SIGNED_IN, 0, __LINE__));
    CHECK(ico_ra_host_row(0, &r) && strcmp(r.title, "Port title 201") == 0 &&
          strcmp(r.description, "Port text 201") == 0 && r.points == 5 && r.local_unlocked &&
          r.local_time == 1759665600LL && r.local_play_secs == 754 && r.local_from_account);
    CHECK(ico_ra_host_row(1, &r) && !r.local_unlocked && r.local_time == 0);
    CHECK(ico_ra_host_row(3, &r) == 0 && r.ra_id == 0 && ico_ra_host_row(0, NULL) == 0);
    ico_ra_host_sign_in("Tester", PASSWORD);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    UNTIL(st.game == ICO_RA_GAME_READY);
    tick();
    CHECK(row_is(0, 201, ICO_RA_HOST_ROW_LOCKED, 1, __LINE__));
    CHECK(row_is(1, 205, ICO_RA_HOST_ROW_NOT_CHECKED, 1, __LINE__));
    CHECK(row_is(2, 999, ICO_RA_HOST_ROW_NOT_CHECKED, 0, __LINE__));
    CHECK(ico_ra_host_row(0, &r) && strcmp(r.title, "Story flag") == 0 && r.points == 5 &&
          r.local_unlocked);
    CHECK(ico_ra_host_row(2, &r) && strcmp(r.title, "Port title 999") == 0 && r.points == 7);
    ticks(2);
    s_notices = 0;
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
    ticks(2);
    UNTIL(st.unlocked == 1);
    tick();
    CHECK(s_notices == 1 && s_notice_id == 201);
    CHECK(row_is(0, 201, ICO_RA_HOST_ROW_UNLOCKED, 1, __LINE__));
    ico_ra_host_sign_out();
    tick();
    CHECK(row_is(0, 201, ICO_RA_HOST_ROW_NOT_SIGNED_IN, 0, __LINE__));
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_shutdown();
    s_local_n = 0;
}

/* the owner's rule, the host's side: at the set's load the account's
   unlocks (casual and another client's hardcore) go to the port's list
   once, with the account's times, and no notice; a later unlock comes as
   one notice with its id; the account's unlocks show unlocked in the rows;
   another load (a second sign-in) hands them again (the list adds, never
   removes); the host never awards from the port's side (the fake counts
   every award request: only the set's own trigger's) */
static void carried_over(void)
{
    s_session = k_session_two;
    s_carry_calls = 0;
    s_carry_n = 0;
    s_notices = 0;
    s_local_n = 0;
    start(&k_fake);
    ico_ra_host_sign_in("Tester", PASSWORD);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    UNTIL(st.game == ICO_RA_GAME_READY);
    tick();
    tick();
    CHECK(s_carry_calls == 1 && s_carry_n == 2 && s_notices == 0 && status().unlocked == 2);
    CHECK(s_carry_n == 2 &&
          ((s_carry_ids[0] == 202 && s_carry_ids[1] == 203 && s_carry_times[0] == 1759665600LL &&
            s_carry_times[1] == 1759665700LL) ||
           (s_carry_ids[0] == 203 && s_carry_ids[1] == 202 && s_carry_times[0] == 1759665700LL &&
            s_carry_times[1] == 1759665600LL)));
    /* an unlock now: one notice, not handed over as a carry */
    ticks(2);
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 1;
    ticks(2);
    UNTIL(st.unlocked == 3); /* 202 and 203 from the session, 201 now */
    tick();
    CHECK(s_notices == 1 && s_notice_id == 201 && s_carry_calls == 1);
    /* signed in again: the set's load hands the account's over again */
    ico_ra_host_sign_out();
    tick();
    s_gflags[STORY_BYTE - GFLAGS_ADDR] = 0;
    ico_ra_host_sign_in("Tester", PASSWORD);
    UNTIL(st.state == ICO_RA_HOST_SIGNED_IN);
    UNTIL(st.game == ICO_RA_GAME_READY);
    tick();
    tick();
    CHECK(s_carry_calls == 2 && s_carry_n == 2);
    ico_ra_host_shutdown();
    s_session = k_session;
}

#ifndef _WIN32
/* The cases run in a child of this process, which shows the end of their
   log when the child does not end with 0.  stderr is that log (main), and a
   sanitizer build writes its report there too (AddressSanitizer, its leak
   check after main has returned, the undefined behaviour checks: all to
   descriptor 2), so without this ctest showed the cases' lines on stdout,
   "Failed", and not a word of why.  1 in the parent with its exit code in
   *code; 0 in the child, and where no child could be made (the cases then
   run here as they did). */
#define LOG_SHOWN 65536L

static int watch_cases(const char *log, int *code)
{
    static char tail[LOG_SHOWN + 1];
    int st = 0;
    pid_t pid;
    FILE *f;
    size_t n = 0;

    pid = fork();
    if (pid <= 0) {
        return 0;
    }
    while (waitpid(pid, &st, 0) < 0) {
        if (errno != EINTR) {
            printf("ra_host_test: the cases' process could not be waited for\n");
            *code = 1;
            return 1;
        }
    }
    *code = 0;
    if (WIFEXITED(st) && WEXITSTATUS(st) == 0) {
        return 1;
    }
    *code = 1;
    if (WIFSIGNALED(st)) {
        printf("ra_host_test: the cases' process was ended by signal %d", WTERMSIG(st));
    } else {
        printf("ra_host_test: the cases' process ended with %d", WEXITSTATUS(st));
    }
    f = ico_fopen(log, "rb");
    if (f != NULL) {
        long size;

        fseek(f, 0, SEEK_END);
        size = ftell(f);
        fseek(f, size > LOG_SHOWN ? size - LOG_SHOWN : 0, SEEK_SET);
        n = fread(tail, 1, (size_t)LOG_SHOWN, f);
        fclose(f);
    }
    tail[n] = '\0';
    printf("; its log (%s), the last %u bytes:\n%s\n", log, (unsigned)n, tail);
    return 1;
}
#endif

int main(int argc, char **argv)
{
    char log[700];

    if (argc < 2) {
        printf("usage: ra_host_test <folder>\n");
        return 2;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    /* not "<folder>/ra_host_test": in the build folder that is this
       program's own file */
    snprintf(s_dir, sizeof(s_dir), "%s/ra_host_test.d", argv[1]);
    snprintf(log, sizeof(log), "%s/log.txt", s_dir);
#ifndef _WIN32
    {
        int code = 0;

        if (watch_cases(log, &code)) {
            return code;
        }
    }
#endif
    s_m = ico_mutex_create();
    (void)ico_remove_tree(s_dir);
    if (ico_mkdir(s_dir) != 0 || ico_ra_account_path(s_path, sizeof(s_path), s_dir) != 0) {
        printf("ra_host_test: cannot make %s\n", s_dir);
        return 1;
    }
    if (freopen(log, "w", stderr) == NULL) {
        printf("ra_host_test: cannot write %s\n", log);
        return 1;
    }
    setvbuf(stderr, NULL, _IONBF, 0);

    {
        /* each case's time on stdout: the test waits on nothing but the
           fake backend's worker (1 ms steps) and the account file's syncs
           (three writes, each an fsync of the file and of its folder) */
        static const struct {
            const char *name;
            void (*run)(void);
        } k_cases[] = {
            {"unavailable", unavailable},
            {"signed_out_sends_nothing", signed_out_sends_nothing},
            {"password_session", password_session},
            {"progress_absent_then_present", progress_absent_then_present},
            {"state_file_round_trip", state_file_round_trip},
            {"unknown_disc", unknown_disc},
            {"kept_token", kept_token},
            {"token_no_answer", token_no_answer},
            {"kept_open_fails", kept_open_fails},
            {"token_refused", token_refused},
            {"sign_in_open_fails", sign_in_open_fails},
            {"shutdown_in_flight", shutdown_in_flight},
            {"shutdown_as_set_answers", shutdown_as_set_answers},
            {"snapshot_list", snapshot_list},
            {"merged_rows", merged_rows},
            {"carried_over", carried_over},
        };

        size_t i;

        for (i = 0; i < sizeof(k_cases) / sizeof(k_cases[0]); i++) {
            const double t0 = ico_thread_now_ms();

            k_cases[i].run();
            printf("ra_host_test: %s: %.0f ms\n", k_cases[i].name, ico_thread_now_ms() - t0);
        }
    }
    fflush(stderr);
    check_log(log);

    if (g_fail != 0) {
        printf("ra_host_test: %d failed (the log: %s)\n", g_fail, log);
        return 1;
    }
    printf("ra_host_test: %d requests at the fake backend (sign-ins %d with a password, %d with "
           "the token; sets %d; unlocks %d), %d notices; signed out: no queue, no request\n",
           B.performed, B.pw_logins, B.token_logins, B.sets,
           B.awards[1] + B.awards[2] + B.awards[3] + B.awards[4] + B.awards[5], s_notices);
    return 0;
}
