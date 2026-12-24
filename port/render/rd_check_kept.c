/* rd_check_kept.c: a check's verdict kept within one run (rd_check_kept.h). */
#include "rd_check_kept.h"

#include <string.h>

#include "rd_internal.h"
#include "rd_start_checks.h"

typedef struct Kept {
    uint64_t key;
    uint32_t age; /* 0: a free slot */
    int check;
    bool ok;
    uint8_t bytes[RD_KEPT_BYTES];
} Kept;

static Kept s_kept[RD_KEPT_SLOTS];
static uint32_t s_age;

/* the check running (rd__kept_begin), and what it told of its state */
static struct {
    int check; /* -1 none */
    bool taken;
    int parts;
    RdKeptPart part[RD_KEPT_PARTS];
    uint64_t key;
} s_cur = {.check = -1};

static uint64_t fold(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = p;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    return h;
}

/* everything a verdict of this run can depend on */
static uint64_t keyNow(int check)
{
    static const RdTargetId kT[] = {RD_TARGET_SCENE, RD_TARGET_DISPLAY, RD_TARGET_AA0,
                                    RD_TARGET_WORK0, RD_TARGET_WORK2};
    uint64_t h = 14695981039346656037ull;
    h = fold(h, &check, sizeof(check));
    for (size_t i = 0; i < sizeof(kT) / sizeof(kT[0]); i++) {
        const RdTargetRec *t = rd__target_rec(rd_target(kT[i]).id);
        if (t != NULL) {
            const uint32_t u[4] = {t->w, t->h, t->tw, t->th};
            const float f[3] = {t->sx, t->sy, (float)t->ox};
            h = fold(h, u, sizeof(u));
            h = fold(h, f, sizeof(f));
        }
    }
    const uint32_t s[4] = {(uint32_t)g_rd.settings.preset, (uint32_t)g_rd.filterUpgrade,
                           rd__shadow_disc_step(), g_rd.noDual ? 1u : 0u};
    h = fold(h, s, sizeof(s));
    const uint64_t d = rd__checks_digest();
    return fold(h, &d, sizeof(d));
}

void rd__kept_begin(int check)
{
    memset(&s_cur, 0, sizeof(s_cur));
    s_cur.check = check;
}

bool rd__kept_take(const RdKeptPart *parts, int n, bool *ok)
{
    if (s_cur.check < 0 || s_cur.parts != 0 || n > RD_KEPT_PARTS) {
        rd__check_will_run();
        return false;
    }
    size_t all = 0;
    for (int i = 0; i < n; i++) {
        all += parts[i].size;
    }
    if (all > RD_KEPT_BYTES) {
        rd__check_will_run();
        return false;
    }
    memcpy(s_cur.part, parts, sizeof(parts[0]) * (size_t)n);
    s_cur.parts = n;
    s_cur.key = keyNow(s_cur.check);
    for (int i = 0; i < RD_KEPT_SLOTS; i++) {
        Kept *k = &s_kept[i];
        if (k->age != 0u && k->check == s_cur.check && k->key == s_cur.key) {
            size_t at = 0;
            for (int p = 0; p < n; p++) {
                memcpy(parts[p].at, k->bytes + at, parts[p].size);
                at += parts[p].size;
            }
            k->age = ++s_age;
            s_cur.taken = true;
            *ok = k->ok;
            return true;
        }
    }
    rd__check_will_run();
    return false;
}

bool rd__kept_end(int check, bool ok)
{
    const bool taken = s_cur.taken;
    const int n = s_cur.check == check ? s_cur.parts : 0;
    s_cur.check = -1;
    s_cur.parts = 0;
    s_cur.taken = false;
    if (taken || n == 0) {
        return taken;
    }
    const char *words = s_cur.part[n - 1].at;
    if (strncmp(words, "not run", 7) == 0 || rhi_device_lost()) {
        return false;
    }
    Kept *k = &s_kept[0];
    for (int i = 1; i < RD_KEPT_SLOTS && k->age != 0u; i++) {
        if (s_kept[i].age < k->age) {
            k = &s_kept[i];
        }
    }
    k->age = ++s_age;
    k->key = s_cur.key;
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
