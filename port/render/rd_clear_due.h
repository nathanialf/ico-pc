/* rd_clear_due.h: the start-up self-test of the clear skip's lazy clear
 * pended at the replay's first touch (rd_pass_cut.c dueOn; docs/port/
 * WORK_BUFFERS.md "The clear skip").
 *
 * The pending: AURA_WORK's clear the clear skip left undrawn, kept undrawn
 * at the next replay's start and pended before that replay's first touch
 * of AURA_WORK (the aura's black sprite, which the walk makes a clear of
 * it), so the black sprite's own clear replaces it: one full-target colour
 * pass and store fewer an aura picture.  On the owner's PowerVR phone the
 * release candidate with it on showed wrong models in the opening's hall
 * (the guards and the statue); the next candidate's on-device bench replayed
 * those frames with it on byte for byte (0 of 645 pictures differed), the
 * sync validation cells were clean, and reading the code found no path by
 * which the pending changes a byte (each hypothesis and where it is ruled
 * out: WORK_BUFFERS.md).  The cause is not found.
 *
 * So the pending runs only where this self-test passes on the device, and
 * only where it is asked: the build's default in a release and a release
 * candidate alike (RD_CLEAR_DUE_DEFAULT, the owner's word of 2026-12-05), or
 * ICO_RD_CLEAR_DUE=check|sabotage.  ICO_RD_CLEAR_DUE=1 forces it on without the
 * self-test (the tests' switch, as before), 0 off.
 *
 * The self-test: the aura's frame shape at AURA_WORK's own size (list 8:
 * the black sprite over all of AURA_WORK, then WORK0's sprite reading it),
 * a frame filling AURA_WORK green, and one whose aura sprite covers only
 * AURA_WORK's left half (so the pended clear's colour is what its right
 * half shows): two sequences replayed back to back without a wait between
 * replays (fill, aura, aura, aura, half; aura, aura, half), with the
 * pending forced off and forced on, AURA_WORK and WORK0 read back after
 * each sequence: the same bytes both ways, and the pending taken in the on
 * arm (at least twice), never in the off arm.  ICO_RD_CLEAR_DUE=sabotage
 * makes the on arm drop the pended clear, so it must refuse.  A quiet
 * byte test is what the on-device bench already showed passing on the
 * phone: it guards the path's arithmetic on each device, not the timing
 * the owner's artifact may come from.
 *
 * Lines:
 *   pass cut: the lazy clear pended at the first touch: on (self-test
 *       passed: ...) | off for the run (self-test failed ...) | not
 *       applicable (...) | not asked (...)                       (start) */
#ifndef PORT_RENDER_RD_CLEAR_DUE_H
#define PORT_RENDER_RD_CLEAR_DUE_H

#include <stdbool.h>
#include <stdint.h>

/* ICO_RD_CLEAR_DUE, read each call: -1 unset, 0, 1, 2 check, 3 sabotage */
int rd__clear_due_env(void);
/* the start-up self-test (rd_start_checks.c RD_CHECK_CLEAR_DUE; the tests
 * call it again): false where it ran and refused */
bool rd__clear_due_selftest(void);
/* -1 not run, 0 failed, 1 passed, 2 not applicable; words its line's */
int rd__clear_due_test_state(const char **words);
/* dueOn's default without the bench's force or ICO_RD_CLEAR_DUE=0|1:
 * asked and the self-test passed; why its words */
bool rd__clear_due_default(const char **why);
/* the self-test's sabotaged arm running (rd_pass_cut.c drops the pended
 * clear) */
bool rd__clear_due_sabotage_now(void);
/* the self-test's replays running (dueOn says nothing of them) */
bool rd__clear_due_testing(void);

/* rd_pass_cut.c: the pended clears taken since start; every lazy clear of
 * a target forgotten (the self-test's targets owed their clear again) */
uint32_t rd__clear_due_taken(void);
void rd__clear_skip_forget(uint32_t id);

#endif
