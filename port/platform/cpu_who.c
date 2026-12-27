/*
 * port/platform/cpu_who.c
 *
 * Who had the processor in a 10 s block: the names, /proc/stat's text and
 * the line (cpu_who.h).
 */
#include "cpu_who.h"

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

int cpu_who_role(const char *name)
{
    static const struct {
        const char *start;
        int role;
    } k[] = {{"ico render", CPU_WHO_RENDER},      {"SDLAudioP", CPU_WHO_SOUND},
             {"data-loop", CPU_WHO_SOUND},        {"pw-data-loop", CPU_WHO_SOUND},
             {"AudioTrack", CPU_WHO_SOUND},       {"AAudio", CPU_WHO_SOUND},
             {"ico_gl_compile", CPU_WHO_COMPILE}, {"ico_gl_later", CPU_WHO_COMPILE},
             {"rhi-pipelines", CPU_WHO_COMPILE}};

    for (size_t i = 0; name != NULL && i < sizeof(k) / sizeof(k[0]); i++) {
        if (strncmp(name, k[i].start, strlen(k[i].start)) == 0) {
            return k[i].role;
        }
    }
    return -1;
}

bool cpu_who_parse_stat(const char *buf, size_t len, long hz, CpuWhoMachine *out)
{
    /* user nice system idle iowait irq softirq steal */
    uint64_t v[8] = {0};
    size_t i = 3;
    int n = 0;

    memset(out, 0, sizeof(*out));
    out->err = EINVAL;
    if (hz <= 0 || len < 5 || memcmp(buf, "cpu ", 4) != 0) {
        return false;
    }
    while (n < 8) {
        while (i < len && buf[i] == ' ') {
            i++;
        }
        if (i >= len || buf[i] < '0' || buf[i] > '9') {
            break;
        }
        for (; i < len && buf[i] >= '0' && buf[i] <= '9'; i++) {
            v[n] = v[n] * 10u + (uint64_t)(buf[i] - '0');
        }
        n++;
    }
    if (n < 4) {
        return false;
    }
    const uint64_t ns = 1000000000ull / (uint64_t)hz;

    out->have = true;
    out->err = 0;
    out->haveSteal = n >= 8;
    out->busyNs = (v[0] + v[1] + v[2] + v[5] + v[6]) * ns;
    out->idleNs = (v[3] + v[4]) * ns;
    out->stealNs = v[7] * ns;
    return true;
}

bool cpu_who_search_due(unsigned block, unsigned missingFor)
{
    return (missingFor != 0 && (missingFor & (missingFor - 1u)) == 0) ||
           block % CPU_WHO_SEARCH_EVERY == 0;
}

typedef struct Out {
    char *buf;
    size_t cap, at;
} Out;

#if defined(__GNUC__)
__attribute__((format(printf, 2, 3)))
#endif
static void cpu_who_put(Out *o, const char *fmt, ...)
{
    va_list ap;
    int w;

    if (o->at + 1 >= o->cap) {
        return;
    }
    va_start(ap, fmt);
    w = vsnprintf(o->buf + o->at, o->cap - o->at, fmt, ap);
    va_end(ap);
    if (w > 0) {
        o->at = o->at + (size_t)w < o->cap ? o->at + (size_t)w : o->cap - 1;
    }
}

static double cpu_who_since(uint64_t now, uint64_t before)
{
    return now > before ? (double)(now - before) / 1e9 : 0.0;
}

static const CpuWhoThread *cpu_who_same(const CpuWhoRead *r, const CpuWhoThread *t)
{
    for (int i = 0; i < r->n; i++) {
        if (r->t[i].id == t->id && r->t[i].role == t->role) {
            return &r->t[i];
        }
    }
    return NULL;
}

size_t cpu_who_text(const CpuWhoRead *before, const CpuWhoRead *now, bool sayRefusal, char *out,
                    size_t cap)
{
    static const char *const who[CPU_WHO_ROLES] = {"game", "render", "sound", "shader compile"};
    double run[CPU_WHO_ROLES] = {0.0}, wait[CPU_WHO_ROLES] = {0.0}, known = 0.0;
    int have[CPU_WHO_ROLES] = {0};
    const double wall = (now->atMs - before->atMs) / 1000.0;
    Out o = {out, cap, 0};

    if (cap == 0) {
        return 0;
    }
    out[0] = '\0';
    if (before->atMs <= 0.0 || wall <= 0.0) {
        return 0;
    }
    for (int i = 0; i < now->n; i++) {
        const CpuWhoThread *t = &now->t[i], *b = cpu_who_same(before, t);

        if (b != NULL && t->role >= 0 && t->role < CPU_WHO_ROLES) {
            run[t->role] += cpu_who_since(t->runNs, b->runNs);
            wait[t->role] += cpu_who_since(t->waitNs, b->waitNs);
            have[t->role]++;
            known += cpu_who_since(t->runNs, b->runNs);
        }
    }
    const bool proc = now->haveProcess && before->haveProcess;
    const double game = proc ? cpu_who_since(now->processNs, before->processNs) : 0.0;
    const CpuWhoMachine *m = &now->machine, *mb = &before->machine;

    cpu_who_put(&o, "processor in %.1f s on %d core%s", wall, now->cores,
                now->cores == 1 ? "" : "s");
    if (m->have && mb->have) {
        const double busy = cpu_who_since(m->busyNs, mb->busyNs),
                     idle = cpu_who_since(m->idleNs, mb->idleNs),
                     steal = cpu_who_since(m->stealNs, mb->stealNs);

        cpu_who_put(&o, " (%.1f s in all):", busy + idle + steal);
        if (proc) {
            cpu_who_put(&o, " this game %.1f s, other programs %.1f s", game,
                        busy > game ? busy - game : 0.0);
        } else {
            cpu_who_put(&o, " every program %.1f s", busy);
        }
        if (m->haveSteal) {
            cpu_who_put(&o, ", steal %.1f s", steal);
        } else {
            cpu_who_put(&o, ", steal not given by this system");
        }
        cpu_who_put(&o, ", idle %.1f s", idle);
    } else {
        if (proc) {
            cpu_who_put(&o, ": this game %.1f s", game);
        }
        if (sayRefusal) {
            cpu_who_put(&o, "%s the other programs' and the steal time not readable",
                        proc ? "," : ":");
        }
        if (sayRefusal && m->err != 0) {
            cpu_who_put(&o, " (%s)",
                        m->err == EACCES   ? "EACCES"
                        : m->err == EPERM  ? "EPERM"
                        : m->err == ENOENT ? "ENOENT"
                                           : "not in the form known");
        }
    }
    cpu_who_put(&o, "; %s:",
                now->haveWait ? "ran / stood ready"
                              : "ran (stood ready: not given by this "
                                "system)");
    for (int r = 0; r < CPU_WHO_ROLES; r++) {
        cpu_who_put(&o, "%s %s", r == 0 ? "" : ",", who[r]);
        if (have[r] == 0) {
            cpu_who_put(&o, " no thread followed");
            continue;
        }
        if (now->haveWait) {
            cpu_who_put(&o, " %.1f / %.1f s", run[r], wait[r]);
        } else {
            cpu_who_put(&o, " %.1f s", run[r]);
        }
        if (have[r] > 1) {
            cpu_who_put(&o, " (%d threads)", have[r]);
        }
    }
    if (proc) {
        cpu_who_put(&o, ", the game's other threads %.1f s", game > known ? game - known : 0.0);
    }
    cpu_who_put(&o, " (read in %.2f ms%s)", now->tookMs, now->ticked ? " on the log's thread" : "");
    return o.at;
}
