/*
 * port/game/capsule.c
 *
 * The replay capsule's decisions and texts (capsule.h).
 */
#include "capsule.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void ico_capsule_sched_reset(IcoCapsuleSched *s)
{
    memset(s, 0, sizeof *s);
}

const char *ico_capsule_why_name(IcoCapsuleWhy w)
{
    return w == ICO_CAPSULE_STAGE ? "stage change" : w == ICO_CAPSULE_SAVE ? "card save" : "none";
}

IcoCapsuleWhy ico_capsule_step(IcoCapsuleSched *s, const IcoCapsuleSeen *in, IcoCapsuleWhy *dropped)
{
    IcoCapsuleWhy w = ICO_CAPSULE_NONE;

    *dropped = ICO_CAPSULE_NONE;
    if (!in->on) {
        /* nothing seen while save states are off counts later */
        s->pending = ICO_CAPSULE_NONE;
        s->last_stage = in->stage;
        s->last_layout = in->layout;
        return ICO_CAPSULE_NONE;
    }
    if (!s->started) {
        s->started = 1;
        s->last_stage = in->stage;
        s->last_layout = in->layout;
        /* the run's first room counts as a stage change */
        if (in->stage > in->stage_title) {
            s->pending = ICO_CAPSULE_STAGE;
            s->waited = 0;
        }
        return ICO_CAPSULE_NONE;
    }
    if (in->layout == in->layout_saved && s->last_layout != in->layout_saved) {
        s->pending = ICO_CAPSULE_SAVE; /* a save outranks a stage change */
        s->waited = 0;
    } else if (in->stage != s->last_stage && in->stage > in->stage_title &&
               s->pending != ICO_CAPSULE_SAVE) {
        if (s->have_anchor && in->now_ms - s->last_ms < ICO_CAPSULE_MIN_GAP_MS) {
            s->skipped_gap++;
        } else {
            s->pending = ICO_CAPSULE_STAGE;
            s->waited = 0;
        }
    }
    s->last_stage = in->stage;
    s->last_layout = in->layout;
    if (s->pending == ICO_CAPSULE_NONE) {
        return ICO_CAPSULE_NONE;
    }
    if (in->conds_ok && in->writer_free && in->stage > in->stage_title) {
        w = s->pending;
        s->pending = ICO_CAPSULE_NONE;
        return w;
    }
    if (++s->waited >= ICO_CAPSULE_WAIT_POLLS) {
        *dropped = s->pending;
        s->pending = ICO_CAPSULE_NONE;
        s->dropped++;
    }
    return ICO_CAPSULE_NONE;
}

void ico_capsule_taken(IcoCapsuleSched *s, double now_ms)
{
    s->have_anchor = 1;
    s->last_ms = now_ms;
    s->taken++;
}

/* the start_stage boot loads its room by about Main tick 135
   (port/game/test/state_roundtrip_pad.txt); the load waits until 200 */
#define LOAD_TICK 200u

int ico_capsule_keeps_state(const char *platform_tag)
{
    if (platform_tag == NULL) {
        return 0;
    }
    return strncmp(platform_tag, "android-", 8) != 0 && strncmp(platform_tag, "ios-", 4) != 0;
}

unsigned ico_capsule_load_tick(unsigned anchor_tick)
{
    return anchor_tick > LOAD_TICK ? LOAD_TICK : 0u;
}

static size_t add(char *out, size_t cap, size_t at, const char *fmt, ...)
    __attribute__((format(printf, 4, 5)));

static size_t add(char *out, size_t cap, size_t at, const char *fmt, ...)
{
    va_list ap;
    int n;

    if (at >= cap) {
        return at;
    }
    va_start(ap, fmt);
    n = vsnprintf(out + at, cap - at, fmt, ap);
    va_end(ap);
    return n < 0 ? at : at + (size_t)n;
}

int ico_capsule_manifest_text(char *out, size_t cap, const IcoCapsuleManifest *m)
{
    const unsigned load = ico_capsule_load_tick(m->tick);
    const char *k = m->keys != NULL ? m->keys : "";
    size_t at = 0;

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    at = add(out, cap, at,
             "ICO PC replay capsule (docs/port/REPLAY_CAPSULE.md)\n"
             "version %s\nbuild %s\nplatform %s\ndisc %s %s\n"
             "anchor: stage %d, Main tick %u, vsync %u, taken at a %s, time %lld\n",
             m->commit, m->build_id, m->platform, m->slug, m->disc_id, m->stage, m->tick, m->vsync,
             ico_capsule_why_name(m->why), m->saved_at);
    if (!m->no_state) {
        at = add(out, cap, at, "anchor cost: copy %.1f ms on the host loop's thread (%s); ",
                 m->copy_ms, m->copy_reused ? "into the held buffers" : "into new buffers");
        if (m->syms_built) {
            at = add(out, cap, at,
                     "symbols %.1f ms on the host loop's thread when the state was written\n",
                     m->syms_ms);
        } else {
            at = add(out, cap, at, "the symbols record is built when a report writes the state\n");
        }
    }
    at = add(out, cap, at,
             "\nmust match for an exact replay: the version and build above (another build "
             "refuses or translates the state), the platform, the disc, and these settings (the "
             "state's simulation keys; the load names each one that differs):\n");
    while (*k != '\0') {
        const size_t n = strcspn(k, "\n");

        at = add(out, cap, at, "  %.*s\n", (int)n, k);
        k += n;
        k += *k == '\n';
    }
    if (m->inputs_header != NULL && m->inputs_header[0] != '\0') {
        at = add(out, cap, at, "the pad recording's header (inputs.txt has it too):\n%s",
                 m->inputs_header);
    }
    if (m->no_inputs) {
        at = add(out, cap, at,
                 "\nno inputs: the pad recording is off ([dev] input_record = 0, or the headless "
                 "build), so nothing replays from this anchor\n");
    } else if (m->no_state) {
        at = add(out, cap, at,
                 "\nno state on this platform: its copy would pause the game, so the capsule is "
                 "the inputs, this manifest and the game journal (no replay from here)\n");
    } else if (load != 0) {
        at = add(out, cap, at,
                 "\nreplay (the same version, the same disc):\n"
                 "  1. copy anchor.ics to <user folder>/states/%s/slot4.ics (keep your own slot 4 "
                 "first)\n"
                 "  2. in ico-pc.ini [dev]: start_stage=%d, state_load_at=%u:4, "
                 "pad_script=<this folder>/inputs.txt, fixed_clock=1\n"
                 "  3. start the game: at Main tick %u the anchor loads (the tick goes back to "
                 "%u) and the inputs play from there\n"
                 "  4. compare the run's `game:` lines from tick %u on with the report's\n",
                 m->slug, m->stage, load, load, m->tick, m->tick);
    } else {
        at = add(out, cap, at,
                 "\nreplay: the anchor's tick (%u) is before the replay's load tick: load slot 4 "
                 "by hand instead\n",
                 m->tick);
    }
    return at > (size_t)0x7fffffff ? 0x7fffffff : (int)at;
}

int ico_capsule_slot_next_set(const IcoCapsuleSlot *s)
{
    return (int)(s->n & 1u);
}

void ico_capsule_slot_replacing(IcoCapsuleSlot *s)
{
    s->held = 0;
    s->replacing = 1;
}

void ico_capsule_slot_change_begin(IcoCapsuleSlot *s)
{
    __atomic_store_n(&s->gen, __atomic_load_n(&s->gen, __ATOMIC_RELAXED) | 1u, __ATOMIC_RELAXED);
    __atomic_thread_fence(__ATOMIC_SEQ_CST); /* odd before any field moves */
}

void ico_capsule_slot_change_end(IcoCapsuleSlot *s)
{
    /* every field before the even count */
    __atomic_store_n(&s->gen, (__atomic_load_n(&s->gen, __ATOMIC_RELAXED) | 1u) + 1u,
                     __ATOMIC_RELEASE);
}

unsigned ico_capsule_slot_read_begin(const IcoCapsuleSlot *s)
{
    return __atomic_load_n(&s->gen, __ATOMIC_ACQUIRE);
}

int ico_capsule_slot_read_end(const IcoCapsuleSlot *s, unsigned begun)
{
    __atomic_thread_fence(__ATOMIC_ACQUIRE); /* the reads before the second count */
    return (begun & 1u) == 0u && __atomic_load_n(&s->gen, __ATOMIC_RELAXED) == begun;
}

void ico_capsule_slot_taken(IcoCapsuleSlot *s, IcoCapsuleWhy why, int stage, unsigned tick,
                            int keeps_state)
{
    s->written = 0; /* before the set: the new set never reads as written */
    s->set = ico_capsule_slot_next_set(s);
    s->why = why;
    s->stage = stage;
    s->tick = tick;
    s->held = keeps_state != 0;
    s->replacing = 0;
    s->released = 0;
    s->n++;
}

void ico_capsule_slot_copy_failed(IcoCapsuleSlot *s)
{
    s->held = 0;
    s->replacing = 0;
    s->released = 2;
}

void ico_capsule_slot_released(IcoCapsuleSlot *s)
{
    s->held = 0;
    s->released = 1;
}

const char *ico_capsule_slot_state_words(const IcoCapsuleSlot *s, int keeps_state)
{
    if (!keeps_state) {
        return "none on this platform: its copy would pause the game";
    }
    if (s->written) {
        return "written to disk for a report in this session";
    }
    if (s->writing) {
        return "not saved: it was being written when this report was made";
    }
    if (s->replacing) {
        return "not saved: a newer anchor's copy was going into its memory when this report was "
               "made";
    }
    if (s->held) {
        return "not saved: the game keeps it in memory and writes it only when a report is made "
               "in the game (Save a picture for a bug report, F12, or a release candidate's share row); "
               "this "
               "report was made by a crash, a hang or a lost graphics device";
    }
    if (s->released == 2) {
        return "not saved: its memory went to a newer anchor's copy, which failed";
    }
    return "not saved: it was released (the system was low on memory) before the report";
}

void *ico_capsule_buf(void **p, uint64_t *cap, size_t n)
{
    if (*p != NULL && *cap >= (uint64_t)n) {
        return *p;
    }
    free(*p);
    *p = malloc(n ? n : 1);
    *cap = *p != NULL ? (uint64_t)n : 0;
    return *p;
}

uint64_t ico_capsule_reserve(void **p, uint64_t *cap, const void *const *src, const size_t *n,
                             int count)
{
    uint64_t total = 0;
    int i;

    for (i = 0; i < count; i++) {
        if (n[i] == 0 || ico_capsule_buf(&p[i], &cap[i], n[i]) == NULL) {
            continue;
        }
        if (src[i] != NULL) {
            memcpy(p[i], src[i], n[i]);
        } else {
            memset(p[i], 0, n[i]);
        }
        total += n[i];
    }
    return total;
}

/* the block's anchors (ico_capsule_cost_note): microseconds, so the
   counters are plain integers for the atomics */
static unsigned s_costN;
static unsigned long long s_costUs, s_costMaxUs, s_costBytes;
static int s_costStage;

void ico_capsule_cost_note(double ms, unsigned long long bytes, int stage)
{
    const unsigned long long us = ms > 0.0 ? (unsigned long long)(ms * 1000.0) : 0ull;

    __atomic_add_fetch(&s_costN, 1u, __ATOMIC_RELAXED);
    __atomic_add_fetch(&s_costUs, us, __ATOMIC_RELAXED);
    if (us > __atomic_load_n(&s_costMaxUs, __ATOMIC_RELAXED)) {
        __atomic_store_n(&s_costMaxUs, us, __ATOMIC_RELAXED);
        __atomic_store_n(&s_costStage, stage, __ATOMIC_RELAXED);
    }
    __atomic_store_n(&s_costBytes, bytes, __ATOMIC_RELAXED);
}

int ico_capsule_cost_line(char *out, size_t cap)
{
    const unsigned n = __atomic_exchange_n(&s_costN, 0u, __ATOMIC_RELAXED);
    const unsigned long long us = __atomic_exchange_n(&s_costUs, 0ull, __ATOMIC_RELAXED);
    const unsigned long long mx = __atomic_exchange_n(&s_costMaxUs, 0ull, __ATOMIC_RELAXED);
    const int stage = __atomic_load_n(&s_costStage, __ATOMIC_RELAXED);
    const unsigned long long held = __atomic_load_n(&s_costBytes, __ATOMIC_RELAXED);
    int k;

    if (n == 0 || cap == 0) {
        return 0;
    }
    k = snprintf(out, cap,
                 "capsule: %u anchor%s in the block, %.1f ms on the host loop's thread (the "
                 "longest %.1f ms at stage %d), %.1f MB held in memory",
                 n, n == 1 ? "" : "s", (double)us / 1000.0, (double)mx / 1000.0, stage,
                 (double)held / (1024.0 * 1024.0));
    return k < 0 ? 0 : k;
}
