/*
 * port/ra/ra_host.c
 *
 * RetroAchievements in the running game (ra_host.h, ra_host_port.h,
 * docs/port/RA.md "In the running game"): the account's state, the queue
 * and the client's lifetime, the set's load, the frames, the unlock
 * notices and the progress in save states.  One thread (ra_host_port.h).
 */
#include "ra_host.h"
#include "ra_host_port.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ico_thread.h"
#include "net.h"
#include "net_backend.h"
#include "ra_account.h"
#include "ra_net.h"

/* the block's header (ICO_RA_HOST_PROGRESS_BYTES in all) */
#define BLOCK_MAGIC "ICORAPR1"
#define BLOCK_HEAD 64u /* magic 8, game id 4, bytes 4, hash 33, the rest 0 */
#define BLOCK_DATA (ICO_RA_HOST_PROGRESS_BYTES - BLOCK_HEAD)

typedef struct Notice {
    unsigned int id; /* the achievement's */
    char title[128];
    char body[384];
} Notice;

static struct {
    int started;
    IcoRaHostEnv env;
    char dir[1024], version[64], platform[64];
    char path[1100]; /* the account's file */
    const IcoNetBackend *backend;

    IcoNet *net;
    IcoRa *ra;
    int closing;  /* the session is being torn down: its callbacks are void */
    int drop_due; /* tear the session down at the next safe point */

    IcoRaHostState state;
    IcoRaHostGame game;
    char user[ICO_RA_HOST_USER_MAX];
    char message[ICO_RA_HOST_MESSAGE_MAX];
    int unavailable; /* this build has no backend (net_stub.c): for the run */
    int open_failed; /* the backend did not open: the next sign-in tries again */

    IcoRaAccount kept; /* the kept account while its sign-in is retried */
    int by_token;      /* the sign-in in flight uses the kept token */
    int retry;         /* 1 sign-in, 2 the set's load */
    double retry_at;

    int hash_done, hash_ok;
    char hash[33];

    int have_tick;
    unsigned int last_main, last_vsync;
    int reset_due; /* a checkpoint load: the conditions start over */
    int held;      /* frames held: the port's achievements are suspended */
    int waiting;   /* an unlock waits for the server */
    int block_too_big_said;
    int carry_due; /* the set was loaded: carry the account's unlocks over */

    Notice notices[ICO_RA_HOST_NOTICES];
    int notice_n;
} H;

static unsigned char s_block[ICO_RA_HOST_PROGRESS_BYTES];

/* --- small helpers ----------------------------------------------------------- */

static double now_ms(void)
{
    return H.env.now_ms != NULL ? H.env.now_ms() : ico_thread_now_ms();
}

/* src into dst (n bytes with the end), cut at a whole UTF-8 character, the
   control characters dropped */
static void put_text(char *dst, size_t n, const char *src)
{
    size_t o = 0, i = 0;

    if (n == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    while (src[i] != '\0') {
        const unsigned char c = (unsigned char)src[i];
        size_t len = 1, k;

        if (c >= 0xF0) {
            len = 4;
        } else if (c >= 0xE0) {
            len = 3;
        } else if (c >= 0xC0) {
            len = 2;
        }
        for (k = 1; k < len; k++) {
            if (((unsigned char)src[i + k] & 0xC0) != 0x80) {
                len = 1; /* a broken sequence: one byte, dropped below */
                break;
            }
        }
        if (len == 1 && (c < 0x20 || c == 0x7F || c >= 0x80)) {
            i++;
            continue;
        }
        if (o + len + 1 > n) {
            break;
        }
        memcpy(dst + o, src + i, len);
        o += len;
        i += len;
    }
    dst[o] = '\0';
}

static void set_message(const char *text)
{
    put_text(H.message, sizeof(H.message), text);
}

static int retry_minutes(void)
{
    return (int)(ICO_RA_HOST_RETRY_MS / 60000.0 + 0.5);
}

/* --- the session: the queue and the client ------------------------------------ */

static void drop_session(void)
{
    if (H.net == NULL && H.ra == NULL) {
        return;
    }
    H.closing = 1;
    /* the queue first: it answers every open request while rc_client is
       there to take the answer (ra_net.h) */
    ico_net_destroy(H.net);
    ico_ra_destroy(H.ra);
    H.net = NULL;
    H.ra = NULL;
    H.closing = 0;
    H.drop_due = 0;
    H.retry = 0;
    H.waiting = 0;
    H.have_tick = 0;
    H.reset_due = 0;
}

static void on_event(void *user, const IcoRaEvent *ev);

/* the queue and the client; 0, or -1 (FAILED set, nothing made).  A
   backend that did not open is not final: the next sign-in (or the kept
   account's retry) makes the queue again, so a failure that passes needs
   no restart; only a build without a backend is UNAVAILABLE for the run. */
static int open_session(void)
{
    IcoRaHost host;
    char os[64];

    if (H.ra != NULL) {
        return 0;
    }
    H.net = ico_net_create_with(H.backend);
    if (H.net == NULL || !ico_net_available(H.net)) {
        ico_net_destroy(H.net);
        H.net = NULL;
        H.open_failed++;
        H.state = ICO_RA_HOST_FAILED;
        H.game = ICO_RA_GAME_NONE;
        H.user[0] = '\0';
        set_message("No secure connection could be opened. Try signing in again.");
        fprintf(stderr,
                "ra: the network layer did not open (the line above says why; %d time%s this "
                "run); nothing is sent; the next sign-in tries again\n",
                H.open_failed, H.open_failed == 1 ? "" : "s");
        return -1;
    }
    ico_os_text(os, sizeof(os), H.platform);
    memset(&host, 0, sizeof(host));
    host.peek = H.env.peek;
    host.send = ico_ra_net_send;
    host.send_user = H.net;
    host.event = on_event;
    host.version = H.version;
    host.os = os;
    H.ra = ico_ra_create(&host);
    if (H.ra == NULL) {
        ico_net_destroy(H.net);
        H.net = NULL;
        H.state = ICO_RA_HOST_FAILED;
        set_message("RetroAchievements could not start (out of memory).");
        fprintf(stderr, "ra: the client could not be made (out of memory)\n");
        return -1;
    }
    if (H.env.log_all) {
        ico_ra_log_all(H.ra);
    }
    H.have_tick = 0;
    return 0;
}

/* --- sign-in -------------------------------------------------------------------- */

static void on_login(void *user, int ok, const char *error)
{
    const int end = ico_ra_login_end(H.ra);

    (void)user;
    if (H.closing || H.ra == NULL) {
        return;
    }
    if (ok) {
        IcoRaAccount a;
        char why[160];

        H.state = ICO_RA_HOST_SIGNED_IN;
        put_text(H.user, sizeof(H.user), ico_ra_user_name(H.ra));
        set_message("");
        H.retry = 0;
        memset(&a, 0, sizeof(a));
        snprintf(a.user, sizeof(a.user), "%s", ico_ra_user_name(H.ra));
        snprintf(a.token, sizeof(a.token), "%s",
                 ico_ra_user_token(H.ra) != NULL ? ico_ra_user_token(H.ra) : "");
        if (!H.by_token || strcmp(a.token, H.kept.token) != 0 || strcmp(a.user, H.kept.user) != 0) {
            if (ico_ra_account_write(H.path, &a, why, sizeof(why)) == 0) {
                fprintf(stderr, "ra: the account is kept in %s (the user name and the token)\n",
                        H.path);
            } else {
                fprintf(stderr,
                        "ra: the account could not be kept in %s: %s; signed in for this "
                        "session only\n",
                        H.path, why);
                set_message("Signed in for this session only: the account could not be saved.");
            }
        }
        memset(&a, 0, sizeof(a));
        memset(&H.kept, 0, sizeof(H.kept));
        return;
    }
    if (end == ICO_RA_END_REFUSED) {
        if (H.by_token) {
            /* the kept token is no longer accepted: forget it */
            const int gone = ico_ra_account_remove(H.path) == 0;

            fprintf(stderr,
                    "ra: RetroAchievements refused the kept sign-in (%s); the account's file %s; "
                    "signed out\n",
                    error != NULL ? error : "refused",
                    gone ? "was deleted" : "could not be deleted");
            H.state = ICO_RA_HOST_SIGNED_OUT;
            H.user[0] = '\0';
            set_message(error != NULL ? error : "The kept sign-in was refused.");
        } else {
            H.state = ICO_RA_HOST_FAILED;
            H.user[0] = '\0';
            set_message(error != NULL ? error : "The sign-in was refused.");
        }
        memset(&H.kept, 0, sizeof(H.kept));
        H.drop_due = 1;
        return;
    }
    if (H.by_token) {
        /* no answer, or the server in trouble: the file stays, tried again */
        char text[ICO_RA_HOST_MESSAGE_MAX];

        snprintf(text, sizeof(text),
                 "No answer from RetroAchievements; trying again in %d minutes.", retry_minutes());
        H.state = ICO_RA_HOST_FAILED;
        H.user[0] = '\0';
        set_message(text);
        H.retry = 1;
        H.retry_at = now_ms() + ICO_RA_HOST_RETRY_MS;
        fprintf(stderr,
                "ra: the kept sign-in got no answer (%s); the account is kept and tried "
                "again in %d minutes\n",
                error != NULL ? error : "no answer", retry_minutes());
        return;
    }
    H.state = ICO_RA_HOST_FAILED;
    H.user[0] = '\0';
    set_message(end == ICO_RA_END_NO_ANSWER ? "No answer from RetroAchievements; check the "
                                              "connection and try again."
                : error != NULL             ? error
                                            : "The sign-in failed.");
    H.drop_due = 1;
}

/* the kept account's queue did not open: the file stays, tried again
   after ICO_RA_HOST_RETRY_MS (or at a sign-in) */
static void open_retry_later(void)
{
    char text[ICO_RA_HOST_MESSAGE_MAX];

    snprintf(text, sizeof(text),
             "No secure connection could be opened; trying again in %d minutes.", retry_minutes());
    set_message(text);
    H.retry = 1;
    H.retry_at = now_ms() + ICO_RA_HOST_RETRY_MS;
    fprintf(stderr, "ra: the account is kept; the queue is tried again in %d minutes\n",
            retry_minutes());
}

static void token_sign_in(void)
{
    H.by_token = 1;
    H.state = ICO_RA_HOST_SIGNING_IN;
    put_text(H.user, sizeof(H.user), H.kept.user);
    set_message("");
    fprintf(stderr, "ra: signing in with the kept account\n");
    (void)ico_ra_login_token(H.ra, H.kept.user, H.kept.token, on_login, NULL);
}

void ico_ra_host_sign_in(const char *user, const char *password)
{
    if (!H.started || H.state == ICO_RA_HOST_UNAVAILABLE || H.state == ICO_RA_HOST_SIGNING_IN) {
        return;
    }
    if (user == NULL || user[0] == '\0' || password == NULL || password[0] == '\0') {
        H.state = ICO_RA_HOST_FAILED;
        H.user[0] = '\0';
        set_message("Enter the user name and the password.");
        return;
    }
    /* a new sign-in replaces whatever session there was (and a kept
       account's retry) */
    drop_session();
    memset(&H.kept, 0, sizeof(H.kept));
    H.retry = 0;
    H.game = ICO_RA_GAME_NONE;
    if (open_session() != 0) {
        return;
    }
    H.by_token = 0;
    H.state = ICO_RA_HOST_SIGNING_IN;
    put_text(H.user, sizeof(H.user), user);
    set_message("");
    fprintf(stderr, "ra: signing in with a password (used for this request only, never kept)\n");
    /* the request is built and handed to the queue (which copies it) inside
       this call; nothing here keeps the password */
    (void)ico_ra_login_password(H.ra, user, password, on_login, NULL);
}

void ico_ra_host_sign_out(void)
{
    int gone;

    if (!H.started) {
        return;
    }
    drop_session();
    gone = ico_ra_account_remove(H.path) == 0;
    memset(&H.kept, 0, sizeof(H.kept));
    H.retry = 0;
    H.notice_n = 0;
    H.game = ICO_RA_GAME_NONE;
    H.user[0] = '\0';
    set_message("");
    H.state = H.unavailable ? ICO_RA_HOST_UNAVAILABLE : ICO_RA_HOST_SIGNED_OUT;
    fprintf(stderr, "ra: signed out; the account's file %s; nothing more is sent\n",
            gone ? "is deleted" : "could not be deleted");
}

/* --- the set ------------------------------------------------------------------------ */

/* one line: every address the loaded set reads, the bytes a frame reads
   there, and whether the port serves them (ico_ra_set_address) */
#define ADDRESS_TEXT 32 /* ", 0x0028FE74 4 B not served" and its end */

static void log_addresses(void)
{
    const unsigned int n = ico_ra_set_addresses(H.ra);
    const unsigned int listed = n < ICO_RA_SET_ADDRESSES_MAX ? n : ICO_RA_SET_ADDRESSES_MAX;
    const size_t size = 256 + (size_t)listed * ADDRESS_TEXT;
    char *line = (char *)malloc(size);
    unsigned int i, served = 0;
    size_t at;
    int k;

    for (i = 0; i < listed; i++) {
        int ok = 0;

        if (ico_ra_set_address(H.ra, i, NULL, NULL, &ok) == 0 && ok) {
            served++;
        }
    }
    if (line == NULL) {
        fprintf(stderr, "ra: the set reads %u address%s, the port serves %u of them\n", n,
                n == 1 ? "" : "es", served);
        return;
    }
    k = snprintf(line, size,
                 "ra: the set reads %u address%s, the port serves %u of them%s (each with the "
                 "bytes a frame reads; one not served switches its achievements off):",
                 n, n == 1 ? "" : "es", served, n > listed ? " (the first listed)" : "");
    at = k > 0 ? (size_t)k : 0;
    for (i = 0; i < listed && at + ADDRESS_TEXT < size; i++) {
        unsigned int addr = 0, bytes = 0;
        int ok = 0;

        (void)ico_ra_set_address(H.ra, i, &addr, &bytes, &ok);
        k = snprintf(line + at, size - at, "%s 0x%08X %u B%s", i == 0 ? "" : ",", addr, bytes,
                     ok ? "" : " not served");
        at += k > 0 ? (size_t)k : 0;
    }
    fprintf(stderr, "%s\n", line);
    free(line);
}

static void on_load(void *user, int ok, const char *error)
{
    const int end = ico_ra_load_end(H.ra);

    (void)user;
    if (H.closing || H.ra == NULL) {
        return;
    }
    if (ok) {
        unsigned int unlocked = 0, total = 0, active = 0, off = 0;

        H.game = ICO_RA_GAME_READY;
        H.carry_due = 1; /* the account's unlocks into the port's list (carry_over) */
        set_message("");
        H.retry = 0;
        ico_ra_game_counts(H.ra, &unlocked, &total);
        ico_ra_achievement_states(H.ra, &active, NULL, &off);
        fprintf(stderr,
                "ra: the set is checked as the game runs: %u achievements, %u unlocked by "
                "this account; %u checked, %u switched off (an address the port does not "
                "serve, or a condition rcheevos cannot read)\n",
                total, unlocked, active, off);
        log_addresses();
        return;
    }
    if (end == ICO_RA_END_UNKNOWN_GAME) {
        H.game = ICO_RA_GAME_UNKNOWN;
        set_message("RetroAchievements has no achievements for this disc.");
        fprintf(stderr,
                "ra: RetroAchievements knows no set for this disc (hash %s): nothing is "
                "checked\n",
                H.hash);
        return;
    }
    {
        char text[ICO_RA_HOST_MESSAGE_MAX];

        snprintf(text, sizeof(text),
                 "The achievements could not be fetched (%s); trying again in %d "
                 "minutes.",
                 end == ICO_RA_END_NO_ANSWER ? "no answer" : (error != NULL ? error : "failed"),
                 retry_minutes());
        H.game = ICO_RA_GAME_FAILED;
        set_message(text);
        H.retry = 2;
        H.retry_at = now_ms() + ICO_RA_HOST_RETRY_MS;
        fprintf(stderr, "ra: the set was not fetched (%s); tried again in %d minutes\n",
                error != NULL ? error : "failed", retry_minutes());
    }
}

static void begin_load(void)
{
    if (!H.hash_done) {
        char why[160];

        H.hash_done = 1;
        why[0] = '\0';
        H.hash_ok = H.env.disc_hash != NULL && H.env.disc_hash(H.hash, why, sizeof(why)) == 0 &&
                    strlen(H.hash) == 32;
        if (H.hash_ok) {
            fprintf(stderr, "ra: the disc's RetroAchievements hash: %s\n", H.hash);
        } else {
            H.hash[0] = '\0';
            fprintf(stderr, "ra: the disc's RetroAchievements hash could not be worked out: %s\n",
                    why[0] != '\0' ? why : "no disc");
        }
    }
    if (!H.hash_ok) {
        H.game = ICO_RA_GAME_FAILED;
        set_message("This disc could not be identified for RetroAchievements.");
        return;
    }
    H.game = ICO_RA_GAME_LOADING;
    (void)ico_ra_load_game(H.ra, H.hash, on_load, NULL);
}

/* --- the account's unlocks into the port's list ---------------------------------------
   The owner's rule: what RetroAchievements has unlocked for the signed-in
   account (either mode) is unlocked in the port's list too, with the
   account's time, no popup (it was earned before).  One way: the port's
   own unlocks never ask RetroAchievements for anything. */
static void carry_over(void)
{
    static IcoRaAchView view[ICO_RA_HOST_ACH_MAX];
    static unsigned ids[ICO_RA_HOST_ACH_MAX];
    static long long times[ICO_RA_HOST_ACH_MAX];
    unsigned n, k = 0;

    if (H.env.account_unlocks == NULL || H.ra == NULL || H.game != ICO_RA_GAME_READY) {
        return;
    }
    n = ico_ra_achievements(H.ra, view, ICO_RA_HOST_ACH_MAX);
    for (unsigned i = 0; i < n; i++) {
        if (view[i].state == ICO_RA_ACH_UNLOCKED) {
            ids[k] = view[i].id;
            times[k] = view[i].unlock_time;
            k++;
        }
    }
    H.env.account_unlocks(ids, times, k);
}

/* --- events and notices --------------------------------------------------------------- */

static void queue_notice(unsigned int id, const char *title, const char *body)
{
    Notice *n;

    if (H.notice_n == ICO_RA_HOST_NOTICES) {
        fprintf(stderr, "ra: %d unlock notices wait already; this one is not shown: %s\n",
                ICO_RA_HOST_NOTICES, title != NULL ? title : "");
        return;
    }
    n = &H.notices[H.notice_n++];
    n->id = id;
    put_text(n->title, sizeof(n->title), title);
    put_text(n->body, sizeof(n->body), body);
}

static void pump_notices(void)
{
    while (H.notice_n > 0 && H.env.notice != NULL) {
        if (H.env.notice(H.notices[0].id, H.notices[0].title, H.notices[0].body) != 0) {
            return; /* the popup queue is full: the next vsync */
        }
        memmove(H.notices, H.notices + 1, (size_t)(H.notice_n - 1) * sizeof(H.notices[0]));
        H.notice_n--;
    }
}

static void on_event(void *user, const IcoRaEvent *ev)
{
    (void)user;
    if (H.closing) {
        return;
    }
    switch (ev->kind) {
    case ICO_RA_EV_UNLOCK:
        queue_notice(ev->id, ev->title, ev->description);
        break;
    case ICO_RA_EV_DISCONNECTED:
        H.waiting = 1;
        set_message("An unlock is waiting for RetroAchievements' answer; it is sent again until "
                    "the server takes it.");
        break;
    case ICO_RA_EV_RECONNECTED:
        if (H.waiting) {
            H.waiting = 0;
            set_message("");
        }
        break;
    default:
        break; /* the wrapper logged it */
    }
}

/* --- the start, the vsync, the end ------------------------------------------------------- */

void ico_ra_host_start(const IcoRaHostEnv *env)
{
    char why[160];
    int r;

    if (H.started || env == NULL) {
        return;
    }
    memset(&H, 0, sizeof(H));
    H.started = 1;
    H.env = *env;
    snprintf(H.dir, sizeof(H.dir), "%s", env->dir != NULL ? env->dir : "");
    snprintf(H.version, sizeof(H.version), "%s", env->version != NULL ? env->version : "");
    snprintf(H.platform, sizeof(H.platform), "%s", env->platform != NULL ? env->platform : "");
    H.env.dir = H.dir;
    H.env.version = H.version;
    H.env.platform = H.platform;
    H.backend = env->backend != NULL ? env->backend : ico_net_platform_backend();
    if (ico_ra_account_path(H.path, sizeof(H.path), H.dir) != 0) {
        H.path[0] = '\0';
    }
    if (H.backend == NULL || strcmp(H.backend->name, "none") == 0) {
        H.unavailable = 1;
        H.state = ICO_RA_HOST_UNAVAILABLE;
        set_message("RetroAchievements is not available on this system yet.");
        fprintf(stderr, "ra: unavailable on this system (this build has no HTTPS backend); "
                        "nothing is sent\n");
        return;
    }
    r = H.path[0] != '\0' ? ico_ra_account_read(H.path, &H.kept, why, sizeof(why)) : 1;
    if (r != 0) {
        H.state = ICO_RA_HOST_SIGNED_OUT;
        if (r < 0) {
            fprintf(stderr, "ra: the account's file %s is not used: %s; signed out\n", H.path, why);
        } else {
            fprintf(stderr, "ra: signed out (no account kept); nothing is sent\n");
        }
        memset(&H.kept, 0, sizeof(H.kept));
        return;
    }
    if (open_session() != 0) {
        /* the file is kept and the kept sign-in tried again later, as for
           no answer */
        open_retry_later();
        return;
    }
    token_sign_in();
}

/* the frames for this vsync: at a new Main tick, one per vsync since the
   tick before (at most ICO_RA_HOST_TICK_FRAMES_MAX), else the idle work */
static void run_frames(unsigned int main_ticks, unsigned int vsyncs)
{
    if (!H.have_tick) {
        H.have_tick = 1;
        H.last_main = main_ticks;
        H.last_vsync = vsyncs;
        ico_ra_idle(H.ra);
        return;
    }
    if (main_ticks != H.last_main) {
        unsigned int frames = vsyncs - H.last_vsync;
        unsigned int i;
        const int held = H.env.suspended != NULL && H.env.suspended();

        if (held != H.held) {
            H.held = held;
            fprintf(stderr, "ra: %s\n",
                    held ? "frames held while the port's achievements are suspended (developer "
                           "mode, a jump to a stage, the model viewer, the Extras credits, an "
                           "Unused content room or a cheat-like variant)"
                         : "frames run again");
        }
        if (held) {
            H.last_main = main_ticks;
            H.last_vsync = vsyncs;
            ico_ra_idle(H.ra);
            return;
        }

        if (frames < 1) {
            frames = 1;
        } else if (frames > ICO_RA_HOST_TICK_FRAMES_MAX) {
            frames = ICO_RA_HOST_TICK_FRAMES_MAX;
        }
        H.last_main = main_ticks;
        H.last_vsync = vsyncs;
        for (i = 0; i < frames && H.ra != NULL && !H.drop_due; i++) {
            ico_ra_frame(H.ra);
        }
        return;
    }
    ico_ra_idle(H.ra);
}

void ico_ra_host_vsync(unsigned int main_ticks, unsigned int vsyncs)
{
    if (!H.started) {
        return;
    }
    if (H.drop_due) {
        drop_session();
    }
    if (H.ra == NULL && H.retry == 1 && now_ms() >= H.retry_at && H.kept.token[0] != '\0') {
        /* the kept account's queue did not open at start: again */
        H.retry = 0;
        if (open_session() == 0) {
            token_sign_in();
        } else {
            open_retry_later();
        }
    }
    if (H.ra == NULL) {
        pump_notices();
        return; /* signed out or unavailable: nothing runs, nothing is sent */
    }
    (void)ico_net_pump(H.net);
    if (H.drop_due) {
        drop_session();
        return;
    }
    if (H.reset_due) {
        H.reset_due = 0;
        if (H.game == ICO_RA_GAME_READY) {
            (void)ico_ra_progress_load(H.ra, NULL, 0);
            fprintf(stderr, "ra: a state loaded from its checkpoint: the set's conditions start "
                            "over\n");
        }
    }
    run_frames(main_ticks, vsyncs);
    if (H.drop_due) {
        drop_session();
        return;
    }
    if (H.retry != 0 && now_ms() >= H.retry_at) {
        const int what = H.retry;

        H.retry = 0;
        if (what == 1 && H.kept.token[0] != '\0') {
            token_sign_in();
        } else if (what == 2 && H.state == ICO_RA_HOST_SIGNED_IN) {
            H.game = ICO_RA_GAME_NONE;
        }
    }
    if (H.state == ICO_RA_HOST_SIGNED_IN && H.game == ICO_RA_GAME_NONE) {
        begin_load();
    }
    if (H.carry_due) {
        H.carry_due = 0;
        carry_over();
    }
    pump_notices();
}

void ico_ra_host_shutdown(void)
{
    if (!H.started) {
        return;
    }
    drop_session();
    memset(&H.kept, 0, sizeof(H.kept));
    H.notice_n = 0;
    H.started = 0; /* a later start begins anew (the tests) */
}

int ico_ra_host_session_open(void)
{
    return H.net != NULL || H.ra != NULL;
}

void ico_ra_host_status(IcoRaHostStatus *out)
{
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->state = H.started ? H.state : ICO_RA_HOST_SIGNED_OUT;
    out->game = H.state == ICO_RA_HOST_SIGNED_IN ? H.game : ICO_RA_GAME_NONE;
    snprintf(out->user, sizeof(out->user), "%s", H.user);
    snprintf(out->message, sizeof(out->message), "%s", H.message);
    if (H.ra != NULL && out->game == ICO_RA_GAME_READY) {
        ico_ra_game_counts(H.ra, &out->unlocked, &out->total);
        out->unserved = ico_ra_unserved_count(H.ra);
    }
}

/* --- the save state's block -------------------------------------------------------------- */

void *ico_ra_host_state_block(size_t *n)
{
    if (n != NULL) {
        *n = sizeof(s_block);
    }
    return s_block;
}

static unsigned int get32(const unsigned char *p)
{
    return (unsigned int)p[0] | (unsigned int)p[1] << 8 | (unsigned int)p[2] << 16 |
           (unsigned int)p[3] << 24;
}

static void put32(unsigned char *p, unsigned int v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

void ico_ra_host_state_pack(void)
{
    size_t bytes = 0;

    memset(s_block, 0, sizeof(s_block));
    memcpy(s_block, BLOCK_MAGIC, 8);
    if (H.ra != NULL && H.state == ICO_RA_HOST_SIGNED_IN && H.game == ICO_RA_GAME_READY) {
        bytes = ico_ra_progress_save(H.ra, s_block + BLOCK_HEAD, BLOCK_DATA);
        if (bytes == 0 && ico_ra_progress_size(H.ra) > BLOCK_DATA && !H.block_too_big_said) {
            H.block_too_big_said = 1;
            fprintf(stderr,
                    "ra: the set's progress (%u bytes) does not fit the save state's block "
                    "(%u): states keep none, and a load starts the conditions over\n",
                    (unsigned)ico_ra_progress_size(H.ra), (unsigned)BLOCK_DATA);
        }
        if (bytes != 0) {
            put32(s_block + 8, ico_ra_game_id(H.ra));
            memcpy(s_block + 16, H.hash, sizeof(H.hash));
        }
    }
    put32(s_block + 12, (unsigned int)bytes);
}

void ico_ra_host_state_loaded(int absent)
{
    const char *why = NULL;
    unsigned int bytes;

    H.have_tick = 0; /* the Main tick went back with the state */
    if (H.ra == NULL || H.game != ICO_RA_GAME_READY) {
        return;
    }
    bytes = get32(s_block + 12);
    if (absent) {
        why = "the state was made before states held it";
    } else if (memcmp(s_block, BLOCK_MAGIC, 8) != 0 || bytes == 0 || bytes > BLOCK_DATA) {
        why = "the state holds none (it was saved signed out or before the set loaded)";
    } else if (get32(s_block + 8) != ico_ra_game_id(H.ra) ||
               memcmp(s_block + 16, H.hash, sizeof(H.hash)) != 0) {
        why = "the state holds another set's";
    } else if (ico_ra_progress_load(H.ra, s_block + BLOCK_HEAD, bytes) != 0) {
        why = "rcheevos refused the state's";
        fprintf(stderr, "ra: the state's achievement progress was refused; the set's conditions "
                        "start over\n");
        return;
    }
    if (why != NULL) {
        (void)ico_ra_progress_load(H.ra, NULL, 0);
        fprintf(stderr,
                "ra: no achievement progress put back (%s): the set's conditions start "
                "over\n",
                why);
        return;
    }
    fprintf(stderr, "ra: the state's achievement progress is back (%u bytes)\n", bytes);
}

void ico_ra_host_checkpoint_loaded(void)
{
    H.reset_due = 1;
}

/* --- the loaded set's achievements (ra_host.h) ------------------------------------------ */

static IcoRaHostAch s_ach[ICO_RA_HOST_ACH_MAX];
static unsigned s_ach_n;
static int s_ach_have;           /* the copy was taken at least once */
static unsigned int s_ach_vsync; /* the vsync it was taken at */
static const IcoRa *s_ach_ra;    /* the client it was taken from */
static int s_ach_key;            /* the state and the set's state it was taken in */

/* src into dst (n bytes), cut at a whole UTF-8 character */
static void copy_text(char *dst, size_t n, const char *src)
{
    size_t k = strlen(src);

    if (k >= n) {
        k = n - 1;
        while (k > 0 && ((unsigned char)src[k] & 0xC0) == 0x80) {
            k--; /* not inside a character */
        }
    }
    memcpy(dst, src, k);
    dst[k] = '\0';
}

/* the copy, taken again once a vsync (an unlock shows at the next one) */
static void ach_refresh(void)
{
    static IcoRaAchView view[ICO_RA_HOST_ACH_MAX];
    unsigned n = 0;

    const int key = (int)H.state * 16 + (int)H.game + (H.started ? 256 : 0);

    if (s_ach_have && s_ach_vsync == H.last_vsync && s_ach_ra == H.ra && s_ach_key == key) {
        return;
    }
    s_ach_have = 1;
    s_ach_vsync = H.last_vsync;
    s_ach_ra = H.ra;
    s_ach_key = key;
    if (H.started && H.state == ICO_RA_HOST_SIGNED_IN && H.game == ICO_RA_GAME_READY &&
        H.ra != NULL) {
        n = ico_ra_achievements(H.ra, view, ICO_RA_HOST_ACH_MAX);
    }
    for (unsigned i = 0; i < n; i++) {
        IcoRaHostAch *a = &s_ach[i];

        a->id = view[i].id;
        a->points = view[i].points;
        a->state = view[i].state == ICO_RA_ACH_UNLOCKED      ? ICO_RA_HOST_ACH_UNLOCKED
                   : view[i].state == ICO_RA_ACH_UNSUPPORTED ? ICO_RA_HOST_ACH_UNSUPPORTED
                                                             : ICO_RA_HOST_ACH_LOCKED;
        copy_text(a->title, sizeof(a->title), view[i].title);
        copy_text(a->description, sizeof(a->description), view[i].description);
    }
    s_ach_n = n;
}

/* --- the merged rows (ra_host.h) ------------------------------------------------- */

static IcoRaHostRow s_rows[ICO_RA_HOST_ROWS_MAX];
static unsigned s_rows_n;
static int s_rows_have;
static unsigned int s_rows_vsync;
static int s_rows_key;

/* RetroAchievements' mark of an id from the copy above: the entry, or NULL */
static const IcoRaHostAch *ach_by_id(unsigned id)
{
    for (unsigned i = 0; i < s_ach_n; i++) {
        if (s_ach[i].id == id) {
            return &s_ach[i];
        }
    }
    return NULL;
}

/* the rows, taken again once a vsync from the port's list (env.local_*) and
   the copy above */
static void rows_refresh(void)
{
    const int signed_in = H.started && H.state == ICO_RA_HOST_SIGNED_IN;
    unsigned n = 0;

    ach_refresh();
    if (s_rows_have && s_rows_vsync == H.last_vsync && s_rows_key == s_ach_key) {
        return;
    }
    s_rows_have = 1;
    s_rows_vsync = H.last_vsync;
    s_rows_key = s_ach_key; /* the state and the set's state: a sign-out shows at once */
    if (H.env.local_count != NULL && H.env.local_row != NULL) {
        n = H.env.local_count();
    }
    if (n > ICO_RA_HOST_ROWS_MAX) {
        n = ICO_RA_HOST_ROWS_MAX;
    }
    for (unsigned i = 0; i < n; i++) {
        IcoRaHostRow *r = &s_rows[i];
        IcoRaHostLocal l;
        const IcoRaHostAch *a;

        memset(r, 0, sizeof(*r));
        memset(&l, 0, sizeof(l));
        if (H.env.local_row(i, &l) == 0) {
            continue;
        }
        r->ra_id = l.ra_id;
        r->points = l.points;
        r->local_unlocked = l.unlocked != 0;
        r->local_time = l.unlocked ? l.time : 0;
        r->local_play_secs = l.unlocked ? l.play_secs : 0;
        r->local_from_account = l.unlocked && l.from_account;
        a = signed_in ? ach_by_id(l.ra_id) : NULL;
        if (a != NULL) {
            r->text_from_server = 1;
            r->points = a->points;
            copy_text(r->title, sizeof(r->title), a->title);
            copy_text(r->description, sizeof(r->description), a->description);
            r->ra = a->state == ICO_RA_HOST_ACH_UNLOCKED      ? ICO_RA_HOST_ROW_UNLOCKED
                    : a->state == ICO_RA_HOST_ACH_UNSUPPORTED ? ICO_RA_HOST_ROW_NOT_CHECKED
                                                              : ICO_RA_HOST_ROW_LOCKED;
        } else {
            copy_text(r->title, sizeof(r->title), l.title != NULL ? l.title : "");
            copy_text(r->description, sizeof(r->description),
                      l.description != NULL ? l.description : "");
            /* signed in: no set for this disc, the set not loaded yet, or the
               set has no such id */
            r->ra = signed_in ? ICO_RA_HOST_ROW_NOT_CHECKED : ICO_RA_HOST_ROW_NOT_SIGNED_IN;
        }
    }
    s_rows_n = n;
}

unsigned ico_ra_host_row_count(void)
{
    rows_refresh();
    return s_rows_n;
}

int ico_ra_host_row(unsigned i, IcoRaHostRow *out)
{
    if (out == NULL) {
        return 0;
    }
    rows_refresh();
    if (i >= s_rows_n) {
        memset(out, 0, sizeof(*out));
        return 0;
    }
    *out = s_rows[i];
    return 1;
}

unsigned ico_ra_host_achievement_count(void)
{
    ach_refresh();
    return s_ach_n;
}

int ico_ra_host_achievement(unsigned i, IcoRaHostAch *out)
{
    if (out == NULL) {
        return 0;
    }
    ach_refresh();
    if (i >= s_ach_n) {
        memset(out, 0, sizeof(*out));
        return 0;
    }
    *out = s_ach[i];
    return 1;
}
