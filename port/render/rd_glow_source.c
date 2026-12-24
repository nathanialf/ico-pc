/* rd_glow_source.c: with the glow switched off (Options > Effects > Glow),
 * what a room marks as a light source keeps its own light
 * (docs/port/RENDER_POST.md, "The light sources with the glow off").
 *
 * The disc marks a surface as a light source by its texture (the TIM2 user
 * header's SHINE 1, ico2/seki/include/Texture.h Tim2Ext.shine):
 * RegistPacket.c regGetShinePri sends its mesh to list 7, where the glow
 * (staticBlur.c makeFullScreenFlareBefore) has bound WORK2.  Such a mesh is
 * never drawn into the picture: only its light is, WORK2 blurred and added.
 * Without the glow nothing binds a buffer, so the mesh itself, a dark flat
 * sheet, was drawn over the picture (issue 243's grey sky).
 *
 * So with the glow off list 7's meshes are drawn into the picture as light:
 * tested against its depth, added to its RGB with the weight the glow's
 * chain gives a flat source, computed in the pixel shader
 * (vu_common.hlsli vu_source_out), SCENE's alpha masked and no depth written.
 * They join the pass lists 3 to 6 left open (the crack fill waits for them,
 * rd__glow_source_in_pass), so what they cost is their own pixels, and a
 * surface out of view or behind a wall costs nothing.
 *
 * The glow's buffer keeps one surface a pixel, the nearest.  Where two could
 * fall on one pixel (the triangles compared as they are recorded, below) the
 * meshes are recorded twice: their depth alone, then their light, which only
 * the nearest passes.  That writes SCENE's depth, so the crack fill goes
 * before them and the pass begins again.  In a room with the depth of field
 * they are recorded after it, as the glow's light is.
 *
 * In a frame with no such mesh the opening commands are made RDC_NOP: the
 * frame is the one without them. */
#include <math.h>

#include "rd_glow_source.h"
#include "rd_mesh.h"
#include "shader_consts.h"

static struct {
    bool open;
    uint32_t frame; /* the frame being recorded */
    int list;
    uint32_t from, to; /* the opening commands, [from, to) in the list */
    uint32_t close;    /* the end of the surfaces' commands, [to, close) */
    uint32_t meshes, tris;
    int layer; /* RD_GLOW_LAYER_* */
} s_gs;

/* ------------------------------------------------------- the replay's side */

int rd__glow_source_state(const RdStateBlock *s, RdStateBlock *own)
{
    const uint32_t mark = s->ds.fbmsk;
    if (mark != RD_FBMSK_SOURCE_LIGHT && mark != RD_FBMSK_SOURCE_DEPTH) {
        return RD_GLOW_SOURCE_NONE;
    }
    *own = *s;
    RdDrawState *d = &own->ds;
    if (mark == RD_FBMSK_SOURCE_DEPTH) {
        d->abe = 0; /* no colour written: a cut's pass is its kick's */
        return RD_GLOW_SOURCE_DEPTH;
    }
    /* what the draw leaves on a buffer of 0 is Cs times the factor: 1.0
       (FIX 128) where it does not blend, FIX or As where it does (code 36's
       cut triangles always do) */
    const uint8_t b = d->blend;
    const bool fix = b == RD_BLEND_CS_FIX_ADD_CD || b == RD_BLEND_LERP_FIX;
    if (!d->abe) {
        d->blendFix = 128;
        d->pabe = 0;
    }
    d->blend = !d->abe || fix ? RD_BLEND_CS_FIX_ADD_CD : RD_BLEND_CS_AS_ADD_CD;
    d->abe = 1;
    d->fba = 0;
    d->colclamp = 1;
    d->zwrite = RD_ZWRITE_OFF;
    d->test.date = RD_DATE_OFF;
    return RD_GLOW_SOURCE_LIGHT;
}

bool rd__glow_source_in_pass(const RdCmd *c, const RdStateBlock *st)
{
    const uint32_t scene = RD_TARGET_SCENE + 1u;
    const RdDrawState *d = &st->ds;
    const RdTexRec *t = d->texEnabled ? rd__tex_rec(st->tex) : NULL;
    return c->type == RDC_MESH && d->fbmsk == RD_FBMSK_SOURCE_LIGHT && d->zwrite == RD_ZWRITE_OFF &&
           st->color == scene && st->depth == scene && d->test.date == RD_DATE_OFF &&
           !(t && t->kind == RD_TEXKIND_TARGET);
}

/* the words vu_source_lean_ps holds as constants (common.hlsli ICO_VU_LEAN);
   the factor's, FIX_FACTOR and PABE, it reads (vu_source_out) */
static bool leanState(const IcoDrawCB *cb)
{
    const uint32_t held = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_DECAL |
                          (uint32_t)ICO_DF_TCC_RGBA | (uint32_t)ICO_DF_FBA | (uint32_t)ICO_DF_DATE |
                          (uint32_t)ICO_DF_DATM | (uint32_t)ICO_DF_PLANE | (uint32_t)ICO_DF_GS_LOD |
                          (uint32_t)ICO_DF_NEAREST | (uint32_t)ICO_DF_GS_BILINEAR_GRID |
                          (uint32_t)ICO_DF_DATE_DST;
    const uint32_t want = (uint32_t)ICO_DF_TEXTURED | (uint32_t)ICO_DF_TCC_RGBA;
    return (cb->mode[0] & held) == want && (cb->mode[1] >> 8) == 0u &&
           (cb->mode[2] & 0x100u) == 0u && cb->scale[2] == 0.0f;
}

void rd__glow_source_pass(RdPipeKeyInt *key, RhiPipeline *pipe, const IcoDrawCB *cb)
{
    if (key->fs != RD_FS_VU_SOURCE) {
        return;
    }
    if (!leanState(cb)) {
        static bool said;
        if (!said) {
            said = true;
            rd__log("glow off: a light source drawn by the general shader (vu_source_ps), not the "
                    "lean one: its state is not the lean one's (flags %x, texel %x, test %x, crop "
                    "%g; reported once)",
                    (unsigned)cb->mode[0], (unsigned)cb->mode[1], (unsigned)cb->mode[2],
                    (double)cb->scale[2]);
        }
        return;
    }
    RdPipeKeyInt k = *key;
    k.fs = RD_FS_VU_SOURCE_LEAN;
    const RhiPipeline p = rd__get_pipeline(&k);
    if (p.id) {
        *key = k;
        *pipe = p;
    }
}

uint32_t rd__glow_source_keys(RdPipeKeyInt *out, uint32_t max, uint32_t n, uint8_t prog, uint8_t vs)
{
    for (int depth = 0; depth < 2; depth++) {
        RdStateBlock s, own;
        rd__reset_state_block(&s);
        s.ds.test = rd_test_from_gs(RD_TEST_Z_GEQUAL);
        s.ds.fbmsk = depth ? RD_FBMSK_SOURCE_DEPTH : RD_FBMSK_SOURCE_LIGHT;
        s.ds.colorMask = depth ? 0x0 : 0x7;
        s.ds.zwrite = RD_ZWRITE_ON;
        (void)rd__glow_source_state(&s, &own);
        RdDrawPass dp[2], nd[4];
        int np = rd__plan_screen_draw(&own, RD_PRIM_TRIANGLES, RD_SPACE_WORLD, RHI_FMT_RGBA8_UNORM,
                                      RHI_FMT_D32F_S8, dp);
        for (int i = 0; i < np; i++) {
            dp[i].key.gs.program = prog;
            dp[i].key.vs = vs;
            dp[i].key.fs = depth ? RD_FS_VU : RD_FS_VU_SOURCE;
        }
        np = rd__expand_no_dual(dp, np, nd);
        for (int i = 0; i < np; i++) {
            RdPipeKeyInt k = nd[i].key;
            n = rd__add_pipe_key(out, max, n, &k);
            if (depth) {
                n = rd__vu_pixel_fs_enum(out, max, n, &k); /* rd_pixel_plan.c */
            } else {
                k.fs = RD_FS_VU_SOURCE_LEAN;
                n = rd__add_pipe_key(out, max, n, &k);
            }
        }
    }
    return n;
}

/* --------------------------------------- one surface a pixel, or more */

static double dot3(const double a[3], const double b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static double len3(const double a[3])
{
    return sqrt(dot3(a, a));
}

/* the plane through the eye and rays a and b, unit length; false: one ray */
static bool edgePlane(double e[3], const double a[3], const double b[3])
{
    e[0] = a[1] * b[2] - a[2] * b[1];
    e[1] = a[2] * b[0] - a[0] * b[2];
    e[2] = a[0] * b[1] - a[1] * b[0];
    const double l = len3(e);
    if (!(l > 1e-12 * len3(a) * len3(b))) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        e[i] /= l;
    }
    return true;
}

bool rd__glow_tri(RdGlowTri *t, const double v[3][3])
{
    memcpy(t->v, v, sizeof(t->v));
    for (int i = 0; i < 3; i++) {
        if (!edgePlane(t->e[i], v[i], v[(i + 1) % 3])) {
            return false;
        }
        const double s = dot3(t->e[i], v[(i + 2) % 3]);
        if (fabs(s) <= 1e-9 * len3(v[(i + 2) % 3])) {
            return false;
        }
        for (int k = 0; s < 0.0 && k < 3; k++) {
            t->e[i][k] = -t->e[i][k];
        }
    }
    return true;
}

/* every ray of v (n of them) on or past the far side of plane e: 1e-4 is a
   25th of a GS pixel at the picture's edge, so neighbours that meet at an
   edge pass */
static bool beyond(const double e[3], const double (*v)[3], int n)
{
    for (int i = 0; i < n; i++) {
        if (dot3(e, v[i]) > 1e-4 * len3(v[i])) {
            return false;
        }
    }
    return true;
}

bool rd__glow_tris_overlap(const RdGlowTri *a, const RdGlowTri *b)
{
    /* two convex cones from the eye are apart exactly when a plane through
       an edge of one parts them (behind the eye too: no divide by w) */
    for (int i = 0; i < 3; i++) {
        if (beyond(a->e[i], b->v, 3) || beyond(b->e[i], a->v, 3)) {
            return false;
        }
    }
    return true;
}

/* outside the picture, a tenth of it to spare for a picture between two ticks */
static bool offPicture(const RdGlowTri *t)
{
    static const double edge[4][3] = {{1, 0, 1.1}, {-1, 0, 1.1}, {0, 1, 1.1}, {0, -1, 1.1}};
    for (int i = 0; i < 4; i++) {
        if (beyond(edge[i], t->v, 3)) {
            return true;
        }
    }
    return false;
}

static RdGlowTri s_tri[RD_GLOW_LAYER_TRIS];

/* mesh command c's triangles on the picture appended to s_tri and compared
   with those before them: RD_GLOW_LAYER_ONE while no two overlap */
static int layerMesh(const RdFrame *f, const RdCmd *c, const RdStateBlock *st, uint32_t *n)
{
    if (c->type == RDC_MESH && rd__mesh_update_kept(c->u[0])) {
        rd__texlock_wait(); /* rewritten in this tick: its new shape is the one drawn */
    }
    const RdMeshRec *m = c->type == RDC_MESH ? rd__mesh_rec(c->u[0]) : NULL;
    if (!m || !m->vu || !m->stream || !m->index || !m->qwPerVertex || !st->gsW || !st->gsH ||
        c->u[2] < sizeof(RdVuPayload) + sizeof(RdVuBlock) ||
        (uint64_t)c->u[1] + c->u[2] > f->payloadSize) {
        return RD_GLOW_LAYER_SHAPE;
    }
    RdVuPayload p;
    float mem[36][4];
    memcpy(&p, f->payload + c->u[1], sizeof(p));
    memcpy(mem, f->payload + c->u[1] + sizeof(p), sizeof(mem));
    if (p.prog > RD_PROG_REFLECT) {
        return RD_GLOW_LAYER_SHAPE;
    }
    for (uint32_t i = 0; i + 3u <= m->indexCount; i += 3u) {
        double v[3][3];
        for (uint32_t k = 0; k < 3u; k++) {
            const uint32_t x = m->index[i + k] & ICO_VU_INDEX_MASK;
            const uint32_t kick = x >> 2, corner = x & 3u;
            if (corner > 2u || kick < 2u || kick - 2u + corner >= m->vertexCount) {
                return RD_GLOW_LAYER_SHAPE;
            }
            const float *q = m->stream[(size_t)(kick - 2u + corner) * m->qwPerVertex];
            /* code 36 reads the vertex's own w (rd_vis.c) */
            if (p.clip == RD_VU_CLIP_SCISSOR && q[3] != 1.0f) {
                return RD_GLOW_LAYER_SHAPE;
            }
            double h[4];
            for (int l = 0; l < 4; l++) {
                h[l] = (double)mem[16][l] * q[0] + (double)mem[17][l] * q[1] +
                       (double)mem[18][l] * q[2] + (double)mem[19][l];
            }
            v[k][0] = (h[0] - 2048.0 * h[3]) * 2.0 / st->gsW;
            v[k][1] = (h[1] - 2048.0 * h[3]) * 2.0 / st->gsH;
            v[k][2] = h[3];
            if (!isfinite(v[k][0]) || !isfinite(v[k][1]) || !isfinite(v[k][2])) {
                return RD_GLOW_LAYER_SHAPE;
            }
        }
        RdGlowTri t;
        if (!rd__glow_tri(&t, (const double (*)[3])v) || offPicture(&t)) {
            continue;
        }
        for (uint32_t k = 0; k < *n; k++) {
            if (rd__glow_tris_overlap(&t, &s_tri[k])) {
                return RD_GLOW_LAYER_OVERLAP;
            }
        }
        if (*n == RD_GLOW_LAYER_TRIS) {
            return RD_GLOW_LAYER_MANY;
        }
        s_tri[(*n)++] = t;
    }
    return RD_GLOW_LAYER_ONE;
}

/* ----------------------------------------------------- the record's side */

static RdCmdList *openList(void)
{
    RdFrame *f = g_rd.recIndex >= 0 ? &g_rd.frames[g_rd.recIndex] : NULL;
    return f && s_gs.open && f->number == s_gs.frame && s_gs.to <= f->lists[s_gs.list].count
               ? &f->lists[s_gs.list]
               : NULL;
}

void rd_glow_source_begin(void)
{
    const RdFrame *f = g_rd.recIndex >= 0 ? &g_rd.frames[g_rd.recIndex] : NULL;

    s_gs.open = false;
    if (f) {
        s_gs.frame = f->number;
        s_gs.list = rd_current_list();
        s_gs.from = s_gs.to = f->lists[s_gs.list].count;
        s_gs.open = true;
    }
}

/* the mark and the depth write the draws after it take */
static void pushMark(uint32_t mark, uint8_t zwrite)
{
    RdCmd *c = rd__push(RDC_COLORMASK);
    if (c) {
        c->u[0] = mark;
    }
    c = rd__push(RDC_ZWRITE);
    if (c) {
        c->b[0] = zwrite;
    }
}

void rd_glow_source_ready(void)
{
    if (openList()) {
        pushMark(RD_FBMSK_SOURCE_LIGHT, RD_ZWRITE_OFF);
        s_gs.to = openList()->count;
    }
}

static bool isSurface(const RdCmd *c)
{
    return c->type == RDC_MESH || c->type == RDC_SKINNED || c->type == RDC_GRID;
}

static void takeBack(RdCmdList *cl, uint32_t from, uint32_t to)
{
    for (uint32_t i = from; i < to; i++) {
        memset(&cl->cmds[i], 0, sizeof(cl->cmds[i]));
        cl->cmds[i].type = RDC_NOP;
    }
}

/* the opening [from, to) and the surfaces' commands [to, close) recorded again
   at the list's end; with depth, the surfaces twice: their depth, then their
   light.  Z write on over both (the plan takes it off the light's): the two
   draws of a mesh differ in the mark alone, so they take the same vertex
   path.  The first copy's draws go, its state stays */
static void again(RdCmdList *cl, bool depth)
{
    const int list = g_rd.list;

    g_rd.list = s_gs.list;
    for (uint32_t i = s_gs.from; i < s_gs.to; i++) {
        RdCmd *c = rd__push(RDC_NOP);
        if (c) {
            *c = cl->cmds[i];
        }
    }
    for (int k = depth ? 0 : 1; k < 2; k++) {
        if (depth) {
            pushMark(k ? RD_FBMSK_SOURCE_LIGHT : RD_FBMSK_SOURCE_DEPTH, RD_ZWRITE_ON);
        }
        for (uint32_t i = s_gs.to; i < s_gs.close; i++) {
            RdCmd *c = rd__push(RDC_NOP);
            if (c) {
                *c = cl->cmds[i];
            }
        }
    }
    g_rd.list = list;
    for (uint32_t i = s_gs.to; i < s_gs.close; i++) {
        if (isSurface(&cl->cmds[i])) {
            takeBack(cl, i, i + 1u);
        }
    }
}

void rd_glow_source_close(void)
{
    RdCmdList *cl = openList();
    RdStateBlock st;
    uint32_t others = 0;

    if (!cl) {
        return;
    }
    const RdFrame *f = &g_rd.frames[g_rd.recIndex];
    s_gs.close = cl->count;
    s_gs.meshes = s_gs.tris = 0;
    s_gs.layer = RD_GLOW_LAYER_ONE;
    memset(&st, 0, sizeof(st));
    for (uint32_t i = s_gs.from; i < s_gs.close; i++) {
        RdCmd *c = &cl->cmds[i];
        if (rd__apply_state(&st, c) || c->type == RDC_NOP) {
            continue;
        }
        if (!isSurface(c)) {
            others++; /* it has no place in the picture */
            takeBack(cl, i, i + 1u);
            continue;
        }
        s_gs.meshes++;
        if (s_gs.layer == RD_GLOW_LAYER_ONE) {
            s_gs.layer = layerMesh(f, c, &st, &s_gs.tris);
        }
    }
    static bool saidOther;
    if (others && !saidOther) {
        saidOther = true;
        rd__log("glow off: %u draws among this room's light sources are no surfaces and are not "
                "drawn (frame %u; reported once)",
                (unsigned)others, (unsigned)s_gs.frame);
    }
    if (!s_gs.meshes) {
        takeBack(cl, s_gs.from, s_gs.close);
        s_gs.open = false;
        return;
    }
    /* what the list draws next (the depth of field) writes the whole pixel */
    const int list = g_rd.list;
    g_rd.list = s_gs.list;
    pushMark(0, RD_ZWRITE_ON);
    g_rd.list = list;
}

bool rd_glow_source_end(void)
{
    RdCmdList *cl = openList();
    RdStateBlock st;
    bool after = false;

    s_gs.open = false;
    if (!cl) {
        return false;
    }
    memset(&st, 0, sizeof(st));
    for (uint32_t i = s_gs.close; i < cl->count && !after; i++) {
        after = !rd__apply_state(&st, &cl->cmds[i]) && cl->cmds[i].type != RDC_NOP;
    }
    /* the glow's light is added after the depth of field, which would
       spread it: so is theirs */
    const bool depth = s_gs.layer != RD_GLOW_LAYER_ONE;
    if (after || depth) {
        again(cl, depth);
    }
    static bool said[RD_GLOW_LAYER_COUNT][2];
    if (!said[s_gs.layer][after]) {
        static const char *const kHow[RD_GLOW_LAYER_COUNT] = {
            "no two overlap on the screen, so they are added in the picture's open pass",
            "two overlap on the screen, so their depth is drawn first, in a pass of their own",
            "too many are on the screen to compare, so their depth is drawn first, in a pass of "
            "their own",
            "one's triangles are not known, so their depth is drawn first, in a pass of their "
            "own"};
        said[s_gs.layer][after] = true;
        rd__log("glow off: this room marks surfaces as light sources: their own light is added to "
                "the picture without the glow around them (frame %u, %u meshes, %u triangles on "
                "the screen compared: %s%s; each form reported once)",
                (unsigned)s_gs.frame, (unsigned)s_gs.meshes, (unsigned)s_gs.tris, kHow[s_gs.layer],
                after ? ", after the depth of field" : "");
    }
    return true;
}
