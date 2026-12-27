/*
 * port/platform/test/state_proc_test.c
 *
 * A load's step for the saving process's thread pointer and stack guard
 * (state_proc.h), for a state without a guard record:
 *
 *   find    real suspended fibers with this process's "guard" (a made-up one)
 *           at two places of their frames, and saved images of them whose
 *           words there are edited: the guard is taken when every rule holds,
 *           and refused by each rule alone (too few threads, one that
 *           disagrees, a second candidate, another paused depth, a word of no
 *           guard's shape: -1, pairs of numbers and floats, an address, a low
 *           byte that is not 0).
 *   settle  what is missing is what the detail names; a recorded guard is
 *           never looked for; a found one is off for the memory's scan.
 *   load    state_host.c's perform_load, read as text: the step runs on the
 *           staged fibers before the values are set, its refusal refuses, and
 *           a found guard is off before the memory is scanned.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fiber.h"
#include "state_proc.h"
#include "state_reloc.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

#if defined(__SANITIZE_ADDRESS__)
#define NO_ASAN __attribute__((no_sanitize_address))
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define NO_ASAN __attribute__((no_sanitize_address))
#endif
#endif
#ifndef NO_ASAN
#define NO_ASAN
#endif

#define NOW 0x2bd4e1f00d9c7700ull /* this process's guard */
#define OLD 0x5a17c0ffee12ab00ull /* the saving process's */
#define RIVAL 0x7391d2e4c5b6a800ull
#define NOTHING 0x11ull

#define FIBERS 6
#define FIRST 6

static volatile uint64_t now_seed = NOW;

/* a second pause, deeper: the frame above it stays as it was */
static __attribute__((noinline)) void deeper(void)
{
    volatile char pad[400];

    pad[0] = 1;
    ico_fiber_yield();
    pad[1] = pad[0];
}

static __attribute__((noinline)) void holder(void *arg)
{
    volatile uint64_t w[4];

    (void)arg;
    w[0] = now_seed;
    w[1] = NOTHING;
    w[2] = now_seed;
    w[3] = NOTHING;
    ico_fiber_yield();
    deeper();
    w[1] = w[0] + w[2];
}

static IcoFiberImage img[FIBERS];
static uint64_t *stack_of[FIBERS];
static size_t places[FIBERS]; /* words that hold NOW in the live frames */

static NO_ASAN void raw_copy(void *dst, const void *src, size_t n)
{
    volatile const unsigned char *s = (volatile const unsigned char *)src;
    unsigned char *d = (unsigned char *)dst;
    size_t i;

    for (i = 0; i < n; i++) {
        d[i] = s[i];
    }
}

/* the saved images of the fibers as they are now, their first word that
   holds NOW set to a, every other to b */
static void snap(int k, uint64_t a, uint64_t b)
{
    void *ctrl;
    size_t i, from;

    free((void *)(uintptr_t)img[k].ctrl);
    free(stack_of[k]);
    CHECK(ico_fiber_slot_save(FIRST + k, &img[k]) == 0);
    ctrl = malloc(img[k].ctrl_bytes);
    stack_of[k] = malloc(img[k].stack_bytes);
    if (ctrl == NULL || stack_of[k] == NULL) {
        exit(1);
    }
    raw_copy(ctrl, img[k].ctrl, img[k].ctrl_bytes);
    raw_copy(stack_of[k], img[k].stack, img[k].stack_bytes);
    img[k].ctrl = ctrl;
    img[k].stack = stack_of[k];
    places[k] = 0;
    from = (size_t)(ico_fiber_image_sp(&img[k]) - img[k].slot_base - img[k].stack_off) / 8;
    for (i = from; i < img[k].stack_bytes / 8; i++) {
        if (stack_of[k][i] == NOW) {
            stack_of[k][i] = places[k]++ == 0 ? a : b;
        }
    }
}

static void snap_all(uint64_t a, uint64_t b)
{
    int k;

    for (k = 0; k < FIBERS; k++) {
        snap(k, a, b);
    }
}

static IcoStateProcIn input(int n)
{
    IcoStateProcIn in;

    memset(&in, 0, sizeof in);
    in.need = ICO_STATE_PROC_GUARD;
    in.guard_now = NOW;
    in.fiber = img;
    in.n_fiber = n;
    return in;
}

static int find(int n, uint64_t *old)
{
    const IcoStateProcIn in = input(n);
    char why[128] = "";
    const int k = ico_state_guard_find(&in, old, why, sizeof why);

    if (k == 0) {
        CHECK(*old == 0 && why[0] != '\0');
    }
    return k;
}

#if defined(__linux__) && !defined(__ANDROID__)
#define FINDS 1
#else
#define FINDS 0
#endif

static void test_find(void)
{
    /* no guard's shape, each stopped by one rule alone where it can be */
    static const uint64_t not_guards[] = {
        ~0ull,                 /* -1 */
        0xffffffff00000000ull, /* the pair {0, -1} */
        0x3f8000003f800000ull, /* {1.0f, 1.0f}: few different bytes */
        0x00005581a2c3d400ull, /* an address: upper 16 bits 0 */
        0x5a17c0ffee12ab5aull, /* a low byte glibc never leaves */
        0,
    };
    uint64_t old;
    size_t i;
    int k;

    snap_all(OLD, OLD);
    CHECK(find(FIBERS, &old) == FIBERS && old == OLD);
    /* one of its places is a leftover copy of something else */
    snap_all(OLD, NOTHING);
    CHECK(find(FIBERS, &old) == FIBERS && old == OLD);
    /* three threads are enough, two are not */
    CHECK(ICO_STATE_GUARD_THREADS == 3);
    CHECK(find(3, &old) == 3 && old == OLD);
    CHECK(find(2, &old) == 0);
    for (i = 0; i < sizeof not_guards / sizeof not_guards[0]; i++) {
        snap_all(not_guards[i], not_guards[i]);
        k = find(FIBERS, &old);
        if (k != 0) {
            printf("  taken: %#llx\n", (unsigned long long)not_guards[i]);
        }
        CHECK(k == 0);
        /* beside the guard it is no rival */
        snap_all(OLD, not_guards[i]);
        CHECK(find(FIBERS, &old) == FIBERS && old == OLD);
    }
    /* one thread of six disagrees */
    snap_all(OLD, OLD);
    snap(2, NOTHING, NOTHING);
    CHECK(find(FIBERS, &old) == 0);
    /* a second candidate: in all, in half; in fewer it is none */
    snap_all(OLD, RIVAL);
    CHECK(find(FIBERS, &old) == 0);
    snap_all(OLD, OLD);
    for (k = 0; k < FIBERS / 2; k++) {
        snap(k, OLD, RIVAL);
    }
    CHECK(find(FIBERS, &old) == 0);
    snap(0, OLD, OLD);
    CHECK(find(FIBERS, &old) == FIBERS && old == OLD);
    /* no guard in this process: nothing to compare with */
    {
        IcoStateProcIn in = input(FIBERS);
        char why[128] = "";

        in.guard_now = 0;
        CHECK(ico_state_guard_find(&in, &old, why, sizeof why) == 0 && old == 0);
        CHECK(strcmp(why, "this process has none to compare with") == 0);
    }
    /* threads paused deeper here than when they were saved are left out,
       though the words are still at the same offsets */
    snap_all(OLD, OLD);
    for (k = 0; k < FIBERS - ICO_STATE_GUARD_THREADS; k++) {
        CHECK(ico_fiber_resume(ico_fiber_in_slot(FIRST + k)) == 0);
    }
    CHECK(find(FIBERS, &old) == ICO_STATE_GUARD_THREADS && old == OLD);
    CHECK(ico_fiber_resume(ico_fiber_in_slot(FIRST + k)) == 0);
    CHECK(find(FIBERS, &old) == 0);
    /* back to the first pause for what follows */
    for (k = 0; k < FIBERS; k++) {
        ico_fiber_slot_discard(FIRST + k);
        CHECK(ico_fiber_resume(ico_fiber_create_in_slot(FIRST + k, holder, NULL)) == 0);
    }
}

static void test_settle(void)
{
    const unsigned both = ICO_STATE_PROC_TLS | ICO_STATE_PROC_GUARD;
    IcoStateProcIn in = input(FIBERS);
    IcoStateProc p;
    IcoStateReloc r;
    char d[256];
    uint64_t w;
    int found;

#define SETTLE(tls, guard)                                                                         \
    (p.tls_base = (tls), p.stack_guard = (guard), d[0] = '\0', found = 7,                          \
     ico_state_proc_settle(&in, &p, 0, &found, d, sizeof d))

    snap_all(OLD, OLD);
    /* recorded: taken as it is, not looked for */
    in.need = both;
    CHECK(SETTLE(5, RIVAL) == 0 && p.stack_guard == RIVAL && found == 0 && d[0] == '\0');
    /* a program without a guard needs none and looks for none */
    in.need = 0;
    CHECK(SETTLE(0, 0) == 0 && p.stack_guard == 0 && found == 0);
    in.need = ICO_STATE_PROC_TLS;
    CHECK(SETTLE(5, 0) == 0 && p.stack_guard == 0 && found == 0);
    /* what is missing is what is named */
    CHECK(SETTLE(0, 0) == -1 && strcmp(d, "no thread-pointer record") == 0);
    in.need = both;
    CHECK(SETTLE(0, RIVAL) == -1 && strcmp(d, "no thread-pointer record") == 0);
    CHECK(SETTLE(0, 0) == -1 &&
          strcmp(d, "no thread-pointer record and no stack guard record") == 0 && found == 0);
    snap_all(~0ull, ~0ull);
    CHECK(SETTLE(5, 0) == -1 && p.stack_guard == 0 && found == 0);
    CHECK(strstr(d, "no stack guard record") != NULL && strstr(d, "thread-pointer") == NULL);
    printf("%s\n", d);
#if FINDS
    snap_all(OLD, OLD);
    CHECK(SETTLE(5, 0) == 0 && p.stack_guard == OLD && p.tls_base == 5 && found == 1);
#endif
    /* a found guard: rewritten in the threads, left alone in the memory */
    memset(&r, 0, sizeof r);
    ico_state_reloc_set_values(&r, 5, 6, OLD, NOW, NULL);
    w = OLD;
    CHECK(ico_state_reloc_word(&r, &w) == 1 && w == NOW);
    ico_state_proc_threads_only(&r);
    w = OLD;
    CHECK(ico_state_reloc_word(&r, &w) == 0 && w == OLD);
    w = 5;
    CHECK(ico_state_reloc_word(&r, &w) == 1 && w == 6);
}

/* --- state_host.c as text ------------------------------------------------------ */

/* the text of the function whose definition starts with `head` */
static char *body(char *text, const char *head)
{
    char *p = strstr(text, head);
    char *end = p != NULL ? strstr(p, "\n}\n") : NULL;
    char *out;

    if (end == NULL) {
        printf("FAIL: state_host.c has no \"%s\"\n", head);
        fails++;
        return NULL;
    }
    out = malloc((size_t)(end - p) + 1);
    if (out != NULL) {
        memcpy(out, p, (size_t)(end - p));
        out[end - p] = '\0';
    }
    return out;
}

/* every line of `want` in `text`, in that order */
static void in_order(const char *text, const char *const *want)
{
    for (; *want != NULL; want++) {
        const char *p = strstr(text, *want);

        if (p == NULL) {
            printf("FAIL: state_host.c: not there, or not in its order: %s\n", *want);
            fails++;
            return;
        }
        text = p + strlen(*want);
    }
}

static void test_load_text(void)
{
    static const char *const load[] = {
        "parse_fibers(&stage, &img)",
        "if (r == ICO_STATE_OK &&\n"
        "        settle_proc(&stage, &img, slot, &guard_found, detail, sizeof detail) != 0) {\n"
        "        r = ICO_STATE_OTHER_BUILD;",
        "if (r != ICO_STATE_OK) {",
        "ico_state_proc_read(&proc);",
        "ico_state_reloc_set_values(&rel, rg->tls_base, proc.tls_base, rg->stack_guard, "
        "proc.stack_guard,",
        "ico_sched_state_restore(&img, &rel)",
        "if (guard_found) {\n            ico_state_proc_threads_only(&rel);",
        "scan_all(&rel, pobj_new",
        NULL,
    };
    static const char *const step[] = {
        "saved = {rg->tls_base, rg->stack_guard}",
        "ico_state_proc_read(&now);",
        "in.need = ico_state_proc_needs();",
        "in.guard_now = now.stack_guard;",
        "in.fiber = img->fibers;",
        "in.n_fiber = img->n_fibers;",
        "if (ico_state_proc_settle(&in, &saved, slot, found, detail, n) != 0) {\n"
        "        return -1;",
        "rg->stack_guard = saved.stack_guard;",
        NULL,
    };
    FILE *f = fopen(ICO_SOURCE_DIR "/port/game/state_host.c", "rb");
    char *text, *fn;
    long n;

    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    text = malloc((size_t)n + 1);
    if (text == NULL || fread(text, 1, (size_t)n, f) != (size_t)n) {
        printf("FAIL: state_host.c not read\n");
        exit(1);
    }
    text[n] = '\0';
    fclose(f);
    fn = body(text, "static void perform_load(int slot)\n{");
    if (fn != NULL) {
        in_order(fn, load);
        free(fn);
    }
    fn = body(text, "static int settle_proc(");
    if (fn != NULL) {
        in_order(fn, step);
        free(fn);
    }
    free(text);
}

int main(void)
{
    IcoFiberImage probe;
    int k;

    test_load_text();
    if (ico_fiber_slot_save(0, &probe) == -1 && strcmp(ico_fiber_backend(), "asm") != 0) {
        printf("no save states on this backend (%s)\n", ico_fiber_backend());
    } else {
        for (k = 0; k < FIBERS; k++) {
            CHECK(ico_fiber_resume(ico_fiber_create_in_slot(FIRST + k, holder, NULL)) == 0);
        }
        snap_all(OLD, OLD);
        if (places[0] < 2) {
            /* the address sanitizer can keep the frame off the fiber's stack */
            printf("the frames are off the fibers' stacks: the finder not checked\n");
        } else {
            if (FINDS) {
                test_find();
            }
            test_settle();
        }
    }
    if (fails != 0) {
        printf("%d failure(s)\n", fails);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
