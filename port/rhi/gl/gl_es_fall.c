/* gl_es_fall.c: the OpenGL ES replacements for a device that lacks a
 * feature the backend otherwise takes from an extension or a limit
 * (gl_internal.h "gl_es_fall.c"; docs/port/BACKENDS.md, "OpenGL ES",
 * "Replacements").  Chosen once at the start from the requirement check
 * (gl_device.c gl_check_version_es -> gl_es_fall_start), each logged; on a
 * device with every feature none of this runs (g_gl.esFall 0). */
#include "gl_internal.h"
#include "../rhi_start_note.h"
#include "gl_es_needs.h"
#include "rhi_gl.h"
#include <stdlib.h>
#include <string.h>

_Static_assert(GL_ES_FALL_BUFFER_COPIES == RHI_GL_ES_FALL_BUFFERS,
               "one bit for the buffers' copies");

/* the vertex textures' units: unit 1 + the ES storage point (unit 0 is the
 * scratch unit, the bind groups' textures are at 16 + t: gl_internal.h) */
#define GL_ES_FALL_UNIT_BASE 1u
/* the uniform location of point 0's base element (the ES texts declare no
 * other uniform outside a block) */
#define GL_ES_FALL_LOCATION_BASE 0u
/* the widest vertex texture (texels; a power of two at most the device's
 * GL_MAX_TEXTURE_SIZE) */
#define GL_ES_FALL_WIDTH_MAX 4096u
/* the vertex texture points a program may read (gl_es_bind.h) */
#define GL_ES_FALL_POINTS GL_ES_STORAGE_POINT_COUNT
/* the stale ranges a buffer's vertex texture keeps apart (more are merged) */
#define GL_ES_FALL_STALE ((uint32_t)(sizeof(((GlBuffer *)0)->staleLo) / sizeof(uint64_t)))

static unsigned fall_switches(unsigned what);
static bool fall_btex(GlBuffer *b, uint32_t unit, uint64_t offset, uint64_t size, uint32_t *base);

static struct {
    /* the storage range bound at each ES point (gl_cmd.c gl_bind_groups) */
    GLuint name[GL_ES_FALL_POINTS];
    uint64_t offset[GL_ES_FALL_POINTS], size[GL_ES_FALL_POINTS];
    /* GL buffer name -> pool id (open addressing, 0 empty, ~0 removed) */
    GLuint *keys;
    uint32_t *ids;
    uint32_t cap, used;
    /* the device's limits read at the start */
    GLint maxTexture, vertexUnits;
    /* the first of each kind of rewrite and of each fault, said once */
    bool saidText[2], saidBig, saidUnknown, saidOffset, saidSent, saidTexture, saidIndices;
    /* GL_ES_FALL_BUFFER_TEX: the largest buffer texture (bytes), its offset
     * alignment, said once each */
    uint64_t btexMax, btexAlign;
    bool saidBtex, saidBtexCut;
    char btexWhy[96]; /* the buffer textures' limits, or why none */
    uint32_t refused;
    /* the tests' counts (rhi_gl_es_fall_counts) */
    RhiGlEsFallCounts counts;
} s;

/* ------------------------------------------------------------- start */
bool gl_es_fall_start(unsigned what)
{
    free(s.keys);
    free(s.ids);
    memset(&s, 0, sizeof(s));
    if (gl_profile_es() && g_gl.major >= 3 && glf.GetIntegerv) {
        what |= fall_switches(what); /* the context's, at its requirement check */
    }
    s.counts.used = what;
    g_gl.esFall = what;
    g_gl.esFallShift = 0;
    if (!what) {
        return true;
    }
    glf.GetIntegerv(GL_MAX_TEXTURE_SIZE, &s.maxTexture);
    glf.GetIntegerv(GL_MAX_VERTEX_TEXTURE_IMAGE_UNITS, &s.vertexUnits);
    if (what & GL_ES_FALL_NOPERSPECTIVE) {
        GL_LOG_DIRECT(
            "OpenGL ES replacement: noperspective varyings: no "
            "GL_NV_shader_noperspective_interpolation, so the shaders that draw the 2D "
            "and the sprites are rewritten as they are made: each screen-space varying "
            "interpolated with perspective (times w at the vertex) and taken back per "
            "pixel (times gl_FragCoord.w); it costs a multiply per varying, and the "
            "pixels can differ from the exact ones by the rounding (docs/port/DIVERGENCES.md)");
    }
    if (what & GL_ES_FALL_VERTEX_BLOCKS) {
        unsigned shift = 0;
        while ((2u << shift) <= GL_ES_FALL_WIDTH_MAX && (GLint)(2u << shift) <= s.maxTexture) {
            shift++;
        }
        g_gl.esFallShift = shift;
        if (s.vertexUnits < (GLint)GL_ES_FALL_POINTS) {
            GL_LOG_DIRECT("OpenGL ES 3.%d context: refused: the vertex shaders' storage blocks "
                          "(%d offered, %d needed) cannot go through textures either: the vertex "
                          "stage has %d texture units",
                          g_gl.minor, g_gl.vertexStorageBlocks, GL_ES_VERTEX_STORAGE_NEEDED,
                          s.vertexUnits);
            rhi_start_note("opengles", "the graphics driver offers OpenGL ES without the vertex "
                                       "storage the game needs (the log names it)");
            return false;
        }
        if (what & GL_ES_FALL_BUFFER_TEX) {
            GL_LOG_DIRECT("OpenGL ES replacement: vertex storage blocks: the device offers %d, the "
                          "VU vertex shaders read up to %d, so a shader that reads more reads its "
                          "data through buffer textures over the buffers themselves "
                          "(usamplerBuffer, RGBA32UI, units %u to %u; %s): nothing copied; the "
                          "same bytes as the storage blocks",
                          g_gl.vertexStorageBlocks, GL_ES_VERTEX_STORAGE_NEEDED,
                          GL_ES_FALL_UNIT_BASE, GL_ES_FALL_UNIT_BASE + GL_ES_FALL_POINTS - 1u,
                          s.btexWhy);
        } else {
            GL_LOG_DIRECT(
                "OpenGL ES replacement: vertex storage blocks: the device offers %d, the VU "
                "vertex shaders read up to %d, so a shader that reads more reads its data "
                "through RGBA32UI textures %u texels wide (%s) (units %u to %u, %d vertex units, "
                "largest texture %d): the buffers' written ranges are copied into those "
                "textures before the draws that read them, uploads every frame (the bytes "
                "are in the 10 s line); the same bytes as the storage blocks",
                g_gl.vertexStorageBlocks, GL_ES_VERTEX_STORAGE_NEEDED, 1u << shift, s.btexWhy,
                GL_ES_FALL_UNIT_BASE, GL_ES_FALL_UNIT_BASE + GL_ES_FALL_POINTS - 1u, s.vertexUnits,
                s.maxTexture);
        }
    }
    if (what & GL_ES_FALL_BUFFER_COPIES) {
        const bool es = gl_profile_es();
        GL_LOG_DIRECT("%s replacement: buffer storage: no %s, so no "
                      "persistently mapped buffers: each upload and read-back buffer keeps a copy "
                      "in memory, the written ranges sent to the GPU (glBufferSubData) before the "
                      "draws and copies that read them, uploads every frame (the bytes are in the "
                      "10 s line), and a read-back copied out at each map; the same bytes",
                      es ? "OpenGL ES" : "OpenGL",
                      es ? "GL_EXT_buffer_storage" : "GL_ARB_buffer_storage");
    }
    return true;
}

/* ------------------------------------------------------- shader texts */
char *gl_es_fall_text(char *text, bool vertex, const char *name, uint32_t *points, bool *wrapped)
{
    *points = 0;
    *wrapped = false;
    const unsigned textFall =
        g_gl.esFall & (GL_ES_FALL_NOPERSPECTIVE | GL_ES_FALL_VERTEX_BLOCKS | GL_ES_FALL_RECORD_TEX);
    if (!text || !textFall) {
        return text;
    }
    RhiGlEsFall f;
    memset(&f, 0, sizeof(f));
    f.what = (textFall & ~(unsigned)GL_ES_FALL_RECORD_TEX) |
             ((textFall & GL_ES_FALL_RECORD_TEX) ? (unsigned)RHI_GL_ES_FALL_ONLY_BLOCK : 0u);
    f.bufferTex = (g_gl.esFall & GL_ES_FALL_BUFFER_TEX) != 0;
    f.only = (textFall & GL_ES_FALL_RECORD_TEX) ? "vu_rec_buf" : NULL;
    f.vertexBlocks = g_gl.vertexStorageBlocks;
    f.texShift = g_gl.esFallShift;
    f.unitBase = GL_ES_FALL_UNIT_BASE;
    f.locationBase = GL_ES_FALL_LOCATION_BASE;
    RhiGlEsFallDone d;
    char *out = rhi_gl_glsl_es_fall(text, vertex, &f, &d);
    if (!out) {
        if (gl_log_rate(&s.refused)) {
            GL_LOG("shader %s: refused: its OpenGL ES text cannot be rewritten for this device: %s",
                   name, d.error ? d.error : "no memory");
        }
        return NULL;
    }
    static const unsigned kinds[2] = {GL_ES_FALL_NOPERSPECTIVE, GL_ES_FALL_VERTEX_BLOCKS};
    for (int k = 0; k < 2; k++) {
        if ((d.done & kinds[k]) && !s.saidText[k]) {
            s.saidText[k] = true;
            GL_LOG("OpenGL ES replacement ran: the first shader rewritten for %s: %s (%u %s)",
                   k == 0 ? "noperspective varyings" : "vertex storage blocks", name,
                   k == 0 ? d.varyings : d.fetches,
                   k == 0 ? "varyings" : "element reads through textures");
        }
    }
    s.counts.noperspective += (d.done & GL_ES_FALL_NOPERSPECTIVE) ? 1u : 0u;
    s.counts.vertexBlocks += (d.done & GL_ES_FALL_VERTEX_BLOCKS) ? 1u : 0u;
    *points = d.points;
    *wrapped = d.wrapped;
    return out;
}

/* ------------------------------------------------------- name -> id */
#define GL_ES_FALL_GONE 0xFFFFFFFFu

static uint32_t fall_slot(GLuint name, uint32_t cap)
{
    return (name * 2654435761u) & (cap - 1u);
}

static bool fall_grow(void)
{
    const uint32_t cap = s.cap ? s.cap * 2u : 1024u;
    GLuint *keys = calloc(cap, sizeof(GLuint));
    uint32_t *ids = calloc(cap, sizeof(uint32_t));
    if (!keys || !ids) {
        free(keys);
        free(ids);
        return false;
    }
    uint32_t used = 0;
    for (uint32_t i = 0; i < s.cap; i++) {
        if (s.keys[i] && s.keys[i] != GL_ES_FALL_GONE) {
            uint32_t k = fall_slot(s.keys[i], cap);
            while (keys[k]) {
                k = (k + 1u) & (cap - 1u);
            }
            keys[k] = s.keys[i];
            ids[k] = s.ids[i];
            used++;
        }
    }
    free(s.keys);
    free(s.ids);
    s.keys = keys;
    s.ids = ids;
    s.cap = cap;
    s.used = used;
    return true;
}

static GlBuffer *fall_find(GLuint name)
{
    if (!name || !s.cap) {
        return NULL;
    }
    for (uint32_t k = fall_slot(name, s.cap), n = 0; s.keys[k] && n < s.cap;
         k = (k + 1u) & (s.cap - 1u), n++) {
        if (s.keys[k] == name) {
            return gl_get_buffer((RhiBuffer){s.ids[k]});
        }
    }
    return NULL;
}

void gl_es_fall_buffer_made(GlBuffer *b, uint32_t id)
{
    if (!(g_gl.esFall &
          (GL_ES_FALL_VERTEX_BLOCKS | GL_ES_FALL_BUFFER_COPIES | GL_ES_FALL_RECORD_TEX)) ||
        !b->name) {
        return;
    }
    if ((s.used + 1u) * 2u > s.cap && !fall_grow()) {
        GL_LOG("OpenGL ES replacement: no memory for the buffer table (buffer %u not tracked)",
               b->name);
        return;
    }
    uint32_t k = fall_slot(b->name, s.cap);
    while (s.keys[k] && s.keys[k] != GL_ES_FALL_GONE && s.keys[k] != b->name) {
        k = (k + 1u) & (s.cap - 1u);
    }
    if (!s.keys[k]) {
        s.used++;
    }
    s.keys[k] = b->name;
    s.ids[k] = id;
}

/* ------------------------------------------------------------ buffers */
bool gl_es_fall_buffer_make(GlBuffer *b, uint64_t size)
{
    /* the GPU's copy starts without contents, as a mapped buffer's memory
       does: every byte a draw or copy reads is sent before the read
       (fall_cpu_read), and sending a large buffer's zeros here held the game
       up on a driver where each transfer is slow */
    const bool cpu = b->memory == RHI_MEM_UPLOAD || b->memory == RHI_MEM_READBACK;
    if (cpu) {
        b->shadow = calloc(1, (size_t)size);
        if (!b->shadow) {
            return false;
        }
    }
    const GLenum usage = b->memory == RHI_MEM_UPLOAD     ? GL_DYNAMIC_DRAW
                         : b->memory == RHI_MEM_READBACK ? GL_STREAM_READ
                                                         : GL_STATIC_DRAW;
    const void *const contents = NULL;
    glf.BufferData(GL_COPY_WRITE_BUFFER, (GLsizeiptr)size, contents, usage);
    s.counts.createdBytes += contents ? size : 0u;
    b->mapped = b->shadow;
    return true;
}

void gl_es_fall_buffer_gone(GlBuffer *b)
{
    if (s.cap && b->name) {
        for (uint32_t k = fall_slot(b->name, s.cap), n = 0; s.keys[k] && n < s.cap;
             k = (k + 1u) & (s.cap - 1u), n++) {
            if (s.keys[k] == b->name) {
                s.keys[k] = GL_ES_FALL_GONE;
                break;
            }
        }
    }
    for (uint32_t p = 0; p < GL_ES_FALL_POINTS; p++) {
        if (s.name[p] == b->name) {
            s.name[p] = 0;
        }
    }
    if (b->vtex) {
        gl_defer(GL_GARBAGE_TEXTURE, b->vtex);
        b->vtex = 0;
    }
    if (b->btex) {
        gl_defer(GL_GARBAGE_TEXTURE, b->btex);
        b->btex = 0;
    }
    free(b->shadow);
    b->shadow = NULL;
    b->mapped = NULL;
}

void gl_es_fall_map(GlBuffer *b)
{
    if (!b->shadow || b->memory != RHI_MEM_READBACK) {
        return;
    }
    /* the GPU's bytes now (the caller is past the copy's fence) */
    glf.BindBuffer(GL_COPY_READ_BUFFER, b->name);
    const void *m =
        glf.MapBufferRange(GL_COPY_READ_BUFFER, 0, (GLsizeiptr)b->size, GL_MAP_READ_BIT);
    if (m) {
        memcpy(b->shadow, m, (size_t)b->size);
        glf.UnmapBuffer(GL_COPY_READ_BUFFER);
    } else {
        static uint32_t s_fail;
        if (gl_log_rate(&s_fail)) {
            GL_LOG("OpenGL ES replacement: a read-back buffer (%llu bytes) was not mapped: its "
                   "copy keeps the bytes of the last map",
                   (unsigned long long)b->size);
        }
    }
    glf.BindBuffer(GL_COPY_READ_BUFFER, 0);
}

/* The mark (rd_replay.c rd__ring_alloc) comes as the bytes under it are
 * taken, before the caller writes them: so it bounds what a read can
 * find written, and the draws send the ranges they read (fall_cpu_read) */
void gl_es_fall_note(GlBuffer *b, uint64_t hi)
{
    if (b->memory != RHI_MEM_UPLOAD) {
        return;
    }
    hi = hi < b->size ? hi : b->size;
    if (!b->noted || b->noteFrame != g_gl.frameIndex) {
        b->noted = true;
        b->noteFrame = g_gl.frameIndex;
        b->noteHi = hi; /* the frame's first: written from 0 again */
    } else if (hi > b->noteHi) {
        b->noteHi = hi;
    }
}

/* [lo, hi) of a buffer's vertex texture to fill again (the GL buffer's
 * bytes changed) */
void gl_es_fall_wrote(GlBuffer *b, uint64_t lo, uint64_t hi)
{
    if (!b || !b->vtex || lo >= hi) {
        return;
    }
    for (uint32_t i = 0; i < b->staleCount; i++) {
        if (lo <= b->staleHi[i] && hi >= b->staleLo[i]) {
            b->staleLo[i] = lo < b->staleLo[i] ? lo : b->staleLo[i];
            b->staleHi[i] = hi > b->staleHi[i] ? hi : b->staleHi[i];
            return;
        }
    }
    if (b->staleCount < GL_ES_FALL_STALE) {
        b->staleLo[b->staleCount] = lo;
        b->staleHi[b->staleCount] = hi;
        b->staleCount++;
        return;
    }
    /* full: one range over them all */
    for (uint32_t i = 1; i < b->staleCount; i++) {
        b->staleLo[0] = b->staleLo[i] < b->staleLo[0] ? b->staleLo[i] : b->staleLo[0];
        b->staleHi[0] = b->staleHi[i] > b->staleHi[0] ? b->staleHi[i] : b->staleHi[0];
    }
    b->staleLo[0] = lo < b->staleLo[0] ? lo : b->staleLo[0];
    b->staleHi[0] = hi > b->staleHi[0] ? hi : b->staleHi[0];
    b->staleCount = 1;
}

/* An upload buffer's bytes [lo, hi) about to be read by the GPU: the parts
 * not sent since the CPU could last write them go to the GPU's copy
 * (without buffer storage) and are stale in its vertex texture.  A byte
 * read whole was written before the read, and until the CPU may write it
 * again it is not sent again: a buffer noted this frame is append-only in
 * the frame (rhi.h rhi_buffer_note_written), another is written before the
 * command list that reads it (Direct3D 11's rule).  Read whole: a bound
 * uniform range, a copy's source, a draw's indices.  A storage view is
 * wider than what its shader reads (the VU blocks' views reach to the
 * ring's end, cut here at the mark), and under the mark the renderer
 * writes one stretch later, the late uploads' window (rd_upload_late.h),
 * which copies alone read: so what a view sent is remembered apart, and a
 * whole read sends it again.  A draw's vertices are sent and not
 * remembered (their exact bytes are not known: past the last vertex's
 * attributes may lie bytes not written yet) */
static void fall_cpu_send(GlBuffer *b, uint64_t lo, uint64_t hi)
{
    if (b->shadow) {
        glf.BindBuffer(GL_COPY_WRITE_BUFFER, b->name);
        glf.BufferSubData(GL_COPY_WRITE_BUFFER, (GLintptr)lo, (GLsizeiptr)(hi - lo),
                          b->shadow + lo);
        glf.BindBuffer(GL_COPY_WRITE_BUFFER, 0);
        g_gl.counts.uploadWriteBytes += hi - lo;
        s.counts.bufferBytes += hi - lo;
        if (!s.saidSent) {
            s.saidSent = true;
            GL_LOG("%s replacement ran: the first written range sent from a buffer's copy: "
                   "%llu bytes of a buffer of %llu",
                   gl_profile_es() ? "OpenGL ES" : "OpenGL", (unsigned long long)(hi - lo),
                   (unsigned long long)b->size);
        }
    }
    gl_es_fall_wrote(b, lo, hi);
}

/* the gaps of [lo, hi) between a set's ranges into out (at most cap) */
static uint32_t fall_gaps(const GlEsSpans *set, uint64_t lo, uint64_t hi, uint64_t *outLo,
                          uint64_t *outHi, uint32_t cap)
{
    uint32_t n = 0;
    uint64_t at = lo;
    for (uint32_t i = 0; i < set->n && at < hi; i++) {
        if (set->hi[i] <= at) {
            continue;
        }
        if (set->lo[i] >= hi) {
            break;
        }
        if (set->lo[i] > at && n < cap) {
            outLo[n] = at;
            outHi[n++] = set->lo[i];
        }
        at = set->hi[i];
    }
    if (at < hi && n < cap) {
        outLo[n] = at;
        outHi[n++] = hi;
    }
    return n;
}

/* [lo, hi) into a set, merged with the ranges it touches; a full set keeps
 * what it holds (the range is then sent again when read again) */
static void fall_add(GlEsSpans *set, uint64_t lo, uint64_t hi)
{
    uint32_t first = 0;
    while (first < set->n && set->hi[first] < lo) {
        first++;
    }
    uint32_t last = first;
    uint64_t nlo = lo, nhi = hi;
    while (last < set->n && set->lo[last] <= hi) {
        nlo = set->lo[last] < nlo ? set->lo[last] : nlo;
        nhi = set->hi[last] > nhi ? set->hi[last] : nhi;
        last++;
    }
    const uint32_t cap = (uint32_t)(sizeof set->lo / sizeof set->lo[0]);
    const uint32_t after = set->n - last;
    if (last == first && set->n == cap) {
        return;
    }
    memmove(&set->lo[first + 1u], &set->lo[last], after * sizeof(uint64_t));
    memmove(&set->hi[first + 1u], &set->hi[last], after * sizeof(uint64_t));
    set->lo[first] = nlo;
    set->hi[first] = nhi;
    set->n = first + 1u + after;
}

/* how a read is remembered: not (a draw's vertices), whole (every byte
 * read is written: a uniform range, a copy's source, a draw's indices) or
 * through a storage view (which can reach bytes the renderer writes later:
 * a whole read sends them again) */
enum { GL_ES_FALL_ONCE, GL_ES_FALL_WHOLE, GL_ES_FALL_VIEW };

static void fall_cpu_read_as(const GlCmdList *c, GlBuffer *b, uint64_t lo, uint64_t hi, int how)
{
    if (!b || b->memory != RHI_MEM_UPLOAD) {
        return;
    }
    hi = hi < b->size ? hi : b->size;
    const bool noted = b->noted && b->noteFrame == g_gl.frameIndex;
    if (noted) {
        /* nothing past the mark was taken (a storage view reaches to the
           ring's end) */
        hi = hi < b->noteHi ? hi : b->noteHi;
    }
    if (lo >= hi) {
        return;
    }
    const uint64_t key = noted ? (g_gl.frameIndex << 1) | 1u : (c ? c->serial : 0u) << 1;
    if (b->sentKey != key) {
        b->sentKey = key;
        b->sent.n = 0;
        b->viewed.n = 0;
    }

    /* the parts not sent whole; through a view, nor through a view */
    enum { CAP = 10 };

    uint64_t gLo[CAP], gHi[CAP];
    const uint32_t ng = fall_gaps(&b->sent, lo, hi, gLo, gHi, CAP);
    for (uint32_t g = 0; g < ng; g++) {
        if (how != GL_ES_FALL_VIEW) {
            fall_cpu_send(b, gLo[g], gHi[g]);
            continue;
        }
        uint64_t vLo[CAP], vHi[CAP];
        const uint32_t nv = fall_gaps(&b->viewed, gLo[g], gHi[g], vLo, vHi, CAP);
        for (uint32_t v = 0; v < nv; v++) {
            fall_cpu_send(b, vLo[v], vHi[v]);
        }
    }
    if (how == GL_ES_FALL_WHOLE) {
        fall_add(&b->sent, lo, hi);
    } else if (how == GL_ES_FALL_VIEW) {
        fall_add(&b->viewed, lo, hi);
    }
}

static void fall_cpu_read(const GlCmdList *c, GlBuffer *b, uint64_t lo, uint64_t hi)
{
    fall_cpu_read_as(c, b, lo, hi, GL_ES_FALL_WHOLE);
}

void gl_es_fall_read(const GlCmdList *c, GlBuffer *b, uint64_t lo, uint64_t hi)
{
    if (g_gl.esFall & GL_ES_FALL_BUFFER_COPIES) {
        fall_cpu_read(c, b, lo, hi);
    }
}

/* ----------------------------------------------------- vertex textures */
void gl_es_fall_storage_bound(uint32_t point, GLuint name, uint64_t offset, uint64_t size)
{
    if (point < GL_ES_FALL_POINTS) {
        s.name[point] = name;
        s.offset[point] = offset;
        s.size[point] = size;
    }
}

/* the texture's [t0, t1) texels from the buffer bound as the unpack buffer */
static void fall_tex_rows(uint32_t width, uint64_t t0, uint64_t t1)
{
    while (t0 < t1) {
        const uint64_t x = t0 % width, y = t0 / width;
        uint64_t n, rows;
        if (x != 0 || t1 - t0 < width) {
            n = width - x < t1 - t0 ? width - x : t1 - t0; /* a part of a row */
            rows = 1;
        } else {
            n = width; /* whole rows */
            rows = (t1 - t0) / width;
        }
        glf.TexSubImage2D(GL_TEXTURE_2D, 0, (GLint)x, (GLint)y, (GLsizei)n, (GLsizei)rows,
                          GL_RGBA_INTEGER, GL_UNSIGNED_INT, (const void *)(uintptr_t)(t0 * 16u));
        g_gl.counts.uploadWriteBytes += n * rows * 16u;
        s.counts.textureBytes += n * rows * 16u;
        t0 += n * rows;
    }
}

/* the buffer's vertex texture made (its whole range stale) and its stale
 * ranges filled, bound at unit; false when it cannot be made */
static bool fall_vtex(GlBuffer *b, uint32_t unit)
{
    const uint32_t width = 1u << g_gl.esFallShift;
    const uint64_t texels = b->size / 16u;
    glf.ActiveTexture(GL_TEXTURE0 + unit);
    if (!b->vtex) {
        uint64_t rows = (texels + width - 1u) / width;
        if (rows > (uint64_t)s.maxTexture) {
            rows = (uint64_t)s.maxTexture;
            if (!s.saidBig) {
                s.saidBig = true;
                GL_LOG("OpenGL ES replacement: a buffer of %llu bytes is larger than a vertex "
                       "texture holds (%llu bytes): its elements past that read nothing "
                       "(reported once)",
                       (unsigned long long)b->size, (unsigned long long)(rows * width * 16u));
            }
        }
        glf.GenTextures(1, &b->vtex);
        glf.BindTexture(GL_TEXTURE_2D, b->vtex);
        glf.TexStorage2D(GL_TEXTURE_2D, 1, GL_RGBA32UI, (GLsizei)width, (GLsizei)(rows ? rows : 1));
        glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glf.TexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        b->vtexRows = (uint32_t)(rows ? rows : 1);
        b->staleCount = 0;
        gl_es_fall_wrote(b, 0, b->size);
    } else {
        glf.BindTexture(GL_TEXTURE_2D, b->vtex);
    }
    glf.BindSampler(unit, 0);
    if (b->staleCount) {
        const uint64_t cap = (uint64_t)b->vtexRows * width;
        glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, b->name);
        for (uint32_t i = 0; i < b->staleCount; i++) {
            uint64_t t0 = b->staleLo[i] / 16u;
            uint64_t t1 = (b->staleHi[i] + 15u) / 16u;
            t1 = t1 < texels ? t1 : texels;
            t1 = t1 < cap ? t1 : cap;
            fall_tex_rows(width, t0, t1);
        }
        glf.BindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        b->staleCount = 0;
        if (!s.saidTexture) {
            s.saidTexture = true;
            GL_LOG("OpenGL ES replacement ran: the first vertex texture filled: %u x %u texels for "
                   "a buffer of %llu bytes",
                   width, b->vtexRows, (unsigned long long)b->size);
        }
    }
    return b->vtex != 0;
}

/* the bound groups' entries of a kind (the draw's view of what is bound) */
static void fall_group_reads(const GlCmdList *c)
{
    for (uint32_t g = 0; g < RHI_MAX_BIND_SLOTS; g++) {
        if (!c->groups[g]) {
            continue;
        }
        const GlBindGroup *bg = gl_get_bind_group((RhiBindGroup){c->groups[g]});
        if (!bg) {
            continue;
        }
        const GlBindEntry *e = gl_bind_entries(bg);
        for (uint32_t k = 0; k < bg->count; k++, e++) {
            if (e->kind != GL_BIND_UNIFORM && e->kind != GL_BIND_STORAGE) {
                continue;
            }
            const uint64_t off =
                e->offset + (e->kind == GL_BIND_UNIFORM && e->dyn < RHI_MAX_DYNAMIC_OFFSETS
                                 ? c->offsets[g][e->dyn]
                                 : 0u);
            fall_cpu_read_as(c, fall_find(e->name), off, off + e->size,
                             e->kind == GL_BIND_UNIFORM ? GL_ES_FALL_WHOLE : GL_ES_FALL_VIEW);
        }
    }
}

void gl_es_fall_draw(const GlCmdList *c, const GlPipeline *p)
{
    if (g_gl.esFall & GL_ES_FALL_BUFFER_COPIES) {
        fall_group_reads(c); /* the groups' uniform and storage ranges */
    }
    if (!p->esVsbPoints) {
        return;
    }
    for (uint32_t pt = 0; pt < GL_ES_FALL_POINTS; pt++) {
        if (!(p->esVsbPoints & (1u << pt))) {
            continue;
        }
        GlBuffer *b = fall_find(s.name[pt]);
        if (!b) {
            if (!s.saidUnknown) {
                s.saidUnknown = true;
                GL_LOG("OpenGL ES replacement: a draw reads storage point %u through a texture "
                       "with no known buffer bound there (reported once)",
                       pt);
            }
            continue;
        }
        if ((s.offset[pt] & 15u) && !s.saidOffset) {
            s.saidOffset = true;
            GL_LOG("OpenGL ES replacement: a storage range at %llu, not a whole element (16 "
                   "bytes): its texture reads from the element below (reported once)",
                   (unsigned long long)s.offset[pt]);
        }
        if (g_gl.esFall & GL_ES_FALL_BUFFER_TEX) {
            /* the buffer itself through a buffer texture: nothing copied */
            uint32_t base = 0;
            if (fall_btex(b, GL_ES_FALL_UNIT_BASE + pt, s.offset[pt], s.size[pt], &base)) {
                glf.ProgramUniform1ui(p->esVsProg, (GLint)(GL_ES_FALL_LOCATION_BASE + pt), base);
            }
            continue;
        }
        /* with buffer storage the CPU's writes go straight to the buffer:
           only the texture is told */
        if (!(g_gl.esFall & GL_ES_FALL_BUFFER_COPIES)) {
            fall_cpu_read_as(c, b, s.offset[pt], s.offset[pt] + s.size[pt], GL_ES_FALL_VIEW);
        }
        if (!fall_vtex(b, GL_ES_FALL_UNIT_BASE + pt)) {
            continue;
        }
        /* set at every draw: a program's name can come back for another
           (one call against a texture fill's worth of state) */
        glf.ProgramUniform1ui(p->esVsProg, (GLint)(GL_ES_FALL_LOCATION_BASE + pt),
                              (uint32_t)(s.offset[pt] / 16u));
    }
}

void gl_es_fall_shutdown(void)
{
    if (g_gl.esFall && glf.DeleteTextures) {
        for (uint32_t i = 0; i < g_gl.buffers.next; i++) {
            GlBuffer *b = d3dp_pool_at(&g_gl.buffers, i);
            if (b && b->vtex) {
                glf.DeleteTextures(1, &b->vtex);
                b->vtex = 0;
            }
            if (b && b->btex) {
                glf.DeleteTextures(1, &b->btex);
                b->btex = 0;
            }
        }
    }
    for (uint32_t i = 0; i < g_gl.buffers.next; i++) {
        GlBuffer *b = d3dp_pool_at(&g_gl.buffers, i);
        if (b && b->shadow) {
            free(b->shadow);
            b->shadow = NULL;
            b->mapped = NULL;
        }
    }
    free(s.keys);
    free(s.ids);
    const RhiGlEsFallCounts keep = s.counts;
    memset(&s, 0, sizeof(s));
    s.counts = keep; /* readable after the shutdown */
}

void rhi_gl_es_fall_counts(RhiGlEsFallCounts *out)
{
    *out = s.counts;
}

/* the largest index of a draw's indices in an upload buffer's copy; false
 * when they are not on the CPU */
static bool fall_index_max(const GlCmdList *c, uint32_t first, uint32_t count, uint32_t *max)
{
    GlBuffer *ib = fall_find(c->ibName);
    const uint64_t size = c->ibU32 ? 4u : 2u;
    const uint64_t lo = c->ibOffset + (uint64_t)first * size;
    if (!ib || !ib->shadow || lo + (uint64_t)count * size > ib->size) {
        return false;
    }
    uint32_t m = 0;
    if (c->ibU32) {
        for (uint32_t i = 0; i < count; i++) {
            uint32_t v;
            memcpy(&v, ib->shadow + lo + 4u * i, 4);
            m = v > m ? v : m;
        }
    } else {
        for (uint32_t i = 0; i < count; i++) {
            uint16_t v;
            memcpy(&v, ib->shadow + lo + 2u * i, 2);
            m = v > m ? v : m;
        }
    }
    *max = m;
    return true;
}

void gl_es_fall_vertices(const GlCmdList *c, const GlPipeline *p, uint32_t first, uint32_t count,
                         uint32_t instances, uint32_t indexCount, int32_t vertexOffset)
{
    if (!(g_gl.esFall & GL_ES_FALL_BUFFER_COPIES) || !count) {
        return;
    }
    /* the vertices read: [first, first + count), or from the base vertex to
       its largest index (the indices sent first, then read) */
    int64_t v0 = first, v1 = (int64_t)first + count;
    bool known = true;
    if (indexCount) {
        GlBuffer *ib = fall_find(c->ibName);
        const uint64_t size = c->ibU32 ? 4u : 2u;
        const uint64_t lo = c->ibOffset + (uint64_t)first * size;
        fall_cpu_read(c, ib, lo, lo + (uint64_t)indexCount * size);
        uint32_t max = 0;
        known = fall_index_max(c, first, indexCount, &max);
        v0 = vertexOffset;
        v1 = (int64_t)vertexOffset + max + 1;
        if (!known && !s.saidIndices) {
            s.saidIndices = true;
            GL_LOG("OpenGL ES replacement: an indexed draw's indices are not in an upload "
                   "buffer: its vertex buffers are sent from the base vertex to their end "
                   "(reported once)");
        }
    }
    v0 = v0 < 0 ? 0 : v0;
    for (uint32_t v = 0; v < RHI_MAX_VERTEX_ATTRS; v++) {
        if (!(p->bindingMask & (1u << v)) || !c->vbName[v]) {
            continue;
        }
        GlBuffer *b = fall_find(c->vbName[v]);
        if (!b || b->memory != RHI_MEM_UPLOAD) {
            continue;
        }
        const uint64_t stride = p->strides[v];
        uint64_t lo, hi;
        if (p->instanceMask & (1u << v)) {
            lo = c->vbOffset[v];
            hi = lo + stride * (instances ? instances : 1u);
        } else {
            lo = c->vbOffset[v] + stride * (uint64_t)v0;
            hi = known ? c->vbOffset[v] + stride * (uint64_t)v1 : b->size;
        }
        /* whole records: the last one's tail may hold bytes not written yet,
           so the range is sent and not remembered */
        fall_cpu_read_as(c, b, lo, hi, GL_ES_FALL_ONCE);
    }
}

/* ----------------------------------------------------- buffer textures
 * Where the vertex storage blocks are replaced (GL_ES_FALL_VERTEX_BLOCKS),
 * each replaced block is read through a buffer texture over the buffer
 * itself (usamplerBuffer, texelFetch at the bound range's first element +
 * i): no copies into 2D textures, no stale ranges.  On the Adreno 640
 * (ICO_RHI_GL_VERTEX_BLOCKS=0) the 2D textures' copies drew wrong geometry
 * at the title and these the right pictures.  The 2D textures remain for a
 * context without texture buffers (OpenGL ES 3.1: the ES texts are ESSL
 * 3.20 only on 3.2; the tests' ICO_GL_FAKE_NO_TEXTURE_BUFFER=1).
 * ICO_RHI_GL_RECORD_TEX=1 (a release candidate's A/B), where the blocks are
 * not replaced: the VU record's block (vu_rec_buf) alone read that way in
 * the draws that read it, the other blocks kept, the same bytes. */
static unsigned fall_switches(unsigned what)
{
    const char *rt = getenv("ICO_RHI_GL_RECORD_TEX");
    const bool vb = (what & GL_ES_FALL_VERTEX_BLOCKS) != 0;
    const bool askRt = rt && strcmp(rt, "1") == 0 && !vb;
    if (!vb && !askRt) {
        return 0;
    }
    GLint maxTexels = 0, align = 0;
    const char *fk = getenv("ICO_GL_FAKE_NO_TEXTURE_BUFFER");
    const bool fake = fk && strcmp(fk, "1") == 0;
    const bool can = !fake && g_gl.minor >= 2 && glf.TexBuffer && glf.TexBufferRange;
    if (can) {
        glf.GetIntegerv(GL_MAX_TEXTURE_BUFFER_SIZE, &maxTexels);
        glf.GetIntegerv(GL_TEXTURE_BUFFER_OFFSET_ALIGNMENT, &align);
    }
    s.btexMax = maxTexels > 0 ? (uint64_t)maxTexels * 16u : 0u;
    s.btexAlign = align > 0 ? (uint64_t)align : 16u;
    if (!can || !s.btexMax) {
        snprintf(s.btexWhy, sizeof s.btexWhy, "%s",
                 fake ? "ICO_GL_FAKE_NO_TEXTURE_BUFFER=1 (tests)"
                      : "no texture buffers on this context (OpenGL ES 3.2's glTexBuffer)");
        if (askRt) {
            GL_LOG_DIRECT("ICO_RHI_GL_RECORD_TEX=1: not taken: %s", s.btexWhy);
        }
        return 0;
    }
    snprintf(s.btexWhy, sizeof s.btexWhy, "largest %d texels, offsets aligned to %d bytes",
             (int)maxTexels, (int)s.btexAlign);
    if (askRt) {
        GL_LOG_DIRECT("ICO_RHI_GL_RECORD_TEX=1: the VU record's block in the main draws (the other "
                      "blocks kept) read through buffer textures over the buffers themselves "
                      "(usamplerBuffer, RGBA32UI; no copies; %s)",
                      s.btexWhy);
    }
    return GL_ES_FALL_BUFFER_TEX | (askRt ? GL_ES_FALL_RECORD_TEX : 0u);
}

/* the buffer's texture bound at unit over a range that holds the bound
 * range's first element and as much of the range after it as the device's
 * largest buffer texture allows; *base the first element's index in it */
static bool fall_btex(GlBuffer *b, uint32_t unit, uint64_t offset, uint64_t size, uint32_t *base)
{
    glf.ActiveTexture(GL_TEXTURE0 + unit);
    if (!b->btex) {
        glf.GenTextures(1, &b->btex);
        b->btexOff = b->btexSize = 0;
    }
    glf.BindTexture(GL_TEXTURE_BUFFER, b->btex);
    glf.BindSampler(unit, 0);
    if (b->size <= s.btexMax) {
        if (!b->btexSize) {
            glf.TexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32UI, b->name);
            b->btexOff = 0;
            b->btexSize = b->size;
        }
    } else {
        const uint64_t want = size < s.btexMax - s.btexAlign ? size : s.btexMax - s.btexAlign;
        if (!b->btexSize || offset < b->btexOff || offset + want > b->btexOff + b->btexSize) {
            const uint64_t lo = offset / s.btexAlign * s.btexAlign;
            uint64_t n = b->size - lo < s.btexMax ? b->size - lo : s.btexMax;
            n &= ~(uint64_t)15u;
            glf.TexBufferRange(GL_TEXTURE_BUFFER, GL_RGBA32UI, b->name, (GLintptr)lo,
                               (GLsizeiptr)n);
            b->btexOff = lo;
            b->btexSize = n;
            s.counts.btexWindows++;
        }
        if (size > want && !s.saidBtexCut) {
            s.saidBtexCut = true;
            GL_LOG("OpenGL ES replacement: a storage range of %llu bytes is wider than the largest "
                   "buffer texture (%llu bytes): read through a window from its first element "
                   "(reported once)",
                   (unsigned long long)size, (unsigned long long)s.btexMax);
        }
    }
    *base = (uint32_t)((offset - b->btexOff) / 16u);
    if (!s.saidBtex) {
        s.saidBtex = true;
        GL_LOG("OpenGL ES replacement ran: the first buffer texture bound: a buffer of %llu bytes, "
               "%llu of them from %llu",
               (unsigned long long)b->size, (unsigned long long)b->btexSize,
               (unsigned long long)b->btexOff);
    }
    return true;
}
