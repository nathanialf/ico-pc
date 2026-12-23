/*
 * port/platform/mem_give_back.h
 *
 * Freed memory given back to the system at a Graphics API switch (issue
 * 243: a Chromebook's run went from 1.0 to 3.0 GB over nine switches).
 *
 * The old renderer frees all it had (rd_switch_mem_test: 3.7 MB in use after
 * each end of a renderer that held 500 to 735 MB, the same after the ninth
 * as after the first).  glibc keeps the freed pages: they lie in the heaps
 * of the threads that compiled the shaders and between what the game holds,
 * and a heap shrinks by itself only at its top.  A driver that draws with
 * the processor (Mesa's llvmpipe) makes its programs on the heap, so there
 * each switch left some hundred MB resident, and the next renderer's
 * compile threads do not reuse all of it.
 */
#ifndef ICO_PLATFORM_MEM_GIVE_BACK_H
#define ICO_PLATFORM_MEM_GIVE_BACK_H

/* The C library's free pages back to the system, and a line with the
   resident memory before and after ("memory: <when>: ..."); any thread.
   glibc only (malloc_trim), nothing elsewhere: Windows and macOS give freed
   large blocks back by themselves. */
void ico_mem_give_back(const char *when);

#endif /* ICO_PLATFORM_MEM_GIVE_BACK_H */
