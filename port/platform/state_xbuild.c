/*
 * port/platform/state_xbuild.c
 *
 * The "syms" section of a save state (state_xbuild.h): the save's
 * collection of every word that points into the program and what it points
 * into, the section's bytes, and a later build's check that builds the
 * translation or names what blocks it.
 */
#include "state_xbuild.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "code_hash.h"
#include "state_frames.h"
#include "state_grown.h"
#include "state_held.h"
#include "state_registry.h"
#include "xxh3.h"

/* --- the records ------------------------------------------------------------------ */

enum {
    H_MAGIC = 0,
    H_VERSION = 4,
    H_FLAGS = 8,
    H_RULES = 12,
    H_ARCH = 16,
    H_UNITS = 20,
    H_DATA = 24,
    H_POINTS = 28,
    H_BLOCKS = 32,
    H_STR = 36,
    H_LAYOUT = 40,
    H_UNNAMED = 48,
    H_VALUES = 56,
    H_LEFT = 60,
    H_BYTES = 64,
    /* version 3 */
    H_POOL = 64,  /* the windows' pool's bytes */
    H_LIST = 68,  /* the listed words nothing names */
    H_PAGES = 72, /* the page words (arm64) */
    H_PRODS = 76, /* their producers */
    H_BYTES3 = 80
};

#define UNIT_BYTES 48u
#define DATA_BYTES 48u /* 40 in a version 1 record: no input section */
#define DATA_BYTES_V1 40u
#define POINT_BYTES_V2 48u
#define POINT_BYTES 64u /* version 3 */
#define BLOCK_BYTES 40u
#define LIST_BYTES 40u
#define PAGE_BYTES 16u /* a page word: the word, its fiber, PG_* */
#define PROD_BYTES 24u /* a producer: its unit's old start, the page, the offset, the fiber */
/* a page word's flags */
#define PG_PROD 1u /* an ADRP of a function on its fiber's stack makes it */
#define PG_ORDINARY                                                                                \
    2u /* also an ordinary address: seen outside fibers' frames, a symbol,
                          block or start-up value at it */
#define PG_PLAIN                                                                                   \
    4u /* another fiber holds the word with no producer: there it is an
                          ordinary address, named so too (a load reads it per fiber) */

/* a unit record's flags */
#define XU_START 1u    /* a strict word at its start (a function pointer) */
#define XU_POSITION 2u /* a strict word inside it (a return address) */
#define XU_SOFT 4u     /* a word of a dead stack frame */
#define XU_UNIQUE 8u   /* its name is unique in the saving build */
/* from this bit on: how many functions of its name the saving build holds
   (0: a record from before it was kept) */
#define XU_COUNT_SHIFT 8
/* a data record's flags */
#define XD_EXACT 1u
#define XD_SECTION 2u /* the input section holding it: its size and the symbol's offset */
#define XD_MASKED                                                                                  \
    4u /* version 3: one of a repeated name in data read-only after loading,
                         told apart by its masked contents' hash (at 40) and its ordinal */
/* a point's kinds */
#define XP_SNAP 1u   /* aux: the byte offset of the value in the game's data range */
#define XP_TEXT 2u   /* version 2: content, a C string of at most ICO_XB_CONTENT bytes */
#define XP_WINDOW 3u /* version 3: a window of read-only data (state_xbuild.h) */
/* version 3, from v0.12.6: a word in the unwinder's tables, kept as the
   number it is (ico_xb_plain_section); its section's name at 40 */
#define XP_PLAIN 4u
/* a window's flags */
#define XW_TEXT 1u   /* a text */
#define XW_HASHED 2u /* the pool holds its prefix only: found by the hash */
#define XW_LSTART                                                                                  \
    4u /* a text that starts a literal (a NUL before it): found only where one starts */
#define XW_PIECE                                                                                   \
    8u /* the whole piece of a merged constant pool holding the word (its length the
          pool's piece): found only at a piece's place in this build's pool of that
          piece, where each value lies once (the symbol file's "pool" lines) */
/* the labels ico_xb_where keeps */
#define WHERE_MAX 1024
#define WHERE_BYTES 48

/* a text window found by its literal alone (ICO_XB_LITERAL_RULE; at the
   file's end) */
static int literal_place(const IcoStateImage *im, const uint32_t *freq, const IcoXbNow *now,
                         uint64_t old, const unsigned char *b, size_t stored, size_t at,
                         unsigned wf, uint64_t *place);

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

/* a byte run of a growable buffer: an empty one has a NULL pointer, and
 * memcpy's source is declared non-null (CI's UBSan on state_port) */
static void put_bytes(unsigned char *p, const void *src, size_t n)
{
    if (n != 0) {
        memcpy(p, src, n);
    }
}

static void put64(unsigned char *p, uint64_t v)
{
    put32(p, (uint32_t)v);
    put32(p + 4, (uint32_t)(v >> 32));
}

static uint32_t get32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint64_t get64(const unsigned char *p)
{
    return (uint64_t)get32(p) | (uint64_t)get32(p + 4) << 32;
}

/* --- saving ------------------------------------------------------------------------ */

typedef struct SnapPair {
    uint64_t value;
    uint64_t off; /* bytes from the game data range's start */
} SnapPair;

typedef struct FrameWord {
    uint64_t w;
    uint32_t fiber;
    uint16_t kind; /* 0 in the code (a return address), 1 a page-aligned word outside it */
    /* 1: held in the fiber's control page outside its saved registers (a
       field such as minicoro's func or dealloc_cb: a function pointer, never
       a frame's return address; ico_xb_frames_outside) */
    uint16_t outside;
} FrameWord;

typedef struct BlockRec {
    const char *name;
    uint64_t size, addr, offset;
    unsigned flags;
} BlockRec;

struct IcoXbRefs {
    IcoXbProc p;   /* its image as the table places it (ico_xb_image) */
    uint64_t *key; /* open addressing over ICO_XB_MAX_VALUES slots; 0 empty */
    uint8_t *strict;
    uint16_t *lab; /* each word's first sighting: its label and address */
    uint64_t *at;
    char (*labels)[WHERE_BYTES];
    unsigned n_labels;
    uint16_t cur_label;
    uint64_t cur_at;
    uint32_t fiber; /* the scans read this fiber's registers and stack (ico_xb_frames; 0 none) */
    int outside;    /* ico_xb_frames_outside */
    int a64;        /* the table's code is arm64: page words (state_xbuild.h) */
    FrameWord *fw;  /* each fiber's return addresses and page-aligned words */
    size_t n_fw, cap_fw;
    int fw_failed;
    size_t n_vals;
    int overflow;
    BlockRec block[ICO_XB_MAX_BLOCKS];
    int n_blocks;
    SnapPair *snap;
    size_t n_snap;
    /* a legacy read (IcoXbProc.legacy): where the version's read-only bytes
       lie (its addresses plus delta) and its record's units' code hashes,
       by old start */
    int64_t delta;
    uint64_t *uh; /* n_uh pairs: start, hash; sorted */
    size_t n_uh;
};

static int snap_cmp(const void *a, const void *b)
{
    const SnapPair *x = (const SnapPair *)a, *y = (const SnapPair *)b;

    if (x->value != y->value) {
        return x->value < y->value ? -1 : 1;
    }
    return x->off < y->off ? -1 : x->off > y->off;
}

static int in_image(const IcoXbProc *p, uint64_t w)
{
    return w >= p->image.lo && w <= p->image.hi;
}

static int uh_cmp(const void *a, const void *b)
{
    const uint64_t x = ((const uint64_t *)a)[0], y = ((const uint64_t *)b)[0];

    return x < y ? -1 : x > y;
}

/* a legacy read: the version's read-only data is its text runs' copy (the
   only read-only range), and the table's code hashes of the version's
   functions (the table's rules, 2 to ICO_CODE_HASH_RULES:
   tools/state_legacy_table.py) stand for the code this process cannot
   read; the record it makes says those rules, so the load compares this
   build's code under them */
static int legacy_begin(IcoXbRefs *r)
{
    const IcoXbLegacy *lg = r->p.legacy;
    size_t i;

    r->p.image.n_ro = 1;
    r->p.image.ro_lo[0] = lg->old_lo + lg->lt->ro_lo;
    r->p.image.ro_hi[0] = lg->old_lo + lg->lt->ro_hi;
    r->delta = (int64_t)((uint64_t)(uintptr_t)lg->lt->ro - r->p.image.ro_lo[0]);
    if (lg->lt->hash_rules < 2 || lg->lt->hash_rules > ICO_CODE_HASH_RULES) {
        return -1; /* the caller says so (state_host.c legacy_record checks it first) */
    }
    r->uh = (uint64_t *)malloc((lg->lt->n_hash ? lg->lt->n_hash : 1) * 2 * sizeof *r->uh);
    if (r->uh == NULL) {
        return -1;
    }
    for (i = 0; i < lg->lt->n_hash; i++) {
        r->uh[2 * i] = lg->old_lo + lg->lt->hash[3 * i];
        r->uh[2 * i + 1] = lg->lt->hash[3 * i + 2];
    }
    r->n_uh = lg->lt->n_hash;
    if (r->n_uh > 1) {
        qsort(r->uh, r->n_uh, 2 * sizeof *r->uh, uh_cmp);
    }
    return 0;
}

/* a unit's code hash: this process's code, or for a legacy read the
   record's (*missing set when it holds none) */
static uint64_t unit_hash(const IcoXbRefs *r, IcoSymTab *t, const IcoSymUnit *u, int *missing)
{
    size_t lo = 0, hi = r->n_uh;

    if (r->p.legacy == NULL) {
        return ico_symtab_unit_hash(t, u);
    }
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;

        if (r->uh[2 * mid] < u->start) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo < r->n_uh && r->uh[2 * lo] == u->start) {
        return r->uh[2 * lo + 1];
    }
    *missing = 1;
    return 0;
}

static int old_of(const IcoXbRefs *r, const IcoSymTab *ot, uint64_t T, uint64_t *old);

/* a legacy read's start-up words: this build's, each placed back in the
   version by name (old_of).  The pairing is the name rule's own, so a word
   it names translates to what its name would give; it names a word no
   unique name does (a repeated name's data, which a legacy read cannot
   tell by contents).  A start-up word that cannot be placed back is left
   out (a word only it could name stays unnamed: refused). */
static void legacy_snap(IcoXbRefs *r)
{
    const IcoXbLegacy *lg = r->p.legacy;
    size_t i;

    if (lg->now_snap == NULL || lg->now_snap_words == 0 || lg->now_tab == NULL ||
        r->p.tab == NULL) {
        return;
    }
    r->snap = (SnapPair *)malloc(lg->now_snap_words * sizeof *r->snap);
    if (r->snap == NULL) {
        return;
    }
    for (i = 0; i < lg->now_snap_words; i++) {
        const uint64_t T = lg->now_snap[i];
        uint64_t old;

        if (T != 0 && ico_symtab_unit_at(lg->now_tab, T) == NULL &&
            ico_symtab_data_at(lg->now_tab, T) != NULL && old_of(r, r->p.tab, T, &old) &&
            in_image(&r->p, old)) {
            r->snap[r->n_snap].value = old;
            r->snap[r->n_snap].off = (uint64_t)i * 8u;
            r->n_snap++;
        }
    }
    if (r->n_snap > 1) {
        qsort(r->snap, r->n_snap, sizeof *r->snap, snap_cmp);
    }
}

IcoXbRefs *ico_xb_begin(const IcoXbProc *p)
{
    IcoXbRefs *r = (IcoXbRefs *)calloc(1, sizeof *r);
    size_t i;

    if (r == NULL) {
        return NULL;
    }
    r->p = *p;
    ico_xb_image(p->tab, &r->p.image);
    if (p->legacy != NULL && legacy_begin(r) != 0) {
        free(r->uh);
        free(r);
        return NULL;
    }
    r->key = (uint64_t *)calloc(ICO_XB_MAX_VALUES, sizeof *r->key);
    r->strict = (uint8_t *)calloc(ICO_XB_MAX_VALUES, 1);
    r->lab = (uint16_t *)calloc(ICO_XB_MAX_VALUES, sizeof *r->lab);
    r->at = (uint64_t *)calloc(ICO_XB_MAX_VALUES, sizeof *r->at);
    r->labels = (char (*)[WHERE_BYTES])calloc(WHERE_MAX, WHERE_BYTES);
    if (r->key == NULL || r->strict == NULL || r->lab == NULL || r->at == NULL ||
        r->labels == NULL) {
        free(r->key);
        free(r->strict);
        free(r->lab);
        free(r->at);
        free(r->labels);
        free(r->uh);
        free(r);
        return NULL;
    }
    r->n_labels = 1; /* 0: not known */
    r->a64 = p->tab != NULL && p->tab->env.arch == ICO_CODE_A64;
    /* the game data's start-up words that point into the image, by value
       (the first offset of each value wins) */
    if (p->legacy != NULL) {
        legacy_snap(r);
    } else if (p->snap != NULL && p->snap_words > 0) {
        r->snap = (SnapPair *)malloc(p->snap_words * sizeof *r->snap);
        if (r->snap != NULL) {
            for (i = 0; i < p->snap_words; i++) {
                if (p->snap[i] != 0 && in_image(p, p->snap[i])) {
                    r->snap[r->n_snap].value = p->snap[i];
                    r->snap[r->n_snap].off = (uint64_t)i * 8u;
                    r->n_snap++;
                }
            }
            if (r->n_snap > 1) { /* an empty list's array is NULL */
                qsort(r->snap, r->n_snap, sizeof *r->snap, snap_cmp);
            }
        }
    }
    return r;
}

static size_t slot_of(uint64_t w)
{
    uint64_t h = w * 0x9E3779B97F4A7C15ull;

    return (size_t)(h >> 46) & (ICO_XB_MAX_VALUES - 1);
}

void ico_xb_word(IcoXbRefs *r, uint64_t w, int strict)
{
    size_t s;

    if (w == 0 || !in_image(&r->p, w)) {
        return;
    }
    s = slot_of(w);
    while (r->key[s] != 0 && r->key[s] != w) {
        s = (s + 1) & (ICO_XB_MAX_VALUES - 1);
    }
    if (r->key[s] == 0) {
        if (r->n_vals >= ICO_XB_MAX_VALUES / 4 * 3) {
            r->overflow = 1;
            return;
        }
        r->key[s] = w;
        r->lab[s] = r->cur_label;
        r->at[s] = r->cur_at;
        r->n_vals++;
    }
    if (strict) {
        /* 1 strict, 2 in a fiber's frames, 4 outside them */
        r->strict[s] |= (uint8_t)(1u | (r->fiber != 0 ? 2u : 4u));
        if (r->fiber != 0 && r->a64) {
            const int code = w >= r->p.image.text_lo && w < r->p.image.text_hi;

            if (code || (w & 0xFFFu) == 0) {
                if (r->n_fw == r->cap_fw) {
                    const size_t cap = r->cap_fw ? r->cap_fw * 2 : 1024;
                    FrameWord *q = (FrameWord *)realloc(r->fw, cap * sizeof *q);

                    if (q == NULL) {
                        r->fw_failed = 1;
                        return;
                    }
                    r->fw = q;
                    r->cap_fw = cap;
                }
                r->fw[r->n_fw].w = w;
                r->fw[r->n_fw].fiber = r->fiber;
                r->fw[r->n_fw].kind = code ? 0u : 1u;
                r->fw[r->n_fw].outside = r->outside ? 1u : 0u;
                r->n_fw++;
            }
        }
    }
}

void ico_xb_frames(IcoXbRefs *r, int fiber)
{
    r->fiber = fiber > 0 ? (uint32_t)fiber : 0u;
    r->outside = 0;
}

void ico_xb_frames_outside(IcoXbRefs *r, int outside)
{
    r->outside = outside != 0;
}

void ico_xb_where(IcoXbRefs *r, const char *what)
{
    if (r->n_labels >= WHERE_MAX) {
        r->cur_label = 0;
        return;
    }
    snprintf(r->labels[r->n_labels], WHERE_BYTES, "%s", what);
    r->cur_label = (uint16_t)r->n_labels++;
}

void ico_xb_scan(IcoXbRefs *r, const void *p, size_t n, uint64_t addr, int strict)
{
    const unsigned char *b = (const unsigned char *)p;
    size_t at = (size_t)(((addr + 7u) & ~(uint64_t)7u) - addr);

    if (p == NULL) {
        return;
    }
    for (; at + 8 <= n; at += 8) {
        uint64_t w;

        memcpy(&w, b + at, sizeof w);
        if (w >= r->p.image.lo && w <= r->p.image.hi) {
            r->cur_at = addr + at;
            ico_xb_word(r, w, strict);
        }
    }
    r->cur_at = 0;
}

void ico_xb_block(IcoXbRefs *r, const char *name, uint64_t size, unsigned flags, uint64_t addr,
                  uint64_t offset)
{
    BlockRec *b;

    if (r->n_blocks == ICO_XB_MAX_BLOCKS) {
        r->overflow = 1;
        return;
    }
    b = &r->block[r->n_blocks++];
    b->name = name;
    b->size = size;
    b->flags = flags;
    b->addr = addr;
    b->offset = offset;
}

static int in_game(const uint64_t lo[2], const uint64_t hi[2], uint64_t w)
{
    return (lo[0] < hi[0] && w >= lo[0] && w <= hi[0]) ||
           (lo[1] < hi[1] && w >= lo[1] && w <= hi[1]);
}

/* --- read-only data and its windows ------------------------------------------------- */

/* the read-only range holding w: 1 and the range (a range's end is the
   next section's start, Android's .text after its read-only data, so a
   word there is not the range's) */
static int ro_range(const IcoStateImage *im, uint64_t w, uint64_t *lo, uint64_t *hi)
{
    int i;

    for (i = 0; i < im->n_ro; i++) {
        if (w >= im->ro_lo[i] && w < im->ro_hi[i]) {
            *lo = im->ro_lo[i];
            *hi = im->ro_hi[i];
            return 1;
        }
    }
    return 0;
}

/* the text at w: the bytes up to the first NUL before hi, none of them a
   control character but tab, newline, carriage return and escape (a C
   string literal in any encoding); its length with the NUL, or 0 */
static size_t text_len(uint64_t w, uint64_t hi, int64_t delta)
{
    const unsigned char *p = (const unsigned char *)(uintptr_t)(w + (uint64_t)delta);
    const size_t n = (size_t)(hi - w);
    size_t i;

    for (i = 0; i < n; i++) {
        const unsigned char c = p[i];

        if (c == 0) {
            return i + 1;
        }
        if (c < 0x20 && c != '\t' && c != '\n' && c != '\r' && c != 0x1b) {
            return 0;
        }
    }
    return 0;
}

/* each byte value's count over the image's read-only data */
static void ro_freq(const IcoStateImage *im, int64_t delta, uint32_t freq[256])
{
    int i;

    memset(freq, 0, 256 * sizeof *freq);
    for (i = 0; i < im->n_ro; i++) {
        const unsigned char *p = (const unsigned char *)(uintptr_t)(im->ro_lo[i] + (uint64_t)delta);
        const unsigned char *end =
            (const unsigned char *)(uintptr_t)(im->ro_hi[i] + (uint64_t)delta);

        for (; p < end; p++) {
            freq[*p]++;
        }
    }
}

/* The places in the image's read-only data where the n bytes b start a run
   of len bytes (len >= n) inside one range, whose XXH3-64 is `hash` when
   `hashed`: their count, at most `stop`, and the first.  The search
   anchors on the window's rarest byte (freq: ro_freq).  The image's bytes
   lie at its addresses plus delta (0 but for a legacy table's copy). */
static unsigned find_in(const IcoStateImage *im, int64_t delta, const uint32_t *freq,
                        const unsigned char *b, size_t n, size_t len, int hashed, uint64_t hash,
                        int lstart, unsigned stop, uint64_t *first)
{
    size_t k = 0, i;
    unsigned c = 0;
    int r;

    *first = 0;
    if (n == 0 || len < n) {
        return 0;
    }
    for (i = 1; i < n; i++) {
        if (freq[b[i]] < freq[b[k]]) {
            k = i;
        }
    }
    for (r = 0; r < im->n_ro; r++) {
        const unsigned char *lo =
            (const unsigned char *)(uintptr_t)(im->ro_lo[r] + (uint64_t)delta);
        const unsigned char *hi =
            (const unsigned char *)(uintptr_t)(im->ro_hi[r] + (uint64_t)delta);
        const unsigned char *p, *last;

        if (hi <= lo || (size_t)(hi - lo) < len) {
            continue;
        }
        p = lo + k;
        last = hi - len + k; /* the anchor's last place */
        while (p <= last) {
            const unsigned char *q = (const unsigned char *)memchr(p, b[k], (size_t)(last - p) + 1);
            const unsigned char *at;

            if (q == NULL) {
                break;
            }
            at = q - k;
            if (memcmp(at, b, n) == 0 && (!hashed || xxh3_64(at, len) == hash) &&
                (!lstart || (at > lo && at[-1] == 0))) {
                if (c == 0) {
                    *first = (uint64_t)(uintptr_t)at - (uint64_t)delta;
                }
                if (++c >= stop) {
                    return c;
                }
            }
            p = q + 1;
        }
    }
    return c;
}

/* Where each 4 bytes lie in the read-only data: every whole 4-byte block,
   counted from its range's start, in a bucket by its value's hash.  Any run
   of 7 bytes or more covers a whole block wherever it lies (one of 6, but
   for one way it can lie: ro_index_count), so its places are found among
   the few blocks of one bucket (one for each of the 4 ways it can lie on
   the blocks) instead of by reading all of the data.  Made
   for a record that has many words to search for (window_of) and freed with
   it: one 4-byte place a block, about the data's own size. */
#define RO_INDEX_BITS 20
#define RO_INDEX_LEAST 6u

typedef struct RoIndex {
    uint32_t *first;                       /* a bucket's first place in at; one more at the end */
    uint32_t *at;                          /* block numbers */
    uint32_t base[ICO_STATE_IMAGE_RO + 1]; /* a range's first block number */
} RoIndex;

static uint32_t value_bucket(uint32_t v)
{
    return (v * 0x9E3779B1u) >> (32 - RO_INDEX_BITS);
}

static void ro_index_free(RoIndex *x)
{
    if (x != NULL) {
        free(x->first);
        free(x->at);
        free(x);
    }
}

/* NULL when no memory (the caller reads the data instead) */
static RoIndex *ro_index_make(const IcoStateImage *im, int64_t delta)
{
    RoIndex *x = (RoIndex *)calloc(1, sizeof *x);
    uint64_t n = 0;
    uint32_t i, sum = 0;
    int r;

    if (x == NULL) {
        return NULL;
    }
    for (r = 0; r < im->n_ro; r++) {
        x->base[r] = (uint32_t)n;
        n += im->ro_hi[r] > im->ro_lo[r] ? (im->ro_hi[r] - im->ro_lo[r]) / 4 : 0;
    }
    x->base[r] = (uint32_t)n;
    x->first = (uint32_t *)calloc(((size_t)1 << RO_INDEX_BITS) + 1, sizeof *x->first);
    x->at = n < 0xFFFFFFFFu ? (uint32_t *)malloc((size_t)(n ? n : 1) * sizeof *x->at) : NULL;
    if (x->first == NULL || x->at == NULL) {
        ro_index_free(x);
        return NULL;
    }
    for (r = 0; r < im->n_ro; r++) {
        const unsigned char *p = (const unsigned char *)(uintptr_t)(im->ro_lo[r] + (uint64_t)delta);

        for (i = x->base[r]; i < x->base[r + 1]; i++, p += 4) {
            x->first[value_bucket(get32(p))]++;
        }
    }
    for (i = 0; i <= (uint32_t)1 << RO_INDEX_BITS; i++) {
        sum += x->first[i];
        x->first[i] = sum; /* the bucket's end; filling it backwards leaves its start */
    }
    for (r = im->n_ro - 1; r >= 0; r--) {
        const unsigned char *lo =
            (const unsigned char *)(uintptr_t)(im->ro_lo[r] + (uint64_t)delta);

        for (i = x->base[r + 1]; i-- > x->base[r];) {
            x->at[--x->first[value_bucket(get32(lo + (size_t)(i - x->base[r]) * 4))]] = i;
        }
    }
    return x;
}

/* the places of the n bytes b among the blocks of bucket h, b's byte `off`
   lying at the block's start: added to *c, 1 when that makes 2 */
static int ro_index_bucket(const RoIndex *x, const IcoStateImage *im, int64_t delta,
                           const unsigned char *b, size_t n, size_t off, uint32_t h, unsigned *c)
{
    uint32_t k;

    for (k = x->first[h]; k < x->first[h + 1]; k++) {
        const uint32_t blk = x->at[k];
        const unsigned char *lo;
        uint64_t at;
        int r = 0;

        while (blk >= x->base[r + 1]) {
            r++;
        }
        at = (uint64_t)(blk - x->base[r]) * 4;
        if (at < off || at - off + n > im->ro_hi[r] - im->ro_lo[r]) {
            continue;
        }
        lo = (const unsigned char *)(uintptr_t)(im->ro_lo[r] + (uint64_t)delta);
        if (memcmp(lo + (at - off), b, n) == 0 && ++*c >= 2) {
            return 1;
        }
    }
    return 0;
}

/* find_in's count for the n bytes b (RO_INDEX_LEAST or more), at most 2 */
static unsigned ro_index_count(const RoIndex *x, const IcoStateImage *im, int64_t delta,
                               const unsigned char *b, size_t n)
{
    unsigned c = 0;
    size_t way;

    for (way = 0; way < 4 && way + 4 <= n; way++) {
        size_t o, best = way;
        uint32_t least = 0xFFFFFFFFu;

        /* of the blocks the run covers lying this way, the one with the
           fewest places */
        for (o = way; o + 4 <= n && least > 4; o += 4) {
            const uint32_t h = value_bucket(get32(b + o)), m = x->first[h + 1] - x->first[h];

            if (m < least) {
                least = m;
                best = o;
            }
        }
        if (ro_index_bucket(x, im, delta, b, n, best, value_bucket(get32(b + best)), &c)) {
            return c;
        }
    }
    if (n == 6) {
        /* the fourth way covers no whole block: the last 3 bytes begin one,
           whatever its fourth byte is, or end the range */
        const uint32_t v = (uint32_t)b[3] | (uint32_t)b[4] << 8 | (uint32_t)b[5] << 16;
        uint32_t last, seen[256];
        int r, i;

        for (last = 0; last < 256; last++) {
            const uint32_t h = value_bucket(v | last << 24);

            /* two values in one bucket: its places are counted once */
            for (i = 0; i < (int)last && seen[i] != h; i++) {}
            seen[last] = h;
            if (i == (int)last && ro_index_bucket(x, im, delta, b, n, 3, h, &c)) {
                return c;
            }
        }
        for (r = 0; r < im->n_ro; r++) {
            const uint64_t size = im->ro_hi[r] > im->ro_lo[r] ? im->ro_hi[r] - im->ro_lo[r] : 0;

            if (size >= 6 && size % 4 == 3 &&
                memcmp((const unsigned char *)(uintptr_t)(im->ro_hi[r] + (uint64_t)delta) - 6, b,
                       6) == 0 &&
                ++c >= 2) {
                return c;
            }
        }
    }
    return c;
}

/* The window of the word w in its read-only range [rlo, rhi) (a text of
   tl bytes, or tl 0): grown both ways, doubling, until its bytes occur
   once in the image's read-only data.  1 and [*a, *z), or 0 when not even
   the whole range is unique.  x (NULL: none) finds them without reading all
   of that data; *passes counts the searches that did read it all. */
static int grow_window(const IcoStateImage *im, int64_t delta, const uint32_t *freq,
                       const RoIndex *x, uint64_t w, uint64_t rlo, uint64_t rhi, size_t tl,
                       uint64_t *a, uint64_t *z, unsigned *passes)
{
    uint64_t lo, hi, first;

    if (tl > 0) {
        lo = w;
        hi = w + tl;
    } else {
        lo = w - rlo > 8 ? w - 8 : rlo;
        hi = rhi - w > 8 ? w + 8 : rhi; /* w < rhi: never empty */
    }
    for (;;) {
        const uint64_t ext = hi - lo;
        const unsigned char *b = (const unsigned char *)(uintptr_t)(lo + (uint64_t)delta);
        unsigned c;

        if (x != NULL && ext >= RO_INDEX_LEAST) {
            c = ro_index_count(x, im, delta, b, (size_t)ext);
        } else {
            c = find_in(im, delta, freq, b, (size_t)ext, (size_t)ext, 0, 0, 0, 2, &first);
            *passes += c < 2;
        }
        if (c == 1) {
            *a = lo;
            *z = hi;
            return 1;
        }
        if (lo == rlo && hi == rhi) {
            return 0;
        }
        lo = lo - rlo > ext ? lo - ext : rlo;
        hi = rhi - hi > ext ? hi + ext : rhi;
    }
}

/* one word's window as grow_window told it; a == z: none is unique */
typedef struct KeptWindow {
    uint64_t w; /* 0: a free place */
    uint64_t a, z;
} KeptWindow;

struct IcoXbWindows {
    KeptWindow *e; /* open addressing over cap (a power of two) places */
    size_t n, cap;
    /* the read-only data the windows and the counts are of */
    int n_ro;
    uint64_t ro_lo[ICO_STATE_IMAGE_RO], ro_hi[ICO_STATE_IMAGE_RO];
    int have_freq;
    uint32_t freq[256]; /* ro_freq */
};

IcoXbWindows *ico_xb_windows_create(void)
{
    return (IcoXbWindows *)calloc(1, sizeof(IcoXbWindows));
}

void ico_xb_windows_free(IcoXbWindows *k)
{
    if (k != NULL) {
        free(k->e);
        free(k);
    }
}

/* k made ready for the image: emptied when it held another's */
static void kept_begin(IcoXbWindows *k, const IcoStateImage *im)
{
    const size_t n = (size_t)im->n_ro * sizeof im->ro_lo[0];

    if (k->n_ro == im->n_ro && memcmp(k->ro_lo, im->ro_lo, n) == 0 &&
        memcmp(k->ro_hi, im->ro_hi, n) == 0) {
        return;
    }
    free(k->e);
    memset(k, 0, sizeof *k);
    k->n_ro = im->n_ro;
    memcpy(k->ro_lo, im->ro_lo, n);
    memcpy(k->ro_hi, im->ro_hi, n);
}

/* the word's place in k's table, or the free one it would take (cap > n) */
static KeptWindow *kept_place(const IcoXbWindows *k, uint64_t w)
{
    size_t s = (size_t)((w * 0x9E3779B97F4A7C15ull) >> 32) & (k->cap - 1);

    while (k->e[s].w != 0 && k->e[s].w != w) {
        s = (s + 1) & (k->cap - 1);
    }
    return &k->e[s];
}

/* one more window kept; not when memory runs out (it is searched for again) */
static void kept_add(IcoXbWindows *k, uint64_t w, uint64_t a, uint64_t z)
{
    KeptWindow *q;

    if (k->n >= k->cap / 2) {
        const IcoXbWindows old = *k;
        const size_t cap = k->cap ? k->cap * 2 : 1024;
        KeptWindow *e = (KeptWindow *)calloc(cap, sizeof *e);
        size_t i;

        if (e == NULL) {
            return;
        }
        k->e = e;
        k->cap = cap;
        for (i = 0; i < old.cap; i++) {
            if (old.e[i].w != 0) {
                *kept_place(k, old.e[i].w) = old.e[i];
            }
        }
        free(old.e);
    }
    q = kept_place(k, w);
    k->n += q->w == 0;
    q->w = w;
    q->a = a;
    q->z = z;
}

/* the searches of one record that read the data before the index is made:
   making it costs a few of them */
#define SEARCHES_WITHOUT_INDEX 8u

/* grow_window through the windows kept (k NULL: none are): the byte counts
   made at the first search (*freq: this record's own, without k), the index
   (*x, this record's) once the record has more than a few words to search
   for (not a legacy record: legacy), the word counted in st.  1 and
   [*a, *z), 0 when none is unique, -1 (no memory). */
static int window_of(IcoXbWindows *k, const IcoStateImage *im, int64_t delta, int legacy,
                     uint32_t **freq, RoIndex **x, uint64_t w, uint64_t rlo, uint64_t rhi,
                     size_t tl, uint64_t *a, uint64_t *z, IcoXbStats *st)
{
    const uint32_t *f;
    int found;

    if (k != NULL && k->cap != 0) {
        const KeptWindow *q = kept_place(k, w);

        if (q->w == w) {
            st->known++;
            *a = q->a;
            *z = q->z;
            return q->a != q->z;
        }
    }
    if (k != NULL) {
        if (!k->have_freq) {
            ro_freq(im, delta, k->freq);
            st->passes++;
            k->have_freq = 1;
        }
        f = k->freq;
    } else {
        if (*freq == NULL) {
            *freq = (uint32_t *)malloc(256 * sizeof **freq);
            if (*freq == NULL) {
                return -1;
            }
            ro_freq(im, delta, *freq);
            st->passes++;
        }
        f = *freq;
    }
    if (!legacy && st->searched == SEARCHES_WITHOUT_INDEX) {
        *x = ro_index_make(im, delta); /* NULL (no memory): the data is read */
        st->passes += 2;
    }
    st->searched++;
    found = grow_window(im, delta, f, *x, w, rlo, rhi, tl, a, z, &st->passes);
    if (k != NULL) {
        kept_add(k, w, found ? *a : 0, found ? *z : 0);
    }
    return found;
}

/* A window that is the whole piece of a merged constant pool (XW_PIECE):
   its places among the pieces of this build's pools of that piece (each
   value lies once in a pool, so 1 is the constant itself, never a twin);
   the count (0, 1, or 2 for more) and the first, or 3 when this build has
   no pool of that piece (the caller then searches by the bytes). */
static unsigned find_piece(const IcoSymTab *t, const unsigned char *b, size_t n, size_t len,
                           int hashed, uint64_t hash, uint64_t *first)
{
    unsigned c = 0;
    int any = 0;
    size_t i;

    *first = 0;
    if (t == NULL || n == 0 || len < n) {
        return 3;
    }
    for (i = 0; i < t->n_pool; i++) {
        const IcoSymPool *pl = &t->pool[i];
        uint64_t off;

        if (pl->piece != len) {
            continue;
        }
        any = 1;
        for (off = 0; off + len <= pl->size; off += len) {
            const unsigned char *at = (const unsigned char *)(uintptr_t)(pl->start + off);

            if (memcmp(at, b, n) == 0 && (!hashed || xxh3_64(at, len) == hash)) {
                if (c++ == 0) {
                    *first = pl->start + off;
                }
                if (c >= 2) {
                    return 2;
                }
            }
        }
    }
    return any ? c : 3;
}

void ico_xb_image(const IcoSymTab *t, IcoStateImage *im)
{
    uint64_t lo, hi, ro_end;

    if (t == NULL || !t->code_from || t->code_hi <= t->code_lo) {
        return;
    }
    lo = im->text_lo;
    hi = im->text_hi;
    if (t->code_lo < lo || t->code_hi > hi || (t->code_lo == lo && t->code_hi == hi)) {
        return;
    }
    im->text_lo = t->code_lo;
    im->text_hi = t->code_hi;
    ro_end = t->code_lo;
    {
        /* the dynamic linker's tables (.dynsym, .dynstr, .gnu.hash, .rela.dyn,
           the notes) before the read-only data: no program pointer aims there,
           and .dynstr spells every exported function's name, which a text
           window would otherwise find twice; and the unwind and exception
           tables after it (.eh_frame, .eh_frame_hdr, .gcc_except_table):
           the unwinder's data, which no C pointer aims into, whose bytes can
           spell a short text (v0.11.9-rc5's "/8" lay in .eh_frame too) */
        static const char *const dyn[] = {".dyn",    ".gnu",      ".rela",
                                          ".rel.",   ".note",     ".hash",
                                          ".interp", ".eh_frame", ".gcc_except_table"};
        uint64_t first = t->code_lo, end = 0;
        size_t i, j;

        for (i = 0; i < t->n_sec; i++) {
            const IcoSymSec *s = &t->sec[i];
            const char *nm = ico_symtab_name(t, s->name);
            int skip = 0;

            if (s->code || s->start < lo || s->start >= t->code_lo) {
                continue;
            }
            for (j = 0; j < sizeof dyn / sizeof dyn[0]; j++) {
                skip |= strncmp(nm, dyn[j], strlen(dyn[j])) == 0;
            }
            if (!skip && s->start < first) {
                first = s->start;
            }
            if (!skip && s->start + s->size > end) {
                end = s->start + s->size;
            }
        }
        if (first < t->code_lo) {
            lo = first;
            ro_end = end > first && end < t->code_lo ? end : t->code_lo;
        }
    }
    if (lo < t->code_lo && im->n_ro < ICO_STATE_IMAGE_RO) {
        im->ro_lo[im->n_ro] = lo;
        im->ro_hi[im->n_ro] = ro_end;
        im->n_ro++;
    }
    if (t->code_hi < hi && im->n_ro < ICO_STATE_IMAGE_RO) {
        im->ro_lo[im->n_ro] = t->code_hi;
        im->ro_hi[im->n_ro] = hi;
        im->n_ro++;
    }
}

int ico_xb_plain_section(const char *name)
{
    /* exact names: a linked library's output sections (lld and GNU ld) */
    static const char *const plain[] = {".eh_frame", ".eh_frame_hdr", ".gcc_except_table"};
    size_t i;

    for (i = 0; name != NULL && i < sizeof plain / sizeof plain[0]; i++) {
        if (strcmp(name, plain[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

const char *ico_xb_why_text(unsigned reason)
{
    switch (reason) {
    case ICO_XB_WHY_CODE:
        return "in the code but in no function";
    case ICO_XB_WHY_DATA:
        return "in writable data that no block or variable of a unique name holds";
    case ICO_XB_WHY_READONLY:
        return "in read-only data whose bytes repeat even across their whole range";
    case ICO_XB_WHY_IMAGE:
        return "in the image outside every section the symbol file names";
    case ICO_XB_WHY_NUMBER:
        return "in read-only data but no text, where a number can lie (kept as one)";
    }
    return "named by nothing";
}

typedef struct Out {
    unsigned char *p;
    size_t n, cap;
    int failed;
} Out;

static unsigned char *out_grow(Out *o, size_t k)
{
    if (o->failed) {
        return NULL;
    }
    if (o->n + k > o->cap) {
        size_t cap = o->cap ? o->cap : 65536;
        unsigned char *q;

        while (cap < o->n + k) {
            cap *= 2;
        }
        q = (unsigned char *)realloc(o->p, cap);
        if (q == NULL) {
            o->failed = 1;
            return NULL;
        }
        o->p = q;
        o->cap = cap;
    }
    o->n += k;
    return o->p + o->n - k;
}

static uint32_t str_put(Out *s, const char *name)
{
    const size_t k = strlen(name) + 1;
    const uint32_t at = (uint32_t)s->n;
    unsigned char *q = out_grow(s, k);

    if (q != NULL) {
        memcpy(q, name, k);
    }
    return at;
}

/* A data symbol read-only once loaded: in the image's read-only data, or in
   a section the file names .data.rel.ro* (relocated pointers, then never
   written), .rodata* or .rdata*.  Its bytes are the build's own, the same
   at every run but for the pointers. */
static int settled(const IcoSymTab *t, const IcoStateImage *im, const IcoSymData *d, int r_legacy)
{
    uint64_t lo, hi;
    const IcoSymSec *s;

    if (!d->exact || d->size == 0 || r_legacy) {
        return 0;
    }
    if (ro_range(im, d->start, &lo, &hi) && d->start + d->size <= hi) {
        return 1;
    }
    s = ico_symtab_section_at(t, d->start);
    if (s == NULL || d->start + d->size > s->start + s->size) {
        return 0;
    }
    {
        const char *n = ico_symtab_name(t, s->name);

        return strncmp(n, ".data.rel.ro", 12) == 0 || strncmp(n, ".rodata", 7) == 0 ||
               strncmp(n, ".rdata", 6) == 0;
    }
}

/* XXH3-64 of the n bytes at `at` with every 8-byte-aligned word that lies
   in the image (a relocated pointer: another value in every build and run)
   replaced by one mark, so the hash holds the contents and where the
   pointers are, not where they point */
static uint64_t masked_hash(uint64_t at, uint64_t n, const IcoStateImage *im)
{
    const unsigned char *src = (const unsigned char *)(uintptr_t)at;
    unsigned char *b = (unsigned char *)malloc(n ? (size_t)n : 1);
    uint64_t a, h;

    if (b == NULL) {
        return 0; /* no other build's hash is 0 but by chance: a refusal */
    }
    memcpy(b, src, (size_t)n);
    for (a = (at + 7u) & ~(uint64_t)7u; a + 8 <= at + n; a += 8) {
        uint64_t w;

        memcpy(&w, b + (a - at), sizeof w);
        if (w >= im->lo && w <= im->hi) {
            memset(b + (a - at), 0x5A, sizeof w);
        }
    }
    h = xxh3_64(b, (size_t)n);
    free(b);
    return h;
}

/* a compiler-private object's name (".L...", ".rodata..L..." or
   ".rodata.<function>", or a repeated local's "<file>:" before it:
   tools/android_syms_lines.py relro): a switch table, a relative lookup
   table, a constant initialiser or a function's jump tables, which the
   compiler names after the function and numbers in its file
   (state_xbuild.h ICO_XB_LOCAL_RULE) */
static int private_name(const char *nm)
{
    const char *c = strrchr(nm, ':');

    c = c != NULL ? c + 1 : nm;
    /* ".rodata." covers ".rodata..L" and a function's jump tables
       (".rodata.<function>"): no C name starts with a dot, so a data line
       of that name is an input section the symbol file names */
    return strncmp(c, ".L", 2) == 0 || strncmp(c, ".rodata.", 8) == 0;
}

/* the one compiler-private object of the name nm (its hash nh) here with
   the size and the hash `want` (its masked contents', or its plain bytes'
   when !masked), else NULL; *count the objects that match */
static const IcoSymData *private_by_bytes(const IcoSymTab *t, const IcoStateImage *im, uint64_t nh,
                                          const char *nm, uint64_t size, uint64_t want, int masked,
                                          unsigned *count)
{
    const IcoSymData *d, *one = NULL;
    uint32_t o;

    *count = 0;
    for (o = 0; t != NULL && (d = ico_symtab_data_named(t, nh, nm, o)) != NULL; o++) {
        if (d->exact && d->size == size &&
            (masked ? masked_hash(d->start, d->size, im)
                    : xxh3_64((const void *)(uintptr_t)d->start, (size_t)d->size)) == want) {
            one = d;
            ++*count;
        }
    }
    return *count == 1 ? one : NULL;
}

/* the saving build's compiler-private object holding the offset x from its
   image start (IcoXbNow.old_local, in address order), or NULL */
static const IcoLegacyLocal *old_local_at(const IcoXbNow *now, uint64_t x)
{
    size_t lo = 0, hi = now->n_old_local;

    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;

        if (now->old_local[mid].off <= x) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == 0) {
        return NULL;
    }
    return x - now->old_local[lo - 1].off < now->old_local[lo - 1].size ? &now->old_local[lo - 1]
                                                                        : NULL;
}

/* --- arm64 page words ---------------------------------------------------------- */

static int64_t sext(uint64_t v, int bits)
{
    const uint64_t m = 1ull << (bits - 1);

    return (int64_t)((v ^ m) - m);
}

/* the page an ADRP at pc makes, or 1 (never a page) when insn is no ADRP */
static uint64_t adrp_page(uint64_t pc, uint32_t insn)
{
    uint64_t imm;

    if ((insn & 0x9F000000u) != 0x90000000u) {
        return 1;
    }
    imm = (uint64_t)((insn >> 5) & 0x7FFFFu) << 2 | ((insn >> 29) & 3u);
    return (pc & ~(uint64_t)0xFFF) + (uint64_t)(sext(imm, 21) * 4096);
}

static uint32_t code32(uint64_t at)
{
    uint32_t v;

    memcpy(&v, (const void *)(uintptr_t)at, sizeof v);
    return v; /* arm64 code is little-endian, as the hosts that run it */
}

typedef struct PageEnt {
    uint64_t w;
    uint32_t fiber, flags;
} PageEnt;

typedef struct Prod {
    uint64_t ustart, page;
    uint32_t off, fiber;
} Prod;

static int fw_cmp(const void *a, const void *b)
{
    const FrameWord *x = (const FrameWord *)a, *y = (const FrameWord *)b;

    if (x->fiber != y->fiber) {
        return x->fiber < y->fiber ? -1 : 1;
    }
    if (x->kind != y->kind) {
        return x->kind < y->kind ? -1 : 1;
    }
    return x->w < y->w ? -1 : x->w > y->w;
}

static int pe_cmp(const void *a, const void *b)
{
    const PageEnt *x = (const PageEnt *)a, *y = (const PageEnt *)b;

    if (x->w != y->w) {
        return x->w < y->w ? -1 : 1;
    }
    return x->fiber < y->fiber ? -1 : x->fiber > y->fiber;
}

static int u64_cmp(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;

    return x < y ? -1 : x > y;
}

static size_t slot_find(const IcoXbRefs *r, uint64_t w)
{
    size_t s = slot_of(w);

    while (r->key[s] != 0 && r->key[s] != w) {
        s = (s + 1) & (ICO_XB_MAX_VALUES - 1);
    }
    return s;
}

static int snap_has(const IcoXbRefs *r, uint64_t w)
{
    size_t lo = 0, hi = r->n_snap;

    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;

        if (r->snap[mid].value < w) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < r->n_snap && r->snap[lo].value == w;
}

/* The page words one fiber holds with a producer and another without
   (mixed, nm words, any order): on the other fiber the word is an ordinary
   address, which a load can translate only when the save names it so; its
   entries are flagged PG_PLAIN, so the save names it ordinarily too (or
   counts it unnamed) and each fiber's word is read as that fiber holds it:
   the producer's page on the one, the ordinary address on the other. */
static int pages_mixed(PageEnt *pe, size_t npe, uint64_t *mixed, size_t nm)
{
    size_t i;

    if (nm == 0) {
        return 0;
    }
    qsort(mixed, nm, sizeof *mixed, u64_cmp);
    for (i = 0; i < npe; i++) {
        size_t lo = 0, hi = nm;

        while (lo < hi) {
            const size_t mid = lo + (hi - lo) / 2;

            if (mixed[mid] < pe[i].w) {
                lo = mid + 1;
            } else {
                hi = mid;
            }
        }
        if (lo < nm && mixed[lo] == pe[i].w) {
            pe[i].flags |= PG_PLAIN;
        }
    }
    return 0;
}

/* 1 when the unit branches (B, B.cond, CBZ, TBZ) to a part of itself
   placed elsewhere: a unit whose name holds ".cold" (GCC's hot and cold
   splitting, Linux arm64).  Such a branch may come back, so the producers'
   verdict hands on every register at a branch out
   (ico_code_a64_page_carried_out). */
static int unit_has_cold(const IcoSymTab *t, const IcoSymUnit *u)
{
    uint64_t k;

    if (strstr(ico_symtab_name(t, u->name), ".cold") != NULL) {
        return 1; /* a cold part itself: it branches back into its function */
    }
    for (k = 0; k + 4 <= u->size; k += 4) {
        const uint32_t w = code32(u->start + k);
        int64_t d;
        const IcoSymUnit *c;

        if ((w & 0xFC000000u) == 0x14000000u) {
            d = sext(w & 0x3FFFFFFu, 26);
        } else if ((w & 0xFF000000u) == 0x54000000u || (w & 0x7E000000u) == 0x34000000u) {
            d = sext((w >> 5) & 0x7FFFFu, 19);
        } else if ((w & 0x7E000000u) == 0x36000000u) {
            d = sext((w >> 5) & 0x3FFFu, 14);
        } else {
            continue;
        }
        c = ico_symtab_unit_at(t, u->start + k + (uint64_t)(d * 4));
        if (c != NULL && c != u && strstr(ico_symtab_name(t, c->name), ".cold") != NULL) {
            return 1;
        }
    }
    return 0;
}

#define COLD_SIBS 4 /* the cold parts (or the hot part) of one frame unit scanned with it */

/* A frame unit's other parts (GCC's splitting): the ".cold" units it
   branches into, and for a ".cold" unit the unit its name is cut from.  A
   register their ADRPs set may be live at the paused call (the part came
   back), so they are scanned for producers with the frame's units (and
   recorded as positions: the load maps and compares them).  Their count,
   at most COLD_SIBS into out. */
static size_t cold_siblings(const IcoSymTab *t, const IcoSymUnit *u, size_t *out)
{
    const char *nm = ico_symtab_name(t, u->name);
    const char *dot = strstr(nm, ".cold");
    size_t n = 0;
    uint64_t k;

    if (dot != NULL) {
        char base[160];
        const size_t len = (size_t)(dot - nm);
        const IcoSymUnit *h;

        if (len > 0 && len < sizeof base) {
            memcpy(base, nm, len);
            base[len] = '\0';
            h = ico_symtab_unit_named(t, xxh3_64(base, len), base, 0);
            if (h != NULL) {
                out[n++] = (size_t)(h - t->unit);
            }
        }
    }
    for (k = 0; k + 4 <= u->size && n < COLD_SIBS; k += 4) {
        const uint32_t w = code32(u->start + k);
        int64_t d;
        const IcoSymUnit *c;
        size_t j;

        if ((w & 0xFC000000u) == 0x14000000u) {
            d = sext(w & 0x3FFFFFFu, 26);
        } else if ((w & 0xFF000000u) == 0x54000000u || (w & 0x7E000000u) == 0x34000000u) {
            d = sext((w >> 5) & 0x7FFFFu, 19);
        } else if ((w & 0x7E000000u) == 0x36000000u) {
            d = sext((w >> 5) & 0x3FFFu, 14);
        } else {
            continue;
        }
        c = ico_symtab_unit_at(t, u->start + k + (uint64_t)(d * 4));
        if (c == NULL || c == u || strstr(ico_symtab_name(t, c->name), ".cold") == NULL) {
            continue;
        }
        for (j = 0; j < n && out[j] != (size_t)(c - t->unit); j++) {}
        if (j == n) {
            out[n++] = (size_t)(c - t->unit);
        }
    }
    return n;
}

/* The page words of every fiber and their producers: for each fiber, the
   units its return addresses lie in (past their start: functions with a
   frame on its stack), each such unit's ADRPs, and those whose page is one
   of the fiber's page-aligned words.  *pe sorted by (word, fiber).  0, or -1
   (no memory). */
static int plan_pages(IcoXbRefs *r, const IcoSymTab *t, uint8_t *uflag, PageEnt **pe, size_t *npe,
                      Prod **pr, size_t *npr)
{
    size_t a, b, i, k, cap_pe = 0, cap_pr = 0;
    size_t *units = NULL;

    *pe = NULL;
    *pr = NULL;
    *npe = *npr = 0;
    if (r->n_fw == 0) {
        return 0;
    }
    qsort(r->fw, r->n_fw, sizeof *r->fw, fw_cmp);
    units = (size_t *)malloc(r->n_fw * (1 + COLD_SIBS) * sizeof *units);
    if (units == NULL) {
        return -1;
    }
    for (a = 0; a < r->n_fw; a = b) {
        const uint32_t f = r->fw[a].fiber;
        size_t p0, nu = 0;

        for (b = a; b < r->n_fw && r->fw[b].fiber == f; b++) {}
        for (p0 = a; p0 < b && r->fw[p0].kind == 0; p0++) {}
        if (p0 == b) {
            continue; /* no page-aligned word on this fiber */
        }
        for (i = a; i < p0; i++) {
            const uint64_t w = r->fw[i].w;
            const IcoSymUnit *u = ico_symtab_unit_at(t, w);

            if (u != NULL && w != u->start) {
                units[nu++] = (size_t)(u - t->unit);
            } else if (u != NULL && w >= r->p.image.text_lo + 4 && !r->fw[i].outside) {
                /* a unit's start just after a call (BL, BLR) that ends the
                   unit before it: the return address of a call that does not
                   return, the caller's frame on this stack (its code must be
                   alike, as any frame's).  Not a word of the control page
                   outside the saved registers: there it is a function
                   pointer (minicoro's func, dealloc_cb), and taken as a
                   return address it made the function before it (fiber.c's
                   ico_fiber_slot_restore, before slot_dealloc, ending in a
                   call of __stack_chk_fail) one a paused thread sits in */
                const IcoSymUnit *c = ico_symtab_unit_at(t, w - 4);
                const uint32_t insn = code32(w - 4);

                if (c != NULL &&
                    ((insn & 0xFC000000u) == 0x94000000u || (insn & 0xFFFFFC1Fu) == 0xD63F0000u)) {
                    units[nu++] = (size_t)(c - t->unit);
                    uflag[c - t->unit] |= XU_POSITION;
                }
            }
        }
        {
            /* each frame unit's other parts (cold_siblings) */
            const size_t nf = nu;
            size_t q;

            for (q = 0; q < nf; q++) {
                size_t sib[COLD_SIBS], ns, z;

                ns = cold_siblings(t, &t->unit[units[q]], sib);
                for (z = 0; z < ns; z++) {
                    units[nu++] = sib[z];
                    uflag[sib[z]] |= XU_POSITION;
                }
            }
        }
        if (nu > 1) {
            qsort(units, nu, sizeof *units, u64_cmp);
        }
        for (i = 0; i < b - p0; i++) {
            const uint64_t w = r->fw[p0 + i].w;

            if (i > 0 && r->fw[p0 + i - 1].w == w) {
                continue;
            }
            if (*npe == cap_pe) {
                const size_t c = cap_pe ? cap_pe * 2 : 64;
                PageEnt *q = (PageEnt *)realloc(*pe, c * sizeof *q);

                if (q == NULL) {
                    free(units);
                    return -1;
                }
                *pe = q;
                cap_pe = c;
            }
            (*pe)[*npe].w = w;
            (*pe)[*npe].fiber = f;
            (*pe)[*npe].flags = 0;
            (*npe)++;
        }
        for (i = 0; i < nu; i++) {
            const IcoSymUnit *u;
            uint32_t *uws = NULL; /* its words, patch sites replaced (made on first need) */
            int cold = -1;        /* it branches to a cold part of itself (made on first need) */

            if (i > 0 && units[i] == units[i - 1]) {
                continue;
            }
            u = &t->unit[units[i]];
            for (k = 0; k + 4 <= u->size; k += 4) {
                const uint64_t page = adrp_page(u->start + k, code32(u->start + k));
                size_t lo = p0, hi = b;

                if (page == 1) {
                    continue;
                }
                while (lo < hi) { /* the fiber's page words, sorted */
                    const size_t mid = lo + (hi - lo) / 2;

                    if (r->fw[mid].w < page) {
                        lo = mid + 1;
                    } else {
                        hi = mid;
                    }
                }
                if (lo == b || r->fw[lo].w != page) {
                    continue;
                }
                /* only an ADRP whose page a paused thread can hold is a
                   producer (code_hash.h ico_code_a64_page_carried), judged on
                   this, the saving build's, own words */
                if (uws == NULL) {
                    IcoA64Text tx;

                    uws =
                        (uint32_t *)malloc((u->size / 4 ? (size_t)(u->size / 4) : 1) * sizeof *uws);
                    if (uws == NULL) {
                        free(units);
                        return -1;
                    }
                    tx.bytes = (const void *)(uintptr_t)t->env.text_lo;
                    tx.lo = t->env.text_lo;
                    tx.hi = t->env.text_hi;
                    (void)ico_code_a64_unpatch((const void *)(uintptr_t)u->start,
                                               (size_t)(u->size / 4), u->start, &tx, uws);
                }
                if (cold < 0) {
                    cold = unit_has_cold(t, u);
                }
                if (ico_code_a64_page_carried_out(uws, (size_t)(u->size / 4), (size_t)(k / 4),
                                                  cold) == 0) {
                    continue;
                }
                if (*npr == cap_pr) {
                    const size_t c = cap_pr ? cap_pr * 2 : 64;
                    Prod *q = (Prod *)realloc(*pr, c * sizeof *q);

                    if (q == NULL) {
                        free(uws);
                        free(units);
                        return -1;
                    }
                    *pr = q;
                    cap_pr = c;
                }
                (*pr)[*npr].ustart = u->start;
                (*pr)[*npr].page = page;
                (*pr)[*npr].off = (uint32_t)k;
                (*pr)[*npr].fiber = f;
                (*npr)++;
            }
            free(uws);
        }
    }
    free(units);
    /* each page word's flags */
    for (i = 0; i < *npe; i++) {
        PageEnt *e = &(*pe)[i];
        int bl;

        for (k = 0; k < *npr; k++) {
            if ((*pr)[k].fiber == e->fiber && (*pr)[k].page == e->w) {
                e->flags |= PG_PROD;
                break;
            }
        }
        if ((r->strict[slot_find(r, e->w)] & 4u) != 0 || ico_symtab_starts_at(t, e->w) ||
            snap_has(r, e->w)) {
            e->flags |= PG_ORDINARY;
        }
        for (bl = 0; bl < r->n_blocks; bl++) {
            if (r->block[bl].addr == e->w) {
                e->flags |= PG_ORDINARY;
            }
        }
    }
    /* a page-aligned word no ADRP on its fiber makes is an ordinary address
       (an array element or a variable that starts a page): the ordinary
       rules alone name it; where another fiber's ADRP makes it, its entries
       there are named ordinarily too (pages_mixed) */
    {
        uint64_t *mixed = (uint64_t *)malloc((*npe ? *npe : 1) * sizeof *mixed);
        size_t nm = 0;

        if (mixed == NULL) {
            return -1;
        }
        for (i = k = 0; i < *npe; i++) {
            if (((*pe)[i].flags & PG_PROD) != 0) {
                (*pe)[k++] = (*pe)[i];
            } else {
                mixed[nm++] = (*pe)[i].w;
            }
        }
        *npe = k;
        (void)pages_mixed(*pe, *npe, mixed, nm);
        free(mixed);
    }
    if (*npe > 1) {
        qsort(*pe, *npe, sizeof **pe, pe_cmp);
    }
    return 0;
}

/* --- a legacy read's page words ----------------------------------------------- */

/* the low 12 bits the first user of an ADRP's register Rd adds (an ADD or a
   load or store by unsigned offset through it), in the function's order
   after its word k and before its end (a page kept across calls is used far
   from its ADRP), before anything writes Rd: 1 and *lo12, else 0.  ws: the
   function's words with its erratum patch sites replaced (code_hash.h
   ico_code_a64_unpatch: a site's B stands for the load its stub holds) */
static int adrp_lo12(const uint32_t *ws, size_t words, size_t k, uint32_t rd, uint64_t *lo12)
{
    size_t j;

    for (j = k + 1; j < words && j < k + 1 + 4096; j++) {
        const uint32_t w = ws[j];
        const uint32_t rn = (w >> 5) & 31u;
        uint32_t wr;

        if ((w & 0x7F800000u) == 0x11000000u && rn == rd) {
            *lo12 = (uint64_t)((w >> 10) & 0xFFFu) << (((w >> 22) & 1u) ? 12 : 0);
            return 1;
        }
        if ((w & 0x3B000000u) == 0x39000000u && rn == rd) {
            const uint32_t size = w >> 30, opc = (w >> 22) & 3u, v = (w >> 26) & 1u;
            const uint32_t scale = v && size == 0 && (opc & 2u) ? 4u : size;

            *lo12 = (uint64_t)((w >> 10) & 0xFFFu) << scale;
            return 1;
        }
        wr = ico_code_a64_writes(w);
        if (wr == ~0u || ((wr >> rd) & 1u) != 0) {
            return 0;
        }
    }
    return 0;
}

/* this build's address T as the saving version's: by the game ranges (one
   layout), the unit or the data symbol holding it (by name and ordinal in
   the version's table).  1 and *old, else 0. */
static int old_of(const IcoXbRefs *r, const IcoSymTab *ot, uint64_t T, uint64_t *old)
{
    const IcoXbLegacy *lg = r->p.legacy;
    const IcoSymTab *nt = lg->now_tab;
    const IcoSymUnit *u;
    const IcoSymData *d;
    int j;

    for (j = 0; j < 2; j++) {
        if (lg->now_game_lo[j] < lg->now_game_hi[j] && T >= lg->now_game_lo[j] &&
            T < lg->now_game_hi[j] && r->p.game_lo[j] < r->p.game_hi[j] &&
            T - lg->now_game_lo[j] < r->p.game_hi[j] - r->p.game_lo[j]) {
            *old = r->p.game_lo[j] + (T - lg->now_game_lo[j]);
            return 1;
        }
    }
    u = ico_symtab_unit_at(nt, T);
    if (u != NULL) {
        const IcoSymUnit *o =
            ico_symtab_unit_named(ot, u->name_hash, ico_symtab_name(nt, u->name), u->ordinal);

        if (o != NULL && T - u->start < o->size) {
            *old = o->start + (T - u->start);
            return 1;
        }
        return 0;
    }
    d = ico_symtab_data_at(nt, T);
    if (d != NULL && (T - d->start < d->size || T == d->start)) {
        const IcoSymData *o =
            ico_symtab_data_named(ot, d->name_hash, ico_symtab_name(nt, d->name), d->ordinal);

        if (o != NULL && T - d->start <= o->size) {
            *old = o->start + (T - d->start);
            return 1;
        }
    }
    return 0;
}

/* the 12-bit offset an ADD or a load/store (unsigned offset) adds to its
   base, scaled; 0 for another instruction */
static int a64_lo12(uint32_t w, uint64_t *lo12)
{
    if ((w & 0x7F800000u) == 0x11000000u) {
        *lo12 = (uint64_t)((w >> 10) & 0xFFFu) << (((w >> 22) & 1u) ? 12 : 0);
        return 1;
    }
    if ((w & 0x3B000000u) == 0x39000000u) {
        const uint32_t size = w >> 30, opc = (w >> 22) & 3u, v = (w >> 26) & 1u;

        *lo12 = (uint64_t)((w >> 10) & 0xFFFu) << (v && size == 0 && (opc & 2u) ? 4u : size);
        return 1;
    }
    return 0;
}

/* an ADRP whose first user in the function's order is not found (a page
   kept across calls, used after a branch): every user its page reaches
   through the function's own branches (code_hash.h's flow, this ADRP
   alone), each one's target here placed back in the version.  1 and the
   one old page they all lie on, else 0 (no user, one not placed back, or
   two pages) */
static int adrp_users_page(const IcoXbRefs *r, const IcoSymTab *ot, uint64_t start, uint64_t size,
                           const uint32_t *ws, uint64_t k, uint32_t rd, uint64_t P, uint64_t *page)
{
    const size_t words = (size_t)(size / 4);
    uint32_t *into = (uint32_t *)malloc((words ? words : 1) * sizeof *into);
    uint8_t *seen = (uint8_t *)malloc(words ? words : 1);
    const IcoSymTab *nt = r->p.legacy->now_tab;
    IcoA64Text tx;
    size_t j;
    int any = 0, ok = 1;

    tx.bytes = (const void *)(uintptr_t)nt->env.text_lo;
    tx.lo = nt->env.text_lo;
    tx.hi = nt->env.text_hi;
    if (into == NULL || seen == NULL ||
        ico_code_a64_flow((const void *)(uintptr_t)start, words, start, &tx, (size_t)(k / 4),
                          1u << rd, 0, into, seen) != 0) {
        free(into);
        free(seen);
        return 0;
    }
    for (j = 0; j < words && ok; j++) {
        const uint32_t w = ws[j];
        uint64_t lo12, old;

        if (!seen[j] || ((into[j] >> ((w >> 5) & 31u)) & 1u) == 0 || !a64_lo12(w, &lo12)) {
            continue;
        }
        if (!old_of(r, ot, P + lo12, &old)) {
            ok = 0;
        } else if (any && (old & ~(uint64_t)0xFFF) != *page) {
            ok = 0;
        } else {
            *page = old & ~(uint64_t)0xFFF;
            any = 1;
        }
    }
    free(into);
    free(seen);
    return ok && any;
}

/* the old pages an ADRP may have made whose old target cannot be placed:
   for a page whose target's offset is not known (no user found), the old
   pages of its first and last byte when both place back; else the pages
   of the version's section that holds what this build's T lies in.  1 and
   [*lo, *hi], else 0 (no section of that name: any page) */
static int old_pages_of(const IcoXbRefs *r, const IcoSymTab *ot, uint64_t T, int page_only,
                        uint64_t *lo, uint64_t *hi)
{
    const IcoSymSec *s = ico_symtab_section_at(r->p.legacy->now_tab, T);
    uint64_t o1, o2;
    size_t i;

    if (page_only && old_of(r, ot, T, &o1) && old_of(r, ot, T + 0xFFF, &o2) && o2 >= o1 &&
        o2 - o1 == 0xFFF) {
        *lo = o1 & ~(uint64_t)0xFFF;
        *hi = o2 & ~(uint64_t)0xFFF;
        return 1;
    }

    if (s == NULL) {
        return 0;
    }
    for (i = 0; i < ot->n_sec; i++) {
        if (strcmp(ico_symtab_name(ot, ot->sec[i].name),
                   ico_symtab_name(r->p.legacy->now_tab, s->name)) == 0) {
            *lo = ot->sec[i].start & ~(uint64_t)0xFFF;
            *hi = (ot->sec[i].start + ot->sec[i].size - 1) & ~(uint64_t)0xFFF;
            return 1;
        }
    }
    return 0;
}

/* by the version's legacy table, whether the page the ADRP at offset off
   of this build's function [now, now + size) makes can be held by a paused
   thread in that version, whose same function lies at image offset old_off
   (its ADRPs where this build's are: its hash compared): 1, 0, or -1 when
   the table does not say (state_legacy.h ico_legacy_carried) */
static int adrp_carried_old(const IcoLegacyTable *lt, uint64_t old_off, uint64_t now, uint64_t size,
                            uint64_t off)
{
    uint32_t ord = 0, all = 0;
    uint64_t at;

    for (at = 0; at + 4 <= size; at += 4) {
        if ((code32(now + at) & 0x9F000000u) == 0x90000000u) {
            ord += at < off;
            all++;
        }
    }
    return ico_legacy_carried(lt, old_off, ord, all);
}

typedef struct LProd {
    uint64_t ustart; /* the version's unit */
    uint32_t off;
    int known;     /* the old page is known */
    uint64_t page; /* known: the old page; else the old pages [page, page_hi] */
    uint64_t page_hi;
} LProd;

/* plan_pages for a legacy read: the version's code is not in this
   process, but every function with a frame must hash as this build's (the
   load checks it), so this build's same function at the same offsets
   holds the same ADRPs: each one's target here, placed back in the version
   by old_of, gives the page it made there.  A page word that an ADRP whose
   target cannot be placed back may have made goes to *bad (refused). */
static int legacy_pages(IcoXbRefs *r, const IcoSymTab *t, uint8_t *uflag, PageEnt **pe, size_t *npe,
                        Prod **pr, size_t *npr, uint64_t **bad, size_t *nbad)
{
    const IcoSymTab *nt = r->p.legacy->now_tab;
    size_t a, b, i, k, cap_pe = 0, cap_pr = 0, cap_bad = 0;
    size_t *units = NULL;
    LProd *lp = NULL;
    size_t cap_lp = 0;
    uint64_t *mix = NULL; /* the page words a fiber holds with no producer */
    size_t nmix = 0, cap_mix = 0;
    uint32_t *ws = NULL; /* a frame's function here, its patch sites replaced */

    *pe = NULL;
    *pr = NULL;
    *bad = NULL;
    *npe = *npr = *nbad = 0;
    if (r->n_fw == 0 || nt == NULL) {
        return 0;
    }
    qsort(r->fw, r->n_fw, sizeof *r->fw, fw_cmp);
    units = (size_t *)malloc(r->n_fw * sizeof *units);
    if (units == NULL) {
        return -1;
    }
    for (a = 0; a < r->n_fw; a = b) {
        const uint32_t f = r->fw[a].fiber;
        size_t p0, nu = 0, nlp = 0;

        for (b = a; b < r->n_fw && r->fw[b].fiber == f; b++) {}
        for (p0 = a; p0 < b && r->fw[p0].kind == 0; p0++) {}
        if (p0 == b) {
            continue;
        }
        for (i = a; i < p0; i++) {
            const uint64_t w = r->fw[i].w;
            const IcoSymUnit *u = ico_symtab_unit_at(t, w);

            if (u != NULL && w != u->start) {
                units[nu++] = (size_t)(u - t->unit);
            } else if (u != NULL && !r->fw[i].outside) {
                /* a unit's start just after a call that ends the unit
                   before it: read in this build's same function (not a
                   function pointer outside the saved registers: plan_pages) */
                const IcoSymUnit *c = ico_symtab_unit_at(t, w - 1);
                const IcoSymUnit *c2 =
                    c != NULL ? ico_symtab_unit_named(nt, c->name_hash, ico_symtab_name(t, c->name),
                                                      c->ordinal)
                              : NULL;

                if (c2 != NULL && w - c->start >= 4 && w - c->start <= c2->size) {
                    const uint32_t insn = code32(c2->start + (w - c->start) - 4);

                    if ((insn & 0xFC000000u) == 0x94000000u ||
                        (insn & 0xFFFFFC1Fu) == 0xD63F0000u) {
                        units[nu++] = (size_t)(c - t->unit);
                        uflag[c - t->unit] |= XU_POSITION;
                    }
                }
            }
        }
        if (nu > 1) {
            qsort(units, nu, sizeof *units, u64_cmp);
        }
        /* the fiber's frames' ADRPs and their old pages */
        for (i = 0; i < nu; i++) {
            const IcoSymUnit *u, *u2;
            uint64_t n;

            if (i > 0 && units[i] == units[i - 1]) {
                continue;
            }
            u = &t->unit[units[i]];
            u2 = ico_symtab_unit_named(nt, u->name_hash, ico_symtab_name(t, u->name), u->ordinal);
            if (u2 == NULL) {
                continue; /* the load refuses it: the function is missing here */
            }
            n = u->size < u2->size ? u->size : u2->size;
            free(ws);
            ws = (uint32_t *)malloc((u2->size / 4 ? (size_t)(u2->size / 4) : 1) * sizeof *ws);
            if (ws == NULL) {
                free(units);
                free(lp);
                free(mix);
                return -1;
            }
            {
                IcoA64Text tx;

                tx.bytes = (const void *)(uintptr_t)nt->env.text_lo;
                tx.lo = nt->env.text_lo;
                tx.hi = nt->env.text_hi;
                (void)ico_code_a64_unpatch((const void *)(uintptr_t)u2->start,
                                           (size_t)(u2->size / 4), u2->start, &tx, ws);
            }
            for (k = 0; k + 4 <= n; k += 4) {
                const uint32_t insn = code32(u2->start + k);
                const uint64_t P = adrp_page(u2->start + k, insn);
                uint64_t lo12 = 0, T, old = 0;
                LProd *e;

                if (P == 1) {
                    continue;
                }
                /* the version's own verdict, when its table holds them: an
                   ADRP whose page no paused thread can hold there makes no
                   page word (code_hash.h ico_code_a64_page_carried) */
                if (r->p.legacy->lt->carry != NULL && u->start >= r->p.legacy->old_lo &&
                    adrp_carried_old(r->p.legacy->lt, u->start - r->p.legacy->old_lo, u2->start,
                                     u2->size, k) == 0) {
                    continue;
                }
                if (nlp == cap_lp) {
                    const size_t c = cap_lp ? cap_lp * 2 : 256;
                    LProd *q = (LProd *)realloc(lp, c * sizeof *q);

                    if (q == NULL) {
                        free(units);
                        free(lp);
                        free(mix);
                        free(ws);
                        return -1;
                    }
                    lp = q;
                    cap_lp = c;
                }
                e = &lp[nlp++];
                e->ustart = u->start;
                e->off = (uint32_t)k;
                if (adrp_lo12(ws, (size_t)(u2->size / 4), (size_t)(k / 4), insn & 31u, &lo12)) {
                    T = P + lo12;
                    e->known = old_of(r, t, T, &old);
                } else {
                    T = P;
                    e->known =
                        adrp_users_page(r, t, u2->start, u2->size, ws, k, insn & 31u, P, &old);
                }
                if (e->known) {
                    e->page = old & ~(uint64_t)0xFFF;
                } else if (!old_pages_of(r, t, T, T == P, &e->page, &e->page_hi)) {
                    e->page = 0;
                    e->page_hi = ~(uint64_t)0;
                }
            }
        }
        free(ws);
        ws = NULL;
        /* each page word of the fiber */
        for (i = p0; i < b; i++) {
            const uint64_t w = r->fw[i].w;
            int any = 0, unsure = 0;

            if (i > p0 && r->fw[i - 1].w == w) {
                continue;
            }
            for (k = 0; k < nlp; k++) {
                if (lp[k].known ? lp[k].page == w : (w >= lp[k].page && w <= lp[k].page_hi)) {
                    any |= lp[k].known;
                    unsure |= !lp[k].known;
                }
            }
            if (unsure) {
                if (*nbad == cap_bad) {
                    const size_t c = cap_bad ? cap_bad * 2 : 16;
                    uint64_t *q = (uint64_t *)realloc(*bad, c * sizeof *q);

                    if (q == NULL) {
                        free(units);
                        free(lp);
                        free(mix);
                        return -1;
                    }
                    *bad = q;
                    cap_bad = c;
                }
                (*bad)[(*nbad)++] = w;
                continue;
            }
            if (!any) {
                /* an ordinary address on this fiber (pages_mixed) */
                if (nmix == cap_mix) {
                    const size_t c = cap_mix ? cap_mix * 2 : 64;
                    uint64_t *q = (uint64_t *)realloc(mix, c * sizeof *q);

                    if (q == NULL) {
                        free(units);
                        free(lp);
                        free(mix);
                        return -1;
                    }
                    mix = q;
                    cap_mix = c;
                }
                mix[nmix++] = w;
                continue;
            }
            if (*npe == cap_pe) {
                const size_t c = cap_pe ? cap_pe * 2 : 64;
                PageEnt *q = (PageEnt *)realloc(*pe, c * sizeof *q);

                if (q == NULL) {
                    free(units);
                    free(lp);
                    free(mix);
                    return -1;
                }
                *pe = q;
                cap_pe = c;
            }
            (*pe)[*npe].w = w;
            (*pe)[*npe].fiber = f;
            (*pe)[*npe].flags = PG_PROD;
            (*npe)++;
            for (k = 0; k < nlp; k++) {
                if (!lp[k].known || lp[k].page != w) {
                    continue;
                }
                if (*npr == cap_pr) {
                    const size_t c = cap_pr ? cap_pr * 2 : 64;
                    Prod *q = (Prod *)realloc(*pr, c * sizeof *q);

                    if (q == NULL) {
                        free(units);
                        free(lp);
                        free(mix);
                        return -1;
                    }
                    *pr = q;
                    cap_pr = c;
                }
                (*pr)[*npr].ustart = lp[k].ustart;
                (*pr)[*npr].page = w;
                (*pr)[*npr].off = lp[k].off;
                (*pr)[*npr].fiber = f;
                (*npr)++;
            }
        }
    }
    free(units);
    free(lp);
    (void)pages_mixed(*pe, *npe, mix, nmix);
    free(mix);
    for (i = 0; i < *npe; i++) {
        PageEnt *e = &(*pe)[i];
        int bl;

        if ((r->strict[slot_find(r, e->w)] & 4u) != 0 || ico_symtab_starts_at(t, e->w)) {
            e->flags |= PG_ORDINARY;
        }
        for (bl = 0; bl < r->n_blocks; bl++) {
            if (r->block[bl].addr == e->w) {
                e->flags |= PG_ORDINARY;
            }
        }
    }
    if (*npe > 1) {
        qsort(*pe, *npe, sizeof **pe, pe_cmp);
    }
    return 0;
}

/* 1 when every page word entry of w has a producer, none is ordinary and
   no fiber holds w without one (PG_PLAIN): the page rule alone names it */
static int page_only(const PageEnt *pe, size_t npe, uint64_t w)
{
    size_t lo = 0, hi = npe;
    int any = 0;

    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;

        if (pe[mid].w < w) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    for (; lo < npe && pe[lo].w == w; lo++) {
        if ((pe[lo].flags & (PG_PROD | PG_ORDINARY | PG_PLAIN)) != PG_PROD) {
            return 0;
        }
        any = 1;
    }
    return any;
}

/* a word nothing names: counted, and listed while the list has room */
static void note_unnamed(const IcoXbRefs *r, const IcoSymTab *t, size_t slot, uint64_t w,
                         unsigned reason, unsigned *flags, unsigned *left, uint64_t *first,
                         IcoXbStats *st)
{
    *flags |= ICO_XB_UNNAMED;
    (*left)++;
    if (*first == 0) {
        *first = w;
    }
    if (st->listed < ICO_XB_LIST) {
        IcoXbUnnamed *u = &st->list[st->listed++];
        const IcoSymSec *sec = ico_symtab_section_at(t, w);
        const char *sym = ico_symtab_nearest(t, w, &u->sym_off);

        u->word = w;
        u->at = slot < ICO_XB_MAX_VALUES ? r->at[slot] : 0;
        u->reason = reason;
        snprintf(u->where, sizeof u->where, "%s",
                 slot < ICO_XB_MAX_VALUES ? r->labels[r->lab[slot]] : "");
        snprintf(u->section, sizeof u->section, "%s",
                 sec != NULL ? ico_symtab_name(t, sec->name) : "");
        snprintf(u->sym, sizeof u->sym, "%s", sym != NULL ? sym : "");
    }
}

/* a window point (state_xbuild.h): its record, its bytes (whole, or the
   prefix when the pool has no room for them) and its nearest symbol's
   name.  A text starts a literal when the byte before it is zero; at the
   range's own start that byte is not readable here, and rlo_lstart says
   (a legacy run's flag from its table, else 0).  0, or -1 (no memory). */
static int put_window(Out *points, Out *pool, Out *strs, const IcoSymTab *t, int64_t delta,
                      uint64_t w, uint64_t a, uint64_t z, int text, uint64_t rlo, int rlo_lstart,
                      const char *where, uint64_t where_at, unsigned extra)
{
    const size_t len = (size_t)(z - a);
    const unsigned char *b = (const unsigned char *)(uintptr_t)(a + (uint64_t)delta);
    const int whole =
        pool->n + len <= (size_t)ICO_XB_POOL_BYTES - (size_t)ICO_XB_MAX_POINTS * ICO_XB_CONTENT;
    const size_t stored = whole ? len : len < ICO_XB_CONTENT ? len : ICO_XB_CONTENT;
    uint64_t off = 0;
    const char *sym = ico_symtab_nearest(t, w, &off);
    const uint32_t sym_at = sym != NULL ? str_put(strs, sym) : 0u;
    const uint32_t pool_at = (uint32_t)pool->n;
    unsigned char *q = out_grow(points, POINT_BYTES);
    unsigned char *pq;

    if (q == NULL) {
        return -1;
    }
    memset(q, 0, POINT_BYTES);
    put64(q, w);
    put32(q + 8, XP_WINDOW);
    put32(q + 12, (uint32_t)len);
    put32(q + 16, (uint32_t)(w - a));
    put32(q + 20, (text ? XW_TEXT : 0u) | (whole ? 0u : XW_HASHED) | extra |
                      (text && (a > rlo ? b[-1] == 0 : rlo_lstart) ? XW_LSTART : 0u));
    put64(q + 24, xxh3_64(b, len));
    put32(q + 32, pool_at);
    put32(q + 36, (uint32_t)stored);
    put32(q + 40, sym_at);
    /* where the save first found the word (its region's label and the
       word's address there): for the load's refusal alone (a record
       without them holds zeros, which a load reads as "not said") */
    put32(q + 44, where != NULL && where[0] != '\0' ? str_put(strs, where) : 0u);
    put64(q + 48, sym != NULL ? off : 0);
    put64(q + 56, where_at);
    pq = out_grow(pool, stored);
    if (pq == NULL) {
        return -1;
    }
    memcpy(pq, b, stored);
    return 0;
}

/* how many functions of that name the table holds */
static uint32_t named_count(const IcoSymTab *t, uint64_t name_hash, const char *nm)
{
    uint32_t n = 0;

    while (n < 0xFFFFFFu && ico_symtab_unit_named(t, name_hash, nm, n) != NULL) {
        n++;
    }
    return n;
}

int ico_xb_finish(IcoXbRefs *r, void **out, size_t *n, IcoXbStats *st)
{
    const IcoXbProc *p = &r->p;
    IcoSymTab *t = p->tab;
    uint8_t *uflag = NULL;
    unsigned char *dflag = NULL;
    Out units = {NULL, 0, 0, 0}, data = {NULL, 0, 0, 0}, points = {NULL, 0, 0, 0},
        blocks = {NULL, 0, 0, 0}, strs = {NULL, 0, 0, 0}, lst = {NULL, 0, 0, 0},
        pool = {NULL, 0, 0, 0}, pages = {NULL, 0, 0, 0}, prods = {NULL, 0, 0, 0};
    unsigned flags = 0, nu = 0, nd = 0, np = 0, npos = 0, left = 0, nwin = 0, ntext = 0, nmask = 0;
    /* arm64: the fibers' page words and the ADRPs that make them */
    PageEnt *pe = NULL;
    Prod *pr = NULL;
    size_t npe = 0, npr = 0, npbad = 0;
    uint64_t *pbad = NULL; /* a legacy read's page words no ADRP can be told for */
    uint64_t first_unnamed = 0;
    uint32_t *freq = NULL;
    unsigned char *sec, *q;
    size_t i, total;
    int rc = -1;
    /* the image's upper half is 0 or 1: a number can lie in it (above) */
    const int numbers_reach = ((p->judge_lo != 0 ? p->judge_lo : p->image.lo) >> 32) <= 1u;
    IcoXbWindows *kept = p->legacy == NULL ? p->kept : NULL;
    RoIndex *index = NULL;

    memset(st, 0, sizeof *st);
    if (kept != NULL) {
        kept_begin(kept, &p->image);
    }
    *out = NULL;
    *n = 0;
    if (t != NULL) {
        flags |= ICO_XB_TABLE;
        st->code_from = t->code_from;
        uflag = (uint8_t *)calloc(t->n_unit ? t->n_unit : 1, 1);
        dflag = (unsigned char *)calloc(t->n_data ? t->n_data : 1, 1);
        if (uflag == NULL || dflag == NULL) {
            goto done;
        }
    }
    if (!p->any_address && p->image.lo < 0x100000000ull) {
        flags |= ICO_XB_LOW_IMAGE;
    }
    if (r->overflow) {
        flags |= ICO_XB_OVERFLOW;
    }
    if (r->a64) {
        /* a legacy read carries the version's own verdicts only when its
           table holds them (legacy_pages) */
        flags |= ICO_XB_PAGES;
        if (p->legacy == NULL || p->legacy->lt->carry != NULL) {
            flags |= ICO_XB_CARRIED;
        }
    }
    if (r->fw_failed ||
        (t != NULL && p->legacy == NULL && plan_pages(r, t, uflag, &pe, &npe, &pr, &npr) != 0) ||
        (t != NULL && p->legacy != NULL &&
         legacy_pages(r, t, uflag, &pe, &npe, &pr, &npr, &pbad, &npbad) != 0)) {
        goto done;
    }
    for (i = 0; i < npbad; i++) {
        note_unnamed(r, t, SIZE_MAX, pbad[i], ICO_XB_WHY_PAGE, &flags, &left, &first_unnamed, st);
    }
    (void)str_put(&strs, ""); /* offset 0: no name */
    /* each distinct word: what it points into */
    for (i = 0; t != NULL && i < ICO_XB_MAX_VALUES; i++) {
        const uint64_t w = r->key[i];
        const int strict = (r->strict[i] & 1) != 0;
        uint64_t rlo = 0, rhi = 0;
        int b, in_block = 0, ro, rlo_lstart = 0;

        if (w == 0) {
            continue;
        }
        if (npe > 0 && (w & 0xFFFu) == 0 && page_only(pe, npe, w)) {
            continue; /* a page an ADRP on its fiber's stack makes: the page rule names it */
        }
        if (w >= p->image.text_lo && w < p->image.text_hi) {
            const IcoSymUnit *u = ico_symtab_unit_at(t, w);

            if (u != NULL) {
                uflag[u - t->unit] |= (uint8_t)(!strict         ? XU_SOFT
                                                : w == u->start ? XU_START
                                                                : XU_POSITION);
            } else if (strict) {
                /* in the code but in no unit: nothing confirms it is an
                   address (a float next to the integer 1 under Windows'
                   0x140000000 is such a word), so it stays a number */
                note_unnamed(r, t, i, w, ICO_XB_WHY_CODE, &flags, &left, &first_unnamed, st);
            }
            continue;
        }
        if (in_game(p->game_lo, p->game_hi, w)) {
            continue;
        }
        ro = ro_range(&p->image, w, &rlo, &rhi);
        for (b = 0; b < r->n_blocks; b++) {
            if (w >= r->block[b].addr && w <= r->block[b].addr + r->block[b].size) {
                in_block = 1;
                break;
            }
        }
        if (in_block || !strict) {
            continue; /* a dead frame's word into data is left as it is at a load */
        }
        {
            const IcoSymData *d = ico_symtab_data_at(t, w);

            /* in read-only data the end address of a sized constant that no
               symbol starts at may be the next, unnamed one's start (a
               string literal after a table): its window names it */
            if (d != NULL && !(ro && d->exact && w != d->start && w == d->start + d->size)) {
                /* a compiler-private object: by its ordinal and contents
                   even when its name is unique here (the next build may
                   number it otherwise or hold two) */
                if (private_name(ico_symtab_name(t, d->name)) &&
                    settled(t, &p->image, d, p->legacy != NULL)) {
                    dflag[d - t->data] = 2;
                    continue;
                }
                if (d->unique) {
                    dflag[d - t->data] = 1;
                    continue;
                }
                if (settled(t, &p->image, d, p->legacy != NULL)) {
                    dflag[d - t->data] = 2; /* by its ordinal and contents */
                    continue;
                }
            }
        }
        {
            /* a start-up value of the game's data */
            size_t lo = 0, hi = r->n_snap;

            while (lo < hi) {
                const size_t mid = lo + (hi - lo) / 2;

                if (r->snap[mid].value < w) {
                    lo = mid + 1;
                } else {
                    hi = mid;
                }
            }
            if (lo < r->n_snap && r->snap[lo].value == w) {
                if (np == ICO_XB_MAX_POINTS) {
                    flags |= ICO_XB_OVERFLOW;
                    continue;
                }
                q = out_grow(&points, POINT_BYTES);
                if (q == NULL) {
                    goto done;
                }
                memset(q, 0, POINT_BYTES);
                put64(q, w);
                put32(q + 8, XP_SNAP);
                put64(q + 16, r->snap[lo].off);
                np++;
                continue;
            }
        }
        if (ro && numbers_reach && text_len(w, rhi, r->delta) < 2) {
            /* read-only data that is no text (or the empty one: any zero
               byte), where a float next to the integer 1 reaches the image
               (Windows): nothing tells such a word from a number, so it is
               kept as one */
            note_unnamed(r, t, i, w, ICO_XB_WHY_NUMBER, &flags, &left, &first_unnamed, st);
            continue;
        }
        if (ro && p->legacy != NULL) {
            /* a legacy read: only the version's text runs are known; the
               window stays inside the run holding the word */
            uint64_t a0, z0;

            if (!ico_legacy_run(p->legacy->lt, w - p->legacy->old_lo, &a0, &z0, &rlo_lstart)) {
                note_unnamed(r, t, i, w, ICO_XB_WHY_NOBYTES, &flags, &left, &first_unnamed, st);
                continue;
            }
            rlo = p->legacy->old_lo + a0;
            rhi = p->legacy->old_lo + z0;
        }
        if (ro) {
            /* read-only data: its window */
            const size_t tl = text_len(w, rhi, r->delta);
            const IcoSymPool *pl = p->legacy == NULL ? ico_symtab_pool_at(t, w) : NULL;
            uint64_t a = 0, z = 0;
            int found;

            if (np == ICO_XB_MAX_POINTS) {
                flags |= ICO_XB_OVERFLOW;
                continue;
            }
            if (pl != NULL && pl->piece > 0 && pl->piece <= ICO_XB_CONTENT + 8) {
                /* a merged constant: its whole piece, whatever its
                   neighbours (they change with every build; a reader of the
                   constant reads its piece alone, of exactly that size) */
                a = pl->start + (w - pl->start) / pl->piece * pl->piece;
                if (put_window(&points, &pool, &strs, t, r->delta, w, a, a + pl->piece, 0, rlo, 0,
                               r->labels[r->lab[i]], r->at[i], XW_PIECE) != 0) {
                    goto done;
                }
                np++;
                nwin++;
                st->pieces++;
                continue;
            }
            found = window_of(kept, &p->image, r->delta, p->legacy != NULL, &freq, &index, w, rlo,
                              rhi, tl, &a, &z, st);
            if (found < 0) {
                goto done;
            }
            if (found) {
                if (put_window(&points, &pool, &strs, t, r->delta, w, a, z, tl > 0, rlo, rlo_lstart,
                               r->labels[r->lab[i]], r->at[i], 0u) != 0) {
                    goto done;
                }
                np++;
                nwin++;
                ntext += tl > 0;
                continue;
            }
            note_unnamed(r, t, i, w, ICO_XB_WHY_READONLY, &flags, &left, &first_unnamed, st);
            continue;
        }
        {
            /* in the unwinder's tables, where no pointer aims: a number
               whose bytes fall in the image (ico_xb_plain_section), kept
               as it is by a plain point */
            const IcoSymSec *ps = t->n_sec > 0 ? ico_symtab_section_at(t, w) : NULL;
            const char *pn = ps != NULL ? ico_symtab_name(t, ps->name) : NULL;

            if (pn != NULL && ico_xb_plain_section(pn)) {
                if (np == ICO_XB_MAX_POINTS) {
                    flags |= ICO_XB_OVERFLOW;
                    continue;
                }
                q = out_grow(&points, POINT_BYTES);
                if (q == NULL) {
                    goto done;
                }
                memset(q, 0, POINT_BYTES);
                put64(q, w);
                put32(q + 8, XP_PLAIN);
                put32(q + 40, str_put(&strs, pn));
                put32(q + 44,
                      r->labels[r->lab[i]][0] != '\0' ? str_put(&strs, r->labels[r->lab[i]]) : 0u);
                put64(q + 56, r->at[i]);
                np++;
                if (st->plain++ == 0) {
                    st->first_plain = w;
                    snprintf(st->plain_section, sizeof st->plain_section, "%s", pn);
                }
                continue;
            }
        }
        /* nothing names it: a number that lies in the image's range (a
           float next to the integer 1 under Windows' 0x140000000, a word
           into the image's headers), kept as it is */
        note_unnamed(r, t, i, w,
                     t->n_sec > 0 && ico_symtab_section_at(t, w) == NULL ? ICO_XB_WHY_IMAGE
                                                                         : ICO_XB_WHY_DATA,
                     &flags, &left, &first_unnamed, st);
    }
    for (i = 0; t != NULL && i < t->n_unit; i++) {
        const IcoSymUnit *u = &t->unit[i];
        unsigned f = uflag[i];

        if (f == 0) {
            continue;
        }
        if (nu == ICO_XB_MAX_UNITS) {
            flags |= ICO_XB_OVERFLOW;
            break;
        }
        if (u->unique) {
            f |= XU_UNIQUE;
        }
        f |= named_count(t, u->name_hash, ico_symtab_name(t, u->name)) << XU_COUNT_SHIFT;
        npos += (f & XU_POSITION) != 0;
        q = out_grow(&units, UNIT_BYTES);
        if (q == NULL) {
            goto done;
        }
        memset(q, 0, UNIT_BYTES);
        put64(q, u->start);
        put64(q + 8, u->size);
        put64(q + 16, u->name_hash);
        {
            int missing = 0;

            put64(q + 24, unit_hash(r, t, u, &missing));
            if (missing) {
                /* a function the version's record never hashed */
                note_unnamed(r, t, SIZE_MAX, u->start, ICO_XB_WHY_NOHASH, &flags, &left,
                             &first_unnamed, st);
            }
        }
        put32(q + 32, str_put(&strs, ico_symtab_name(t, u->name)));
        put32(q + 36, u->ordinal);
        put32(q + 40, f);
        nu++;
    }
    for (i = 0; t != NULL && i < t->n_data; i++) {
        const IcoSymData *d = &t->data[i];

        if (!dflag[i]) {
            continue;
        }
        if (nd == ICO_XB_MAX_DATA) {
            flags |= ICO_XB_OVERFLOW;
            break;
        }
        q = out_grow(&data, DATA_BYTES);
        if (q == NULL) {
            goto done;
        }
        memset(q, 0, DATA_BYTES);
        put64(q, d->start);
        put64(q + 8, d->size);
        put64(q + 16, d->name_hash);
        put32(q + 24, str_put(&strs, ico_symtab_name(t, d->name)));
        put32(q + 28, d->ordinal);
        if (dflag[i] == 2) {
            put32(q + 32, XD_EXACT | XD_MASKED);
            put64(q + 40, masked_hash(d->start, d->size, &p->image));
            nmask++;
        } else {
            put32(q + 32, (d->exact ? XD_EXACT : 0u) | (d->sec_size != 0 ? XD_SECTION : 0u));
            put32(q + 36, (uint32_t)d->sec_off);
            put64(q + 40, d->sec_size);
        }
        nd++;
    }
    for (i = 0; i < (size_t)r->n_blocks; i++) {
        const BlockRec *b = &r->block[i];

        q = out_grow(&blocks, BLOCK_BYTES);
        if (q == NULL) {
            goto done;
        }
        memset(q, 0, BLOCK_BYTES);
        put64(q, b->addr);
        put64(q + 8, b->size);
        put64(q + 16, b->offset);
        put32(q + 24, b->flags);
        put32(q + 28, str_put(&strs, b->name));
    }
    if (npe > ICO_XB_MAX_PAGES || npr > ICO_XB_MAX_PRODS) {
        flags |= ICO_XB_OVERFLOW;
        npe = npr = 0;
    }
    for (i = 0; i < npe; i++) {
        q = out_grow(&pages, PAGE_BYTES);
        if (q == NULL) {
            goto done;
        }
        put64(q, pe[i].w);
        put32(q + 8, pe[i].fiber);
        put32(q + 12, pe[i].flags);
    }
    for (i = 0; i < npr; i++) {
        q = out_grow(&prods, PROD_BYTES);
        if (q == NULL) {
            goto done;
        }
        put64(q, pr[i].ustart);
        put64(q + 8, pr[i].page);
        put32(q + 16, pr[i].off);
        put32(q + 20, pr[i].fiber);
    }
    for (i = 0; i < st->listed; i++) {
        const IcoXbUnnamed *u = &st->list[i];

        q = out_grow(&lst, LIST_BYTES);
        if (q == NULL) {
            goto done;
        }
        memset(q, 0, LIST_BYTES);
        put64(q, u->word);
        put64(q + 8, u->at);
        put64(q + 16, u->sym_off);
        put32(q + 24, str_put(&strs, u->where));
        put32(q + 28, str_put(&strs, u->section));
        put32(q + 32, str_put(&strs, u->sym));
        put32(q + 36, u->reason);
    }
    if (units.failed || data.failed || points.failed || blocks.failed || strs.failed ||
        lst.failed || pool.failed || pages.failed || prods.failed) {
        goto done;
    }
    total = H_BYTES3 + units.n + data.n + points.n + blocks.n + lst.n + pages.n + prods.n + strs.n +
            pool.n;
    sec = (unsigned char *)malloc(total);
    if (sec == NULL) {
        goto done;
    }
    memset(sec, 0, H_BYTES3);
    put32(sec + H_MAGIC, ICO_XB_MAGIC);
    put32(sec + H_VERSION, ICO_XB_VERSION);
    put32(sec + H_FLAGS, flags);
    put32(sec + H_RULES,
          p->legacy != NULL ? (uint32_t)p->legacy->lt->hash_rules : (uint32_t)ICO_CODE_HASH_RULES);
    put32(sec + H_ARCH, t != NULL ? (uint32_t)t->env.arch : 0u);
    put32(sec + H_UNITS, nu);
    put32(sec + H_DATA, nd);
    put32(sec + H_POINTS, np);
    put32(sec + H_BLOCKS, (uint32_t)r->n_blocks);
    put32(sec + H_STR, (uint32_t)strs.n);
    put64(sec + H_LAYOUT, t != NULL ? t->layout_hash : 0);
    put64(sec + H_UNNAMED, first_unnamed);
    put32(sec + H_VALUES, (uint32_t)r->n_vals);
    put32(sec + H_LEFT, left);
    put32(sec + H_POOL, (uint32_t)pool.n);
    put32(sec + H_LIST, st->listed);
    put32(sec + H_PAGES, (uint32_t)npe);
    put32(sec + H_PRODS, (uint32_t)npr);
    q = sec + H_BYTES3;
    put_bytes(q, units.p, units.n);
    q += units.n;
    put_bytes(q, data.p, data.n);
    q += data.n;
    put_bytes(q, points.p, points.n);
    q += points.n;
    put_bytes(q, blocks.p, blocks.n);
    q += blocks.n;
    put_bytes(q, lst.p, lst.n);
    q += lst.n;
    put_bytes(q, pages.p, pages.n);
    q += pages.n;
    put_bytes(q, prods.p, prods.n);
    q += prods.n;
    put_bytes(q, strs.p, strs.n);
    q += strs.n;
    put_bytes(q, pool.p, pool.n);
    *out = sec;
    *n = total;
    st->units = nu;
    st->positions = npos;
    st->data = nd;
    st->points = np - st->plain; /* the plain points apart (st->plain) */
    st->windows = nwin;
    st->pages = (unsigned)npe;
    st->producers = (unsigned)npr;
    st->data_masked = nmask;
    st->texts = ntext;
    st->blocks = (unsigned)r->n_blocks;
    st->values = (unsigned)r->n_vals;
    st->flags = flags;
    st->left = left;
    st->first_unnamed = first_unnamed;
    st->bytes = total;
    rc = 0;
done:
    free(units.p);
    free(data.p);
    free(points.p);
    free(blocks.p);
    free(strs.p);
    free(lst.p);
    free(pages.p);
    free(prods.p);
    free(pe);
    free(pr);
    free(pbad);
    free(r->fw);
    free(r->uh);
    free(pool.p);
    ro_index_free(index);
    free(freq);
    free(uflag);
    free(dflag);
    free(r->key);
    free(r->strict);
    free(r->lab);
    free(r->at);
    free(r->labels);
    free(r->snap);
    free(r);
    return rc;
}

/* the table's triple for the function at offset off from the image start */
static const uint64_t *legacy_hash_at(const uint64_t *hash, size_t n_hash, uint64_t off)
{
    size_t lo = 0, hi = n_hash;

    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;

        if (hash[3 * mid] < off) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < n_hash && hash[3 * lo] == off ? hash + 3 * lo : NULL;
}

int ico_xb_legacy_verify(const void *v2, size_t n, const IcoSymTab *old_tab, uint64_t old_lo,
                         const uint64_t *hash, size_t n_hash, int verify_rules, char *why,
                         size_t why_n)
{
    const unsigned char *s = (const unsigned char *)v2;
    uint32_t ver, nu, i;

    if (s == NULL || n < H_BYTES || get32(s + H_MAGIC) != ICO_XB_MAGIC) {
        snprintf(why, why_n, "its symbols record is missing");
        return -1;
    }
    ver = get32(s + H_VERSION);
    if (ver != 2 || (int)get32(s + H_ARCH) != ICO_CODE_A64) {
        snprintf(why, why_n, "its symbols record is not one a legacy table reads");
        return -1;
    }
    if ((int)get32(s + H_RULES) != verify_rules) {
        snprintf(why, why_n,
                 "the legacy table's code hashes to check it by are of rules %d, its record's "
                 "of rules %u",
                 verify_rules, (unsigned)get32(s + H_RULES));
        return -1;
    }
    if (get64(s + H_LAYOUT) != old_tab->layout_hash) {
        snprintf(why, why_n, "the legacy table is another version's (another game data layout)");
        return -1;
    }
    nu = get32(s + H_UNITS);
    if ((uint64_t)H_BYTES + (uint64_t)nu * UNIT_BYTES > n) {
        snprintf(why, why_n, "its symbols record does not hold what it says");
        return -1;
    }
    for (i = 0; i < nu; i++) {
        const unsigned char *u = s + H_BYTES + (size_t)i * UNIT_BYTES;
        const IcoSymUnit *o = ico_symtab_unit_at(old_tab, get64(u));

        /* every function the record names lies where the table puts one of
           the same start (a unit of the version's own table, a read-only
           symbol of its, which the record's version took for code) */
        if (o == NULL ? ico_symtab_data_at(old_tab, get64(u)) == NULL : o->start != get64(u)) {
            snprintf(why, why_n,
                     "the legacy table is another version's (a function of the record is not "
                     "where the table puts it)");
            return -1;
        }
        /* and its code is the table's: the record's hash (rules 1, the
           saver's own) is the table's hash of that function under those
           rules (its second column) */
        if (o != NULL && get64(u) >= old_lo) {
            const uint64_t *h = legacy_hash_at(hash, n_hash, get64(u) - old_lo);

            if (h == NULL || h[1] != get64(u + 24)) {
                snprintf(why, why_n,
                         "the legacy table is another build's (the code of a function of the "
                         "record differs from the table's)");
                return -1;
            }
        }
    }
    return 0;
}

int ico_xb_record_blocks(const void *secv, size_t n, IcoXbBlockFn fn, void *user)
{
    const unsigned char *s = (const unsigned char *)secv;
    uint32_t ver, nu, nd, np, nb, ns, i;
    size_t dbytes, pbytes, hbytes, at;

    if (s == NULL || n < H_BYTES || get32(s + H_MAGIC) != ICO_XB_MAGIC) {
        return -1;
    }
    ver = get32(s + H_VERSION);
    if (ver < 1 || ver > ICO_XB_VERSION || (ver >= 3 && n < H_BYTES3)) {
        return -1;
    }
    dbytes = ver >= 2 ? DATA_BYTES : DATA_BYTES_V1;
    pbytes = ver >= 3 ? POINT_BYTES : POINT_BYTES_V2;
    hbytes = ver >= 3 ? H_BYTES3 : H_BYTES;
    nu = get32(s + H_UNITS);
    nd = get32(s + H_DATA);
    np = get32(s + H_POINTS);
    nb = get32(s + H_BLOCKS);
    ns = get32(s + H_STR);
    at = hbytes + (size_t)nu * UNIT_BYTES + (size_t)nd * dbytes + (size_t)np * pbytes;
    if (nb > ICO_XB_MAX_BLOCKS || at + (size_t)nb * BLOCK_BYTES > n || ns == 0) {
        return -1;
    }
    {
        /* the names: after the blocks, the version 3 list and pages */
        size_t str_at = at + (size_t)nb * BLOCK_BYTES;

        if (ver >= 3) {
            str_at += (size_t)get32(s + H_LIST) * LIST_BYTES +
                      (size_t)get32(s + H_PAGES) * PAGE_BYTES +
                      (size_t)get32(s + H_PRODS) * PROD_BYTES;
        }
        if (str_at + ns > n || s[str_at + ns - 1] != 0) {
            return -1;
        }
        for (i = 0; i < nb; i++) {
            const unsigned char *b = s + at + (size_t)i * BLOCK_BYTES;
            const uint32_t nm = get32(b + 28);

            fn(user, nm < ns ? (const char *)s + str_at + nm : "", get64(b + 8), get32(b + 24),
               get64(b), get64(b + 16));
        }
    }
    return 0;
}

/* --- loading ------------------------------------------------------------------------ */

const char *ico_xb_kind_text(int kind)
{
    switch (kind) {
    case ICO_XB_OK:
        return "nothing";
    case ICO_XB_CODE:
        return "the game's code";
    case ICO_XB_DATA:
        return "the game's data";
    case ICO_XB_BLOCKS:
        return "the port's saved blocks";
    case ICO_XB_PINNED:
        return "nothing it can be translated with";
    }
    return "a damaged record";
}

#if defined(__GNUC__)
__attribute__((format(printf, 3, 4)))
#endif
static void verdict(IcoXbVerdict *v, int kind, const char *fmt, ...)
{
    va_list ap;
    char m[sizeof v->why];

    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    if (v->blocked > 0) {
        /* a later stop after obstacles named: the first stays the
           refusal's, this one joins the others */
        const size_t k = strlen(v->more);

        if (k + 4 < sizeof v->more) {
            snprintf(v->more + k, sizeof v->more - k, "%s%s", k > 0 ? "; " : "", m);
        }
        v->blocked++;
        return;
    }
    v->kind = kind;
    snprintf(v->why, sizeof v->why, "%s", m);
}

typedef struct Spans {
    IcoStateSpan *p;
    size_t n, cap;
    int failed;
} Spans;

/* 1 when a record's words nothing names are all listed and each lies in a
   section of the saving build's unwinder tables (ico_xb_plain_section),
   found in data (a record from before the plain points, up to v0.12.5,
   left such words unnamed): numbers, which the load keeps as they are.
   The list holds the saving build's own reading of its symbol file. */
static int unnamed_all_plain(const IcoXbVerdict *v, uint64_t old_image_lo)
{
    unsigned i;

    if (v->left == 0 || v->listed != v->left) {
        return 0;
    }
    for (i = 0; i < v->listed; i++) {
        const IcoXbUnnamed *e = &v->list[i];

        if (!ico_xb_plain_section(e->section) ||
            (e->reason != ICO_XB_WHY_DATA && e->reason != ICO_XB_WHY_READONLY) ||
            e->word < old_image_lo) {
            return 0;
        }
    }
    return 1;
}

static void span_add(Spans *s, uint64_t lo, uint64_t hi, uint64_t now)
{
    if (s->failed) {
        return;
    }
    if (s->n == s->cap) {
        const size_t cap = s->cap ? s->cap * 2 : 256;
        IcoStateSpan *q = (IcoStateSpan *)realloc(s->p, cap * sizeof *q);

        if (q == NULL) {
            s->failed = 1;
            return;
        }
        s->p = q;
        s->cap = cap;
    }
    s->p[s->n].lo = lo;
    s->p[s->n].hi = hi;
    s->p[s->n].now = now;
    s->n++;
}

static int span_cmp(const void *a, const void *b)
{
    const IcoStateSpan *x = (const IcoStateSpan *)a, *y = (const IcoStateSpan *)b;

    if (x->lo != y->lo) {
        return x->lo < y->lo ? -1 : 1;
    }
    return x->hi < y->hi ? -1 : x->hi > y->hi;
}

/* Sorted, so a word lands in one span only: where a span starts inside
   the one before it (a variable's included end address is the next one's
   start), the later start wins; a span wholly inside the one before it
   is dropped; a point repeated keeps its first translation. */
static void spans_settle(Spans *s, int points)
{
    size_t i, k = 0;

    if (s->n > 1) { /* an empty list's array is NULL: qsort's base is declared
                     * non-null (CI's UBSan on state_port) */
        qsort(s->p, s->n, sizeof *s->p, span_cmp);
    }
    for (i = 0; i < s->n; i++) {
        if (k > 0 && s->p[i].lo <= s->p[k - 1].hi) {
            if (points || s->p[i].hi <= s->p[k - 1].hi) {
                continue;
            }
            if (s->p[i].lo == s->p[k - 1].lo) {
                k--;
            } else {
                s->p[k - 1].hi = s->p[i].lo - 1;
            }
        }
        s->p[k++] = s->p[i];
    }
    s->n = k;
}

/* a window's text for a log line: from its word's offset to the NUL or
   the stored bytes' end, at most 40 bytes, a byte outside printable ASCII
   as '?' */
static void show_text(char *out, size_t n, const unsigned char *b, size_t stored, size_t at)
{
    size_t k = 0;

    for (; at < stored && b[at] != 0 && k + 1 < n && k < 40; at++) {
        out[k++] = b[at] >= 0x20 && b[at] < 0x7f ? (char)b[at] : '?';
    }
    out[k < n ? k : n - 1] = '\0';
}

/* the first place in this image's read-only data that holds the n bytes
   (a version 2 text point) */
static uint64_t find_text(const IcoStateImage *im, const unsigned char *b, size_t n)
{
    int i;

    for (i = 0; i < im->n_ro; i++) {
        const unsigned char *p = (const unsigned char *)(uintptr_t)im->ro_lo[i];
        const unsigned char *end = (const unsigned char *)(uintptr_t)im->ro_hi[i];

        while (p + n <= end) {
            const unsigned char *q = (const unsigned char *)memchr(p, b[0], (size_t)(end - p));

            if (q == NULL || q + n > end) {
                break;
            }
            if (memcmp(q, b, n) == 0) {
                return (uint64_t)(uintptr_t)q;
            }
            p = q + 1;
        }
    }
    return 0;
}

static void fiber_points_free(IcoXbVerdict *v)
{
    size_t i;

    for (i = 0; i < v->n_fiber; i++) {
        if (v->fiber_point != NULL) {
            free(v->fiber_point[i]);
        }
        if (v->fiber_place != NULL) {
            free(v->fiber_place[i]);
        }
        if (v->fiber_mark != NULL) {
            free(v->fiber_mark[i]);
        }
    }
    free(v->fiber_point);
    free(v->fiber_n_point);
    free(v->fiber_place);
    free(v->fiber_n_place);
    free(v->fiber_mark);
    free(v->fiber_n_mark);
    v->fiber_point = NULL;
    v->fiber_n_point = NULL;
    v->fiber_place = NULL;
    v->fiber_n_place = NULL;
    v->fiber_mark = NULL;
    v->fiber_n_mark = NULL;
    v->n_fiber = 0;
}

/* a unit with a thread inside, then and now (the page words' producers) */
typedef struct UMap {
    uint64_t old, now, size; /* size: the unit's here (a producer's offset lies inside it) */
    const char *name;
} UMap;

static int umap_cmp(const void *a, const void *b)
{
    const UMap *x = (const UMap *)a, *y = (const UMap *)b;

    return x->old < y->old ? -1 : x->old > y->old;
}

static const UMap *umap_find(const UMap *m, size_t n, uint64_t old)
{
    size_t lo = 0, hi = n;

    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;

        if (m[mid].old < old) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return lo < n && m[lo].old == old ? &m[lo] : NULL;
}

/* a point that blocks the state: the first in why (and kind), the others
   after it in more as they fit; all counted (the check goes on through the
   points, so one refusal names every word that blocks) */
static void block(IcoXbVerdict *v, int kind, const char *fmt, ...)
{
    char m[sizeof v->why];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(m, sizeof m, fmt, ap);
    va_end(ap);
    if (v->blocked == 0) {
        v->kind = kind;
        snprintf(v->why, sizeof v->why, "%s", m);
    } else {
        const size_t k = strlen(v->more);

        if (k + 4 < sizeof v->more) {
            snprintf(v->more + k, sizeof v->more - k, "%s%s", k > 0 ? "; " : "", m);
        }
    }
    v->blocked++;
}

/* 1 when the n bytes are one value repeated (fill: zeros, 0xff, padding;
   where such a run lies says nothing of an object) */
static int one_byte(const unsigned char *b, size_t n)
{
    size_t i;

    for (i = 1; i < n; i++) {
        if (b[i] != b[0]) {
            return 0;
        }
    }
    return 1;
}

/* 1 when the record lists w as a page word (an ADRP of a function with a
   live frame on some fiber makes it: the page rule decides it) */
static int page_word(const unsigned char *pg, uint32_t npg, uint64_t w)
{
    uint32_t i;

    for (i = 0; i < npg; i++) {
        if (get64(pg + (size_t)i * PAGE_BYTES) == w) {
            return 1;
        }
    }
    return 0;
}

/* the places a forward placement looks among for the saving build's
   neighbour (more: refused, as two were before) */
#define FWD_PLACES 8

/* every place (at most cap) where the n bytes b lie in the image's read-only
   data (the image's own addresses), anchored on their rarest byte as
   find_in is; their count, cap + 1 when more */
static unsigned find_each(const IcoStateImage *im, const uint32_t *freq, const unsigned char *b,
                          size_t n, uint64_t *at, unsigned cap)
{
    size_t k = 0, i;
    unsigned c = 0;
    int r;

    for (i = 1; i < n; i++) {
        if (freq[b[i]] < freq[b[k]]) {
            k = i;
        }
    }
    for (r = 0; r < im->n_ro; r++) {
        const unsigned char *lo = (const unsigned char *)(uintptr_t)im->ro_lo[r];
        const unsigned char *hi = (const unsigned char *)(uintptr_t)im->ro_hi[r];
        const unsigned char *p, *last;

        if (hi <= lo || (size_t)(hi - lo) < n) {
            continue;
        }
        p = lo + k;
        last = hi - n + k; /* the anchor's last place */
        while (p <= last) {
            const unsigned char *q = (const unsigned char *)memchr(p, b[k], (size_t)(last - p) + 1);

            if (q == NULL) {
                break;
            }
            if (memcmp(q - k, b, n) == 0) {
                if (c == cap) {
                    return cap + 1;
                }
                at[c++] = (uint64_t)(uintptr_t)(q - k);
            }
            p = q + 1;
        }
    }
    return c;
}

/* 1 when the place c here has the saving build's neighbour of a word that
   build named old_sym+old_off: c lies inside no named data item here, and
   the item nearest at or below it is a read-only data symbol of that name,
   the only one of the name here, which ends at or before old_off (the
   record's window says the word lay inside no named item there: a word in
   a variable or a named constant is recorded by its name, not its bytes;
   the end of a sized item counts as outside it, as the save reads it) */
static int fwd_neighbour(const IcoSymTab *t, uint64_t c, const char *old_sym, uint64_t old_off)
{
    uint64_t off = 0;
    const char *nm;
    const IcoSymData *d;

    if (t == NULL || old_sym[0] == '\0') {
        return 0;
    }
    d = ico_symtab_data_at(t, c);
    if (d != NULL && !(d->exact && c == d->start + d->size)) {
        return 0;
    }
    nm = ico_symtab_nearest(t, c, &off);
    if (nm == NULL || strcmp(nm, old_sym) != 0 || off > c) {
        return 0;
    }
    d = ico_symtab_data_at(t, c - off);
    return d != NULL && d->start == c - off && d->unique && d->size <= old_off &&
           strcmp(ico_symtab_name(t, d->name), old_sym) == 0;
}

/* The second attempt for a read-only word whose window was found nowhere
   here (state_xbuild.h: by content, NOT proven): the window's bytes from the
   word on, at least 8, not one repeated byte, for a word that is no page
   word of the record, found exactly once in this build's read-only data, or
   found at up to FWD_PLACES places of which exactly one has the saving
   build's neighbour (fwd_neighbour: the same named read-only item nearest
   below it, inside no named item).  1 and *now (the word's place here),
   *count the places; 0 when the bytes from the word on are not usable
   (*count then says whether they lie here more than once) */
static int forward_place(const IcoStateImage *im, const uint32_t *freq, const IcoSymTab *t,
                         const unsigned char *b, size_t stored, size_t at, int text, int hashed,
                         const unsigned char *pg, uint32_t npg, uint64_t old, const char *old_sym,
                         uint64_t old_off, uint64_t *now, unsigned *count)
{
    uint64_t each[FWD_PLACES];
    unsigned i, hit = 0;

    *count = 0;
    if (text || hashed || at == 0 || at >= stored || stored - at < 8 ||
        one_byte(b + at, stored - at) || ((old & 0xFFFu) == 0 && page_word(pg, npg, old))) {
        return 0;
    }
    *count = find_each(im, freq, b + at, stored - at, each, FWD_PLACES);
    if (*count == 1) {
        *now = each[0];
        return 1;
    }
    if (*count < 2 || *count > FWD_PLACES) {
        return 0;
    }
    for (i = 0; i < *count; i++) {
        if (fwd_neighbour(t, each[i], old_sym, old_off)) {
            *now = each[i];
            hit++;
        }
    }
    return hit == 1;
}

/* a producer of a page word, for the page pass */
typedef struct PageCand {
    const UMap *m;
    uint32_t off;
    uint64_t page;
    int live;
} PageCand;

/* by the saving version's legacy table (IcoXbNow.carry_lt), whether the
   page the ADRP at offset off of the function m (this build's copy, whose
   ADRPs lie where the version's do: its hash compared) makes can be held by
   a paused thread there: 1, 0, or -1 when the table does not judge it (no
   table, no row, not judged, another count of ADRPs) */
static int carried_by_table(const IcoLegacyTable *lt, uint64_t old_lo, const UMap *m, uint32_t off)
{
    if (lt == NULL || m->old < old_lo) {
        return -1;
    }
    return adrp_carried_old(lt, m->old - old_lo, m->now, m->size, off);
}

/* --- page words by where they are held (state_xbuild.h, state_frames.h) ------- */

/* a unit's analysis for the unwinding, made on first need */
typedef struct PlFn {
    uint32_t *ws;
    IcoFrameFn fn;
    int made;
} PlFn;

/* one fiber's frames, unwound on first need */
typedef struct PlFiber {
    int ok;
    char why[176];
    const IcoXbFiber *f;
    uint64_t regs[ICO_FRAMES_CTX_WORDS];
    IcoFrame fr[ICO_FRAMES_MAX];
    size_t n;
} PlFiber;

typedef struct PlCtx {
    const UMap *umap; /* sorted by old */
    size_t n_umap;
    PlFn *fns; /* per umap entry */
    const IcoSymTab *t;
    const unsigned char *prd; /* the record's producers */
    uint32_t npr;
    const IcoXbNow *now;
    PlFiber **fib; /* per fiber slot */
    size_t n_fib;
} PlCtx;

/* the umap entry whose function holds old address a, or -1 */
static long umap_at(const UMap *m, size_t n, uint64_t a)
{
    size_t lo = 0, hi = n;

    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;

        if (m[mid].old <= a) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (lo == 0 || a - m[lo - 1].old >= m[lo - 1].size) {
        return -1;
    }
    return (long)(lo - 1);
}

static PlFn *pl_fn(PlCtx *c, long i)
{
    PlFn *p = &c->fns[i];

    if (!p->made) {
        const UMap *m = &c->umap[i];
        const size_t words = (size_t)(m->size / 4);
        IcoA64Text tx;

        p->made = 1;
        p->ws = (uint32_t *)malloc((words ? words : 1) * sizeof *p->ws);
        if (p->ws == NULL) {
            p->fn.err = ICO_FR_NOMEM;
            return p;
        }
        tx.bytes = (const void *)(uintptr_t)c->t->env.text_lo;
        tx.lo = c->t->env.text_lo;
        tx.hi = c->t->env.text_hi;
        (void)ico_code_a64_unpatch((const void *)(uintptr_t)m->now, words, m->now, &tx, p->ws);
        (void)ico_frames_fn_init(&p->fn, p->ws, words);
    }
    return p;
}

static int pl_look(void *user, uint64_t ra, IcoFrameFn **fn, uint64_t *start, const char **name)
{
    PlCtx *c = (PlCtx *)user;
    const long i = umap_at(c->umap, c->n_umap, ra);
    PlFn *p;

    if (i < 0) {
        return 0;
    }
    p = pl_fn(c, i);
    *fn = &p->fn;
    *start = c->umap[i].old;
    *name = c->umap[i].name;
    return 1;
}

/* fiber slot s's frames (NULL: no memory) */
static PlFiber *pl_fiber(PlCtx *c, uint32_t s)
{
    PlFiber *pf;
    size_t i;

    if (s >= c->n_fib) {
        return NULL;
    }
    if (c->fib[s] != NULL) {
        return c->fib[s];
    }
    pf = (PlFiber *)calloc(1, sizeof *pf);
    if (pf == NULL) {
        return NULL;
    }
    c->fib[s] = pf;
    for (i = 0; i < c->now->n_fibers; i++) {
        if (c->now->fibers[i].slot == s) {
            pf->f = &c->now->fibers[i];
        }
    }
    if (pf->f == NULL) {
        snprintf(pf->why, sizeof pf->why, "its saved bytes are not in the state");
    } else if ((uint64_t)pf->f->regs_off + 8u * ICO_FRAMES_CTX_WORDS > pf->f->ctrl_bytes) {
        snprintf(pf->why, sizeof pf->why, "its saved registers are not in its control page");
    } else {
        IcoFrameStack st;

        memcpy(pf->regs, pf->f->ctrl + pf->f->regs_off, sizeof pf->regs);
        st.regs = pf->regs;
        st.stack = pf->f->stack;
        st.lo = pf->f->slot_base + pf->f->stack_off;
        st.hi = st.lo + pf->f->stack_bytes;
        pf->ok = ico_frames_unwind(&st, pl_look, c, pf->fr, ICO_FRAMES_MAX, &pf->n, pf->why,
                                   sizeof pf->why) == 0;
    }
    return pf;
}

static const char *pl_kind(unsigned x)
{
    switch (x) {
    case ICO_SRC_LOAD:
        return "a 64-bit load";
    case ICO_SRC_CALL:
        return "a call's result";
    case ICO_SRC_ARG:
        return "an argument it was called with";
    case ICO_SRC_FRAME:
        return "a frame address";
    case ICO_SRC_ADD:
        return "an ADD of an offset";
    default:
        return "a write the rule does not follow";
    }
}

/* a register place resolved: its value here and where it came from */
typedef struct PlRes {
    uint64_t now;
    size_t frame;  /* the frame of the ADRP taken */
    unsigned reg;  /* the register there */
    uint32_t at;   /* the ADRP's offset in its function */
    unsigned cand; /* the candidates that reach the place */
} PlRes;

#define PL_SRC 32

/* frame i's x<r> at its paused call holding w (fiber fib's slot + 1): 1
   and *res, 0 with why (refused), -1 no memory */
static int pl_reg(PlCtx *c, PlFiber *pf, uint32_t fib, uint64_t w, size_t i, unsigned r, PlRes *res,
                  char *why, size_t wn)
{
    IcoRegSrc src[PL_SRC];
    const IcoFrame *fr;
    const UMap *m;
    unsigned ex, k;
    int ns, have = 0;

    if (i >= pf->n) {
        snprintf(why, wn,
                 "x%u reaches the fiber's start, where no frame wrote it (minicoro's first "
                 "registers hold no page)",
                 r);
        return 0;
    }
    fr = &pf->fr[i];
    m = umap_find(c->umap, c->n_umap, fr->start);
    ns = ico_frames_reg_sources(fr->fn, fr->call, r, src, PL_SRC, &ex);
    if (ns < 0 || m == NULL) {
        return -1;
    }
    if (ex > 0 && (w >> 32) == 0) {
        /* a 32-bit write is passed over only because an image address lies
           above 4 GB (state_xbuild.h ICO_XB_LOW_IMAGE pins any other) */
        snprintf(why, wn,
                 "x%u in %s (waiting in its call at +0x%zx) is written as 32 bits on a path, and "
                 "the word lies below 4 GB",
                 r, fr->name, 4 * fr->call);
        return 0;
    }
    if (ns > PL_SRC) {
        snprintf(why, wn, "x%u in %s (waiting in its call at +0x%zx) has more than %d sources", r,
                 fr->name, 4 * fr->call, PL_SRC);
        return 0;
    }
    memset(res, 0, sizeof *res);
    for (k = 0; k < (unsigned)ns; k++) {
        PlRes one;

        memset(&one, 0, sizeof one);
        if (src[k].kind == ICO_SRC_FOREIGN) {
            snprintf(why, wn, "x%u in %s (waiting in its call at +0x%zx) comes from %s at +0x%x", r,
                     fr->name, 4 * fr->call, pl_kind(src[k].x), 4u * src[k].at);
            return 0;
        }
        if (src[k].kind == ICO_SRC_ENTRY) {
            const int e = pl_reg(c, pf, fib, w, i + 1, src[k].x, &one, why, wn);

            if (e <= 0) {
                return e;
            }
        } else {
            const uint32_t off = 4u * src[k].at;
            int named = 0, made = 0;
            uint32_t p;

            for (p = 0; p < c->npr; p++) {
                const unsigned char *pp = c->prd + (size_t)p * PROD_BYTES;

                if (get32(pp + 20) == fib && get64(pp) == fr->start && get32(pp + 16) == off) {
                    named = 1;
                    made |= get64(pp + 8) == w;
                }
            }
            if (!named) {
                snprintf(why, wn,
                         "x%u in %s (waiting in its call at +0x%zx) comes from the ADRP at +0x%x, "
                         "which the save names for no page of this fiber",
                         r, fr->name, 4 * fr->call, off);
                return 0;
            }
            if (!made) {
                continue; /* its page there was another: not this word's maker */
            }
            one.now = adrp_page(m->now + off, code32(m->now + off));
            if (one.now == 1) {
                snprintf(why, wn, "the function %s changed", fr->name);
                return 0;
            }
            one.frame = i;
            one.reg = r;
            one.at = off;
            one.cand = 1;
        }
        if (!have) {
            *res = one;
            have = 1;
        } else if (one.now != res->now) {
            snprintf(why, wn,
                     "x%u in %s (waiting in its call at +0x%zx) may come from ADRPs that make two "
                     "pages here (0x%llx, 0x%llx)",
                     r, fr->name, 4 * fr->call, (unsigned long long)res->now,
                     (unsigned long long)one.now);
            return 0;
        } else {
            res->cand += one.cand;
        }
    }
    if (!have) {
        snprintf(why, wn,
                 "x%u in %s (waiting in its call at +0x%zx): no ADRP that reaches it made this "
                 "page in the saving build",
                 r, fr->name, 4 * fr->call);
        return 0;
    }
    return 1;
}

/* a growing list of places */
typedef struct PlList {
    IcoStatePlace *p;
    size_t n, cap;
} PlList;

static int pl_push(PlList *l, uint64_t off, uint64_t old, uint64_t now)
{
    if (l->n == l->cap) {
        const size_t c = l->cap ? l->cap * 2 : 16;
        IcoStatePlace *q = (IcoStatePlace *)realloc(l->p, c * sizeof *q);

        if (q == NULL) {
            return -1;
        }
        l->p = q;
        l->cap = c;
    }
    l->p[l->n].off = off;
    l->p[l->n].old = old;
    l->p[l->n].now = now;
    l->n++;
    return 0;
}

/* one register place (frame i's x<r>): resolved into l and logged, 0
   refused (why), -1 no memory */
static int pl_place(PlCtx *c, PlFiber *pf, uint32_t fib, uint64_t w, uint32_t fl, int have_n,
                    uint64_t to, size_t i, unsigned r, uint64_t off, const char *what,
                    unsigned nprod, PlList *l, IcoXbVerdict *v, char *why, size_t wn)
{
    PlRes res;
    const int e = pl_reg(c, pf, fib, w, i, r, &res, why, wn);

    if (e <= 0) {
        return e;
    }
    /* a place traced to the ADRP holds its page, also where the value is
       an ordinary address too (PG_ORDINARY): the resumed function reads
       the register with this build's own offsets into the page, and a
       copy of the value elsewhere on the fiber has no translation (a
       miss when live) */
    (void)fl;
    (void)have_n;
    (void)to;
    if (pl_push(l, off, w, res.now) != 0) {
        return -1;
    }
    if (v->place_logged < ICO_XB_PLACE_LOG) {
        IcoXbPlaceRes *e2 = &v->plres[v->place_logged++];
        const IcoFrame *h = &pf->fr[res.frame];

        e2->fiber = fib - 1u;
        e2->old = w;
        e2->now = res.now;
        snprintf(e2->where, sizeof e2->where, "%s (%s's x%u, waiting in its call at +0x%zx)", what,
                 h->name, res.reg, 4 * h->call);
        snprintf(e2->by, sizeof e2->by, "%s+0x%x", h->name, (unsigned)res.at);
        e2->n_prod = nprod;
        e2->n_reach = res.cand;
    }
    return 1;
}

/* Page word w of fiber fib (its slot + 1), flags fl, made by nprod ADRPs
   whose pages here differ: every place on the fiber that holds it,
   resolved (state_xbuild.h).  1 with its places in *l (left ones counted
   in *left), 0 refused (why), -1 no memory. */
static int pl_word(PlCtx *c, uint32_t fib, uint64_t w, uint32_t fl, int have_n, uint64_t to,
                   unsigned nprod, PlList *l, unsigned *left, IcoXbVerdict *v, char *why, size_t wn)
{
    PlFiber *pf = pl_fiber(c, fib - 1u);
    const IcoXbFiber *f;
    uint64_t base, off;
    char what[64];
    int e;

    l->n = 0;
    *left = 0;
    if (pf == NULL) {
        return -1;
    }
    if (!pf->ok) {
        snprintf(why, wn, "its frames cannot be followed: %.160s", pf->why);
        return 0;
    }
    f = pf->f;
    /* the control page: the switch's saved x19-x28 are frame 0's */
    for (off = 0; off + 8 <= f->ctrl_bytes; off += 8) {
        uint64_t x;

        memcpy(&x, f->ctrl + off, 8);
        if (x != w || (off >= f->skip_off && off < (uint64_t)f->skip_off + f->skip_n)) {
            continue;
        }
        if (off >= f->regs_off && off < f->regs_off + 80u) {
            const unsigned r = 19u + (unsigned)((off - f->regs_off) / 8u);

            snprintf(what, sizeof what, "its saved x%u", r);
            e = pl_place(c, pf, fib, w, fl, have_n, to, 0, r, off, what, nprod, l, v, why, wn);
            if (e <= 0) {
                return e;
            }
        } else if (off >= f->regs_off + 8u * ICO_FRC_D8 &&
                   off < f->regs_off + 8u * ICO_FRAMES_CTX_WORDS) {
            snprintf(why, wn, "it is held in d%u of its saved registers",
                     8u + (unsigned)((off - f->regs_off) / 8u - ICO_FRC_D8));
            return 0;
        } else {
            snprintf(why, wn,
                     "it is held at offset 0x%llx of the fiber's control page, no saved x19-x28",
                     (unsigned long long)off);
            return 0;
        }
    }
    /* the stack */
    base = f->slot_base + f->stack_off;
    for (off = 0; off + 8 <= f->stack_bytes; off += 8) {
        const uint64_t a = base + off, so = (uint64_t)f->stack_off + off;
        uint64_t x;
        size_t i;
        unsigned r;

        memcpy(&x, f->stack + off, 8);
        if (x != w) {
            continue;
        }
        if (a < pf->fr[0].sp) {
            /* below frame 0's sp: a dead frame's word, left as the
               relocation leaves every dead-frame word (state_reloc.h),
               which a later frame's unset local may read (fiber.c's save).
               The split is sp itself, not ico_state_stack_dead_bytes'
               sp - ICO_STATE_RED_ZONE: this rule runs only on an Android
               state (ico_xb_check's now->android test), where AAPCS64 has
               no red zone and frame 0's sp is the one _mco_switch saved
               (it writes nothing to the stack), so [sp - 128, sp) is dead
               as well; the shared split keeps those 128 bytes live for
               System V's red zone.  The word at sp itself is frame 0's
               (state_name's PF_ATSP). */
            if (pl_push(l, so, w, w) != 0) {
                return -1;
            }
            (*left)++;
            continue;
        }
        for (i = 0; i < pf->n && !(a >= pf->fr[i].sp && a < pf->fr[i].cfa); i++) {}
        if (i == pf->n) {
            snprintf(why, wn, "it is held above the fiber's last frame");
            return 0;
        }
        {
            const IcoFrame *fr = &pf->fr[i];
            const uint64_t cc = fr->cfa - a;

            if (cc == fr->fn->su.rec || cc == fr->fn->su.rec - 8u) {
                snprintf(why, wn, "it is held in the frame record of %s", fr->name);
                return 0;
            }
            for (r = 0; r < 10u && fr->fn->su.save[r] != cc; r++) {}
            if (r < 10u) {
                snprintf(what, sizeof what, "x%u's save slot in %s's frame", 19u + r, fr->name);
                e = pl_place(c, pf, fib, w, fl, have_n, to, i + 1, 19u + r, so, what, nprod, l, v,
                             why, wn);
                if (e <= 0) {
                    return e;
                }
                continue;
            }
            /* Any other word of a frame (a local, a spill, padding, an
               outgoing argument) is refused, whatever reads it.  Six reviews
               in a row broke an argument that such a word is read by no one,
               and on every release here no word was ever left by it (frame
               0 of every fiber, ico_fiber_yield, never had the form), so no
               argument about readers is made: what is left is only what
               needs none, a word below frame 0's sp (above), and every
               other place is a save slot or a context slot, which is set. */
            snprintf(
                why, wn,
                "a stale page word in a stack slot that no rule resolves: fiber slot %u, "
                "stack offset 0x%llx, CFA-0x%llx of %s's frame (waiting in its call at +0x%zx)",
                fib - 1u, (unsigned long long)so, (unsigned long long)cc, fr->name, 4 * fr->call);
            return 0;
        }
    }
    if (l->n == 0) {
        snprintf(why, wn, "it is not in the fiber's saved bytes");
        return 0;
    }
    return 1;
}

static void pl_free(PlCtx *c)
{
    size_t i;

    for (i = 0; c->fns != NULL && i < c->n_umap; i++) {
        ico_frames_fn_free(&c->fns[i].fn);
        free(c->fns[i].ws);
    }
    free(c->fns);
    for (i = 0; c->fib != NULL && i < c->n_fib; i++) {
        free(c->fib[i]);
    }
    free(c->fib);
    memset(c, 0, sizeof *c);
}

static void pl_lists_free(PlList *fpl, PlList *fmk, size_t n, PlList *one)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (fpl != NULL) {
            free(fpl[i].p);
        }
        if (fmk != NULL) {
            free(fmk[i].p);
        }
    }
    free(fpl);
    free(fmk);
    free(one->p);
    one->p = NULL;
}

static int u64_sort(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;

    return x < y ? -1 : x > y;
}

static int place_cmp(const void *a, const void *b)
{
    const IcoStatePlace *x = (const IcoStatePlace *)a, *y = (const IcoStatePlace *)b;

    return x->off < y->off ? -1 : x->off > y->off;
}

/* the saving version's current-rules hash of its unit u (its legacy table's
   row), or NULL */
static const uint64_t *old_row(const IcoXbNow *now, const IcoSymUnit *u)
{
    return u != NULL && u->start >= now->old_image_lo
               ? legacy_hash_at(now->old_hash, now->n_old_hash, u->start - now->old_image_lo)
               : NULL;
}

/* ICO_XB_NAMESAKE_RULE (state_xbuild.h): whether the record's function of a
   repeated name (name_hash, nm, its ordinal ord, its start old_start in the
   saving build), changed here as w, is told apart from its namesakes: 1 yes,
   0 no, -1 when the saving version's functions were not given
   (IcoXbNow.old_tab, old_hash).  Every one of them must have its row in the
   saving version's table; the changed one's own code there must differ from
   every namesake's there (else which was which is not known), and every
   other one must keep its code here at its own number, unlike the changed
   one's code here and unlike each other's. */
static int namesake_told(const IcoXbNow *now, IcoSymTab *t, uint64_t name_hash, const char *nm,
                         uint32_t ord, uint64_t old_start, const IcoSymUnit *w)
{
    const IcoSymUnit *o;
    const uint64_t *mine;
    uint64_t seen[ICO_XB_NAMESAKE_MAX], hw;
    uint32_t k, q, n_old, n_new;

    if (now->old_tab == NULL || now->old_hash == NULL || now->old_image_lo == 0) {
        return now->no_table ? 0 : -1;
    }
    n_old = named_count(now->old_tab, name_hash, nm);
    n_new = named_count(t, name_hash, nm);
    o = ico_symtab_unit_named(now->old_tab, name_hash, nm, ord);
    if (n_old < 2 || n_old != n_new || n_old > ICO_XB_NAMESAKE_MAX || o == NULL ||
        o->start != old_start) {
        return 0;
    }
    mine = old_row(now, o);
    if (mine == NULL) {
        return 0;
    }
    hw = ico_symtab_unit_hash_rules(t, w, ICO_CODE_HASH_RULES);
    for (k = 0; k < n_old; k++) {
        const uint64_t *row;
        const IcoSymUnit *nk;

        if (k == ord) {
            continue;
        }
        row = old_row(now, ico_symtab_unit_named(now->old_tab, name_hash, nm, k));
        nk = ico_symtab_unit_named(t, name_hash, nm, k);
        /* a row for it; its code there not the changed one's there; unchanged
           here at its own number, unlike the changed one here */
        if (row == NULL || row[2] == mine[2] || nk == NULL ||
            ico_symtab_unit_hash_rules(t, nk, ICO_CODE_HASH_RULES) != row[2] || hw == row[2]) {
            return 0;
        }
        /* and unlike every other namesake (two of one code are not told
           apart by it) */
        for (q = 0; q < k; q++) {
            if (q != ord && seen[q] == row[2]) {
                return 0;
            }
        }
        seen[k] = row[2];
    }
    return 1;
}

/* whether this build's function w has the code hash of the record's u */
static int unit_same(const IcoXbNow *now, IcoSymTab *t, const IcoXbUnitIn *u, const IcoSymUnit *w)
{
    if (u->xlated == 1) {
        return legacy_hash_at(now->xlate, now->n_xlate, u->old_start - now->old_image_lo)[2] ==
               ico_symtab_unit_hash(t, w);
    }
    return ico_symtab_unit_hash_rules(t, w, u->rules) == u->hash;
}

/* ICO_XB_NUMBER_RULE: whether the number of the record's u among the
   functions of its name means the same function here: 1, 0, or -1 when the
   saving version's functions must be given to tell */
static int number_holds(const IcoXbNow *now, IcoSymTab *t, const IcoXbUnitIn *u)
{
    const uint32_t n_new = named_count(t, u->name_hash, u->name);
    const IcoSymUnit *w;
    uint32_t k, alike = 0;

    if (u->unique || u->count != 0) {
        return n_new == (u->unique ? 1u : u->count);
    }
    if (now->old_tab != NULL) {
        return n_new == named_count(now->old_tab, u->name_hash, u->name);
    }
    if (!now->no_table) {
        return -1;
    }
    /* a build without a legacy table: the record alone.  It names as many
       of them as are here, or one alone here has that code */
    if (u->seen >= n_new) {
        return u->seen == n_new;
    }
    for (k = 0; (w = ico_symtab_unit_named(t, u->name_hash, u->name, k)) != NULL; k++) {
        alike += (uint32_t)unit_same(now, t, u, w);
    }
    return alike == 1;
}

int ico_xb_unit_stale(const IcoXbNow *now, const IcoXbUnitIn *u)
{
    const uint64_t *row;

    if (now->old_hash == NULL || now->old_image_lo == 0) {
        return now->no_table ? 0 : -1;
    }
    row = u->old_start >= now->old_image_lo
              ? legacy_hash_at(now->old_hash, now->n_old_hash, u->old_start - now->old_image_lo)
              : NULL;
    /* the table is the saving build's: its function there has the record's
       hash (under the record's rules, or this build's) */
    if (now->old_holds == NULL || row == NULL || (row[1] != u->hash && row[2] != u->hash)) {
        return 0;
    }
    return now->old_holds[(size_t)(row - now->old_hash) / 3u] == 0;
}

/* whether a live 8-aligned word of the fibers is the address of a page
   inside [lo, hi): an ADRP of the function that waits there may have made
   it, whatever function lies at it */
static int page_inside(const IcoXbNow *now, uint64_t lo, uint64_t hi)
{
    uint64_t p;

    for (p = (lo + 0xFFFu) & ~(uint64_t)0xFFF; p < hi; p += 0x1000u) {
        IcoXbHeld fr, out;

        if (ico_xb_held_fibers(now->fibers, now->n_fibers, p, &fr, &out) > 0 ||
            out.place != ICO_HELD_NONE) {
            return 1;
        }
    }
    return 0;
}

int ico_xb_unit_verdict(const IcoXbNow *now, IcoSymTab *t, const IcoXbUnitIn *u,
                        const IcoSymUnit **w_out)
{
    const IcoSymUnit *w = ico_symtab_unit_named(t, u->name_hash, u->name, u->ordinal);
    int ns;

    if (w_out != NULL) {
        *w_out = w;
    }
    if (w == NULL) {
        return ICO_XB_UNIT_MISSING;
    }
    if (unit_same(now, t, u, w)) {
        ns = u->start || u->inside ? number_holds(now, t, u) : 1;
        if (ns != 0) {
            return ns > 0 ? ICO_XB_UNIT_SAME : ICO_XB_UNIT_ASK;
        }
        return ICO_XB_UNIT_CHANGED;
    }
    /* the name says which function it is: held once in both builds, or
       told apart from its namesakes (ICO_XB_NAMESAKE_RULE) */
    if (u->unique && w->unique) {
        return ICO_XB_UNIT_UNIQUE;
    }
    if (!u->start) {
        return ICO_XB_UNIT_CHANGED;
    }
    ns = namesake_told(now, t, u->name_hash, u->name, u->ordinal, u->old_start, w);
    return ns > 0 ? ICO_XB_UNIT_TOLD : ns < 0 ? ICO_XB_UNIT_ASK : ICO_XB_UNIT_CHANGED;
}

const IcoSymData *ico_xb_local_find(IcoSymTab *t, const IcoStateImage *im, const char *key,
                                    uint32_t ordinal, uint64_t size, uint64_t hash, unsigned *count)
{
    const uint64_t nh = ico_symtab_name_hash(key);
    const IcoSymData *o = t != NULL ? ico_symtab_data_named(t, nh, key, ordinal) : NULL;

    *count = 0;
    if (o == NULL || !o->exact || o->size != size ||
        xxh3_64((const void *)(uintptr_t)o->start, (size_t)o->size) != hash) {
        o = private_by_bytes(t, im, nh, key, size, hash, 0, count);
    }
    return o;
}

/* IcoXbVerdict.code_patch for this build's function w compared under
   `rules` */
static int code_patch_of(const IcoSymTab *t, const IcoSymUnit *w, int rules)
{
    uint32_t *ws;
    IcoA64Text tx;
    size_t sites;

    if (t->env.arch != ICO_CODE_A64) {
        return 0;
    }
    if (rules >= 3) {
        return 2;
    }
    ws = (uint32_t *)malloc((w->size / 4 ? (size_t)(w->size / 4) : 1) * sizeof *ws);
    if (ws == NULL) {
        return 0;
    }
    tx.bytes = (const void *)(uintptr_t)t->env.text_lo;
    tx.lo = t->env.text_lo;
    tx.hi = t->env.text_hi;
    sites = ico_code_a64_unpatch((const void *)(uintptr_t)w->start, (size_t)(w->size / 4), w->start,
                                 &tx, ws);
    free(ws);
    return sites > 0 ? 1 : 0;
}

/* A function that differs here and that the record flags (f): whether the
   state's bytes hold a word that the flag stands for (state_held.h).  1:
   the only source of its POSITION is the save's after-call rule reading a
   function pointer (no word of the state inside
   it, its end word on the fibers only in a control page outside the saved
   registers, no cold part: `cold`), so no paused thread sits in it (a
   START flag beside it is judged by the caller as ever); 2: words lie inside
   it in plain data alone, which the load keeps as they are: the caller must
   give them a translation to themselves, or the restore counts each as a
   word without one and refuses what this verdict let through; 0: a word holds it
   (txt says where); -1: the bytes were not given. */
static int held_check(const IcoXbNow *now, uint64_t start, uint64_t size, unsigned f, int cold,
                      char *txt, size_t tn)
{
    IcoXbHeld h, fr, out;
    char at[100];

    txt[0] = '\0';
    if (now->regions == NULL || now->fibers == NULL) {
        return -1;
    }
    if ((f & XU_POSITION) == 0) {
        /* a function pointer to its start, of a name it shares here */
        if (ico_xb_held_in(now->regions, now->n_regions, now->fibers, now->n_fibers, start,
                           start + 1, &h)) {
            ico_xb_held_text(&h, at, sizeof at);
            snprintf(txt, tn, "the state holds its start (a function pointer) in %s", at);
        } else {
            snprintf(txt, tn, "the state holds its start nowhere in its saved bytes");
        }
        return 0;
    }
    if (size > 1 && ico_xb_held_in(now->regions, now->n_regions, now->fibers, now->n_fibers,
                                   start + 1, start + size, &h)) {
        IcoXbHeld fh, fo;
        size_t k;
        int copy = 1;

        /* the words inside it lie only in plain data (IcoXbRegion.data):
           there a code word is a value some code stored (a stack word copied
           with a struct's padding), never a return address a thread will
           take, so the load leaves it as it is, byte for byte; a thread's
           frame lies only on a fiber (its stack, its registers, its control
           page) and in the regions that hold those */
        for (k = 0; k < now->n_regions && copy; k++) {
            IcoXbHeld rh;

            copy = now->regions[k].data ||
                   !ico_xb_held_in(&now->regions[k], 1, NULL, 0, start + 1, start + size, &rh);
        }
        if (copy &&
            !ico_xb_held_in(NULL, 0, now->fibers, now->n_fibers, start + 1, start + size, &fh) &&
            ico_xb_held_fibers(now->fibers, now->n_fibers, start + size, &fh, &fo) == 0 && !cold) {
            ico_xb_held_text(&h, at, sizeof at);
            snprintf(txt, tn,
                     "a word inside it (+0x%llx) lies only in %s, plain data (a value some code "
                     "stored, no thread's frame): kept as it is",
                     (unsigned long long)(h.word - start), at);
            return 2;
        }
        ico_xb_held_text(&h, at, sizeof at);
        snprintf(txt, tn,
                 "the state holds a word inside it (+0x%llx) in %s; whether a call ends there in "
                 "the saving build is not known here",
                 (unsigned long long)(h.word - start), at);
        return 0;
    }
    if (ico_xb_held_fibers(now->fibers, now->n_fibers, start + size, &fr, &out) > 0) {
        ico_xb_held_text(&fr, at, sizeof at);
        snprintf(txt, tn,
                 "the state holds its end (just past the call that ends it in the saving build: "
                 "a return address after a call) in %s",
                 at);
        return 0;
    }
    if (out.place == ICO_HELD_NONE) {
        snprintf(txt, tn,
                 "no word of the state lies inside it or at its end (what the record's flag "
                 "stands for is not found)");
        return 0;
    }
    ico_xb_held_text(&out, at, sizeof at);
    if (cold) {
        snprintf(txt, tn, "the state holds its end in %s, and the record names a cold part of it",
                 at);
        return 0;
    }
    snprintf(txt, tn,
             "its end (just past its last call in the saving build) is held only in %s: a "
             "function pointer to the next function, not a return address",
             at);
    return 1;
}

int ico_xb_check(const void *secv, size_t n, const IcoXbNow *now, IcoXbVerdict *v)
{
    PageCand *cand = NULL; /* a page word's producers (the page pass) */
    size_t cap_cand = 0;
    PlCtx pc;                        /* page words by where they are held */
    PlList *fpl = NULL, *fmk = NULL; /* per fiber slot: their places, their words */
    PlList one = {NULL, 0, 0};
    const unsigned char *sec = (const unsigned char *)secv;
    uint32_t flags, nu, nd, np, nb, ns, ver, npool = 0, nl = 0, npg = 0, npr = 0;
    size_t dbytes, pbytes, hbytes, n_umap = 0;
    const unsigned char *u, *d, *pt, *bl, *ls, *pg, *prd, *pool;
    UMap *umap = NULL;
    uint64_t *smap = NULL; /* the functions the record's words inside are leftovers of */
    size_t n_smap = 0;
    Spans *fsp = NULL; /* per fiber slot (fiber id - 1): its page words' points */
    size_t n_fsp = 0, f_i;
    const char *str;
    IcoSymTab *t = now->tab;
    IcoStateImage im = now->image;
    uint32_t freq[256];
    int have_freq = 0;
    Spans spans = {NULL, 0, 0, 0}, points = {NULL, 0, 0, 0};
    char name[160];
    uint32_t i;
    int j;

    memset(v, 0, sizeof *v);
    memset(&pc, 0, sizeof pc);
#define FAIL(...)                                                                                  \
    do {                                                                                           \
        verdict(__VA_ARGS__);                                                                      \
        goto fail;                                                                                 \
    } while (0)
    /* an obstacle in a loop over the record's items: named (block), and the
       check goes on, so one refusal names every obstacle after it */
#define BLOCK(...)                                                                                 \
    {                                                                                              \
        block(__VA_ARGS__);                                                                        \
        continue;                                                                                  \
    }
    ver = sec != NULL && n >= H_BYTES ? get32(sec + H_VERSION) : 0;
    if (sec == NULL || n < H_BYTES || get32(sec + H_MAGIC) != ICO_XB_MAGIC || ver < 1 ||
        ver > ICO_XB_VERSION) {
        FAIL(v, ICO_XB_BAD, "the symbols record is missing or of another kind");
    }
    v->version = ver;
    dbytes = ver >= 2 ? DATA_BYTES : DATA_BYTES_V1;
    pbytes = ver >= 3 ? POINT_BYTES : POINT_BYTES_V2;
    hbytes = ver >= 3 ? H_BYTES3 : H_BYTES;
    if (ver >= 3 && n < H_BYTES3) {
        FAIL(v, ICO_XB_BAD, "the symbols record does not hold what it says");
    }
    flags = get32(sec + H_FLAGS);
    nu = get32(sec + H_UNITS);
    nd = get32(sec + H_DATA);
    np = get32(sec + H_POINTS);
    nb = get32(sec + H_BLOCKS);
    ns = get32(sec + H_STR);
    if (ver >= 3) {
        npool = get32(sec + H_POOL);
        nl = get32(sec + H_LIST);
        npg = get32(sec + H_PAGES);
        npr = get32(sec + H_PRODS);
    }
    if (nu > ICO_XB_MAX_UNITS || nd > ICO_XB_MAX_DATA || np > ICO_XB_MAX_POINTS ||
        nb > ICO_XB_MAX_BLOCKS || nl > ICO_XB_LIST || npg > ICO_XB_MAX_PAGES ||
        npr > ICO_XB_MAX_PRODS || npool > ICO_XB_POOL_BYTES || ns == 0 ||
        (uint64_t)hbytes + (uint64_t)nu * UNIT_BYTES + (uint64_t)nd * dbytes +
                (uint64_t)np * pbytes + (uint64_t)nb * BLOCK_BYTES + (uint64_t)nl * LIST_BYTES +
                (uint64_t)npg * PAGE_BYTES + (uint64_t)npr * PROD_BYTES + ns + npool !=
            n) {
        FAIL(v, ICO_XB_BAD, "the symbols record does not hold what it says");
    }
    u = sec + hbytes;
    d = u + (size_t)nu * UNIT_BYTES;
    pt = d + (size_t)nd * dbytes;
    bl = pt + (size_t)np * pbytes;
    ls = bl + (size_t)nb * BLOCK_BYTES;
    pg = ls + (size_t)nl * LIST_BYTES;
    prd = pg + (size_t)npg * PAGE_BYTES;
    str = (const char *)(prd + (size_t)npr * PROD_BYTES);
    pool = (const unsigned char *)str + ns;
    if (str[ns - 1] != '\0') {
        FAIL(v, ICO_XB_BAD, "the symbols record's names are cut");
    }
#define NAME_AT(off) ((off) < ns ? str + (off) : "")
    /* the words the save found nothing to name, as it listed them */
    for (i = 0; i < nl; i++) {
        const unsigned char *r = ls + (size_t)i * LIST_BYTES;
        IcoXbUnnamed *e = &v->list[v->listed++];

        e->word = get64(r);
        e->at = get64(r + 8);
        e->sym_off = get64(r + 16);
        snprintf(e->where, sizeof e->where, "%s", NAME_AT(get32(r + 24)));
        snprintf(e->section, sizeof e->section, "%s", NAME_AT(get32(r + 28)));
        snprintf(e->sym, sizeof e->sym, "%s", NAME_AT(get32(r + 32)));
        e->reason = get32(r + 36);
    }
    ico_xb_image(t, &im);

    /* another game data layout first: the plainest reason, and the one an
       earlier version's state of another layout meets whatever else it
       lacks (the checks below repeat it) */
    if (t != NULL && (flags & ICO_XB_TABLE) != 0 && get64(sec + H_LAYOUT) != 0 &&
        get64(sec + H_LAYOUT) != t->layout_hash) {
        FAIL(v, ICO_XB_DATA, "the game's data layout changed");
    }

    /* the blocks, by name, both ways */
    v->block_off =
        (uint64_t *)calloc(now->n_blocks > 0 ? (size_t)now->n_blocks : 1, sizeof(uint64_t));
    if (v->block_off == NULL) {
        FAIL(v, ICO_XB_BAD, "no memory for the block map");
    }
    for (j = 0; j < now->n_blocks; j++) {
        int found = 0;

        for (i = 0; i < nb; i++) {
            const unsigned char *b = bl + (size_t)i * BLOCK_BYTES;

            if (strcmp(NAME_AT(get32(b + 28)), now->block_name[j]) != 0) {
                continue;
            }
            found = 1;
            if (get64(b + 8) != now->block_size[j] ||
                (get32(b + 24) & ICO_STATE_AUDIO) != (now->block_flags[j] & ICO_STATE_AUDIO)) {
                FAIL(v, ICO_XB_BLOCKS, "the block %s changed size", now->block_name[j]);
            }
            v->block_off[j] = get64(b + 16);
            span_add(&spans, get64(b), get64(b) + get64(b + 8), now->block_addr[j]);
            break;
        }
        if (!found &&
            (now->block_flags[j] & (ICO_STATE_FRESH | ICO_STATE_SCAN)) == ICO_STATE_FRESH) {
            /* a block the version that saved it did not have, which starts
               from its initial value: this run's bytes are kept */
            v->block_off[j] = ICO_XB_BLOCK_ABSENT;
            v->fresh++;
            continue;
        }
        if (!found) {
            FAIL(v, ICO_XB_BLOCKS, "the block %s exists only here", now->block_name[j]);
        }
    }
    for (i = 0; i < nb; i++) {
        const char *nm = NAME_AT(get32(bl + (size_t)i * BLOCK_BYTES + 28));
        int found = 0;

        for (j = 0; j < now->n_blocks && !found; j++) {
            found = strcmp(nm, now->block_name[j]) == 0;
        }
        if (!found) {
            FAIL(v, ICO_XB_BLOCKS, "the block %s is missing here", nm);
        }
    }
    /* what the state needs to be translated at all */
    if ((flags & ICO_XB_TABLE) == 0) {
        FAIL(v, ICO_XB_PINNED, "the version that made it had no symbol file");
    }
    if ((flags & ICO_XB_LOW_IMAGE) != 0) {
        FAIL(v, ICO_XB_PINNED,
             "its program lay below 4 GB, where a program address cannot be told from "
             "a number");
    }
    if ((flags & ICO_XB_OVERFLOW) != 0) {
        FAIL(v, ICO_XB_PINNED,
             "it points into the program in more places than the "
             "record holds");
    }
    /* words nothing names (ICO_XB_UNNAMED): numbers where the saving
       image's upper half is 0 or 1 (no span or point holds them, so the
       load leaves them as they are); above it, where no float next to a
       small integer reaches the image, an address the table does not name */
    v->left = get32(sec + H_LEFT);
    v->first_left = get64(sec + H_UNNAMED);
    if ((flags & ICO_XB_UNNAMED) != 0 &&
        ((now->old_image_lo != 0 ? now->old_image_lo : v->first_left) >> 32) > 1u &&
        unnamed_all_plain(v, now->old_image_lo)) {
        /* a record from before the plain points (up to v0.12.5) whose
           list names every such word in the saving build's unwinder
           tables (ico_xb_plain_section): numbers, each kept as it is */
        for (i = 0; i < v->listed; i++) {
            span_add(&points, v->list[i].word, v->list[i].word, v->list[i].word);
            if (v->plain++ == 0) {
                v->first_plain = v->list[i].word;
                snprintf(v->plain_section, sizeof v->plain_section, "%s", v->list[i].section);
            }
        }
    } else if ((flags & ICO_XB_UNNAMED) != 0 &&
               ((now->old_image_lo != 0 ? now->old_image_lo : v->first_left) >> 32) > 1u) {
        snprintf(name, sizeof name, "0x%llx", (unsigned long long)v->first_left);
        v->by_unnamed = 1;
        FAIL(v, ICO_XB_PINNED,
             "it holds a program address no symbol names (%s, %u such words): the version that "
             "saved it left them unnamed",
             name, v->left);
    }
    /* an arm64 record without the page words (a format 2 one, an rc of this
       format): its fibers' ADRP pages cannot be told from addresses */
    if ((int)get32(sec + H_ARCH) == ICO_CODE_A64 && (flags & ICO_XB_PAGES) == 0) {
        FAIL(v, ICO_XB_PINNED,
             "it was made before the pages its threads keep in registers were recorded");
    }
    if (t == NULL) {
        FAIL(v, ICO_XB_PINNED, "this build has no symbol file");
    }
    if (get32(sec + H_RULES) < 1 || get32(sec + H_RULES) > ICO_CODE_HASH_RULES ||
        (int)get32(sec + H_ARCH) != t->env.arch) {
        FAIL(v, ICO_XB_PINNED, "its code was compared under other rules");
    }
    if (get64(sec + H_LAYOUT) != t->layout_hash) {
        FAIL(v, ICO_XB_DATA, "the game's data layout changed");
    }
    /* the game's two ranges move whole */
    for (j = 0; j < 2; j++) {
        if (now->old_game_lo[j] < now->old_game_hi[j]) {
            span_add(&spans, now->old_game_lo[j], now->old_game_hi[j], now->game_lo[j]);
        }
    }
    /* a record of earlier rules with its build's legacy table: the table is
       that build's when every function of the record has its row there
       with the record's own hash; its current-rules hashes then stand for
       the saving build's code */
    if (now->xlate != NULL && ver >= 3 && (int)get32(sec + H_RULES) != ICO_CODE_HASH_RULES) {
        const char *bad = NULL;

        if ((int)get32(sec + H_RULES) != now->xlate_rules || now->old_image_lo == 0) {
            snprintf(v->xlate_why, sizeof v->xlate_why,
                     "its hashes to check the record by are of rules %d, the record's of rules %u",
                     now->xlate_rules, (unsigned)get32(sec + H_RULES));
        } else {
            for (i = 0; i < nu && bad == NULL; i++) {
                const unsigned char *r = u + (size_t)i * UNIT_BYTES;
                const uint64_t *row =
                    get64(r) >= now->old_image_lo
                        ? legacy_hash_at(now->xlate, now->n_xlate, get64(r) - now->old_image_lo)
                        : NULL;

                if (row == NULL || row[1] != get64(r + 24)) {
                    bad = NAME_AT(get32(r + 32));
                }
            }
            if (bad != NULL) {
                snprintf(v->xlate_why, sizeof v->xlate_why,
                         "it is another build's (the function %.60s of the record differs from "
                         "it)",
                         bad);
            }
        }
        v->xlated = v->xlate_why[0] == '\0' ? 1 : -1;
    }
    /* the units */
    umap = (UMap *)malloc((nu ? nu : 1) * sizeof *umap);
    smap = (uint64_t *)malloc((nu ? nu : 1) * sizeof *smap);
    if (umap == NULL || smap == NULL) {
        FAIL(v, ICO_XB_BAD, "no memory for the units' map");
    }
    for (i = 0; i < nu; i++) {
        const unsigned char *r = u + (size_t)i * UNIT_BYTES;
        const uint64_t start = get64(r), size = get64(r + 8);
        unsigned f = get32(r + 40);
        const char *nm = NAME_AT(get32(r + 32));
        const IcoSymUnit *w = NULL;
        int strict = (f & (XU_START | XU_POSITION)) != 0;
        int same = 0, named, vd, kept = 0, ask = 0;
        IcoXbUnitIn in;

        /* the unit's verdict (ico_xb_unit_verdict: the package's check runs
           the same code on the saving release's functions) */
        in.name_hash = get64(r + 16);
        in.name = nm;
        in.ordinal = get32(r + 36);
        in.old_start = start;
        in.hash = get64(r + 24);
        in.rules = (int)get32(sec + H_RULES);
        in.start = (f & XU_START) != 0;
        in.inside = (f & XU_POSITION) != 0;
        in.unique = (f & XU_UNIQUE) != 0;
        in.count = f >> XU_COUNT_SHIFT;
        f &= (1u << XU_COUNT_SHIFT) - 1u;
        in.seen = 0;
        if (now->no_table && !in.unique && in.count == 0) {
            uint32_t q;

            for (q = 0; q < nu; q++) {
                const unsigned char *o = u + (size_t)q * UNIT_BYTES;

                if (get64(o + 16) == in.name_hash && get32(o + 36) >= in.seen) {
                    in.seen = get32(o + 36) + 1u;
                }
            }
        }
        in.xlated = v->xlated;
        vd = ico_xb_unit_verdict(now, t, &in, &w);
        if (w == NULL && !strict) {
            v->soft_left++;
            continue;
        }
        if (w == NULL && (f & XU_START) != 0) {
            BLOCK(v, ICO_XB_CODE, "the function %s is missing here", nm);
        }
        same = vd == ICO_XB_UNIT_SAME;
        named = vd == ICO_XB_UNIT_UNIQUE || vd == ICO_XB_UNIT_TOLD;
        if (vd == ICO_XB_UNIT_TOLD) {
            if (v->namesakes++ == 0) {
                snprintf(v->namesake_txt, sizeof v->namesake_txt, "%.60s (number %u)", nm,
                         (unsigned)get32(r + 36) + 1u);
            }
        } else if (vd == ICO_XB_UNIT_ASK) {
            v->want_namesakes = 1;
        }
        if (vd == ICO_XB_UNIT_ASK && unit_same(now, t, &in, w)) {
            /* its code at its number, which may be another function's here:
               the saving version's functions settle it before any byte of
               the state is read */
            BLOCK(v, ICO_XB_CODE,
                  "the function %s: whether number %u of its name is the same function here is not "
                  "known",
                  nm, (unsigned)get32(r + 36) + 1u);
        }
        if (!same && (f & XU_POSITION) != 0) {
            /* a function no paused thread can sit in: the words inside it
               are leftovers wherever they lie (ICO_XB_STALE_RULE) */
            int stale = ico_xb_unit_stale(now, &in);

            if (stale < 0) {
                ask = 1; /* unless its bytes settle it below */
            } else if (stale && (start + 1 + 0xFFFu) >> 12 << 12 < start + size) {
                /* a page starts inside it */
                if (now->fibers == NULL) {
                    v->want_fibers = 1;
                    v->want_regions = 1;
                    stale = 0;
                } else {
                    stale = !page_inside(now, start + 1, start + size);
                }
            }
            if (stale > 0) {
                if (v->stale++ == 0) {
                    snprintf(v->stale_txt, sizeof v->stale_txt, "%.60s (number %u)", nm,
                             (unsigned)get32(r + 36) + 1u);
                }
                smap[n_smap++] = start;
                kept = 1;
                f &= ~XU_POSITION;
                strict = (f & XU_START) != 0;
            }
        }
        if (!same && ((f & XU_POSITION) != 0 || ((f & XU_START) != 0 && !named))) {
            char held[256];
            int cold = strstr(nm, ".cold") != NULL;
            uint32_t q;
            const size_t nml = strlen(nm);
            int hk;

            /* a cold part of it named in the record: a frame there
               flagged it (cold_siblings) */
            for (q = 0; q < nu && !cold; q++) {
                const char *o = NAME_AT(get32(u + (size_t)q * UNIT_BYTES + 32));

                cold = strncmp(o, nm, nml) == 0 && strncmp(o + nml, ".cold", 5) == 0;
            }
            hk = held_check(now, start, size, f, cold, held, sizeof held);
            if (hk > 0) {
                /* no paused thread in it, nothing points into it but a
                   stored value (kept): as a function no word needs */
                kept |= hk == 2;
                if (v->not_held++ == 0) {
                    snprintf(v->not_held_txt, sizeof v->not_held_txt, "%.60s: %.190s", nm, held);
                }
                f &= ~XU_POSITION;
                strict = 0;
            } else if (hk < 0) {
                v->want_fibers = 1;
                v->want_regions = 1;
            } else if (v->held[0] == '\0') {
                snprintf(v->held, sizeof v->held, "%.60s: %.190s", nm, held);
            }
        }
        v->want_namesakes |= ask && (f & XU_POSITION) != 0;
        if (w == NULL && (f & XU_POSITION) != 0) {
            BLOCK(v, ICO_XB_CODE, "the function %s is missing here", nm);
        }
        if (!same && ((f & XU_POSITION) != 0 || ((f & XU_START) != 0 && !named))) {
            v->code_patch = code_patch_of(
                t, w, v->xlated == 1 ? ICO_CODE_HASH_RULES : (int)get32(sec + H_RULES));
            BLOCK(v, ICO_XB_CODE, "the function %s changed%s", nm,
                  v->code_patch == 1   ? " (here it holds a linker patch site, which the saving "
                                         "build's code hash rules count: maybe not its code)"
                  : v->code_patch == 2 ? " (its instructions differ)"
                                       : "");
        }
        if (same && strict) {
            umap[n_umap].old = start;
            umap[n_umap].now = w->start;
            umap[n_umap].size = w->size;
            umap[n_umap].name = nm;
            n_umap++;
        }
        if (same && size > 0) {
            span_add(&spans, start, start + size - 1, w->start);
        } else if ((f & XU_START) != 0) {
            span_add(&points, start, start, w->start);
        } else if (!kept) {
            v->soft_left++;
        }
        if (kept) {
            /* the words inside it stay as they are, said to the restore as
               it reads every other word: by a translation */
            span_add(&spans, start + 1, start + size - 1, start + 1);
        }
        v->units++;
    }
    /* the named data */
    for (i = 0; i < nd; i++) {
        const unsigned char *r = d + (size_t)i * dbytes;
        const char *nm = NAME_AT(get32(r + 24));
        const IcoSymData *w = ico_symtab_data_named(t, get64(r + 16), nm, get32(r + 28));
        const unsigned df = get32(r + 32);

        if (w == NULL) {
            /* the release's name given otherwise here (a "was" line: its
               namesakes now told apart by their file, or the reverse) */
            const char *nw = now->old_image_lo != 0 && get64(r) >= now->old_image_lo
                                 ? ico_symtab_was(t, nm, get64(r) - now->old_image_lo, get64(r + 8))
                                 : NULL;

            if (nw != NULL) {
                w = ico_symtab_data_named(t, ico_symtab_name_hash(nw), nw, 0);
                v->data_was += w != NULL;
            }
        }
        if (ver >= 3 && (df & XD_MASKED) != 0 && private_name(nm) &&
            (w == NULL || !w->exact || w->size != get64(r + 8) ||
             masked_hash(w->start, w->size, &im) != get64(r + 40))) {
            /* a compiler-private object numbered otherwise here: the one
               of its name with its size and contents (ICO_XB_LOCAL_RULE) */
            unsigned c;
            const IcoSymData *o =
                private_by_bytes(t, &im, get64(r + 16), nm, get64(r + 8), get64(r + 40), 1, &c);

            if (o == NULL && c > 1) {
                BLOCK(v, ICO_XB_DATA,
                      "the read-only data %s (number %u of its name) is in more than one place "
                      "here",
                      nm, (unsigned)get32(r + 28) + 1u);
            }
            w = o != NULL ? o : w;
        }
        if (w == NULL) {
            BLOCK(v, ICO_XB_DATA, "the variable %s is missing here", nm);
        }
        if (ver >= 3 && (df & XD_MASKED) != 0) {
            /* one of a repeated name in data read-only after loading: the
               same place among its namesakes, the same size and the same
               contents, its pointers masked */
            if (!w->exact || w->size != get64(r + 8) ||
                masked_hash(w->start, w->size, &im) != get64(r + 40)) {
                BLOCK(v, ICO_XB_DATA, "the read-only data %s (number %u of its name) changed", nm,
                      (unsigned)get32(r + 28) + 1u);
            }
            span_add(&spans, get64(r), get64(r) + get64(r + 8), w->start);
            v->data++;
            v->data_masked++;
            continue;
        }
        if (!w->unique) {
            BLOCK(v, ICO_XB_DATA, "the variable %s is not the only one of its name here", nm);
        }
        if ((df & XD_EXACT) != 0 && w->exact && w->size != get64(r + 8)) {
            if (!ico_xb_grown_kept(nm, get64(r + 8), w->size)) {
                BLOCK(v, ICO_XB_DATA, "the variable %s changed size", nm);
            }
            /* grown at its end, its old bytes where they were
               (state_grown.h): the old extent maps as it is */
            if (v->grown++ == 0) {
                snprintf(v->grown_txt, sizeof v->grown_txt, "%.60s (%llu -> %llu bytes)", nm,
                         (unsigned long long)get64(r + 8), (unsigned long long)w->size);
            }
        }
        /* a size the file did not give: a word past the symbol may point at
           a static of its object, at the same offset only while the object's
           section is laid out alike */
        if (ver >= 2 && (df & XD_SECTION) != 0 &&
            (w->sec_size != get64(r + 40) || w->sec_off != get32(r + 36))) {
            BLOCK(v, ICO_XB_DATA, "the data around the variable %s changed", nm);
        }
        span_add(&spans, get64(r), get64(r) + get64(r + 8), w->start);
        v->data++;
    }
    /* the points */
    for (i = 0; i < np; i++) {
        const unsigned char *r = pt + (size_t)i * pbytes;
        const uint64_t old = get64(r);
        const unsigned kind = get32(r + 8);

        if (kind == XP_SNAP) {
            const uint64_t off = get64(r + 16);
            uint64_t w;

            if (now->snap == NULL || off / 8 >= now->snap_words) {
                block(v, ICO_XB_DATA, "the game's start-up data changed");
                continue;
            }
            w = now->snap[off / 8];
            if (w == 0 || w < now->image.lo || w > now->image.hi) {
                block(v, ICO_XB_DATA, "the game's start-up data changed");
                continue;
            }
            span_add(&points, old, old, w);
        } else if (kind == XP_WINDOW && ver >= 3) {
            const uint32_t len = get32(r + 12), at = get32(r + 16), wf = get32(r + 20);
            const uint32_t pool_at = get32(r + 32), stored = get32(r + 36);
            const int text = (wf & XW_TEXT) != 0, hashed = (wf & XW_HASHED) != 0;
            uint64_t w = 0;
            unsigned found;
            char what[120];

            /* a save stores a hashed window's first min(len, ICO_XB_CONTENT)
               bytes (put_window): a shorter prefix would make the search
               hash len bytes at every place of a common byte */
            if (len == 0 || at > len || stored == 0 || (uint64_t)pool_at + stored > npool ||
                (hashed ? stored != (len < ICO_XB_CONTENT ? len : ICO_XB_CONTENT)
                        : stored != len)) {
                FAIL(v, ICO_XB_BAD, "the symbols record's window is damaged");
            }
            if (++v->searches > ICO_XB_MAX_SEARCHES) {
                FAIL(v, ICO_XB_PINNED, "it points at more texts than a load looks for");
            }
            if (!have_freq) {
                ro_freq(&im, 0, freq);
                have_freq = 1;
            }
            /* inside one of the saving build's compiler-private objects:
               by that object alone (ICO_XB_LOCAL_RULE) */
            if (now->n_old_local != 0 && now->old_image_lo != 0 && old >= now->old_image_lo) {
                const IcoLegacyLocal *lo = old_local_at(now, old - now->old_image_lo);

                if (lo != NULL) {
                    unsigned c = 0;
                    /* the package's check runs the same code on the saving
                       release's objects (ico_xb_local_find) */
                    const IcoSymData *o =
                        ico_xb_local_find(t, &im, lo->key, lo->ordinal, lo->size, lo->hash, &c);
                    if (o == NULL) {
                        const char *where = NAME_AT(get32(r + 44));
                        char held[96];

                        held[0] = '\0';
                        if (where[0] != '\0') {
                            snprintf(held, sizeof held, ", a word of %.40s at 0x%llx", where,
                                     (unsigned long long)get64(r + 56));
                        }
                        BLOCK(v, ICO_XB_DATA,
                              "the read-only data %.60s (number %u of its name) is %s here%s",
                              lo->key, (unsigned)lo->ordinal + 1u,
                              c > 1 ? "in more than one place" : "changed or missing", held);
                    }
                    span_add(&points, old, old, o->start + (old - now->old_image_lo - lo->off));
                    v->locals++;
                    v->windows++;
                    v->points++;
                    continue;
                }
            }
            found = 3;
            if ((wf & XW_PIECE) != 0 && !text) {
                found = find_piece(t, pool + pool_at, stored, len, hashed, get64(r + 24), &w);
                v->pieces += found == 1;
            }
            if (found == 3) {
                /* no pool of that piece here (or not a piece): by its bytes */
                found = find_in(&im, 0, freq, pool + pool_at, stored, len, hashed, get64(r + 24),
                                (wf & XW_LSTART) != 0, 2, &w);
            }
            /* whole literals (the window starts where a literal starts and
               ends in its zero byte) found at several literal starts: the
               copies hold the same bytes, which C code reads alike; a word
               naming one is told from its twin only by comparing it with
               another pointer, and every word of one value takes the same
               twin (the translation maps by value), so the first in address
               order is taken and the twins counted */
            if (found == 2 && text && !hashed && (wf & XW_LSTART) != 0 && stored == len &&
                pool[pool_at + stored - 1] == 0) {
                found = 1;
                v->twins++;
            }
            /* a literal of the saving build's merged strings: by its own
               bytes alone (ICO_XB_LITERAL_RULE) */
            if (found != 1 && text &&
                literal_place(&im, freq, now, old, pool + pool_at, stored, at, wf, &w)) {
                v->literals++;
                span_add(&points, old, old, w);
                v->windows++;
                v->points++;
                continue;
            }
            if (found != 1) {
                if (text) {
                    char shown[48];

                    show_text(shown, sizeof shown, pool + pool_at, stored, at);
                    snprintf(what, sizeof what, "the text \"%s\"", shown);
                } else if ((wf & XW_PIECE) != 0) {
                    const char *sym = NAME_AT(get32(r + 40));

                    snprintf(what, sizeof what, "the merged constant at %s+0x%llx (%u bytes)",
                             sym[0] != '\0' ? sym : "?", (unsigned long long)get64(r + 48),
                             (unsigned)len);
                } else {
                    const char *sym = NAME_AT(get32(r + 40));

                    snprintf(what, sizeof what, "the read-only data at %s+0x%llx (%u bytes)",
                             sym[0] != '\0' ? sym : "?", (unsigned long long)get64(r + 48),
                             (unsigned)len);
                }
                const char *where = NAME_AT(get32(r + 44));
                char held[96], tail[64];
                uint64_t fw = 0;
                unsigned fc = 0;

                /* Android (arm64) records alone: the owner's choice was made for
                   the Android states; the desktop programs' records were never
                   in it, so they keep the proven reading only */
                if (found == 0 && stored == len && (int)get32(sec + H_ARCH) == ICO_CODE_A64 &&
                    now->android && (wf & XW_PIECE) == 0 &&
                    forward_place(&im, freq, t, pool + pool_at, stored, at, text, hashed, pg, npg,
                                  old, NAME_AT(get32(r + 40)), get64(r + 48), &fw, &fc)) {
                    /* placed by its bytes from the word on alone (not proven) */
                    if (v->forward < ICO_XB_FORWARD_LOG) {
                        IcoXbForward *e = &v->fwd[v->forward];
                        const char *nsym;
                        uint64_t noff = 0;

                        e->old = old;
                        e->now = fw;
                        snprintf(e->old_sym, sizeof e->old_sym, "%s", NAME_AT(get32(r + 40)));
                        e->old_off = get64(r + 48);
                        nsym = t != NULL ? ico_symtab_nearest(t, fw, &noff) : NULL;
                        snprintf(e->now_sym, sizeof e->now_sym, "%s", nsym != NULL ? nsym : "");
                        e->now_off = nsym != NULL ? noff : 0;
                        snprintf(e->where, sizeof e->where, "%s", where);
                        e->where_at = get64(r + 56);
                        e->n_bytes = stored - at;
                        e->places = fc;
                        memcpy(e->bytes, pool + pool_at + at,
                               e->n_bytes < sizeof e->bytes ? e->n_bytes : sizeof e->bytes);
                    }
                    v->forward++;
                    span_add(&points, old, old, fw);
                    v->windows++;
                    v->points++;
                    continue;
                }
                held[0] = tail[0] = '\0';
                if (where[0] != '\0') {
                    snprintf(held, sizeof held, ", a word of %.40s at 0x%llx", where,
                             (unsigned long long)get64(r + 56));
                }
                if ((old & 0xFFFu) == 0 && page_word(pg, npg, old)) {
                    snprintf(tail, sizeof tail, "; a page word too, which its bytes never place");
                } else if (fc > 0) {
                    snprintf(tail, sizeof tail, "; its %u bytes from the word on lie here %s",
                             (unsigned)(stored - at), fc == 1 ? "once" : "more than once");
                }
                block(v, ICO_XB_DATA, "%s is %s here%s%s", what,
                      found == 0 ? "missing" : "in more than one place", held, tail);
                continue;
            }
            span_add(&points, old, old, w + at);
            v->windows++;
        } else if (kind == XP_PLAIN && ver >= 3) {
            /* a number in the saving build's unwinder tables: kept */
            span_add(&points, old, old, old);
            if (v->plain++ == 0) {
                v->first_plain = old;
                snprintf(v->plain_section, sizeof v->plain_section, "%s", NAME_AT(get32(r + 40)));
            }
            continue;
        } else if (kind == XP_TEXT && ver < 3) {
            const uint32_t len = get32(r + 12);
            uint64_t w;

            if (len == 0 || len > ICO_XB_CONTENT || r[24 + len - 1] != 0) {
                FAIL(v, ICO_XB_BAD, "the symbols record's text is damaged");
            }
            if (++v->searches > ICO_XB_MAX_SEARCHES) {
                FAIL(v, ICO_XB_PINNED, "it points at more texts than a load looks for");
            }
            w = find_text(&im, r + 24, len);
            if (w == 0) {
                snprintf(name, sizeof name, "%s", (const char *)(r + 24));
                block(v, ICO_XB_DATA, "the text \"%s\" is missing here", name);
                continue;
            }
            span_add(&points, old, old, w);
        } else {
            FAIL(v, ICO_XB_BAD, "the symbols record has a point of another kind");
        }
        v->points++;
    }
#undef NAME_AT
    if (spans.failed || points.failed) {
        FAIL(v, ICO_XB_BAD, "no memory for the translation");
    }
    spans_settle(&spans, 0);
    spans_settle(&points, 1);
    /* the page words (arm64, state_xbuild.h): each entry's reading; a word
       its producers name becomes a point of its own fiber */
    if (npg > 0) {
        IcoStateXlate xl;

        if (n_umap > 1) {
            qsort(umap, n_umap, sizeof *umap, umap_cmp);
        }
        for (i = 0; i < npg; i++) {
            const uint32_t fib = get32(pg + (size_t)i * PAGE_BYTES + 8);

            if (fib == 0 || fib > 65536u) {
                FAIL(v, ICO_XB_BAD, "the symbols record's page word names no fiber");
            }
            if ((size_t)fib > n_fsp) {
                n_fsp = fib;
            }
        }
        fsp = (Spans *)calloc(n_fsp, sizeof *fsp);
        if (fsp == NULL) {
            FAIL(v, ICO_XB_BAD, "no memory for the page words");
        }
        memset(&xl, 0, sizeof xl);
        xl.span = spans.p;
        xl.n_span = spans.n;
        xl.point = points.p;
        xl.n_point = points.n;
        for (i = 0; i < npg; i++) {
            const unsigned char *e = pg + (size_t)i * PAGE_BYTES;
            const uint64_t w = get64(e);
            const uint32_t fib = get32(e + 8), fl = get32(e + 12);
            uint64_t q = 0, to = 0, k;
            const char *nm0 = "";
            uint32_t off0 = 0;
            int have_q = 0, have_n, left_over = 0;

            size_t nc = 0, j;
            int split = 0, ord_apart;

            for (k = 0; k < npr; k++) {
                const unsigned char *pp = prd + (size_t)k * PROD_BYTES;
                const UMap *m;
                uint64_t np2;

                if (get32(pp + 20) != fib || get64(pp + 8) != w) {
                    continue;
                }
                m = umap_find(umap, n_umap, get64(pp));
                for (j = 0; m == NULL && j < n_smap && smap[j] != get64(pp); j++) {}
                if (m == NULL && j < n_smap) {
                    /* a function no paused thread sits in made no page one
                       holds (ICO_XB_STALE_RULE) */
                    left_over = 1;
                    continue;
                }
                if (m == NULL && v->blocked > 0) {
                    continue; /* its function was refused above */
                }
                if (m == NULL) {
                    FAIL(v, ICO_XB_BAD,
                         "the symbols record's page word names no function with a "
                         "thread inside");
                }
                if ((uint64_t)get32(pp + 16) + 4u > m->size) {
                    /* a damaged record: the offset is the file's, the code
                       read this process's */
                    FAIL(v, ICO_XB_BAD,
                         "the symbols record's page word's ADRP lies outside the function %s",
                         m->name);
                }
                np2 = adrp_page(m->now + get32(pp + 16), code32(m->now + get32(pp + 16)));
                if (np2 == 1) {
                    BLOCK(v, ICO_XB_CODE, "the function %s changed", m->name);
                }
                if (!have_q) {
                    q = np2;
                    have_q = 1;
                    nm0 = m->name;
                    off0 = get32(pp + 16);
                } else if (np2 != q) {
                    split |= 1;
                }
                if (nc == cap_cand) {
                    const size_t c = cap_cand ? cap_cand * 2 : 32;
                    PageCand *qq = (PageCand *)realloc(cand, c * sizeof *qq);

                    if (qq == NULL) {
                        FAIL(v, ICO_XB_BAD, "no memory for the page words");
                    }
                    cand = qq;
                    cap_cand = c;
                }
                cand[nc].m = m;
                cand[nc].off = get32(pp + 16);
                cand[nc].page = np2;
                nc++;
            }
            /* one page here, but the word is an ordinary address too (a
               symbol, a block or a start-up value starts at it, or it was
               seen off the fibers) and that address lies elsewhere: the
               fiber-wide reading cannot take both, so each place on the
               fiber is resolved by where it is held, as for two pages
               (below); a place traced to the ADRP holds its page, whatever
               else the value names */
            have_n = ico_state_xlate(&xl, w, &to);
            ord_apart = !split && have_q && (fl & PG_ORDINARY) != 0 && have_n && to != q;
            if (split || ord_apart) {
                /* the producers make two or more pages here: only those
                   whose page a paused thread can hold can have made the
                   word (code_hash.h ico_code_a64_page_carried), judged on
                   the saving build's own words: by the save itself
                   (ICO_XB_CARRIED: every producer of the record is one), or
                   by its version's legacy table (IcoXbNow.carry_lt); an
                   ADRP the table does not judge counts as one; with
                   neither, refused */
                size_t nl = 0, ndead = 0, nunk = 0;
                int agree = 1, at = 0;
                uint64_t lq = 0;
                char names[96];

                /* the producers, as many as fit, every one counted */
                names[0] = '\0';
                for (j = 0; j < nc && at + 24 < (int)sizeof names; j++) {
                    const int wr = snprintf(names + at, sizeof names - (size_t)at, "%s%s+0x%x",
                                            j ? ", " : "", cand[j].m->name, (unsigned)cand[j].off);

                    at = wr < 0                        ? at
                         : at + wr < (int)sizeof names ? at + wr
                                                       : (int)sizeof names - 1;
                }
                if (j < nc) {
                    snprintf(names + at, sizeof names - (size_t)at, ", ...");
                }
                char agree_why[320], pwhy[200];

                agree_why[0] = '\0';
                if (ord_apart) {
                    snprintf(agree_why, sizeof agree_why,
                             "0x%llx is both the page an ADRP in %s+0x%x makes and an address of "
                             "its own, and here the two lie apart (0x%llx, 0x%llx)",
                             (unsigned long long)w, nm0, (unsigned)off0, (unsigned long long)q,
                             (unsigned long long)to);
                } else if ((flags & ICO_XB_CARRIED) != 0 || now->carry_lt == NULL) {
                    snprintf(agree_why, sizeof agree_why,
                             "fiber slot %u holds the page 0x%llx, which %zu ADRPs (%s) make: here "
                             "they make two pages or more, and %s",
                             (unsigned)(fib - 1u), (unsigned long long)w, nc, names,
                             (flags & ICO_XB_CARRIED) != 0
                                 ? "the saving build found each of them can be held by a paused "
                                   "thread"
                                 : "no legacy table here says which of them a paused thread can "
                                   "hold");
                } else {
                    for (j = 0; j < nc; j++) {
                        const int c = carried_by_table(now->carry_lt, now->old_image_lo, cand[j].m,
                                                       cand[j].off);

                        cand[j].live = c != 0;
                        ndead += c == 0;
                        nunk += c < 0;
                        if (cand[j].live) {
                            if (nl == 0) {
                                lq = cand[j].page;
                                nm0 = cand[j].m->name;
                                off0 = cand[j].off;
                            } else if (cand[j].page != lq) {
                                agree = 0;
                            }
                            nl++;
                        }
                    }
                    if (nl == 0) {
                        snprintf(agree_why, sizeof agree_why,
                                 "fiber slot %u holds the page 0x%llx, which %zu ADRPs make: by "
                                 "its version's table none of them can be held by a paused thread",
                                 (unsigned)(fib - 1u), (unsigned long long)w, nc);
                    } else if (!agree) {
                        snprintf(agree_why, sizeof agree_why,
                                 "fiber slot %u holds the page 0x%llx, which %zu ADRPs make (%zu "
                                 "of them can be held by a paused thread, %zu not judged by its "
                                 "table): here those make two pages or more, and which one it "
                                 "came from cannot be told",
                                 (unsigned)(fib - 1u), (unsigned long long)w, nc, nl, nunk);
                    }
                }
                if (agree_why[0] != '\0') {
                    /* by where it is held (state_xbuild.h): every place of
                       the word on its fiber, from the fiber's saved bytes */
                    unsigned left = 0;
                    int e = 0;

                    pwhy[0] = '\0';
                    if (!now->android) {
                        snprintf(pwhy, sizeof pwhy,
                                 "not tried (the rule is Android's alone: IcoXbNow.android)");
                    } else if (now->fibers == NULL) {
                        v->want_fibers = 1;
                        snprintf(pwhy, sizeof pwhy, "not tried (the fibers were not read)");
                    } else {
                        if (pc.fns == NULL) {
                            pc.umap = umap;
                            pc.n_umap = n_umap;
                            pc.t = t;
                            pc.prd = prd;
                            pc.npr = npr;
                            pc.now = now;
                            pc.n_fib = n_fsp;
                            pc.fns = (PlFn *)calloc(n_umap ? n_umap : 1, sizeof *pc.fns);
                            pc.fib = (PlFiber **)calloc(n_fsp, sizeof *pc.fib);
                            fpl = (PlList *)calloc(n_fsp, sizeof *fpl);
                            fmk = (PlList *)calloc(n_fsp, sizeof *fmk);
                            if (pc.fns == NULL || pc.fib == NULL || fpl == NULL || fmk == NULL) {
                                FAIL(v, ICO_XB_BAD, "no memory for the page words");
                            }
                        }
                        have_n = ico_state_xlate(&xl, w, &to);
                        {
                            const unsigned logged = v->place_logged;

                            e = pl_word(&pc, fib, w, fl, have_n, to, (unsigned)nc, &one, &left, v,
                                        pwhy, sizeof pwhy);
                            if (e != 1) {
                                v->place_logged = logged; /* a refused word's places: none */
                            }
                        }
                        if (e < 0) {
                            FAIL(v, ICO_XB_BAD, "no memory for the page words");
                        }
                    }
                    if (e == 1) {
                        size_t z;

                        for (z = 0; z < one.n; z++) {
                            if (pl_push(&fpl[fib - 1], one.p[z].off, one.p[z].old, one.p[z].now) !=
                                0) {
                                FAIL(v, ICO_XB_BAD, "no memory for the page words");
                            }
                        }
                        if (pl_push(&fmk[fib - 1], w, 0, 0) != 0) {
                            FAIL(v, ICO_XB_BAD, "no memory for the page words");
                        }
                        v->page_placed++;
                        v->places += (unsigned)one.n;
                        v->places_left += left;
                        continue;
                    }
                    if (v->place_refused < ICO_XB_PAGE_LOG) {
                        IcoXbPlaceWhy *pw = &v->plwhy[v->place_refused];

                        pw->fiber = fib - 1u;
                        pw->old = w;
                        snprintf(pw->why, sizeof pw->why, "%s", pwhy);
                    }
                    v->place_refused++;
                    BLOCK(v, ICO_XB_DATA, "%s; nor by where it is held: %s", agree_why, pwhy);
                }
                q = lq;
                if (v->page_resolved < ICO_XB_PAGE_LOG) {
                    IcoXbPageRes *e = &v->pres[v->page_resolved];

                    e->fiber = fib - 1u;
                    e->old = w;
                    e->now = q;
                    snprintf(e->by, sizeof e->by, "%s+0x%x", nm0, (unsigned)off0);
                    e->n_prod = (unsigned)nc;
                    e->n_live = (unsigned)nl;
                    e->n_dead = (unsigned)ndead;
                    e->n_unknown = (unsigned)nunk;
                }
                v->page_resolved++;
            }
            have_n = ico_state_xlate(&xl, w, &to);
            if (have_q) {
                if ((fl & PG_ORDINARY) != 0 && have_n && to != q) {
                    snprintf(name, sizeof name, "%s+0x%x", nm0, (unsigned)off0);
                    BLOCK(v, ICO_XB_DATA,
                          "0x%llx is both the page an ADRP in %s makes and an address of its own, "
                          "and here the two lie apart (0x%llx, 0x%llx)",
                          (unsigned long long)w, name, (unsigned long long)q,
                          (unsigned long long)to);
                }
                span_add(&fsp[fib - 1], w, w, q);
                v->pages++;
            } else if (left_over) {
                /* no waiting function makes it: an address of its own, or a
                   leftover too, kept as it is */
                if (!have_n) {
                    span_add(&fsp[fib - 1], w, w, w);
                }
            } else if (v->blocked == 0) {
                FAIL(v, ICO_XB_BAD, "the symbols record's page word has no producer");
            }
        }
        v->fiber_point = (IcoStateSpan **)calloc(n_fsp, sizeof *v->fiber_point);
        v->fiber_n_point = (size_t *)calloc(n_fsp, sizeof *v->fiber_n_point);
        if (v->fiber_point == NULL || v->fiber_n_point == NULL) {
            FAIL(v, ICO_XB_BAD, "no memory for the page words");
        }
        v->n_fiber = n_fsp;
        for (f_i = 0; f_i < n_fsp; f_i++) {
            if (fsp[f_i].failed) {
                FAIL(v, ICO_XB_BAD, "no memory for the page words");
            }
            spans_settle(&fsp[f_i], 1);
            v->fiber_point[f_i] = fsp[f_i].p;
            v->fiber_n_point[f_i] = fsp[f_i].n;
            fsp[f_i].p = NULL;
        }
        /* the words resolved by where they are held: their places and the
           words themselves, per fiber slot */
        if (fpl != NULL) {
            v->fiber_place = (IcoStatePlace **)calloc(n_fsp, sizeof *v->fiber_place);
            v->fiber_n_place = (size_t *)calloc(n_fsp, sizeof *v->fiber_n_place);
            v->fiber_mark = (uint64_t **)calloc(n_fsp, sizeof *v->fiber_mark);
            v->fiber_n_mark = (size_t *)calloc(n_fsp, sizeof *v->fiber_n_mark);
            if (v->fiber_place == NULL || v->fiber_n_place == NULL || v->fiber_mark == NULL ||
                v->fiber_n_mark == NULL) {
                FAIL(v, ICO_XB_BAD, "no memory for the page words");
            }
            for (f_i = 0; f_i < n_fsp; f_i++) {
                size_t z;

                if (fpl[f_i].n == 0) {
                    continue;
                }
                qsort(fpl[f_i].p, fpl[f_i].n, sizeof *fpl[f_i].p, place_cmp);
                v->fiber_place[f_i] = fpl[f_i].p;
                v->fiber_n_place[f_i] = fpl[f_i].n;
                fpl[f_i].p = NULL;
                v->fiber_mark[f_i] = (uint64_t *)malloc(fmk[f_i].n * sizeof **v->fiber_mark);
                if (v->fiber_mark[f_i] == NULL) {
                    FAIL(v, ICO_XB_BAD, "no memory for the page words");
                }
                for (z = 0; z < fmk[f_i].n; z++) {
                    v->fiber_mark[f_i][z] = fmk[f_i].p[z].off;
                }
                v->fiber_n_mark[f_i] = fmk[f_i].n;
                if (fmk[f_i].n > 1) {
                    qsort(v->fiber_mark[f_i], fmk[f_i].n, sizeof **v->fiber_mark, u64_sort);
                }
            }
        }
    }
    if (v->blocked > 0) {
        goto fail; /* every obstacle named (block) */
    }
    v->span = spans.p;
    v->n_span = spans.n;
    v->point = points.p;
    v->n_point = points.n;
    v->kind = ICO_XB_OK;
    pl_lists_free(fpl, fmk, n_fsp, &one);
    pl_free(&pc);
    free(cand);
    free(umap);
    free(smap);
    free(fsp);
    return ICO_XB_OK;
fail:
#undef FAIL
    pl_lists_free(fpl, fmk, n_fsp, &one);
    pl_free(&pc);
    free(cand);
    free(umap);
    free(smap);
    for (f_i = 0; f_i < n_fsp; f_i++) {
        free(fsp[f_i].p);
    }
    free(fsp);
    fiber_points_free(v);
    free(spans.p);
    free(points.p);
    return v->kind;
}

void ico_xb_verdict_free(IcoXbVerdict *v)
{
    fiber_points_free(v);
    free(v->span);
    free(v->point);
    free(v->block_off);
    v->span = v->point = NULL;
    v->block_off = NULL;
    v->n_span = v->n_point = 0;
}

/* ICO_XB_LITERAL_RULE: the place here of the literal a text window's word
   lay at the start of, inside the saving build's merged strings; 1 and
   *place, else 0 (the record does not prove the word's literal: outside
   those strings, not at a literal's start, its zero byte past the stored
   bytes; or the literal is nowhere here) */
static int literal_place(const IcoStateImage *im, const uint32_t *freq, const IcoXbNow *now,
                         uint64_t old, const unsigned char *b, size_t stored, size_t at,
                         unsigned wf, uint64_t *place)
{
    const unsigned char *z;
    uint64_t off;
    size_t n;
    int i, in = 0;

    *place = 0;
    if ((wf & XW_TEXT) == 0 || (wf & XW_PIECE) != 0 || now->n_old_str <= 0 ||
        now->old_str_lo == NULL || now->old_str_hi == NULL || now->old_image_lo == 0 ||
        old < now->old_image_lo || at >= stored) {
        return 0;
    }
    off = old - now->old_image_lo;
    for (i = 0; i < now->n_old_str; i++) {
        in |= off >= now->old_str_lo[i] && off < now->old_str_hi[i];
    }
    /* the word starts a literal: the byte before it there was zero (the
       window's own, or its flag when the window starts at the word) */
    if (!in || (at > 0 ? b[at - 1] != 0 : (wf & XW_LSTART) == 0)) {
        return 0;
    }
    z = (const unsigned char *)memchr(b + at, 0, stored - at);
    if (z == NULL) {
        return 0;
    }
    n = (size_t)(z - (b + at)) + 1;
    /* a literal start first (the piece itself), else the tail of a longer
       literal (the linker may merge a string into another's end) */
    if (find_in(im, 0, freq, b + at, n, n, 0, 0, 1, 1, place) >= 1 ||
        find_in(im, 0, freq, b + at, n, n, 0, 0, 0, 1, place) >= 1) {
        return 1;
    }
    *place = 0;
    return 0;
}
