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
    ICO_RA_HOST_ACH_UNLOCKED,   /* unlocked for this account (either mode) */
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

/* --- the merged rows: the port's list and RetroAchievements' on one row ----------
   One row per local achievement (port/game/achievements.h, ICO_ACH_COUNT rows
   in its order, on every disc and signed out too), with RetroAchievements'
   state of the same id beside the port's own mark.  Built in the same copy
   as the list above (taken on the host loop's thread at most once a vsync,
   never blocking); the window thread copies a row out with
   ico_ra_host_row. */

typedef enum IcoRaHostRowRa {
    ICO_RA_HOST_ROW_NOT_SIGNED_IN = 0, /* no RetroAchievements account in use */
    ICO_RA_HOST_ROW_NOT_CHECKED,       /* signed in, but RetroAchievements does not check
                                          this row now: no set for this disc (only the
                                          European disc has one), the set not loaded yet,
                                          or rc_client does not check this achievement */
    ICO_RA_HOST_ROW_LOCKED,            /* checked, not unlocked for this account */
    ICO_RA_HOST_ROW_UNLOCKED           /* unlocked for this account (either mode) */
} IcoRaHostRowRa;

typedef struct IcoRaHostRow {
    unsigned ra_id;       /* the RetroAchievements achievement id (ico_ach_ra_id) */
    unsigned points;      /* the set's points (the server's when loaded) */
    int text_from_server; /* 1: title and description are the server's text (signed
                              in, the set loaded); 0: the port's copy (English) */
    char title[ICO_RA_HOST_ACH_TITLE_MAX];      /* UTF-8, ended */
    char description[ICO_RA_HOST_ACH_DESC_MAX]; /* UTF-8, ended */
    int local_unlocked;                         /* the port's own mark (ico_ach_state) */
    long long local_time;     /* its unlock time, seconds since 1970 (0: locked) */
    unsigned local_play_secs; /* the game's play time at that unlock (seconds) */
    int local_from_account;   /* the local mark came from the account's unlock
                                 (carried over, achievements.h ico_ach_from_account) */
    IcoRaHostRowRa ra;        /* RetroAchievements' mark */
} IcoRaHostRow;

/* the most rows kept (the port's list has ICO_ACH_COUNT, 32) */
#define ICO_RA_HOST_ROWS_MAX 64

/* how many rows (ICO_ACH_COUNT; 0 in a program without the port's list) */
unsigned ico_ra_host_row_count(void);
/* row i into *out: 1, or 0 (out cleared) past the end */
int ico_ra_host_row(unsigned i, IcoRaHostRow *out);

#ifdef __cplusplus
}
#endif

#endif /* ICO_RA_HOST_H */
