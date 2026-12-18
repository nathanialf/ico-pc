/* diag_libs.c: the loaded libraries' code ranges and build IDs for the
 * crash report (diag_libs.h says why and how). */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dl_iterate_phdr */
#endif
#include "diag_libs.h"

#include <stdio.h> /* onObject's snprintf, at a refresh only */
#include <string.h>

#if defined(__linux__) || defined(__ANDROID__)
#include <elf.h>
#include <link.h>
#define DIAG_LIBS_ELF 1
#endif

/* two tables; a refresh fills the one neither published nor pinned */
typedef struct DiagLibsTable {
    IcoDiagLib libs[ICO_DIAG_LIBS_MAX];
    int n;
    unsigned char mark[ICO_DIAG_LIBS_MAX]; /* named by a describe or scan */
} DiagLibsTable;

static DiagLibsTable s_tab[2];
static volatile int s_pub = -1;  /* the published table, -1 none */
static volatile int s_pin = -1;  /* the table a report reads, -1 none */
static volatile int s_fill = -1; /* the table a refresh writes, -1 none */

static int loadInt(volatile int *v)
{
    return __atomic_load_n(v, __ATOMIC_SEQ_CST);
}

static void storeInt(volatile int *v, int x)
{
    __atomic_store_n(v, x, __ATOMIC_SEQ_CST);
}

/* the table every lookup of one call reads: the pinned one, else the
   published one, loaded once */
static DiagLibsTable *snapshot(void)
{
    int t = loadInt(&s_pin);
    if (t < 0) {
        t = loadInt(&s_pub);
    }
    return t < 0 ? NULL : &s_tab[t];
}

/* the table a refresh may write (-1: the other one is pinned, skip);
   s_fill and s_pin are each stored before the other is read, so a pin and
   a refresh cannot both miss each other */
static int fillBegin(void)
{
    const int next = loadInt(&s_pub) == 0 ? 1 : 0;
    storeInt(&s_fill, next);
    if (loadInt(&s_pin) == next) {
        storeInt(&s_fill, -1);
        return -1;
    }
    return next;
}

static void fillEnd(int which)
{
    storeInt(&s_pub, which);
    storeInt(&s_fill, -1);
}

const IcoDiagLib *ico_diag_libs_pin(void)
{
    for (int tries = 0; tries < 8; tries++) {
        const int t = loadInt(&s_pub);
        if (t < 0) {
            return NULL;
        }
        storeInt(&s_pin, t);
        if (loadInt(&s_fill) != t) {
            return s_tab[t].libs;
        }
        storeInt(&s_pin, -1); /* being written over this instant: again */
    }
    return NULL;
}

/* ---------------------------------------------- signal-safe text (no stdio) */

static size_t putStr(char *out, size_t size, size_t at, const char *s)
{
    while (*s && at + 1 < size) {
        out[at++] = *s++;
    }
    if (size > 0) {
        out[at < size ? at : size - 1] = '\0';
    }
    return at;
}

static size_t putHex(char *out, size_t size, size_t at, uintptr_t v)
{
    char b[2 + 2 * sizeof(v) + 1];
    char *e = b + sizeof(b) - 1;
    *e = '\0';
    do {
        *--e = "0123456789abcdef"[v & 15u];
        v >>= 4;
    } while (v);
    *--e = 'x';
    *--e = '0';
    return putStr(out, size, at, e);
}

#ifdef DIAG_LIBS_ELF
static void hexOf(const unsigned char *b, size_t n, char *out, size_t size)
{
    static const char k[] = "0123456789abcdef";
    size_t o = 0;
    for (size_t i = 0; i < n && o + 2 < size; i++) {
        out[o++] = k[b[i] >> 4];
        out[o++] = k[b[i] & 15];
    }
    out[o] = '\0';
}

/* the GNU build ID among a PT_NOTE segment's notes */
static void buildIdOf(const unsigned char *p, size_t len, char *out, size_t size)
{
    size_t at = 0;
    while (at + sizeof(ElfW(Nhdr)) <= len) {
        ElfW(Nhdr) h;
        memcpy(&h, p + at, sizeof(h));
        const size_t name = (h.n_namesz + 3u) & ~(size_t)3u;
        const size_t desc = (h.n_descsz + 3u) & ~(size_t)3u;
        const size_t body = at + sizeof(h);
        if (body + name + desc > len) {
            return;
        }
        if (h.n_type == NT_GNU_BUILD_ID && h.n_namesz == 4u && memcmp(p + body, "GNU", 4) == 0) {
            hexOf(p + body + name, h.n_descsz, out, size);
            return;
        }
        at = body + name + desc;
    }
}

typedef struct Fill {
    IcoDiagLib *tab;
    int n;
} Fill;

static int onObject(struct dl_phdr_info *info, size_t size, void *user)
{
    Fill *f = user;
    (void)size;
    if (f->n >= ICO_DIAG_LIBS_MAX) {
        return 1;
    }
    IcoDiagLib l;
    memset(&l, 0, sizeof(l));
    l.base = (uintptr_t)info->dlpi_addr;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        const uintptr_t a = l.base + (uintptr_t)ph->p_vaddr;
        if (ph->p_type == PT_LOAD && (ph->p_flags & PF_X) != 0) {
            if (l.lo == 0 || a < l.lo) {
                l.lo = a;
            }
            if (a + (uintptr_t)ph->p_memsz > l.hi) {
                l.hi = a + (uintptr_t)ph->p_memsz;
            }
        } else if (ph->p_type == PT_NOTE && l.buildId[0] == '\0') {
            buildIdOf((const unsigned char *)a, (size_t)ph->p_filesz, l.buildId, sizeof(l.buildId));
        }
    }
    if (l.hi <= l.lo) {
        return 0; /* no code */
    }
    const char *path = info->dlpi_name ? info->dlpi_name : "";
    const char *b = strrchr(path, '/');
    snprintf(l.name, sizeof(l.name), "%s", b ? b + 1 : path);
    f->tab[f->n++] = l;
    return 0;
}
#endif

int ico_diag_libs_refresh(void)
{
#ifdef DIAG_LIBS_ELF
    const int next = fillBegin();
    if (next < 0) {
        return -1; /* a report reads the table: kept as it is */
    }
    DiagLibsTable *t = &s_tab[next];
    Fill f = {t->libs, 0};
    dl_iterate_phdr(onObject, &f);
    t->n = f.n;
    memset(t->mark, 0, sizeof(t->mark));
    fillEnd(next);
    return f.n;
#else
    return 0;
#endif
}

void ico_diag_libs_set(const IcoDiagLib *libs, int n)
{
    const int next = fillBegin();
    if (next < 0) {
        return;
    }
    DiagLibsTable *t = &s_tab[next];
    if (n > ICO_DIAG_LIBS_MAX) {
        n = ICO_DIAG_LIBS_MAX;
    }
    if (n > 0) {
        memcpy(t->libs, libs, (size_t)n * sizeof(*libs));
    }
    t->n = n > 0 ? n : 0;
    memset(t->mark, 0, sizeof(t->mark));
    fillEnd(next);
}

static int findIn(const DiagLibsTable *t, uintptr_t a)
{
    if (!t || a == 0) {
        return -1;
    }
    for (int i = 0; i < t->n; i++) {
        if (a >= t->libs[i].lo && a < t->libs[i].hi) {
            return i;
        }
    }
    return -1;
}

const IcoDiagLib *ico_diag_libs_find(uintptr_t a)
{
    const DiagLibsTable *t = snapshot();
    const int i = findIn(t, a);
    return i < 0 ? NULL : &t->libs[i];
}

static const char *nameOf(const IcoDiagLib *l)
{
    return l->name[0] ? l->name : "the program";
}

/* "name+0xoff" (and " (build ID hex)") from at */
static size_t putPlace(char *out, size_t size, size_t at, const IcoDiagLib *l, uintptr_t a,
                       int withId)
{
    at = putStr(out, size, at, nameOf(l));
    at = putStr(out, size, at, "+");
    at = putHex(out, size, at, a - l->base);
    if (withId && l->buildId[0]) {
        at = putStr(out, size, at, " (build ID ");
        at = putStr(out, size, at, l->buildId);
        at = putStr(out, size, at, ")");
    }
    return at;
}

int ico_diag_libs_describe(uintptr_t a, char *out, size_t size)
{
    DiagLibsTable *t = snapshot();
    const int i = findIn(t, a);
    if (i < 0 || size == 0) {
        return i < 0 ? 0 : 1;
    }
    t->mark[i] = 1;
    (void)putPlace(out, size, 0, &t->libs[i], a, 1);
    return 1;
}

#if defined(__SANITIZE_ADDRESS__)
#define DIAG_LIBS_RAW __attribute__((no_sanitize_address))
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define DIAG_LIBS_RAW __attribute__((no_sanitize_address))
#endif
#endif
#ifndef DIAG_LIBS_RAW
#define DIAG_LIBS_RAW
#endif

/* byte by byte through volatile pointers: no call to memcpy (the
   sanitizer's own checks its ranges) and none made of the loop */
DIAG_LIBS_RAW void ico_diag_raw_copy(void *dst, const void *src, size_t n)
{
    volatile unsigned char *d = (volatile unsigned char *)dst;
    const volatile unsigned char *s = (const volatile unsigned char *)src;

    while (n-- > 0) {
        *d++ = *s++;
    }
}

int ico_diag_libs_scan(const unsigned char *lo, const unsigned char *hi, uintptr_t skipLo,
                       uintptr_t skipHi, char *line, size_t size, int max)
{
    DiagLibsTable *t = snapshot();
    size_t n = strlen(line);
    int hits = 0;
    for (const unsigned char *p = lo; t && p + sizeof(uintptr_t) <= hi && hits < max;
         p += sizeof(uintptr_t)) {
        uintptr_t w;
        ico_diag_raw_copy(&w, p, sizeof(w));
        if (w >= skipLo && w < skipHi) {
            continue;
        }
        const int i = findIn(t, w);
        if (i < 0) {
            continue;
        }
        if (n + 96 > size) {
            break;
        }
        t->mark[i] = 1;
        n = putStr(line, size, n, " ");
        n = putPlace(line, size, n, &t->libs[i], w, 0);
        hits++;
    }
    return hits;
}

void ico_diag_libs_named(void (*emit)(const char *line, void *user), void *user)
{
    DiagLibsTable *t = snapshot();
    if (!t) {
        return;
    }
    for (int i = 0; i < t->n; i++) {
        if (!t->mark[i]) {
            continue;
        }
        t->mark[i] = 0;
        const IcoDiagLib *l = &t->libs[i];
        char line[256];
        size_t n = putStr(line, sizeof(line), 0, nameOf(l));
        n = putStr(line, sizeof(line), n, ": build ID ");
        n = putStr(line, sizeof(line), n, l->buildId[0] ? l->buildId : "none");
        n = putStr(line, sizeof(line), n, ", code at ");
        n = putHex(line, sizeof(line), n, l->lo);
        n = putStr(line, sizeof(line), n, "-");
        n = putHex(line, sizeof(line), n, l->hi);
        n = putStr(line, sizeof(line), n, " (load address ");
        n = putHex(line, sizeof(line), n, l->base);
        (void)putStr(line, sizeof(line), n, ")");
        emit(line, user);
    }
}
