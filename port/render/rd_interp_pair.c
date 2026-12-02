/* rd_interp_pair.c: what an in-between picture keeps from its tick pair
 * (rd_interp_pair.h): the pairing of the two ticks' keyed draws, made once
 * a pair and replayed by its later pictures, and the skinned bones' turns'
 * part that the blend weight does not change.
 *
 * The pairing below (Slot .. matchOf) is rd_interp.c's, moved here whole;
 * the record after it keeps its answers.  docs/port/RENDER_INTERP.md "What
 * a tick pair keeps". */
#include <math.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "rd_camera_blend.h"
#include "rd_cpu_phase.h"
#include "rd_internal.h"
#include "rd_interp_pair.h"
#include "rd_mesh.h"

static float dist3(const float a[3], const float b[3])
{
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

/* the picture being built (rd__pair_begin's out) */
static const RdFrame *s_pairOut;

/* ------------------------------------------------------------- matching */

typedef struct Slot {
    uint32_t lo, hi;
    uint8_t type, list, used;
    uint8_t placed;                      /* cur's occurrences are paired (placeSlot) */
    int32_t head, tail, cursor;          /* prev's occurrences, in order (Node.next) */
    uint32_t count;                      /* of them */
    int32_t curHead, curTail, curCursor; /* cur's, when prev has two or more (CurNode) */
    uint32_t spare;                      /* placeSlot: prev's occurrences no draw of cur picked */
    uint32_t curSeen;                    /* cur's occurrences matchOf has been asked for */
} Slot;

typedef RdPairNode Node;

/* cur's occurrence of a key prev drew two or more times (placeSlot) */
typedef struct CurNode {
    uint32_t index; /* in s_pairOut's list */
    int32_t next;
    int32_t pick;  /* the prev Node it is paired with, -1 none */
    int32_t org;   /* placeSlot: 1 the draw's origin is in at, -1 it has none */
    int32_t apart; /* paired with a draw of another place: drawn as the tick's */
    float at[3];
} CurNode;

static CurNode *s_curNodes;

static uint32_t s_curCap, s_curCount;

static uint32_t s_placed; /* draws paired by their place in the world, not by their ordinal */

static Slot *s_slots;

static uint32_t s_slotCap;

static Node *s_nodes;

static uint32_t s_nodeCap, s_nodeCount;

uint32_t rd__pair_slot_hash(uint32_t lo, uint32_t hi, uint8_t type, uint8_t list)
{
    uint32_t h = lo * 0x9E3779B1u;
    h ^= hi * 0x85EBCA77u + 0x165667B1u;
    h ^= ((uint32_t)type << 8 | list) * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x27D4EB2Fu;
    h ^= h >> 13;
    return h;
}

static Slot *slotFind(const RdCmd *c, int list, bool insert)
{
    uint32_t i = rd__pair_slot_hash(c->keyLo, c->keyHi, c->type, (uint8_t)list) & (s_slotCap - 1);
    for (;;) {
        Slot *s = &s_slots[i];
        if (!s->used) {
            if (!insert) {
                return NULL;
            }
            s->used = 1;
            s->lo = c->keyLo;
            s->hi = c->keyHi;
            s->type = c->type;
            s->list = (uint8_t)list;
            s->head = s->tail = s->cursor = -1;
            s->curHead = s->curTail = s->curCursor = -1;
            return s;
        }
        if (s->lo == c->keyLo && s->hi == c->keyHi && s->type == c->type && s->list == list) {
            return s;
        }
        i = (i + 1) & (s_slotCap - 1);
    }
}

/* the table of prev's keyed draws; false on out of memory */
static bool buildIndex(const RdFrame *prev)
{
    uint32_t n = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < prev->lists[l].count; i++) {
            n += rd__pair_keyed(&prev->lists[l].cmds[i]);
        }
    }
    uint32_t cap = 64;
    while (cap < n * 2 + 16) {
        cap *= 2;
    }
    if (cap > s_slotCap) {
        Slot *p = realloc(s_slots, (size_t)cap * sizeof(Slot));
        if (!p) {
            return false;
        }
        s_slots = p;
        s_slotCap = cap;
    }
    memset(s_slots, 0, (size_t)s_slotCap * sizeof(Slot));
    if (n > s_nodeCap) {
        Node *p = realloc(s_nodes, (size_t)n * sizeof(Node));
        if (!p) {
            return false;
        }
        s_nodes = p;
        s_nodeCap = n;
    }
    s_nodeCount = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < prev->lists[l].count; i++) {
            const RdCmd *c = &prev->lists[l].cmds[i];
            if (!rd__pair_keyed(c)) {
                continue;
            }
            Slot *s = slotFind(c, l, true);
            const int32_t k = (int32_t)s_nodeCount++;
            s_nodes[k].list = (uint32_t)l;
            s_nodes[k].index = i;
            s_nodes[k].next = -1;
            s_nodes[k].out = -1;
            s_nodes[k].org = 0;
            s_nodes[k].ord = s->count;
            s->count++;
            if (s->tail >= 0) {
                s_nodes[s->tail].next = k;
            } else {
                s->head = s->cursor = k;
            }
            s->tail = k;
        }
    }
    return true;
}

/* Same-key instances.  The game keys a packet by its object and part
 * (RegistPacket.c), not by the instance, so objects drawn many times share
 * one key: the ripples of swimming and wading (hamon, wfrip1, splash_mini:
 * a ring of up to 30 stage animations entered by the boy's steps and
 * strokes, each fixed in the world where it was entered), the fog
 * billboards (fog1).  Paired by ordinal, when the oldest instance goes
 * every later one would blend from the place and size of the one before
 * it, a jump back and forth once per spawn.  So the VU meshes and grids
 * of a key prev drew two or more times are paired by their model
 * origin in the world (vuWorldOrigin; the camera's motion cancels) first:
 * each draw of cur with the first unpaired draw of prev at the same origin
 * (sameOrigin).  When some are, the slot's instances stand
 * still, and the draws of the two ticks left over are paired with each
 * other, the nearest first, then in order (pairLeftovers), so that no draw
 * of cur stays unmatched while a draw of prev with its key is free: two
 * that are each other's nearest among all the slot's draws of the other
 * tick are one instance that moved and blend; any other pair is a new
 * instance and one that went, and the new one is drawn as the tick's
 * (CurNode.apart), not blended from the other's place.  When none is (the
 * instances move: the wading splash's spray, splash_shibuki, rises and falls
 * with its age) and their number holds, the pairing is the ordinal one;
 * when one went or came the ordinal would cross instances, so they are
 * paired in order, the draws of the longer side left out being those that
 * keep the pairs nearest (alignSlot). */
static bool canPlace(const RdCmd *c)
{
    /* not particles: MicroCode.c keys their batches by emitter */
    return c->type == RDC_MESH || c->type == RDC_GRID;
}

static bool sameOrigin(const float a[3], const float b[3])
{
    /* the origins of a still object, inverted from two ticks' matrices
     * through different cameras, agree to about 1e-6 of their distance from
     * the world's origin (the pool's ripples, 1000 units out, six ticks
     * apart: within 1e-3); instances of one key stand apart by many units
     * (the ripples by 11 or more) */
    const float m = fmaxf(fmaxf(fabsf(a[0]), fabsf(a[1])), fmaxf(fabsf(a[2]), 1.0f));
    return dist3(a, b) <= 0.01f + 2e-5f * m;
}

static bool growTo(void **p, uint32_t *cap, uint32_t n, size_t size)
{
    if (n <= *cap) {
        return true;
    }
    void *q = realloc(*p, (size_t)n * size);
    if (!q) {
        return false;
    }
    *p = q;
    *cap = n;
    return true;
}

static const void *payloadAt(const RdFrame *f, uint32_t off, uint32_t size)
{
    return off <= f->payloadSize && size <= f->payloadSize - off ? f->payload + off : NULL;
}

/* the model origin of draw c of frame f (prev's or s_pairOut), false without one */
static bool drawOrigin(const RdFrame *f, const RdCmd *c, float out[3])
{
    if (c->u[2] < sizeof(RdVuPayload) + sizeof(RdVuBlock)) {
        return false;
    }
    const uint8_t *p = payloadAt(f, c->u[1], c->u[2]);
    if (!p) {
        return false;
    }
    float m[36][4];
    memcpy(m, p + sizeof(RdVuPayload), sizeof(m));
    return rd__interp_world_origin((const float (*)[4])m, out);
}

/* cur's (s_pairOut's) occurrences of the keys prev drew two or more times, in
 * order; false on out of memory (the pairing is then the ordinal one) */
static bool indexCur(void)
{
    s_curCount = 0;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        for (uint32_t i = 0; i < s_pairOut->lists[l].count; i++) {
            const RdCmd *c = &s_pairOut->lists[l].cmds[i];
            if (!rd__pair_keyed(c) || !canPlace(c)) {
                continue;
            }
            Slot *s = slotFind(c, l, false);
            if (!s || s->count < 2) {
                continue;
            }
            if (!growTo((void **)&s_curNodes, &s_curCap, s_curCount + 1, sizeof(CurNode))) {
                for (uint32_t k = 0; k < s_slotCap; k++) {
                    s_slots[k].curHead = s_slots[k].curTail = s_slots[k].curCursor = -1;
                }
                return false;
            }
            const int32_t k = (int32_t)s_curCount++;
            s_curNodes[k].index = i;
            s_curNodes[k].next = -1;
            s_curNodes[k].pick = -1;
            s_curNodes[k].org = 0;
            s_curNodes[k].apart = 0;
            if (s->curTail >= 0) {
                s_curNodes[s->curTail].next = k;
            } else {
                s->curHead = s->curCursor = k;
            }
            s->curTail = k;
        }
    }
    return true;
}

/* the most occurrences of a key alignSlot pairs; beyond, the ordinal */
#define ALIGN_MAX 64

/* Pairs the moving occurrences of slot s, prev's s->count and cur's m of
 * them, every one with its origin, when the counts differ: in their order
 * (the game draws a ring of instances in slot order, so the ones that stay
 * keep theirs), leaving out of the longer side the draws that make the
 * pairs' summed distance the least.  The pairs' count, 0 when it cannot. */
static uint32_t alignSlot(Slot *s, uint32_t m)
{
    static int32_t pn[ALIGN_MAX], cn[ALIGN_MAX];
    static double cost[(ALIGN_MAX + 1) * (ALIGN_MAX + 1)];
    static uint8_t take[(ALIGN_MAX + 1) * (ALIGN_MAX + 1)];
    const uint32_t n = s->count;
    if (n > ALIGN_MAX || m > ALIGN_MAX || n == m) {
        return 0;
    }
    uint32_t i = 0;
    for (int32_t k = s->head; k >= 0; k = s_nodes[k].next) {
        if (s_nodes[k].org <= 0) {
            return 0;
        }
        pn[i++] = k;
    }
    i = 0;
    for (int32_t j = s->curHead; j >= 0; j = s_curNodes[j].next) {
        if (s_curNodes[j].org <= 0) {
            return 0;
        }
        cn[i++] = j;
    }
    /* short side a (each of its draws paired) in the long side b */
    const bool curShort = m < n;
    const uint32_t na = curShort ? m : n, nb = curShort ? n : m, w = nb + 1;
    for (uint32_t b = 0; b <= nb; b++) {
        cost[b] = 0.0;
    }
    for (uint32_t a = 1; a <= na; a++) {
        for (uint32_t b = a; b <= nb; b++) {
            const float *pa = curShort ? s_curNodes[cn[a - 1]].at : s_nodes[pn[a - 1]].at;
            const float *pb = curShort ? s_nodes[pn[b - 1]].at : s_curNodes[cn[b - 1]].at;
            const double pair = cost[(a - 1) * w + b - 1] + (double)dist3(pa, pb);
            /* b > a: b's draw may be left out */
            if (b > a && cost[a * w + b - 1] < pair) {
                cost[a * w + b] = cost[a * w + b - 1];
                take[a * w + b] = 0;
            } else {
                cost[a * w + b] = pair;
                take[a * w + b] = 1;
            }
        }
    }
    for (uint32_t a = na, b = nb; a > 0; b--) {
        if (take[a * w + b]) {
            if (curShort) {
                s_curNodes[cn[a - 1]].pick = pn[b - 1];
            } else {
                s_curNodes[cn[b - 1]].pick = pn[a - 1];
            }
            a--;
        }
    }
    return na;
}

/* the slot's draw of the other tick nearest to at (every one with its
 * origin, paired or not): a prev Node with prevSide, else a CurNode; -1
 * when none has an origin */
static int32_t nearestOf(const Slot *s, const float at[3], bool prevSide)
{
    int32_t best = -1;
    float bd = 0.0f;
    if (prevSide) {
        for (int32_t k = s->head; k >= 0; k = s_nodes[k].next) {
            const float d = s_nodes[k].org > 0 ? dist3(s_nodes[k].at, at) : -1.0f;
            if (d >= 0.0f && (best < 0 || d < bd)) {
                best = k;
                bd = d;
            }
        }
    } else {
        for (int32_t j = s->curHead; j >= 0; j = s_curNodes[j].next) {
            const float d = s_curNodes[j].org > 0 ? dist3(s_curNodes[j].at, at) : -1.0f;
            if (d >= 0.0f && (best < 0 || d < bd)) {
                best = j;
                bd = d;
            }
        }
    }
    return best;
}

/* cur's draw j paired with prev's k: apart unless both have origins and
 * each is the other's nearest (the same instance, moved) */
static void pairLeft(const Slot *s, int32_t j, int32_t k)
{
    CurNode *cn = &s_curNodes[j];
    const Node *nd = &s_nodes[k];
    cn->pick = k;
    cn->apart = cn->org > 0 && nd->org > 0 &&
                (nearestOf(s, cn->at, true) != k || nearestOf(s, nd->at, false) != j);
}

/* The draws of slot s left without a pair once some are paired by their
 * place (the still instances): cur's with prev's, by the nearest origins
 * first, then in order (draws without an origin, or more than ALIGN_MAX
 * on a side).  Node.out marks the prev draws taken while it runs and is
 * reset after. */
static void pairLeftovers(Slot *s)
{
    uint32_t nc = 0, np = 0;
    for (int32_t j = s->curHead; j >= 0; j = s_curNodes[j].next) {
        if (s_curNodes[j].pick >= 0) {
            s_nodes[s_curNodes[j].pick].out = 0;
        } else {
            nc++;
        }
    }
    for (int32_t k = s->head; k >= 0; k = s_nodes[k].next) {
        np += s_nodes[k].out < 0;
    }
    if (nc > 0 && np > 0 && nc <= ALIGN_MAX && np <= ALIGN_MAX) {
        for (;;) {
            int32_t bj = -1, bk = -1;
            float bd = 0.0f;
            for (int32_t j = s->curHead; j >= 0; j = s_curNodes[j].next) {
                const CurNode *cn = &s_curNodes[j];
                if (cn->pick >= 0 || cn->org <= 0) {
                    continue;
                }
                for (int32_t k = s->head; k >= 0; k = s_nodes[k].next) {
                    if (s_nodes[k].out >= 0 || s_nodes[k].org <= 0) {
                        continue;
                    }
                    const float d = dist3(cn->at, s_nodes[k].at);
                    if (bj < 0 || d < bd) {
                        bj = j;
                        bk = k;
                        bd = d;
                    }
                }
            }
            if (bj < 0) {
                break;
            }
            pairLeft(s, bj, bk);
            s_nodes[bk].out = 0;
        }
    }
    /* the rest in order */
    int32_t k = s->head;
    for (int32_t j = s->curHead; j >= 0; j = s_curNodes[j].next) {
        if (s_curNodes[j].pick >= 0) {
            continue;
        }
        while (k >= 0 && s_nodes[k].out >= 0) {
            k = s_nodes[k].next;
        }
        if (k < 0) {
            break;
        }
        pairLeft(s, j, k);
        s_nodes[k].out = 0;
    }
    for (int32_t q = s->head; q >= 0; q = s_nodes[q].next) {
        s_nodes[q].out = -1;
    }
}

/* pairs the occurrences of slot s (see above) into CurNode.pick */
static void placeSlot(const RdFrame *prev, Slot *s)
{
    s->placed = 1;
    const RdCmdList *cl = &s_pairOut->lists[s->list];
    for (int32_t k = s->head; k >= 0; k = s_nodes[k].next) {
        Node *nd = &s_nodes[k];
        nd->org = drawOrigin(prev, &prev->lists[nd->list].cmds[nd->index], nd->at) ? 1 : -1;
    }
    /* the draws at the same origin; out marks the prev draws taken (reset
     * below: matchOf sets it) */
    uint32_t same = 0, m = 0;
    for (int32_t j = s->curHead; j >= 0; j = s_curNodes[j].next) {
        CurNode *cn = &s_curNodes[j];
        m++;
        cn->org = drawOrigin(s_pairOut, &cl->cmds[cn->index], cn->at) ? 1 : -1;
        if (cn->org < 0) {
            continue;
        }
        for (int32_t k = s->head; k >= 0; k = s_nodes[k].next) {
            if (s_nodes[k].out < 0 && s_nodes[k].org > 0 && sameOrigin(s_nodes[k].at, cn->at)) {
                cn->pick = k;
                s_nodes[k].out = 0;
                same++;
                break;
            }
        }
    }
    for (int32_t k = s->head; k >= 0; k = s_nodes[k].next) {
        s_nodes[k].out = -1;
    }
    if (same == 0) {
        same = alignSlot(s, m);
    } else {
        pairLeftovers(s); /* the still instances' leftovers */
    }
    /* o: the ordinal's pick */
    for (int32_t j = s->curHead, o = s->head; j >= 0; j = s_curNodes[j].next) {
        if (same == 0) { /* none still or aligned: the ordinal pairing */
            s_curNodes[j].pick = o;
        } else {
            s_placed += s_curNodes[j].pick != o;
        }
        o = o >= 0 ? s_nodes[o].next : -1;
    }
    /* prev's draws no draw of cur picked (matchOf's reason for a draw of
     * cur left unpaired) */
    s->spare = s->count;
    for (int32_t j = s->curHead; j >= 0; j = s_curNodes[j].next) {
        s->spare -= s_curNodes[j].pick >= 0 && s->spare > 0;
    }
}

/* matchOf's last answer: why it found no match (RD_UNMATCHED_*), and
 * whether its match is a draw of another place (CurNode.apart) */
static int s_unWhy;

static bool s_matchApart;

/* matchOf's last draw of cur: its ordinal among cur's draws of its key,
 * type and list, and its match's among prev's (the identity rotation
 * continuity remembers a draw by) */
static uint32_t s_matchCurOrd, s_matchOrd;

/* the next unmatched occurrence in prev of cur's draw c, index i in list l */
static const RdCmd *matchOf(const RdFrame *prev, const RdCmd *c, int l, uint32_t i, int32_t *node)
{
    *node = -1;
    s_matchApart = false;
    s_unWhy = RD_UNMATCHED_ABSENT;
    Slot *s = slotFind(c, l, false);
    if (!s) {
        return NULL;
    }
    s_matchCurOrd = s->curSeen++;
    if (s->curCursor >= 0 && s_curNodes[s->curCursor].index == i) {
        if (!s->placed) {
            placeSlot(prev, s);
        }
        const int32_t k = s_curNodes[s->curCursor].pick;
        s_matchApart = s_curNodes[s->curCursor].apart != 0;
        s->curCursor = s_curNodes[s->curCursor].next;
        if (k < 0) {
            /* pairLeftovers leaves none while a draw of prev is free */
            s_unWhy = s->spare ? RD_UNMATCHED_UNPLACED : RD_UNMATCHED_FEWER;
            s_matchApart = false;
            return NULL;
        }
        s_nodes[k].out = (int32_t)i;
        s_matchOrd = s_nodes[k].ord;
        *node = k;
        return &prev->lists[s_nodes[k].list].cmds[s_nodes[k].index];
    }
    if (s->cursor < 0) {
        s_unWhy = RD_UNMATCHED_FEWER;
        return NULL;
    }
    *node = s->cursor;
    Node *nd = &s_nodes[s->cursor];
    s->cursor = nd->next;
    nd->out = (int32_t)i;
    s_matchOrd = nd->ord;
    return &prev->lists[nd->list].cmds[nd->index];
}

/* ------------------------------------------------------- the kept pairing
 *
 * The record of the last pairing made: the pair it was made for (both
 * frames' addresses, serials, numbers, list counts and payload sizes), the
 * keyed draws' count it answered, and its answers in the order they were
 * asked, with matchOf's statics as each call left them.  It holds while the
 * tables (s_slots, s_nodes, s_curNodes) are that pairing's: only a new
 * pairing rebuilds them, and it clears the record first. */
typedef struct PairAns {
    uint32_t list, index;
    int32_t node; /* the s_nodes entry matched, -1: none */
    int32_t unWhy;
    uint32_t curOrd, ord;
    uint8_t apart;
} PairAns;

typedef struct PairKey {
    const RdFrame *prev, *cur;
    uint32_t prevSerial, curSerial, prevNumber, curNumber;
    uint32_t prevPayload, curPayload;
    uint32_t prevCount[RD_LIST_COUNT], curCount[RD_LIST_COUNT];
} PairKey;

static struct {
    bool valid;     /* complete: every keyed draw of the pair answered */
    bool recording; /* the pairing being made is kept as it answers */
    bool replay;    /* this picture replays the record */
    PairKey key;
    uint32_t keyed; /* the keyed draws it answered */
    uint32_t placed;
    PairAns *ans;
    uint32_t n, cap, at;
} s_rec;

static uint64_t s_made, s_kept; /* the counts (rd__pair_counts) */

static int s_every = -1; /* rd__pair_set_every: -1 the word */

static bool s_stale; /* rd__pair_test_stale: the key not compared */

void rd__pair_test_stale(bool on)
{
    s_stale = on;
}

bool rd__pair_every(void)
{
    if (s_every >= 0) {
        return s_every != 0;
    }
    static int v = -1;
    if (v < 0) {
        const char *e = getenv("ICO_RD_PAIR_EVERY");
        v = e != NULL && e[0] != '\0' && e[0] != '0';
    }
    return v != 0;
}

void rd__pair_set_every(int every)
{
    s_every = every < 0 ? -1 : (every != 0);
}

void rd__pair_counts(uint64_t *made, uint64_t *kept)
{
    if (made) {
        *made = s_made;
    }
    if (kept) {
        *kept = s_kept;
    }
}

static void pairKey(PairKey *k, const RdFrame *prev, const RdFrame *cur)
{
    memset(k, 0, sizeof(*k));
    k->prev = prev;
    k->cur = cur;
    k->prevSerial = prev->serial;
    k->curSerial = cur->serial;
    k->prevNumber = prev->number;
    k->curNumber = cur->number;
    k->prevPayload = prev->payloadSize;
    k->curPayload = cur->payloadSize;
    for (int l = 0; l < RD_LIST_COUNT; l++) {
        k->prevCount[l] = prev->lists[l].count;
        k->curCount[l] = cur->lists[l].count;
    }
}

bool rd__pair_begin(const RdFrame *prev, const RdFrame *cur, const RdFrame *out, uint32_t keyed)
{
    PairKey k;
    pairKey(&k, prev, cur);
    s_pairOut = out;
    s_placed = 0;
    s_rec.replay = false;
    const bool every = rd__pair_every();
    if (!every && s_rec.valid && s_rec.keyed == keyed &&
        (s_stale || memcmp(&k, &s_rec.key, sizeof(k)) == 0)) {
        /* a later picture of the pair: the nodes unmarked, as buildIndex
         * leaves them; rd__pair_match marks them as the pairing did */
        for (uint32_t i = 0; i < s_nodeCount; i++) {
            s_nodes[i].out = -1;
        }
        s_rec.replay = true;
        s_rec.at = 0;
        s_placed = s_rec.placed;
        s_kept++;
        rd_cpu_pairing(false);
        return true;
    }
    s_rec.valid = false; /* the tables are rebuilt: the record is not theirs */
    s_rec.recording = false;
    if (!buildIndex(prev)) {
        return false;
    }
    (void)indexCur(); /* false: the ordinal pairing for every key */
    s_made++;
    rd_cpu_pairing(true);
    s_rec.recording = !every && prev->serial != 0 && cur->serial != 0;
    s_rec.key = k;
    s_rec.keyed = keyed;
    s_rec.n = 0;
    return true;
}

const RdCmd *rd__pair_match(const RdFrame *prev, const RdCmd *c, int l, uint32_t i, RdPairAnswer *a)
{
    const RdCmd *pc = NULL;
    if (s_rec.replay) {
        if (s_rec.at < s_rec.n && s_rec.ans[s_rec.at].list == (uint32_t)l &&
            s_rec.ans[s_rec.at].index == i) {
            const PairAns *r = &s_rec.ans[s_rec.at++];
            s_unWhy = r->unWhy;
            s_matchApart = r->apart != 0;
            s_matchCurOrd = r->curOrd;
            s_matchOrd = r->ord;
            if (r->node >= 0) {
                Node *nd = &s_nodes[r->node];
                nd->out = (int32_t)i;
                pc = &prev->lists[nd->list].cmds[nd->index];
            }
        } else {
            /* not the pair the record answered (the key above makes this
             * unreachable): unmatched, and the record dropped */
            s_rec.valid = false;
            s_unWhy = RD_UNMATCHED_ABSENT;
            s_matchApart = false;
        }
    } else {
        int32_t node;
        pc = matchOf(prev, c, l, i, &node);
        if (s_rec.recording) {
            if (growTo((void **)&s_rec.ans, &s_rec.cap,
                       s_rec.n < s_rec.cap ? s_rec.n + 1 : s_rec.cap * 2u + 64u, sizeof(PairAns))) {
                PairAns *r = &s_rec.ans[s_rec.n++];
                r->list = (uint32_t)l;
                r->index = i;
                r->node = node;
                r->unWhy = s_unWhy;
                r->curOrd = s_matchCurOrd;
                r->ord = s_matchOrd;
                r->apart = s_matchApart ? 1u : 0u;
            } else {
                s_rec.recording = false; /* out of memory: not kept */
            }
        }
    }
    a->unWhy = s_unWhy;
    a->apart = s_matchApart;
    a->curOrd = s_matchCurOrd;
    a->ord = s_matchOrd;
    return pc;
}

void rd__pair_end(void)
{
    if (s_rec.recording) {
        s_rec.valid = s_rec.n == s_rec.keyed;
        s_rec.placed = s_placed;
        s_rec.recording = false;
    }
    s_rec.replay = false;
}

uint32_t rd__pair_placed(void)
{
    return s_placed;
}

const RdPairNode *rd__pair_nodes(uint32_t *count)
{
    *count = s_nodeCount;
    return s_nodes;
}

/* ------------------------------------------------------- the bones' turns */

/* The bones' polar decompositions kept by their matrix.  A bone's
 * rotation (rdcb_polar_rotation: Higham's iteration, up to 64 steps of a
 * 3 x 3 cofactor inverse and nine divisions) is asked up to three times a
 * tick pair: prev's and cur's in turnMake and cur's again for its pose
 * (rd__turn_pose, turnKeep's), and the next pair's prev is this pair's cur.
 * Each is the same function of the same nine doubles, so an answer is kept
 * with them (compared whole, bit for bit) and given again for the same nine;
 * a miss makes it as before.  POLAR_KEEP entries (a power of two), found by
 * the doubles' hash and up to POLAR_PROBE after it; a miss takes a free
 * entry, else the one the longest unused (by picture, rd__turn_present).
 * Off (made at every ask) with ICO_RD_PAIR_EVERY, and when the table could
 * not be allocated */
#define POLAR_KEEP 4096u
#define POLAR_PROBE 8u

typedef struct PolarKeep {
    double a[9], r[9];
    uint32_t used; /* the picture that last asked (0: free) */
    int ok;
} PolarKeep;

static PolarKeep *s_polar;
static bool s_polarFailed;
static uint32_t s_polarUse = 1;
static uint64_t s_polarAsked, s_polarKept;

void rd__polar_counts(uint64_t *asked, uint64_t *kept)
{
    if (asked) {
        *asked = s_polarAsked;
    }
    if (kept) {
        *kept = s_polarKept;
    }
}

static uint32_t polarHash(const double a[9])
{
    uint64_t h = 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 9; i++) {
        uint64_t w;
        memcpy(&w, &a[i], sizeof(w));
        h = (h ^ w) * 0xFF51AFD7ED558CCDull;
        h ^= h >> 29;
    }
    return (uint32_t)(h >> 32);
}

/* rdcb_polar_rotation(a, r), its answer kept for the same nine doubles */
static int polarKept(const double a[3][3], double r[3][3])
{
    if (rd__pair_every()) {
        return rdcb_polar_rotation(a, r);
    }
    if (!s_polar && !s_polarFailed) {
        s_polar = calloc(POLAR_KEEP, sizeof(PolarKeep));
        s_polarFailed = s_polar == NULL;
    }
    s_polarAsked++;
    if (!s_polar) {
        rd__interp_keep_note(RD_KEEP_POLAR, false);
        return rdcb_polar_rotation(a, r);
    }
    const uint32_t at = polarHash(&a[0][0]);
    PolarKeep *free_ = NULL, *old = NULL;
    for (uint32_t k = 0; k < POLAR_PROBE; k++) {
        PolarKeep *e = &s_polar[(at + k) & (POLAR_KEEP - 1u)];
        if (!e->used) {
            free_ = free_ ? free_ : e;
            continue;
        }
        if (memcmp(e->a, a, sizeof(e->a)) == 0) {
            e->used = s_polarUse;
            memcpy(r, e->r, sizeof(e->r));
            s_polarKept++;
            rd__interp_keep_note(RD_KEEP_POLAR, true);
            return e->ok;
        }
        if (!old || s_polarUse - e->used > s_polarUse - old->used) {
            old = e;
        }
    }
    rd__interp_keep_note(RD_KEEP_POLAR, false);
    PolarKeep *e = free_ ? free_ : old;
    const int ok = rdcb_polar_rotation(a, r);
    memcpy(e->a, a, sizeof(e->a));
    memcpy(e->r, r, sizeof(e->r));
    e->ok = ok;
    e->used = s_polarUse;
    return ok;
}

typedef struct TurnKeep {
    float p[16], c[16]; /* the bone's two ticks as recorded */
    double pivot[3];
    uint8_t hasPivot, used;
    RdTurnPrep prep;
} TurnKeep;

static TurnKeep *s_tkeep;
static uint32_t s_tkeepCap, s_tkeepAt;
static uint64_t s_turnMade, s_turnKept;

void rd__turn_present(void)
{
    s_tkeepAt = 0;
    s_polarUse = s_polarUse + 1u ? s_polarUse + 1u : 1u; /* 0 is a free entry's */
}

void rd__turn_counts(uint64_t *made, uint64_t *kept)
{
    if (made) {
        *made = s_turnMade;
    }
    if (kept) {
        *kept = s_turnKept;
    }
}

bool rd__turn_pose(const double *m, double q[4])
{
    double a[3][3], r[3][3];
    if (!rdcb_is_affine(m)) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
            a[i][j] = m[j * 4 + i];
        }
    }
    if (!polarKept((const double (*)[3])a, r)) {
        return false;
    }
    if (rdcb_det3((const double (*)[3])r) < 0.0) {
        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 3; j++) {
                r[i][j] = -r[i][j];
            }
        }
    }
    rdcb_quat_from_rot((const double (*)[3])r, q);
    return isfinite(q[0]) && isfinite(q[1]) && isfinite(q[2]) && isfinite(q[3]);
}

/* rdcb_blend_affine_turn up to its choice of way: every value that is a
 * function of p, c and the pivot (its order of operations kept) */
static void turnMake(const double *p, const double *c, const double *pivot, RdTurnPrep *k)
{
    double ap[3][3], ac[3][3], rp[3][3], rc[3][3];
    double dp, dc, sign;
    int i, j, l;

    memset(k, 0, sizeof(*k)); /* the poses not made yet (rd_interp.c makes them) */
    if (!rdcb_is_affine(p) || !rdcb_is_affine(c)) {
        return;
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            ap[i][j] = p[j * 4 + i];
            ac[i][j] = c[j * 4 + i];
        }
    }
    if (!polarKept((const double (*)[3])ap, rp) || !polarKept((const double (*)[3])ac, rc)) {
        return;
    }
    dp = rdcb_det3((const double (*)[3])rp);
    dc = rdcb_det3((const double (*)[3])rc);
    if ((dp < 0.0) != (dc < 0.0)) {
        return;
    }
    sign = dp < 0.0 ? -1.0 : 1.0;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            rp[i][j] *= sign;
            rc[i][j] *= sign;
        }
    }
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            double vp = 0.0, vc = 0.0;

            for (l = 0; l < 3; l++) {
                vp += rp[l][i] * ap[l][j];
                vc += rc[l][i] * ac[l][j];
            }
            k->sp[i][j] = vp;
            k->sc[i][j] = vc;
        }
    }
    rdcb_quat_from_rot((const double (*)[3])rp, k->qp);
    rdcb_quat_from_rot((const double (*)[3])rc, k->qc);
    {
        const double *qp = k->qp, *qc = k->qc;
        const double d = fabs(qp[0] * qc[0] + qp[1] * qc[1] + qp[2] * qc[2] + qp[3] * qc[3]);

        k->turnDeg = 2.0 * acos(d > 1.0 ? 1.0 : d) * 180.0 / 3.14159265358979323846;
    }
    {
        const double pi = 3.14159265358979323846;

        rdcb_turn_vector(k->qp, k->qc, k->vs);
        k->as = sqrt(k->vs[0] * k->vs[0] + k->vs[1] * k->vs[1] + k->vs[2] * k->vs[2]);
        k->al = 2.0 * pi - k->as;
        for (i = 0; i < 3; i++) {
            k->vl[i] = k->as > 1e-9 ? -k->vs[i] / k->as * k->al : 0.0;
        }
    }
    k->x0[0] = pivot ? pivot[0] : 0.0;
    k->x0[1] = pivot ? pivot[1] : 0.0;
    k->x0[2] = pivot ? pivot[2] : 0.0;
    for (i = 0; i < 3; i++) {
        double yp = p[12 + i], yc = c[12 + i];

        for (j = 0; j < 3; j++) {
            yp += p[j * 4 + i] * k->x0[j];
            yc += c[j * 4 + i] * k->x0[j];
        }
        k->yp[i] = yp;
        k->yc[i] = yc;
    }
    k->ok = 1;
}

int rd__turn_apply(const RdTurnPrep *k, double t, const double *prefer, double keepDeg,
                   double mostDeg, double *o, double *turnDeg, double *turnVec, int *way)
{
    double qt[4], rt[3][3], out[16];
    int i, j, l;
    int longWay = 0;

    if (turnDeg) {
        *turnDeg = 0.0;
    }
    if (turnVec) {
        turnVec[0] = turnVec[1] = turnVec[2] = 0.0;
    }
    if (way) {
        *way = RDCB_WAY_SHORT;
    }
    if (!k->ok) {
        return 0;
    }
    if (turnDeg) {
        *turnDeg = k->turnDeg;
    }
    if (prefer || turnVec) {
        const double pi = 3.14159265358979323846;
        double ds = 0.0, dl = 0.0;
        int chosen = RDCB_WAY_SHORT;

        if (prefer) {
            const double keep = keepDeg * pi / 180.0;
            const double most = (mostDeg < 350.0 ? mostDeg : 350.0) * pi / 180.0;

            for (i = 0; i < 3; i++) {
                ds += (k->vs[i] - prefer[i]) * (k->vs[i] - prefer[i]);
                dl += (k->vl[i] - prefer[i]) * (k->vl[i] - prefer[i]);
            }
            ds = sqrt(ds);
            dl = sqrt(dl);
            if (k->as > 1e-9 && dl < ds) {
                if (dl <= keep && k->al <= most) {
                    chosen = RDCB_WAY_LONG;
                }
            } else if (ds <= keep && k->as <= most) {
                chosen = RDCB_WAY_KEPT;
            }
        }
        longWay = chosen == RDCB_WAY_LONG;
        if (turnVec) {
            for (i = 0; i < 3; i++) {
                turnVec[i] = longWay ? k->vl[i] : k->vs[i];
            }
        }
        if (turnDeg && longWay) {
            *turnDeg = 360.0 - *turnDeg;
        }
        if (way) {
            *way = chosen;
        }
    }
    rdcb_slerp_way(k->qp, k->qc, t, longWay, qt);
    rdcb_rot_from_quat(qt, rt);
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            double v = 0.0;

            for (l = 0; l < 3; l++) {
                v += rt[i][l] * ((1.0 - t) * k->sp[l][j] + t * k->sc[l][j]);
            }
            out[j * 4 + i] = v;
        }
    }
    for (i = 0; i < 3; i++) {
        double ax = 0.0;

        for (j = 0; j < 3; j++) {
            ax += out[j * 4 + i] * k->x0[j];
        }
        out[12 + i] = (1.0 - t) * k->yp[i] + t * k->yc[i] - ax;
    }
    out[3] = out[7] = out[11] = 0.0;
    out[15] = 1.0;
    for (i = 0; i < 16; i++) {
        if (!isfinite(out[i])) {
            return 0;
        }
    }
    memcpy(o, out, sizeof(out));
    return 1;
}

RdTurnPrep *rd__turn_prep(const float (*p)[4], const float (*c)[4], const double *pivot)
{
    if (rd__pair_every()) {
        return NULL;
    }
    if (s_tkeepAt >= s_tkeepCap) {
        const uint32_t cap = s_tkeepCap ? s_tkeepCap * 2u : 256u;
        TurnKeep *q = cap > s_tkeepCap ? realloc(s_tkeep, (size_t)cap * sizeof(TurnKeep)) : NULL;
        if (!q) {
            return NULL; /* out of memory: made at every picture, as before */
        }
        memset(q + s_tkeepCap, 0, (size_t)(cap - s_tkeepCap) * sizeof(TurnKeep));
        s_tkeep = q;
        s_tkeepCap = cap;
    }
    TurnKeep *e = &s_tkeep[s_tkeepAt++];
    if (e->used && memcmp(e->p, p, sizeof(e->p)) == 0 && memcmp(e->c, c, sizeof(e->c)) == 0 &&
        e->hasPivot == (pivot != NULL) &&
        (!pivot || memcmp(e->pivot, pivot, sizeof(e->pivot)) == 0)) {
        s_turnKept++;
        return &e->prep;
    }
    double mp[16], mc[16];
    for (int col = 0; col < 4; col++) {
        for (int r = 0; r < 4; r++) {
            mp[col * 4 + r] = p[col][r];
            mc[col * 4 + r] = c[col][r];
        }
    }
    memcpy(e->p, p, sizeof(e->p));
    memcpy(e->c, c, sizeof(e->c));
    e->hasPivot = pivot != NULL;
    if (pivot) {
        memcpy(e->pivot, pivot, sizeof(e->pivot));
    } else {
        memset(e->pivot, 0, sizeof(e->pivot));
    }
    turnMake(mp, mc, pivot, &e->prep);
    e->used = 1;
    s_turnMade++;
    return &e->prep;
}

void rd__pair_shutdown(void)
{
    free(s_rec.ans);
    memset(&s_rec, 0, sizeof(s_rec));
    free(s_tkeep);
    s_tkeep = NULL;
    s_tkeepCap = s_tkeepAt = 0;
    free(s_slots);
    s_slots = NULL;
    s_slotCap = 0;
    free(s_nodes);
    s_nodes = NULL;
    s_nodeCap = s_nodeCount = 0;
    free(s_curNodes);
    s_curNodes = NULL;
    s_curCap = s_curCount = 0;
    s_pairOut = NULL;
}
