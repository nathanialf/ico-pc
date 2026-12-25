/* rd_check_kept.c: a check's verdict kept within one run (rd_check_kept.h). */
#include "rd_check_kept.h"

#include <string.h>

#include "rd_change_plan.h"
#include "rd_flat_hw.h"
#include "rd_internal.h"
#include "rd_start_checks.h"

typedef struct Kept {
    uint64_t key;  /* the check, the sizes, the settings and the digest */
    uint64_t size; /* the targets' sizes and scales alone */
    uint64_t set;  /* the sizes and the settings */
    uint32_t age;  /* 0: a free slot */
    int check;
    bool ok;
    bool any;  /* holds at every level of the second-source guard ... */
    int level; /* ... else at this one */
    uint8_t bytes[RD_KEPT_BYTES];
} Kept;

static Kept s_kept[RD_KEPT_SLOTS];
static uint32_t s_age;

/* the check running (rd__kept_begin), and what it told of its state */
static struct {
    int check; /* -1 none */
    bool taken;
    bool fresh;   /* the start's: runs whatever is kept, and is kept */
    bool decided; /* "not run", and it could not be otherwise at this size */
    bool drop;    /* what it left is not to be kept */
    int parts;
    RdKeptPart part[RD_KEPT_PARTS];
    uint64_t key, size, set;
} s_cur = {.check = -1};

static uint64_t fold(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    return h;
}

/* the targets' sizes and scales */
static uint64_t sizeNow(void)
{
    static const RdTargetId kT[] = {RD_TARGET_SCENE, RD_TARGET_DISPLAY, RD_TARGET_AA0,
                                    RD_TARGET_WORK0, RD_TARGET_WORK2};
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < sizeof(kT) / sizeof(kT[0]); i++) {
        const RdTargetRec *t = rd__target_rec(rd_target(kT[i]).id);
        if (t != NULL) {
            const uint32_t u[4] = {t->w, t->h, t->tw, t->th};
            const float f[3] = {t->sx, t->sy, (float)t->ox};
            h = fold(h, u, sizeof(u));
            h = fold(h, f, sizeof(f));
        }
    }
    return h;
}

/* and the settings a check's frame is drawn under */
static uint64_t setOf(uint64_t h)
{
    const uint32_t s[6] = {(uint32_t)g_rd.settings.preset,
                           (uint32_t)g_rd.filterUpgrade,
                           rd__shadow_disc_step(),
                           g_rd.noDual ? 1u : 0u,
                           rd_aa_samples(rd__aa_requested()),
                           g_rd.profile.fogLocal ? 1u : 0u};
    return fold(h, s, sizeof(s));
}

uint64_t rd__kept_state(void)
{
    return setOf(sizeNow());
}

/* everything a verdict of this run can depend on but the second-source
   guard's level, which is the slot's own (Kept.any, .level) */
static uint64_t keyOf(uint64_t set, int check, uint64_t digest)
{
    return fold(fold(set, &check, sizeof(check)), &digest, sizeof(digest));
}

static void keyNow(int check)
{
    s_cur.size = sizeNow();
    s_cur.set = setOf(s_cur.size);
    s_cur.key = keyOf(s_cur.set, check, rd__checks_digest_any());
}

/* why no verdict is taken, for the change's line */
static const char *missWhy(int check)
{
    const char *why = "the first time at this size";
    for (int i = 0; i < RD_KEPT_SLOTS; i++) {
        const Kept *k = &s_kept[i];
        if (k->age == 0u || k->check != check || k->size != s_cur.size) {
            continue;
        }
        if (k->key == s_cur.key) {
            return "again: the second-source guard's level is another one since";
        }
        if (k->set == s_cur.set) {
            return "again: another check before it came out differently";
        }
        why = "again: other display settings at this size";
    }
    return why;
}

void rd__kept_begin(int check)
{
    memset(&s_cur, 0, sizeof(s_cur));
    s_cur.check = check;
}

void rd__kept_begin_fresh(int check)
{
    rd__kept_begin(check);
    s_cur.fresh = true;
}

void rd__kept_decided(void)
{
    s_cur.decided = true;
}

void rd__kept_not(void)
{
    s_cur.drop = true;
}

void rd__kept_drop(int check)
{
    for (int i = 0; i < RD_KEPT_SLOTS; i++) {
        if (s_kept[i].check == check) {
            memset(&s_kept[i], 0, sizeof(s_kept[i]));
        }
    }
    rd__plan_gone_all(check);
}

bool rd__kept_take(const RdKeptPart *parts, int n, bool *ok)
{
    if (s_cur.check < 0 || s_cur.parts != 0 || n > RD_KEPT_PARTS) {
        rd__check_will_run(NULL);
        return false;
    }
    size_t all = 0;
    for (int i = 0; i < n; i++) {
        all += parts[i].size;
    }
    if (all > RD_KEPT_BYTES) {
        rd__check_will_run(NULL);
        return false;
    }
    memcpy(s_cur.part, parts, sizeof(parts[0]) * (size_t)n);
    s_cur.parts = n;
    keyNow(s_cur.check);
    for (int i = 0; i < RD_KEPT_SLOTS && !s_cur.fresh; i++) {
        Kept *k = &s_kept[i];
        if (k->age != 0u && k->check == s_cur.check && k->key == s_cur.key &&
            (k->any || k->level == rd__flat_hw_guard_level())) {
            size_t at = 0;
            for (int p = 0; p < n; p++) {
                memcpy(parts[p].at, k->bytes + at, parts[p].size);
                at += parts[p].size;
            }
            k->age = ++s_age;
            s_cur.taken = true;
            rd__check_took(k->any);
            *ok = k->ok;
            return true;
        }
    }
    rd__check_will_run(missWhy(s_cur.check));
    return false;
}

/* the place for a verdict: the same key's slot, else a free one, else the
   oldest, given up */
static Kept *slotFor(int check, uint64_t key)
{
    Kept *k = &s_kept[0];
    for (int i = 0; i < RD_KEPT_SLOTS; i++) {
        if (s_kept[i].age != 0u && s_kept[i].check == check && s_kept[i].key == key) {
            return &s_kept[i];
        }
        if (s_kept[i].age < k->age) {
            k = &s_kept[i];
        }
    }
    if (k->age != 0u) {
        rd__plan_gone(k->set, k->check);
    }
    return k;
}

bool rd__kept_carry(int check, uint64_t before)
{
    const Kept *from = NULL;
    for (int i = 0; i < RD_KEPT_SLOTS; i++) {
        const Kept *k = &s_kept[i];
        if (k->age != 0u && k->check == check && k->set == before &&
            rd__check_holds(check, k->any, k->level) && (from == NULL || k->age > from->age)) {
            from = k;
        }
    }
    if (from == NULL) {
        return false;
    }
    Kept v = *from;
    v.size = sizeNow();
    v.set = setOf(v.size);
    v.key = keyOf(v.set, check, rd__checks_digest_of(check, true));
    v.age = ++s_age;
    *slotFor(check, v.key) = v;
    return true;
}

bool rd__kept_end(int check, bool ok)
{
    const bool taken = s_cur.taken, decided = s_cur.decided, drop = s_cur.drop;
    const int n = s_cur.check == check ? s_cur.parts : 0;
    s_cur.check = -1;
    s_cur.parts = 0;
    s_cur.taken = s_cur.fresh = s_cur.decided = s_cur.drop = false;
    if (taken || n == 0) {
        return taken;
    }
    const char *words = s_cur.part[n - 1].at;
    if (drop || (!decided && strncmp(words, "not run", 7) == 0) || rhi_device_lost()) {
        return false;
    }
    Kept *k = slotFor(check, s_cur.key);
    k->age = ++s_age;
    k->key = s_cur.key;
    k->any = rd__check_guard_free();
    k->level = rd__flat_hw_guard_level(); /* now: the check itself may have raised it */
    rd__check_stored();
    k->size = s_cur.size;
    k->set = s_cur.set;
    k->check = check;
    k->ok = ok;
    size_t at = 0;
    for (int p = 0; p < n; p++) {
        memcpy(k->bytes + at, s_cur.part[p].at, s_cur.part[p].size);
        at += s_cur.part[p].size;
    }
    return false;
}

void rd__kept_forget(void)
{
    memset(s_kept, 0, sizeof(s_kept));
    memset(&s_cur, 0, sizeof(s_cur));
    s_cur.check = -1;
    s_age = 0;
}
