/* ra_host.h: RetroAchievements in the running game, as the rest of the port
 * sees it (docs/port/RA.md). The host side owns the client (ra_client.h), the
 * network queue (port/net) and the account's file; the settings page and the
 * game loop use only what is declared here. Casual mode only: nothing here
 * can ask for hardcore.
 *
 * Every function is called on the window thread unless it says otherwise.
 */
#ifndef ICO_RA_HOST_H
#define ICO_RA_HOST_H

#ifdef __cplusplus
extern "C" {
#endif

/* where the account stands */
typedef enum IcoRaHostState {
    ICO_RA_HOST_UNAVAILABLE = 0, /* no network backend on this system (message says why) */
    ICO_RA_HOST_SIGNED_OUT,      /* no account kept; nothing is sent to anyone */
    ICO_RA_HOST_SIGNING_IN,      /* a sign-in is on its way */
    ICO_RA_HOST_SIGNED_IN,       /* the account's token is kept and accepted */
    ICO_RA_HOST_FAILED           /* the last sign-in was refused or got no answer (message) */
} IcoRaHostState;

/* where the game's set stands, once signed in */
typedef enum IcoRaHostGame {
    ICO_RA_GAME_NONE = 0, /* no game running, or not signed in */
    ICO_RA_GAME_LOADING,  /* the set is being fetched */
    ICO_RA_GAME_READY,    /* achievements are being checked as the game runs */
    ICO_RA_GAME_UNKNOWN,  /* RetroAchievements has no set for this disc (message) */
    ICO_RA_GAME_FAILED    /* the set could not be fetched (message) */
} IcoRaHostGame;

#define ICO_RA_HOST_USER_MAX 64     /* the user name, ended */
#define ICO_RA_HOST_MESSAGE_MAX 192 /* a line for the player, ended */

typedef struct IcoRaHostStatus {
    IcoRaHostState state;
    IcoRaHostGame game;
    char user[ICO_RA_HOST_USER_MAX]; /* the signed-in (or signing-in) name; empty otherwise */
    char message
        [ICO_RA_HOST_MESSAGE_MAX]; /* the server's or the port's words for a failure; empty otherwise */
    unsigned unlocked;             /* this account's unlocks in the loaded set */
    unsigned total;                /* the set's achievements the port checks */
    unsigned unserved; /* distinct addresses the set reads that the port does not serve */
} IcoRaHostStatus;

/* the state now; never blocks */
void ico_ra_host_status(IcoRaHostStatus *out);

/* Sign in with the account's name and password. The password is used for
   this one request and kept nowhere; on success the name and the server's
   token are written to the account's file. Returns at once: the outcome
   shows in ico_ra_host_status. Ignored while UNAVAILABLE or SIGNING_IN. */
void ico_ra_host_sign_in(const char *user, const char *password);

/* Forget the account: the file is deleted, the session ended, nothing more
   is sent. */
void ico_ra_host_sign_out(void);

/* --- the loaded set's achievements, for Options > Achievements ------------- */

#define ICO_RA_HOST_ACH_MAX 128      /* the most the list keeps */
#define ICO_RA_HOST_ACH_TITLE_MAX 96 /* a title, ended (cut at a character) */
#define ICO_RA_HOST_ACH_DESC_MAX 256 /* a description, ended (cut at a character) */

typedef enum IcoRaHostAchState {
    ICO_RA_HOST_ACH_LOCKED = 0,
    ICO_RA_HOST_ACH_UNLOCKED,   /* unlocked for this account (casual) */
    ICO_RA_HOST_ACH_UNSUPPORTED /* rc_client does not check it (not checked by this port) */
} IcoRaHostAchState;

typedef struct IcoRaHostAch {
    unsigned id, points;
    IcoRaHostAchState state;
    char title[ICO_RA_HOST_ACH_TITLE_MAX];      /* the server's text, UTF-8 */
    char description[ICO_RA_HOST_ACH_DESC_MAX]; /* the server's text, UTF-8 */
} IcoRaHostAch;

/* How many achievements the loaded set has (0 unless signed in with the set
   READY), from a copy taken on the host loop's thread at most once a vsync
   (the thread every call here runs on: ra_host_port.h); never blocks. */
unsigned ico_ra_host_achievement_count(void);
/* entry i of that copy into *out: 1, or 0 (out cleared) past the end */
int ico_ra_host_achievement(unsigned i, IcoRaHostAch *out);

#ifdef __cplusplus
}
#endif

#endif /* ICO_RA_HOST_H */
