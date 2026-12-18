/*
 * port/platform/arena.c
 *
 * The simulated EE main RAM (arena.h) and the heap statistics.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arena.h"
#include "vm_reserve.h"

/* the Android AddressSanitizer test build (the end of this file) */
#if defined(__ANDROID__) && defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ARENA_ASAN 1
#endif
#endif

static unsigned char *arena;

static int arena_pinned;

/* eeword.h reads the base through this, without a call. It is set where the
   arena is created and must never change afterwards (ico_arena_init checks). */
unsigned char *ico_arena_cached_base;

int ico_arena_init(void)
{
    size_t want = (size_t)ICO_ARENA_EE_SIZE + ICO_ARENA_HEADROOM;
    size_t total = want + ICO_ARENA_ALIGN;
    uintptr_t p;
    void *m;

    if (arena != NULL) {
        return 0;
    }
    /* zero filled either way; the pinned base is already aligned */
    m = ico_vm_reserve((uintptr_t)ICO_ARENA_PIN_BASE, want, 1);
    if (m != NULL) {
        p = (uintptr_t)m;
        arena_pinned = 1;
    } else {
        m = ico_vm_reserve(0, total, 1);
        if (m == NULL) {
            fprintf(stderr, "arena: cannot map %lu bytes\n", (unsigned long)total);
            return -1;
        }
        fprintf(stderr, "arena: pinned base unavailable, save states will relocate\n");
        p = ((uintptr_t)m + ICO_ARENA_ALIGN - 1) & ~(uintptr_t)(ICO_ARENA_ALIGN - 1);
    }
    arena = (unsigned char *)p;
#ifdef ARENA_ASAN
    ico_heap_asan_install();
#endif
    if (ico_arena_cached_base != NULL && ico_arena_cached_base != arena) {
        fprintf(stderr, "arena: the base changed\n");
        abort();
    }
    ico_arena_cached_base = arena;
    return 0;
}

unsigned char *ico_arena_base(void)
{
    return arena;
}

size_t ico_arena_size(void)
{
    return arena != NULL ? (size_t)ICO_ARENA_EE_SIZE + ICO_ARENA_HEADROOM : 0;
}

uintptr_t ico_arena_ee_addr(unsigned int ee)
{
    if (arena == NULL && ico_arena_init() != 0) {
        return 0;
    }
    return (uintptr_t)arena + ee;
}

int ico_arena_contains(const void *p, size_t n)
{
    uintptr_t a = (uintptr_t)p;
    uintptr_t b = (uintptr_t)arena;
    return arena != NULL && a >= b && n <= ico_arena_size() && a - b <= ico_arena_size() - n;
}

int ico_arena_pinned(void)
{
    return arena != NULL && arena_pinned;
}

/* --- Heap statistics ------------------------------------------------------- */

#define STATS_PARTS 32

typedef struct PartStats {
    const void *part;
    const char *name;
    unsigned int used;
    unsigned int high_water;
    unsigned int logged;
} PartStats;

static PartStats stats[STATS_PARTS];
static int n_stats;

static PartStats *stats_of(const void *part, int add)
{
    int i;
    for (i = 0; i < n_stats; i++) {
        if (stats[i].part == part) {
            return &stats[i];
        }
    }
    if (!add || n_stats == STATS_PARTS) {
        return NULL;
    }
    memset(&stats[n_stats], 0, sizeof stats[n_stats]);
    stats[n_stats].part = part;
    return &stats[n_stats++];
}

void ico_heap_stats_alloc(const void *part, const char *name, unsigned int bytes)
{
    PartStats *s = stats_of(part, 1);
    if (s == NULL) {
        return;
    }
    s->name = name;
    s->used += bytes;
    if (s->used > s->high_water) {
        s->high_water = s->used;
        if (s->high_water >= s->logged + ICO_HEAP_STATS_STEP) {
            s->logged = s->high_water;
            fprintf(stderr, "heap: \"%s\" high water %u KB\n", name != NULL ? name : "?",
                    s->high_water / 1024u);
        }
    }
}

void ico_heap_stats_free(const void *part, unsigned int bytes)
{
    PartStats *s = stats_of(part, 0);
    if (s == NULL) {
        return;
    }
    s->used = bytes > s->used ? 0 : s->used - bytes;
}

unsigned int ico_heap_stats_used(const void *part)
{
    PartStats *s = stats_of(part, 0);
    return s != NULL ? s->used : 0;
}

unsigned int ico_heap_stats_high_water(const void *part)
{
    PartStats *s = stats_of(part, 0);
    return s != NULL ? s->high_water : 0;
}

void ico_heap_stats_dump(void)
{
    int i;
    for (i = 0; i < n_stats; i++) {
        fprintf(stderr, "heap: \"%s\" in use %u KB, high water %u KB\n",
                stats[i].name != NULL ? stats[i].name : "?", stats[i].used / 1024u,
                stats[i].high_water / 1024u);
    }
}

void ico_heap_stats_reset(void)
{
    n_stats = 0;
}

/* --- The Android AddressSanitizer test build: where in the game's heap ---- */

#ifdef ARENA_ASAN
#include <sanitizer/asan_interface.h>

#include "diag_libs.h" /* ico_diag_raw_copy: the headers are poisoned */

/* the game's block header as the host lays it out (ico2/fumi/include/memory.h
   IosMemNode: 0x50 bytes with 8-byte pointers) */
typedef struct ArenaNode {
    char tag[16];
    char name[16];
    void *prev, *next, *free_prev, *free_next, *part;
    int size; /* the body's, in 16-byte units */
    int line;
} ArenaNode;

_Static_assert(sizeof(ArenaNode) == 0x50, "the game's block header on a 64-bit host");

#define ARENA_BACK (64u << 20) /* how far below an address its header is looked for */

/* What an address in the arena is to the game's allocator
   (ico2/fumi/ios/memory.c, whose marking this build has on): the nearest
   block header at or below it, found a quadword at a time by its tag, and
   the address's place in that block.  The allocator keeps the rounded size
   alone, so "past the asked size" is told by the poison: an allocated
   block's body is not poisoned up to the size its caller asked for. */
void ico_heap_asan_describe(const void *p, char *out, size_t n)
{
    const uintptr_t a = (uintptr_t)p;
    uintptr_t at = a & ~(uintptr_t)15;
    uintptr_t back;

    if (!ico_arena_contains(p, 1)) {
        snprintf(out, n, "not in the game's memory");
        return;
    }
    for (back = 0; back < ARENA_BACK && ico_arena_contains((const void *)(at - back), 0x50);
         back += 16) {
        ArenaNode h;
        int alloc;
        int len;
        uintptr_t body;
        size_t bytes;

        ico_diag_raw_copy(&h, (const void *)(at - back), 16);
        alloc = memcmp(h.tag, "<ALLOC>________", 16) == 0;
        if (!alloc && memcmp(h.tag, "<FREE AREA>____", 16) != 0) {
            continue;
        }
        ico_diag_raw_copy(&h, (const void *)(at - back), sizeof h);
        body = at - back + sizeof h;
        bytes = (size_t)(unsigned int)h.size << 4;
        /* a header's words left in a body since released are not a block:
           a block's next header follows its body, and holds the address */
        if (a >= body + bytes || (h.next != NULL && (uintptr_t)h.next != body + bytes)) {
            continue;
        }
        len = 11;
        while (len > 0 && h.name[len - 1] == ' ') {
            len--;
        }
        if (!alloc) {
            if (a < body) {
                snprintf(out, n, "in the header of a free area of %zu bytes (byte %zu of it)",
                         bytes, (size_t)(a - (at - back)));
            } else {
                snprintf(out, n, "in a free area of %zu bytes, %zu bytes into it", bytes,
                         (size_t)(a - body));
            }
        } else if (a < body) {
            snprintf(out, n,
                     "in the header (byte %zu of it) of a block of %zu bytes allocated by %.*s "
                     "line %d",
                     (size_t)(a - (at - back)), bytes, len, h.name, h.line);
        } else {
            snprintf(out, n,
                     "%zu bytes into a block of %zu bytes (rounded) allocated by %.*s line %d: "
                     "%s",
                     (size_t)(a - body), bytes, len, h.name, h.line,
                     __asan_address_is_poisoned(p)
                         ? "past the size its caller asked for"
                         : "inside what its caller asked for (a live block)");
        }
        return;
    }
    snprintf(out, n, "in no block the search found");
}

/* after each of the sanitizer's reports: the address's place in the game's
   heap, in the game's log */
static void arena_asan_report(const char *text)
{
    char words[256];
    const void *p = __asan_get_report_address();

    (void)text;
    if (ico_arena_contains(p, 1)) {
        ico_heap_asan_describe(p, words, sizeof words);
        fprintf(stderr, "heap: the sanitizer's report at %p (pc %p, %s of %zu): %s\n", p,
                __asan_get_report_pc(), __asan_get_report_access_type() ? "write" : "read",
                __asan_get_report_access_size(), words);
        fflush(stderr);
    }
}

void ico_heap_asan_install(void)
{
    __asan_set_error_report_callback(arena_asan_report);
}

/* ico2/seki/src/Packet.c pac_makePacket, this build alone: where the line
   list's end mark is about to be written.  The game writes it at twice the
   list's length from the block's start (its pointer has already walked the
   list), outside the block for a list of one line or more; the sanitizer
   reports the first such write of a run alone, this line names each. */
void ico_heap_asan_stray(const void *block, const void *at, int lines)
{
    char words[256];
    unsigned short was = 0;
    unsigned short last = 0;
    /* the record after the list's last, where the drawing looks for the
       mark (its word at 0xB8 of a 192-byte record) and the game never
       writes one */
    const unsigned char *end = (const unsigned char *)block + (size_t)lines * 192 + 0xB8;

    /* the mark clears the top three bits of the 16-bit word there */
    ico_heap_asan_describe(at, words, sizeof words);
    if (ico_arena_contains(at, sizeof was)) {
        ico_diag_raw_copy(&was, at, sizeof was);
    }
    if (lines >= 0 && ico_arena_contains(end, sizeof last)) {
        ico_diag_raw_copy(&last, end, sizeof last);
    }
    fprintf(stderr,
            "heap: line list end mark: %d lines at %p, the mark at %p (+%zu): %s; the word there "
            "0x%04x (%s); the list's own end record's word 0x%04x (%s)\n",
            lines, block, at, (size_t)((uintptr_t)at - (uintptr_t)block), words, was,
            (was & 0xe000) ? "the write changes it" : "the write changes nothing", last,
            (last & 0xe000) ? "not an end: the drawing reads on past the block"
                            : "reads as the end");
}
#endif
