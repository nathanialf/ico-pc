/* diag_libs_test.c: the crash report's library table (diag_libs.c), CPU
 * only.
 *
 *  - a synthetic table: an address in a library's code is named as
 *    "name+0xoffset (build ID hex)" (the offset from its load address), one
 *    without a build ID as "name+0xoffset", one outside every library's code
 *    (between two, past the last, 0) is not named; a stack's words are listed
 *    innermost first, the program's own range skipped, at most max, and each
 *    library named once afterwards with its build ID and range;
 *  - the system's table (Linux and Android): a refresh finds the loaded
 *    libraries, the C library's memcpy is named inside one of them with a
 *    build ID of 40 hex digits where the system's C library has one, and this
 *    program's main is inside the program's entry ("the program");
 *  - a report's pin (last: it holds for the run): a table set after the pin
 *    is not the one read, a set after that writes nothing (the pinned table
 *    would be its target), the pinned table's library is still named and
 *    named once; a refresh while pinned returns -1;
 *  - a library gone from a later table (unloaded before a refresh) is no
 *    longer named.
 *
 * Prints `diag_libs_test: ok` and exits 0, or names each failure and exits
 * 1. */
#include <stdio.h>
#include <string.h>

#include "diag_libs.h"

static int s_fail;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            s_fail++;                                                                              \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
        }                                                                                          \
    } while (0)

static char s_named[1024];
static int s_namedN;

static void onNamed(const char *line, void *user)
{
    (void)user;
    s_namedN++;
    strncat(s_named, line, sizeof(s_named) - strlen(s_named) - 2);
    strcat(s_named, "\n");
}

static void testSynthetic(void)
{
    IcoDiagLib t[3];
    memset(t, 0, sizeof(t));
    t[0] = (IcoDiagLib){0x400000, 0x480000, 0x400000, "", ""};
    t[1] = (IcoDiagLib){0x7f89cf600000, 0x7f89cf700000, 0x7f89cf5f0000, "libvulkan_intel.so",
                        "0123456789abcdef0123456789abcdef01234567"};
    t[2] = (IcoDiagLib){0x7f89d0010000, 0x7f89d0020000, 0x7f89d0000000, "libnobid.so", ""};
    ico_diag_libs_set(t, 3);

    char out[160] = "untouched";
    CHECK(ico_diag_libs_describe(0x7f89cf64412b, out, sizeof(out)) == 1, "the issue's address");
    CHECK(strcmp(out, "libvulkan_intel.so+0x5412b (build ID "
                      "0123456789abcdef0123456789abcdef01234567)") == 0,
          "named: %s", out);
    CHECK(ico_diag_libs_describe(0x7f89d0010010, out, sizeof(out)) == 1 &&
              strcmp(out, "libnobid.so+0x10010") == 0,
          "no build ID: %s", out);
    CHECK(ico_diag_libs_describe(0x400010, out, sizeof(out)) == 1 &&
              strcmp(out, "the program+0x10") == 0,
          "the program: %s", out);
    strcpy(out, "untouched");
    CHECK(ico_diag_libs_describe(0x7f89cf700000, out, sizeof(out)) == 0 &&
              ico_diag_libs_describe(0x7f89d0000000, out, sizeof(out)) == 0 &&
              ico_diag_libs_describe(0, out, sizeof(out)) == 0 &&
              ico_diag_libs_describe(0x7fffffffffff, out, sizeof(out)) == 0 &&
              strcmp(out, "untouched") == 0,
          "outside the code: %s", out);
    CHECK(ico_diag_libs_find(0x7f89cf600000) == ico_diag_libs_find(0x7f89cf6fffff) &&
              ico_diag_libs_find(0x7f89cf600000) != NULL,
          "the range's ends");

    s_named[0] = '\0';
    s_namedN = 0;
    ico_diag_libs_named(onNamed, NULL);
    CHECK(s_namedN == 3, "named after the describes: %d\n%s", s_namedN, s_named);
    CHECK(strstr(s_named,
                 "libvulkan_intel.so: build ID 0123456789abcdef0123456789abcdef01234567, "
                 "code at 0x7f89cf600000-0x7f89cf700000 (load address 0x7f89cf5f0000)") != NULL,
          "the driver's line:\n%s", s_named);
    s_namedN = 0;
    ico_diag_libs_named(onNamed, NULL);
    CHECK(s_namedN == 0, "named twice: %d", s_namedN);

    /* a stack: junk, the program, the driver, junk, the no-ID one, the
       driver again, the program */
    const uintptr_t stack[] = {0x1234,         0x400100,       0x7f89cf650000, 0xdeadbeef,
                               0x7f89d0011000, 0x7f89cf6000ff, 0x400200,       0x7f89cf600001};
    char line[512] = "libs:";
    int n = ico_diag_libs_scan((const unsigned char *)stack, (const unsigned char *)(stack + 8),
                               0x400000, 0x480000, line, sizeof(line), 3);
    CHECK(n == 3, "the scan's count: %d", n);
    CHECK(strcmp(line, "libs: libvulkan_intel.so+0x60000 libnobid.so+0x11000 "
                       "libvulkan_intel.so+0x100ff") == 0,
          "the scan: %s", line);
    s_named[0] = '\0';
    s_namedN = 0;
    ico_diag_libs_named(onNamed, NULL);
    CHECK(s_namedN == 2, "named after the scan: %d\n%s", s_namedN, s_named);

    ico_diag_libs_set(NULL, 0);
    CHECK(ico_diag_libs_describe(0x7f89cf64412b, out, sizeof(out)) == 0, "an empty table");
}

#if defined(__SANITIZE_ADDRESS__)
#define TEST_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define TEST_ASAN 1
#endif
#endif
#ifdef TEST_ASAN
#include <sanitizer/asan_interface.h>
#endif

/* A report's reads of a live stack (issue 247): the raw copy gives memcpy's
   bytes for every length and offset, and neither it nor the scan is stopped
   by the sanitizer's poison between a frame's locals (an AddressSanitizer
   build poisons two of the words here; a report there ends this test). */
static void testRaw(void)
{
    unsigned char src[64];
    unsigned char dst[64];
    unsigned char want[64];
    for (size_t i = 0; i < sizeof(src); i++) {
        src[i] = (unsigned char)(i * 7 + 3);
    }
    for (size_t off = 0; off < 9; off++) {
        for (size_t len = 0; len + off <= sizeof(src); len += 5) {
            memset(dst, 0xee, sizeof(dst));
            memset(want, 0xee, sizeof(want));
            memcpy(want + 1, src + off, len < sizeof(want) - 1 ? len : sizeof(want) - 1);
            ico_diag_raw_copy(dst + 1, src + off, len < sizeof(dst) - 1 ? len : sizeof(dst) - 1);
            CHECK(memcmp(dst, want, sizeof(dst)) == 0, "the raw copy at %zu, %zu bytes", off, len);
        }
    }

    const IcoDiagLib libs[] = {
        {0x7f89cf600000, 0x7f89cf700000, 0x7f89cf5f0000, "libvulkan_intel.so", ""},
    };
    ico_diag_libs_set(libs, 1);
    static uintptr_t stack[8];
    stack[1] = 0x7f89cf650000;
    stack[3] = 0x7f89cf600010; /* poisoned below, still read */
    stack[6] = 0x7f89cf6000ff;
#ifdef TEST_ASAN
    ASAN_POISON_MEMORY_REGION(&stack[2], 2 * sizeof(stack[0]));
#endif
    char line[256] = "";
    uintptr_t w = 0;
    const int n =
        ico_diag_libs_scan((const unsigned char *)stack, (const unsigned char *)(stack + 8), 0, 0,
                           line, sizeof(line), 8);
    ico_diag_raw_copy(&w, &stack[3], sizeof(w));
#ifdef TEST_ASAN
    ASAN_UNPOISON_MEMORY_REGION(&stack[2], 2 * sizeof(stack[0]));
#endif
    CHECK(n == 3, "the scan over poisoned words: %d (%s)", n, line);
    CHECK(strcmp(line, " libvulkan_intel.so+0x60000 libvulkan_intel.so+0x10010 "
                       "libvulkan_intel.so+0x100ff") == 0,
          "the scan over poisoned words: %s", line);
    CHECK(w == 0x7f89cf600010, "the raw copy of a poisoned word: 0x%lx", (unsigned long)w);
    ico_diag_libs_set(NULL, 0);
}

static void testSystem(void)
{
#if defined(__linux__) || defined(__ANDROID__)
    const int n = ico_diag_libs_refresh();
    CHECK(n >= 2, "libraries found: %d", n);
    const IcoDiagLib *c = ico_diag_libs_find((uintptr_t)(void *)&memcpy);
    CHECK(c != NULL, "memcpy in no library's code");
    if (c) {
        char out[160];
        CHECK(ico_diag_libs_describe((uintptr_t)(void *)&memcpy, out, sizeof(out)) == 1,
              "memcpy described");
        printf("memcpy: %s\n", out);
        CHECK(c->buildId[0] == '\0' || strlen(c->buildId) == 40, "the build ID: %s", c->buildId);
    }
    const IcoDiagLib *self = ico_diag_libs_find((uintptr_t)(void *)&testSystem);
    CHECK(self != NULL && self->name[0] == '\0', "this program: %s", self ? self->name : "none");
#endif
}

static void testPin(void)
{
    IcoDiagLib a = {0x10000, 0x20000, 0x10000, "liba.so", ""};
    IcoDiagLib b = {0x30000, 0x40000, 0x30000, "libb.so", ""};
    char out[160];

    /* unloaded before a refresh: the next table has no row for it */
    ico_diag_libs_set(&a, 1);
    CHECK(ico_diag_libs_describe(0x10010, out, sizeof(out)) == 1, "liba named");
    ico_diag_libs_set(&b, 1);
    CHECK(ico_diag_libs_describe(0x10010, out, sizeof(out)) == 0, "liba named after it went");
    ico_diag_libs_named(onNamed, NULL); /* the marks cleared */

    ico_diag_libs_set(&a, 1);
    const IcoDiagLib *pinned = ico_diag_libs_pin();
    CHECK(pinned != NULL && strcmp(pinned->name, "liba.so") == 0, "the pinned table: %s",
          pinned ? pinned->name : "none");
    ico_diag_libs_set(&b, 1); /* the other table: written, not read */
    CHECK(ico_diag_libs_describe(0x10010, out, sizeof(out)) == 1 &&
              strcmp(out, "liba.so+0x10") == 0,
          "pinned, after one set: %s", out);
    CHECK(ico_diag_libs_describe(0x30010, out, sizeof(out)) == 0, "libb read while pinned");
    ico_diag_libs_set(&b, 1); /* its target is the pinned table: nothing */
    CHECK(ico_diag_libs_describe(0x10010, out, sizeof(out)) == 1 &&
              strcmp(out, "liba.so+0x10") == 0,
          "pinned, after two sets: %s", out);
#if defined(__linux__) || defined(__ANDROID__)
    CHECK(ico_diag_libs_refresh() == -1, "a refresh while pinned wrote");
#endif
    s_named[0] = '\0';
    s_namedN = 0;
    ico_diag_libs_named(onNamed, NULL);
    CHECK(s_namedN == 1 && strstr(s_named, "liba.so: build ID none, code at 0x10000-0x20000 "
                                           "(load address 0x10000)") != NULL,
          "named while pinned: %d\n%s", s_namedN, s_named);
}

int main(void)
{
    testSynthetic();
    testRaw();
    testSystem();
    testPin();
    if (s_fail) {
        printf("diag_libs_test: %d failure(s)\n", s_fail);
        return 1;
    }
    printf("diag_libs_test: ok\n");
    return 0;
}
