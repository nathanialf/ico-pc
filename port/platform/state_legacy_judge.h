/*
 * port/platform/state_legacy_judge.h
 *
 * The load's own verdicts on an earlier release's save states, judged
 * without a state: the release's legacy table read as the game reads it
 * (state_legacy.c ico_legacy_find, ico_legacy_load, ico_legacy_symtab,
 * ico_legacy_locals, as state_host.c's xb_check_namesakes and
 * xb_old_locals do: the newest release's symbol file, an earlier one's
 * namesakes file), then every function whose start a state of the
 * release can hold (the table's taken.z: a function pointer) judged by
 * state_xbuild.c ico_xb_unit_verdict against this build's table, and every
 * read-only window its states hold by construction (rohold.z) that lies in
 * one of its compiler-private objects (locals.z, jumps.z) by
 * ico_xb_local_find.  The same code the load runs; the package's check
 * (state_carry_probe.c's legacy mode, tools/state_carry_check.py legacy)
 * and the unit test (state_name_test.c test_legacy_judge) call it.  Not in
 * the game.
 */
#ifndef ICO_PLATFORM_STATE_LEGACY_JUDGE_H
#define ICO_PLATFORM_STATE_LEGACY_JUDGE_H

#include <stdint.h>
#include <stdio.h>

#include "state_legacy.h"
#include "state_reloc.h"
#include "state_syms.h"

typedef struct IcoLegacyJudge {
    unsigned long long starts, same, unique, told, refused;
    unsigned long long windows, inside, found, local_refused;
    /* a word inside each of the release's functions, in the saved plain data
       with a copy in a thread's dead stack (state_held.h): judged through
       the save's record, the load's check and the restore's own scan; those
       that would cost the exact resume */
    unsigned long long insides, inside_refused;
    /* the same in a thread's live stack, of every function whose code is
       here (at any number of its name) or that no thread can sit in */
    unsigned long long stacks, stack_refused;
    /* functions changed, moved or gone here that no thread can sit in
       (ICO_XB_STALE_RULE), and those one can whose code is not here: a word
       inside one on a live stack is refused, as it must be */
    unsigned long long stale, gone;
} IcoLegacyJudge;

/* The release whose states carry `commit` on `platform`, judged against
   this build (tab: its symbol table over its code, im: its image as
   ico_xb_image makes it).  Lines on out (tools/state_carry_check.py reads
   them):
     legacy table NAME commit COMMIT
     legacy refused-table WHY            the load cannot read the table
     start VERDICT KEY CLASS HASH        each function taken.z lists, VERDICT
                                         same, unique, told, missing,
                                         changed or ask (ICO_XB_UNIT_*), KEY
                                         name or name#ordinal (when the name
                                         repeats in either build), CLASS
                                         taken.z's g, d or c, HASH this
                                         build's under the current rules
     starts N same N unique N told N refused N from WHAT
     local refused OFF KEY ORDINAL WHY   a window the object rule refuses
     locals windows N inside N found N refused N objects N
     inside refused KEY WHY              a word inside the function, held by
                                         the arena and in dead stack, stops
                                         the resume
     stack refused KEY WHY               one in a live stack does, though the
                                         function's code is here
     insides N refused N stacks N refused N stale N gone N [no-frames]
                                         (no-frames: the table does not say
                                         where a thread can sit)
   0 judged (*res filled), 1 when the table cannot be read as the load
   reads it, 2 when no memory. */
int ico_legacy_judge(IcoLegacyRead rd, void *user, const char *platform, const char *commit,
                     IcoSymTab *tab, const IcoStateImage *im, FILE *out, IcoLegacyJudge *res);

#endif /* ICO_PLATFORM_STATE_LEGACY_JUDGE_H */
