/*
 * port/game/state_ready.h
 *
 * The next save state's buffers, made before the save (state_host.c).
 *
 * A save copies about 54 MB on the host loop's thread, where the game
 * waits.  Most of that time is the system giving a new buffer its pages at
 * their first touch, not the copy: on one player's slow machine 50 to 119
 * ms into new buffers, and 9 to 28 ms into buffers used before.  So
 * the buffers are made, and their pages touched, on a thread of their own
 * while the Save states page is open on the pause menu; a save takes them
 * when they are ready and makes its own when they are not (the same bytes
 * either way).  Leaving the pause menu frees them.
 *
 * Every function is the host loop's thread's.
 */
#ifndef ICO_PORT_GAME_STATE_READY_H
#define ICO_PORT_GAME_STATE_READY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ICO_STATE_READY_MAX 16

/* Buffers of n[i] bytes (0: none), count of them, begun on a thread;
   nothing when some are being made or ready already. */
void ico_state_ready_begin(const size_t *n, int count);
/* The buffers handed over into p[i] and cap[i] (each NULL and 0 before),
   the caller's to free: 1.  0, p and cap untouched, when none are ready
   (never waits). */
int ico_state_ready_take(void **p, uint64_t *cap, int count);
/* None are wanted: they are freed, now or when their thread is done (a
   later call or ico_state_ready_begin; never waits). */
void ico_state_ready_drop(void);
/* The thread waited for and everything freed (the exit). */
void ico_state_ready_end(void);
/* The bytes ready to be taken, 0 when none are. */
uint64_t ico_state_ready_bytes(void);

#ifdef __cplusplus
}
#endif

#endif
