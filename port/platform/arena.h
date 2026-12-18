/*
 * port/platform/arena.h
 *
 * The simulated EE main RAM the game's heap lives in.
 *
 * The EE game carves its heap (fumi/ios/ios.c, iosInitialize) out of fixed
 * physical addresses: iosMallocInitPartition(0x760000, 0x1FEFFF0). On the
 * host the same range is an offset into one block allocated once at start:
 * ICO_ARENA_EE_SIZE (32 MB, the EE's RAM) plus ICO_ARENA_HEADROOM, zero
 * filled. ico_arena_ee_addr(0x760000) is where the partition starts, so the
 * partition has the EE's size and its blocks the EE's offsets.
 *
 * The base is ICO_ARENA_ALIGN (1 MB) aligned, which keeps every address's
 * residue modulo any alignment up to 1 MB equal to the EE's (the allocator
 * aligns to 16 bytes; iosMallocAlignDebug's callers use larger values).
 *
 * The arena is pinned at ICO_ARENA_PIN_BASE when that address is free, so
 * a save state's pointers into it need no relocation in the next process
 * (state_reloc.h ARENA); when the address is taken it goes anywhere, with
 * one log line, and a load moves the saved pointers by the difference.
 */
#ifndef ICO_PLATFORM_ARENA_H
#define ICO_PLATFORM_ARENA_H

#include <stddef.h>
#include <stdint.h>

#define ICO_ARENA_EE_SIZE (32u * 1024u * 1024u)
/* 7 MB of it is the heap partitions' host extra (fumi/ios/ios.c
   ICO_HOST_HEAP_EXTRA: the root partition ends that far past the EE's
   0x1FEFFF0); the rest is spare */
#define ICO_ARENA_HEADROOM (8u * 1024u * 1024u)
#define ICO_ARENA_ALIGN (1u * 1024u * 1024u)
/* 240 GB up: inside the 39-bit address space of the smallest arm64 Android
   kernels, far from where the systems put programs, libraries and heaps;
   the fiber pool follows 256 MB above (fiber.h ICO_FIBER_POOL_BASE) */
#define ICO_ARENA_PIN_BASE 0x3C00000000ull

/* Allocates the arena on the first call; later calls do nothing. Returns
   0, or -1 when the memory is not available. */
int ico_arena_init(void);
/* The arena's first byte (EE physical address 0); NULL before init. */
unsigned char *ico_arena_base(void);
size_t ico_arena_size(void);
/* The host address of EE physical address `ee` (an integer, for the
   allocator's integer arithmetic). Initialises the arena if needed. */
uintptr_t ico_arena_ee_addr(unsigned int ee);
/* 1 when [p, p+n) lies inside the arena. */
int ico_arena_contains(const void *p, size_t n);
/* The Android AddressSanitizer test build alone (arena.c, defined there
   only): each sanitizer report is followed by a `heap:` line saying what
   its address is to the game's allocator; the describer itself; and the
   note ico2/seki/src/Packet.c makes of each line list's end mark. */
void ico_heap_asan_install(void);
void ico_heap_asan_describe(const void *p, char *out, size_t n);
void ico_heap_asan_stray(const void *block, const void *at, int lines);
/* 1 when the arena sits at ICO_ARENA_PIN_BASE. */
int ico_arena_pinned(void);

/* --- Heap statistics (ICO_HEAP_STATS) ----------------------------------------
 * memory.c reports each allocation and free when built with ICO_HEAP_STATS;
 * the arena keeps the bytes in use and the high-water mark per partition
 * and logs each new high-water mark that grows it by ICO_HEAP_STATS_STEP. */
#define ICO_HEAP_STATS_STEP (64u * 1024u)

void ico_heap_stats_alloc(const void *part, const char *name, unsigned int bytes);
void ico_heap_stats_free(const void *part, unsigned int bytes);
/* The partition's bytes in use and high-water mark; 0 if never seen. */
unsigned int ico_heap_stats_used(const void *part);
unsigned int ico_heap_stats_high_water(const void *part);
/* Prints every partition's figures to stderr (tests). */
void ico_heap_stats_dump(void);
/* Forgets every partition's figures (tests). */
void ico_heap_stats_reset(void);

#endif /* ICO_PLATFORM_ARENA_H */
