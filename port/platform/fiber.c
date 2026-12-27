/*
 * port/platform/fiber.c
 *
 * minicoro's implementation, the slot pool with its guard pages, and the
 * save state image of a suspended fiber. See fiber.h.
 */
#define MINICORO_IMPL
#define MCO_NO_DEFAULT_ALLOCATOR

#include "../third_party/minicoro/minicoro.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include "diag_host.h"
#include "fiber.h"
#include "state_reloc.h"
#include "vm_reserve.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#if defined(__SANITIZE_ADDRESS__)
#define ICO_FIBER_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define ICO_FIBER_ASAN 1
#endif
#endif
#ifdef ICO_FIBER_ASAN

#include <sanitizer/asan_interface.h>

#endif
/* The slot layout is minicoro's one-block layout (mco_coro, the switch
   context, the storage area, the stack), which the asm and ucontext
   backends share; the Windows fiber backend allocates its stacks itself
   and is not used by any preset (minicoro picks the asm switch for x86-64
   Windows). */
#if !defined(MCO_USE_ASM) && !defined(MCO_USE_UCONTEXT)
#error "fiber.c: the slot pool needs minicoro's asm or ucontext backend"
#endif
/* Save states read the asm backend's register buffer (_mco_ctxbuf). */
#if defined(MCO_USE_ASM) && (defined(__x86_64__) || defined(_M_X64) || defined(__aarch64__))
#define ICO_FIBER_STATES 1
#endif

/* The record a slot starts with (the header page's first bytes). */
struct IcoFiber {
    mco_coro *co;
    void (*fn)(void *arg);
    void *arg;
    int slot;
};

typedef struct HostFiber {
    IcoFiber fiber;
    void *reservation;
    size_t reservation_bytes;
} HostFiber;

/* --- The pool -------------------------------------------------------------
 *
 * minicoro lays a coroutine out in one block (minicoro.h,
 * _mco_create_context): the mco_coro record, the switch context, the
 * storage area (mco_push/mco_pop, unused here), then the stack, which grows
 * down towards the storage area. With the storage area exactly one page
 * long and the block placed so it starts on the slot's second page, the
 * storage area is the page under the stack and stays the no-access guard
 * page; the block's head (mco_coro and the context) ends the first page,
 * whose start holds the IcoFiber record.
 *
 *   slot + 0           IcoFiber ... mco_coro, _mco_context   (header page)
 *   slot + page        guard page (minicoro's storage area)
 *   slot + 2 pages     stack, ICO_FIBER_STACK_SIZE
 *   ...                16 bytes, then the round-up to 64 KB
 */
#define SLOT_ALIGN ((size_t)64 * 1024)

typedef struct Pool {
    uintptr_t base; /* 0 before the first reservation */
    size_t bytes;   /* ICO_FIBER_POOL_SLOTS * slot_bytes */
    size_t slot_bytes;
    size_t page;
    size_t co_off;    /* mco_coro's offset in a slot */
    size_t ctx_off;   /* the switch context's */
    size_t stack_off; /* the stack's (two pages) */
    size_t coro_size; /* minicoro's block size, mco_coro to the stack's end + 16 */
    int pinned;
    int live; /* slots in use */
    unsigned char used[ICO_FIBER_POOL_SLOTS];
} Pool;

static Pool pool;

static void fiber_main(mco_coro *co);
static void *slot_alloc(size_t size, void *allocator_data);
static void slot_dealloc(void *ptr, size_t size, void *allocator_data);
static void *host_alloc(size_t size, void *allocator_data);
static void host_dealloc(void *ptr, size_t size, void *allocator_data);

static size_t align_up(size_t v, size_t a)
{
    return (v + a - 1) & ~(a - 1);
}

/* minicoro's description of a pool fiber: one page of storage, which
   becomes the guard page. */
static mco_desc pool_desc(void)
{
    mco_desc desc = mco_desc_init(fiber_main, ICO_FIBER_STACK_SIZE);
    desc.coro_size += pool.page - MCO_DEFAULT_STORAGE_SIZE;
    desc.storage_size = pool.page;
    desc.alloc_cb = slot_alloc;
    desc.dealloc_cb = slot_dealloc;
    return desc;
}

/* The slot geometry, from the page size and minicoro's sizes. */
static int pool_layout(void)
{
    mco_desc desc;
    size_t head; /* mco_coro + context: the block's bytes before the storage area */
    if (pool.slot_bytes != 0) {
        return 0;
    }
    pool.page = ico_vm_page_size();
    desc = pool_desc();
    /* coro_size = head + storage (one page) + stack + 16
       (minicoro.h _mco_init_desc_sizes) */
    head = desc.coro_size - desc.stack_size - 16 - pool.page;
    if (head + align_up(sizeof(IcoFiber), 16) > pool.page ||
        head != align_up(sizeof(mco_coro), 16) + align_up(sizeof(_mco_context), 16)) {
        fprintf(stderr, "fiber: the slot header does not fit a %lu-byte page\n",
                (unsigned long)pool.page);
        return -1;
    }
    pool.co_off = pool.page - head;
    pool.ctx_off = pool.co_off + align_up(sizeof(mco_coro), 16);
    pool.stack_off = 2 * pool.page;
    pool.coro_size = desc.coro_size;
    pool.slot_bytes = align_up(pool.co_off + desc.coro_size, SLOT_ALIGN);
    pool.bytes = pool.slot_bytes * ICO_FIBER_POOL_SLOTS;
    return 0;
}

static int pool_reserve(uintptr_t at)
{
    void *m;
    if (pool_layout() != 0) {
        return -1;
    }
    m = ico_vm_reserve(at, pool.bytes, 0);
    if (m == NULL) {
        return -1;
    }
    if (pool.base != 0) {
        ico_vm_release((void *)pool.base, pool.bytes);
    }
    pool.base = (uintptr_t)m;
    pool.pinned = pool.base == (uintptr_t)ICO_FIBER_POOL_BASE;
    return 0;
}

/* The pool at the pinned base, or anywhere with the one line that says so. */
static int pool_ensure(void)
{
    if (pool.base != 0) {
        return 0;
    }
    if (pool_reserve((uintptr_t)ICO_FIBER_POOL_BASE) == 0) {
        return 0;
    }
    if (pool_reserve(0) != 0) {
        fprintf(stderr, "fiber: cannot reserve the pool (%lu bytes)\n", (unsigned long)pool.bytes);
        return -1;
    }
    fprintf(stderr, "fiber: pool reserved at %p (the pinned base was taken)\n", (void *)pool.base);
    return 0;
}

static uintptr_t slot_addr(int slot)
{
    return pool.base + (size_t)slot * pool.slot_bytes;
}

#if defined(_WIN32) && (defined(__x86_64__) || defined(_M_X64))
#define FIBER_TEB_WORDS 1

/* the running thread's TEB (gs:0x30, its own address), read directly as
   diag_os.c does; its stack words: NT_TIB StackBase (+0x08), StackLimit
   (+0x10) and DeallocationStack (+0x1478), the three minicoro's switch
   swaps */
static volatile uintptr_t *teb_word(size_t off)
{
    unsigned char *teb;

    __asm__ volatile("movq %%gs:0x30, %0" : "=r"(teb));
    return (volatile uintptr_t *)(teb + off);
}
#endif

#ifdef FIBER_TEB_WORDS
static unsigned long guard_limit_put_back;
#endif

unsigned long ico_fiber_guard_limit_put_back(void)
{
#ifdef FIBER_TEB_WORDS
    return guard_limit_put_back;
#else
    return 0;
#endif
}

/* Windows: the one-shot guard page ICO_FIBER_GUARD_BAND above a committed
   stack's bottom lo (fiber.h).  A failure leaves the stack as it was:
   an overflow then ends the process unreported, as before.

   Setting PAGE_GUARD also moves the CALLING thread's TEB StackLimit to the
   page above the new guard page (issue 251: a dump of v0.12.6 on Windows
   11 showed Main's StackLimit at thread #42's guard page + 0x1000, Main
   having made #42; StackBase and DeallocationStack were Main's own), the
   system taking it for the thread's own stack guard.  The caller is a game
   thread making another thread's stack (or the host making the first
   ones, or a load), so the limit then names another slot; minicoro's
   switch keeps it with the caller's context from then on.  An MSVC-built
   function with more than a page of locals (msvcrt's, D3D12.dll's) probes
   its stack with __chkstk, which touches every page from StackLimit down
   to its frame: from that limit its first touch is the other slot's guard
   page, an exception the fiber cannot survive (0x80000001).  So the three
   words are put back as they were before the call. */
static void guard_arm(uintptr_t lo)
{
#ifdef _WIN32
    DWORD old;
#ifdef FIBER_TEB_WORDS
    const uintptr_t base = *teb_word(0x08);
    const uintptr_t limit = *teb_word(0x10);
    const uintptr_t dealloc = *teb_word(0x1478);
    uintptr_t now_base;
    uintptr_t now_limit;
    uintptr_t now_dealloc;
#endif

    (void)VirtualProtect((void *)(lo + ICO_FIBER_GUARD_BAND), ico_vm_page_size(),
                         PAGE_READWRITE | PAGE_GUARD, &old);
#ifdef FIBER_TEB_WORDS
    now_base = *teb_word(0x08);
    now_limit = *teb_word(0x10);
    now_dealloc = *teb_word(0x1478);
    if (now_base != base || now_limit != limit || now_dealloc != dealloc) {
        *teb_word(0x08) = base;
        *teb_word(0x10) = limit;
        *teb_word(0x1478) = dealloc;
        if (guard_limit_put_back++ == 0) {
            fprintf(stderr,
                    "fiber: setting the guard page at 0x%llx moved this thread's stack words "
                    "(StackLimit 0x%llx to 0x%llx, StackBase 0x%llx to 0x%llx, "
                    "DeallocationStack 0x%llx to 0x%llx); put back, as on every guard page this "
                    "run (issue 251: a stack probe from the moved limit touched another game "
                    "thread's guard page); said once\n",
                    (unsigned long long)(lo + ICO_FIBER_GUARD_BAND), (unsigned long long)limit,
                    (unsigned long long)now_limit, (unsigned long long)base,
                    (unsigned long long)now_base, (unsigned long long)dealloc,
                    (unsigned long long)now_dealloc);
        }
    }
#endif
#else
    (void)lo;
#endif
}

int ico_fiber_guard_hit(uintptr_t addr)
{
#ifdef _WIN32
    void *lo;
    void *hi;

    return ico_fiber_current_stack(&lo, &hi) == 0 && addr >= (uintptr_t)lo &&
           addr < (uintptr_t)lo + ICO_FIBER_GUARD_BAND + ico_vm_page_size();
#else
    (void)addr;
    return 0;
#endif
}

int ico_fiber_guard_slot(uintptr_t addr)
{
#ifdef _WIN32
    int slot;
    uintptr_t lo;

    if (pool.base == 0 || pool.slot_bytes == 0 || addr < pool.base ||
        addr >= pool.base + pool.bytes) {
        return -1;
    }
    slot = (int)((addr - pool.base) / pool.slot_bytes);
    lo = slot_addr(slot) + pool.stack_off;
    if (!pool.used[slot] || addr < lo || addr >= lo + ICO_FIBER_GUARD_BAND + pool.page) {
        return -1;
    }
    return slot;
#else
    (void)addr;
    return -1;
#endif
}

int ico_fiber_slot_stack(int slot, uintptr_t *lo, uintptr_t *hi)
{
    IcoFiber *f = ico_fiber_in_slot(slot);
    mco_coro *co = f != NULL ? f->co : NULL;

    if (co == NULL || co->stack_base == NULL) {
        return -1;
    }
    *lo = (uintptr_t)co->stack_base;
    *hi = *lo + co->stack_size;
    return 0;
}

int ico_stack_walk(const void *context, uintptr_t lo, uintptr_t hi, uintptr_t *pcs, int max)
{
#if defined(_WIN32) && (defined(__x86_64__) || defined(_M_X64))
    /* ico_fiber_fault_unhandled's walk, the frames' addresses kept */
    CONTEXT c;
    int n = 0;

    if (context == NULL || max <= 0 || lo >= hi) {
        return 0;
    }
    memcpy(&c, context, sizeof c);
    while (n < max) {
        DWORD64 image = 0;
        PRUNTIME_FUNCTION fe;

        if (c.Rip == 0 || c.Rip == (DWORD64)0xdeaddeaddeaddeadull || c.Rsp < (DWORD64)lo ||
            c.Rsp + 8 > (DWORD64)hi) {
            break;
        }
        pcs[n++] = (uintptr_t)c.Rip;
        fe = RtlLookupFunctionEntry(c.Rip, &image, NULL);
        if (fe == NULL) {
            c.Rip = *(const DWORD64 *)(uintptr_t)c.Rsp;
            c.Rsp += 8;
        } else {
            PVOID data = NULL;
            DWORD64 frame = 0;

            (void)RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, fe, &c, &data, &frame, NULL);
        }
    }
    return n;
#else
    (void)context;
    (void)lo;
    (void)hi;
    (void)pcs;
    (void)max;
    return 0;
#endif
}

int ico_fiber_walk(const void *context, uintptr_t *pcs, int max)
{
    void *lo;
    void *hi;

    if (ico_fiber_current_stack(&lo, &hi) != 0) {
        return 0;
    }
    return ico_stack_walk(context, (uintptr_t)lo, (uintptr_t)hi, pcs, max);
}

#if defined(_WIN32) && (defined(__x86_64__) || defined(_M_X64))
/* A language handler that never takes an exception: MSVC's /GS cookie
   check (__GSHandlerCheck), the handler of most frames in an MSVC module
   (KERNELBASE's RaiseException, msvcrt, d3d11, d3d12, dxgi and the
   driver runtimes all carry it). Its whole body is
     sub rsp,28h; mov r8,[r9+38h]; mov rcx,rdx; mov rdx,r9;
     call <the cookie check>; mov eax,1; add rsp,28h; ret
   so it always answers ExceptionContinueSearch (1); the check it calls
   returns or ends the process on a broken cookie. It is matched as
   reached, directly or through up to two jump thunks (jmp rel32,
   jmp [rip+rel32]). Any other handler may take the exception. */
static int handler_never_takes(const unsigned char *p)
{
    static const unsigned char head[14] = {0x48, 0x83, 0xec, 0x28, 0x4d, 0x8b, 0x41,
                                           0x38, 0x48, 0x8b, 0xca, 0x49, 0x8b, 0xd1};
    static const unsigned char tail[10] = {0xb8, 0x01, 0x00, 0x00, 0x00,
                                           0x48, 0x83, 0xc4, 0x28, 0xc3};
    int hop;

    for (hop = 0; hop < 2 && p != NULL; hop++) {
        int32_t rel;

        if (p[0] == 0xe9) {
            memcpy(&rel, p + 1, sizeof rel);
            p = p + 5 + rel;
        } else if (p[0] == 0xff && p[1] == 0x25) {
            const unsigned char *slot;

            memcpy(&rel, p + 2, sizeof rel);
            slot = p + 6 + rel;
            memcpy(&p, slot, sizeof p);
        } else {
            break;
        }
    }
    return p != NULL && memcmp(p, head, sizeof head) == 0 && p[14] == 0xe8 &&
           memcmp(p + 19, tail, sizeof tail) == 0;
}
#endif

int ico_fiber_fault_unhandled(const void *context)
{
#if defined(_WIN32) && (defined(__x86_64__) || defined(_M_X64))
    /* the dispatcher's own walk (RtlDispatchException): from the faulting
       frame up, each frame unwound by its function's unwind data, a frame
       with none a leaf (its return address at the stack pointer); a
       frame with an exception handler may take the fault, so the answer
       is no.  The walk ends at minicoro's dummy return address or on
       leaving the stack: nothing on the way would. */
    CONTEXT c;
    void *lo;
    void *hi;
    int i;

    if (context == NULL || ico_fiber_current_stack(&lo, &hi) != 0) {
        return 0;
    }
    memcpy(&c, context, sizeof c);
    for (i = 0; i < 512; i++) {
        DWORD64 image = 0;
        PRUNTIME_FUNCTION fe;

        if (c.Rip == 0 || c.Rip == (DWORD64)0xdeaddeaddeaddeadull || c.Rsp < (DWORD64)lo ||
            c.Rsp + 8 > (DWORD64)hi) {
            return 1;
        }
        fe = RtlLookupFunctionEntry(c.Rip, &image, NULL);
        if (fe == NULL) {
            c.Rip = *(const DWORD64 *)(uintptr_t)c.Rsp;
            c.Rsp += 8;
        } else {
            PVOID data = NULL;
            DWORD64 frame = 0;

            PEXCEPTION_ROUTINE h =
                RtlVirtualUnwind(UNW_FLAG_EHANDLER, image, c.Rip, fe, &c, &data, &frame, NULL);

            if (h != NULL && !handler_never_takes((const unsigned char *)(uintptr_t)h)) {
                return 0;
            }
        }
    }
    return 0; /* deeper than any game thread's chain: not judged */
#else
    (void)context;
    return 0;
#endif
}

/* allocator_data: the slot's address. Commits the header page and the
   stack; the guard page between them stays no-access. */
static void *slot_alloc(size_t size, void *allocator_data)
{
    uintptr_t s = (uintptr_t)allocator_data;
    size_t stack_bytes = align_up(size - (pool.stack_off - pool.co_off), pool.page);
    if (size != pool.coro_size || ico_vm_commit((void *)s, pool.page) != 0) {
        return NULL;
    }
    if (ico_vm_commit((void *)(s + pool.stack_off), stack_bytes) != 0) {
        ico_vm_decommit((void *)s, pool.page);
        return NULL;
    }
    guard_arm(s + pool.stack_off);
    return (void *)(s + pool.co_off);
}

/* Drops a slot's pages and frees it. */
static void slot_release(int slot)
{
    uintptr_t s = slot_addr(slot);
#ifdef ICO_FIBER_ASAN
    /* frames left on a dropped fiber's stack keep their redzones */
    __asan_unpoison_memory_region((void *)s, pool.slot_bytes);
#endif
    ico_vm_decommit((void *)s, pool.slot_bytes);
    if (pool.used[slot]) {
        pool.used[slot] = 0;
        pool.live--;
    }
}

static void slot_dealloc(void *ptr, size_t size, void *allocator_data)
{
    uintptr_t s = (uintptr_t)allocator_data;
    (void)ptr;
    (void)size;
    slot_release((int)((s - pool.base) / pool.slot_bytes));
}

/* A host fiber has its own header, one-page guard, and committed stack. */
static void *host_alloc(size_t size, void *allocator_data)
{
    HostFiber *host = allocator_data;
    size_t page = ico_vm_page_size();
    size_t head;
    size_t bytes;
    void *base;

    if (size < ICO_FIBER_HOST_STACK_SIZE + page + 16) {
        return NULL;
    }
    head = size - ICO_FIBER_HOST_STACK_SIZE - page - 16;
    if (head > page) {
        return NULL;
    }
    bytes = align_up(size + page, page);
    base = ico_vm_reserve(0, bytes, 0);
    if (base == NULL) {
        return NULL;
    }
    if (ico_vm_commit(base, page) != 0 ||
        ico_vm_commit((char *)base + 2 * page, align_up(ICO_FIBER_HOST_STACK_SIZE + 16, page)) !=
            0) {
        ico_vm_release(base, bytes);
        return NULL;
    }
    guard_arm((uintptr_t)base + 2 * page);
    host->reservation = base;
    host->reservation_bytes = bytes;
    return (char *)base + page - head;
}

static void host_dealloc(void *ptr, size_t size, void *allocator_data)
{
    HostFiber *host = allocator_data;
    (void)ptr;
    (void)size;
#ifdef ICO_FIBER_ASAN
    __asan_unpoison_memory_region(host->reservation, host->reservation_bytes);
#endif
    ico_vm_release(host->reservation, host->reservation_bytes);
    host->reservation = NULL;
    host->reservation_bytes = 0;
}

static int slot_ok(int slot)
{
    return slot >= 0 && slot < ICO_FIBER_POOL_SLOTS;
}

/* --- Fibers ----------------------------------------------------------------- */

static void fiber_main(mco_coro *co)
{
    IcoFiber *f = (IcoFiber *)mco_get_user_data(co);
    f->fn(f->arg);
}

IcoFiber *ico_fiber_create_in_slot(int slot, void (*fn)(void *arg), void *arg)
{
    IcoFiber *f;
    mco_coro *co;
    mco_desc desc;
    mco_result res;
    uintptr_t s;

    if (pool_ensure() != 0) {
        return NULL;
    }
    if (!slot_ok(slot) || pool.used[slot]) {
        fprintf(stderr, "fiber: slot %d is %s\n", slot, slot_ok(slot) ? "in use" : "out of range");
        return NULL;
    }
    s = slot_addr(slot);
    f = (IcoFiber *)s;
    desc = pool_desc();
    desc.user_data = f;
    desc.allocator_data = (void *)s;
    pool.used[slot] = 1;
    pool.live++;
    res = mco_create(&co, &desc);
    if (res != MCO_SUCCESS) {
        fprintf(stderr, "fiber: mco_create: %s\n", mco_result_description(res));
        if (pool.used[slot]) { /* the allocation failed: nothing to give back */
            pool.used[slot] = 0;
            pool.live--;
        }
        return NULL;
    }
    f->co = co;
    f->fn = fn;
    f->arg = arg;
    f->slot = slot;
    return f;
}

IcoFiber *ico_fiber_create(void (*fn)(void *arg), void *arg, size_t stack_size)
{
    int slot;
    if (stack_size > ICO_FIBER_STACK_SIZE) {
        fprintf(stderr, "fiber: a %lu-byte stack is larger than the pool's\n",
                (unsigned long)stack_size);
        return NULL;
    }
    if (pool_ensure() != 0) {
        return NULL;
    }
    /* from the top: the scheduler takes slot N for thread N, from 1 up */
    for (slot = ICO_FIBER_POOL_SLOTS - 1; slot >= 0; slot--) {
        if (!pool.used[slot]) {
            return ico_fiber_create_in_slot(slot, fn, arg);
        }
    }
    fprintf(stderr, "fiber: all %d slots are in use\n", ICO_FIBER_POOL_SLOTS);
    return NULL;
}

IcoFiber *ico_fiber_create_host(void (*fn)(void *arg), void *arg)
{
    HostFiber *host = calloc(1, sizeof *host);
    mco_desc desc;
    mco_result res;
    size_t page = ico_vm_page_size();

    if (host == NULL) {
        return NULL;
    }
    desc = mco_desc_init(fiber_main, ICO_FIBER_HOST_STACK_SIZE);
    desc.coro_size += page - MCO_DEFAULT_STORAGE_SIZE;
    desc.storage_size = page;
    desc.alloc_cb = host_alloc;
    desc.dealloc_cb = host_dealloc;
    desc.user_data = &host->fiber;
    desc.allocator_data = host;
    host->fiber.fn = fn;
    host->fiber.arg = arg;
    host->fiber.slot = -1;
    res = mco_create(&host->fiber.co, &desc);
    if (res != MCO_SUCCESS) {
        fprintf(stderr, "fiber: host mco_create: %s\n", mco_result_description(res));
        free(host);
        return NULL;
    }
    return &host->fiber;
}

int ico_fiber_resume(IcoFiber *f)
{
    mco_result res = mco_resume(f->co);
    if (res != MCO_SUCCESS) {
        fprintf(stderr, "fiber: mco_resume: %s\n", mco_result_description(res));
        return -1;
    }
    return 0;
}

void ico_fiber_yield(void)
{
    mco_coro *co = mco_running();
    mco_result res;
    if (co == NULL) {
        fprintf(stderr, "fiber: yield outside a fiber\n");
        ico_diag_set_failure("fiber: yield outside a fiber");
        abort();
    }
    res = mco_yield(co);
    if (res != MCO_SUCCESS) {
        /* MCO_STACK_OVERFLOW: the stack pointer left the fiber's stack */
        fprintf(stderr, "fiber: mco_yield: %s\n", mco_result_description(res));
        ico_diag_set_failure("fiber: mco_yield: %s", mco_result_description(res));
        abort();
    }
}

void ico_fiber_destroy(IcoFiber *f)
{
    int host;
    if (f == NULL) {
        return;
    }
    host = f->slot == -1;
    /* the slot (and f with it) is decommitted by slot_dealloc */
    if (mco_destroy(f->co) != MCO_SUCCESS) {
        fprintf(stderr, "fiber: destroying a running fiber\n");
        abort();
    }
    if (host) {
        free((HostFiber *)f);
    }
}

int ico_fiber_finished(IcoFiber *f)
{
    return mco_status(f->co) == MCO_DEAD;
}

IcoFiber *ico_fiber_current(void)
{
    mco_coro *co = mco_running();
    return co != NULL ? (IcoFiber *)mco_get_user_data(co) : NULL;
}

const char *ico_fiber_backend(void)
{
#if defined(MCO_USE_ASM)
    return "asm";
#else
    return "ucontext";
#endif
}

int ico_fiber_has_guard_page(void)
{
    return 1;
}

int ico_fiber_current_stack(void **lo, void **hi)
{
    mco_coro *co = mco_running();
    if (co == NULL || co->stack_base == NULL || co->stack_size == 0) {
        return -1;
    }
    *lo = co->stack_base;
    *hi = (char *)co->stack_base + co->stack_size;
    return 0;
}

/* --- The pool's API ---------------------------------------------------------- */

int ico_fiber_pool_init_at(void *base_or_NULL)
{
    if (pool.live != 0) {
        fprintf(stderr, "fiber: the pool cannot move while %d slot(s) are in use\n", pool.live);
        return -1;
    }
    return pool_reserve((uintptr_t)base_or_NULL);
}

void *ico_fiber_pool_base(void)
{
    return pool_ensure() == 0 ? (void *)pool.base : NULL;
}

size_t ico_fiber_pool_slot_bytes(void)
{
    return pool_layout() == 0 ? pool.slot_bytes : 0;
}

int ico_fiber_pool_pinned(void)
{
    return pool.base != 0 && pool.pinned;
}

IcoFiber *ico_fiber_in_slot(int slot)
{
    if (pool.base == 0 || !slot_ok(slot) || !pool.used[slot]) {
        return NULL;
    }
    return (IcoFiber *)slot_addr(slot);
}

int ico_fiber_slot(const IcoFiber *f)
{
    return f->slot;
}

/* --- Save states --------------------------------------------------------------- */

#ifdef ICO_FIBER_STATES

static uintptr_t ctx_sp(const _mco_ctxbuf *c)
{
#if defined(__aarch64__)
    return (uintptr_t)c->sp;
#else
    return (uintptr_t)c->rsp;
#endif
}

/* The conservative scan's step on one pointer-sized word (the saving
   process's thread pointer and stack guard included: a protected frame
   keeps the thread pointer in a callee-saved register across the switch,
   x20 in ico_fiber_yield on Android, and the guard in its stack slot). */
static void scan_word(void **p, const IcoStateReloc *r)
{
    uint64_t w = (uint64_t)(uintptr_t)*p;
    if (ico_state_reloc_word_at(r, &w, (uint64_t)(uintptr_t)p)) {
        *p = (void *)(uintptr_t)w;
    }
}

/* A typed word (ico_state_reloc_typed); *bad set when it is not one. */
static void typed_word(void **p, const IcoStateReloc *r, int which, int *bad)
{
    uint64_t w = (uint64_t)(uintptr_t)*p;
    if (ico_state_reloc_typed(r, which, &w) != 0) {
        *bad = 1;
        return;
    }
    *p = (void *)(uintptr_t)w;
}

/* A pointer minicoro or this file set for the slot: the old value moved by
   the POOL delta must be the value for the slot now. */
static void expect_pool(void **p, uintptr_t now, int64_t pool_delta, int *bad)
{
    if ((uintptr_t)*p + (uintptr_t)pool_delta != now) {
        *bad = 1;
    }
    *p = (void *)now;
}

/* The same for a function of this file: moved by the MODULE delta (or,
   for another build's state, translated), the old value must be the
   function now. */
static void expect_module(uintptr_t old, uintptr_t now, const IcoStateReloc *r, int *bad)
{
    uint64_t w = (uint64_t)old;

    if (ico_state_reloc_typed(r, ICO_RELOC_MODULE, &w) != 0 || w != (uint64_t)now) {
        *bad = 1;
    }
}

/* The switch context's typed words and the callee-saved registers' scan.
   Stack words must land inside [lo, hi] of the slot's stack. */
static void fix_ctxbuf(_mco_ctxbuf *c, uintptr_t lo, uintptr_t hi, const IcoStateReloc *r, int *bad)
{
#if defined(__aarch64__)
    int i;
    for (i = 0; i < 11; i++) { /* x19-x29 (x29 is the frame pointer) */
        scan_word(&c->x[i], r);
    }
    typed_word(&c->x[11], r, ICO_RELOC_MODULE, bad); /* x30, the return address */
    typed_word(&c->lr, r, ICO_RELOC_MODULE, bad);
    typed_word(&c->sp, r, ICO_RELOC_POOL, bad);
    /* d8-d15: never */
#else
    typed_word(&c->rip, r, ICO_RELOC_MODULE, bad);
    typed_word(&c->rsp, r, ICO_RELOC_POOL, bad);
    /* rbp is only a frame pointer when the code keeps one: scanned like
       the other callee-saved registers, which moves a stack address by the
       POOL delta all the same */
    scan_word(&c->rbp, r);
    scan_word(&c->rbx, r);
    scan_word(&c->r12, r);
    scan_word(&c->r13, r);
    scan_word(&c->r14, r);
    scan_word(&c->r15, r);
#ifdef _WIN32
    scan_word(&c->rdi, r);
    scan_word(&c->rsi, r);
    /* the TEB words the switch swaps (NT_TIB StackBase, StackLimit and
       DeallocationStack) are the slot's stack; FiberData is the fiber's
       own (0) */
    typed_word(&c->stack_base, r, ICO_RELOC_POOL, bad);
    typed_word(&c->stack_limit, r, ICO_RELOC_POOL, bad);
    typed_word(&c->dealloc_stack, r, ICO_RELOC_POOL, bad);
    scan_word(&c->fiber_storage, r);
    /* a v0.12.6 state's limit may name another slot's stack (guard_arm,
       issue 251): the slot's own bottom, as a new fiber starts with */
    if ((uintptr_t)c->stack_limit < lo || (uintptr_t)c->stack_limit > hi) {
        c->stack_limit = (void *)lo;
    }
    if ((uintptr_t)c->stack_base < lo || (uintptr_t)c->stack_base > hi ||
        (uintptr_t)c->dealloc_stack < lo || (uintptr_t)c->dealloc_stack > hi) {
        *bad = 1;
    }
    /* xmm6-xmm15: never */
#endif
#endif
    if (ctx_sp(c) < lo || ctx_sp(c) > hi) {
        *bad = 1;
    }
}

/* Windows: the lowest address at or above lo in the stack's bottom (its
   band and the guard page, fiber.h) that is not a guard page now, so a
   read from there up trips none (the save's lowest_used). */
static uintptr_t past_guard(uintptr_t lo)
{
#ifdef _WIN32
    const size_t page = ico_vm_page_size();
    uintptr_t a;
    uintptr_t from = lo;

    for (a = lo; a <= lo + ICO_FIBER_GUARD_BAND; a += page) {
        MEMORY_BASIC_INFORMATION mbi;

        if (VirtualQuery((LPCVOID)a, &mbi, sizeof mbi) != 0 && (mbi.Protect & PAGE_GUARD)) {
            from = a + page;
        }
    }
    return from;
#else
    return lo;
#endif
}

/* The lowest address in [lo, from) from which the stack holds a nonzero
   word, or from.  A slot's stack is committed zeroed and a restore commits
   it zeroed again, so the bytes below that address need no saving: what a
   save holds from there up is the stack exactly, the dead frames under the
   stack pointer included (the game reads them when it reads a local it
   never set: a save that dropped them made a load's later frames differ
   from the saved run's).  Read word by word, not through the sanitizer's
   checks: dead frames may keep a redzone's poison. */
#ifdef ICO_FIBER_ASAN
__attribute__((no_sanitize_address))
#endif
static uintptr_t lowest_used(uintptr_t lo, uintptr_t from)
{
    const volatile uint64_t *w = (const volatile uint64_t *)((lo + 7u) & ~(uintptr_t)7u);

    while ((uintptr_t)(w + 1) <= from && *w == 0) {
        w++;
    }
    return (uintptr_t)w < from ? (uintptr_t)w : from;
}

int ico_fiber_slot_save(int slot, IcoFiberImage *out)
{
    uintptr_t s;
    uintptr_t lo;
    uintptr_t hi;
    uintptr_t sp;
    uintptr_t from;
    uintptr_t low;
    IcoFiber *f;
    mco_coro *co;
    _mco_context *cx;

    memset(out, 0, sizeof *out);
    if (pool.base == 0 || !slot_ok(slot) || !pool.used[slot]) {
        return -1;
    }
    s = slot_addr(slot);
    f = (IcoFiber *)s;
    co = f->co;
    if ((uintptr_t)co != s + pool.co_off || co == mco_running() || co->state != MCO_SUSPENDED ||
        co->prev_co != NULL) {
        return -1;
    }
    cx = (_mco_context *)co->context;
    lo = s + pool.stack_off;
    hi = lo + co->stack_size;
    sp = ctx_sp(&cx->ctx);
    if (sp < lo || sp > hi) {
        return -1;
    }
    /* from the stack pointer less the System V red zone, and below it down
       to the deepest word the stack ever held (lowest_used) */
    from = sp - lo >= ICO_STATE_RED_ZONE ? sp - ICO_STATE_RED_ZONE : lo;
    /* Windows: never through a guard page (fiber.h ICO_FIBER_GUARD_BAND):
       the bytes under it were never written */
    low = past_guard(lo);
    from = lowest_used(low < from ? low : from, from);
    from &= ~(uintptr_t)15;
    out->slot_base = (uint64_t)s;
    out->slot = (uint32_t)slot;
    out->ctrl_bytes = (uint32_t)pool.page;
    out->stack_off = (uint32_t)(from - s);
    out->stack_bytes = (uint32_t)(hi - from);
    out->ctrl = (const void *)s;
    out->stack = (const void *)from;
    return 0;
}

uint64_t ico_fiber_image_sp(const IcoFiberImage *img)
{
    const _mco_context *cx;

    if (pool.base == 0 || img->ctrl == NULL || img->ctrl_bytes != pool.page ||
        pool.ctx_off + sizeof *cx > img->ctrl_bytes) {
        return 0;
    }
    cx = (const _mco_context *)((const unsigned char *)img->ctrl + pool.ctx_off);
    return (uint64_t)ctx_sp(&cx->ctx);
}

int ico_fiber_image_rewritten(const IcoFiberImage *img, size_t *off, size_t *n)
{
    *off = 0;
    *n = 0;
    if (pool.base == 0 || img->ctrl == NULL || img->ctrl_bytes != pool.page ||
        pool.ctx_off + sizeof(_mco_context) > img->ctrl_bytes) {
        return -1;
    }
    *off = pool.ctx_off + offsetof(_mco_context, back_ctx);
    *n = sizeof(((_mco_context *)0)->back_ctx);
    return 0;
}

#ifndef __ANDROID__
/* Read word by word, not through the sanitizer's checks (lowest_used). */
#ifdef ICO_FIBER_ASAN
__attribute__((no_sanitize_address))
#endif
int ico_fiber_guard_find(const IcoFiberImage *saved, int n, uint64_t guard_now, uint64_t *old)
{
    struct {
        uint64_t w;
        int slots, last;
    } seen[64];

    int n_seen = 0, best = -1, next = 0, i, j;

    *old = 0;
    if (guard_now == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        const IcoFiberImage *in = &saved[i];
        const uint64_t saved_sp = ico_fiber_image_sp(in);
        IcoFiberImage live;
        uint64_t off, end;

        if (saved_sp < in->slot_base || ico_fiber_slot_save((int)in->slot, &live) != 0) {
            continue;
        }
        /* the live frames of both, as offsets in the slot */
        off = ico_fiber_image_sp(&live) - live.slot_base;
        if (saved_sp - in->slot_base > off) {
            off = saved_sp - in->slot_base;
        }
        off = (off + 7u) & ~(uint64_t)7u;
        end = (uint64_t)in->stack_off + in->stack_bytes;
        if (off < in->stack_off || off < live.stack_off ||
            end != (uint64_t)live.stack_off + live.stack_bytes) {
            continue;
        }
        for (; off + 8 <= end; off += 8) {
            const char *lp = (const char *)live.stack + (off - live.stack_off);
            const char *sp = (const char *)in->stack + (off - in->stack_off);
            const uint64_t w = *(const volatile uint64_t *)(const void *)sp;

            if (*(const volatile uint64_t *)(const void *)lp != guard_now || (w >> 48) == 0) {
                continue;
            }
            for (j = 0; j < n_seen && seen[j].w != w; j++) {}
            if (j == n_seen) {
                if (n_seen == (int)(sizeof seen / sizeof seen[0])) {
                    continue;
                }
                seen[n_seen].w = w;
                seen[n_seen].slots = 0;
                seen[n_seen++].last = -1;
            }
            if (seen[j].last != i) {
                seen[j].last = i;
                seen[j].slots++;
            }
        }
    }
    for (j = 0; j < n_seen; j++) {
        if (best < 0 || seen[j].slots > seen[best].slots) {
            next = best < 0 ? 0 : seen[best].slots;
            best = j;
        } else if (seen[j].slots > next) {
            next = seen[j].slots;
        }
    }
    if (best < 0 || seen[best].slots < ICO_FIBER_GUARD_SLOTS || seen[best].slots < 2 * next) {
        return 0;
    }
    *old = seen[best].w;
    return seen[best].slots;
}
#endif

#if defined(__aarch64__)
_Static_assert(sizeof(_mco_ctxbuf) == ICO_FIBER_IMAGE_REGS_BYTES,
               "fiber.h's register area is minicoro's arm64 _mco_ctxbuf");
#endif

int ico_fiber_image_regs(const IcoFiberImage *img, size_t *off)
{
    *off = 0;
#if defined(__aarch64__)
    if (pool.base == 0 || img->ctrl == NULL || img->ctrl_bytes != pool.page ||
        pool.ctx_off + sizeof(_mco_context) > img->ctrl_bytes) {
        return -1;
    }
    *off = pool.ctx_off + offsetof(_mco_context, ctx);
    return 0;
#else
    (void)img;
    return -1;
#endif
}

/* a word of the restored slot at offset off: inside its control page or
   its saved stack, 8-aligned */
static uint64_t *slot_word(uintptr_t s, const IcoFiberImage *in, uint64_t off)
{
    if ((off & 7u) != 0 ||
        !(off + 8 <= in->ctrl_bytes ||
          (off >= in->stack_off && off + 8 <= (uint64_t)in->stack_off + in->stack_bytes))) {
        return NULL;
    }
    return (uint64_t *)(s + (uintptr_t)off);
}

int ico_fiber_slot_restore(int slot, const IcoFiberImage *in, const IcoStateReloc *r0)
{
    /* another build's translation with per-fiber points: this slot's
       (state_reloc.h IcoStateXlate.fiber) */
    IcoStateReloc rs = *r0;
    IcoStateXlate xs;
    const IcoStateReloc *r = &rs;
    const IcoStateRange *pr = &r0->range[ICO_RELOC_POOL];
    uintptr_t s;
    uintptr_t lo;
    uintptr_t hi;
    int64_t pool_delta;
    IcoFiber *f;
    mco_coro *co;
    _mco_context *cx;
    uint64_t *w;
    uint64_t *end;
    void *p;
    int bad = 0;
    /* a cross-build load's misses by place (state_reloc.h IcoStateMiss) */
    IcoStateMiss *miss = r0->xlate != NULL ? r0->xlate->miss : NULL;
    /* the slot's words with values of their own (state_reloc.h IcoStatePlace) */
    const IcoStatePlace *pl = NULL;
    size_t npl = 0, k;

    if (pool_ensure() != 0 || !slot_ok(slot) || pool.used[slot] || in->slot != (uint32_t)slot) {
        return -1;
    }
    if (r0->xlate != NULL && r0->xlate->n_fiber > 0) {
        xs = *r0->xlate;
        xs.fiber = slot + 1;
        rs.xlate = &xs;
        if (xs.fiber_place != NULL && (size_t)slot < xs.n_fiber) {
            pl = xs.fiber_place[slot];
            npl = pl != NULL ? xs.fiber_n_place[slot] : 0;
        }
    }
    s = slot_addr(slot);
    lo = s + pool.stack_off;
    hi = lo + ICO_FIBER_STACK_SIZE;
    pool_delta = (int64_t)(s - (uintptr_t)in->slot_base);
    /* this build's layout, and r's POOL range the one the slot came from */
    if (in->ctrl_bytes != pool.page || in->stack_off < pool.stack_off ||
        (in->stack_off & 15) != 0 ||
        (size_t)in->stack_off + in->stack_bytes != pool.stack_off + ICO_FIBER_STACK_SIZE ||
        pr->delta != pool_delta || in->slot_base < pr->lo || in->slot_base >= pr->hi) {
        fprintf(stderr, "fiber: slot %d: the saved image does not fit this pool\n", slot);
        return -1;
    }
    if (ico_vm_commit((void *)s, pool.page) != 0 ||
        ico_vm_commit((void *)lo, align_up(ICO_FIBER_STACK_SIZE + 16, pool.page)) != 0) {
        ico_vm_decommit((void *)s, pool.slot_bytes);
        return -1;
    }
    pool.used[slot] = 1;
    pool.live++;
    memcpy((void *)s, in->ctrl, in->ctrl_bytes);
    memcpy((void *)(s + in->stack_off), in->stack, in->stack_bytes);
    /* each place holds its old word; 0 there until the scan is done (0 is
       no address: the scan leaves it) */
    for (k = 0; k < npl; k++) {
        uint64_t *pw = slot_word(s, in, pl[k].off);

        if (pw == NULL || *pw != pl[k].old) {
            bad = 1;
        } else {
            *pw = 0;
        }
    }

    /* IcoFiber */
    f = (IcoFiber *)s;
    co = (mco_coro *)(s + pool.co_off);
    cx = (_mco_context *)(s + pool.ctx_off);
    p = f->co;
    expect_pool(&p, (uintptr_t)co, pool_delta, &bad);
    f->co = co;
    p = (void *)(uintptr_t)f->fn;
    typed_word(&p, r, ICO_RELOC_MODULE, &bad);
    f->fn = (void (*)(void *))(uintptr_t)p;
    ico_state_miss_at(miss, "control page", (uint64_t)s, slot + 1, 0);
    scan_word(&f->arg, r);
    if (f->slot != slot) {
        bad = 1;
    }
    /* mco_coro: a suspended coroutine of this pool's shape */
    if (co->state != MCO_SUSPENDED || co->prev_co != NULL || co->magic_number != MCO_MAGIC_NUMBER ||
        co->coro_size != pool.coro_size || co->stack_size != ICO_FIBER_STACK_SIZE ||
        co->storage_size != pool.page) {
        bad = 1;
    }
    expect_pool(&co->context, (uintptr_t)cx, pool_delta, &bad);
    expect_pool(&co->stack_base, lo, pool_delta, &bad);
    p = co->storage;
    expect_pool(&p, s + pool.page, pool_delta, &bad);
    co->storage = (unsigned char *)p;
    expect_pool(&co->user_data, s, pool_delta, &bad);
    expect_pool(&co->allocator_data, s, pool_delta, &bad);
    expect_module((uintptr_t)co->func, (uintptr_t)fiber_main, r, &bad);
    co->func = fiber_main;
    expect_module((uintptr_t)co->dealloc_cb, (uintptr_t)slot_dealloc, r, &bad);
    co->dealloc_cb = slot_dealloc;
    /* the sanitizers' per-coroutine handles belong to the saving process */
    co->asan_prev_stack = NULL;
    co->tsan_prev_fiber = NULL;
#ifdef _MCO_USE_TSAN
    co->tsan_fiber = __tsan_create_fiber(0);
#else
    co->tsan_fiber = NULL;
#endif
    /* the switch context; back_ctx is written by the next resume */
    ico_state_miss_at(miss, "saved registers", (uint64_t)(uintptr_t)&cx->ctx, slot + 1, 0);
    fix_ctxbuf(&cx->ctx, lo, hi, r, &bad);
    memset(&cx->back_ctx, 0, sizeof cx->back_ctx);
    if (ctx_sp(&cx->ctx) < s + in->stack_off) {
        bad = 1; /* the stack pointer below the saved bytes */
    }
    /* the stack: below the stack pointer less the red zone dead frames,
       split where the save's soft scan splits them (state_host.c
       xb_scan_stack, the same function) */
    ico_state_miss_at(miss, "stack", (uint64_t)ctx_sp(&cx->ctx), slot + 1, 1);
    if (miss != NULL) {
        miss->dead_lo = (uint64_t)(s + in->stack_off);
        miss->dead_hi = miss->dead_lo + ico_state_stack_dead_bytes(miss->dead_lo, in->stack_bytes,
                                                                   (uint64_t)ctx_sp(&cx->ctx));
    }
    w = (uint64_t *)(s + in->stack_off);
    end = (uint64_t *)hi;
    for (; w < end; w++) {
        ico_state_reloc_word(r, w);
    }
    ico_state_miss_at(miss, NULL, 0, 0, 0);
    for (k = 0; k < npl && !bad; k++) {
        *slot_word(s, in, pl[k].off) = pl[k].now;
    }
    if (bad) {
        fprintf(stderr, "fiber: slot %d: the saved control block failed its checks\n", slot);
        slot_release(slot);
        return -1;
    }
    /* the commit above left the stack's bottom without its guard page */
    guard_arm(lo);
    return 0;
}

#else

int ico_fiber_image_regs(const IcoFiberImage *img, size_t *off)
{
    (void)img;
    *off = 0;
    return -1;
}

uint64_t ico_fiber_image_sp(const IcoFiberImage *img)
{
    (void)img;
    return 0;
}

int ico_fiber_image_rewritten(const IcoFiberImage *img, size_t *off, size_t *n)
{
    (void)img;
    *off = 0;
    *n = 0;
    return -1;
}

int ico_fiber_slot_save(int slot, IcoFiberImage *out)
{
    (void)slot;
    memset(out, 0, sizeof *out);
    return -1;
}

int ico_fiber_slot_restore(int slot, const IcoFiberImage *in, const IcoStateReloc *r)
{
    (void)slot;
    (void)in;
    (void)r;
    return -1;
}

int ico_fiber_guard_find(const IcoFiberImage *saved, int n, uint64_t guard_now, uint64_t *old)
{
    (void)saved;
    (void)n;
    (void)guard_now;
    *old = 0;
    return 0;
}

#endif

void ico_fiber_slot_discard(int slot)
{
    IcoFiber *f = ico_fiber_in_slot(slot);
    if (f == NULL) {
        return;
    }
    if (mco_running() == (mco_coro *)(slot_addr(slot) + pool.co_off)) {
        fprintf(stderr, "fiber: discarding the running fiber\n");
        ico_diag_set_failure("fiber: discarding the running fiber");
        abort();
    }
    slot_release(slot);
}
