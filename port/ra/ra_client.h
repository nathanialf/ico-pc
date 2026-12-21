/*
 * port/ra/ra_client.h
 *
 * RetroAchievements in casual mode only: a small wrapper around rcheevos's
 * rc_client (port/third_party/rcheevos, docs/port/RA.md).
 *
 * Casual only, by construction:
 *   - the client is created with hardcore off, and nothing here can turn it
 *     on: this header names no rc_client type and no hardcore switch, and
 *     the rc_client object never leaves ra_client.c;
 *   - every request passes ico_ra_request_is_hardcore before it reaches the
 *     sender: a request whose `h` field is anything but 0 is refused, counted
 *     and logged, and never sent;
 *   - with hardcore off rc_client neither runs nor submits leaderboards.
 *
 * Memory: the game's memory as RetroAchievements addresses it (PlayStation 2
 * EE RAM from 0, the scratchpad from 0x02000000) is read through a function
 * of ico_gs_peek's shape (port/include/ico_gamestate.h), one byte at a time.
 * An address it does not serve reads as 0 bytes, which rc_client takes as
 * invalid memory (the achievement that reads it stays off); each distinct
 * one is logged once and listed (ico_ra_unserved_*), so a signed-in run
 * names every address the set needs.  Reads happen only inside ico_ra_frame
 * and ico_ra_idle (background reads are off).
 *
 * Network: none here.  Every request goes to IcoRaHost.send with its URL,
 * POST body, content type and the User-Agent; the answer comes back through
 * ico_ra_reply, on the thread that calls ico_ra_frame and ico_ra_idle.
 *
 * The program's one client is port/ra/ra_host.c's (ra_host.h): it signs in,
 * loads the set, runs the frames and keeps the progress in save states.
 */
#ifndef ICO_PORT_RA_CLIENT_H
#define ICO_PORT_RA_CLIENT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct IcoRa IcoRa;

/* ico_gs_peek's shape: size (1, 2 or 4) bytes at the EE address addr into
   *out, little endian; 0, or -1 for an address it does not serve */
typedef int (*IcoRaPeekFn)(unsigned int addr, unsigned int size, unsigned int *out);

/* One request to the server.  post_data NULL: a GET (content_type NULL too).
   The strings live for the send call only (rc_client frees the request when
   it returns): a sender that answers later copies them. */
typedef struct IcoRaRequest {
    const char *url;
    const char *post_data;
    const char *content_type;
    const char *user_agent;
} IcoRaRequest;

/* One outstanding request: answered exactly once with ico_ra_reply */
typedef struct IcoRaReply IcoRaReply;
typedef void (*IcoRaSendFn)(void *user, const IcoRaRequest *req, IcoRaReply *reply);

/* http_status: the HTTP status, or ICO_RA_REPLY_FAILED (no answer, not to be
   retried) or ICO_RA_REPLY_RETRY (no answer, rc_client may retry: a timeout,
   no network); body is then the error's text.  Frees reply. */
#define ICO_RA_REPLY_FAILED (-1) /* rcheevos RC_API_SERVER_RESPONSE_CLIENT_ERROR */
#define ICO_RA_REPLY_RETRY (-2)  /* rcheevos RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR */
void ico_ra_reply(IcoRaReply *reply, int http_status, const char *body, size_t body_len);

/* the end of a login or a game load: ok 1, or 0 with the error's text */
typedef void (*IcoRaDoneFn)(void *user, int ok, const char *error);

enum {
    ICO_RA_EV_UNLOCK = 1,     /* an achievement was earned (id, title) */
    ICO_RA_EV_GAME_COMPLETED, /* every achievement of the game earned */
    ICO_RA_EV_SERVER_ERROR,   /* a request failed and will not be retried */
    ICO_RA_EV_DISCONNECTED,   /* an unlock is waiting for the server */
    ICO_RA_EV_RECONNECTED     /* every waiting unlock went through */
};

typedef struct IcoRaEvent {
    int kind;
    unsigned int id;   /* the achievement's, for ICO_RA_EV_UNLOCK */
    const char *title; /* the achievement's, or the error's text; may be NULL */
    /* the achievement's description (the server's text), for
       ICO_RA_EV_UNLOCK; may be NULL */
    const char *description;
} IcoRaEvent;

typedef void (*IcoRaEventFn)(void *user, const IcoRaEvent *ev);

typedef struct IcoRaHost {
    IcoRaPeekFn peek; /* required */
    IcoRaSendFn send; /* required */
    void *send_user;
    IcoRaEventFn event; /* NULL: events are only logged */
    void *event_user;
    /* the User-Agent's parts: the package label (ICO_VERSION_LABEL, "" for
       a development build) and the platform text the start's summary
       names ("Windows x64"); NULL or "" leaves the system part out */
    const char *version;
    const char *os;
} IcoRaHost;

/* NULL when host lacks peek or send, or out of memory */
IcoRa *ico_ra_create(const IcoRaHost *host);
/* Frees the client and everything it still holds.  Call it once every
   request handed to send has been answered (ra_net.h).  A set's load that
   has not reached its done function ends there with 0, an unlock that
   still waits for the server is given up with ICO_RA_EV_SERVER_ERROR; no
   request is sent and no memory is read. */
void ico_ra_destroy(IcoRa *ra);

/* Sign-in: a password once, then the token the server gave
   (ico_ra_user_token) for every later start.  0 when the request started. */
int ico_ra_login_password(IcoRa *ra, const char *user, const char *password, IcoRaDoneFn done,
                          void *done_user);
int ico_ra_login_token(IcoRa *ra, const char *user, const char *token, IcoRaDoneFn done,
                       void *done_user);
/* the signed-in user's name and token (what to keep), NULL before */
const char *ico_ra_user_name(const IcoRa *ra);
const char *ico_ra_user_token(const IcoRa *ra);

/* How the last sign-in or set load ended (ICO_RA_END_NONE while none has):
   REFUSED, the server turned the name and password or token down
   (rcheevos's invalid credentials, expired token, access denied: keeping
   the token is pointless); NO_ANSWER, no answer from the server (a
   timeout, no network: worth trying again later); UNKNOWN_GAME, the server
   knows no set for the hash; FAILED, anything else. */
enum {
    ICO_RA_END_NONE = 0,
    ICO_RA_END_OK,
    ICO_RA_END_REFUSED,
    ICO_RA_END_NO_ANSWER,
    ICO_RA_END_UNKNOWN_GAME,
    ICO_RA_END_FAILED
};

int ico_ra_login_end(const IcoRa *ra);
int ico_ra_load_end(const IcoRa *ra);

/* Loads the set for the disc whose RetroAchievements hash (32 lowercase hex
   digits) is hash.  0 when the request started; done runs once the set is
   in place, which is at an ico_ra_frame or ico_ra_idle after the server's
   last answer (memory is read there only). */
int ico_ra_load_game(IcoRa *ra, const char *hash, IcoRaDoneFn done, void *done_user);
void ico_ra_unload_game(IcoRa *ra);

/* once per game frame (the achievements' conditions), and while the game
   does not run frames (the queue: retries, the session's ping) */
void ico_ra_frame(IcoRa *ra);
void ico_ra_idle(IcoRa *ra);

/* the User-Agent every request carries */
const char *ico_ra_user_agent(const IcoRa *ra);
/* "ICO-PC/<version> (<os>) <clause>" into out (at most n bytes with the
   end): the version without a leading 'v', "0.0.0-dev" when empty; every
   character that cannot stand in its part (space, '/', parentheses in the
   version; parentheses in the system part) becomes '-'.  The length. */
#define ICO_RA_USER_AGENT_MAX 256
size_t ico_ra_user_agent_format(char *out, size_t n, const char *version, const char *os,
                                const char *clause);

/* 1 when the request's URL query or POST body has an `h` field that is not
   "0" (the field rcheevos fills from its hardcore state) */
int ico_ra_request_is_hardcore(const char *url, const char *post_data);
/* requests refused by that check (always 0 unless something is wrong) */
unsigned int ico_ra_refused(const IcoRa *ra);

/* The addresses the set read that the port does not serve, in the order
   first read, at most ICO_RA_UNSERVED_MAX listed (the rest counted). */
#define ICO_RA_UNSERVED_MAX 256
unsigned int ico_ra_unserved_count(const IcoRa *ra);
unsigned int ico_ra_unserved_address(const IcoRa *ra, unsigned int i);
/* every read that came back short (the same address counts each time) */
unsigned int ico_ra_unserved_reads(const IcoRa *ra);

/* The distinct addresses the set reads, the served ones too; counted up to
   ICO_RA_SET_ADDRESSES_MAX, 0 before a load.  While the set loads, the
   addresses of the load check (rc_client reads one byte at each before it
   turns the set on); once it loaded, rcheevos's own list of the set's memory
   references, each with the bytes a frame reads there. */
#define ICO_RA_SET_ADDRESSES_MAX 4096
unsigned int ico_ra_set_addresses(const IcoRa *ra);
/* The i-th of them (i < ico_ra_set_addresses and < ICO_RA_SET_ADDRESSES_MAX):
   the address, the most bytes a frame reads there (1, 2 or 4: rcheevos reads
   a 24-bit value as 4 bytes, a bit or a nibble as 1) and 1 when the peek
   function serves every one of those bytes (a reference read short in a
   frame switches its achievements off then).  0, or -1 past the list. */
int ico_ra_set_address(const IcoRa *ra, unsigned int i, unsigned int *address, unsigned int *bytes,
                       int *served);
/* The loaded set's core achievements by state: active (checked as the game
   runs), unlocked by this account, switched off (an address the port does
   not serve, or a condition rcheevos could not read); all 0 without a set */
void ico_ra_achievement_states(const IcoRa *ra, unsigned int *active, unsigned int *unlocked,
                               unsigned int *off);

/* the loaded set's game id, 0 without one */
unsigned int ico_ra_game_id(const IcoRa *ra);
/* the loaded set's achievements (its core set) and how many of them this
   account has unlocked; both 0 without a set */
void ico_ra_game_counts(const IcoRa *ra, unsigned int *unlocked, unsigned int *total);

/* the bytes rc_client's progress takes for the loaded set (0 without one) */
size_t ico_ra_progress_size(IcoRa *ra);
/* The loaded set's progress (the conditions' hit counts and states) into
   buf: the bytes written, 0 without a set or when it does not fit in n. */
size_t ico_ra_progress_save(IcoRa *ra, void *buf, size_t n);
/* Puts progress saved by ico_ra_progress_save back; buf NULL (a state
   without progress, or another set's) resets every condition, as the
   rcheevos integration guide asks.  0, or -1 when the bytes were refused
   (every condition is then reset) or no set is loaded. */
int ico_ra_progress_load(IcoRa *ra, const void *buf, size_t n);

/* rcheevos's messages at every level from now on (the wrapper logs its
   info level and above): the host's test reads them to check that no
   level names a password or a token */
void ico_ra_log_all(IcoRa *ra);

/* One of the loaded set's achievements (its core set), as rc_client lists
   them (rc_client_create_achievement_list, grouped by lock state): the
   texts are rc_client's, valid until the set is unloaded */
enum { ICO_RA_ACH_LOCKED = 0, ICO_RA_ACH_UNLOCKED = 1, ICO_RA_ACH_UNSUPPORTED = 2 };

typedef struct IcoRaAchView {
    unsigned int id, points;
    int state;             /* ICO_RA_ACH_*: unlocked for this account (either mode: the
                  softcore or the hardcore bit), else one rc_client does not
                  check (its bucket UNSUPPORTED), else locked */
    long long unlock_time; /* the account's unlock, seconds since 1970 (0:
                              locked or not given) */
    const char *title, *description;
} IcoRaAchView;

/* up to max of them into out, in rc_client's order; the number written
   (0 without a set) */
unsigned int ico_ra_achievements(IcoRa *ra, IcoRaAchView *out, unsigned int max);

#ifdef __cplusplus
}
#endif

#endif
