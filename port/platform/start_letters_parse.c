/* start_letters_parse.c: the title letters' model and placement read from
 * their files' bytes (start_letters.h, steps 3 and 4).  No disc, no game
 * state: the tests build the files themselves. */
#include "start_letters.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char *const start_letters_names[START_LETTERS_COUNT] = {"I", "C", "O"};

/* the p2o file's fields (ico2/seki/include/DisplayP2O.h ObjHdr, ObjRec,
   PObjTexDef; Packet.c pac_makeStrip and pac_makeNormalStrip read the
   strips) */
#define P2O_MAGIC "PS2O"
#define P2O_OBJ_TBL 0x04
#define P2O_OBJ_NUM 0x08
#define P2O_REC_SIZE 0x180u
#define P2O_REC_MAGIC_AT 0x80u
#define P2O_REC_MAGIC "OBJH"
#define P2O_REC_VTX 0x90u
#define P2O_REC_VTX_COUNT 0x94u
#define P2O_REC_UV 0xB0u
#define P2O_REC_COL 0xC0u
#define P2O_REC_TEXDEFS 0xE0u
#define P2O_REC_TEX_COUNT 0xE4u
#define P2O_REC_STRIPS 0x100u
#define P2O_REC_STRIP_COUNT 0x104u
#define P2O_TEXDEF_SIZE 0x90u
#define P2O_TEXDEF_SCALE_U 0x84u
#define P2O_TEXDEF_SCALE_V 0x88u
#define P2O_ENTRY 16u /* a strip's head and each of its vertex records */
/* a vertex record's shorts: the position, normal, texture coordinate,
   colour, material and texture slot indices */
#define P2O_V_POS 2
#define P2O_V_UV 4
#define P2O_V_COL 5
#define P2O_V_TEX 7
/* a strip list longer than this is not the lettering */
#define P2O_STRIP_MAX 4096
/* the BGA file's fields (ico2/seki/include/BgAnimation.h BgaHeader,
   BgaDObjEnt, BgaPtMotion, BgaPtKey) */
#define BGA_DOBJS 0x0Cu
#define BGA_NODE_SIZE 0x48u
#define BGA_NODE_NAME 0x04u
#define BGA_NODE_NEXT 0x24u
#define BGA_NODE_KEY 0x34u
#define BGA_NODE_KEYS 0x38u
#define BGA_NODE_PARENT 0x44u
#define BGA_KEY_SIZE 0x34u
#define BGA_KEY_ROT 0x0Cu
#define BGA_KEY_SCALE 0x18u
/* a screen node: a model drawn unrotated at its position in view space
   (BgAnimation.c bga_ApplyDObject case 10 finds the model by the node's
   name; its matrix walk sets flags.b.screenPos for type 10), the kind the
   title's lettering is (title_start.bga, title_loop.bga, title_end.bga) */
#define BGA_NODE_SCREEN 10
#define BGA_NODES_MAX 4096
#define BGA_DEPTH_MAX 16

static void say(char *why, size_t size, const char *fmt, ...)
{
    va_list ap;

    if (why == NULL || size == 0) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(why, size, fmt, ap);
    va_end(ap);
}

static uint32_t rd32(const uint8_t *f, size_t at)
{
    return (uint32_t)f[at] | (uint32_t)f[at + 1] << 8 | (uint32_t)f[at + 2] << 16 |
           (uint32_t)f[at + 3] << 24;
}

static int16_t rd16(const uint8_t *f, size_t at)
{
    return (int16_t)(uint16_t)((uint32_t)f[at] | (uint32_t)f[at + 1] << 8);
}

static float rdf(const uint8_t *f, size_t at)
{
    const uint32_t u = rd32(f, at);
    float v;

    memcpy(&v, &u, sizeof(v));
    return v;
}

/* whether [at, at + n) lies inside a file of size bytes */
static int inside(size_t size, uint64_t at, uint64_t n)
{
    return at <= size && n <= size - at;
}

void start_letters_mesh_free(LettersMesh *m)
{
    if (m != NULL) {
        free(m->verts);
        memset(m, 0, sizeof(*m));
    }
}

/* the mesh's slot of a part's texture table entry (by name), -1 for none */
static int texSlot(LettersMesh *m, const uint8_t *f, size_t size, uint32_t defs, uint32_t count,
                   int slot)
{
    char name[132];
    uint64_t at;
    int i;

    if (slot < 0 || (uint32_t)slot >= count) {
        return -1;
    }
    at = (uint64_t)defs + (uint64_t)slot * P2O_TEXDEF_SIZE;
    if (!inside(size, at, P2O_TEXDEF_SIZE)) {
        return -1;
    }
    memcpy(name, f + at, sizeof(name) - 1);
    name[sizeof(name) - 1] = '\0';
    for (i = 0; i < m->nTex; i++) {
        if (strcmp(m->texName[i], name) == 0) {
            return i;
        }
    }
    if (m->nTex >= START_LETTERS_MAX_TEX || name[0] == '\0') {
        return -1;
    }
    memcpy(m->texName[m->nTex], name, sizeof(name));
    return m->nTex++;
}

int start_letters_parse_p2o(const uint8_t *f, size_t size, const char *model, LettersOrderFn order,
                            LettersMesh *out, char *why, size_t whySize)
{
    uint32_t tbl, objNum, o, s;
    uint32_t cap = 0, used = 0;
    LettersVert *v = NULL;

    memset(out, 0, sizeof(*out));
    if (f == NULL || size < 0x18 || memcmp(f, P2O_MAGIC, 4) != 0) {
        say(why, whySize, "not a model file (no PS2O tag)");
        return -1;
    }
    tbl = rd32(f, P2O_OBJ_TBL);
    objNum = rd32(f, P2O_OBJ_NUM);
    if (objNum == 0 || !inside(size, tbl, (uint64_t)objNum * 4u)) {
        say(why, whySize, "its part table (%u parts at 0x%X) is outside the file", (unsigned)objNum,
            (unsigned)tbl);
        return -1;
    }
    for (o = 0; o < objNum; o++) {
        const uint32_t rec = rd32(f, tbl + o * 4u);
        uint32_t vtx, vtxCount, uv, col, defs, defCount, strips, stripCount;

        if (!inside(size, rec, P2O_REC_SIZE) ||
            memcmp(f + rec + P2O_REC_MAGIC_AT, P2O_REC_MAGIC, 4) != 0) {
            say(why, whySize, "part %u has no OBJH record", (unsigned)o);
            goto fail;
        }
        vtx = rd32(f, rec + P2O_REC_VTX);
        vtxCount = rd32(f, rec + P2O_REC_VTX_COUNT);
        uv = rd32(f, rec + P2O_REC_UV);
        col = rd32(f, rec + P2O_REC_COL);
        defs = rd32(f, rec + P2O_REC_TEXDEFS);
        defCount = rd32(f, rec + P2O_REC_TEX_COUNT);
        strips = rd32(f, rec + P2O_REC_STRIPS);
        stripCount = rd32(f, rec + P2O_REC_STRIP_COUNT);
        if (vtxCount > START_LETTERS_MAX_VERTS || !inside(size, vtx, (uint64_t)vtxCount * 16u)) {
            say(why, whySize, "part %u: its %u positions are outside the file", (unsigned)o,
                (unsigned)vtxCount);
            goto fail;
        }
        if (stripCount > P2O_STRIP_MAX || !inside(size, strips, (uint64_t)stripCount * 4u)) {
            say(why, whySize, "part %u: its strip table (%u) is outside the file", (unsigned)o,
                (unsigned)stripCount);
            goto fail;
        }
        if (defCount > (uint32_t)START_LETTERS_MAX_TEX * 4u) {
            defCount = 0; /* not the lettering's: drawn untextured, never read past the file */
        }
        for (s = 0; s < stripCount; s++) {
            uint64_t at = rd32(f, strips + s * 4u);
            int lists = 0;

            /* the strip list: a head (its count first), its vertex records;
               a count under 3 ends it (pac_makeStrip's loop) */
            while (inside(size, at, P2O_ENTRY) && lists++ < P2O_STRIP_MAX) {
                const int n = rd16(f, (size_t)at);
                short rec16[P2O_STRIP_MAX / 16 * 8];
                const uint8_t *r;
                int k, slot;

                if (n < 3) {
                    break;
                }
                if (n > P2O_STRIP_MAX / 16 ||
                    !inside(size, at + P2O_ENTRY, (uint64_t)n * P2O_ENTRY)) {
                    say(why, whySize, "part %u strip %u: %d entries run past the file", (unsigned)o,
                        (unsigned)s, n);
                    goto fail;
                }
                r = f + at + P2O_ENTRY;
                for (k = 0; k < n * 8; k++) {
                    rec16[k] = rd16(r, (size_t)k * 2u);
                }
                slot = texSlot(out, f, size, defs, defCount, rec16[P2O_V_TEX]);
                if (used + (uint32_t)(n - 2) * 3u > cap) {
                    uint32_t want = cap ? cap * 2u : 1024u;
                    LettersVert *nv;

                    while (want < used + (uint32_t)(n - 2) * 3u) {
                        want *= 2u;
                    }
                    if (want > START_LETTERS_MAX_VERTS * 3u ||
                        (nv = realloc(v, (size_t)want * sizeof(*v))) == NULL) {
                        say(why, whySize, "too many triangles (or no memory)");
                        goto fail;
                    }
                    v = nv;
                    cap = want;
                }
                {
                    LettersVert sv[P2O_STRIP_MAX / 16];

                    for (k = 0; k < n; k++) {
                        const int e = order != NULL ? order(model, rec16 + P2O_V_POS, 8, n, k) : k;
                        const short *q = rec16 + (e >= 0 && e < n ? e : k) * 8;
                        const int pi = q[P2O_V_POS];
                        LettersVert *d = &sv[k];
                        float su = 1.0f, sv_ = 1.0f;

                        if (pi < 0 || (uint32_t)pi >= vtxCount) {
                            say(why, whySize, "part %u strip %u: position %d of %u", (unsigned)o,
                                (unsigned)s, pi, (unsigned)vtxCount);
                            goto fail;
                        }
                        d->x = rdf(f, vtx + (size_t)pi * 16u);
                        d->y = rdf(f, vtx + (size_t)pi * 16u + 4u);
                        d->z = rdf(f, vtx + (size_t)pi * 16u + 8u);
                        if (!isfinite(d->x) || !isfinite(d->y) || !isfinite(d->z)) {
                            say(why, whySize, "part %u: position %d is not a number", (unsigned)o,
                                pi);
                            goto fail;
                        }
                        d->u = d->v = 0.0f;
                        d->tex = (int16_t)slot;
                        if (slot >= 0 && uv != 0 && q[P2O_V_UV] >= 0 &&
                            inside(size, (uint64_t)uv + (uint64_t)q[P2O_V_UV] * 16u, 8u)) {
                            const uint64_t ta =
                                (uint64_t)defs + (uint64_t)q[P2O_V_TEX] * P2O_TEXDEF_SIZE;
                            if (q[P2O_V_TEX] >= 0 && inside(size, ta, P2O_TEXDEF_SIZE)) {
                                su = rdf(f, (size_t)ta + P2O_TEXDEF_SCALE_U);
                                sv_ = rdf(f, (size_t)ta + P2O_TEXDEF_SCALE_V);
                            }
                            d->u = rdf(f, uv + (size_t)q[P2O_V_UV] * 16u) * su;
                            d->v = rdf(f, uv + (size_t)q[P2O_V_UV] * 16u + 4u) * sv_;
                            if (!isfinite(d->u) || !isfinite(d->v)) {
                                d->u = d->v = 0.0f;
                            }
                        }
                        if (col != 0 && q[P2O_V_COL] >= 0 &&
                            inside(size, (uint64_t)col + (uint64_t)q[P2O_V_COL] * 4u, 4u)) {
                            memcpy(d->rgb, f + col + (size_t)q[P2O_V_COL] * 4u, 3);
                        } else {
                            d->rgb[0] = d->rgb[1] = d->rgb[2] = 128;
                        }
                    }
                    for (k = 2; k < n; k++) {
                        v[used++] = sv[k - 2];
                        v[used++] = sv[k - 1];
                        v[used++] = sv[k];
                    }
                }
                at += P2O_ENTRY + (uint64_t)n * P2O_ENTRY;
            }
        }
    }
    if (used == 0) {
        say(why, whySize, "no triangle in its %u part%s", (unsigned)objNum, objNum == 1 ? "" : "s");
        goto fail;
    }
    out->verts = v;
    out->nTris = used / 3u;
    return 0;
fail:
    free(v);
    memset(out, 0, sizeof(*out));
    return -1;
}

/* --- the placement ---------------------------------------------------------- */

typedef struct BgaNode {
    uint32_t at;
    int num, parent;
} BgaNode;

/* a node's last key into pos, scale and rot (none: still, scale 1) */
static void lastKey(const uint8_t *b, size_t size, uint32_t node, float pos[3], float scale[3],
                    float rot[3])
{
    const uint32_t key = rd32(b, node + BGA_NODE_KEY);
    const int32_t n = (int32_t)rd32(b, node + BGA_NODE_KEYS);
    int i;

    for (i = 0; i < 3; i++) {
        pos[i] = rot[i] = 0.0f;
        scale[i] = 1.0f;
    }
    if (n <= 0 || n > 65536 ||
        !inside(size, (uint64_t)key + (uint64_t)(n - 1) * BGA_KEY_SIZE, BGA_KEY_SIZE)) {
        return;
    }
    {
        const size_t k = (size_t)key + (size_t)(n - 1) * BGA_KEY_SIZE;

        for (i = 0; i < 3; i++) {
            const float p = rdf(b, k + (size_t)i * 4u);
            const float r = rdf(b, k + BGA_KEY_ROT + (size_t)i * 4u);
            const float s = rdf(b, k + BGA_KEY_SCALE + (size_t)i * 4u);

            pos[i] = isfinite(p) ? p : 0.0f;
            rot[i] = isfinite(r) ? r : 0.0f;
            /* a scale of 0 (a node whose third triple is no scale) draws
               nothing: read as 1 */
            scale[i] = isfinite(s) && fabsf(s) > 1e-6f ? s : 1.0f;
        }
    }
}

int start_letters_parse_bga(const uint8_t *b, size_t size, const char *const *names, int n,
                            LettersPlace *places)
{
    BgaNode *nodes;
    int count = 0, found = 0, i, j;
    uint32_t at;

    if (b == NULL || size < 0x28 || memcmp(b, "BGA", 3) != 0) {
        return -1;
    }
    nodes = malloc(sizeof(*nodes) * BGA_NODES_MAX);
    if (nodes == NULL) {
        return 0;
    }
    at = rd32(b, BGA_DOBJS);
    while (at != 0 && inside(size, at, BGA_NODE_SIZE) && count < BGA_NODES_MAX) {
        nodes[count].at = at;
        nodes[count].num = (int)(uint16_t)rd16(b, at + 2u);
        nodes[count].parent = rd16(b, at + BGA_NODE_PARENT);
        count++;
        at = rd32(b, at + BGA_NODE_NEXT);
    }
    for (j = 0; j < n; j++) {
        if (places[j].found) {
            continue;
        }
        for (i = 0; i < count; i++) {
            const uint32_t a = nodes[i].at;
            char name[33];

            memcpy(name, b + a + BGA_NODE_NAME, 32);
            name[32] = '\0';
            if ((int)(uint16_t)rd16(b, a) != BGA_NODE_SCREEN || strcmp(name, names[j]) != 0) {
                continue;
            }
            {
                float pos[3], scale[3], rot[3];
                int cur = i, depth, c;

                lastKey(b, size, a, places[j].pos, places[j].scale, places[j].rot);
                /* through the parents: parent place + parent scale * child */
                for (depth = 0; depth < BGA_DEPTH_MAX && nodes[cur].parent >= 0; depth++) {
                    int p = -1;

                    for (c = 0; c < count; c++) {
                        if (nodes[c].num == nodes[cur].parent) {
                            p = c;
                            break;
                        }
                    }
                    if (p < 0 || p == cur) {
                        break;
                    }
                    lastKey(b, size, nodes[p].at, pos, scale, rot);
                    for (c = 0; c < 3; c++) {
                        places[j].pos[c] = pos[c] + scale[c] * places[j].pos[c];
                        places[j].scale[c] *= scale[c];
                    }
                    cur = p;
                }
            }
            places[j].found = 1;
            found++;
            break;
        }
    }
    free(nodes);
    return found;
}
