/* diag_libs.c: the loaded libraries' code ranges and build IDs for the
 * crash report (diag_libs.h says why and how). */
#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE /* dl_iterate_phdr */
#endif
#include "diag_libs.h"

#include <stdio.h>
#include <string.h>

#if defined(__linux__) || defined(__ANDROID__)
#include <elf.h>
#include <link.h>
#define DIAG_LIBS_ELF 1
#endif

static IcoDiagLib s_tab[2][ICO_DIAG_LIBS_MAX];
static int s_n[2];
static volatile int s_pub = -1; /* the published table, -1 none */
static unsigned char s_mark[ICO_DIAG_LIBS_MAX];

static void publish(int which)
{
    __atomic_store_n(&s_pub, which, __ATOMIC_RELEASE);
}

static int published(void)
{
    return __atomic_load_n(&s_pub, __ATOMIC_ACQUIRE);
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
    const int cur = published();
    const int next = cur == 0 ? 1 : 0;
    Fill f = {s_tab[next], 0};
    dl_iterate_phdr(onObject, &f);
    s_n[next] = f.n;
    memset(s_mark, 0, sizeof(s_mark));
    publish(next);
    return f.n;
#else
    return 0;
#endif
}

void ico_diag_libs_set(const IcoDiagLib *libs, int n)
{
    const int cur = published();
    const int next = cur == 0 ? 1 : 0;
    if (n > ICO_DIAG_LIBS_MAX) {
        n = ICO_DIAG_LIBS_MAX;
    }
    if (n > 0) {
        memcpy(s_tab[next], libs, (size_t)n * sizeof(*libs));
    }
    s_n[next] = n > 0 ? n : 0;
    memset(s_mark, 0, sizeof(s_mark));
    publish(next);
}

static int findAt(uintptr_t a)
{
    const int t = published();
    if (t < 0 || a == 0) {
        return -1;
    }
    for (int i = 0; i < s_n[t]; i++) {
        if (a >= s_tab[t][i].lo && a < s_tab[t][i].hi) {
            return i;
        }
    }
    return -1;
}

const IcoDiagLib *ico_diag_libs_find(uintptr_t a)
{
    const int i = findAt(a);
    return i < 0 ? NULL : &s_tab[published()][i];
}

static const char *nameOf(const IcoDiagLib *l)
{
    return l->name[0] ? l->name : "the program";
}

int ico_diag_libs_describe(uintptr_t a, char *out, size_t size)
{
    const int i = findAt(a);
    if (i < 0) {
        return 0;
    }
    const IcoDiagLib *l = &s_tab[published()][i];
    s_mark[i] = 1;
    if (l->buildId[0]) {
        snprintf(out, size, "%s+0x%llx (build ID %s)", nameOf(l), (unsigned long long)(a - l->base),
                 l->buildId);
    } else {
        snprintf(out, size, "%s+0x%llx", nameOf(l), (unsigned long long)(a - l->base));
    }
    return 1;
}

int ico_diag_libs_scan(const unsigned char *lo, const unsigned char *hi, uintptr_t skipLo,
                       uintptr_t skipHi, char *line, size_t size, int max)
{
    size_t n = strlen(line);
    int hits = 0;
    for (const unsigned char *p = lo; p + sizeof(uintptr_t) <= hi && hits < max;
         p += sizeof(uintptr_t)) {
        uintptr_t w;
        memcpy(&w, p, sizeof(w));
        if (w >= skipLo && w < skipHi) {
            continue;
        }
        const int i = findAt(w);
        if (i < 0) {
            continue;
        }
        const IcoDiagLib *l = &s_tab[published()][i];
        if (n + 96 > size) {
            break;
        }
        s_mark[i] = 1;
        const int k = snprintf(line + n, size - n, " %s+0x%llx", nameOf(l),
                               (unsigned long long)(w - l->base));
        n += k > 0 ? (size_t)k : 0u;
        hits++;
    }
    return hits;
}

void ico_diag_libs_named(void (*emit)(const char *line, void *user), void *user)
{
    const int t = published();
    if (t < 0) {
        return;
    }
    for (int i = 0; i < s_n[t]; i++) {
        if (!s_mark[i]) {
            continue;
        }
        s_mark[i] = 0;
        const IcoDiagLib *l = &s_tab[t][i];
        char line[256];
        snprintf(line, sizeof(line), "%s: build ID %s, code at 0x%llx-0x%llx (load address 0x%llx)",
                 nameOf(l), l->buildId[0] ? l->buildId : "none", (unsigned long long)l->lo,
                 (unsigned long long)l->hi, (unsigned long long)l->base);
        emit(line, user);
    }
}
