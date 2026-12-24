/*
 * port/game/state_ready.h
 *
 * The next save state's buffers, made before the save (state_host.c).
 *
 * A save copies about 54 MB on the host loop's thread, where the game
 * waits.  Most of that time is the system giving a new buffer its pages at
 * their first touch, not the copy: on one player's slow machine 50 to 119
 * ms into new buffers, and 9 to 28 ms into buffers used before.  So the
 * buffers are made, and their pages touched, on a thread of their own while
 * the Save states page is open on the pause menu; a save takes them when
 * they are ready and makes its own when they are not (the same bytes either
 * way).  They are held only while the page is open: closing it, a load, or
 * leaving the pause menu any other way frees them, and the system's
 * low-memory signal frees them and ends the making for the rest of the run.
 *
 * Every function is the host loop's thread's but
 * ico_state_ready_low_memory.  None waits but ico_state_ready_end.
 */
#ifndef ICO_PORT_GAME_STATE_READY_H
#define ICO_PORT_GAME_STATE_READY_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ICO_STATE_READY_MAX 16

/* The page is open and a save could be asked for: buffers of n[i] bytes (0:
   none), count of them, begun on a thread; nothing when some are being made
   or ready already, or after a low-memory signal. */
void ico_state_ready_begin(const size_t *n, int count);
/* A save: the buffers handed over into p[i] and cap[i] (each NULL and 0
   before), the caller's to free: 1.  0, p and cap untouched, when none are
   ready; any still being made are then freed once they are done (the save
   makes its own, and one set at a time is enough). */
int ico_state_ready_take(void **p, uint64_t *cap, int count);
/* None are wanted (the page closed, a load): they are freed, now or at the
   first poll after their thread is done. */
void ico_state_ready_drop(void);
/* The system is low on memory (any thread): taken at the next poll. */
void ico_state_ready_low_memory(void);
/* Each poll of the host loop: a finished thread collected, the buffers
   freed when no save can be made here (can_save 0) or on the low-memory
   signal.  The first such signal ends the making for this run: 1 and its log
   line in line, else 0. */
int ico_state_ready_poll(int can_save, char *line, size_t n);
/* The thread waited for and everything freed (the exit). */
void ico_state_ready_end(void);
/* The bytes ready to be taken, 0 when none are. */
uint64_t ico_state_ready_bytes(void);
/* The bytes held, being made included. */
uint64_t ico_state_ready_held(void);
/* 1 while the thread makes them. */
int ico_state_ready_making(void);

/* Tests only (NULL: none, the program's state): called on the thread before
   it makes the buffers, so a test can act while they are being made. */
void ico_state_ready_test_hold(void (*hold)(void));
/* Tests only: as at the start of a run. */
void ico_state_ready_test_reset(void);

#ifdef __cplusplus
}
#endif

#endif
