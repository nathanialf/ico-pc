/* rhi_patience.c: how long an OpenGL driver's call may take (rhi_patience.h). */
#include "rhi_patience.h"

#define SECOND 1000000000ull

static uint64_t s_longest;
static uint64_t s_call; /* odd: in progress */
static uint32_t s_quick;
static bool s_late;

uint64_t rhi_patience_rule(uint64_t hangNs, bool late, uint64_t longestNs)
{
    if (hangNs == 0) {
        return 0;
    }
    const uint64_t least = late ? hangNs * RHI_PATIENCE_LIMITS : hangNs;
    if (longestNs <= hangNs) {
        return least;
    }
    const uint64_t most = least > RHI_PATIENCE_MOST_NS ? least : RHI_PATIENCE_MOST_NS;
    if (longestNs > most / RHI_PATIENCE_LIMITS) {
        return most;
    }
    const uint64_t paced = longestNs * RHI_PATIENCE_LIMITS;
    return paced > least ? paced : least;
}

uint64_t rhi_patience_longest(void)
{
    return __atomic_load_n(&s_longest, __ATOMIC_ACQUIRE);
}

bool rhi_patience_late(void)
{
    return __atomic_load_n(&s_late, __ATOMIC_ACQUIRE);
}

uint64_t rhi_patience_ns(uint64_t hangNs)
{
    return rhi_patience_rule(hangNs, rhi_patience_late(), rhi_patience_longest());
}

bool rhi_patience_alive(uint64_t hangNs)
{
    return rhi_patience_late() || (hangNs != 0 && rhi_patience_longest() > hangNs);
}

void rhi_patience_note(uint64_t ns)
{
    uint64_t was = rhi_patience_longest();
    while (ns > was && !__atomic_compare_exchange_n(&s_longest, &was, ns, false, __ATOMIC_ACQ_REL,
                                                    __ATOMIC_ACQUIRE)) {}
    if (ns >= SECOND) {
        __atomic_store_n(&s_quick, 0u, __ATOMIC_RELEASE);
    }
}

void rhi_patience_forget(void)
{
    __atomic_store_n(&s_longest, 0u, __ATOMIC_RELEASE);
    __atomic_store_n(&s_quick, 0u, __ATOMIC_RELEASE);
}

void rhi_patience_device(bool late)
{
    __atomic_store_n(&s_late, late, __ATOMIC_RELEASE);
    rhi_patience_forget();
}

void rhi_patience_picture(uint64_t ns)
{
    if (ns >= SECOND) {
        __atomic_store_n(&s_quick, 0u, __ATOMIC_RELEASE);
    } else if (__atomic_add_fetch(&s_quick, 1u, __ATOMIC_ACQ_REL) >= RHI_PATIENCE_QUICK) {
        rhi_patience_forget();
    }
}

static void (*s_onCall)(const char *what);

void rhi_patience_on_call(void (*fn)(const char *what))
{
    s_onCall = fn;
}

void rhi_patience_call_begin(const char *what)
{
    if (s_onCall) {
        s_onCall(what);
    }
    (void)__atomic_or_fetch(&s_call, 1u, __ATOMIC_ACQ_REL);
}

void rhi_patience_call_end(void)
{
    const uint64_t c = __atomic_load_n(&s_call, __ATOMIC_ACQUIRE);
    if (c & 1u) {
        __atomic_store_n(&s_call, c + 1u, __ATOMIC_RELEASE);
        if (s_onCall) {
            s_onCall(0);
        }
    }
}

uint64_t rhi_patience_call(void)
{
    const uint64_t c = __atomic_load_n(&s_call, __ATOMIC_ACQUIRE);
    return c & 1u ? c : 0u;
}

/* one thread records at a time: no read-modify-write is needed */
static uint64_t s_returns;

void rhi_patience_returned(void)
{
    __atomic_store_n(&s_returns, __atomic_load_n(&s_returns, __ATOMIC_RELAXED) + 1u,
                     __ATOMIC_RELAXED);
}

uint64_t rhi_patience_returns(void)
{
    return __atomic_load_n(&s_returns, __ATOMIC_RELAXED);
}
