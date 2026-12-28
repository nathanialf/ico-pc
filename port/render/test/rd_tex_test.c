/* rd_tex_test.c: the texture cache and Texture.c on rd.
 *
 * Texture.c, GifPacket.c, DisplayList.c and DmaPacket.c compiled as the
 * window build compiles them (ICO_HOST, ICO_RD), fed synthetic TIM2 files
 * built here (no disc data):
 *
 *   decode   PSMT4 and PSMT8 with 32-bit and 16-bit CLUTs, each with the
 *            CLUT in CSM1 order and in index order (TIM2 ClutType bit 7,
 *            which tex_convertClutCSM2ToCSM1 rearranges), PSMCT16 (alpha
 *            bit kept; the three TEXA modes applied on the CPU against a
 *            reference), PSMCT24, PSMCT32 with and without the ICO block, a
 *            size that is not a power of two (zero padding), and the rd_tex
 *            decoder's PSMT8H/PSMT4HL/PSMT4HH directly: every texel equals
 *            a reference written independently here;
 *   sampler  the ICO block's SMPMAG/SMPMIN reach the entry, the defaults
 *            (linear / GlobalStageSetting.texSampleMode) otherwise;
 *   scroll   a CLUT scroll (tex_ResetVram -> tex_textureAnimation) bumps
 *            the generation of that texture only and re-expands it into the
 *            same rd texture;
 *   cache    rd_tex keys: hit, generation miss, a baked TEXA variant as a
 *            separate entry, in-place update, a new size retired and
 *            destroyed two frame ticks later, drop;
 *   reload   (issue 174) tex_Init hands the next stage the old stage's
 *            slots: a load into a slot whose picture is cached gives the
 *            new picture an rd texture of its own, even at the same size
 *            and format, and the old texture keeps its texels for the
 *            frames that drew it until two frame ticks later; a CLUT
 *            scroll still re-expands in place (scroll above);
 *   resolve  tex_TransTexture's packet decodes to TEX1/TEST/TEX0 with the
 *            cached texture bound, and no register is left undecoded; the
 *            same under the June 2001 demo's region (its PATH1 packet), a
 *            sprite after it binding its texture, not the one before;
 *   zoom     a wall texture's record (MMAG linear, MMIN 3, K -148) sent
 *            under every disc at a zoom of 100 % and of 296 %: the TEX1
 *            the draw keeps has one K on all of them (-148, -438), the
 *            two whose own code scales it not scaled twice;
 *   pixels   (Vulkan, lavapipe in the container) one PSMT8 sprite and one
 *            PSMCT16 sprite under TEXA 7F/81+AEM, drawn through
 *            tex_TransTexture + gif_SpriteSensitiveOrg, give the exact
 *            texels in SCENE;
 *   r8       rd_create_texture_r8 keeps w * h bytes and the
 *            format; rd_update_texture_rect writes the rectangle alone,
 *            clipped, counts only updates that change texels and keeps the
 *            union of the rectangles as the dirty one; an RGBA8 texture
 *            takes rectangles too.  On the device the texture reads back
 *            as created, and after two rectangle updates the GPU copy
 *            changed inside their union only (texels changed in the CPU
 *            copy outside it without an update stay as uploaded before).
 *            rd_create_texture_sheet keeps w * h bytes, the
 *            SHEET format (R8 on the device) and its style; rectangles as
 *            R8; rd_set_texture_sheet_style changes a sheet's style alone.
 *   packs    (texture packs) rdtex_create_replacement moves the image into
 *            the texture's pending upload with the box chain for an RGBA8
 *            image without mips, rdtex_replacement_mips on a size that is
 *            not a power of two; a replacement's chain is the
 *            alpha-weighted box chain with no alpha coverage kept (a
 *            lattice's level 1 alpha is the plain average, its colour the
 *            wires'); BC refused without a device;
 *            rdtex_replace installs it on the entry (a stale generation
 *            refused), a new store, rdtex_revert_replacements and
 *            rdtex_drop each give it up through the release hook, the old
 *            textures are destroyed two ticks later, rd_update_texture
 *            leaves a replacement alone.  On the device a 2x RGBA8
 *            replacement of the PSMT8 sprite's texture (uvW/uvH the GS
 *            16x16) and a BC3 one of the PSMCT16 sprite's are drawn
 *            through the same packets: the sprites show the replacements'
 *            texels at the same place; a 1024x1024 replacement (over the
 *            ring's 4 MB, its own upload buffer) reads back exactly.
 *   scroll on the device: Texture.c's scroll of 16 states uploads nothing
 *            from its second round on, each frame's sprite its state's texels
 *   thread   (not OpenGL) the frame replayed on the renderer's own thread
 *            while this thread records and updates (threadPixels: the
 *            same SCENE); in sync mode a picture is waited for and not
 *            counted as handed over, with the thread on it is until the
 *            drain (threadSync).  The slot ahead (threadSlotAhead): with
 *            the render thread held in its wait for the next picture's
 *            frame slot, this thread's rd_update_texture and rdtex_find
 *            do not wait; the next picture takes that slot (no wait inside
 *            its reads), SCENE the same; as the device has it, with the
 *            render thread submitting, and with ICO_RD_SLOT_AHEAD=0 (every
 *            picture inside).  Fairness (threadFair): a call that waits
 *            for picture 1's reads (its walk held open) runs before
 *            picture 2's reads begin, one wait of one picture's reads,
 *            counted in the walk.  The display's wait ahead
 *            (threadRoomAhead, the render thread submitting, the backend's
 *            wait for room in the present queue replaced by a seam): a
 *            picture handed over that presented ends by making the next
 *            picture's wait; held there, this thread's rd_update_texture
 *            and rdtex_find do not wait; the next picture's acquire takes
 *            it (none inside its reads); a picture after one whose wait
 *            was not made waits inside its reads (counted); SCENE the
 *            same; with ICO_RD_ACQUIRE_AHEAD=0 the seam is never asked.
 *            Frame rate Original (threadOriginal, the window's gate set):
 *            the frame rd_end_frame closes is handed over to the render
 *            thread (rd_submit_async, rd_last_present_info at once), the
 *            gate runs on this thread, SCENE and DISPLAY byte for byte as
 *            without the thread, the presents on the submit thread; the
 *            gate leaving out every second frame gives 15 pictures of 30;
 *            ICO_RD_ORIGINAL_ASYNC=0 replays each inside the step.  The
 *            GPU's end first (threadPresentFree, rd_submit_thread.h; issue
 *            179): on a faked GPU and driver, a present that waits for the
 *            GPU gets the rule from the first presents, then 45 ms
 *            pictures at a 40 ms tick present at least 1000/45 a second
 *            less a tenth (about 1000/80 without, printed), 20 ms ones at
 *            25.0, keep frames every one; a present that returns at once
 *            never gets it (no wait, 17 ms GPU + 10 ms walk + 8 ms submit
 *            at 30.0 a second), nor one that waits every second time; the
 *            GPU held one picture at a time; SCENE and DISPLAY as without.
 *
 * Exit 0, 1 on a mismatch, 77 when there is no device (after the CPU
 * checks passed).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "ico_thread.h"
#include "rd_internal.h"
#include "rd_submit.h"
#include "rd_submit_thread.h"
#include "rd_tex.h"
#include "texpack.h"
#include "vk/rhi_vk.h"
/* the game's side */
#include "typedef.h"
#include "DisplayList.h"
#include "DmaPacket.h"
#include "GifHost.h"
#include "GifPacket.h"
#include "Texture.h"
#include "Tim2.h"
#include "photo_mode.h"
#include "region.h"

static int failures;

#define CHECK(c, ...)                                                                              \
    do {                                                                                           \
        if (!(c)) {                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            failures++;                                                                            \
        }                                                                                          \
    } while (0)

/* -------------------------------------------- what the four files import */
int ScreenWidth = 512, ScreenHeight = 512;

float center_X = 2048.0f, center_Y = 2048.0f;

int screenOffsetX, screenOffsetY;

int fbKeep;

void *ios_partition_common;

void *dmaVif;

int systemStatus[12];

StageSetting GlobalStageSetting;

PadState pad[16];

int textures, texregs;

void *iosMallocDebug(void *part, int size, const char *file, int line)
{
    (void)part;
    (void)file;
    (void)line;
    return calloc(1, (size_t)size);
}

void iosFree(void *p)
{
    free(p);
}

void *mallocseki(int size)
{
    return calloc(1, (size_t)size + 16);
}

void freeseki(void *p)
{
    free(p);
}

void malloc_MemCpy(void *dst, void *src, int size)
{
    memcpy(dst, src, (size_t)size);
}

/* the partition a load records (TexExt.partition): 0 resident, which
   tex_Init keeps; a stage's textures are in another, whose slots tex_Init
   hands the next stage (slotReloadChecks) */
static int s_partition;

int malloc_GetPartition(void)
{
    return s_partition;
}

int file_LoadFile(void **adr, char *name, int area)
{
    (void)adr;
    (void)name;
    (void)area;
    return -1;
}

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

void debug_PrintfDummy(int x, int y, unsigned int col, const char *fmt, ...)
{
    (void)x;
    (void)y;
    (void)col;
    (void)fmt;
}

void debug_Assert(char *fmt, ...)
{
    printf("debug_Assert %s\n", fmt);
    abort();
}

void debug_DispQW(void *p, int size)
{
    (void)p;
    (void)size;
}

void debug_assertMessage(const char *file, int line, const char *mes)
{
    printf("debug_assertMessage %s:%d %s\n", file, line, mes);
    abort();
}

void debug_assert(const char *file, int line)
{
    printf("debug_assert %s:%d\n", file, line);
    abort();
}

void ico_assert(const char *file, int line, const char *e)
{
    printf("assert %s:%d %s\n", file, line, e);
    abort();
}

void mc_Reset(void) {}

/* tex_TransTexture's UV offset packet to the VU state
   (MicroCode.c); the mesh path's test covers it (rd_mesh_test) */
void mc_HostDma(int id, const void *addr, int qwc)
{
    (void)id, (void)addr, (void)qwc;
}

float GetTableSin(short angle)
{
    (void)angle;
    return 0.0f;
}

float GetTableCos(short angle)
{
    (void)angle;
    return 1.0f;
}

void FlushCache(int op)
{
    (void)op;
}

void sceDmaSend(void *ch, void *addr)
{
    (void)ch;
    (void)addr;
}

/* --------------------------------------------------------------- helpers */

static uint32_t hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

/* GS CSM1 position of CLUT index i (256 entries): bits 3 and 4 swapped,
   written independently of rd_tex's helper */
static uint32_t csm1(uint32_t i)
{
    return (i & ~0x18u) | ((i & 0x08u) << 1) | ((i & 0x10u) >> 1);
}

/* a 16-bit texel to the RGBA8 the cache holds (A bit as 0/1) */
static void exp16(uint16_t v, uint8_t *o)
{
    o[0] = (uint8_t)((v & 31) << 3);
    o[1] = (uint8_t)(((v >> 5) & 31) << 3);
    o[2] = (uint8_t)(((v >> 10) & 31) << 3);
    o[3] = (uint8_t)(v >> 15);
}

/* TIM2 image types (Texture.c psmTable) and CLUT types */
enum { T2_CT16 = 1, T2_CT24 = 2, T2_CT32 = 3, T2_T4 = 4, T2_T8 = 5 };

enum { C2_16 = 1, C2_32 = 3, C2_LINEAR = 0x80 };

typedef struct Tim2Spec {
    int imageType, clutType;
    int w, h;
    const void *image; /* w x h texels in the format */
    size_t imageSize;
    const void *clut; /* as stored in the file */
    size_t clutSize;
    int colors;
    const Tim2Ext *ico; /* the ICO block, or null */
} Tim2Spec;

/* a TIM2 file in a new buffer: file header, picture header, [ICO block],
   image, CLUT; the buffer has room behind it */
static void *makeTim2(const Tim2Spec *s)
{
    size_t hdr = 0x30 + (s->ico ? 0x40 : 0);
    size_t total = 16 + hdr + s->imageSize + s->clutSize;
    unsigned char *f = calloc(1, total + 64);
    Tim2Picture pic;

    memcpy(f, "TIM2", 4);
    f[4] = 4;
    f[6] = 1;
    memset(&pic, 0, sizeof(pic));
    pic.totalSize = (unsigned int)(hdr + s->imageSize + s->clutSize);
    pic.clutSize = (unsigned int)s->clutSize;
    pic.imageSize = (unsigned int)s->imageSize;
    pic.headerSize = (unsigned short)hdr;
    pic.clutColors = (unsigned short)s->colors;
    pic.mipMapTextures = 1;
    pic.clutType = (unsigned char)s->clutType;
    pic.imageType = (unsigned char)s->imageType;
    pic.imageWidth = (unsigned short)s->w;
    pic.imageHeight = (unsigned short)s->h;
    memcpy(f + 16, &pic, sizeof(pic));
    if (s->ico) {
        memcpy(f + 16 + 0x30, s->ico, 0x40);
    }
    memcpy(f + 16 + hdr, s->image, s->imageSize);
    if (s->clutSize) {
        memcpy(f + 16 + hdr + s->imageSize, s->clut, s->clutSize);
    }
    return f;
}

static const RdTexRec *texRec(int id)
{
    return rd__tex_rec(tex_HostTextureId(id));
}

/* every texel of texture id against ref (w x h RGBA8), the padding zero */
static void checkTexels(const char *what, int id, const uint8_t *ref, int w, int h, int padW,
                        int padH, RdTexSrc src)
{
    const RdTexRec *t = texRec(id);
    int bad = 0;

    CHECK(t != NULL, "%s: no rd texture", what);
    if (!t) {
        return;
    }
    CHECK((int)t->w == padW && (int)t->h == padH, "%s: size %ux%u, expected %dx%d", what, t->w,
          t->h, padW, padH);
    CHECK(t->src == src, "%s: source format %u, expected %d", what, t->src, src);
    if ((int)t->w != padW || (int)t->h != padH) {
        return;
    }
    for (int y = 0; y < padH; y++) {
        for (int x = 0; x < padW; x++) {
            const uint8_t *g = &t->pixels[(y * padW + x) * 4];
            uint8_t z[4] = {0, 0, 0, 0};
            const uint8_t *e = (x < w && y < h) ? &ref[(y * w + x) * 4] : z;

            if (memcmp(g, e, 4) != 0) {
                if (bad++ < 4) {
                    printf("  %s texel %d,%d: %u,%u,%u,%u expected %u,%u,%u,%u\n", what, x, y, g[0],
                           g[1], g[2], g[3], e[0], e[1], e[2], e[3]);
                }
            }
        }
    }
    CHECK(bad == 0, "%s: %d texels differ", what, bad);
}

/* ---------------------------------------------------------- the textures */

/* the logical 256-entry palette (RGBA, alpha 0..0x80 and a few above) */
static uint8_t pal32[256][4];

static uint16_t pal16[256];

static void makePalettes(void)
{
    for (int i = 0; i < 256; i++) {
        uint32_t h = hash((uint32_t)i * 3 + 1);
        pal32[i][0] = (uint8_t)h;
        pal32[i][1] = (uint8_t)(h >> 8);
        pal32[i][2] = (uint8_t)(h >> 16);
        pal32[i][3] = (uint8_t)((h >> 24) % 0x90);
        pal16[i] = (uint16_t)(hash((uint32_t)i + 999) & 0xFFFF);
    }
}

typedef struct Made {
    int id;
    int w, h, padW, padH;
    uint8_t *ref;
    RdTexSrc src;
} Made;

/* an indexed texture: bits 4 or 8, CLUT 32 or 16 bit, CSM1 or linear */
static Made makeIndexed(const char *name, int bits, int clut16, int linear, int w, int h,
                        const Tim2Ext *ico)
{
    Made m;
    int colors = bits == 4 ? 16 : 256;
    int esz = clut16 ? 2 : 4;
    size_t isz = bits == 4 ? (size_t)w * h / 2 : (size_t)w * h;
    uint8_t *img = calloc(1, isz);
    uint8_t *clut = calloc((size_t)colors, (size_t)esz);
    Tim2Spec s;

    m.w = w;
    m.h = h;
    m.padW = w;
    m.padH = h;
    m.ref = malloc((size_t)w * h * 4);
    m.src = clut16 ? RD_TEXSRC_RGBA16 : RD_TEXSRC_RGBA32;
    for (int i = 0; i < colors; i++) {
        /* the file position of logical entry i */
        int pos = (colors == 256 && !linear) ? (int)csm1((uint32_t)i) : i;
        if (clut16) {
            memcpy(clut + pos * 2, &pal16[i], 2);
        } else {
            memcpy(clut + pos * 4, pal32[i], 4);
        }
    }
    for (int n = 0; n < w * h; n++) {
        int idx = (int)(hash((uint32_t)n * 7 + (uint32_t)bits + (uint32_t)w) % (uint32_t)colors);
        if (bits == 4) {
            img[n / 2] |= (uint8_t)(idx << ((n & 1) * 4));
        } else {
            img[n] = (uint8_t)idx;
        }
        if (clut16) {
            exp16(pal16[idx], &m.ref[n * 4]);
        } else {
            memcpy(&m.ref[n * 4], pal32[idx], 4);
        }
    }
    memset(&s, 0, sizeof(s));
    s.imageType = bits == 4 ? T2_T4 : T2_T8;
    s.clutType = (clut16 ? C2_16 : C2_32) | (linear ? C2_LINEAR : 0);
    s.w = w;
    s.h = h;
    s.image = img;
    s.imageSize = isz;
    s.clut = clut;
    s.clutSize = (size_t)colors * esz;
    s.colors = colors;
    s.ico = ico;
    m.id = tex_InitTexture((char *)name, makeTim2(&s));
    free(img);
    free(clut);
    return m;
}

/* a direct texture: 16, 24 or 32 bits a texel; salt 0 the pattern the
   checks above know, another salt other texels of the same size */
static Made makeDirectSalt(const char *name, int bpp, int w, int h, const Tim2Ext *ico,
                           uint32_t salt)
{
    Made m;
    int bytes = bpp / 8;
    uint8_t *img = calloc((size_t)w * h, (size_t)bytes);
    Tim2Spec s;
    int tw = 1, th = 1;

    while (tw < w) {
        tw <<= 1;
    }
    while (th < h) {
        th <<= 1;
    }
    m.w = w;
    m.h = h;
    m.padW = tw;
    m.padH = th;
    m.ref = malloc((size_t)w * h * 4);
    m.src = bpp == 16 ? RD_TEXSRC_RGBA16 : bpp == 24 ? RD_TEXSRC_RGB24 : RD_TEXSRC_RGBA32;
    for (int n = 0; n < w * h; n++) {
        uint32_t v = hash((uint32_t)n * 13 + (uint32_t)bpp + salt * 7919u);
        uint8_t *o = &m.ref[n * 4];

        if ((n % 7) == 3) {
            v &= 0xFF000000u; /* black texels, for AEM */
            if (bpp == 16) {
                v = (n & 8) ? 0x8000u : 0;
            }
        }
        if (bpp == 16) {
            uint16_t t = (uint16_t)v;
            memcpy(img + n * 2, &t, 2);
            exp16(t, o);
        } else if (bpp == 24) {
            memcpy(img + n * 3, &v, 3);
            o[0] = (uint8_t)v;
            o[1] = (uint8_t)(v >> 8);
            o[2] = (uint8_t)(v >> 16);
            o[3] = 0;
        } else {
            memcpy(img + n * 4, &v, 4);
            memcpy(o, &v, 4);
        }
    }
    memset(&s, 0, sizeof(s));
    s.imageType = bpp == 16 ? T2_CT16 : bpp == 24 ? T2_CT24 : T2_CT32;
    s.w = w;
    s.h = h;
    s.image = img;
    s.imageSize = (size_t)w * h * bytes;
    s.ico = ico;
    m.id = tex_InitTexture((char *)name, makeTim2(&s));
    free(img);
    return m;
}

static Made makeDirect(const char *name, int bpp, int w, int h, const Tim2Ext *ico)
{
    return makeDirectSalt(name, bpp, w, h, ico, 0);
}

static Tim2Ext icoBlock(int smpMag, int smpMin)
{
    Tim2Ext e;

    memset(&e, 0, sizeof(e));
    memcpy(e.magic, "ICO", 4);
    e.smpMag = smpMag;
    e.smpMin = smpMin;
    e.mipmapK = -165;
    return e;
}

/* GS TEXA on one RGBA16/RGB24 texel, written from the GS manual's rule */
static uint8_t texaRef(const uint8_t *t, RdTexSrc src, RdTexA mode)
{
    uint8_t ta0 = mode == RD_TEXA_7F_81_AEM ? 0x7F : 0x80;
    uint8_t ta1 = mode == RD_TEXA_7F_81_AEM ? 0x81 : 0x80;
    int aem = mode != RD_TEXA_80_80;

    if (aem && t[0] == 0 && t[1] == 0 && t[2] == 0) {
        return 0;
    }
    return (src == RD_TEXSRC_RGBA16 && t[3]) ? ta1 : ta0;
}

static Made s_t4, s_t4lin, s_t8, s_t8lin, s_t8c16, s_t8c16lin, s_t4c16, s_c16, s_c24, s_c32,
    s_c32ico, s_npot, s_scroll;

static void decodeChecks(void)
{
    Tim2Ext nearest = icoBlock(0, 0);
    Tim2Ext scroll = icoBlock(0, 0);

    s_t4 = makeIndexed("t4", 4, 0, 0, 16, 16, NULL);
    s_t4lin = makeIndexed("t4lin", 4, 0, 1, 32, 8, NULL);
    s_t4c16 = makeIndexed("t4c16", 4, 1, 1, 16, 8, NULL);
    s_t8 = makeIndexed("t8", 8, 0, 0, 16, 16, &nearest);
    s_t8lin = makeIndexed("t8lin", 8, 0, 1, 32, 16, NULL);
    s_t8c16 = makeIndexed("t8c16", 8, 1, 0, 16, 16, NULL);
    s_t8c16lin = makeIndexed("t8c16lin", 8, 1, 1, 16, 32, NULL);
    s_c16 = makeDirect("c16", 16, 16, 16, NULL);
    s_c24 = makeDirect("c24", 24, 16, 8, NULL);
    s_c32 = makeDirect("c32", 32, 8, 8, NULL);
    s_c32ico = makeDirect("c32ico", 32, 16, 16, &nearest);
    s_npot = makeDirect("npot", 32, 24, 10, NULL);
    scroll.csBgn = 0;
    scroll.csEnd = 15;
    scroll.csSpd = 1;
    scroll.csStp = 1;
    s_scroll = makeIndexed("scroll", 8, 0, 0, 16, 16, &scroll);

    const Made *all[] = {&s_t4,  &s_t4lin, &s_t4c16, &s_t8,     &s_t8lin, &s_t8c16, &s_t8c16lin,
                         &s_c16, &s_c24,   &s_c32,   &s_c32ico, &s_npot,  &s_scroll};
    const char *names[] = {
        "PSMT4 CSM1",        "PSMT4 index order", "PSMT4 16-bit CLUT",  "PSMT8 CSM1",
        "PSMT8 index order", "PSMT8 16-bit CSM1", "PSMT8 16-bit index", "PSMCT16",
        "PSMCT24",           "PSMCT32",           "PSMCT32 ICO",        "PSMCT32 24x10",
        "PSMT8 scroll"};
    for (size_t i = 0; i < sizeof(all) / sizeof(all[0]); i++) {
        CHECK(all[i]->id >= 0, "%s: tex_InitTexture", names[i]);
        checkTexels(names[i], all[i]->id, all[i]->ref, all[i]->w, all[i]->h, all[i]->padW,
                    all[i]->padH, all[i]->src);
    }

    /* PSMCT16 under the three TEXA modes, on the CPU */
    {
        const RdTexRec *t = texRec(s_c16.id);
        for (int mode = 0; t && mode < RD_TEXA_COUNT; mode++) {
            uint8_t *px = malloc((size_t)t->w * t->h * 4);
            int bad = 0;

            memcpy(px, t->pixels, (size_t)t->w * t->h * 4);
            rdtex_apply_texa(px, (size_t)t->w * t->h, RD_TEXSRC_RGBA16, (RdTexA)mode);
            for (int n = 0; n < s_c16.w * s_c16.h; n++) {
                bad += px[n * 4 + 3] != texaRef(&s_c16.ref[n * 4], RD_TEXSRC_RGBA16, (RdTexA)mode);
            }
            CHECK(bad == 0, "PSMCT16 TEXA mode %d: %d alphas differ", mode, bad);
            free(px);
        }
        t = texRec(s_c24.id);
        for (int mode = 0; t && mode < RD_TEXA_COUNT; mode++) {
            uint8_t *px = malloc((size_t)t->w * t->h * 4);
            int bad = 0;

            memcpy(px, t->pixels, (size_t)t->w * t->h * 4);
            rdtex_apply_texa(px, (size_t)t->w * t->h, RD_TEXSRC_RGB24, (RdTexA)mode);
            for (int n = 0; n < s_c24.w * s_c24.h; n++) {
                bad += px[n * 4 + 3] != texaRef(&s_c24.ref[n * 4], RD_TEXSRC_RGB24, (RdTexA)mode);
            }
            CHECK(bad == 0, "PSMCT24 TEXA mode %d: %d alphas differ", mode, bad);
            free(px);
        }
    }

    /* the rd_tex decoder alone: PSMT8H, PSMT4HL, PSMT4HH read the index from
       the top byte of a 32-bit texel */
    {
        static const uint32_t psms[3] = {RDTEX_PSMT8H, RDTEX_PSMT4HL, RDTEX_PSMT4HH};
        uint8_t img[8 * 4 * 4], out[8 * 4 * 4], clut[256 * 4];

        for (int i = 0; i < (int)sizeof(img); i++) {
            img[i] = (uint8_t)hash((uint32_t)i + 5);
        }
        for (int k = 0; k < 3; k++) {
            RdTexImage im;
            RdTexSrc src;
            int bad = 0;

            /* 256 entries in CSM1 order; 16 entries straight */
            for (int i = 0; i < 256; i++) {
                memcpy(&clut[(k == 0 ? csm1((uint32_t)i) : (uint32_t)i) * 4], pal32[i], 4);
            }
            memset(&im, 0, sizeof(im));
            im.w = 8;
            im.h = 4;
            im.psm = psms[k];
            im.cpsm = RDTEX_PSMCT32;
            im.clutColors = k == 0 ? 256 : 16;
            im.pixels = img;
            im.clut = clut;
            CHECK(rdtex_decode(&im, out, &src) == 0, "decode psm %u", psms[k]);
            for (int n = 0; n < 32; n++) {
                uint8_t b = img[n * 4 + 3];
                int idx = k == 0 ? b : k == 1 ? (b & 15) : (b >> 4);
                bad += memcmp(&out[n * 4], pal32[idx], 4) != 0;
            }
            CHECK(bad == 0, "psm %u: %d texels differ", psms[k], bad);
        }
    }
}

static void samplerChecks(void)
{
    const RdTexSampler *a = rdtex_sampler((uint32_t)s_c32ico.id, RDTEX_TEXA_REPLAY);
    const RdTexSampler *b = rdtex_sampler((uint32_t)s_c32.id, RDTEX_TEXA_REPLAY);

    CHECK(a && a->mag == RD_FILTER_NEAREST && a->min == RD_FILTER_NEAREST,
          "ICO block SMPMAG 0 SMPMIN 0: nearest");
    /* no ICO block: MMAG 1, MMIN GlobalStageSetting.texSampleMode (1) */
    CHECK(b && b->mag == RD_FILTER_LINEAR && b->min == RD_FILTER_LINEAR, "defaults: linear");
}

static void scrollChecks(void)
{
    const RdTexCacheStats *st = rdtex_stats();
    uint32_t before = tex_HostTextureId(s_scroll.id);
    uint32_t other = tex_HostTextureId(s_t8.id);
    uint32_t decodes = st->decodes, creates = st->creates, updates = st->updates;
    uint8_t *ref = malloc((size_t)16 * 16 * 4);

    /* one frame: tex_ResetVram runs the animation (systemStatus[5] == 0) */
    tex_ResetVram();
    CHECK(tex_HostTextureId(s_scroll.id) == before, "scroll: the same rd texture");
    CHECK(tex_HostTextureId(s_t8.id) == other, "scroll: the other texture is untouched");
    CHECK(st->decodes == decodes + 1 && st->updates == updates + 1 && st->creates == creates,
          "scroll: one re-expansion in place (decodes +%u, updates +%u, creates +%u)",
          st->decodes - decodes, st->updates - updates, st->creates - creates);
    /* CS-STP 1 over entries 0..15: entry i takes entry i+1's colour */
    for (int n = 0; n < 16 * 16; n++) {
        int idx = -1;
        for (int i = 0; i < 256; i++) {
            if (memcmp(&s_scroll.ref[n * 4], pal32[i], 4) == 0) {
                idx = i;
                break;
            }
        }
        if (idx >= 0 && idx < 16) {
            idx = (idx + 1) & 15;
        }
        memcpy(&ref[n * 4], idx >= 0 ? pal32[idx] : &s_scroll.ref[n * 4], 4);
    }
    checkTexels("PSMT8 after one CLUT scroll", s_scroll.id, ref, 16, 16, 16, 16, RD_TEXSRC_RGBA32);
    /* a frame with no change of content decodes nothing */
    decodes = st->decodes;
    tex_HostTextureId(s_t8.id);
    tex_HostTextureId(s_c16.id);
    CHECK(st->decodes == decodes, "hits decode nothing");
    free(ref);
}

static void cacheChecks(void)
{
    uint8_t img[4 * 4 * 2], img2[8 * 8 * 2];
    RdTexImage im;
    RdTex a, b, c, d;

    for (int i = 0; i < (int)sizeof(img); i++) {
        img[i] = (uint8_t)hash((uint32_t)i);
    }
    for (int i = 0; i < (int)sizeof(img2); i++) {
        img2[i] = (uint8_t)hash((uint32_t)i + 50);
    }
    memset(&im, 0, sizeof(im));
    im.w = im.h = 4;
    im.psm = RDTEX_PSMCT16;
    im.pixels = img;

    a = rdtex_store(1000, 1, RDTEX_TEXA_REPLAY, &im, NULL, "key");
    CHECK(a.id != 0, "store");
    CHECK(rdtex_find(1000, 1, RDTEX_TEXA_REPLAY).id == a.id, "hit on the same key");
    CHECK(rdtex_find(1000, 2, RDTEX_TEXA_REPLAY).id == 0, "miss on another generation");
    CHECK(rdtex_find(1000, 1, RD_TEXA_80_80_AEM).id == 0, "miss on another TEXA mode");
    b = rdtex_store(1000, 1, RD_TEXA_80_80_AEM, &im, NULL, "key baked");
    CHECK(b.id != 0 && b.id != a.id, "a baked TEXA variant is its own entry");
    {
        const RdTexRec *rb = rd__tex_rec(b.id), *ra = rd__tex_rec(a.id);
        int bad = 0;
        for (int n = 0; ra && rb && n < 16; n++) {
            bad += rb->pixels[n * 4 + 3] !=
                   texaRef(&ra->pixels[n * 4], RD_TEXSRC_RGBA16, RD_TEXA_80_80_AEM);
        }
        CHECK(ra && rb && rb->src == RD_TEXSRC_RGBA32 && bad == 0, "baked TEXA alphas (%d)", bad);
    }
    img[0] ^= 0xFF;
    c = rdtex_store(1000, 2, RDTEX_TEXA_REPLAY, &im, NULL, "key");
    CHECK(c.id == a.id, "a new generation of the same shape updates in place");
    CHECK(rdtex_find(1000, 1, RDTEX_TEXA_REPLAY).id == 0 &&
              rdtex_find(1000, 2, RDTEX_TEXA_REPLAY).id == a.id,
          "the entry holds the new generation");
    im.w = im.h = 8;
    im.pixels = img2;
    d = rdtex_store(1000, 3, RDTEX_TEXA_REPLAY, &im, NULL, "key");
    CHECK(d.id != 0 && d.id != a.id, "a new size is a new texture");
    CHECK(rd__tex_rec(a.id) != NULL, "the old texture lives until two frame ticks");
    rdtex_frame_tick();
    CHECK(rd__tex_rec(a.id) != NULL, "still after one");
    rdtex_frame_tick();
    CHECK(rd__tex_rec(a.id) == NULL, "destroyed after two");
    rdtex_drop(1000);
    CHECK(rdtex_find(1000, 3, RDTEX_TEXA_REPLAY).id == 0 &&
              rdtex_find(1000, 1, RD_TEXA_80_80_AEM).id == 0,
          "dropped");
    rdtex_frame_tick();
    rdtex_frame_tick();
    CHECK(rd__tex_rec(d.id) == NULL && rd__tex_rec(b.id) == NULL, "dropped textures destroyed");
}

/* ------------------------------------------------------- texture packs */

static int s_released;
static RdTex s_lastReleased;

static void onRelease(RdTex t)
{
    s_released++;
    s_lastReleased = t;
}

/* the 2x replacement's picture: texel (x, y) of a 16x16 pattern */
static void repPattern(uint32_t x, uint32_t y, uint8_t *o)
{
    const uint32_t h = hash(y * 16 + x + 4242u);
    o[0] = (uint8_t)h;
    o[1] = (uint8_t)(h >> 8);
    o[2] = (uint8_t)(h >> 16);
    o[3] = 0x80;
}

/* an RGBA8 TexpackImage of w x h, one level, each 2x2 (scale) block one
   pattern texel when scale is 2, else hashed texels */
static TexpackImage repImage(uint32_t w, uint32_t h, uint32_t scale)
{
    TexpackImage img;
    memset(&img, 0, sizeof(img));
    uint8_t *p = malloc((size_t)w * h * 4);
    for (uint32_t y = 0; p && y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            uint8_t *o = p + ((size_t)y * w + x) * 4;
            if (scale) {
                repPattern(x / scale, y / scale, o);
            } else {
                const uint32_t v = hash(y * w + x + 77u);
                memcpy(o, &v, 4);
            }
        }
    }
    img.fmt = RD_TEXEL_RGBA8;
    img.w = w;
    img.h = h;
    img.levels = 1;
    img.lv[0].data = p;
    img.lv[0].w = w;
    img.lv[0].h = h;
    img.lv[0].pitch = w * 4;
    img.lv[0].size = (size_t)w * h * 4;
    img.blob = p;
    img.bytes = img.lv[0].size;
    return img;
}

static void replacementChecks(void)
{
    uint8_t px[8 * 8 * 4];
    RdTexImage im;
    for (int i = 0; i < (int)sizeof(px); i++) {
        px[i] = (uint8_t)hash((uint32_t)i + 300);
    }
    memset(&im, 0, sizeof(im));
    im.w = im.h = 8;
    im.psm = RDTEX_PSMCT32;
    im.pixels = px;
    rdtex_set_release_hook(onRelease);
    s_released = 0;

    const RdTex a = rdtex_store(2000, 1, RDTEX_TEXA_REPLAY, &im, NULL, "orig");
    TexpackImage img = repImage(16, 16, 2);
    const RdTex r = rdtex_create_replacement(&img, 8, 8, "rep");
    const RdTexRec *rr = rd__tex_rec(r.id);
    CHECK(r.id && rr && img.blob == NULL && img.levels == 0, "the image moved into the texture");
    CHECK(rr && rr->replacement && rr->kind == RD_TEXKIND_IMAGE && rr->format == RD_TEXEL_RGBA8 &&
              rr->src == RD_TEXSRC_RGBA32 && rr->pixels == NULL && rr->w == 16 && rr->h == 16 &&
              rr->uvW == 8 && rr->uvH == 8 && rr->dirty && rr->pending &&
              rr->pending->levels == 5 && rr->mipLevels == 5,
          "replacement record (levels %u)", rr && rr->pending ? rr->pending->levels : 0);
    if (rr && rr->pending && rr->pending->levels == 5) {
        /* level 1 of a 2x2-block picture is the picture */
        const TexpackImageLevel *l1 = &rr->pending->lv[1];
        uint8_t want[4];
        repPattern(5, 3, want);
        CHECK(l1->w == 8 && l1->h == 8 && l1->pitch == 32 &&
                  memcmp(l1->data + (3 * 8 + 5) * 4, want, 4) == 0,
              "the box chain's level 1");
    }
    /* a stale generation is refused, the right one installs */
    CHECK(rdtex_replace(2000, 2, RDTEX_TEXA_REPLAY, r) == -1, "stale generation refused");
    CHECK(rdtex_replace(2001, 1, RDTEX_TEXA_REPLAY, r) == -1, "unknown id refused");
    CHECK(rdtex_replace(2000, 1, RDTEX_TEXA_REPLAY, r) == 0, "rdtex_replace");
    CHECK(rdtex_find(2000, 1, RDTEX_TEXA_REPLAY).id == r.id, "the entry binds the replacement");
    CHECK(rdtex_stats()->replaced >= 1 && s_released == 0, "replaced, nothing released yet");
    rd_update_texture(r, px); /* no CPU texels: ignored */
    CHECK(rd__tex_rec(r.id) && rd__tex_rec(r.id)->pixels == NULL, "rd_update_texture leaves it");
    rdtex_frame_tick();
    rdtex_frame_tick();
    CHECK(rd__tex_rec(a.id) == NULL, "the game's texture destroyed two ticks later");

    /* a new generation (a CLUT scroll) of the same shape: a new texture of
       the game's own, the replacement released */
    const RdTex b = rdtex_store(2000, 2, RDTEX_TEXA_REPLAY, &im, NULL, "orig");
    CHECK(b.id && b.id != r.id && s_released == 1 && s_lastReleased.id == r.id,
          "a new store gives the replacement up (%d)", s_released);
    CHECK(rd__tex_rec(b.id) && rd__tex_rec(b.id)->pixels &&
              memcmp(rd__tex_rec(b.id)->pixels, px, 16) == 0,
          "the game's texels again");
    rdtex_frame_tick();
    rdtex_frame_tick();
    CHECK(rd__tex_rec(r.id) == NULL, "the replacement destroyed (pending freed with it)");

    /* revert: the entry forgotten, the next bind misses */
    img = repImage(16, 16, 2);
    const RdTex r2 = rdtex_create_replacement(&img, 8, 8, "rep2");
    CHECK(rdtex_replace(2000, 2, RDTEX_TEXA_REPLAY, r2) == 0, "second replacement");
    rdtex_revert_replacements();
    CHECK(s_released == 2 && s_lastReleased.id == r2.id, "revert releases it");
    CHECK(rdtex_find(2000, 2, RDTEX_TEXA_REPLAY).id == 0, "revert: the next bind decodes again");
    const RdTex c = rdtex_store(2000, 2, RDTEX_TEXA_REPLAY, &im, NULL, "orig");
    CHECK(c.id && rdtex_find(2000, 2, RDTEX_TEXA_REPLAY).id == c.id, "decoded again");

    /* drop */
    img = repImage(16, 16, 2);
    const RdTex r3 = rdtex_create_replacement(&img, 8, 8, "rep3");
    CHECK(rdtex_replace(2000, 2, RDTEX_TEXA_REPLAY, r3) == 0, "third replacement");
    rdtex_drop(2000);
    CHECK(s_released == 3 && s_lastReleased.id == r3.id, "drop releases it");
    for (int i = 0; i < 3; i++) {
        rdtex_frame_tick();
    }
    CHECK(rd__tex_rec(r2.id) == NULL && rd__tex_rec(r3.id) == NULL && rd__tex_rec(b.id) == NULL &&
              rd__tex_rec(c.id) == NULL,
          "everything retired is destroyed");

    /* BC without a device: refused, the image untouched */
    TexpackImage bc;
    memset(&bc, 0, sizeof(bc));
    uint8_t blocks[16];
    memset(blocks, 0, sizeof(blocks));
    bc.fmt = RD_TEXEL_BC1;
    bc.w = bc.h = 4;
    bc.levels = 1;
    bc.lv[0] = (TexpackImageLevel){blocks, 4, 4, 8, 8};
    bc.blob = blocks;
    CHECK(rdtex_create_replacement(&bc, 4, 4, "bc").id == 0 && bc.blob == blocks,
          "BC refused without a device, image untouched");

    /* the chain of a size that is not a power of two: 13x5, 6x2, 3x1, 1x1 */
    img = repImage(13, 5, 0);
    CHECK(rdtex_replacement_mips(&img) == 0 && img.levels == 4 && img.lv[1].w == 6 &&
              img.lv[1].h == 2 && img.lv[2].w == 3 && img.lv[2].h == 1 && img.lv[3].w == 1 &&
              img.lv[3].h == 1 && img.bytes == rdtex_mip_chain_bytes(13, 5) + 13 * 5 * 4,
          "13x5 chain");
    CHECK(rdtex_replacement_mips(&img) == -1, "a second chain refused");
    texpack_free_image(&img);
    /* a lattice (wires every 4th row and column, (200, 180,
     * 160) alpha 0x80; holes black alpha 0): level 1 is the alpha-weighted
     * box chain exactly, with no coverage boost (the boost would raise the
     * 0x20 texels over 64) */
    img = repImage(16, 16, 0);
    {
        uint8_t *p = (uint8_t *)img.lv[0].data;
        for (int i = 0; i < 256; i++) {
            const int wire = (i % 16) % 4 == 0 || (i / 16) % 4 == 0;
            p[i * 4 + 0] = wire ? 200 : 0;
            p[i * 4 + 1] = wire ? 180 : 0;
            p[i * 4 + 2] = wire ? 160 : 0;
            p[i * 4 + 3] = wire ? 0x80 : 0;
        }
        static uint8_t want[16 * 16 * 4];
        const uint32_t wn = rdtex_build_mip_chain(p, 16, 16, want, 1);
        CHECK(rdtex_replacement_mips(&img) == 0 && img.levels == wn + 1 &&
                  memcmp(img.lv[1].data, want, rdtex_mip_chain_bytes(16, 16)) == 0,
              "a replacement's chain is the alpha-weighted box chain, no coverage kept");
        const uint8_t *l1 = img.lv[1].data;
        int over = 0, top = 0, dark = 0;
        for (int i = 0; i < 64; i++) {
            over += l1[i * 4 + 3] > 0x60;
            top += l1[i * 4 + 3] == 0x60;
            dark += l1[i * 4 + 3] && l1[i * 4] != 200;
        }
        /* level 1: 0x60 where both coordinates are even (three wire texels
         * of four), 0x40 where one is, 0 where neither; a coverage boost
         * at 64 would raise them (a quarter over 64, the base 7/16) */
        CHECK(over == 0 && top == 16 && dark == 0,
              "replacement lattice level 1: %d texels raised over 0x60, %d at 0x60 (16 "
              "expected), %d off the wire colour",
              over, top, dark);
    }
    texpack_free_image(&img);
    /* a replacement destroyed before its upload frees its levels */
    img = repImage(8, 8, 0);
    const RdTex r4 = rdtex_create_replacement(&img, 8, 8, "rep4");
    CHECK(r4.id && rd__tex_rec(r4.id)->pending, "pending");
    rd_destroy_texture(r4);
    rdtex_set_release_hook(NULL);
}

static void recordFrame(void);
static void sprite(int px, int py, int w, int h);

/* the entry key (table index, generation) Texture.c stores a texture
   under: the generation is serial * 8 + level, found by asking */
static uint32_t entryGen(int idx)
{
    const uint32_t want = tex_HostTextureId(idx);
    for (uint32_t gen = 1; gen < 8u * 4096u; gen++) {
        if (rdtex_find((uint32_t)idx, gen, RDTEX_TEXA_REPLAY).id == want) {
            return gen;
        }
    }
    return 0;
}

static void replacementPixels(void)
{
    /* the PSMT8 sprite: a 32x32 RGBA8 replacement of its 16x16 texture */
    const uint32_t g8 = entryGen(s_t8.id);
    TexpackImage img = repImage(32, 32, 2);
    const RdTex r = rdtex_create_replacement(&img, 16, 16, "rep t8");
    CHECK(g8 && r.id && rdtex_replace((uint32_t)s_t8.id, g8, RDTEX_TEXA_REPLAY, r) == 0,
          "replace the PSMT8 texture (gen %u)", g8);
    /* the PSMCT16 sprite: a BC3 16x16, one colour, alpha 0x80 */
    const uint32_t g16 = entryGen(s_c16.id);
    TexpackImage bc;
    memset(&bc, 0, sizeof(bc));
    uint8_t *blocks = malloc(16 * 16);
    for (int i = 0; i < 16; i++) {
        uint8_t *o = blocks + i * 16;
        memset(o, 0, 16);
        o[0] = o[1] = 0x80;  /* alpha0 = alpha1 = 0x80, indices 0 */
        o[8] = o[10] = 0x1F; /* colour0 = colour1 = 0x001F: blue */
        o[9] = o[11] = 0x00;
    }
    bc.fmt = RD_TEXEL_BC3;
    bc.w = bc.h = 16;
    bc.levels = 1;
    bc.lv[0] = (TexpackImageLevel){blocks, 16, 16, 64, 256};
    bc.blob = blocks;
    bc.bytes = 256;
    const RdTex rb = rdtex_create_replacement(&bc, 16, 16, "rep c16");
    CHECK(g16 && rb.id && rdtex_replace((uint32_t)s_c16.id, g16, RDTEX_TEXA_REPLAY, rb) == 0,
          "replace the PSMCT16 texture with BC3");
    if (failures) {
        return;
    }
    gif_HostFrameReset();
    dl_Clear();
    recordFrame();
    uint32_t w = 0, h = 0;
    uint8_t *px = malloc(512 * 512 * 4);
    if (!px || !rd__read_target(rd_target(RD_TARGET_SCENE), px, 512 * 512 * 4, &w, &h) ||
        w != 512) {
        CHECK(0, "SCENE readback");
        free(px);
        return;
    }
    int bad = 0;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            const uint8_t *g = &px[((256 + y) * 512 + 256 + x) * 4];
            uint8_t e[4];
            repPattern((uint32_t)x, (uint32_t)y, e);
            if (memcmp(g, e, 4) != 0 && bad++ < 4) {
                printf("  replaced PSMT8 pixel %d,%d: %u,%u,%u,%u expected %u,%u,%u,%u\n", x, y,
                       g[0], g[1], g[2], g[3], e[0], e[1], e[2], e[3]);
            }
        }
    }
    CHECK(bad == 0, "the 2x replacement at the GS UVs: %d pixels differ", bad);
    bad = 0;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            const uint8_t *g = &px[((256 + y) * 512 + 288 + x) * 4];
            const uint8_t e[4] = {0, 0, 255, 0x80};
            if (memcmp(g, e, 4) != 0 && bad++ < 4) {
                printf("  replaced PSMCT16 pixel %d,%d: %u,%u,%u,%u expected 0,0,255,128\n", x, y,
                       g[0], g[1], g[2], g[3]);
            }
        }
    }
    CHECK(bad == 0, "the BC3 replacement (no TEXA on pack texels): %d pixels differ", bad);
    free(px);

    /* over the ring's 4 MB: its own upload buffer */
    img = repImage(1024, 1024, 0);
    uint8_t *ref = malloc(img.lv[0].size), *got = malloc(img.lv[0].size);
    memcpy(ref, img.lv[0].data, img.lv[0].size);
    const RdTex big = rdtex_create_replacement(&img, 64, 64, "rep big");
    rd_begin_frame();
    rd_end_frame(0);
    const RdTexRec *br = rd__tex_rec(big.id);
    CHECK(br && br->pending == NULL && br->mipLevels == 11, "the big replacement uploaded");
    CHECK(rd__read_texture(big, got, 1024 * 1024 * 4, &w, &h) && w == 1024 &&
              memcmp(got, ref, 1024 * 1024 * 4) == 0,
          "the big replacement reads back");
    rd_destroy_texture(big);
    free(ref);
    free(got);
}

/* Texture.c's own scroll on the device: the texture with csSpd 1 and csStp 1
   over 16 entries goes round in 16 game frames; from its second round on
   no frame uploads anything (rd_tex_phases.h), and the sprite shows the
   texels of the frame's state */
static void scrollPixels(void)
{
    static const uint8_t black[4] = {0, 0, 0, 0};
    const RdTarget scene = rd_target(RD_TARGET_SCENE);
    uint8_t *px = malloc(512 * 512 * 4);
    uint32_t round[3] = {0, 0, 0};
    int bad = 0;

    for (int i = 0; px && i < 48; i++) {
        uint32_t w = 0, h = 0;
        gif_HostFrameReset();
        dl_Clear();
        tex_ResetVram(); /* the scroll's step */
        dl_SetDLPriority(0);
        rd_set_target(scene, scene, 512, 512, 1);
        rd_clear_target(scene, black, 1, 0);
        tex_TransTexture(s_scroll.id, 11);
        gif_StartPacketPri(11);
        sprite(0, 0, 16, 16);
        gif_EndPacket();
        dl_Swap();
        round[i / 16] += g_rdPerf.textureUploads;
        const RdTexRec *t = texRec(s_scroll.id);
        if (!t || !rd__read_target(scene, px, 512 * 512 * 4, &w, &h) || w != 512) {
            CHECK(0, "scroll: SCENE readback");
            break;
        }
        for (int n = 0; n < 16 * 16; n++) {
            bad +=
                memcmp(&px[((256 + n / 16) * 512 + 256 + n % 16) * 4], &t->pixels[n * 4], 4) != 0;
        }
    }
    printf("scroll on the device: %u, %u, %u texture uploads in rounds of 16 frames\n", round[0],
           round[1], round[2]);
    CHECK(bad == 0, "scroll on the device: %d pixels differ", bad);
    CHECK(round[0] >= 16, "scroll: %u uploads in the first round, 16 states", round[0]);
    CHECK(round[1] == 0 && round[2] == 0, "scroll: %u uploads in the second round, %u in the third",
          round[1], round[2]);
    free(px);
}

/* --------------------------------------------- the decoder and the frame */

typedef struct Walk {
    int screens;
    RdStateBlock st[8];
} Walk;

static void collect(void *user, int list, uint32_t index, const RdCmd *c, const RdStateBlock *s)
{
    Walk *w = user;
    (void)index;
    if (list == 11 && c->type == RDC_SCREEN && w->screens < 8) {
        w->st[w->screens++] = *s;
    }
}

/* a sprite of w x h texels, 1:1 at pixel (256 + px, 256 + py) of SCENE */
static void sprite(int px, int py, int w, int h)
{
    GifRect r = {px * 16, py * 16, w * 16, h * 16};
    GifRect uv = {8, 8, w * 16, h * 16};
    GifColor col = {128, 128, 128, 128};

    gif_SpriteSensitiveOrg(&r, 0, &uv, &col, 0);
}

static void recordFrame(void)
{
    static const uint8_t black[4] = {0, 0, 0, 0};

    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), 512, 512, 1);
    rd_clear_target(rd_target(RD_TARGET_SCENE), black, 1, 0);
    /* PSMT8, ICO block nearest */
    tex_TransTexture(s_t8.id, 11);
    gif_StartPacketPri(11);
    sprite(0, 0, 16, 16);
    gif_EndPacket();
    /* PSMCT16, no ICO block (linear), TEXA 7F/81 + AEM */
    tex_TransTexture(s_c16.id, 11);
    gif_StartPacketPri(11);
    gif_SetGsReg(0x3B, 0x810000807FLL);
    sprite(32, 0, 16, 16);
    gif_EndPacket();
    dl_Swap();
}

static void checkRecording(const RdFrame *f)
{
    Walk w;
    memset(&w, 0, sizeof(w));
    RdStateBlock s = f->startState;
    rd__walk(f, 0, &s, collect, &w);
    CHECK(w.screens == 2, "list 11 holds %d screen batches, expected 2", w.screens);
    if (w.screens != 2) {
        return;
    }
    CHECK(w.st[0].ds.texEnabled && w.st[0].tex == tex_HostTextureId(s_t8.id),
          "sprite 1 binds the cached PSMT8 texture (%u, expected %u)", w.st[0].tex,
          tex_HostTextureId(s_t8.id));
    CHECK(w.st[0].ds.magFilter == RD_FILTER_NEAREST && w.st[0].ds.minFilter == RD_FILTER_NEAREST,
          "sprite 1: TEX1 from the ICO block (nearest)");
    /* TEST from the record: ATE GREATER AREF 96 AFAIL FB_ONLY, Z GEQUAL */
    CHECK(w.st[0].ds.test.ate == 1 && w.st[0].ds.test.atst == 6 && w.st[0].ds.test.aref == 96 &&
              w.st[0].ds.test.afail == 1 && w.st[0].ds.test.ztst == RD_ZTST_GEQUAL,
          "sprite 1: the record's TEST (ate %d atst %d aref %d afail %d ztst %d)",
          w.st[0].ds.test.ate, w.st[0].ds.test.atst, w.st[0].ds.test.aref, w.st[0].ds.test.afail,
          w.st[0].ds.test.ztst);
    CHECK(w.st[1].tex == tex_HostTextureId(s_c16.id), "sprite 2 binds the cached PSMCT16 texture");
    CHECK(w.st[1].ds.magFilter == RD_FILTER_LINEAR, "sprite 2: TEX1 default (linear)");
    CHECK(w.st[1].ds.texa == RD_TEXA_7F_81_AEM, "sprite 2: TEXA 7F/81 AEM");
    CHECK(gif_HostUndecodedTotal() == 0, "%u undecoded register writes", gif_HostUndecodedTotal());
}

/* The view's zoom as the game's side of the renderer's rule gives it
   (port/game/tex_zoom.c, whose own check is rd_gsbase_test's) */
static float s_zoomPercent = 100.0f;

static void zoomNow(const RdCamera *cam, RdTexZoom *out)
{
    (void)cam;
    out->percent = s_zoomPercent;
    out->gameScales = ICO_NTSCAUG6 ? 1 : 0;
}

/* The TEX1 fields a sprite of m is drawn with on region r at percent, the
   level update made as that disc's gsb_SetVSMatrix makes it */
static uint32_t zoomedTex1(const Made *m, int r, float percent)
{
    const int keep = ico_region;
    Walk w;

    ico_region = r;
    s_zoomPercent = percent;
    if (!ICO_JUN26) { /* its gsb_SetVSMatrix has no such call */
        tex_UpdateMipMapLevel(percent * 100.0f * 512.0f / 640.0f / 100.0f);
    }
    dl_Clear();
    tex_ResetVram(); /* a frame's start: the texture is sent again */
    RdCamera cam;
    memset(&cam, 0, sizeof(cam));
    cam.view[0] = cam.view[5] = cam.view[10] = cam.view[15] = 1.0f;
    rd_set_camera(&cam);
    dl_SetDLPriority(0);
    tex_TransTexture(m->id, 11);
    gif_StartPacketPri(11);
    sprite(0, 0, 16, 16);
    gif_EndPacket();
    dl_Swap();
    ico_region = keep;
    memset(&w, 0, sizeof(w));
    const RdFrame *f = rd__last_frame();
    if (f != NULL) {
        RdStateBlock s = f->startState;
        rd__walk(f, 0, &s, collect, &w);
    }
    CHECK(w.screens == 1, "zoom: list 11 holds %d screen batches, expected 1", w.screens);
    return w.st[0].tex1Lod;
}

static void zoomChecks(void)
{
    Tim2Ext e = icoBlock(1, 3);
    e.mipmapK = -148;
    Made m = makeDirect("zoomwall", 32, 16, 16, &e);
    rd_set_tex_zoom_fn(zoomNow);
    for (int r = 0; r < ICO_REGION_COUNT; r++) {
        tex_UpdateMipMapLevel(80.0f); /* the record as loaded: no other disc's zoom left in it */
        const uint32_t at = zoomedTex1(&m, r, 100.0f), in = zoomedTex1(&m, r, 296.0f);
        CHECK(RD_TEX1_K(at) == -148 && RD_TEX1_MMIN(at) == 3,
              "zoom: region %d at 100 %%: K %d, MMIN %d; -148, 3", r, RD_TEX1_K(at),
              (int)RD_TEX1_MMIN(at));
        CHECK(RD_TEX1_K(in) == -438 && RD_TEX1_MMIN(in) == 3,
              "zoom: region %d at 296 %%: K %d, MMIN %d; -438, 3", r, RD_TEX1_K(in),
              (int)RD_TEX1_MMIN(in));
        CHECK((at ^ in) == ((at ^ in) & (0xFFFu << 16)), "zoom: region %d: K alone changes", r);
    }
    (void)zoomedTex1(&m, ICO_REGION_PAL, 100.0f);
    rd_set_tex_zoom_fn(NULL);
    free(m.ref);
}

/* The June 2001 demo's tex_TransTexture (tex_setTexReg's PATH1 packet):
   the sprite after it binds the texture it sent, as on the other discs.
   A texture made under the demo's region (its own packet builder), drawn
   after the PSMCT16 texture was bound, so a TEX0 left undecoded shows as
   the PSMCT16 texture. */
static void jun26Checks(void)
{
    const int keep = ico_region;
    Walk w;

    ico_region = ICO_REGION_JUN26;
    Made j = makeIndexed("jun26", 8, 0, 0, 16, 16, NULL);
    dl_Clear();
    dl_SetDLPriority(0);
    tex_TransTexture(s_c16.id, 11);
    gif_StartPacketPri(11);
    sprite(0, 0, 16, 16);
    gif_EndPacket();
    tex_TransTexture(j.id, 11);
    gif_StartPacketPri(11);
    sprite(32, 0, 16, 16);
    gif_EndPacket();
    dl_Swap();
    ico_region = keep;
    const RdFrame *f = rd__last_frame();
    CHECK(f != NULL, "jun26: a closed frame");
    if (f == NULL) {
        free(j.ref);
        return;
    }
    memset(&w, 0, sizeof(w));
    RdStateBlock s = f->startState;
    rd__walk(f, 0, &s, collect, &w);
    CHECK(w.screens == 2, "jun26: list 11 holds %d screen batches, expected 2", w.screens);
    if (w.screens == 2) {
        CHECK(w.st[1].ds.texEnabled && w.st[1].tex == tex_HostTextureId(j.id),
              "jun26: the sprite binds the texture sent (%u, expected %u; the one before %u)",
              w.st[1].tex, tex_HostTextureId(j.id), tex_HostTextureId(s_c16.id));
        CHECK(w.st[1].ds.magFilter == RD_FILTER_LINEAR, "jun26: TEX1 default (linear)");
    }
    CHECK(gif_HostUndecodedTotal() == 0, "jun26: %u undecoded register writes",
          gif_HostUndecodedTotal());
    free(j.ref);
}

static void checkPixels(void)
{
    uint32_t w = 0, h = 0;
    uint8_t *px = malloc(512 * 512 * 4);
    int bad = 0;

    if (!px || !rd__read_target(rd_target(RD_TARGET_SCENE), px, 512 * 512 * 4, &w, &h) ||
        w != 512) {
        CHECK(0, "SCENE readback");
        free(px);
        return;
    }
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            const uint8_t *g = &px[((256 + y) * 512 + 256 + x) * 4];
            const uint8_t *e = &s_t8.ref[(y * 16 + x) * 4];
            if (memcmp(g, e, 4) != 0 && bad++ < 4) {
                printf("  PSMT8 pixel %d,%d: %u,%u,%u,%u expected %u,%u,%u,%u\n", x, y, g[0], g[1],
                       g[2], g[3], e[0], e[1], e[2], e[3]);
            }
        }
    }
    CHECK(bad == 0, "PSMT8 sprite: %d pixels differ", bad);
    bad = 0;
    for (int y = 0; y < 16; y++) {
        for (int x = 0; x < 16; x++) {
            const uint8_t *g = &px[((256 + y) * 512 + 288 + x) * 4];
            const uint8_t *t = &s_c16.ref[(y * 16 + x) * 4];
            uint8_t e[4] = {t[0], t[1], t[2], texaRef(t, RD_TEXSRC_RGBA16, RD_TEXA_7F_81_AEM)};
            if (memcmp(g, e, 4) != 0 && bad++ < 4) {
                printf("  PSMCT16 pixel %d,%d: %u,%u,%u,%u expected %u,%u,%u,%u\n", x, y, g[0],
                       g[1], g[2], g[3], e[0], e[1], e[2], e[3]);
            }
        }
    }
    CHECK(bad == 0, "PSMCT16 sprite under TEXA 7F/81+AEM: %d pixels differ", bad);
    /* outside: the clear */
    CHECK(px[(250 * 512 + 250) * 4] == 0, "outside the sprites");
    free(px);
}

/* The render thread (rd_thread.h): the same frame replayed on the
 * renderer's own thread, each replay handed over without waiting
 * (rd__replay_frame_async), while this thread, the game's side, records the
 * next frame through the texture cache and updates a texture of its own
 * between them (rd__texlock_wait holds each change until the replay's reads
 * end).  The picture is the one replayed here, the pictures and the waits
 * counted.  Under the tsan build (docs/port/TESTING_PROGRAMS.md, rd_tex) a
 * report is a failure. */
static void threadPixels(void)
{
    if (rhi_backend_is_gl(rhi_backend())) {
        printf("render thread: not with OpenGL here (its context stays on the test's thread)\n");
        return;
    }
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "render thread: the renderer's own thread could not start");
        return;
    }
    RdThreadBlock b;
    rd_thread_block_take(&b); /* the block from here */
    uint8_t *pat = malloc(64 * 64 * 4);
    RdTex u = rd_create_texture(64, 64, NULL, RD_TEXA_80_80, "updater");
    const int frames = 30;
    int handed = 0;
    for (int k = 0; k < frames && pat; k++) {
        gif_HostFrameReset();
        dl_Clear();
        recordFrame();
        const RdFrame *f = rd__last_frame();
        handed += f != NULL && rd__replay_frame_async(f, 0, false);
        /* the game's side goes on while the replay runs */
        for (int i = 0; i < 64 * 64 * 4; i++) {
            pat[i] = (uint8_t)(hash((uint32_t)(k * 64 * 64 * 4 + i)) & 0xFF);
        }
        rd_update_texture(u, pat);
    }
    (void)rd_thread_drain();
    rd_thread_block_take(&b);
    CHECK(handed == frames && b.pictures >= (unsigned)frames,
          "render thread: %d of %d replays handed over, %u pictures run there", handed, frames,
          b.pictures);
    printf("render thread: %u pictures, %u waits of the game's side for their reads (%.2f ms, "
           "longest %.2f ms), %u textures retired\n",
           b.pictures, b.readWaits, b.readWaitMs, b.readWaitMaxMs, b.retired);
    checkPixels();         /* the last replay's SCENE: as on this thread */
    rd_destroy_texture(u); /* to the retire list: destroyed at the stop below */
    free(pat);
    rd_thread_local_stop();
}

/* An environment variable set (v) or removed (NULL) */
static void setEnv(const char *name, const char *v)
{
#ifdef _WIN32
    _putenv_s(name, v ? v : "");
#else
    if (v) {
        setenv(name, v, 1);
    } else {
        unsetenv(name);
    }
#endif
}

/* The render thread's hook (rd_thread.h rd__thread_test_hook): mode 1
 * holds the slot ahead (at RD_READ_PHASES) until this thread releases it,
 * as a GPU fence that does not pass; mode 2 holds the first picture's walk
 * open for holdMs (its reads go on) and numbers each picture's start
 * (RD_READ_INTERP) in one sequence with this thread's calls */
static struct {
    IcoMutex *m;
    IcoCond *c;
    int mode;
    int entered, release, held;
    unsigned seq, begun[4], nBegun;
    double holdMs;
} s_hk;

static void hookWait(int *flag)
{
    ico_mutex_lock(s_hk.m);
    while (!*flag) {
        ico_cond_wait(s_hk.c, s_hk.m);
    }
    ico_mutex_unlock(s_hk.m);
}

static void hookSet(int *flag)
{
    ico_mutex_lock(s_hk.m);
    *flag = 1;
    ico_cond_broadcast(s_hk.c);
    ico_mutex_unlock(s_hk.m);
}

static unsigned hookSeq(void)
{
    ico_mutex_lock(s_hk.m);
    const unsigned n = ++s_hk.seq;
    ico_mutex_unlock(s_hk.m);
    return n;
}

static void testHook(int at)
{
    if (s_hk.mode == 1 && at == RD_READ_PHASES) {
        hookSet(&s_hk.entered);
        hookWait(&s_hk.release);
    } else if (s_hk.mode == 2 && at == RD_READ_INTERP) {
        const unsigned n = hookSeq();
        if (s_hk.nBegun < 4) {
            s_hk.begun[s_hk.nBegun++] = n;
        }
    } else if (s_hk.mode == 2 && at == RD_READ_WALK && !s_hk.held) {
        s_hk.held = 1;
        hookSet(&s_hk.entered);
        const double t0 = ico_thread_now_ms();
        while (ico_thread_now_ms() - t0 < s_hk.holdMs) {
            /* the picture's reads held open */
        }
    }
}

static bool hookStart(int mode)
{
    memset(&s_hk, 0, sizeof(s_hk));
    s_hk.m = ico_mutex_create();
    s_hk.c = ico_cond_create();
    s_hk.mode = mode;
    s_hk.holdMs = 300.0;
    if (!s_hk.m || !s_hk.c) {
        CHECK(0, "render thread: the hook's lock");
        return false;
    }
    rd__thread_test_hook(testHook);
    return true;
}

static void hookStop(void)
{
    rd__thread_test_hook(NULL);
    ico_cond_destroy(s_hk.c);
    ico_mutex_destroy(s_hk.m);
    memset(&s_hk, 0, sizeof(s_hk));
}

/* The slot ahead (rd_thread.h rd__slot_ahead_take): a picture handed over
 * ends by waiting for the next picture's frame slot outside its reads.
 * With that wait held (the hook, as a fence that does not pass), this
 * thread's calls that change the renderer's state (rd_update_texture,
 * rdtex_find: rd__texlock_wait) return at once: no read wait while the
 * render thread still waits; the next picture then takes the slot waited
 * for (no wait inside its reads; the same frame again, as a frame closed
 * between would be replayed by rd_end_frame under the Original preset and
 * take that slot first) and its SCENE is the same.  Under
 * ICO_RD_SLOT_AHEAD=0 every picture waits inside its reads, none ahead.
 * Run as the device has it (the submit thread with the frame slots apart
 * or one at a time, where nothing is waited for ahead) and with
 * ICO_RD_SUBMIT_THREAD=0 (the render thread submits: always ahead). */
static void threadSlotAhead(void)
{
    if (rhi_backend_is_gl(rhi_backend())) {
        return;
    }
    for (int run = 0; run < 3; run++) {
        setEnv("ICO_RD_SUBMIT_THREAD", run == 1 ? "0" : NULL);
        setEnv("ICO_RD_SLOT_AHEAD", run == 2 ? "0" : NULL);
        const char *name = run == 0   ? "as the device has it"
                           : run == 1 ? "ICO_RD_SUBMIT_THREAD=0"
                                      : "ICO_RD_SLOT_AHEAD=0";
        if (!rd_thread_local_start(RD_THREAD_ON)) {
            CHECK(0, "slot ahead, %s: the renderer's own thread could not start", name);
            break;
        }
        /* nothing waited for ahead with the submit thread on and the frame
           slots one at a time, or with the switch off */
        const bool ahead = run != 2 && !(rd_thread_submit_on() && !rd_thread_submit_slots_apart());
        /* the window's step rule asks it on its own thread (this one):
           the same answer as the render thread's (issue 230: false here
           with the submit thread and the slots apart) */
        CHECK(rd_thread_slot_ahead_on() == ahead,
              "slot ahead, %s: asked on the game side it reads %d, the render thread's slot "
              "ahead %d (the submit thread %d, its slots apart %d)",
              name, (int)rd_thread_slot_ahead_on(), (int)ahead, (int)rd_thread_submit_on(),
              (int)rd_thread_submit_slots_apart());
        RdThreadBlock b, mid;
        uint8_t *pat = malloc(64 * 64 * 4);
        RdTex u = rd_create_texture(64, 64, NULL, RD_TEXA_80_80, "slot ahead");
        rd_thread_block_take(&b); /* the block from here */
        memset(&mid, 0, sizeof(mid));
        if (!pat || !hookStart(ahead ? 1 : 0)) {
            free(pat);
            rd_thread_local_stop();
            break;
        }
        gif_HostFrameReset();
        dl_Clear();
        recordFrame();
        const RdFrame *f = rd__last_frame();
        const bool posted = f != NULL && rd__replay_frame_async(f, 0, false);
        CHECK(posted, "slot ahead, %s: picture 1 handed over", name);
        if (posted && ahead) {
            hookWait(&s_hk.entered); /* the render thread in the slot ahead, held */
            for (int i = 0; i < 64 * 64 * 4; i++) {
                pat[i] = (uint8_t)(hash((uint32_t)(i + 77)) & 0xFF);
            }
            const double t0 = ico_thread_now_ms();
            rd_update_texture(u, pat);
            (void)rdtex_find((uint32_t)s_t8.id, 1u, RDTEX_TEXA_REPLAY);
            const double ms = ico_thread_now_ms() - t0;
            rd_thread_block_take(&mid);
            CHECK(mid.readWaits == 0 && !s_hk.release,
                  "slot ahead, %s: with the slot's wait held, the game side's calls waited %u "
                  "times (%.2f ms)",
                  name, mid.readWaits, ms);
            hookSet(&s_hk.release);
        }
        (void)rd_thread_drain();
        rd_thread_block_take(&b);
        if (ahead) {
            /* picture 1, the first: its own slot inside its reads */
            CHECK(mid.fenceInside + b.fenceInside == 1 && mid.aheads + b.aheads == 1 &&
                      mid.readWaits + b.readWaits == 0,
                  "slot ahead, %s: picture 1 waited for its own slot inside its reads (%u, the "
                  "first), then for the next slot ahead (%u), no read wait (%u)",
                  name, mid.fenceInside + b.fenceInside, mid.aheads + b.aheads,
                  mid.readWaits + b.readWaits);
        }
        s_hk.mode = 0;
        /* picture 2: the slot waited for ahead, no wait inside its reads.
           The same closed frame again, nothing recorded between: under the
           test's Original preset (interpolation off) rd_end_frame replays
           each frame it closes on the render thread (rd__on_host, a call
           the game side waits for), and that replay would take the slot
           waited for ahead first, as any replay after it does */
        CHECK(f != NULL && rd__replay_frame_async(f, 0, false),
              "slot ahead, %s: picture 2 handed over", name);
        (void)rd_thread_drain();
        rd_thread_block_take(&b);
        if (ahead) {
            CHECK(b.pictures == 1 && b.fenceInside == 0 && b.aheads == 1,
                  "slot ahead, %s: picture 2 took the slot waited for (%u inside its reads, %u "
                  "ahead after it, %u pictures)",
                  name, b.fenceInside, b.aheads, b.pictures);
        } else {
            CHECK(b.aheads == 0 && b.fenceInside == b.pictures,
                  "slot ahead, %s: nothing waited for ahead (%u), each picture's slot inside its "
                  "reads (%u of %u)",
                  name, b.aheads, b.fenceInside, b.pictures);
        }
        {
            char text[640];
            rd_thread_read_waits_text(&b, text, sizeof(text));
            CHECK(strstr(text, "; the next picture's frame slot waited for at the end of the one "
                               "before") != NULL,
                  "slot ahead, %s: the 10 s line's clause: %s", name, text);
            printf("slot ahead, %s: %s\n", name, text);
        }
        hookStop();
        checkPixels(); /* the last replay's SCENE: as on this thread */
        rd_destroy_texture(u);
        free(pat);
        rd_thread_local_stop();
    }
    setEnv("ICO_RD_SUBMIT_THREAD", NULL);
    setEnv("ICO_RD_SLOT_AHEAD", NULL);
}

/* One picture's reads at most: a call of this thread's that waits for
 * picture 1's reads (held open in its walk; under ICO_RD_DECOUPLE=0, as
 * otherwise no such call waits, rd_beside.h) runs before picture 2's reads
 * begin (the hand-over is this thread's, at its post, after the call), so
 * the wait is that one picture's, counted by what the render thread was
 * doing (the walk); and the split's text names each part */
static void threadFair(void)
{
    if (rhi_backend_is_gl(rhi_backend())) {
        return;
    }
    setEnv("ICO_RD_DECOUPLE", "0");
    const bool started = rd_thread_local_start(RD_THREAD_ON);
    setEnv("ICO_RD_DECOUPLE", NULL);
    if (!started) {
        CHECK(0, "fairness: the renderer's own thread could not start");
        return;
    }
    RdThreadBlock b;
    uint8_t *pat = malloc(64 * 64 * 4);
    RdTex u = rd_create_texture(64, 64, NULL, RD_TEXA_80_80, "fair");
    rd_thread_block_take(&b);
    if (!pat || !hookStart(2)) {
        free(pat);
        rd_thread_local_stop();
        return;
    }
    gif_HostFrameReset();
    dl_Clear();
    recordFrame();
    const RdFrame *f = rd__last_frame();
    const bool p1 = f != NULL && rd__replay_frame_async(f, 0, false);
    unsigned callDone = 0;
    if (p1) {
        hookWait(&s_hk.entered); /* picture 1 in its walk, held */
        for (int i = 0; i < 64 * 64 * 4; i++) {
            pat[i] = (uint8_t)(hash((uint32_t)(i + 991)) & 0xFF);
        }
        rd_update_texture(u, pat); /* waits for picture 1's reads */
        callDone = hookSeq();
    }
    gif_HostFrameReset();
    dl_Clear();
    recordFrame();
    f = rd__last_frame();
    const bool p2 = f != NULL && rd__replay_frame_async(f, 0, false);
    (void)rd_thread_drain();
    rd_thread_block_take(&b);
    CHECK(p1 && p2 && s_hk.nBegun == 2, "fairness: two pictures handed over (%u begun)",
          s_hk.nBegun);
    CHECK(s_hk.nBegun < 2 || (s_hk.begun[0] < callDone && callDone < s_hk.begun[1]),
          "fairness: the waiting call ran (%u) after picture 1 began (%u) and before picture 2's "
          "reads began (%u)",
          callDone, s_hk.begun[0], s_hk.nBegun == 2 ? s_hk.begun[1] : 0u);
    CHECK(b.readWaits <= 1, "fairness: %u read waits, one picture's at most", b.readWaits);
    if (b.readWaits == 1) {
        /* one picture's reads and no more is the order above (the call
           done before picture 2's reads began); how long the wait lasted
           is the machine's (the walk's hold and whatever it added):
           printed, not bound */
        CHECK(b.readWaitBy[RD_READ_WALK] == 1,
              "fairness: the wait began in the walk (%u); it lasted %.1f ms (the walk held "
              "%.0f ms)",
              b.readWaitBy[RD_READ_WALK], b.readWaitMaxMs, s_hk.holdMs);
        char text[640];
        rd_thread_read_waits_text(&b, text, sizeof(text));
        CHECK(strstr(text, "; the render thread as each began: the hand-over (the picture not yet "
                           "begun there) 0 (0.0 ms), the interpolation 0") != NULL &&
                  strstr(text, ", the walk 1 (") != NULL,
              "fairness: the split's text: %s", text);
        printf("fairness: read waits 1 (%.1f ms)%s\n", b.readWaitMs, text);
    } else {
        printf("fairness: the call came after picture 1's reads (no wait): the order still "
               "checked\n");
    }
    hookStop();
    rd_destroy_texture(u);
    free(pat);
    rd_thread_local_stop();
}

/* The display's wait ahead's seam (rd_thread.h rd__thread_room_hook), in
 * place of the backend's rhi_wait_present_room: mode 1 holds the next wait
 * until this thread releases it (a display that keeps the queue full),
 * mode 2 answers false once (no wait made: as a present that queued
 * nothing), else true at once; every call counted */
static int s_roomMode;
static unsigned s_roomCalls;

static bool roomHook(void)
{
    ico_mutex_lock(s_hk.m);
    s_roomCalls++;
    const int mode = s_roomMode;
    s_roomMode = 0;
    ico_mutex_unlock(s_hk.m);
    if (mode == 1) {
        hookSet(&s_hk.entered);
        hookWait(&s_hk.release);
    }
    return mode != 2;
}

static void roomSet(int mode)
{
    ico_mutex_lock(s_hk.m);
    s_roomMode = mode;
    ico_mutex_unlock(s_hk.m);
}

static unsigned roomCalls(void)
{
    ico_mutex_lock(s_hk.m);
    const unsigned n = s_roomCalls;
    ico_mutex_unlock(s_hk.m);
    return n;
}

/* The display's wait ahead (rd_thread.h rd__room_ahead_take): with the
 * render thread submitting (ICO_RD_SUBMIT_THREAD=0, as Direct3D 11 and
 * OpenGL run), a picture handed over that presented ends, after its
 * present, by making the next picture's wait for room in the present
 * queue (the seam above in place of the backend's).  Held there, this
 * thread's calls that change the renderer's state (rd_update_texture,
 * rdtex_find: rd__texlock_wait) return without a read wait; the next
 * picture's acquire takes the wait made ahead (none inside its reads); a
 * picture whose predecessor made none (the seam's false) waits inside its
 * reads and is counted; the 10 s line's clause says so; SCENE after
 * picture 3 byte for byte as after picture 0 (the same frame; the cell
 * runs after replacementPixels, so not checkPixels' references).  With
 * ICO_RD_ACQUIRE_AHEAD=0 the seam is never asked.  The output is given a
 * size so the pictures present (rd_tex_test's settings have none): run
 * after the other device cells */
static void threadRoomAhead(void)
{
    if (rhi_backend_is_gl(rhi_backend())) {
        return;
    }
    rd_resize_output(256, 256);
    for (int run = 0; run < 2; run++) {
        setEnv("ICO_RD_SUBMIT_THREAD", "0");
        setEnv("ICO_RD_ACQUIRE_AHEAD", run == 1 ? "0" : NULL);
        const char *name = run == 0 ? "ICO_RD_SUBMIT_THREAD=0" : "ICO_RD_ACQUIRE_AHEAD=0";
        if (!rd_thread_local_start(RD_THREAD_ON)) {
            CHECK(0, "display's wait ahead, %s: the renderer's own thread could not start", name);
            break;
        }
        RdThreadBlock b, mid;
        uint8_t *pat = malloc(64 * 64 * 4);
        uint8_t *scene0 = malloc(512 * 512 * 4), *scene3 = malloc(512 * 512 * 4);
        uint32_t w0 = 0, h0 = 0, w3 = 0, h3 = 0;
        RdTex u = rd_create_texture(64, 64, NULL, RD_TEXA_80_80, "room ahead");
        memset(&mid, 0, sizeof(mid));
        if (!pat || !scene0 || !scene3 || !hookStart(0)) {
            free(pat);
            free(scene0);
            free(scene3);
            rd_thread_local_stop();
            break;
        }
        s_roomMode = 0;
        s_roomCalls = 0;
        rd__thread_room_hook(roomHook);
        gif_HostFrameReset();
        dl_Clear();
        recordFrame(); /* replayed and presented by rd_end_frame: a call, not handed over */
        const RdFrame *f = rd__last_frame();
        (void)rd_thread_drain();
        rd_thread_block_take(&b); /* the block from here */
        /* picture 0: presents, makes the wait ahead at once */
        const bool p0 = f != NULL && rd__replay_frame_async(f, 0, true);
        (void)rd_thread_drain();
        rd_thread_block_take(&b);
        if (run == 1) {
            CHECK(p0 && b.roomAheads == 0 && b.roomInside == 0 && roomCalls() == 0,
                  "display's wait ahead, %s: never made (%u, the seam asked %u times), none "
                  "counted inside (%u)",
                  name, b.roomAheads, roomCalls(), b.roomInside);
        } else if (!(p0 && b.roomAheads == 1 && b.pictures == 1) ||
                   !rd__read_target(rd_target(RD_TARGET_SCENE), scene0, 512 * 512 * 4, &w0, &h0)) {
            CHECK(0,
                  "display's wait ahead, %s: picture 0 handed over (%d) and presented, its job "
                  "ending with the wait ahead (%u, %u pictures; none: the picture did not "
                  "present, the cell cannot go on)",
                  name, (int)p0, b.roomAheads, b.pictures);
        } else {
            /* picture 1: takes picture 0's wait, then its own held */
            roomSet(1);
            const bool p1 = rd__replay_frame_async(f, 0, true);
            CHECK(p1, "display's wait ahead, %s: picture 1 handed over", name);
            if (p1) {
                hookWait(&s_hk.entered); /* the render thread in the wait ahead, held */
                for (int i = 0; i < 64 * 64 * 4; i++) {
                    pat[i] = (uint8_t)(hash((uint32_t)(i + 313)) & 0xFF);
                }
                const double t0 = ico_thread_now_ms();
                rd_update_texture(u, pat);
                (void)rdtex_find((uint32_t)s_t8.id, 1u, RDTEX_TEXA_REPLAY);
                const double ms = ico_thread_now_ms() - t0;
                rd_thread_block_take(&mid);
                CHECK(mid.readWaits == 0 && !s_hk.release,
                      "display's wait ahead, %s: with the display's wait held, the game side's "
                      "calls waited %u times (%.2f ms)",
                      name, mid.readWaits, ms);
                hookSet(&s_hk.release);
            }
            (void)rd_thread_drain();
            rd_thread_block_take(&b);
            CHECK(mid.roomAheads + b.roomAheads == 1 && mid.roomInside + b.roomInside == 0 &&
                      mid.readWaits + b.readWaits == 0,
                  "display's wait ahead, %s: picture 1 took the wait made ahead (%u inside its "
                  "reads), made the next one (%u), no read wait (%u)",
                  name, mid.roomInside + b.roomInside, mid.roomAheads + b.roomAheads,
                  mid.readWaits + b.readWaits);
            /* picture 2 makes none (the seam's false); picture 3 then
               waits inside its reads, and makes its own */
            roomSet(2);
            const bool p2 = rd__replay_frame_async(f, 0, true);
            const bool p3 = p2 && rd__replay_frame_async(f, 0, true);
            (void)rd_thread_drain();
            rd_thread_block_take(&b);
            CHECK(p2 && p3 && b.pictures == 2 && b.roomAheads == 1 && b.roomInside == 1,
                  "display's wait ahead, %s: after a picture that made none, the next waited "
                  "inside its reads (%u) and made its own (%u; %u pictures)",
                  name, b.roomInside, b.roomAheads, b.pictures);
            CHECK(rd__read_target(rd_target(RD_TARGET_SCENE), scene3, 512 * 512 * 4, &w3, &h3) &&
                      w3 == w0 && h3 == h0 && memcmp(scene0, scene3, (size_t)w0 * h0 * 4) == 0,
                  "display's wait ahead, %s: SCENE after picture 3 as after picture 0 (%ux%u, "
                  "%ux%u)",
                  name, w0, h0, w3, h3);
            char text[1024];
            rd_thread_read_waits_text(&b, text, sizeof(text));
            CHECK(strstr(text, "; the display's wait for room in the present queue made at the "
                               "end of the picture before 1 times (") != NULL &&
                      strstr(text, "1 pictures waited for it inside their reads") != NULL,
                  "display's wait ahead, %s: the 10 s line's clause: %s", name, text);
            printf("display's wait ahead, %s: %s\n", name, text);
        }
        rd__thread_room_hook(NULL);
        hookStop();
        rd_destroy_texture(u);
        free(pat);
        free(scene0);
        free(scene3);
        rd_thread_local_stop();
    }
    setEnv("ICO_RD_SUBMIT_THREAD", NULL);
    setEnv("ICO_RD_ACQUIRE_AHEAD", NULL);
}

/* [dev] render_thread = sync (rd_thread.h RdThreadHost.sync): a picture is
 * posted as one that waits and is not counted as handed over
 * (rd_submit_async false after it, as with the thread off, so the window
 * paces it by the present's own blocked time); with the thread on it is,
 * until the drain */
static void threadSync(void)
{
    if (rhi_backend_is_gl(rhi_backend())) {
        return;
    }
    for (int on = 0; on < 2; on++) {
        if (!rd_thread_local_start(on ? RD_THREAD_ON : RD_THREAD_SYNC)) {
            CHECK(0, "render thread %s: the renderer's own thread could not start",
                  on ? "on" : "sync");
            return;
        }
        gif_HostFrameReset();
        dl_Clear();
        recordFrame();
        const RdFrame *f = rd__last_frame();
        const bool posted = f != NULL && rd__replay_frame_async(f, 0, false);
        const bool handed = rd_submit_async();
        (void)rd_thread_drain();
        CHECK(posted && handed == (on != 0) && !rd_submit_async(),
              "render thread %s: the picture %s handed over (posted %d)", on ? "on" : "sync",
              handed ? "counted as" : "not counted as", posted);
        rd_thread_local_stop();
    }
}

/* ------------------------------------------------- Frame rate Original */

/* The window's gate as the test's (rd.h RdReplayGate): its calls, the ones
 * made off this thread (it runs on the game thread, never on the render
 * thread), the frames it presented while told busy; mode 1 leaves out
 * every second frame (its odd calls) */
static _Thread_local int t_testThread;

static struct {
    unsigned calls, other, busy;
    int mode;
} s_og;

/* The slow-step line's words for a close (rd_frame_post_last_text): the
 * wait for the picture before named only where there was one */
static void postLastTextChecks(void)
{
    char text[160];
    RdFramePostLast p = {7, RD_POST_HANDED, 0.5, 0.0, 12.34};
    rd_frame_post_last_text(&p, text, sizeof(text));
    CHECK(strcmp(text, ", the picture handed over 0.5 ms (0.0 ms waiting for the one before); the "
                       "close waited 12.3 ms for the one before") == 0,
          "slow step: %s", text);
    p = (RdFramePostLast){8, RD_POST_SKIP_BUSY, 0.0, 0.0, 0.0};
    rd_frame_post_last_text(&p, text, sizeof(text));
    CHECK(strcmp(text, ", the picture not presented (the render thread busy)") == 0,
          "slow step: %s", text);
}

static int origGate(int keep, bool busy)
{
    const unsigned n = s_og.calls++;
    /* mode 2: window_orig_gate's busy arm (pace_original_gate): a frame
       that is not a keep frame is left out while told busy */
    const int answer = s_og.mode == 2 && busy && !keep ? RD_GATE_BUSY
                       : s_og.mode == 1 && (n & 1u)    ? RD_GATE_LATE
                                                       : RD_GATE_PRESENT;
    s_og.other += !t_testThread || rd_thread_on_render();
    s_og.busy += busy && answer == RD_GATE_PRESENT ? 1u : 0u;
    return answer;
}

/* The submit thread's hook (rd_submit_thread.h rd__submit_test_hook): the
 * first job held unfinished, as a driver's present call that blocks, until
 * this thread releases it (or PF_HANG_MS pass: a test that would wait for
 * it fails instead of hanging).  PF_HANG_MS is a hang's bound, not a time
 * wanted: what is waited for is a thread reaching its next call
 * (microseconds of work), and two minutes without it is no load's doing */
#define PF_HANG_MS 120000.0
static int s_shEntered, s_shRelease, s_shHeld;

static bool spinUntil(const int *flag, double ms)
{
    const double t0 = ico_thread_now_ms();
    while (!__atomic_load_n(flag, __ATOMIC_ACQUIRE)) {
        if (ico_thread_now_ms() - t0 > ms) {
            return false;
        }
    }
    return true;
}

static void submitHold(void)
{
    if (__atomic_exchange_n(&s_shHeld, 1, __ATOMIC_ACQ_REL)) {
        return;
    }
    __atomic_store_n(&s_shEntered, 1, __ATOMIC_RELEASE);
    (void)spinUntil(&s_shRelease, PF_HANG_MS);
}

/* the presents' records popped since the last call: how many, and how many
 * had their present where `want` says (RdPerfRecord.presentThread; the
 * first RHI_FRAMES_IN_FLIGHT records of a pass are the pass before's last
 * replays, whose GPU times came in this one) */
static void presentWhere(int want, unsigned *n, unsigned *match)
{
    RdPerfRecord r;
    *n = *match = 0;
    while (rd_perf_pop(&r)) {
        if (!r.presented) {
            continue;
        }
        (*n)++;
        *match += r.presentThread == want;
    }
}

/* SCENE into scene, and DISPLAY into display where it reads back (*dw x
 * *dh; 0 x 0 where it does not) */
static bool readScene(uint8_t *scene, uint8_t *display, uint32_t *dw, uint32_t *dh)
{
    uint32_t w = 0, h = 0;
    *dw = *dh = 0;
    if (!rd__read_target(rd_target(RD_TARGET_SCENE), scene, 512 * 512 * 4, &w, &h) || w != 512) {
        return false;
    }
    if (!rd__read_target(rd_target(RD_TARGET_DISPLAY), display, 512 * 512 * 4, dw, dh)) {
        *dw = *dh = 0;
    }
    return true;
}

/* Frame rate Original with the render thread (rd.h RdReplayGate, rd_thread.h
 * rd__replay_frame_post): with the gate set, the frame rd_end_frame closes
 * is handed over (rd_submit_async true right after it; rd_last_present_info
 * names it at once), the gate runs on this thread every time, and after the
 * drain SCENE and DISPLAY are byte for byte the renderer's without the
 * thread (RD_THREAD_OFF, the replay inside the step); the presents ran on
 * the submit thread (inside the step without the thread).  A frame
 * presented while the render thread was busy waited for the picture before
 * (counted, as many as the gate was told busy).  The gate leaving out every
 * second frame: 15 pictures of 30, the same SCENE.  Under
 * ICO_RD_ORIGINAL_ASYNC=0 ([dev] original_async = false) every frame is
 * replayed inside the step (rd_submit_async false), the same SCENE.  Run
 * after threadRoomAhead: the output has a size, so the pictures present. */
static void threadOriginal(void)
{
    if (rhi_backend_is_gl(rhi_backend())) {
        return;
    }
    const int frames = 30;
    uint8_t *refScene = malloc(512 * 512 * 4), *refDisplay = malloc(512 * 512 * 4);
    uint8_t *scene = malloc(512 * 512 * 4), *display = malloc(512 * 512 * 4);
    uint8_t *pat = malloc(64 * 64 * 4);
    uint32_t refW = 0, refH = 0, dw = 0, dh = 0;
    RdFramePost fp;
    RdFramePostLast last;
    RdThreadBlock b;
    unsigned n, match;
    t_testThread = 1;
    if (!refScene || !refDisplay || !scene || !display || !pat) {
        CHECK(0, "Original: memory");
        goto out;
    }
    rd_set_replay_gate(origGate);
    /* pass 0: no render thread, the replay inside the step */
    memset(&s_og, 0, sizeof(s_og));
    rd_frame_post_take(&fp);
    presentWhere(RD_PRESENT_IN_STEP, &n, &match);
    for (int k = 0; k < frames; k++) {
        gif_HostFrameReset();
        dl_Clear();
        recordFrame();
    }
    rd_frame_post_take(&fp);
    CHECK(s_og.calls == (unsigned)frames && s_og.other == 0 && s_og.busy == 0 &&
              fp.inlines == (unsigned)frames && fp.posts == 0,
          "Original, no render thread: the gate %u times (%u off this thread, %u busy), %u "
          "replayed inside the step, %u handed over",
          s_og.calls, s_og.other, s_og.busy, fp.inlines, fp.posts);
    CHECK(rd_frame_post_last_take(&last) && last.how == RD_POST_INLINE &&
              last.frame == rd__last_frame()->number && !rd_frame_post_last_take(&last),
          "Original, no render thread: the last picture's record");
    presentWhere(RD_PRESENT_IN_STEP, &n, &match);
    CHECK(match > 0 && match + RHI_FRAMES_IN_FLIGHT >= n,
          "Original, no render thread: %u of %u presents inside the step", match, n);
    if (!readScene(refScene, refDisplay, &refW, &refH)) {
        CHECK(0, "Original: SCENE readback");
        goto out;
    }
    printf("Original: the reference SCENE%s\n", refW ? " and DISPLAY" : " (no DISPLAY)");
    for (int run = 0; run < 3; run++) {
        /* 1: handed over; 2: every second frame left out; 3: the escape */
        setEnv("ICO_RD_ORIGINAL_ASYNC", run == 2 ? "0" : NULL);
        const char *name = run == 0   ? "handed over"
                           : run == 1 ? "every second frame left out"
                                      : "ICO_RD_ORIGINAL_ASYNC=0";
        if (!rd_thread_local_start(RD_THREAD_ON)) {
            CHECK(0, "Original, %s: the renderer's own thread could not start", name);
            break;
        }
        RdTex u = rd_create_texture(64, 64, NULL, RD_TEXA_80_80, "original");
        memset(&s_og, 0, sizeof(s_og));
        s_og.mode = run == 1 ? 1 : 0;
        rd_thread_block_take(&b);
        rd_frame_post_take(&fp);
        presentWhere(RD_PRESENT_ON_SUBMIT, &n, &match);
        int async = 0, infoOk = 0;
        for (int k = 0; k < frames; k++) {
            gif_HostFrameReset();
            dl_Clear();
            recordFrame();
            RdPresentInfo pi;
            const RdFrame *f = rd__last_frame();
            const bool shown = run != 1 || (k & 1) == 0;
            async += shown && rd_submit_async(); /* true until the next drain */
            infoOk += !shown || (f != NULL && rd_last_present_info(&pi) && pi.frame == f->number);
            /* the game's side goes on while the picture runs */
            for (int i = 0; i < 64 * 64 * 4; i++) {
                pat[i] = (uint8_t)(hash((uint32_t)(k * 64 * 64 * 4 + i + 7)) & 0xFF);
            }
            rd_update_texture(u, pat);
        }
        (void)rd_thread_drain();
        rd_thread_block_take(&b);
        rd_frame_post_take(&fp);
        const unsigned want = run == 1 ? (unsigned)frames / 2u : (unsigned)frames;
        CHECK(s_og.calls == (unsigned)frames && s_og.other == 0,
              "Original, %s: the gate %u times, %u of them off this thread", name, s_og.calls,
              s_og.other);
        CHECK(infoOk == frames, "Original, %s: rd_last_present_info named the frame %d of %d times",
              name, infoOk, frames);
        if (run == 2) {
            CHECK(async == 0 && fp.inlines == want && fp.posts == 0 && s_og.busy == 0,
                  "Original, %s: %d handed over, %u replayed inside the step, %u handed over "
                  "counted, the gate told busy %u times",
                  name, async, fp.inlines, fp.posts, s_og.busy);
        } else {
            CHECK(async == (int)want && fp.posts == want && fp.inlines == 0 && b.pictures == want &&
                      fp.postWaits == s_og.busy && fp.lateSkips == (unsigned)frames - want,
                  "Original, %s: %d handed over (%u counted, %u inside the step, %u pictures on "
                  "the render thread, want %u), %u waited for the picture before (the gate told "
                  "busy %u times), %u left out",
                  name, async, fp.posts, fp.inlines, b.pictures, want, fp.postWaits, s_og.busy,
                  fp.lateSkips);
        }
        {
            char text[384];
            rd_frame_post_text(&fp, text, sizeof(text));
            CHECK(strstr(text, "; its picture handed over in ") != NULL &&
                      strstr(text, "); presents waited inside the step: ") != NULL,
                  "Original, %s: the 10 s clause: %s", name, text);
            printf("Original, %s:%s\n", name, text);
        }
        presentWhere(run == 2                ? RD_PRESENT_IN_STEP
                     : rd_thread_submit_on() ? RD_PRESENT_ON_SUBMIT
                                             : RD_PRESENT_ELSEWHERE,
                     &n, &match);
        CHECK(match > 0 && match + RHI_FRAMES_IN_FLIGHT >= n,
              "Original, %s: %u of %u presents where they ran (%s)", name, match, n,
              run == 2 ? "inside the step" : "the submit thread");
        CHECK(readScene(scene, display, &dw, &dh) &&
                  memcmp(scene, refScene, (size_t)512 * 512 * 4) == 0,
              "Original, %s: SCENE as without the render thread", name);
        CHECK(dw == refW && dh == refH &&
                  (refW == 0 || memcmp(display, refDisplay, (size_t)refW * refH * 4) == 0),
              "Original, %s: DISPLAY as without the render thread (%ux%u, %ux%u)", name, dw, dh,
              refW, refH);
        rd_destroy_texture(u);
        rd_thread_local_stop();
    }
    setEnv("ICO_RD_ORIGINAL_ASYNC", NULL);
    /* the busy skip, made certain through the submit side.  One frame is
       handed over; its submit job is held inside the submit thread's hook
       (rd__submit_test_hook: after the job's submit, before its present and
       before the job marks itself finished, so rd_thread_submit_unfinished
       stays true), as a driver's present that blocks.  The harness's
       output is offscreen with no swapchain, so the job has no present of
       its own: what the busy rule reads is the unfinished job, and that is
       what is held.  With the render thread's part idle, busy is the submit
       thread's part alone.  Then `held` frames go through rd_end_frame
       while it is held, the gate answering as window_orig_gate does: each
       is left out as busy (not replayed).  Released and drained, one more
       frame is handed over.  So: the gate held + 2 times, held busy skips,
       2 handed over, as many pictures on the render thread, SCENE the
       handed-over frames' */
    if (rd_thread_local_start(RD_THREAD_ON)) {
        if (!rd_thread_submit_on()) {
            printf("Original, busy: no submit thread on this device; the held job is not "
                   "driven\n");
        } else {
            const unsigned held = 4, lead = 1;
            memset(&s_og, 0, sizeof(s_og));
            s_og.mode = 2;
            __atomic_store_n(&s_shEntered, 0, __ATOMIC_RELEASE);
            __atomic_store_n(&s_shRelease, 0, __ATOMIC_RELEASE);
            __atomic_store_n(&s_shHeld, 0, __ATOMIC_RELEASE);
            rd__submit_test_hook(submitHold);
            rd_thread_block_take(&b);
            rd_frame_post_take(&fp);
            gif_HostFrameReset();
            dl_Clear();
            recordFrame(); /* both threads idle: handed over */
            const bool entered = spinUntil(&s_shEntered, PF_HANG_MS); /* its job in the hook */
            bool renderIdle = false;
            {
                const double t0 = ico_thread_now_ms();
                while (!(renderIdle = !rd__thread_picture_busy_render()) &&
                       ico_thread_now_ms() - t0 < PF_HANG_MS) {
                    /* the render job's end, after its post to the submit thread */
                }
            }
            const bool busyHeld = rd__thread_picture_busy();
            CHECK(entered && renderIdle && rd_thread_submit_unfinished() && busyHeld,
                  "Original, busy: the submit job held on the submit thread (%d), the render "
                  "thread's part idle (%d): busy %d (the submit thread's part of it)",
                  entered, renderIdle, busyHeld);
            for (unsigned k = 0; k < held; k++) {
                gif_HostFrameReset();
                dl_Clear();
                recordFrame(); /* told busy: left out */
            }
            __atomic_store_n(&s_shRelease, 1, __ATOMIC_RELEASE);
            (void)rd_thread_drain();
            gif_HostFrameReset();
            dl_Clear();
            recordFrame(); /* both idle again: handed over */
            (void)rd_thread_drain();
            rd__submit_test_hook(NULL);
            rd_thread_block_take(&b);
            rd_frame_post_take(&fp);
            CHECK(s_og.calls == lead + held + 1u && fp.busySkips == held && fp.posts == lead + 1u &&
                      fp.posts + fp.busySkips == s_og.calls && fp.lateSkips == 0 &&
                      fp.inlines == 0 && b.pictures == fp.posts,
                  "Original, busy: the gate %u times (want %u), %u left out as busy (want %u), "
                  "%u handed over (want %u), %u inside the step, %u late, %u pictures on the "
                  "render thread",
                  s_og.calls, lead + held + 1u, fp.busySkips, held, fp.posts, lead + 1u, fp.inlines,
                  fp.lateSkips, b.pictures);
            {
                char text[320];
                rd_frame_post_text(&fp, text, sizeof(text));
                CHECK(strstr(text, "skipped: render thread busy") != NULL,
                      "Original, busy: the 10 s clause: %.300s", text);
                printf("Original, busy:%.300s\n", text);
            }
            CHECK(readScene(scene, display, &dw, &dh) &&
                      memcmp(scene, refScene, (size_t)512 * 512 * 4) == 0,
                  "Original, busy: SCENE the handed-over frames', the frames left out not "
                  "replayed");
        }
        rd_thread_local_stop();
    } else {
        CHECK(0, "Original, busy: the renderer's own thread could not start");
    }
out:
    rd_set_replay_gate(NULL);
    (void)rd_frame_post_last_take(&last);
    free(refScene);
    free(refDisplay);
    free(scene);
    free(display);
    free(pat);
}

/* ------------------------------- Frame rate Original: the GPU's end first */

/* The GPU's end first (rd_submit_thread.h; issue 179) at rate, with its
 * verdict from the first presents.  The submit thread's jobs run on a
 * faked GPU and driver (rd__submit_test_gpu): a job's GPU time begins
 * after its submit (a faked submit time first) and after the job before's
 * GPU time (one queue); the driver's present call waits for that end
 * (PF_BLOCK, a present that returns at its own picture's end), returns
 * 0.3 ms before it (PF_NEAR), returns at once (PF_EARLY, the owner's
 * Pixel's: 0.6 ms calls with the work still running), waits on every
 * second job (PF_MIXED), returns at the end of the job before's GPU time
 * (PF_PREV, the Mali-G52's in issue 179's v0.11.12 log, line 562: 140.3
 * ms, back at the picture before's signal, its own 91 ms later) or lasts a
 * fixed 5 ms while the job before still runs (PF_FIXED).  The two times
 * the verdict reads (the present call's length, the wait's after it) are
 * the fake's own (RdSubmitTestGpu.callMs, waitMs): the call from where it
 * began to where its model says it returns, the wait from there to the job
 * before's faked end, both by arithmetic on the fake's stamps, so a pause
 * the machine puts into the test's threads is in neither and a sample's
 * class is the model's (ICO_TEST_SCHED_MS=n puts such pauses in: n ms
 * after every third faked present and sample wait; the checks hold).  The
 * verdict's exact counts are pfScripts' (below), where every time is a
 * script's.  These cases run on a simulated clock (vt, below): the fake's
 * waits, the ticks, the walk and the submit thread's own clock are all
 * its, it moves only when every thread is at rest, and so the pictures a
 * second, the verdicts and the tallies are the same on any machine under
 * any load (two runs print the same lines; the one exception is said at
 * the keep frames' check).  The comments below that speak of a loaded
 * runner's stretch are the history of the bounds, from when the cases ran
 * on the machine's clock.  The verdict's
 * one wait after a long present waits for the job before's faked end
 * (pfSampleWait), except in the case marked real: there it is the real
 * backend's (rhi_last_submitted, rhi_wait_value_ns on lavapipe's
 * timeline: the path a phone takes; v0.11.12's test faked that read and
 * its phone never decided).  The render thread's walk is faked too (rd__thread_test_hook
 * at RD_READ_WALK); the game thread closes a frame every tick with the
 * window's busy rule (origGate mode 2). */
enum { PF_BLOCK, PF_EARLY, PF_MIXED, PF_NEAR, PF_PREV, PF_FIXED, PF_SPORADIC };

static struct {
    double ms;      /* the faked GPU time a picture */
    double submit;  /* the faked submit time */
    double end;     /* the last picture's faked GPU end (ico_thread_now_ms) */
    double prevEnd; /* and the one before's */
    double walk;    /* the faked walk */
    int driver;     /* PF_* */
    unsigned jobs;
    /* the first this many jobs light (1 ms of GPU, the present back at
       once: short calls), the case's driver after them */
    unsigned lightN;
    /* the witness's read fails every time (pfPrevFinished -1) */
    bool readFails;
    /* the bookkeeping the checks read: each job's submit (its lists'
       submits done, as the hook is called) and its faked GPU end, in
       order (the first PF_LOG); the waits inside the GPU's end first
       (their count and time, ms); the jobs whose submits came while the
       backend had not seen the job before's submission finished
       (rhi_gpu_progress, read at the hook) */
    double sub[512], gpuEnd[512];
    unsigned logged;
    unsigned waitN;
    double waitMs;
    uint64_t prevValue;
    unsigned progBad;
    /* each job's faked GPU end and its submission value (the backend's
       rhi_last_submitted after its submits), by job number (PF_RING of
       them); the presents made so far (the present of job `presented`
       next: the presents come in the order submitted, in either order of
       the submit thread); the faked present call's own time (PfCase.callMs)
       and the longest present call since the last clear, timed by the
       fake itself; of those calls, the GPU work the faked driver still
       had to wait for as its wait began (owedMaxMs, by the faked clock: 0
       or less where that work had ended; owedN such calls) and the longest
       time a call took past its own time (restMaxMs: a loaded runner's
       stretch of the call's own time is not in it); the ahead order's
       waiter's waits (pfWaitValue) */
    double endAt[64];
    uint64_t valueAt[64];
    unsigned presented;
    double call, presentMaxMs;
    double owedMaxMs, restMaxMs;
    unsigned owedN;
    bool slow; /* PfCase.slowCalls */
    /* the waiting thread's wake-up after a GPU end it waited for
       (PfCase.wakeMs: the GPU's end first's wait and the ahead order's
       waiter alike) */
    double wake;
    unsigned waitVN;
    double waitVMs;
    /* the verdict's times by the fake's own arithmetic (pfCallMs, pfWaitMs):
       where the last faked present call began and where its model says it
       returns (its own time, then the GPU end it waits for, if later); the
       longest call and sample wait as rd's clock measured them (printed:
       the machine's); the calls and waits asked; ICO_TEST_SCHED_MS's
       pauses made */
    double callAt, returnAt;
    double callWallMax, waitWallMax;
    unsigned callAsks, waitAsks, pauses;
} s_pf;

/* ICO_TEST_SCHED_MS: the pause put after every third faked present and
   sample wait, ms (0: none): a machine that takes the thread away there */
static double s_pfSchedMs;

/* ------------------------------------------- the simulated clock (vt) */

/* The rate cases run on a simulated clock, so "pictures a second" is
 * counted in simulated seconds and is the same on any machine, whatever
 * its load.  Every time the faked GPU, the faked driver, the faked walk and
 * the game's tick read is vt's (pfNow), the submit thread's and the
 * waiter's too (RdSubmitTestGpu.nowMs), and every wait of the fake is a
 * wait for a simulated time (pfWaitUntil).  The clock moves as a
 * discrete-event simulation's does: only when every thread is waiting
 * (none can change anything at the present time), and then to the earliest
 * time a thread waits for, waking that one thread alone; the next step
 * comes when everything is waiting again.  So each event (a tick, a GPU
 * end, a present's return) is worked through to rest, by however many
 * threads and however slowly, before the next one begins, and the work
 * itself (lavapipe's, the lists', the hand-overs) takes no simulated time.
 *
 * "Every thread is waiting" is known from the thread layer's test hooks
 * (ico_thread.h ico_thread_test_hooks, set at main's start): the threads
 * alive (the ones made through the layer, and main), and of them those
 * inside a condition wait that no broadcast has reached since (a waiter a
 * broadcast has reached counts as running from the broadcast on, before it
 * has woken), plus those inside pfWaitUntil.  Two waits for the same time
 * are taken one after the other, the GPU's side first (the waiter, the
 * submit thread, the render thread, then the game's tick), each to rest.
 *
 * The machine's clock is read in one place, the watchdog (vtWatch): 120 s
 * with the simulation on, a thread waiting for a time and nothing moving
 * ends the test as failed with the simulation's state (a hang: the work
 * between two events is milliseconds). */
#define VT_CONDS 64
#define VT_WAITS 8
#define VT_HANG_S 120.0

static struct {
    IcoMutex *m;
    IcoCond *c; /* pfWaitUntil's own (the hooks pass over it) */
    int live;   /* the threads alive: main and the layer's */
    int blocked;

    struct {
        const IcoCond *c;
        int waiting, pending;
    } conds[VT_CONDS];

    int nConds;
    bool on;
    double now;

    struct {
        bool used, woken;
        double at;
        int role;
    } w[VT_WAITS];

    uint64_t events; /* every hook call and wake: the watchdog's "moving" */
    uint64_t steps;  /* waits woken */
    bool lost;       /* more conditions than VT_CONDS, more waits than VT_WAITS */
} s_vt;

/* who waits (ties at one time: the higher first) */
enum { VT_GAME, VT_RENDER, VT_SUBMIT, VT_WAITER };

static _Thread_local int t_vtRole;

static int vtCond(const IcoCond *c, bool add)
{
    for (int i = 0; i < s_vt.nConds; i++) {
        if (s_vt.conds[i].c == c) {
            return i;
        }
    }
    if (!add) {
        return -1;
    }
    if (s_vt.nConds == VT_CONDS) {
        /* one that nobody waits on is given up for it */
        for (int i = 0; i < s_vt.nConds; i++) {
            if (s_vt.conds[i].waiting == 0) {
                s_vt.conds[i].c = c;
                s_vt.conds[i].pending = 0;
                return i;
            }
        }
        s_vt.lost = true;
        return -1;
    }
    s_vt.conds[s_vt.nConds].c = c;
    s_vt.conds[s_vt.nConds].waiting = 0;
    s_vt.conds[s_vt.nConds].pending = 0;
    return s_vt.nConds++;
}

/* under the lock: with every thread waiting, the earliest wait is woken
   and the clock is its time */
static void vtStep(void)
{
    if (!s_vt.on || s_vt.live - s_vt.blocked > 0) {
        return;
    }
    int best = -1;
    for (int i = 0; i < VT_WAITS; i++) {
        if (s_vt.w[i].used && !s_vt.w[i].woken &&
            (best < 0 || s_vt.w[i].at < s_vt.w[best].at ||
             (s_vt.w[i].at == s_vt.w[best].at && s_vt.w[i].role > s_vt.w[best].role))) {
            best = i;
        }
    }
    if (best < 0) {
        return; /* all at rest with no time waited for */
    }
    if (s_vt.w[best].at > s_vt.now) {
        s_vt.now = s_vt.w[best].at;
    }
    s_vt.w[best].woken = true;
    s_vt.blocked--;
    s_vt.steps++;
    s_vt.events++;
    ico_cond_broadcast(s_vt.c);
}

static void vtThread(int begin)
{
    ico_mutex_lock(s_vt.m);
    s_vt.live += begin ? 1 : -1;
    s_vt.events++;
    vtStep();
    ico_mutex_unlock(s_vt.m);
}

static void vtWait(IcoCond *c, int begin)
{
    if (c == s_vt.c) {
        return;
    }
    ico_mutex_lock(s_vt.m);
    const int i = vtCond(c, begin != 0);
    s_vt.events++;
    if (i >= 0 && begin) {
        s_vt.conds[i].waiting++;
        s_vt.blocked++;
        vtStep();
    } else if (i >= 0) {
        s_vt.conds[i].waiting--;
        if (s_vt.conds[i].pending > 0) {
            s_vt.conds[i].pending--; /* counted running since its broadcast */
        } else {
            s_vt.blocked--; /* woken with no broadcast seen */
        }
    }
    ico_mutex_unlock(s_vt.m);
}

static void vtBroadcast(IcoCond *c)
{
    if (c == s_vt.c) {
        return;
    }
    ico_mutex_lock(s_vt.m);
    const int i = vtCond(c, false);
    s_vt.events++;
    if (i >= 0) {
        s_vt.blocked -= s_vt.conds[i].waiting - s_vt.conds[i].pending;
        s_vt.conds[i].pending = s_vt.conds[i].waiting;
    }
    ico_mutex_unlock(s_vt.m);
}

static const IcoThreadTestHooks kVtHooks = {vtThread, vtWait, vtBroadcast};

static void vtDump(const char *why)
{
    printf("FAIL the simulated clock: %s: at %.3f ms, %d threads alive, %d waiting, %llu waits "
           "woken\n",
           why, s_vt.now, s_vt.live, s_vt.blocked, (unsigned long long)s_vt.steps);
    for (int i = 0; i < VT_WAITS; i++) {
        if (s_vt.w[i].used) {
            printf("  a wait for %.3f ms (role %d)%s\n", s_vt.w[i].at, s_vt.w[i].role,
                   s_vt.w[i].woken ? ", woken" : "");
        }
    }
    for (int i = 0; i < s_vt.nConds; i++) {
        if (s_vt.conds[i].waiting > 0) {
            printf("  condition %d: %d waiting, %d of them reached by a broadcast\n", i,
                   s_vt.conds[i].waiting, s_vt.conds[i].pending);
        }
    }
    fflush(stdout);
}

/* the watchdog, the one reader of the machine's clock: not one of the
   simulation's threads (made outside the layer's count) */
static void vtWatch(void *arg)
{
    (void)arg;
    uint64_t last = 0;
    double since = ico_thread_now_ms();
    for (;;) {
#ifdef _WIN32
        _sleep(500); /* the C runtime's (no windows.h beside the game's headers) */
#else
        const struct timespec t = {0, 500000000L};
        nanosleep(&t, NULL);
#endif
        ico_mutex_lock(s_vt.m);
        bool waits = false;
        for (int i = 0; i < VT_WAITS; i++) {
            waits = waits || (s_vt.w[i].used && !s_vt.w[i].woken);
        }
        const double now = ico_thread_now_ms();
        if (!s_vt.on || !waits || s_vt.events != last) {
            last = s_vt.events;
            since = now;
        } else if (now - since > VT_HANG_S * 1000.0) {
            vtDump("nothing moved for 120 s of the machine's clock with a thread waiting for a "
                   "time (a hang)");
            _Exit(1);
        }
        ico_mutex_unlock(s_vt.m);
    }
}

/* at main's start, before any thread: the hooks for the whole run (the
   count of threads and waits is kept from the first one on), the watchdog */
static void vtInstall(void)
{
    s_vt.m = ico_mutex_create();
    s_vt.c = ico_cond_create();
    s_vt.live = 1; /* main */
    if (s_vt.m == NULL || s_vt.c == NULL || ico_thread_create(vtWatch, NULL) == NULL) {
        printf("FAIL the simulated clock: its lock or its watchdog\n");
        exit(1);
    }
    ico_thread_test_hooks(&kVtHooks);
}

static void vtOn(bool on)
{
    ico_mutex_lock(s_vt.m);
    s_vt.on = on;
    if (on) {
        s_vt.now = 1000.0; /* not 0: the fake's "no time" */
    }
    s_vt.events++;
    ico_mutex_unlock(s_vt.m);
}

/* the fake's clock, ms: the simulated one (the machine's while it is off:
   nothing waits then) */
static double pfNow(void)
{
    ico_mutex_lock(s_vt.m);
    const bool on = s_vt.on;
    const double now = s_vt.now;
    ico_mutex_unlock(s_vt.m);
    return on ? now : ico_thread_now_ms();
}

/* Waits for the simulated time `at`; back at once with the simulation off
   (the scripts' ticks).  A time that has come already: the fake's threads
   go on at once (their event's own chain), the game's thread waits for the
   present time, that is until every other thread is at rest: a tick's read
   of "busy" and the warm-up's read of the verdict are made with everything
   before them worked through, also when the tick is late. */
static void pfWaitUntil(double at)
{
    ico_mutex_lock(s_vt.m);
    if (!s_vt.on || (at <= s_vt.now && t_vtRole != VT_GAME)) {
        ico_mutex_unlock(s_vt.m);
        return;
    }
    if (at < s_vt.now) {
        at = s_vt.now;
    }
    int i = 0;
    while (i < VT_WAITS && s_vt.w[i].used) {
        i++;
    }
    if (i == VT_WAITS) {
        s_vt.lost = true;
        ico_mutex_unlock(s_vt.m);
        return;
    }
    s_vt.w[i].used = true;
    s_vt.w[i].woken = false;
    s_vt.w[i].at = at;
    s_vt.w[i].role = t_vtRole;
    s_vt.blocked++;
    s_vt.events++;
    vtStep();
    while (!s_vt.w[i].woken) {
        ico_cond_wait(s_vt.c, s_vt.m);
    }
    s_vt.w[i].used = false;
    ico_mutex_unlock(s_vt.m);
}

/* ICO_TEST_SCHED_MS: a pause of the machine's clock (the thread held, the
   simulated clock standing: its thread counts as running) */
static void pfSchedPause(unsigned n)
{
    if (s_pfSchedMs > 0.0 && n % 3u == 2u) {
        const double until = ico_thread_now_ms() + s_pfSchedMs;
        while (ico_thread_now_ms() < until) {
            /* held */
        }
        s_pf.pauses++;
    }
}

#define PF_LOG 512u
#define PF_RING 64u

/* the pictures submitted while the GPU still held the one before: job k+1's
   submit before job k's GPU end (the times as recorded, from first) */
static unsigned pfOverlaps(const double *sub, const double *end, unsigned first, unsigned n)
{
    unsigned bad = 0;
    for (unsigned k = first + 1u; k < n; k++) {
        bad += sub[k] < end[k - 1u] ? 1u : 0u;
    }
    return bad;
}

static void pfSubmitted(void)
{
    t_vtRole = VT_SUBMIT;
    const double at = pfNow(); /* the job's own submits are done */
    {
        /* the backend's own view: the job before's submission seen finished
           (its wait made) by the time this job submitted */
        RhiGpuProgress gp;
        if (rhi_gpu_progress(&gp)) {
            s_pf.progBad += s_pf.prevValue != 0 && gp.finished < s_pf.prevValue ? 1u : 0u;
            s_pf.prevValue = gp.submitted;
        }
    }
    if (s_pf.submit > 0.0) {
        pfWaitUntil(at + s_pf.submit);
    }
    if (s_pf.driver == PF_SPORADIC) {
        /* this case's premise, by construction: its 1 ms of GPU work has
           ended when the next picture's present begins (two jobs the
           machine ran back to back would else find it running) */
        pfWaitUntil(s_pf.end);
    }
    const double t = pfNow();
    s_pf.prevEnd = s_pf.end;
    s_pf.end = (t > s_pf.end ? t : s_pf.end) + (s_pf.jobs < s_pf.lightN ? 1.0 : s_pf.ms);
    {
        /* for the waiter's thread (pfWaitValue): the job's end and value
           stored before its count */
        const unsigned k = s_pf.jobs % PF_RING;
        const uint64_t v = rhi_last_submitted();
        __atomic_store(&s_pf.endAt[k], &s_pf.end, __ATOMIC_RELAXED);
        __atomic_store_n(&s_pf.valueAt[k], v, __ATOMIC_RELAXED);
    }
    if (s_pf.logged < PF_LOG) {
        s_pf.sub[s_pf.logged] = at;
        s_pf.gpuEnd[s_pf.logged] = s_pf.end;
        s_pf.logged++;
    }
    __atomic_store_n(&s_pf.jobs, s_pf.jobs + 1u, __ATOMIC_RELEASE);
}

static void pfWaitEnd(void)
{
    t_vtRole = VT_SUBMIT;
    const double t = pfNow();
    pfWaitUntil(s_pf.end + s_pf.wake);
    s_pf.waitN++;
    s_pf.waitMs += pfNow() - t;
}

/* the driver's present call of job p (the presents come in submit order):
   PF_BLOCK and PF_NEAR wait for the last submitted job's end (with one job
   at a time its own; with the next submitted ahead the next's too: a
   present that waits for all the work submitted, the guard's case),
   PF_PREV for the end of the submission before the newest (per job: with
   one picture at a time the end of the picture before the one presented,
   with the next submitted ahead the presented one's own, which its waiter
   saw first); the call's own time first (s_pf.call; with s_pf.slow 6 ms
   for 6 calls of every 16, the later picture's work running on), its end
   returned in
   *callEnd; the GPU work still owed as the driver's wait begins noted
   (owedMaxMs) */
static void pfPresentCall(double *callEnd)
{
    t_vtRole = VT_SUBMIT;
    const unsigned p = s_pf.presented++;
    const double call = s_pf.slow && p % 16u < 6u ? 6.0 : s_pf.call;
    /* the model's own times (pfCallMs): begun here, back after its own time */
    s_pf.callAt = pfNow();
    s_pf.returnAt = s_pf.callAt + call;
    if (call > 0.0) {
        pfWaitUntil(s_pf.callAt + call);
    }
    *callEnd = pfNow();
    if (p < s_pf.lightN) {
        return; /* a light job's present: back at once */
    }
    double gpuAt = 0.0;
    bool gpuWait = true;
    if (s_pf.driver == PF_BLOCK || (s_pf.driver == PF_MIXED && (s_pf.jobs & 1u) != 0)) {
        gpuAt = s_pf.end;
    } else if (s_pf.driver == PF_NEAR) {
        gpuAt = s_pf.end - 0.3; /* returns 0.3 ms before the work's end */
    } else if (s_pf.driver == PF_PREV) {
        gpuAt = s_pf.jobs >= 2u ? s_pf.endAt[(s_pf.jobs - 2u) % PF_RING] : 0.0;
    } else {
        gpuWait = false;
        if (s_pf.driver == PF_FIXED || (s_pf.driver == PF_SPORADIC && s_pf.jobs % 8u == 0)) {
            s_pf.returnAt += 5.0;
            pfWaitUntil(s_pf.returnAt); /* 5 ms, whatever the GPU does */
        }
    }
    if (gpuWait) {
        const double owed = gpuAt - pfNow();
        s_pf.owedMaxMs = s_pf.owedN == 0 || owed > s_pf.owedMaxMs ? owed : s_pf.owedMaxMs;
        s_pf.owedN++;
        s_pf.returnAt = gpuAt > s_pf.returnAt ? gpuAt : s_pf.returnAt;
        pfWaitUntil(gpuAt);
    }
}

/* timed by the fake itself: the whole call (presentMaxMs) and its part past
   the call's own time (restMaxMs) */
static void pfPresent(void)
{
    const double t0 = pfNow();
    double callEnd = t0;
    pfPresentCall(&callEnd);
    const double t1 = pfNow();
    s_pf.presentMaxMs = t1 - t0 > s_pf.presentMaxMs ? t1 - t0 : s_pf.presentMaxMs;
    s_pf.restMaxMs = t1 - callEnd > s_pf.restMaxMs ? t1 - callEnd : s_pf.restMaxMs;
    pfSchedPause(s_pf.presented);
}

/* the ahead order's waiter: the faked end of the job whose submission is
   `value` (the newest such job; none found, the last submitted's) */
static void pfWaitValue(uint64_t value)
{
    t_vtRole = VT_WAITER;
    /* on the waiter's thread, beside the submit thread's pfSubmitted: the
       count read first (its stores before it) */
    const double t = pfNow();
    const unsigned jobs = __atomic_load_n(&s_pf.jobs, __ATOMIC_ACQUIRE);
    double at = 0.0;
    __atomic_load(&s_pf.endAt[(jobs + PF_RING - 1u) % PF_RING], &at, __ATOMIC_RELAXED);
    for (unsigned i = 0; i < PF_RING && i < jobs; i++) {
        const unsigned k = (jobs - 1u - i) % PF_RING;
        if (__atomic_load_n(&s_pf.valueAt[k], __ATOMIC_RELAXED) == value) {
            __atomic_load(&s_pf.endAt[k], &at, __ATOMIC_RELAXED);
            break;
        }
    }
    pfWaitUntil(at + s_pf.wake);
    s_pf.waitVN++;
    s_pf.waitVMs += pfNow() - t;
}

/* the present-call guard's read of the later picture's submission `value`
   (the newest job with it; none found, the last submitted's): its faked
   work ended by now (1) or running (0) */
static int pfLaterFinished(uint64_t value)
{
    const unsigned jobs = __atomic_load_n(&s_pf.jobs, __ATOMIC_ACQUIRE);
    double at = 0.0;
    __atomic_load(&s_pf.endAt[(jobs + PF_RING - 1u) % PF_RING], &at, __ATOMIC_RELAXED);
    for (unsigned i = 0; i < PF_RING && i < jobs; i++) {
        const unsigned k = (jobs - 1u - i) % PF_RING;
        if (__atomic_load_n(&s_pf.valueAt[k], __ATOMIC_RELAXED) == value) {
            __atomic_load(&s_pf.endAt[k], &at, __ATOMIC_RELAXED);
            break;
        }
    }
    return pfNow() >= at ? 1 : 0;
}

/* the window's "in effect" mark (rd_thread_submit_ahead_mark_fn,
   port/platform/ahead_mark.h): its calls, on the submit thread */
static unsigned s_pfMarks;

static void pfMark(void)
{
    __atomic_add_fetch(&s_pfMarks, 1u, __ATOMIC_RELEASE);
}

static bool pfSampleWait(void)
{
    t_vtRole = VT_SUBMIT;
    pfWaitUntil(s_pf.prevEnd);
    pfSchedPause(s_pf.waitAsks + 2u); /* from the first wait on */
    return true;
}

/* The verdict's two times by the fake's own arithmetic
   (RdSubmitTestGpu.callMs, waitMs): the call from its begin to the model's
   return (pfPresentCall), the wait from that return to the job before's
   faked end (none left: 0).  What rd's clock measured is kept for the
   case's line; a pause the machine put into either is in it, not in these */
static double pfCallMs(double measured)
{
    s_pf.callWallMax = measured > s_pf.callWallMax ? measured : s_pf.callWallMax;
    s_pf.callAsks++;
    return s_pf.returnAt - s_pf.callAt;
}

static double pfWaitMs(double measured)
{
    s_pf.waitWallMax = measured > s_pf.waitWallMax ? measured : s_pf.waitWallMax;
    s_pf.waitAsks++;
    return s_pf.prevEnd > s_pf.returnAt ? s_pf.prevEnd - s_pf.returnAt : 0.0;
}

/* the witness: the job before's faked work finished by now (1), running
   (0), or the read failing (-1, PfCase.readFails) */
static int pfPrevFinished(void)
{
    if (s_pf.readFails) {
        return -1;
    }
    return pfNow() >= s_pf.prevEnd ? 1 : 0;
}

static const RdSubmitTestGpu kPfGpu = {pfSubmitted,    pfWaitEnd,   pfPresent,       pfSampleWait,
                                       pfPrevFinished, pfWaitValue, pfLaterFinished, pfCallMs,
                                       pfWaitMs,       pfNow};
/* the samples' waits the backend's own (PfCase.real; the witness the
   faked clock's: lavapipe's own work ends at once): the wait is made on
   the backend's counter and must succeed; its length for the verdict is
   the model's (how long lavapipe's wait call took is the machine's) */
static const RdSubmitTestGpu kPfGpuReal = {pfSubmitted,    pfWaitEnd,   pfPresent,       NULL,
                                           pfPrevFinished, pfWaitValue, pfLaterFinished, pfCallMs,
                                           pfWaitMs,       pfNow};

static void pfWalk(int at)
{
    t_vtRole = VT_RENDER;
    if (at == RD_READ_WALK) {
        pfWaitUntil(pfNow() + s_pf.walk);
    }
}

/* expect: the verdict wanted (RD_GPU_FIRST_ON, _OFF, or _UNDECIDED: none,
   the warm-up then 70 ticks, past 64 presents); real: the samples' wait
   the backend's; lightN: with the rule wanted, the first lightN jobs light
   (ticks of 8 ms until they are made), then the warm-up as the case's;
   forceOn: the verdict on from the start (rd__submit_test_gpu_first(2):
   the rule's own behaviour, no samples); warmJobs: an undecided case's
   warm-up until this many jobs (else 70 ticks); readFails: the witness's
   read fails.  The ahead order (rd_submit_thread.h "ahead"): old, held off
   (rd__submit_test_ahead(0): one picture at a time, the order before it);
   callMs, the faked present call's own time; guard, the warm-up until the
   order turns off (the present-call guard); failWait, the same with the
   waiter's wait failing at the warm-up's fourth tick
   (vkr_test_force_wait_result, VK_NOT_READY); lossRow, a start after a
   lost one (ICO_LOSS_ROW=1: the order off from the start); needFps, the
   rate requirement (pictures a second, the case's control below it), and
   busyNeed the faked GPU's busy share wanted (0: none); slowCalls, 6 of
   every 16 faked present calls 6 ms long while the later picture's work
   runs on (a slow call, not one that waits: the guard must not trip);
   wakeMs, the waiting thread's wake-up after the GPU end it waited for
   (the serial chain's cost below); ticks, the measured ticks (0: the
   table's 50); serialTwin, the same case run a third time one picture at a
   time (the ahead order held off by rd__submit_test_ahead(0): v0.11.13's
   order with the verdict on) in the same run, its loss asserted */
typedef struct PfCase {
    const char *name;
    int driver;
    double gpuMs, walkMs, submitMs, tickMs;
    bool keep;
    int expect;
    bool real;
    unsigned lightN;
    bool forceOn;
    unsigned warmJobs;
    bool readFails;
    bool old;
    double callMs;
    bool guard, failWait, lossRow;
    double needFps, busyNeed;
    bool slowCalls;
    double wakeMs;
    unsigned ticks;
    bool serialTwin;
} PfCase;

typedef struct PfRun {
    /* the ahead order in the measured ticks: the waiter's waits, the
       presents made with a later picture submitted, the jobs submitted in
       the order and of them before the picture before's GPU end; its off
       reason at the end (RD_AHEAD_OFF_*); in the guard's or failed wait's
       warm-up: it turned off (warmOff) after so many presents with a
       later picture submitted; the skips by cause (rd.h RD_BUSY_*); the
       faked GPU's busy share over the measured jobs; the longest faked
       present call there, the GPU work its driver still owed as its wait
       began (the most over the owedN calls that wait for GPU work) and the
       longest part of a call past its own time; the fake's waiter waits
       (count, ms) */
    uint64_t aheadWaits, aheadPresents, aheadSubmits, aheadEarly;
    /* the guard's long calls in the measured ticks by class (RD_GD_*) */
    uint64_t guardWaited, guardSlow, guardDone, guardBrief, guardFailed;
    int aheadOff;
    bool warmOff;
    uint64_t tripPresents, tripWaited, tripSlow;
    unsigned busyBy[RD_BUSY_REASONS];
    double gpuBusy, presentMaxMs, owedMaxMs, restMaxMs;
    unsigned owedN;
    unsigned waitVN;
    double waitVMs;
    unsigned posts, busySkips, beside, waits, waited, overlaps, gpuJobs, warm, progBad, waitN;
    /* the "in effect" mark's calls over the whole run (the warm-up's too) */
    unsigned marks;
    /* the verdict's tally (rd__submit_gpu_first_tally) after the warm-up,
       and the samples' waits made in the measured ticks */
    RdGpuFirstTally tally;
    unsigned sampleWaits;
    /* after the light stretch (PfCase.lightN): the tally and the verdict */
    RdGpuFirstTally light;
    int lightVerdict;
    int verdict;
    double fps, waitMs;
    /* the verdict's times asked of the fake over the whole run (pfCallMs,
       pfWaitMs), the longest as rd's clock measured them, the pauses
       ICO_TEST_SCHED_MS put in */
    unsigned callAsks, waitAsks, pauses;
    double callWallMax, waitWallMax;
} PfRun;

/* The warm-up's ticks are counted against a condition (the verdict taken,
   so many jobs made), read with every thread at rest (pfSettle).
   PF_WARM_TICKS bounds the loop: simulated ticks, so the same count on any
   machine; a case that needed more would fail the same way everywhere */
#define PF_WARM_TICKS 4000u

/* the game's thread: every other thread at rest at the present time */
static void pfSettle(void)
{
    t_vtRole = VT_GAME;
    pfWaitUntil(0.0);
}

static void pfTick(double at)
{
    t_vtRole = VT_GAME;
    pfWaitUntil(at); /* the game step's tick */
    gif_HostFrameReset();
    dl_Clear();
    recordFrame();
}

/* one case with the rule wanted or not (forced at the start): wanted, the
 * ticks first until the verdict is taken (at most 200, counted in warm),
 * drained; then `ticks` measured ticks; SCENE (and DISPLAY) read back
 * after the drain */
static bool pfRun(const PfCase *c, bool wanted, unsigned ticks, PfRun *out, uint8_t *scene,
                  uint8_t *display, uint32_t *dw, uint32_t *dh)
{
    RdFramePost fp;
    memset(out, 0, sizeof(*out));
    vtOn(true); /* the whole run on the simulated clock */
    rd__submit_test_gpu_first(!wanted ? 0 : c->forceOn ? 2 : 1);
    rd__submit_test_ahead(c->old ? 0 : -1);
    rd__submit_test_ahead_fresh(); /* each run as a new process's */
    const unsigned marks0 = __atomic_load_n(&s_pfMarks, __ATOMIC_ACQUIRE);
    setEnv("ICO_LOSS_ROW", c->lossRow ? "1" : NULL); /* read as the submit thread starts */
    const bool started = rd_thread_local_start(RD_THREAD_ON);
    setEnv("ICO_LOSS_ROW", NULL);
    if (!started) {
        vtOn(false);
        rd__submit_test_gpu_first(-1);
        rd__submit_test_ahead(-1);
        return false;
    }
    const bool wantedNow = rd_thread_submit_gpu_first();
    memset(&s_og, 0, sizeof(s_og));
    s_og.mode = 2; /* window_orig_gate's busy arm */
    memset(&s_pf, 0, sizeof(s_pf));
    s_pf.ms = c->gpuMs;
    s_pf.walk = c->walkMs;
    s_pf.submit = c->submitMs;
    s_pf.driver = c->driver;
    s_pf.readFails = c->readFails;
    s_pf.call = c->callMs;
    s_pf.slow = c->slowCalls;
    s_pf.wake = c->wakeMs;
    rd__submit_test_gpu(c->real ? &kPfGpuReal : &kPfGpu);
    rd__thread_test_hook(pfWalk);
    fbKeep = c->keep ? 1 : 0;
    double t0 = pfNow() + 5.0;
    if (wantedNow && c->lightN > 0) {
        /* the light stretch first (the reporter's run: ten light seconds
           before the scenes that need the rule) */
        s_pf.lightN = c->lightN;
        for (unsigned k = 0; (pfSettle(), s_pf.jobs < c->lightN) && k < PF_WARM_TICKS; k++) {
            pfTick(t0 + 8.0 * k);
        }
        (void)rd_thread_drain();
        rd__submit_gpu_first_tally(&out->light);
        out->lightVerdict = rd_thread_submit_gpu_first_verdict();
        t0 = pfNow() + 5.0;
    }
    /* until the verdict is taken; a case that takes none, until its jobs
       are made (warmJobs, else 70: past the 16 a verdict needs) */
    const unsigned warmJobs = c->warmJobs > 0                       ? c->warmJobs
                              : c->expect == RD_GPU_FIRST_UNDECIDED ? 70u
                                                                    : 0u;
    while (wantedNow &&
           (pfSettle(), rd_thread_submit_gpu_first_verdict()) == RD_GPU_FIRST_UNDECIDED &&
           out->warm < PF_WARM_TICKS && (warmJobs == 0 || s_pf.jobs < warmJobs)) {
        pfTick(t0 + c->tickMs * out->warm++);
    }
    if (wantedNow && (c->guard || c->failWait)) {
        /* the ahead order until it turns off (at most 80 ticks): the
           guard's present calls, or the waiter's wait failing at the fourth */
        RdAheadTally a0, a;
        rd__submit_ahead_tally(&a0);
        const double w0 = pfNow() + 5.0;
        for (unsigned k = 0; k < 80u; k++) {
            if (c->failWait && k == 3u) {
                vkr_test_force_wait_result(RHI_VK_TEST_NOT_READY);
            }
            pfTick(w0 + c->tickMs * k);
            out->warm++;
            pfSettle();
            rd__submit_ahead_tally(&a);
            if (a.off != RD_AHEAD_OFF_NONE) {
                out->warmOff = true;
                out->tripPresents = a.presents - a0.presents;
                out->tripWaited = a.guardWaited - a0.guardWaited;
                out->tripSlow = a.guardSlow - a0.guardSlow;
                break;
            }
        }
        if (c->failWait) {
            vkr_test_force_wait_result(0); /* none left for a later wait */
        }
    }
    (void)rd_thread_drain();
    out->verdict = rd_thread_submit_gpu_first_verdict();
    rd__submit_gpu_first_tally(&out->tally);
    rd_frame_post_take(&fp);
    (void)rd_thread_gpu_wait_posts_take();
    const uint64_t waits0 = rd__submit_gpu_first_waits(), waited0 = rd__submit_gpu_first_waited();
    const unsigned jobs0 = s_pf.jobs, logged0 = s_pf.logged, progBad0 = s_pf.progBad;
    const unsigned waitN0 = s_pf.waitN, waitVN0 = s_pf.waitVN;
    s_pf.prevValue = 0; /* the measured jobs only (the warm-up's last made no wait) */
    const double waitMs0 = s_pf.waitMs, waitVMs0 = s_pf.waitVMs;
    RdAheadTally ahead0;
    rd__submit_ahead_tally(&ahead0);
    s_pf.presentMaxMs = 0.0;
    s_pf.owedMaxMs = 0.0;
    s_pf.restMaxMs = 0.0;
    s_pf.owedN = 0;
    t0 = pfNow() + 5.0;
    for (unsigned k = 0; k < ticks; k++) {
        pfTick(t0 + c->tickMs * k);
    }
    (void)rd_thread_drain();
    {
        RdGpuFirstTally after;
        rd__submit_gpu_first_tally(&after);
        out->sampleWaits = after.waits - out->tally.waits;
    }
    fbKeep = 0;
    rd__thread_test_hook(NULL);
    rd__submit_test_gpu(NULL);
    rd_frame_post_take(&fp);
    out->posts = fp.posts;
    out->busySkips = fp.busySkips;
    out->beside = rd_thread_gpu_wait_posts_take();
    out->waits = (unsigned)(rd__submit_gpu_first_waits() - waits0);
    out->waited = (unsigned)(rd__submit_gpu_first_waited() - waited0);
    out->overlaps = pfOverlaps(s_pf.sub, s_pf.gpuEnd, logged0, s_pf.logged);
    out->progBad = s_pf.progBad - progBad0;
    out->waitN = s_pf.waitN - waitN0;
    out->waitMs = s_pf.waitMs - waitMs0;
    out->waitVN = s_pf.waitVN - waitVN0;
    out->waitVMs = s_pf.waitVMs - waitVMs0;
    out->gpuJobs = s_pf.jobs - jobs0;
    out->fps = (double)fp.posts * 1000.0 / (c->tickMs * ticks);
    out->presentMaxMs = s_pf.presentMaxMs;
    out->owedMaxMs = s_pf.owedMaxMs;
    out->restMaxMs = s_pf.restMaxMs;
    out->owedN = s_pf.owedN;
    out->callAsks = s_pf.callAsks;
    out->waitAsks = s_pf.waitAsks;
    out->pauses = s_pf.pauses;
    out->callWallMax = s_pf.callWallMax;
    out->waitWallMax = s_pf.waitWallMax;
    memcpy(out->busyBy, fp.busyBy, sizeof(out->busyBy));
    {
        RdAheadTally a;
        rd__submit_ahead_tally(&a);
        out->aheadWaits = a.waits - ahead0.waits;
        out->aheadPresents = a.presents - ahead0.presents;
        out->aheadSubmits = a.submits - ahead0.submits;
        out->aheadEarly = a.early - ahead0.early;
        out->guardWaited = a.guardWaited - ahead0.guardWaited;
        out->guardSlow = a.guardSlow - ahead0.guardSlow;
        out->guardDone = a.guardDone - ahead0.guardDone;
        out->guardBrief = a.guardBrief - ahead0.guardBrief;
        out->guardFailed = a.guardFailed - ahead0.guardFailed;
        out->aheadOff = a.off;
    }
    {
        /* the faked GPU's busy share over the measured jobs: their work
           against the span from the first one's start to the last one's end */
        const unsigned n = s_pf.logged - logged0;
        if (n >= 2u && s_pf.ms > 0.0) {
            const double first = s_pf.gpuEnd[logged0] - s_pf.ms;
            const double span = s_pf.gpuEnd[s_pf.logged - 1u] - first;
            out->gpuBusy = span > 0.0 ? (double)n * s_pf.ms / span : 0.0;
        }
    }
    const bool read = readScene(scene, display, dw, dh);
    rd_thread_local_stop();
    vtOn(false);
    out->marks = __atomic_load_n(&s_pfMarks, __ATOMIC_ACQUIRE) - marks0;
    rd__submit_test_gpu_first(-1);
    rd__submit_test_ahead(-1);
    return read && wantedNow == wanted;
}

/* ------------------------- the verdict from scripted times (no clock) */

/* The GPU's end first's verdict through the real render and submit
 * threads with every time it reads given by a script: present k's call
 * length, what the read of the picture before answers just before it,
 * whether the wait after it succeeds and how long it took
 * (RdSubmitTestGpu.prevFinished, callMs, sampleWait, waitMs).  No faked
 * GPU time and no wait anywhere: each tick's picture is drained before the
 * next, so every tick presents one picture, the presents come in the
 * script's order, and the rule's tally is the script's arithmetic, the
 * same on any machine.  The counts asserted are exact, and the thresholds
 * are the rule's own names (rd_submit_thread.h RD_GPU_FIRST_SAMPLES, _NEED,
 * _LATE; rd_submit_queue.h RD_GPU_FIRST_CALL_MS, _NEAR_MS).  A run: n
 * presents alike. */
typedef struct PsRun {
    unsigned n;
    double callMs;
    int prevRead; /* 1 finished, 0 running, -1 the read failed */
    bool waitFails;
    double waitMs;
} PsRun;

static struct {
    const PsRun *runs;
    unsigned nRuns;
    unsigned presents; /* made so far: the next one's index (atomic) */
    unsigned prevAsks, callAsks, waitCalls, waitAsks;
} s_ps;

/* present k's run (past the script's end: its last) */
static const PsRun *psAt(unsigned k)
{
    unsigned i = 0;
    while (i + 1u < s_ps.nRuns && k >= s_ps.runs[i].n) {
        k -= s_ps.runs[i].n;
        i++;
    }
    return &s_ps.runs[i];
}

static unsigned psNow(void)
{
    return __atomic_load_n(&s_ps.presents, __ATOMIC_ACQUIRE);
}

static void psPresent(void)
{
    __atomic_add_fetch(&s_ps.presents, 1u, __ATOMIC_RELEASE);
}

/* asked just before the present: the next present's answer */
static int psPrevFinished(void)
{
    __atomic_add_fetch(&s_ps.prevAsks, 1u, __ATOMIC_RELEASE);
    return psAt(psNow())->prevRead;
}

static double psCallMs(double measured)
{
    (void)measured;
    __atomic_add_fetch(&s_ps.callAsks, 1u, __ATOMIC_RELEASE);
    return psAt(psNow() - 1u)->callMs;
}

static bool psSampleWait(void)
{
    __atomic_add_fetch(&s_ps.waitCalls, 1u, __ATOMIC_RELEASE);
    return !psAt(psNow() - 1u)->waitFails;
}

static double psWaitMs(double measured)
{
    (void)measured;
    __atomic_add_fetch(&s_ps.waitAsks, 1u, __ATOMIC_RELEASE);
    return psAt(psNow() - 1u)->waitMs;
}

static const RdSubmitTestGpu kPsGpu = {NULL, NULL, psPresent, psSampleWait, psPrevFinished,
                                       NULL, NULL, psCallMs,  psWaitMs,     NULL};
/* the wait after a long call the backend's own, on lavapipe's counter (the
   path a phone takes): it must succeed; its length is still the script's */
static const RdSubmitTestGpu kPsGpuReal = {NULL, NULL, psPresent, NULL,     psPrevFinished,
                                           NULL, NULL, psCallMs,  psWaitMs, NULL};

/* what a script must leave: the verdict, the present it came at (1-based;
   0: never), and the tally at the end (the last window's: a window that
   ends undecided clears all but the sample waits, which count the run's) */
typedef struct PsWant {
    int verdict;
    unsigned at;
    unsigned timed, shortCalls, counted, waited, unknown, waits, prevDone, readFailed;
} PsWant;

static void psScript(const char *name, const PsRun *runs, unsigned nRuns, bool real,
                     const PsWant *w)
{
    unsigned ticks = 0;
    for (unsigned i = 0; i < nRuns; i++) {
        ticks += runs[i].n;
    }
    memset(&s_ps, 0, sizeof(s_ps));
    s_ps.runs = runs;
    s_ps.nRuns = nRuns;
    rd__submit_test_gpu_first(1);
    rd__submit_test_ahead(0); /* one picture at a time after a verdict: no waiter thread */
    rd__submit_test_ahead_fresh();
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "the verdict by script, %s: the renderer's own thread could not start", name);
        rd__submit_test_gpu_first(-1);
        rd__submit_test_ahead(-1);
        return;
    }
    memset(&s_og, 0, sizeof(s_og));
    s_og.mode = 2;
    rd__submit_test_gpu(real ? &kPsGpuReal : &kPsGpu);
    unsigned at = 0, undecidedBefore = 0;
    bool oneEach = true;
    for (unsigned k = 0; k < ticks; k++) {
        const int before = rd_thread_submit_gpu_first_verdict();
        pfTick(0.0); /* no wait: the tick's picture at once */
        (void)rd_thread_drain();
        oneEach = oneEach && psNow() == k + 1u;
        if (at == 0 && rd_thread_submit_gpu_first_verdict() != RD_GPU_FIRST_UNDECIDED) {
            at = k + 1u;
            undecidedBefore = before == RD_GPU_FIRST_UNDECIDED ? 1u : 0u;
        }
    }
    RdGpuFirstTally t;
    rd__submit_gpu_first_tally(&t);
    const int verdict = rd_thread_submit_gpu_first_verdict();
    rd__submit_test_gpu(NULL);
    {
        RdFramePost fp;
        rd_frame_post_take(&fp);
        (void)rd_thread_gpu_wait_posts_take();
    }
    rd_thread_local_stop();
    rd__submit_test_gpu_first(-1);
    rd__submit_test_ahead(-1);
    rd__submit_test_ahead_fresh();
    printf("the verdict by script, %s: %u presents, the verdict %s at present %u; %u timed, %u "
           "short, %u counted, %u at the end of GPU work, %u unknown, %u sample waits, %u long "
           "with the picture before finished, %u reads failed\n",
           name, psNow(),
           verdict == RD_GPU_FIRST_ON    ? "on"
           : verdict == RD_GPU_FIRST_OFF ? "off"
                                         : "not taken",
           at, t.timed, t.shortCalls, t.counted, t.waited, t.unknown, t.waits, t.prevDone,
           t.readFailed);
    fflush(stdout);
    /* the script ran as written: one present a tick (nothing is busy after
       a drain), every timed present's call time asked of it, every sample
       wait's time too, the faked wait called for each (or none: the
       backend's own) */
    CHECK(oneEach && psNow() == ticks,
          "the verdict by script, %s: %u presents of %u ticks (one each wanted)", name, psNow(),
          ticks);
    CHECK(s_ps.waitAsks == t.waits && s_ps.waitCalls == (real ? 0u : t.waits) &&
              s_ps.callAsks >= t.timed,
          "the verdict by script, %s: %u wait times and %u faked waits asked for %u sample "
          "waits, %u call times for %u timed presents",
          name, s_ps.waitAsks, s_ps.waitCalls, t.waits, s_ps.callAsks, t.timed);
    CHECK(verdict == w->verdict && at == w->at && (at == 0 || undecidedBefore == 1u),
          "the verdict by script, %s: verdict %d at present %u (%d at %u wanted)", name, verdict,
          at, w->verdict, w->at);
    CHECK(t.timed == w->timed && t.shortCalls == w->shortCalls && t.counted == w->counted &&
              t.waited == w->waited && t.unknown == w->unknown && t.waits == w->waits &&
              t.prevDone == w->prevDone && t.readFailed == w->readFailed,
          "the verdict by script, %s: %u timed, %u short, %u counted, %u at the end of GPU "
          "work, %u unknown, %u sample waits, %u with the picture before finished, %u reads "
          "failed (wanted %u, %u, %u, %u, %u, %u, %u, %u)",
          name, t.timed, t.shortCalls, t.counted, t.waited, t.unknown, t.waits, t.prevDone,
          t.readFailed, w->timed, w->shortCalls, w->counted, w->waited, w->unknown, w->waits,
          w->prevDone, w->readFailed);
}

/* The scripts.  N samples decide (RD_GPU_FIRST_SAMPLES), NEED of them at
 * the end of GPU work turn the rule on (RD_GPU_FIRST_NEED), a window is
 * LATE timed presents (RD_GPU_FIRST_LATE); a call of CALL ms or more is
 * long (RD_GPU_FIRST_CALL_MS), a wait under NEAR ms after it says the call
 * lasted to the picture before's end (RD_GPU_FIRST_NEAR_MS).  Each script
 * ends 4 presents after its verdict (or its last sample): nothing more is
 * timed and no wait is made after a verdict.  Each starts with one short
 * call: the run's first present has no picture before it. */
static void pfScripts(void)
{
    enum {
        N = RD_GPU_FIRST_SAMPLES,
        NEED = RD_GPU_FIRST_NEED,
        LATE = RD_GPU_FIRST_LATE,
        ON = RD_GPU_FIRST_ON,
        OFF = RD_GPU_FIRST_OFF,
        NONE = RD_GPU_FIRST_UNDECIDED
    };

    const double CALL = RD_GPU_FIRST_CALL_MS, NEAR = RD_GPU_FIRST_NEAR_MS;
    const double shortMs = 0.6;                   /* the owner's Pixel's call */
    const PsRun after = {4, 45.0, 0, false, 0.0}; /* after a verdict: nothing read */
    {
        /* the Mali-G52's (issue 179): the first present long with no
           picture before it (timed, not counted), two short ones, then
           every call back at the picture before's end: on at the Nth */
        const PsRun r[] = {{1, 45.0, 0, false, 0.05},
                           {2, shortMs, 0, false, 0.0},
                           {N, 140.3, 0, false, 0.05},
                           after};
        const PsWant w = {ON, 3 + N, 3 + N, 2, N, N, 0, N, 0, 0};
        psScript("a present back at the picture before's end", r, 4, false, &w);
        /* the same with the wait the backend's own on lavapipe's counter:
           every wait returns its end (none unknown) */
        psScript("a present back at the picture before's end, the backend's own wait", r, 4, true,
                 &w);
    }
    {
        /* the rule's threshold from both sides, at its own boundaries: a
           call of exactly CALL is long, one just under it short; a wait
           just under NEAR is at the end of GPU work, one of exactly NEAR
           early.  NEED of N at the end: on.  One fewer: off */
        const PsRun on[] = {{1, shortMs, 0, false, 0.0},
                            {3, CALL - 0.01, 0, false, 0.0},
                            {NEED, CALL, 0, false, NEAR - 0.01},
                            {N - NEED, CALL, 0, false, NEAR},
                            after};
        const PsWant wOn = {ON, 4 + N, 4 + N, 4, N, NEED, 0, N, 0, 0};
        psScript("the rule's own number at the end of GPU work", on, 5, false, &wOn);
        const PsRun off[] = {{1, shortMs, 0, false, 0.0},
                             {NEED - 1, CALL, 0, false, NEAR - 0.01},
                             {N - NEED + 1, CALL, 0, false, NEAR},
                             after};
        const PsWant wOff = {OFF, 1 + N, 1 + N, 1, N, NEED - 1, 0, N, 0, 0};
        psScript("one fewer than the rule's number", off, 4, false, &wOff);
    }
    {
        /* one sample of the N displaced past NEAR (a loaded runner's wait
           read from the wall clock, CI's 15 of 16): still on, the rule's
           margin */
        const PsRun r[] = {{1, shortMs, 0, false, 0.0},
                           {7, 45.0, 0, false, 0.0},
                           {1, 45.0, 0, false, 1.6},
                           {N - 8, 45.0, 0, false, 0.0},
                           after};
        const PsWant w = {ON, 1 + N, 1 + N, 1, N, N - 1, 0, N, 0, 0};
        psScript("one sample displaced past the rule's 1 ms", r, 5, false, &w);
    }
    {
        /* a 5 ms call while the picture before runs on 20 ms more: all
           early, off */
        const PsRun r[] = {{1, shortMs, 0, false, 0.0}, {N, 5.0, 0, false, 20.0}, after};
        const PsWant w = {OFF, 1 + N, 1 + N, 1, N, 0, 0, N, 0, 0};
        psScript("a 5 ms present while the picture before runs", r, 3, false, &w);
    }
    {
        /* long calls that begin with the picture before finished (a
           present that waits for its own end; the display's wait): never
           counted, no wait made, no verdict */
        const PsRun r[] = {{1, shortMs, 0, false, 0.0}, {3 * N, 45.0, 1, false, 0.0}};
        const PsWant w = {NONE, 0, 1 + 3 * N, 1, 0, 0, 0, 0, 3 * N, 0};
        psScript("long calls with the picture before finished", r, 2, false, &w);
    }
    {
        /* a window that ends undecided starts again from zero: N - 1
           samples, then short calls to the window's end (LATE timed: the
           counts cleared, the verdict not taken), 24 more short ones, then
           N samples: on at the Nth of the new window, the old N - 1 not
           among them (the tally the new window's; the sample waits count
           the run's) */
        const PsRun r[] = {{1, shortMs, 0, false, 0.0},        {N - 1, 45.0, 0, false, 0.0},
                           {LATE - N, shortMs, 0, false, 0.0}, {24, shortMs, 0, false, 0.0},
                           {N, 45.0, 0, false, 0.0},           after};
        const PsWant w = {ON, LATE + 24 + N, 24 + N, 24, N, N, 0, (N - 1) + N, 0, 0};
        psScript("a window ended undecided, then the samples", r, 6, false, &w);
    }
    {
        /* three waits that fail (unknown, not counted) among the samples:
           the verdict from the N that succeed */
        const PsRun r[] = {
            {1, shortMs, 0, false, 0.0}, {3, 45.0, 0, true, 0.0}, {N, 45.0, 0, false, 0.0}, after};
        const PsWant w = {ON, 4 + N, 4 + N, 1, N, N, 3, 3 + N, 0, 0};
        psScript("three waits failing", r, 4, false, &w);
    }
    {
        /* the read of the picture before failing every time: the call
           stays eligible, the verdict comes */
        const PsRun r[] = {{1, shortMs, 0, false, 0.0}, {N, 140.3, -1, false, 0.05}, after};
        const PsWant w = {ON, 1 + N, 1 + N, 1, N, N, 0, N, 0, N};
        psScript("the read of the picture before failing", r, 3, false, &w);
    }
}

/* The rate requirements (pictures a second at the tick, 50 measured
 * ticks), each case run with the rule not wanted (the reference: the
 * presents as before) and wanted.  The rule's own behaviour, its verdict
 * forced on at the start (rd__submit_test_gpu_first(2)):
 *   PF_BLOCK, 45 ms pictures at 40 ms: at least three quarters of 1000/45
 *     a second and 1.3 times the rule-off rate (every second frame skipped
 *     as busy), frames handed over beside the wait, every job's wait made,
 *     the GPU holding one picture at a time; 20 ms pictures every tick
 *     less a fifth; 45 ms keep frames every one; PF_MIXED and PF_NEAR, 20
 *     ms, every tick less a fifth.
 * The verdict from the first presents (the witness: the picture before's
 * read just before each call, by the faked clock):
 *   PF_BLOCK sampled: its present returns at its own end, so the picture
 *     before has always finished as the next call begins: never counted,
 *     no verdict, no sample wait (the witness's price: a driver of that
 *     shape is not detected);
 *   PF_EARLY (the owner's Pixel at 30 a second): every call short, no
 *     verdict, no rule wait, no sample wait, none counted;
 *   PF_SPORADIC, 1 ms pictures at 10 ms, a 5 ms call one in eight: after
 *     300 presents no verdict, no sample wait, its long calls counted as
 *     the picture before already finished (review M1);
 *   PF_PREV, 45 ms at 40 ms, the present back at the job before's end (on
 *     lavapipe's counter, on the faked GPU, with the witness's read
 *     failing every time, and after 280 light jobs whose first window of
 *     256 ends undecided and starts again): on, every counted sample at
 *     the end of GPU work, none unknown; at least three quarters of
 *     1000/45 a second and the rule-off posts less a fifth (without the
 *     rule this driver's GPU already runs back to back);
 *   PF_FIXED, 60 ms GPU at 40 ms, 5 ms calls while the job before runs:
 *     16 counted, fewer than the rule needs at the end of GPU work, off.
 * Every case whose verdict is wanted reaches it inside one window of the
 * rule (RD_GPU_FIRST_LATE timed presents) with RD_GPU_FIRST_SAMPLES
 * counted and none unknown, and after it no sample wait is made.  How many
 * presents come before a verdict (the short ones at the start, while the
 * faked GPU is not yet a picture behind) is the machine's: printed, not
 * asserted here; the exact counts are pfScripts'.  SCENE and DISPLAY are
 * byte for byte the reference's. */
static void threadPresentFree(void)
{
    if (rhi_backend_is_gl(rhi_backend())) {
        return;
    }
    const unsigned ticksAll = 50;
    {
        /* the overlap check's own check: a next picture submitted 10 ms
           into the one before's 45 ms of GPU time is found, the same jobs
           in series are not */
        static const double subBad[3] = {0.0, 10.0, 60.0}, endBad[3] = {45.0, 55.0, 105.0};
        static const double subOk[3] = {0.0, 45.0, 90.0}, endOk[3] = {45.0, 90.0, 135.0};
        CHECK(pfOverlaps(subBad, endBad, 0, 3) == 1 && pfOverlaps(subOk, endOk, 0, 3) == 0,
              "GPU's end first: the overlap check found %u in a broken order (1 wanted), %u in "
              "series (0 wanted)",
              pfOverlaps(subBad, endBad, 0, 3), pfOverlaps(subOk, endOk, 0, 3));
    }
    uint8_t *offScene = malloc(512 * 512 * 4), *offDisplay = malloc(512 * 512 * 4);
    uint8_t *scene = malloc(512 * 512 * 4), *display = malloc(512 * 512 * 4);
    uint32_t offW = 0, offH = 0, dw = 0, dh = 0;
    t_testThread = 1;
    if (!offScene || !offDisplay || !scene || !display) {
        CHECK(0, "GPU's end first: memory");
        goto out;
    }
    rd_set_replay_gate(origGate);
    rd_thread_submit_ahead_mark_fn(pfMark);
    if (!rd_thread_local_start(RD_THREAD_ON)) {
        CHECK(0, "GPU's end first: the renderer's own thread could not start");
        goto out;
    }
    const bool apart = rd_thread_submit_slots_apart();
    rd_thread_local_stop();
    if (!apart) {
        printf("GPU's end first: the frame slots are not apart on this device (no submit thread "
               "or no timeline sync): the rule stays off, not driven\n");
        goto out;
    }
    pfScripts(); /* the verdict's exact counts, every time a script's */
    {
        const char *e = getenv("ICO_TEST_SCHED_MS");
        s_pfSchedMs = e != NULL ? atof(e) : 0.0;
        if (s_pfSchedMs > 0.0) {
            printf("GPU's end first: ICO_TEST_SCHED_MS: a pause of %.1f ms after every third "
                   "faked present and sample wait (a machine that takes the thread away there): "
                   "the same checks\n",
                   s_pfSchedMs);
        }
    }

    enum { ON = RD_GPU_FIRST_ON, OFF = RD_GPU_FIRST_OFF, NONE = RD_GPU_FIRST_UNDECIDED };

    /* PfCase's fields by name (the others 0 or false) */
    static const PfCase cases[] = {
        /* one picture at a time (the ahead order held off: the order these
           cases were written for, and the one the ways back return to) */
        {.name = "45 ms pictures, a present that waits for its own GPU end (the rule on)",
         .driver = PF_BLOCK,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .old = true},
        {.name = "20 ms pictures, a present that waits for its own GPU end (the rule on)",
         .driver = PF_BLOCK,
         .gpuMs = 20.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .old = true},
        {.name = "45 ms keep frames, a present that waits for its own GPU end (the rule on)",
         .driver = PF_BLOCK,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .keep = true,
         .expect = ON,
         .forceOn = true,
         .old = true},
        {.name = "20 ms pictures, a present that waits every second time (the rule on)",
         .driver = PF_MIXED,
         .gpuMs = 20.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .old = true},
        {.name = "20 ms pictures, a present back 0.3 ms before the work's end (the rule on)",
         .driver = PF_NEAR,
         .gpuMs = 20.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .old = true},
        {.name = "45 ms pictures, a present that waits for its own GPU end (sampled)",
         .driver = PF_BLOCK,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = NONE},
        {.name = "17 ms pictures, a present that returns at once",
         .driver = PF_EARLY,
         .gpuMs = 17.0,
         .walkMs = 10.0,
         .submitMs = 8.0,
         .tickMs = 1000.0 / 30.0,
         .expect = NONE},
        {.name = "1 ms pictures, a 5 ms present one in eight",
         .driver = PF_SPORADIC,
         .gpuMs = 1.0,
         .walkMs = 3.0,
         .tickMs = 10.0,
         .expect = NONE,
         .warmJobs = 300},
        /* the verdict taken from the samples, then the next picture
           submitted ahead */
        {.name = "45 ms pictures, a present back at the end of the picture before's work "
                 "(lavapipe's counter)",
         .driver = PF_PREV,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .real = true},
        {.name = "45 ms pictures, a present back at the end of the picture before's work (faked "
                 "GPU)",
         .driver = PF_PREV,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON},
        {.name = "45 ms pictures, a present back at the end of the picture before's work, its "
                 "read failing",
         .driver = PF_PREV,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .readFails = true},
        {.name = "60 ms pictures, a 5 ms present while the picture before runs",
         .driver = PF_FIXED,
         .gpuMs = 60.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = OFF},
        {.name = "280 light presents, then 45 ms pictures back at the end of the picture "
                 "before's work",
         .driver = PF_PREV,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .lightN = 280},
        /* the ahead order's rate requirements (issue 179's play: GPU 33 to
           38 ms a picture at the 40 ms tick), the verdict on from the
           start: a 1.5 ms present call, an 8 ms walk.  The 33 and 37.5 ms
           cases carry the one-at-a-time chain's cost from the reporter's
           v0.11.13 log (its lines 821, 887 and 951: 2.4 to 4.7 ms from a
           picture's GPU end to the next one's submit with the next
           already queued): a 1.0 ms wake-up after the GPU end, the 1.5 ms
           call and a 2.2 ms submit, about 4.7 ms with the real list ends.
           At 37.5 ms that chain passes the 40 ms tick one picture at a
           time (37.5 + 4.7 = 42.2 ms a picture), and the same run's twin
           shows the loss (v0.11.13's regression on the phone: 22 of 25 in
           stage 3 play); the ahead order keeps the wake-up, the call and
           the finish off the GPU's path and reaches every tick.  At 33 ms
           the chain fits inside the tick whichever the order (the next
           picture is posted 8 ms into its tick, after the picture before's
           GPU end and present), so it shows the ahead order's rate and no
           twin is run */
        {.name = "33 ms pictures ahead, a present back at the end of the picture before's work",
         .driver = PF_PREV,
         .gpuMs = 33.0,
         .walkMs = 8.0,
         .submitMs = 2.2,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .needFps = 24.0,
         .wakeMs = 1.0},
        {.name = "37.5 ms pictures ahead, a present back at the end of the picture before's work",
         .driver = PF_PREV,
         .gpuMs = 37.5,
         .walkMs = 8.0,
         .submitMs = 2.2,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .needFps = 24.5,
         .wakeMs = 1.0,
         .ticks = 100,
         .serialTwin = true},
        {.name = "48 ms pictures ahead, a present back at the end of the picture before's work",
         .driver = PF_PREV,
         .gpuMs = 48.0,
         .walkMs = 8.0,
         .submitMs = 1.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .needFps = 20.0,
         .busyNeed = 0.97},
        /* the same with 6 of every 16 present calls 6 ms long while the
           later picture's work runs on (the scheduler's or a slow core's
           stretch, issue 179's phone: calls of 1.1 to 1.8 ms): slow, not
           waiting, so the guard keeps the order and the rates hold */
        {.name = "37.5 ms pictures ahead, 6 of 16 present calls 6 ms long",
         .driver = PF_PREV,
         .gpuMs = 37.5,
         .walkMs = 8.0,
         .submitMs = 1.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .needFps = 24.0,
         .slowCalls = true},
        {.name = "48 ms pictures ahead, 6 of 16 present calls 6 ms long",
         .driver = PF_PREV,
         .gpuMs = 48.0,
         .walkMs = 8.0,
         .submitMs = 1.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .needFps = 20.0,
         /* 0.97 less the slow calls' own share: 6 of 16 calls hold their
            picture's slot 4.5 ms longer, 6 * 4.5 / (16 * 48) = 3.5 % */
         .busyNeed = 0.935,
         .slowCalls = true},
        {.name = "60 ms pictures ahead, a present back at the end of the picture before's work",
         .driver = PF_PREV,
         .gpuMs = 60.0,
         .walkMs = 8.0,
         .submitMs = 1.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .needFps = 16.0},
        /* the ways back: a present that waits for all the work submitted
           (the guard), the waiter's wait failing, a start after a lost one */
        {.name = "45 ms pictures ahead, a present that waits for the last submitted work (the "
                 "guard)",
         .driver = PF_BLOCK,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .guard = true},
        {.name = "45 ms pictures ahead, the waiter's wait failing",
         .driver = PF_PREV,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .failWait = true},
        {.name = "45 ms pictures, a start after a lost one (the loss ladder)",
         .driver = PF_PREV,
         .gpuMs = 45.0,
         .walkMs = 5.0,
         .tickMs = 40.0,
         .expect = ON,
         .forceOn = true,
         .callMs = 1.5,
         .lossRow = true},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        const PfCase *c = &cases[i];
        const unsigned ticks = c->ticks > 0 ? c->ticks : ticksAll;
        PfRun off, on;
        bool okOff = pfRun(c, false, ticks, &off, offScene, offDisplay, &offW, &offH);
        bool okOn = pfRun(c, true, ticks, &on, scene, display, &dw, &dh);
        if (okOff && okOn && c->expect != RD_GPU_FIRST_ON && on.waits == 0 && on.beside == 0 &&
            on.aheadWaits == 0 && on.aheadPresents == 0 && on.aheadSubmits == 0 && on.waitVN == 0 &&
            on.posts + ticks / 5 < off.posts) {
            /* no verdict or off: the rule wanted made no wait and nothing
               of the ahead order ran, yet the pair's counts differ by more
               than a fifth of the ticks.  The two runs come one after the
               other, so a stretch the loaded machine took from one is not
               in the other (merge check of 2026-11-21, rd_tex_mali: 38 and
               50 of 50 at the 10 ms tick, 10 of the 12 skips at the slot
               wait; rd_tex in the same check: its warm-up needed 449 ticks
               for 300 jobs, its rule-off run 40 of 50).  The pair is
               measured once more and the same bound read on it */
            printf("GPU's end first, %s: %u and %u of %u presented (wanted, not), skips by "
                   "cause %u, %u, %u, with no wait of the rule and nothing of the ahead order "
                   "run: the pair measured once more (the runs one after the other: the "
                   "machine's stretch of one is not in the other)\n",
                   c->name, on.posts, off.posts, ticks, on.busyBy[RD_BUSY_RENDER],
                   on.busyBy[RD_BUSY_SLOT], on.busyBy[RD_BUSY_SUBMIT]);
            fflush(stdout);
            okOff = pfRun(c, false, ticks, &off, offScene, offDisplay, &offW, &offH);
            okOn = pfRun(c, true, ticks, &on, scene, display, &dw, &dh);
        }
        const RdGpuFirstTally *t = &on.tally;
        printf("GPU's end first, %s, at a %.1f ms tick: the verdict %s after %u ticks (%u "
               "Original presents timed, %u short, %u counted, %u at the end of GPU work, %u "
               "unknown, %u sample waits); %.1f pictures a second with the rule wanted (%u of "
               "%u, %u skipped as busy, %u handed over beside the wait, %u waits), %.1f without "
               "it (%u, %u skipped as busy)\n",
               c->name, c->tickMs,
               on.verdict == RD_GPU_FIRST_ON    ? "on"
               : on.verdict == RD_GPU_FIRST_OFF ? "off"
                                                : "not taken",
               on.warm, t->timed, t->shortCalls, t->counted, t->waited, t->unknown, t->waits,
               on.fps, on.posts, ticks, on.busySkips, on.beside, on.waits, off.fps, off.posts,
               off.busySkips);
        printf("GPU's end first, %s: ahead %llu of %llu submitted before the picture before's "
               "GPU end, %llu waiter waits, %llu presents with a later picture submitted, the "
               "longest present call %.2f ms (%.2f ms past its own time; of %u calls that wait "
               "for GPU work, the most still owed as the wait began %.2f ms), the faked GPU "
               "busy %.1f %% (%.1f %% without the rule), skips by cause: %u on the picture "
               "before, %u at its slot wait, %u for the submit thread; the guard's long calls: "
               "%llu waiting for the later picture, %llu slow, %llu after its end, %llu brief, "
               "%llu failed; off reason %d%s\n",
               c->name, (unsigned long long)on.aheadEarly, (unsigned long long)on.aheadSubmits,
               (unsigned long long)on.aheadWaits, (unsigned long long)on.aheadPresents,
               on.presentMaxMs, on.restMaxMs, on.owedN, on.owedMaxMs, 100.0 * on.gpuBusy,
               100.0 * off.gpuBusy, on.busyBy[RD_BUSY_RENDER], on.busyBy[RD_BUSY_SLOT],
               on.busyBy[RD_BUSY_SUBMIT], (unsigned long long)on.guardWaited,
               (unsigned long long)on.guardSlow, (unsigned long long)on.guardDone,
               (unsigned long long)on.guardBrief, (unsigned long long)on.guardFailed, on.aheadOff,
               on.warmOff ? " (in the warm-up)" : "");
        if (on.callAsks > 0 || on.pauses > 0) {
            printf("GPU's end first, %s: the verdict's times were the fake's own for %u calls and "
                   "%u waits (by rd's clock the longest call %.2f ms, the longest wait %.2f ms: "
                   "the machine's, not read)%s\n",
                   c->name, on.callAsks, on.waitAsks, on.callWallMax, on.waitWallMax,
                   on.pauses > 0 ? "; ICO_TEST_SCHED_MS's pauses were put in" : "");
        }
        fflush(stdout); /* in order with the renderer's lines */
        CHECK(okOff && okOn, "GPU's end first, %s: the runs (off %d, on %d: the rule as forced)",
              c->name, okOff, okOn);
        /* after a verdict no sample wait is made (the code's rule), and
           the cases that take none make none either: their calls are short
           (PF_EARLY) or begin with the picture before finished (PF_BLOCK,
           PF_SPORADIC) by the fake's own times, whatever the machine does */
        CHECK(on.verdict == c->expect && on.sampleWaits == 0,
              "GPU's end first, %s: verdict %d (%d wanted), %u sample waits in the measured "
              "ticks (none wanted)",
              c->name, on.verdict, c->expect, on.sampleWaits);
        /* the verdict's times came from the fake in every sampled case (the
           seam ran: a tally read from rd's clock would be the machine's) */
        CHECK(c->forceOn ? on.callAsks == 0
                         : (on.callAsks > 0 && on.callAsks >= t->timed &&
                            on.waitAsks == t->waits + on.sampleWaits),
              "GPU's end first, %s: the fake gave %u call times and %u wait times; %u presents "
              "timed in the last window, %u sample waits made in all (every one of both from "
              "the fake wanted; none where the verdict is on from the start)",
              c->name, on.callAsks, on.waitAsks, t->timed, t->waits + on.sampleWaits);
        if (c->forceOn) {
            /* the verdict forced on at the start: no sample taken */
            CHECK(t->timed == 0 && t->waits == 0,
                  "GPU's end first, %s: %u presents timed, %u sample waits (none wanted: the "
                  "verdict on from the start)",
                  c->name, t->timed, t->waits);
        } else if (c->expect != RD_GPU_FIRST_UNDECIDED) {
            /* the verdict arrives as the rule says: inside one window of
               RD_GPU_FIRST_LATE timed presents, at RD_GPU_FIRST_SAMPLES
               counted, none unknown (with the backend's own wait, the
               case marked real: every wait on lavapipe's counter returned
               its end).  How many timed presents came before the 16th
               counted one is the machine's (the short calls at the start,
               a long one that found the picture before finished after a
               late tick): printed above, exact in pfScripts */
            CHECK(t->timed <= RD_GPU_FIRST_LATE && t->counted == RD_GPU_FIRST_SAMPLES &&
                      t->unknown == 0 && t->waits >= t->counted,
                  "GPU's end first, %s: %u Original presents timed (at most %u wanted: one "
                  "window), %u counted (%u wanted), %u unknown (none wanted), %u sample waits",
                  c->name, t->timed, (unsigned)RD_GPU_FIRST_LATE, t->counted,
                  (unsigned)RD_GPU_FIRST_SAMPLES, t->unknown, t->waits);
        } else {
            /* no verdict: none counted, no sample wait, no rule wait, by
               the fake's own times: PF_EARLY's calls are all short, the
               long calls of PF_SPORADIC and of the own-end present begin
               with the picture before finished (the fake's clock, where the
               present before waited that end out, or the submit did).  The
               warm-up ran until its jobs were made, past a verdict's 16 */
            CHECK(t->counted == 0 && t->waits == 0 && t->unknown == 0 &&
                      t->timed > RD_GPU_FIRST_SAMPLES && on.waits == 0,
                  "GPU's end first, %s: %u counted, %u sample waits, %u unknown (none wanted), "
                  "%u timed (more than %u wanted), %u rule waits (none wanted)",
                  c->name, t->counted, t->waits, t->unknown, t->timed,
                  (unsigned)RD_GPU_FIRST_SAMPLES, on.waits);
            if (c->driver == PF_EARLY) {
                CHECK(t->shortCalls == t->timed,
                      "GPU's end first, %s: %u of %u timed presents short (all wanted)", c->name,
                      t->shortCalls, t->timed);
            } else {
                CHECK(t->prevDone > 0 && t->prevDone + t->shortCalls + 1u >= t->timed,
                      "GPU's end first, %s: of %u timed presents %u long with the picture before "
                      "already finished (some wanted), %u short (the rest wanted, but the first: "
                      "no picture before it)",
                      c->name, t->timed, t->prevDone, t->shortCalls);
            }
        }
        if (c->lightN > 0) {
            /* the light stretch's window ended without a verdict and
               started again: undecided after it, its counts fewer than one
               window, none counted (short calls only) */
            CHECK(on.lightVerdict == RD_GPU_FIRST_UNDECIDED && on.light.timed < RD_GPU_FIRST_LATE &&
                      on.light.counted == 0 && on.light.waits == 0 &&
                      on.light.shortCalls == on.light.timed,
                  "GPU's end first, %s: after the light stretch verdict %d (none wanted), %u "
                  "timed in the window (under %u wanted: started again), %u of them short (all "
                  "wanted: the fake's own times), %u counted, %u sample waits (none wanted)",
                  c->name, on.lightVerdict, on.light.timed, (unsigned)RD_GPU_FIRST_LATE,
                  on.light.shortCalls, on.light.counted, on.light.waits);
        }
        if (c->readFails) {
            CHECK(t->readFailed > 0, "GPU's end first, %s: %u failed reads counted (some wanted)",
                  c->name, t->readFailed);
        }
        if (c->driver == PF_PREV) {
            /* every counted call at the end of GPU work: this driver's call
               returns at the picture before's faked end, so by the fake's
               own times the wait after it has nothing left (0 ms) each
               time, whatever the machine put between the two.  (Read from
               rd's clock, one wait of 16 came back over the rule's 1 ms on
               a loaded CI runner: the wall clock's, and the reason these
               times are the fake's.)  The presents before the 16th counted
               one (the first, with no picture before; the short ones while
               the GPU is not yet a picture behind) are the machine's count:
               not asserted */
            CHECK(t->waited == t->counted,
                  "GPU's end first, %s: %u of %u counted at the end of GPU work (all wanted: "
                  "the fake's wait after the call is 0), %u timed",
                  c->name, t->waited, t->counted, t->timed);
        } else if (c->driver == PF_FIXED) {
            /* what the rule decides: off with fewer than RD_GPU_FIRST_NEED
               of the RD_GPU_FIRST_SAMPLES at the end of GPU work.  A 5 ms
               call can end within the rule's RD_GPU_FIRST_NEAR_MS of the
               picture before's end by chance (one did in a merge check);
               the faked GPU of this case runs further behind with every
               picture (60 ms of work a 40 ms tick), so a chance meeting
               needs a pause as long as that lag: NEED of them is no
               machine's load.  The exact count (none) is pfScripts' */
            CHECK(t->waited < RD_GPU_FIRST_NEED,
                  "GPU's end first, %s: %u of %u at the end of GPU work (under %u wanted: the "
                  "rule's off)",
                  c->name, t->waited, t->counted, (unsigned)RD_GPU_FIRST_NEED);
        }
        CHECK(on.gpuJobs == on.posts && off.gpuJobs == off.posts && off.waits == 0 &&
                  off.beside == 0 && off.verdict == RD_GPU_FIRST_OFF,
              "GPU's end first, %s: %u faked jobs of %u posts wanted, %u of %u not; without the "
              "rule %u waits, %u frames beside one, verdict %d (none, none, off wanted)",
              c->name, on.gpuJobs, on.posts, off.gpuJobs, off.posts, off.waits, off.beside,
              off.verdict);
        /* the ahead order: nothing of it without the rule (the waiter never
           waits, no present is made with a later picture submitted, no job
           is submitted in it) */
        CHECK(off.aheadWaits == 0 && off.aheadPresents == 0 && off.aheadSubmits == 0 &&
                  off.waitVN == 0,
              "GPU's end first, %s: without the rule %llu waiter waits, %llu presents with a "
              "later picture submitted, %llu jobs submitted ahead (none wanted)",
              c->name, (unsigned long long)off.aheadWaits, (unsigned long long)off.aheadPresents,
              (unsigned long long)off.aheadSubmits);
        /* the measured ticks one picture at a time: held off by the test,
           or after a way back (the guard, the failed wait, the loss ladder) */
        const bool oneAtATime = c->old || c->guard || c->failWait || c->lossRow;
        /* the install's "in effect" mark: asked once a start of the thread
           as the order first takes effect (the guard's and the failed
           wait's runs too, before their way back), never where it does not
           (held off, the loss ladder, no verdict, without the rule) */
        {
            const bool took = c->expect == RD_GPU_FIRST_ON && !c->old && !c->lossRow;
            CHECK(on.marks == (took ? 1u : 0u) && off.marks == 0,
                  "GPU's end first, %s: the in-effect mark asked %u times with the rule, %u "
                  "without (%u and 0 wanted)",
                  c->name, on.marks, off.marks, took ? 1u : 0u);
        }
        if (c->guard || c->failWait) {
            /* the way back taken in the warm-up: the guard within its
               window of 16 presents with a later picture submitted, or the
               failed wait (VK_NOT_READY: the device not lost) */
            CHECK(
                on.warmOff && on.aheadOff == (c->guard ? RD_AHEAD_OFF_GUARD : RD_AHEAD_OFF_WAIT) &&
                    (!c->guard || (on.tripPresents >= RD_AHEAD_GUARD_LONG &&
                                   on.tripPresents <= RD_AHEAD_GUARD_WINDOW)) &&
                    !rhi_device_lost(),
                "GPU's end first, %s: the ahead order turned off in the warm-up %d, reason %d "
                "(%d wanted), after %llu presents with a later picture submitted (%u to %u "
                "wanted for the guard)",
                c->name, on.warmOff, on.aheadOff, c->guard ? RD_AHEAD_OFF_GUARD : RD_AHEAD_OFF_WAIT,
                (unsigned long long)on.tripPresents, (unsigned)RD_AHEAD_GUARD_LONG,
                (unsigned)RD_AHEAD_GUARD_WINDOW);
        }
        if (c->lossRow) {
            CHECK(on.aheadOff == RD_AHEAD_OFF_PREV && on.aheadWaits == 0 && on.aheadSubmits == 0,
                  "GPU's end first, %s: the ahead order off from the start (reason %d, %d "
                  "wanted), %llu waiter waits, %llu jobs submitted ahead (none wanted)",
                  c->name, on.aheadOff, RD_AHEAD_OFF_PREV, (unsigned long long)on.aheadWaits,
                  (unsigned long long)on.aheadSubmits);
        }
        if (c->old) {
            CHECK(on.aheadOff == RD_AHEAD_OFF_TEST && on.aheadSubmits == 0,
                  "GPU's end first, %s: the ahead order held off (reason %d), %llu jobs "
                  "submitted ahead (none wanted)",
                  c->name, on.aheadOff, (unsigned long long)on.aheadSubmits);
        }
        if (c->guard) {
            /* after the guard no present call waits for GPU work: by the
               faked clock none was owed as any call's wait began (its own
               picture's end waited for before it: exact, whatever the
               machine's load).  The call's times by the wall clock (the whole
               call, its part past its own time) are printed, not bound: a
               loaded runner stretched the faked 1.5 ms call to 3.70 ms in the
               first merge check with nothing owed, and a pause after the
               call's own time is as much the machine's */
            CHECK(on.owedN > 0 && on.owedMaxMs <= 0.0,
                  "GPU's end first, %s: after the guard %u calls that wait for GPU work, the "
                  "most still owed as the wait began %.2f ms (none wanted); the longest part "
                  "of a call past its own %.1f ms %.2f ms, the whole call %.2f ms (the "
                  "machine's: printed)",
                  c->name, on.owedN, on.owedMaxMs, c->callMs, on.restMaxMs, on.presentMaxMs);
        }
        if (c->expect == RD_GPU_FIRST_ON && oneAtATime) {
            /* without the rule PF_PREV's and PF_MIXED's jobs are submitted
               while the GPU holds the one before (a present that waits for
               the picture before, or returns at once): by design, not
               counted against them */
            CHECK(on.waits == on.posts && on.overlaps == 0 &&
                      (off.overlaps == 0 || c->driver == PF_PREV || c->driver == PF_MIXED) &&
                      on.progBad == 0 && on.aheadWaits == 0 && on.aheadSubmits == 0,
                  "GPU's end first, %s: %u waits of %u jobs, a picture submitted while the GPU "
                  "held the one before %u times wanted, %u without, %u while the backend had not "
                  "seen the one before finished, %llu waiter waits and %llu jobs submitted "
                  "ahead (none wanted)",
                  c->name, on.waits, on.posts, on.overlaps, off.overlaps, on.progBad,
                  (unsigned long long)on.aheadWaits, (unsigned long long)on.aheadSubmits);
            /* the wait happened and lasted: the backend's wait returned true
               for every job, one faked wait a job, and it lasted to the
               faked work's end: the driver's present call after it found
               nothing owed (by the faked clock: exact).  The waits' average
               length is the machine's (a wait begun late is shorter) */
            CHECK(on.waited == on.waits && on.waitN == on.waits && on.waitN > 0 &&
                      (on.owedN == 0 || on.owedMaxMs <= 0.0),
                  "GPU's end first, %s: %u of %u backend waits returned true, %u faked waits "
                  "(one a job wanted) of %.1f ms on average (the machine's: printed); of %u "
                  "present calls of a driver that waits for GPU work the most still owed as "
                  "the call's wait began %.2f ms (none wanted: the wait before it lasted to "
                  "the work's end, by the faked clock)",
                  c->name, on.waited, on.waits, on.waitN, on.waitN ? on.waitMs / on.waitN : 0.0,
                  on.owedN, on.owedMaxMs);
        } else if (c->expect == RD_GPU_FIRST_ON) {
            /* the next picture submitted ahead: every measured job in that
               order, each one's GPU work waited for by the waiter (the
               faked end, then the backend's wait) and none by the submit
               thread, nothing turned it off, no skip for the submit
               thread's sake, no present call waiting behind the newer
               submission: each picture presented after its own work ended
               (the faked driver returns at the end of the submission before
               the newest, the presented one's own with the next submitted:
               by the faked clock nothing owed as any call's wait began: exact;
               the call's times by the wall clock printed, the machine's) */
            CHECK(on.waits == 0 && on.aheadSubmits == on.posts && on.aheadWaits == on.posts &&
                      on.waitVN == on.posts && on.aheadOff == RD_AHEAD_OFF_NONE &&
                      on.busyBy[RD_BUSY_SUBMIT] == 0 && on.owedN > 0 && on.owedMaxMs <= 0.0,
                  "GPU's end first, %s: ahead: %u submit thread waits (none wanted), %llu jobs "
                  "submitted ahead, %llu waiter waits, %u faked waiter waits of %u posts, off "
                  "reason %d (none wanted), %u skips for the submit thread (none wanted); of %u "
                  "calls that wait for GPU work the most still owed as the wait began %.2f ms "
                  "(none wanted); the longest part of a call past its own %.1f ms %.2f ms, the "
                  "whole call %.2f ms (the machine's: printed)",
                  c->name, on.waits, (unsigned long long)on.aheadSubmits,
                  (unsigned long long)on.aheadWaits, on.waitVN, on.posts, on.aheadOff,
                  on.busyBy[RD_BUSY_SUBMIT], on.owedN, on.owedMaxMs, c->callMs, on.restMaxMs,
                  on.presentMaxMs);
            /* (the held picture's work waited out: one waiter wait a post
               and nothing owed at any present, above; the waits' average
               length is the machine's) */
            printf("GPU's end first, %s: ahead: the waiter's %u faked waits %.1f ms on average "
                   "(the machine's)\n",
                   c->name, on.waitVN, on.waitVN ? on.waitVMs / on.waitVN : 0.0);
            /* the guard: no long call counted as waiting for the later
               picture (the faked driver never waits for it here: a call a
               loaded runner stretched, or the slow calls below, is slow,
               not waiting); with the slow calls some classed so (the
               classing ran on them) */
            CHECK(on.guardWaited == 0 && on.guardFailed == 0 && (!c->slowCalls || on.guardSlow > 0),
                  "GPU's end first, %s: ahead: the guard's long calls: %llu counted as waiting "
                  "for the later picture, %llu with a read or wait failed (none wanted), %llu "
                  "slow, not waiting (%s), %llu begun with its work ended, %llu too brief for it",
                  c->name, (unsigned long long)on.guardWaited, (unsigned long long)on.guardFailed,
                  (unsigned long long)on.guardSlow, c->slowCalls ? "some wanted" : "any",
                  (unsigned long long)on.guardDone, (unsigned long long)on.guardBrief);
        }
        if (c->guard) {
            /* the guard's trip came from calls found waiting for the later
               picture's work (the faked driver waits for all the work
               submitted), not from slow ones */
            CHECK(on.tripWaited >= RD_AHEAD_GUARD_LONG && on.tripSlow == 0,
                  "GPU's end first, %s: the guard tripped on %llu calls counted as waiting for "
                  "the later picture (at least %u wanted), %llu slow (none wanted)",
                  c->name, (unsigned long long)on.tripWaited, (unsigned)RD_AHEAD_GUARD_LONG,
                  (unsigned long long)on.tripSlow);
        }
        if (c->expect == RD_GPU_FIRST_ON) {
            if (c->needFps > 0.0) {
                /* the rate requirement in posts over the measured ticks,
                   less what the machine took from the run without the rule
                   (its control here: with PF_PREV's present that run keeps
                   the faked GPU fed too, at the tick or the GPU's rate) */
                const double need = c->needFps * (double)ticks * c->tickMs / 1000.0;
                const double gpuRate = (double)ticks * c->tickMs / c->gpuMs;
                const double offIdeal =
                    (double)(unsigned)(gpuRate < (double)ticks ? gpuRate : (double)ticks) - 1.0;
                const double loss = offIdeal > (double)off.posts ? offIdeal - off.posts : 0.0;
                CHECK((double)on.posts + loss >= need,
                      "GPU's end first, %s: %u of %u presented ahead (%.1f a second; at least "
                      "%.0f wanted, %.1f a second, less %.0f the machine took from the run "
                      "without the rule, %u of an ideal %.0f)",
                      c->name, on.posts, ticks, on.fps, need, c->needFps, loss, off.posts,
                      offIdeal);
                if (c->busyNeed > 0.0) {
                    /* less what the machine took from the control's busy
                       share; with the counts that tell the two orders
                       apart on a loaded runner, where the busy share alone
                       does not (v0.11.13's own order makes about 95 % on
                       this fake at 48 ms, the bound with a 98 % control):
                       every job submitted in the order, at least three
                       quarters of them before the picture before's GPU end,
                       half where 6 of 16 present calls are slow (30 of 41
                       in a merge check; none can be one at a time), no wait made by the
                       submit thread, the order never turned off */
                    const double busyWant = c->busyNeed - (1.0 - off.gpuBusy);
                    CHECK(on.gpuBusy >= busyWant && on.aheadSubmits == on.posts &&
                              on.aheadEarly * 4u >= on.aheadSubmits * (c->slowCalls ? 2u : 3u) &&
                              on.waits == 0 && on.aheadOff == RD_AHEAD_OFF_NONE,
                          "GPU's end first, %s: the faked GPU busy %.1f %% of the measured "
                          "span ahead (at least %.1f %% wanted; %.1f %% without the rule); %llu "
                          "of %u posts submitted ahead (all wanted), %llu of them before the "
                          "picture before's GPU end (three quarters wanted), %u submit thread "
                          "waits (none wanted), off reason %d (none wanted)",
                          c->name, 100.0 * on.gpuBusy, 100.0 * busyWant, 100.0 * off.gpuBusy,
                          (unsigned long long)on.aheadSubmits, on.posts,
                          (unsigned long long)on.aheadEarly, on.waits, on.aheadOff);
                }
            } else if (c->keep) {
                /* (of this case two printed numbers still differ from run to
                   run, the frames handed over beside the wait and the busy
                   share: a keep frame's hand-over waits inside the renderer
                   on a condition and is let go by a broadcast whose thread
                   runs on, two threads at one simulated instant; neither is
                   asserted) */
                CHECK(on.posts == ticks && off.posts == ticks && on.busySkips == 0 &&
                          off.busySkips == 0,
                      "GPU's end first, %s: %u and %u of %u presented (wanted, not), every keep "
                      "frame wanted",
                      c->name, on.posts, off.posts, ticks);
            } else if (c->driver == PF_PREV) {
                /* three quarters of 1000 / the GPU's time (as PF_BLOCK's
                   45 ms case), and the rule wanted held to the run
                   without it less a fifth of the ticks (both at the GPU's
                   rate: the header's reckoning) */
                const double want = 1000.0 / c->gpuMs * 0.75;
                CHECK(on.fps >= want && on.posts + ticks / 5 >= off.posts && on.beside > 0,
                      "GPU's end first, %s: %.1f pictures a second (%u of %u, %u handed over "
                      "beside the wait), at least %.1f wanted (three quarters of 1000/%.0f) and "
                      "%u without the rule less %u",
                      c->name, on.fps, on.posts, ticks, on.beside, want, c->gpuMs, off.posts,
                      ticks / 5);
            } else if (c->gpuMs < c->tickMs) {
                /* the times are the machine's: a busy one (CI's shards run
                   four tests at once) loses a tick now and then with or
                   without the rule (linux-arm64, run 44468091552: 49 of 50
                   without it), so a fifth of the ticks may go (the worst there: 42 of 50) */
                CHECK(on.posts + ticks / 5 >= ticks,
                      "GPU's end first, %s: %.1f pictures a second (%u of %u), every tick less "
                      "a fifth wanted",
                      c->name, on.fps, on.posts, ticks);
            } else {
                /* the rate requirement: three quarters of 1000 / the GPU's
                   time (a tenth under it on a quiet machine: 22.0 of 22.2;
                   19.5 on a busy arm64 runner), and well over the rule-off
                   rate of every second tick */
                const double want = 1000.0 / c->gpuMs * 0.75;
                CHECK(on.fps >= want && on.fps >= 1.3 * off.fps && on.beside > 0,
                      "GPU's end first, %s: %.1f pictures a second (%u handed over beside the "
                      "wait), at least %.1f wanted (three quarters of 1000/%.0f) and 1.3 times "
                      "the %.1f without the rule",
                      c->name, on.fps, on.beside, want, c->gpuMs, off.fps);
            }
        } else {
            /* off or no verdict: no wait before a present, none beside;
               the rate is the machine's (a busy runner showed 38 and 41 of
               50 for PF_EARLY, wanted and not: its 35 ms of work a 33.3 ms
               tick leaves no room), so the rule wanted is held to the run
               without it, less a fifth of the ticks; nothing of the ahead
               order runs (no waiter wait, no present ahead: the order of
               calls as before it) */
            CHECK(on.waits == 0 && on.beside == 0 && on.posts + ticks / 5 >= off.posts &&
                      on.aheadWaits == 0 && on.aheadPresents == 0 && on.aheadSubmits == 0 &&
                      on.waitVN == 0,
                  "GPU's end first, %s: %u waits and %u frames beside one (none wanted); %u and "
                  "%u of %u presented (wanted, not): as many with the rule wanted as without it, "
                  "less a fifth of the ticks; %llu waiter waits, %llu presents ahead, %llu jobs "
                  "submitted ahead (none wanted)",
                  c->name, on.waits, on.beside, on.posts, off.posts, ticks,
                  (unsigned long long)on.aheadWaits, (unsigned long long)on.aheadPresents,
                  (unsigned long long)on.aheadSubmits);
        }
        CHECK(memcmp(scene, offScene, (size_t)512 * 512 * 4) == 0 && dw == offW && dh == offH &&
                  (offW == 0 || memcmp(display, offDisplay, (size_t)offW * offH * 4) == 0),
              "GPU's end first, %s: SCENE and DISPLAY as without the rule (%ux%u, %ux%u)", c->name,
              dw, dh, offW, offH);
        if (c->serialTwin) {
            /* the same case one picture at a time in the same run (the
               verdict on, the ahead order held off by the test's hook:
               v0.11.13's order): the chain's cost between a picture's GPU
               end and the next one's submit passes the tick, so it
               presents measurably fewer than every tick (the model of this
               fake: about 95 of 100; a loaded runner only takes more), and
               fewer than the ahead order did above.  It ran as that order:
               held off by the test, no job submitted ahead, every job's
               GPU end waited for by the submit thread */
            PfCase one = *c;
            one.old = true;
            one.serialTwin = false;
            PfRun ser;
            const bool okSer = pfRun(&one, true, ticks, &ser, scene, display, &dw, &dh);
            printf("GPU's end first, %s: one picture at a time %u of %u presented (%.1f a "
                   "second; ahead %u, without the rule %u), %u skipped as busy (%u on the picture "
                   "before, %u at its slot wait, %u for the submit thread), %u submit thread "
                   "waits\n",
                   c->name, ser.posts, ticks, ser.fps, on.posts, off.posts, ser.busySkips,
                   ser.busyBy[RD_BUSY_RENDER], ser.busyBy[RD_BUSY_SLOT], ser.busyBy[RD_BUSY_SUBMIT],
                   ser.waits);
            fflush(stdout);
            CHECK(okSer && ser.aheadOff == RD_AHEAD_OFF_TEST && ser.aheadSubmits == 0 &&
                      ser.waits == ser.posts,
                  "GPU's end first, %s: one picture at a time: the run %d, off reason %d (%d "
                  "wanted), %llu jobs submitted ahead (none wanted), %u submit thread waits of "
                  "%u posts (all wanted)",
                  c->name, okSer, ser.aheadOff, RD_AHEAD_OFF_TEST,
                  (unsigned long long)ser.aheadSubmits, ser.waits, ser.posts);
            CHECK(ser.posts + 3u <= ticks && ser.posts < on.posts,
                  "GPU's end first, %s: one picture at a time %u of %u presented (at most %u "
                  "wanted: v0.11.13's loss reproduced), the ahead order %u (more wanted)",
                  c->name, ser.posts, ticks, ticks - 3u, on.posts);
        }
        if (c->failWait) {
            /* the order turned off in this run stays off when the submit
               thread starts again in the same process (a Graphics API
               switch by Apply restarts it): the next start's reason is the
               run's own, the failed wait, with no tick needed */
            rd__submit_test_gpu_first(2);
            const bool st = rd_thread_local_start(RD_THREAD_ON);
            RdAheadTally a;
            rd__submit_ahead_tally(&a);
            const char *why = rd_thread_submit_ahead_off_why();
            CHECK(st && rd_thread_submit_gpu_first() && a.off == RD_AHEAD_OFF_WAIT && why != NULL &&
                      strstr(why, "wait") != NULL,
                  "GPU's end first, %s: the thread started again in the same run: off reason "
                  "%d (%d wanted: the run's own), \"%s\"",
                  c->name, a.off, RD_AHEAD_OFF_WAIT, why != NULL ? why : "(none)");
            if (st) {
                rd_thread_local_stop();
            }
            rd__submit_test_gpu_first(-1);
            rd__submit_test_ahead_fresh();
        }
    }
    {
        /* the install's mark (port/platform/ahead_mark.h) through the
           window's channel: a start with it named never runs the order */
        rd_thread_submit_ahead_prev("the install's mark, ahead-mark.txt: blocked v0.11.14: a run "
                                    "of v0.11.14 ended badly with it in effect, so it stays off "
                                    "until the version changes");
        rd__submit_test_gpu_first(2);
        rd__submit_test_ahead_fresh();
        const bool st = rd_thread_local_start(RD_THREAD_ON);
        RdAheadTally a;
        rd__submit_ahead_tally(&a);
        CHECK(st && rd_thread_submit_gpu_first() && a.off == RD_AHEAD_OFF_PREV &&
                  rd_thread_submit_ahead_off_why() != NULL,
              "GPU's end first: a start with the install's mark: off reason %d (%d wanted)", a.off,
              RD_AHEAD_OFF_PREV);
        if (st) {
            rd_thread_local_stop();
        }
        rd_thread_submit_ahead_prev(NULL);
        rd__submit_test_gpu_first(-1);
    }
out:
    rd_thread_submit_ahead_mark_fn(NULL);
    rd_set_replay_gate(NULL);
    {
        RdFramePostLast last;
        (void)rd_frame_post_last_take(&last);
    }
    free(offScene);
    free(offDisplay);
    free(scene);
    free(display);
}

/* ----------------------------------------------------------------- R8 */

static uint8_t r8At(int x, int y)
{
    return (uint8_t)hash((uint32_t)(y * 64 + x) + 991u);
}

/* rdtex_text_upload_failed: one log line a session, for the text's
   coverage formats only (rd_upload.c rd__upload_dirty_textures calls it for
   every texture it could not upload; the game's own textures are not text) */
static void textUploadLogChecks(void)
{
    CHECK(rdtex_text_upload_failed("rgba", 4, 4, RD_TEXEL_RGBA8, "test") == 0,
          "upload log: an RGBA8 texture is not text");
    CHECK(rdtex_text_upload_failed("bc1", 4, 4, RD_TEXEL_BC1, "test") == 0,
          "upload log: a BC1 texture is not text");
    CHECK(rdtex_text_upload_failed("ui menu text light p0", 256, 128, RD_TEXEL_SHEET, "test") == 1,
          "upload log: a menu text page is named");
    CHECK(rdtex_text_upload_failed("ui font 16px p0", 256, 256, RD_TEXEL_R8, "test") == 0,
          "upload log: once a session");
}

static void r8Checks(void)
{
    enum { W = 37, H = 23 };

    static uint8_t cov[W * H];
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            cov[y * W + x] = r8At(x, y);
        }
    }
    RdTex t = rd_create_texture_r8(W, H, cov, "r8");
    RdTexRec *r = rd__tex_rec(t.id);
    CHECK(r && r->kind == RD_TEXKIND_IMAGE && r->format == RD_TEXEL_R8 && r->w == W && r->h == H,
          "R8 record");
    if (!r) {
        return;
    }
    CHECK(memcmp(r->pixels, cov, sizeof(cov)) == 0, "R8 texels kept as given");
    CHECK(r->dirty && r->dirtyX0 == 0 && r->dirtyY0 == 0 && r->dirtyX1 == W && r->dirtyY1 == H,
          "a new texture is dirty whole");
    /* as if uploaded: the rectangles below start a new union */
    r->dirty = 0;
    r->dirtyX0 = r->dirtyY0 = r->dirtyX1 = r->dirtyY1 = 0;
    g_rd.texDirtyCount--;
    const uint32_t rects0 = g_rd.texRectUpdates, full0 = g_rd.texFullUpdates;
    uint8_t a[4 * 3], b[5 * 5];
    memset(a, 0xA5, sizeof(a));
    memset(b, 0x3C, sizeof(b));
    rd_update_texture_rect(t, 2, 3, 4, 3, a);
    CHECK(r->dirty && r->dirtyX0 == 2 && r->dirtyY0 == 3 && r->dirtyX1 == 6 && r->dirtyY1 == 6,
          "dirty rectangle %u,%u-%u,%u", r->dirtyX0, r->dirtyY0, r->dirtyX1, r->dirtyY1);
    /* past the right and bottom edges: clipped to 3 x 2 at (34, 21) */
    rd_update_texture_rect(t, 34, 21, 5, 5, b);
    CHECK(r->dirtyX0 == 2 && r->dirtyY0 == 3 && r->dirtyX1 == W && r->dirtyY1 == H,
          "union %u,%u-%u,%u", r->dirtyX0, r->dirtyY0, r->dirtyX1, r->dirtyY1);
    int bad = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint8_t want = r8At(x, y);
            if (x >= 2 && x < 6 && y >= 3 && y < 6) {
                want = 0xA5;
            } else if (x >= 34 && y >= 21) {
                want = 0x3C;
            }
            bad += r->pixels[y * W + x] != want;
        }
    }
    CHECK(bad == 0, "R8 rectangles: %d texels wrong", bad);
    /* the same texels again change nothing and count nothing */
    rd_update_texture_rect(t, 2, 3, 4, 3, a);
    rd_update_texture_rect(t, W, 0, 1, 1, a); /* outside: ignored */
    CHECK(g_rd.texRectUpdates - rects0 == 2 && g_rd.texFullUpdates == full0,
          "rectangle updates counted %u (full %u)", g_rd.texRectUpdates - rects0,
          g_rd.texFullUpdates - full0);
    rd_update_texture(t, cov);
    CHECK(g_rd.texFullUpdates - full0 == 1 && memcmp(r->pixels, cov, sizeof(cov)) == 0 &&
              r->dirtyX0 == 0 && r->dirtyX1 == W,
          "rd_update_texture on R8: w * h bytes, dirty whole");
    rd_destroy_texture(t);

    /* RGBA8 takes rectangles in its own format */
    static uint8_t rgba[8 * 8 * 4];
    memset(rgba, 0, sizeof(rgba));
    RdTex u = rd_create_texture(8, 8, rgba, RD_TEXA_80_80, "rect rgba");
    const uint8_t px[2 * 4] = {1, 2, 3, 4, 5, 6, 7, 8};
    rd_update_texture_rect(u, 6, 7, 2, 1, px);
    const RdTexRec *ur = rd__tex_rec(u.id);
    CHECK(ur && ur->format == RD_TEXEL_RGBA8 && memcmp(ur->pixels + (7 * 8 + 6) * 4, px, 8) == 0 &&
              ur->pixels[(7 * 8 + 5) * 4] == 0,
          "RGBA8 rectangle");
    rd_destroy_texture(u);

    /* a sheet texture is one byte a texel, keeps its style
     * (the rim as its weight, 64 full, and dither as 0 or 1) and takes R8's
     * rectangles */
    const RdSheetStyle fr = {7, 62, 0xF0, 3, 0, 1};
    RdTex sh = rd_create_texture_sheet(W, H, cov, &fr, "sheet");
    RdTexRec *sr = rd__tex_rec(sh.id);
    CHECK(sr && sr->kind == RD_TEXKIND_IMAGE && sr->format == RD_TEXEL_SHEET && sr->w == W &&
              sr->h == H && memcmp(sr->pixels, cov, sizeof(cov)) == 0 &&
              rd__texel_bytes(sr->format) == 1 && strcmp(sr->name, "sheet") == 0,
          "sheet record");
    CHECK(sr && sr->sheet[0] == 64 && sr->sheet[1] == 62 && sr->sheet[2] == 0xF0 &&
              sr->sheet[3] == 1,
          "sheet style kept");
    CHECK(rd__texel_rhi_format(RD_TEXEL_SHEET) == RHI_FMT_R8_UNORM &&
              rd__texel_is_coverage(RD_TEXEL_SHEET) && !rd__texel_is_block(RD_TEXEL_SHEET),
          "sheet texels: R8, coverage");
    if (sr) {
        rd_update_texture_rect(sh, 2, 3, 4, 3, a);
        rd_update_texture_rect(sh, 34, 21, 5, 5, b);
        bad = 0;
        for (int y = 0; y < H; y++) {
            for (int x = 0; x < W; x++) {
                uint8_t want = r8At(x, y);
                if (x >= 2 && x < 6 && y >= 3 && y < 6) {
                    want = 0xA5;
                } else if (x >= 34 && y >= 21) {
                    want = 0x3C;
                }
                bad += sr->pixels[y * W + x] != want;
            }
        }
        CHECK(bad == 0 && sr->dirty && sr->dirtyX0 == 0 && sr->dirtyX1 == W,
              "sheet rectangles: %d texels wrong (dirty whole since the create)", bad);
        const RdSheetStyle en = {1, 0, 0xFF, 0, 0, 1};
        rd_set_texture_sheet_style(sh, &en);
        CHECK(sr->sheet[0] == 64 && sr->sheet[1] == 0 && sr->sheet[2] == 0xFF && sr->sheet[3] == 0,
              "rd_set_texture_sheet_style");
        const RdSheetStyle faint = {1, 0, 0xFF, 0, 21, 1};
        rd_set_texture_sheet_style(sh, &faint);
        CHECK(sr->sheet[0] == 21, "a faint rim's weight kept (%u)", sr->sheet[0]);
        rd_set_texture_sheet_style(sh, NULL);
        CHECK(sr->sheet[0] == 64 && sr->sheet[1] == 0 && sr->sheet[2] == 0xFF && sr->sheet[3] == 1,
              "the default sheet style");
    }
    rd_destroy_texture(sh);
    RdTex r8 = rd_create_texture_r8(4, 4, NULL, "not a sheet");
    const RdSheetStyle grey = {1, 62, 0xFF, 1, 0, 1};
    rd_set_texture_sheet_style(r8, &grey);
    const RdTexRec *r8r = rd__tex_rec(r8.id);
    CHECK(r8r && r8r->format == RD_TEXEL_R8 && r8r->sheet[1] == 0,
          "rd_set_texture_sheet_style ignores an R8 texture");
    rd_destroy_texture(r8);
}

static void r8Pixels(void)
{
    enum { W = 37, H = 23 };

    static uint8_t cov[W * H], got[W * H];
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            cov[y * W + x] = r8At(x, y);
        }
    }
    RdTex t = rd_create_texture_r8(W, H, cov, "r8 gpu");
    rd_begin_frame();
    rd_end_frame(0); /* the replay uploads it */
    uint32_t w = 0, h = 0;
    CHECK(rd__read_texture(t, got, sizeof(got), &w, &h) && w == W && h == H &&
              memcmp(got, cov, sizeof(cov)) == 0,
          "R8 texture reads back as created");
    RdTexRec *r = rd__tex_rec(t.id);
    if (!r) {
        return;
    }
    /* outside the coming union, behind rd's back: must not reach the GPU */
    r->pixels[0] ^= 0xFF;
    r->pixels[(H - 1) * W + W - 1] ^= 0xFF;
    const uint8_t a[3 * 2] = {10, 20, 30, 40, 50, 60}, b[2 * 2] = {7, 8, 9, 11};
    rd_update_texture_rect(t, 4, 5, 3, 2, a);
    rd_update_texture_rect(t, 9, 9, 2, 2, b);
    rd_begin_frame();
    rd_end_frame(0);
    CHECK(rd__read_texture(t, got, sizeof(got), &w, &h), "R8 readback after the rectangles");
    int bad = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const int in = x >= 4 && x < 11 && y >= 5 && y < 11;
            const uint8_t want = in ? r->pixels[y * W + x] : cov[y * W + x];
            bad += got[y * W + x] != want;
        }
    }
    CHECK(bad == 0, "R8 rectangle upload: %d texels differ (the union 4,5-11,11 uploaded alone)",
          bad);
    CHECK(got[(5 * W) + 4] == 10 && got[(10 * W) + 10] == 11, "the rectangles' texels on the GPU");
    rd_destroy_texture(t);
}

/* Photo mode: the game is paused (systemStatus[5]) and every
 * texture scroll with it, but the film grain's texture (sandstorm_spr)
 * keeps scrolling so a capture holds a fresh pattern */
static void photoGrainChecks(void)
{
    Tim2Ext scroll = icoBlock(0, 0);
    scroll.scrlU = 0.25f;
    const Made grain = makeIndexed("sandstorm_spr", 8, 0, 0, 16, 16, &scroll);
    const Made other = makeIndexed("grain_other", 8, 0, 0, 16, 16, &scroll);
    CHECK(grain.id >= 0 && other.id >= 0, "grain: textures made");
    TexExt *g = tex_GetTexExtData(grain.id);
    TexExt *o = tex_GetTexExtData(other.id);

    systemStatus[5] = 1;
    tex_ResetVram();
    CHECK(g->frame == 0 && o->frame == 0, "grain: paused, photo mode off: nothing scrolls (%u %u)",
          g->frame, o->frame);
    ico_photo_enter();
    tex_ResetVram();
    CHECK(g->frame == 1, "grain: paused in photo mode: the grain texture scrolls (%u)", g->frame);
    CHECK(o->frame == 0, "grain: paused in photo mode: another texture stays (%u)", o->frame);
    tex_ResetVram();
    CHECK(g->frame == 2, "grain: a second photo frame scrolls again (%u)", g->frame);
    ico_photo_exit();
    systemStatus[5] = 0;
    tex_ResetVram();
    CHECK(g->frame == 3 && o->frame == 1, "grain: unpaused: both scroll once (%u %u)", g->frame,
          o->frame);
}

/* Issue 174.  tex_Init gives the next stage the slots of the stage before
 * (TexExt.partition not 0; nothing frees them), and a load into such a slot
 * whose picture is in the cache used to re-expand the old rd texture in place
 * when the size and format matched: a frame recorded before the load and
 * replayed after it (a later present of the tick, a picture for a bug report)
 * drew the old stage with the new stage's texels.  Now the new picture gets a
 * texture of its own and the old one keeps its texels until two frame ticks
 * later, as after tex_FreeTexture. */
static int texelsAre(uint32_t texId, const uint8_t *ref, int w, int h)
{
    const RdTexRec *t = rd__tex_rec(texId);

    return t != NULL && t->pixels != NULL && (int)t->w == w && (int)t->h == h &&
           memcmp(t->pixels, ref, (size_t)w * h * 4) == 0;
}

static void slotReloadChecks(void)
{
    const RdTexCacheStats *st = rdtex_stats();

    s_partition = 1; /* the stage's textures */
    Made a = makeDirectSalt("reload_stage_a", 32, 16, 16, NULL, 1);
    s_partition = 0;
    CHECK(a.id >= 0, "reload: the first stage's texture loaded");
    rdtex_settle();
    const uint32_t ta = tex_HostTextureId(a.id);
    CHECK(ta != 0 && texelsAre(ta, a.ref, 16, 16), "reload: the first picture decoded");

    /* the next stage: the slot again, a picture of the same size and format */
    tex_Init();
    const uint32_t creates = st->creates, updates = st->updates;
    s_partition = 1;
    Made b = makeDirectSalt("reload_stage_b", 32, 16, 16, NULL, 2);
    s_partition = 0;
    CHECK(b.id == a.id, "reload: the next stage's texture takes the same slot (%d, %d)", b.id,
          a.id);
    CHECK(memcmp(a.ref, b.ref, (size_t)16 * 16 * 4) != 0, "reload: the two pictures differ");
    rdtex_settle();
    const uint32_t tb = tex_HostTextureId(b.id);
    CHECK(tb != 0 && tb != ta, "reload: the new picture has a texture of its own (%u, old %u)", tb,
          ta);
    CHECK(st->creates == creates + 1 && st->updates == updates,
          "reload: one texture made, none re-expanded in place (creates +%u, updates +%u)",
          st->creates - creates, st->updates - updates);
    CHECK(texelsAre(tb, b.ref, 16, 16), "reload: the new texture holds the new picture");
    CHECK(texelsAre(ta, a.ref, 16, 16),
          "reload: the old texture keeps the old picture for the frames that drew it");
    CHECK(tex_HostTextureId(b.id) == tb, "reload: the slot's entry is the new picture's");
    rdtex_frame_tick();
    CHECK(texelsAre(ta, a.ref, 16, 16), "reload: the old texture still lives after one frame tick");
    rdtex_frame_tick();
    CHECK(rd__tex_rec(ta) == NULL, "reload: the old texture destroyed after two frame ticks");
    CHECK(texelsAre(tb, b.ref, 16, 16), "reload: the new texture lives on");
    /* a frame's tex_ResetVram writes the reload's log line once and counts afresh */
    tex_ResetVram();
    free(a.ref);
    free(b.ref);
}

int main(void)
{
    vtInstall(); /* before any thread: the simulated clock's count of them */
    rd__set_not_implemented_fatal(true); /* a stub command replayed stops the test */
    systemStatus[1] = 1;
    GlobalStageSetting.texSampleMode = 1;
    makePalettes();
    if (!rd__init_record_only(512, 512)) {
        printf("FAIL rd__init_record_only\n");
        return 1;
    }
    dl_Init();
    tex_Init();
    decodeChecks();
    samplerChecks();
    scrollChecks();
    cacheChecks();
    r8Checks();
    textUploadLogChecks();
    postLastTextChecks();
    replacementChecks();
    photoGrainChecks();
    slotReloadChecks();
    dl_Clear();
    recordFrame();
    {
        const RdFrame *f = rd__last_frame();
        CHECK(f != NULL, "a closed frame");
        if (f) {
            checkRecording(f);
        }
    }
    jun26Checks();
    zoomChecks();
    rd_shutdown();
    rdtex_reset();
    if (failures) {
        printf("rd_tex_test: %d failures\n", failures);
        return 1;
    }

    /* the same frame on a device */
    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    if (!rd_init(512, 512, &st, NULL)) {
        printf("rd_tex_test: CPU checks ok; SKIP the pixel check: no usable Vulkan device\n");
        return 77;
    }
    gif_HostForgetTextures();
    gif_HostFrameReset();
    dl_Clear();
    recordFrame();
    checkPixels();
    threadPixels();
    threadSync();
    threadSlotAhead();
    threadFair();
    r8Pixels();
    replacementPixels();
    scrollPixels();
    threadRoomAhead();   /* it gives the output a size */
    threadOriginal();    /* after it: its pictures present */
    threadPresentFree(); /* Frame rate Original's GPU's end first, at rate */
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    rd_shutdown();
    rdtex_reset();
    if (failures) {
        printf("rd_tex_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_tex_test: ok\n");
    return 0;
}
