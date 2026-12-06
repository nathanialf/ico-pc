/* rd_pass_order.c: a picture's pieces of GPU work in their order with their median times
 * (rd_pass_order.h). */
#include "rd_pass_order.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void rd_pass_order_reset(RdPassOrder *o)
{
    memset(o, 0, sizeof(*o));
}

static int same(const RdPassOrderEntry *e, const RdPerfPass *q, uint8_t nth)
{
    return e->kind == q->kind && e->target == q->target && e->list == q->list &&
           e->post == q->post && e->w == q->w && e->h == q->h && e->sub == q->sub && e->nth == nth;
}

void rd_pass_order_add(RdPassOrder *o, const RdPerfPass *p, uint32_t n, double spanMs)
{
    if (n == 0) {
        return;
    }
    o->replays++;
    if (spanMs >= 0.0 && o->nspan < RD_PASS_ORDER_SAMPLES) {
        o->span[o->nspan++] = (float)spanMs;
    }
    for (uint32_t k = 0; k < n; k++) {
        const RdPerfPass *q = &p[k];
        /* its occurrence among the like before it in this replay */
        uint32_t nth = 0;
        for (uint32_t i = 0; i < k; i++) {
            const RdPerfPass *b = &p[i];
            nth += b->kind == q->kind && b->target == q->target && b->list == q->list &&
                   b->post == q->post && b->w == q->w && b->h == q->h && b->sub == q->sub;
        }
        const uint8_t nt = (uint8_t)(nth > 255u ? 255u : nth);
        RdPassOrderEntry *e = NULL;
        for (uint32_t i = 0; i < o->count; i++) {
            if (same(&o->e[i], q, nt)) {
                e = &o->e[i];
                break;
            }
        }
        if (!e) {
            if (o->count == RD_PASS_ORDER_MAX) {
                o->dropped++;
                continue;
            }
            e = &o->e[o->count++];
            memset(e, 0, sizeof(*e));
            e->kind = q->kind;
            e->target = q->target;
            e->list = q->list;
            e->post = q->post;
            e->w = q->w;
            e->h = q->h;
            e->sub = q->sub;
            e->nth = nt;
        }
        const double ms = q->gpuUs >= 0.0f ? (double)q->gpuUs / 1e3 : 0.0;
        e->seen++;
        e->posSum += (double)k;
        e->draws += (double)q->draws;
        e->kb[0] += q->colorLoadKB;
        e->kb[1] += q->colorStoreKB;
        e->kb[2] += q->depthLoadKB;
        e->kb[3] += q->depthStoreKB;
        e->kb[4] += q->clearKB;
        e->kb[5] += q->copyKB;
        e->msSum += ms;
        if (e->nms < RD_PASS_ORDER_SAMPLES) {
            e->ms[e->nms++] = (float)ms;
        }
    }
}

static int cmpf(const void *a, const void *b)
{
    const float x = *(const float *)a, y = *(const float *)b;
    return x < y ? -1 : x > y;
}

double rd_pass_order_median(const float *v, uint32_t n)
{
    if (n == 0) {
        return 0.0;
    }
    float t[RD_PASS_ORDER_SAMPLES];
    const uint32_t m = n > RD_PASS_ORDER_SAMPLES ? RD_PASS_ORDER_SAMPLES : n;
    memcpy(t, v, (size_t)m * sizeof(t[0]));
    qsort(t, m, sizeof(t[0]), cmpf);
    return m % 2u ? (double)t[m / 2u] : ((double)t[m / 2u - 1u] + (double)t[m / 2u]) / 2.0;
}

uint32_t rd_pass_order_sorted(const RdPassOrder *o, uint32_t *idx, uint32_t max)
{
    const uint32_t c = o->count < max ? o->count : max;
    for (uint32_t i = 0; i < c; i++) {
        idx[i] = i;
    }
    /* insertion by mean place (the first seen first among equals) */
    for (uint32_t i = 1; i < c; i++) {
        const uint32_t v = idx[i];
        const double pv = o->e[v].posSum / o->e[v].seen;
        uint32_t j = i;
        while (j > 0) {
            const uint32_t u = idx[j - 1];
            if (o->e[u].posSum / o->e[u].seen <= pv) {
                break;
            }
            idx[j] = u;
            j--;
        }
        idx[j] = v;
    }
    return c;
}

int rd_pass_order_text(const RdPassOrder *o, char *buf, size_t n)
{
    if (n == 0) {
        return 0;
    }
    buf[0] = '\0';
    if (o->replays == 0) {
        return snprintf(buf, n, "no replay timed piece by piece");
    }
    const double span = rd_pass_order_median(o->span, o->nspan);
    size_t at = 0;
    int w = snprintf(buf, n,
                     "%u timed replays, the span's median %.2f ms; each piece: its median GPU ms "
                     "(its share of the span), draws, MB colour loaded/stored, depth "
                     "loaded/stored, cleared:",
                     o->replays, span);
    uint32_t idx[RD_PASS_ORDER_MAX];
    const uint32_t c = rd_pass_order_sorted(o, idx, RD_PASS_ORDER_MAX);
    double sum = 0.0;
    const double r = (double)o->replays;
    for (uint32_t k = 0; k <= c; k++) {
        if (w < 0 || (size_t)w >= n - at) {
            break;
        }
        at += (size_t)w;
        if (k == c) {
            w = snprintf(buf + at, n - at, " the medians summed %.2f ms%s", sum,
                         o->dropped ? " (pieces past the table left out)" : "");
            continue;
        }
        const RdPassOrderEntry *e = &o->e[idx[k]];
        const RdPerfPass lp = {
            .kind = e->kind, .target = e->target, .list = e->list, .post = e->post, .sub = e->sub};
        char label[40], in[32] = "", mb[96] = "";
        rd_perf_pass_label(&lp, label, sizeof(label));
        const double med = rd_pass_order_median(e->ms, e->nms);
        sum += med * (double)e->seen / r;
        if (e->seen != o->replays) {
            snprintf(in, sizeof(in), " in %u of %u", e->seen, o->replays);
        }
        const double s = 1.0 / (1024.0 * (double)e->seen);
        if (e->kb[0] + e->kb[1] + e->kb[2] + e->kb[3] + e->kb[4] + e->kb[5] > 0.0) {
            snprintf(mb, sizeof(mb), " c %.1f/%.1f d %.1f/%.1f clr %.1f%s", e->kb[0] * s,
                     e->kb[1] * s, e->kb[2] * s, e->kb[3] * s, e->kb[4] * s,
                     e->kb[5] > 0.0 ? " copied" : "");
            if (e->kb[5] > 0.0) {
                const size_t l = strlen(mb);
                snprintf(mb + l, sizeof(mb) - l, " %.1f", e->kb[5] * s);
            }
        }
        w = snprintf(buf + at, n - at, " %u %s %s %ux%u %.2f (%.0f %%) %.0f draws%s%s;", k + 1,
                     label, rd_perf_target_name(e->target), (unsigned)e->w, (unsigned)e->h, med,
                     span > 0.0 ? 100.0 * med / span : 0.0, e->draws / (double)e->seen, mb, in);
    }
    if (w < 0 || (size_t)w >= n - at) {
        /* truncated: end with "..." */
        if (n > 4) {
            memcpy(buf + n - 4, "...", 4);
        }
        return (int)(n - 1);
    }
    return (int)(at + (size_t)w);
}
