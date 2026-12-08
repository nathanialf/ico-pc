/*
 * port/ra/ra_host_port.h
 *
 * The program's side of RetroAchievements (ra_host.h is the settings
 * page's side; docs/port/RA.md, "In the running game"): the start, the
 * per-vsync poll from the host loop, the save state's block and the end.
 * Everything runs on the host loop's thread, the one that runs the game's
 * vsyncs and pumps the window (main_host.c): the network queue's answers,
 * rc_client's callbacks and events, the frames and the settings page's calls
 * all happen there, so the status is a plain copy that never waits.
 *
 * Nothing is made while the platform has no network backend
 * (ICO_RA_HOST_UNAVAILABLE) or no account is kept and nobody signed in
 * (ICO_RA_HOST_SIGNED_OUT): no client, no queue, no thread, no socket.
 */
#ifndef ICO_PORT_RA_HOST_PORT_H
#define ICO_PORT_RA_HOST_PORT_H

#include <stddef.h>

#include "ra_client.h"
#include "ra_host.h"

#ifdef __cplusplus
extern "C" {
#endif

struct IcoNetBackend;

/* Frames rc_client runs at one Main tick: as many as the vsyncs since the
   tick before (RetroAchievements' frame on the PlayStation 2 is a vsync,
   and the game's memory changes at its Main ticks), at most this many, so a
   tick after a long stop (a menu over a held game, photo mode) runs no
   burst of frames. */
#define ICO_RA_HOST_TICK_FRAMES_MAX 4
/* A kept account's sign-in or the set's fetch that got no answer is tried
   again after this long (the file is kept meanwhile). */
#define ICO_RA_HOST_RETRY_MS 120000.0
/* Unlock notices waiting for the popup queue */
#define ICO_RA_HOST_NOTICES 8
/* The save state's block for the set's progress, registered FRESH (no
   host pointers; a state made before it existed keeps this run's bytes and
   the set's conditions start over): a header and rc_client's serialised
   progress (16 bytes a memory reference and the conditions' states; a set
   that needs more keeps none in its states, logged).
   Its name and size are part of every state since v0.12.2: a state's
   blocks are matched by name and size (state_xbuild.c), so a later version
   that renames this block or changes its size makes every v0.12.2 state
   fall back to its checkpoint.  Keep both; grow only inside the block, behind
   its header's magic (ra_host.c BLOCK_MAGIC).  ra_host_test
   state_file_round_trip pins them. */
#define ICO_RA_HOST_STATE_BLOCK "ra.progress"
#define ICO_RA_HOST_PROGRESS_BYTES 65536u

/* One row of the port's list, as the merged rows take it (env.local_row) */
typedef struct IcoRaHostLocal {
    unsigned ra_id, points;
    const char *title, *description; /* the port's text (English) */
    int unlocked;                    /* the port's own mark */
    long long time;                  /* its time, seconds since 1970 */
    unsigned play_secs;              /* the game's play time then */
    int from_account;                /* carried over from RetroAchievements' account */
} IcoRaHostLocal;

typedef struct IcoRaHostEnv {
    IcoRaPeekFn peek;                    /* ico_gs_peek */
    const struct IcoNetBackend *backend; /* NULL: the platform's (net_backend.h) */
    const char *dir;                     /* the account's file's folder (account_dir) */
    const char *version;                 /* the package label ("" for a development build) */
    const char *platform;                /* "Windows x64", for ico_os_text */
    /* the disc's hash: 0 with 32 lowercase hex digits and the end in out,
       -1 with the reason in why */
    int (*disc_hash)(char out[33], char *why, size_t why_n);
    /* shows an unlock (the achievement's id, the server's title and
       description): 0, or -1 when it cannot be queued now (offered again at
       the next vsync).  The program's (ra_host_live.c) is the port's list's
       ico_ach_remote_unlocked: one popup when both sides unlock a row */
    int (*notice)(unsigned int id, const char *title, const char *body);
    /* the port's own list for the merged rows (ra_host.h IcoRaHostRow): how
       many rows, and row i (1, or 0 for none); NULL: no rows */
    unsigned (*local_count)(void);
    /* the account's unlocks (ids, times in seconds since 1970, 0 none
       given), once each time the set is loaded: the port's list takes
       them as its own without a popup (achievements.h
       ico_ach_account_unlocks); an unlock during play comes as notice */
    void (*account_unlocks)(const unsigned *ids, const long long *times, unsigned n);
    int (*local_row)(unsigned i, IcoRaHostLocal *out);
    /* milliseconds, any start (NULL: ico_thread_now_ms) */
    double (*now_ms)(void);
    /* 1 while the port's own achievements are suspended
       (ico_gs_achievements_suspended: developer mode, start_stage, the
       model viewer, the Extras credits or an Unused content room, the
       cheat-like variants): no frame runs then, only the idle work, so a
       flag the port sets itself never unlocks anything; NULL: never */
    int (*suspended)(void);
    /* tests: rcheevos's messages at every level (ico_ra_log_all); the
       program leaves it 0 (info and above) */
    int log_all;
} IcoRaHostEnv;

/* At start, once the disc is mounted and the user folder is known: reads
   the account's file; with one, makes the queue and the client and signs in
   with its token.  env is copied (its strings too). */
void ico_ra_host_start(const IcoRaHostEnv *env);
/* Once per host loop vsync, after the game's threads ran and the
   achievements' poll took this tick's snapshot (host_loop.c): the queue's
   answers, then rc_client's frames when the Main tick moved (else its idle
   work: retries, the session's ping), the set's load when due, the
   notices. */
void ico_ra_host_vsync(unsigned int main_ticks, unsigned int vsyncs);
/* The end of the run: the queue first (it answers what is open while the
   client is there), then the client.  Safe to call twice. */
void ico_ra_host_shutdown(void);

/* The save state's block (registered by the program, state_port.c):
   its bytes and size */
void *ico_ra_host_state_block(size_t *n);
/* Before a state's copy is taken (state_host.c copy_live): the set's
   progress into the block */
void ico_ra_host_state_pack(void);
/* After an exact load restored the block: the progress put back; absent 1
   for a state made before the block existed (another build's): the set's
   conditions start over, as for a block of another set or none */
void ico_ra_host_state_loaded(int absent);
/* A state loaded from its checkpoint (the game's own load, at a Main tick's
   end): the conditions start over before the next frame */
void ico_ra_host_checkpoint_loaded(void);

/* tests: 1 while the queue and the client exist */
int ico_ra_host_session_open(void);

#ifdef __cplusplus
}
#endif

#endif
