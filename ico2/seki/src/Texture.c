#include "typedef.h"
#include "Basic.h"
#include "Texture.h"
#include "DisplayList.h"
#include "debug.h"
#include <string.h>
#include "GsBase.h"
#include "debug_exception.h"
#include <libgraph.h>
#include <eekernel.h>
#include "tableSin.h"
#include "main.h"
#include "DmaPacket.h"
#include "FileManager.h"
#include <assert.h>
#include <stdio.h>
#include "Tim2.h"

#ifdef ICO_RD

#include "GifHost.h"
#include "MicroCode.h" /* mc_HostDma */
#include "rd_tex.h"
#include "texpack.h" /* PCSX2 texture packs */

/* port/game/appearance.h: the characters' colours, a recolour of
   a copy of the CLUT before the decode; the serial moves when a colour
   may have changed */
extern int ico_appearance_recolour(const char *texName, const void *clut, unsigned int colors,
                                   unsigned int cpsm, void *out);
extern int ico_appearance_covers(const char *texName);
extern unsigned int ico_appearance_serial(void);

#endif

/* One mipmap level of a texture record, 0x24 bytes: the address, the buffer
 * width and the VRAM size, and a 13-entry short table indexed by the display
 * list priority (tex_initTM2's clear loops run j from 12 down to 0).  The CLUT
 * has a record of its own at 0xE4 and the image's mipmap levels an array at
 * 0x108; tex_initTM2 clears seven of them and they end at 0x204, below the
 * TIM2 picture header the record keeps at 0x208. */
typedef struct TexLevel { /* field names derived */
    void *addr;
    short dbw;
    short vramSize;
    short tbp[13];
    short pad22;
} TexLevel; /* derived name */

/* the texture's UV packet at 0xA8 of the texture record, three quadwords the
 * record hands the display list: the UNPACK of one quadword, the quadword
 * (the two scroll offsets tex_textureAnimation writes and tex_SetUVScroll
 * seeds, then z and w, written once as zero) and the MSCAL. */
typedef struct TexUV { /* field names derived */
    int vif[4];
    float uOfs;
    float vOfs;
    long long zw;
    int end[4];
} TexUV; /* derived name */

/* the record's own five-quadword GS packet at 0x58: the DIRECT head, TEX1_1
 * and TEST_1 as A+D writes, and the closing VIF codes */
typedef struct TexPkt { /* field names derived */
    DpkHead head;
    DpkRegAD tex1;
    DpkRegAD test;
    int end[4];
} TexPkt; /* derived name */

/* one level's transfer packet: the DIRECT head, then TRXPOS, TRXREG and
 * TRXDIR, the host-to-local transfer the level's image packet follows */
typedef struct TexLevelPkt { /* field names derived */
    DpkHead head;
    DpkRegAD trxpos;
    DpkRegAD trxreg;
    DpkRegAD trxdir;
} TexLevelPkt; /* derived name */

/* the TIM2 picture and mipmap headers (Tim2Picture, Tim2Mipmap) are in
 * Tim2.h */

struct TexData { /* field names derived */
    /* the trimmed name tex_GetTextureNo compares against, and behind it the
     * path the texture was loaded from, which tex_initTextureSub keeps so a
     * second read of the same name from a different path can be reported */
    char name[24];
    char file[64];
    TexPkt pkt; /* 0x58 */
    TexUV uv;   /* 0xA8 */
    /* the base of the per-level transfer packets tex_setRegisters allocates */
    TexLevelPkt *levelPkt;
    /* the TIM2 file image the record was built from */
    void *tim2;
    unsigned short levelNum; /* the mipmap level count */
    char padE2[2];
    TexLevel clut;
    TexLevel lv[7];
    char pad204[4];
    /* the TIM2 picture and mipmap headers tex_makeTexturePacket copies in;
     * tex_Tool rebuilds the three CLUT copies from the picture's clutSize */
    Tim2Picture pic; /* 0x208 */
    Tim2Mipmap mip;  /* 0x238 */
    /* the animation record, opening with the 0x40-byte ICO block copied
     * whole from the TIM2 header */
    TexExt ext;
};

/* one texture slot, 0x2E8 bytes: eight bytes the record follows. The code
 * passes the record itself around (the address of slot + 8). */
typedef struct TexEntry { /* field names derived */
    char head[8];
    TexData rec;
} TexEntry; /* derived name */

/* the row tex_Tool has selected, and the number of texture slots in use */
static int toolRow; /* derived name */

static int texCount; /* derived name */

typedef struct TexClutEnt { /* field names derived */
    int psm;
    int sizeDiv;
    int sizeMul;
} TexClutEnt; /* derived name */

/* the TIM2 mipmap header size by mipmap level count */
int mipmap_header_size[] = {0, 0, 32, 32, 32, 48, 48, 48};

/* one entry per TIM2 image type: the GS pixel storage mode and the two
   factors the buffer width and size arithmetic reads */
static TexClutEnt psmTable[] = {
    {0, 0, 0}, {2, 4, 4}, {1, 3, 2}, {0, 2, 2}, {20, 1, 1}, {19, 2, 1},
}; /* derived name */

/* one string per TIM2 image type, printed with %8s */
char *textype[] = {"NONE", "PSMCT16", "PSMCT24", "PSMCT32", "PSMT4", "PSMT8"};

/* one VRAM slot per display list priority: the texture and CLUT free-address
 * cursors and the texture id the slot last had programmed */
typedef struct VramPri { /* field names derived */
    short texAddr;
    short clutAddr;
    short lastTex;
} VramPri; /* derived name */

/* the VRAM slot per display list priority, the 200 texture slots, the head
 * TBP tex_LockHeadTBP holds per priority, and the working copy of the
 * selected texture's ICO block tex_Tool edits */
static VramPri vramPri[13]; /* derived name */

static TexEntry texTable[200]; /* derived name */

static int headTbp[14]; /* derived name */

static Tim2Ext toolExt; /* derived name */

/* The two VRAM bump allocators tex_AllocVramAuto dispatches to.  The limits
   are the texture and CLUT ends of the 16 KB VRAM window the priority table
   hands out. */
static inline int texAllocTexVram(int size) /* derived name */
{
    int pri = dl_GetPri();
    int ret;

    if (16000 <= vramPri[dl_GetPri()].texAddr + size) {
        tex_ResetVramPri(pri);
    }
    ret = vramPri[dl_GetPri()].texAddr;
    vramPri[dl_GetPri()].texAddr = ret + size;
    return ret;
}

static inline int texAllocClutVram(int size) /* derived name */
{
    int pri = dl_GetPri();
    int ret;

    if (16128 <= vramPri[dl_GetPri()].clutAddr + size) {
        tex_ResetVramPri(pri);
    }
    ret = vramPri[dl_GetPri()].clutAddr;
    vramPri[dl_GetPri()].clutAddr = ret + size;
    return ret;
}

int tex_AllocVramAuto(int kind, int size)
{
    int ret = -1;

    switch (kind) {
    case 0:
        ret = texAllocTexVram(size);
        break;
    case 1:
        ret = texAllocClutVram(size);
        break;
    }
    return ret;
}

/* as in GifPacket.h, which this TU does not include */
extern void gif_StartPacketPri(int pri);
/* as in GifPacket.h, which this TU does not include */
extern void gif_SetGsReg(long long reg, long long data);
/* as in GifPacket.h, which this TU does not include */
extern void gif_EndPacket(void);

/* "0" */

/* three qwords: a VIF DIRECT of two, the GIF A+D tag and the TEXFLUSH write
   that closes the upload; qword aligned because
   dl_OpenDma chains it into the display list as a DMA source */
static const unsigned int texFlushPacket[3][4] __attribute__((aligned(16))) = {
    /* derived name */
    {0, 0, 0, 0x50000002},
    {0x8001, 0x10000000, 0xE, 0},
    {1, 0, 0x3F, 0},
};

static int tex_loadImage(ICO_WORD addr, TexData *tex, int idx, short dbp, short dbw, short dpsm,
                         short dsax, short dsay, short w, short h);

#ifdef ICO_RD

static void texHostEnsure(TexData *t);

#endif

static int tex_loadImage_jun26(ICO_WORD addr, TexData *tex, int idx, short dbp, short dbw,
                               short dpsm, short dsax, short dsay, short w, short h)
{
    int size = 0;

    switch (dpsm) {
    case 0:  /* PSMCT32 */
    case 48: /* PSMZ32 */
        size = w * h >> 2;
        break;
    case 1:  /* PSMCT24 */
    case 49: /* PSMZ24 */
        size = w * h * 3 >> 4;
        break;
    case 2:  /* PSMCT16 */
    case 10: /* PSMCT16S */
    case 50: /* PSMZ16 */
    case 58: /* PSMZ16S */
        size = w * h >> 3;
        break;
    case 19: /* PSMT8 */
    case 27: /* PSMT8H */
        size = w * h >> 4;
        break;
    case 20: /* PSMT4 */
    case 36: /* PSMT4HL */
    case 44: /* PSMT4HH */
        size = w * h >> 5;
        break;
    default:
        /* "tex_loadImage:" + EUC-JP "the texture format cannot be told apart" + ".\n" */
        debug_StdPrintfDummy("tex_loadImage:判別できないテクスチャフォーマットです.\n");
        debug_assert("src/Texture.c", 562);
        __assert("src/Texture.c", 562, "0");
    }
    if (size > 0x20000) {
        /* "tex_loadImage:" + EUC-JP "the texture size is too large" + ".\n" */
        debug_StdPrintfDummy("tex_loadImage:テクスチャのサイズが大きすぎます.\n");
        debug_assert("src/Texture.c", 567);
        __assert("src/Texture.c", 567, "0");
    }
#ifdef ICO_RD
    /* PC port: no image transfer.  The texture cache decodes the
       record's images once, here at the first upload (a hit afterwards),
       and tex_setTexReg's TEX0 binds the cached texture through the
       resolver; the size is returned as on the PS2. */
    (void)addr;
    (void)idx;
    (void)dbp;
    (void)dbw;
    texHostEnsure(tex);
#else
    gif_StartPacketPri(dl_GetPri());
    gif_SetGsReg(0x50, ((long long)dbp << 32) | ((long long)dbw << 48) | ((long long)dpsm << 56));
    gif_EndPacket();
    dl_OpenDma(2, &tex->levelPkt[idx], 6);
    dl_CloseDma();
    dl_OpenDma(2, (void *)ICO_PHYS(addr), size + 3);
    dl_CloseDma();
    gif_StartPacketPri(dl_GetPri());
    gif_SetGsReg(0x3F, 1);
    gif_EndPacket();
#endif
    return size << 4;
}

/* the image's address is held as a pointer-wide word on the host */
static int tex_loadImage(ICO_WORD addr, TexData *tex, int idx, short dbp, short dbw, short dpsm,
                         short dsax, short dsay, short w, short h)
{
    if (ICO_JUN26) {
        return tex_loadImage_jun26(addr, tex, idx, dbp, dbw, dpsm, dsax, dsay, w, h);
    }
    int size = 0;

    switch (dpsm) {
    case 0:  /* PSMCT32 */
    case 48: /* PSMZ32 */
        size = w * h >> 2;
        break;
    case 1:  /* PSMCT24 */
    case 49: /* PSMZ24 */
        size = w * h * 3 >> 4;
        break;
    case 2:  /* PSMCT16 */
    case 10: /* PSMCT16S */
    case 50: /* PSMZ16 */
    case 58: /* PSMZ16S */
        size = w * h >> 3;
        break;
    case 19: /* PSMT8 */
    case 27: /* PSMT8H */
        size = w * h >> 4;
        break;
    case 20: /* PSMT4 */
    case 36: /* PSMT4HL */
    case 44: /* PSMT4HH */
        size = w * h >> 5;
        break;
    default:
        /* "tex_loadImage:" + EUC-JP "the texture format cannot be told apart" + ".\n" */
        debug_StdPrintfDummy("tex_loadImage:判別できないテクスチャフォーマットです.\n");
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(645, 611));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(645, 611), "0");
    }
    if (size > 0x20000) {
        /* "tex_loadImage:" + EUC-JP "the texture size is too large" + ".\n" */
        debug_StdPrintfDummy("tex_loadImage:テクスチャのサイズが大きすぎます.\n");
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(650, 616));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(650, 616), "0");
    }
#ifdef ICO_RD
    /* PC port: no image transfer.  The texture cache decodes the
       record's images once, here at the first upload (a hit afterwards),
       and tex_setTexReg's TEX0 binds the cached texture through the
       resolver; the size is returned as on the PS2. */
    (void)addr;
    (void)idx;
    (void)dbp;
    (void)dbw;
    texHostEnsure(tex);
#else
    gif_StartPacketPri(dl_GetPri());
    gif_SetGsReg(0x50, ((long long)dbp << 32) | ((long long)dbw << 48) | ((long long)dpsm << 56));
    gif_EndPacket();
    dl_OpenDma(2, &tex->levelPkt[idx], 5);
    dl_CloseDma();
    dl_OpenDma(2, (void *)ICO_PHYS(addr), size + 3);
    dl_CloseDma();
    dl_OpenDma(2, texFlushPacket, 3);
    dl_CloseDma();
#endif
    return size << 4;
}

/* the exponent of the smallest power of two at least size, -1 past 1024,
 * which tex_setTexReg inline */
static inline int getTWTH(int size) /* derived name */
{
    int ret = -1;
    int i;
    for (i = 0; i < 11; i++) {
        if ((1 << i) >= size) {
            ret = i;
            break;
        }
    }
    return ret;
}

#ifdef ICO_RD
/* ===================================================================== *
 * PC port: the textures on rd (docs/port/GS.md, "Textures").
 *
 * The VRAM bump allocator keeps running as bookkeeping (tex_AllocVramAuto,
 * the TBPs tex_setTexReg writes, tex_GetVramFreeAddress), but no texel
 * reaches a VRAM: the record's images are decoded once into rd_tex's cache
 * (port/render/rd_tex.h), keyed on (table index, content generation,
 * RDTEX_TEXA_REPLAY).  The generation is a per-slot load serial times 8
 * plus the level drawn (TexExt.level); a CLUT scroll that changes the CLUT
 * bumps the serial, so only that texture is re-expanded.
 *
 * tex_setTexReg writes TEX1 and TEST (the record's own packet, a DMA
 * reference on the PS2) and TEX0 into one packet for GifPacket.c's decoder,
 * and notes (list, TEX0) -> texture here.  The decoder asks
 * texHostResolve for the texture of a TEX0; TBPs are allocated per list, so
 * the TEX0 is looked up in the list's own notes first.
 *
 * The UV scroll (t->uv) stays a VU1 packet: the PS2 applies it in the mesh
 * microprograms only, never to GIF sprites, so it is not rd_uv_offset (which
 * offsets screen primitives); the mesh path reads it from the record.
 * ===================================================================== */
#define TEX_HOST_BINDS 16
/* TEX0 without TCC, TFX, CSM, CSA and CLD: the fields that say where and
   what the texels are */
#define TEX_HOST_KEY(tex0) ((tex0) & (((1ULL << 34) - 1) | (((1ULL << 18) - 1) << 37))) /* port */

typedef struct TexHostBind { /* port */
    unsigned long long key;
    int id; /* the table index */
    int used;
} TexHostBind;

static struct { /* port */
    unsigned int serial[200];
    unsigned int nextSerial;
    TexHostBind bind[13][TEX_HOST_BINDS];
    int bindNext[13];
    unsigned int unknownTbp[16];
    int unknownN;
    int failOnce;
    unsigned char clutSnap[1024];
    int packOn; /* the pack or the dump in force last frame (-1 before the first) */
    unsigned int appearanceSerial; /* ico_appearance_serial() last frame */
} texHost = {.packOn = -1};

/* PC port: a save state's load (port/game/state_host.c).  The restored
   texHost holds the saving run's serials, which may name entries the
   texture cache of this run made for other pictures: before the restore
   the load reads the live counter, after it every loaded texture gets a new
   serial above both, so each is decoded again at its next use. */
unsigned int tex_HostNextSerial(void)
{
    return texHost.nextSerial;
}

void tex_HostReserialAll(unsigned int liveNext)
{
    int i;

    if (texHost.nextSerial < liveNext) {
        texHost.nextSerial = liveNext;
    }
    for (i = 0; i < 200; i++) {
        if (texHost.serial[i] != 0) {
            texHost.serial[i] = ++texHost.nextSerial;
        }
    }
    texHost.packOn = -1;
}

/* PC port: the whole record above is the host's (serials, the cache's
   bindings, the CLUT snapshot, the pack state), which two runs of the same
   play hold differently after a load (a save state's hash leaves it out,
   port/game/state_host.c dev_hash); its bytes in *bytes */
void *tex_HostStateBlock(size_t *bytes)
{
    *bytes = sizeof texHost;
    return &texHost;
}

/* PC port: texture packs.  The texture just decoded for (id, gen) as
   texpack_name.h's source (every level of the TIM2, the CLUT in CSM1
   order), so the pack's replacement under the first of its candidate
   names is queued for the loader (texpack_pump installs it), and with
   [video] dump_textures the level as drawn is written under its names.
   Only with a pack indexed and the option on, or the dump on. */
static void texHostPack(int id, TexData *t, int lv, unsigned int gen, const RdTexImage *im)
{
    static TexpackName names[TEXPACK_MAX_CANDIDATES];
    const RdSettings *rs = rd_get_settings();
    TexpackSource src;
    int pack;
    int n;
    int k;
    int full;

    pack = rs->texturePack && texpack_count() > 0;
    if (!pack && !rs->dumpTextures) {
        return;
    }
    memset(&src, 0, sizeof(src));
    src.psm = im->psm;
    for (k = 0; k < t->levelNum && k < TEXPACK_MAX_LEVELS; k++) {
        int tw = getTWTH(t->pic.imageWidth) - k;
        int th = getTWTH(t->pic.imageHeight) - k;

        if (t->lv[k].addr == 0 || tw < 0 || th < 0 || (t->pic.imageWidth >> k) == 0 ||
            (t->pic.imageHeight >> k) == 0) {
            break;
        }
        src.lv[k].tw = (unsigned char)tw;
        src.lv[k].th = (unsigned char)th;
        src.lv[k].w = (unsigned int)(t->pic.imageWidth >> k);
        src.lv[k].h = (unsigned int)(t->pic.imageHeight >> k);
        src.lv[k].tbw = (unsigned int)t->lv[k].dbw;
        src.lv[k].pixels = (char *)t->lv[k].addr + 32;
    }
    src.levels = (unsigned int)k;
    if (lv >= k) {
        return;
    }
    if (im->clut != 0) {
        /* a CLUT shorter than the format's (clutColors in the TIM2) has no
           PCSX2 name: the GS reads the full 16 or 256 entries */
        full = t->pic.imageType == 4 ? 16 : 256;
        if ((int)im->clutColors != full) {
            return;
        }
        src.cpsm = im->cpsm;
        src.clutColors = im->clutColors;
        src.clut = im->clut;
    }
    if (rs->dumpTextures) {
        texpack_dump(&src, (unsigned int)lv, im);
    }
    if (!pack) {
        return;
    }
    n = texpack_candidates(&src, (unsigned int)lv, names, TEXPACK_MAX_CANDIDATES);
    for (k = 0; k < n; k++) {
        int e = texpack_lookup(&names[k]);

        if (e >= 0) {
            texpack_request(e, (unsigned int)id, gen, RDTEX_TEXA_REPLAY, im->padW, im->padH);
            return;
        }
    }
}

/* the rd texture of table entry id at its current generation, decoded on
   a miss */
static RdTex texHostTexture(int id)
{
    TexData *t;
    RdTexImage im;
    RdTexImage draw;
    unsigned char clut2[1024];
    RdTexSampler smp;
    RdTexImage ims[7];
    RdTex r;
    unsigned int gen;
    unsigned int mmin;
    unsigned int tex1Lod;
    int lv;
    int tw;
    int th;
    int mips;
    int k;

    if (id < 0 || id >= texCount) {
        return (RdTex){0};
    }
    t = &texTable[id].rec;
    /* a freed slot (tex_FreeTexture) keeps its freed level addresses: a
       stale bind of another list must not decode them */
    if (t->tim2 == 0 || t->ext.used == 0 || t->pic.imageType < 1 || t->pic.imageType > 5) {
        return (RdTex){0};
    }
    if (texHost.serial[id] == 0) {
        texHost.serial[id] = ++texHost.nextSerial;
    }
    lv = t->ext.level;
    if (lv >= t->levelNum || lv >= 7) {
        lv = 0;
    }
    /* a TEX1 that asks for mipmapping (MMIN 2..5, MXL above 0) samples the
       TIM2's own levels after the drawn one at the GS's level by distance,
       so they are decoded too; the top bit of the generation keeps the two
       kinds of entry apart, so a TEX1 that changes its mind
       (tex_RemakeRegistersSampleMin) decodes the texture again */
    tex1Lod = rd_tex1_lod((unsigned long long)t->pkt.tex1.data);
    mips = 1;
    if (rd_tex1_mipmapped(tex1Lod)) {
        mips = t->levelNum - lv;
        if (mips > 7 - lv) {
            mips = 7 - lv;
        }
        if (mips < 1) {
            mips = 1;
        }
    }
    gen = texHost.serial[id] * 8 + (unsigned int)lv;
    if (mips > 1) {
        gen |= 0x80000000u;
    }
    r = rdtex_find((unsigned int)id, gen, RDTEX_TEXA_REPLAY);
    if (r.id != 0) {
        return r;
    }
    memset(&im, 0, sizeof(im));
    im.w = t->pic.imageWidth >> lv;
    im.h = t->pic.imageHeight >> lv;
    tw = getTWTH(t->pic.imageWidth) - lv;
    th = getTWTH(t->pic.imageHeight) - lv;
    im.padW = tw >= 0 && (1u << tw) >= im.w ? 1u << tw : im.w;
    im.padH = th >= 0 && (1u << th) >= im.h ? 1u << th : im.h;
    im.psm = (unsigned int)psmTable[t->pic.imageType].psm;
    im.pixels = t->lv[lv].addr != 0 ? (char *)t->lv[lv].addr + 32 : 0;
    if (t->pic.imageType == 4 || t->pic.imageType == 5) {
        /* tex_makeTexturePacket left the CLUT in CSM1 order */
        im.cpsm = (unsigned int)psmTable[t->pic.clutType & 0x3F].psm;
        im.clutColors = t->pic.imageType == 4 ? 16 : 256;
        if (t->pic.clutColors != 0 && t->pic.clutColors < im.clutColors) {
            im.clutColors = t->pic.clutColors;
        }
        im.clutLinear = 0;
        im.clut = t->clut.addr != 0 ? (char *)t->clut.addr + 32 : 0;
    }
    /* TEX1 as the record's packet holds it; the ICO block has no wrap
       mode, CLAMP stays with the material or the raw writes */
    mmin = (unsigned int)((t->pkt.tex1.data >> 6) & 7);
    smp.mag = (t->pkt.tex1.data >> 5) & 1 ? RD_FILTER_LINEAR : RD_FILTER_NEAREST;
    smp.min = mmin == 1 || mmin == 4 || mmin == 5 ? RD_FILTER_LINEAR : RD_FILTER_NEAREST;
    smp.wrapS = RD_WRAP_REPEAT;
    smp.wrapT = RD_WRAP_REPEAT;
    smp.tex1Lod = tex1Lod;
    /* the characters' colours decode from a recoloured copy of the
       CLUT (appearance.h); rdtex_store decodes before it returns or
       queues the decode with a copy of the bytes (rd_tex.c store,
       rd_tex_decode.h), so the copy on the stack is enough.
       t->clut.addr is never written (texHostClutCheck and the
       CLUT scroll compare it), and texHostPack names and dumps the
       original */
    draw = im;
    if (im.clut != 0 && ico_appearance_recolour(t->name, im.clut, im.clutColors, im.cpsm, clut2)) {
        draw.clut = clut2;
    }
    if (mips > 1) {
        /* the further levels: each half the one before, the same CLUT */
        ims[0] = draw;
        for (k = 1; k < mips; k++) {
            if (t->lv[lv + k].addr == 0 || (t->pic.imageWidth >> (lv + k)) == 0 ||
                (t->pic.imageHeight >> (lv + k)) == 0) {
                break;
            }
            ims[k] = draw;
            ims[k].w = (unsigned int)(t->pic.imageWidth >> (lv + k));
            ims[k].h = (unsigned int)(t->pic.imageHeight >> (lv + k));
            ims[k].pixels = (char *)t->lv[lv + k].addr + 32;
        }
        r = rdtex_store_levels((unsigned int)id, gen, RDTEX_TEXA_REPLAY, ims, (unsigned int)k, &smp,
                               t->name);
    } else {
        r = rdtex_store((unsigned int)id, gen, RDTEX_TEXA_REPLAY, &draw, &smp, t->name);
    }
    if (r.id != 0) {
        RdTex now;

        texHostPack(id, t, lv, gen, &im);
        /* a replacement from the pack's RAM cache is in place already:
           this draw samples it */
        now = rdtex_find((unsigned int)id, gen, RDTEX_TEXA_REPLAY);
        if (now.id != 0) {
            r = now;
        }
    }
    if (r.id == 0 && !texHost.failOnce) {
        texHost.failOnce = 1;
        fprintf(stderr,
                "tex: texture %d '%s' (type %d, CLUT type 0x%x, %dx%d) could not be decoded; "
                "its draws get the placeholder (reported once)\n",
                id, t->name, t->pic.imageType, t->pic.clutType, t->pic.imageWidth,
                t->pic.imageHeight);
    }
    return r;
}

/* tests and tools: the rd texture id of table entry idx (0 when it has
   none) */
unsigned int tex_HostTextureId(int idx)
{
    return texHostTexture(idx).id;
}

static void texHostEnsure(TexData *t)
{
    texHostTexture((int)((TexEntry *)((char *)t - __builtin_offsetof(TexEntry, rec)) - texTable));
}

/* tex_setTexReg wrote tex0 for the texture t into list pri */
static void texHostBind(int pri, unsigned long long tex0, TexData *t)
{
    unsigned long long key = TEX_HOST_KEY(tex0);
    TexHostBind *b;
    int i;

    if (pri < 0 || pri >= 13) {
        return;
    }
    b = texHost.bind[pri];
    for (i = 0; i < TEX_HOST_BINDS; i++) {
        if (b[i].used && b[i].key == key) {
            break;
        }
    }
    if (i == TEX_HOST_BINDS) {
        i = texHost.bindNext[pri];
        texHost.bindNext[pri] = (i + 1) % TEX_HOST_BINDS;
    }
    b[i].key = key;
    b[i].used = 1;
    b[i].id = (int)((TexEntry *)((char *)t - __builtin_offsetof(TexEntry, rec)) - texTable);
}

static RdTex texHostLookup(const TexHostBind *b, unsigned long long key)
{
    int i;

    for (i = 0; i < TEX_HOST_BINDS; i++) {
        if (b[i].used && b[i].key == key) {
            return texHostTexture(b[i].id);
        }
    }
    return (RdTex){0};
}

/* GifPacket.c's decoder: the texture a TEX0 means in list `list` */
static RdTex texHostResolve(unsigned long long tex0, int list)
{
    unsigned long long key = TEX_HOST_KEY(tex0);
    unsigned int tbp = (unsigned int)(tex0 & 0x3FFF);
    RdTex r = {0};
    int l;
    int i;

    if (list >= 0 && list < 13) {
        r = texHostLookup(texHost.bind[list], key);
    }
    /* a list that never wrote TEX0 inherits another list's */
    for (l = 0; r.id == 0 && l < 13; l++) {
        if (l != list) {
            r = texHostLookup(texHost.bind[l], key);
        }
    }
    if (r.id != 0) {
        return r;
    }
    switch (tbp) {
    case 0x0000:
    case 0x0800:
    case 0x2800:
    case 0x2840:
    case 0x2C00:
    case 0x3000:
    case 0x3F00:
        return r; /* the named render targets (GifPacket.c) */
    }
    for (i = 0; i < texHost.unknownN; i++) {
        if (texHost.unknownTbp[i] == tbp) {
            return r;
        }
    }
    if (texHost.unknownN < 16) {
        texHost.unknownTbp[texHost.unknownN++] = tbp;
        fprintf(stderr,
                "tex: TEX0 0x%llx (TBP 0x%x, list %d) is no texture the cache bound: drawn with "
                "the placeholder (reported once per TBP)\n",
                tex0, tbp, list);
    }
    return r;
}

/* a CLUT scroll may have changed the CLUT: bump the texture's generation
   when it did */
static void texHostClutSnap(TexData *t)
{
    if (t->clut.addr != 0 && t->pic.clutSize <= sizeof(texHost.clutSnap)) {
        memcpy(texHost.clutSnap, (char *)t->clut.addr + 0x20, t->pic.clutSize);
    }
}

static void texHostClutCheck(int id, TexData *t)
{
    if (t->clut.addr != 0 && t->pic.clutSize <= sizeof(texHost.clutSnap) &&
        memcmp(texHost.clutSnap, (char *)t->clut.addr + 0x20, t->pic.clutSize) != 0) {
        texHost.serial[id] = ++texHost.nextSerial;
    }
}

/* A load into slot no (tex_initTextureSub).  tex_Init hands the next
   stage the slots of the stage before, which nothing frees
   (tex_FreeTexture is the subtitles' alone), so the slot may still hold
   the old stage's picture in the cache.  A new generation of the same
   size and format would be re-expanded into the same rd texture
   (rd_tex.h "update", right for a CLUT scroll), and every frame recorded
   before the load that is replayed after it (a later present of the
   tick, a picture for a bug report) would draw the old stage with the
   next stage's texels (issue 174: the walls of the room changing before
   the fade).  The old picture leaves the cache as tex_FreeTexture's does
   instead: its rd texture lives on for the frames that drew it
   (rdtex_drop: destroyed two frame ticks later) and the new picture gets
   a texture of its own.  Counted for the log line in tex_ResetVram.
   Kept out of texHost, whose bytes a save state holds. */
static unsigned int texHostReloads; /* port: slots reloaded since the last line */

static unsigned int texHostReloadLines; /* port: the lines written */

static void texHostSlotReload(int no)
{
    if (texHost.serial[no] != 0 && rdtex_sampler((unsigned int)no, RDTEX_TEXA_REPLAY) != NULL) {
        rdtex_drop((unsigned int)no);
        texHostReloads++;
    }
}

/* once a frame: the slots reloaded since the last frame, first 8 then
   every 100th */
static void texHostReloadLog(void)
{
    if (texHostReloads == 0) {
        return;
    }
    texHostReloadLines++;
    if (texHostReloadLines <= 8 || texHostReloadLines % 100 == 0) {
        fprintf(stderr,
                "tex: %u textures loaded into slots that held another picture (a stage "
                "change): each got a new texture, the old ones kept for the pictures already "
                "drawn with them until two frames later%s\n",
                texHostReloads,
                texHostReloadLines == 8 ? " (8 of these so far; from here every 100th is written)"
                                        : "");
    }
    texHostReloads = 0;
}

#endif /* ICO_RD */
/* The GS A+D writer, a macro: the packet cursor is bumped before the
 * register value is computed. */
#define setGsReg(reg, val) /* derived name */                                                      \
    {                                                                                              \
        *PacketBufferStruct.ptr.d++ = (val);                                                       \
        *PacketBufferStruct.ptr.d++ = (reg);                                                       \
    }
/* the record carries seven mipmap levels, so a level index is clamped to the
 * last one before it indexes lv[] */
#define TEXLV(n) ((n) < 7 ? (n) : 6) /* derived name */
/* The PATH1 packet open and close, macros with the statements of
 * GifPacket.c's gif_StartPacketPath1 and gif_EndPacketPath1 (no open flag):
 * this build's tex_setTexReg sends its registers through VU1 in a packet of
 * its own. */
#define gifStartPacketPath1(c) /* derived name */                                                  \
    {                                                                                              \
        (c) = PacketBufferStruct.ptr.c;                                                            \
        PacketBufferStruct.gif.c = 0;                                                              \
        PacketBufferStruct.end.c = 0;                                                              \
        PacketBufferStruct.dma.c = (c);                                                            \
        PacketBufferStruct.tail.c = (c);                                                           \
        PacketBufferStruct.ptr.c = ((c) + 8);                                                      \
        *(unsigned int *)((c) + 8) = 0x11000000;                                                   \
        PacketBufferStruct.gif.c = ((c) + 0xC);                                                    \
        PacketBufferStruct.end.c = ((c) + 0x10);                                                   \
        PacketBufferStruct.ptr.c = ((c) + 0x18);                                                   \
        ((GifPkWord *)((c) + 0x18))->d = 0xE;                                                      \
        PacketBufferStruct.ptr.c = ((c) + 0x20);                                                   \
    }
#define gifEndPacketPath1(p, q) /* derived name */                                                 \
    {                                                                                              \
        ((GifPkWord *)PacketBufferStruct.end.c)->d =                                               \
            (unsigned int)(((unsigned int)(PacketBufferStruct.ptr.c - PacketBufferStruct.end.c) >> \
                            4) -                                                                   \
                           1) |                                                                    \
            0x1000000000008000LL;                                                                  \
        ((GifPkWord *)PacketBufferStruct.gif.c)->w[0] =                                            \
            (((unsigned int)(PacketBufferStruct.ptr.c - PacketBufferStruct.gif.c) >> 4) << 16) |   \
            0x6C008000;                                                                            \
        (p) = PacketBufferStruct.ptr.c;                                                            \
        ((GifPkWord *)(p))->w[0] = 0x15000000;                                                     \
        (p) += 4;                                                                                  \
        PacketBufferStruct.ptr.d = (unsigned long long *)(p);                                      \
        ((GifPkWord *)(p))->w[0] = 0;                                                              \
        PacketBufferStruct.ptr.c = (p) + 4;                                                        \
        ((GifPkWord *)((p) + 4))->w[0] = 0;                                                        \
        PacketBufferStruct.ptr.c = (p) + 8;                                                        \
        ((GifPkWord *)((p) + 8))->w[0] = 0;                                                        \
        PacketBufferStruct.ptr.c = (p) + 0xC;                                                      \
        ((GifPkWord *)PacketBufferStruct.tail.c)->d =                                              \
            (unsigned int)((((unsigned int)(PacketBufferStruct.ptr.c -                             \
                                            PacketBufferStruct.tail.c) >>                          \
                             4) -                                                                  \
                            1) |                                                                   \
                           0x10000000);                                                            \
        (q) = PacketBufferStruct.ptr.c;                                                            \
        PacketBufferStruct.tail.c = (q);                                                           \
        ((GifPkWord *)(q))->d = 0x60000000;                                                        \
        PacketBufferStruct.ptr.c = (q) + 8;                                                        \
        ((GifPkWord *)((q) + 8))->w[0] = 0;                                                        \
        PacketBufferStruct.ptr.c = (q) + 0xC;                                                      \
        ((GifPkWord *)((q) + 8))->w[1] = 0;                                                        \
        PacketBufferStruct.ptr.c = (q) + 0x10;                                                     \
        dl_OpenDma(5, PacketBufferStruct.dma.c, 0);                                                \
        dl_CloseDma();                                                                             \
    }

static void tex_setTexReg_jun26(Tim2Picture *pic, TexData *t, int levels, int lv, int clut)
{
    unsigned int tfx = 0;
    char *c;
    char *p;
    char *q;

    if (t->ext.animated != 0) {
        tfx = t->ext.file.texFnc;
    }
#ifdef ICO_RD
    /* PC port: the PATH1 packet opened through GifPacket.c, whose start
       marks where the decoder reads the A+D pairs written below (the
       macro's statements alone leave TEX1, TEST and TEX0 undecoded, and
       the 2001 demo's menu sprites then sampled the texture bound before) */
    extern void gif_StartPacketPriPath1(int pri); /* GifPacket.h, not included */

    (void)c;
    gif_StartPacketPriPath1(dl_GetPri());
#else
    gifStartPacketPath1(c);
#endif
#ifdef ICO_RD
    /* the record's TEX1 and TEST, which the PS2 chains just before
       this packet by reference (tex_transRegister) */
    setGsReg(t->pkt.tex1.addr, t->pkt.tex1.data);
    setGsReg(t->pkt.test.addr, t->pkt.test.data);
#endif
    switch (clut) {
    case 0:
        setGsReg(6, (long long)t->lv[TEXLV(lv)].tbp[dl_GetPri()] |
                        ((long long)t->lv[TEXLV(lv)].dbw << 14) |
                        ((long long)psmTable[pic->imageType].psm << 20) |
                        ((long long)(getTWTH(pic->imageWidth) - lv) << 26) |
                        ((long long)(getTWTH(pic->imageHeight) - lv) << 30) | ((long long)1 << 34) |
                        ((long long)tfx << 35));
        break;
    case 1:
        setGsReg(6, (long long)t->lv[TEXLV(lv)].tbp[dl_GetPri()] |
                        ((long long)t->lv[TEXLV(lv)].dbw << 14) |
                        ((long long)psmTable[pic->imageType].psm << 20) |
                        ((long long)(getTWTH(pic->imageWidth) - lv) << 26) |
                        ((long long)(getTWTH(pic->imageHeight) - lv) << 30) | ((long long)1 << 34) |
                        ((long long)tfx << 35) | ((long long)t->clut.tbp[dl_GetPri()] << 37) |
                        ((long long)psmTable[pic->clutType & 0x3F].psm << 51) |
                        ((long long)2 << 61));
        break;
    default:
        /* EUC-JP: "a texture type that is neither DIRECT nor CLUT was specified" + ".\n" */
        debug_StdPrintfDummy("DIRECTでもCLUTでもないテクスチャタイプが指定されました.\n");
        debug_assert("src/Texture.c", 693);
        __assert("src/Texture.c", 693, "0");
        break;
    }
#ifdef ICO_RD
    /* the TEX0 just written; the cache samples one level, so MIPTBP1/2 are
       not written */
    texHostBind(dl_GetPri(), (unsigned long long)PacketBufferStruct.ptr.d[-2], t);
#else
    if (2 <= levels) {
        setGsReg(0x34, (long long)t->lv[TEXLV(lv + 1)].tbp[dl_GetPri()] |
                           ((long long)t->lv[TEXLV(lv + 1)].dbw << 14) |
                           ((long long)t->lv[TEXLV(lv + 2)].tbp[dl_GetPri()] << 20) |
                           ((long long)t->lv[TEXLV(lv + 2)].dbw << 34) |
                           ((long long)t->lv[TEXLV(lv + 3)].tbp[dl_GetPri()] << 40) |
                           ((long long)t->lv[TEXLV(lv + 3)].dbw << 54));
    }
    if (5 <= levels) {
        setGsReg(0x36, (long long)t->lv[TEXLV(lv + 4)].tbp[dl_GetPri()] |
                           ((long long)t->lv[TEXLV(lv + 4)].dbw << 14) |
                           ((long long)t->lv[TEXLV(lv + 5)].tbp[dl_GetPri()] << 20) |
                           ((long long)t->lv[TEXLV(lv + 5)].dbw << 34) |
                           ((long long)t->lv[TEXLV(lv + 6)].tbp[dl_GetPri()] << 40) |
                           ((long long)t->lv[TEXLV(lv + 6)].dbw << 54));
    }
#endif
    gif_EndPacket();
}

static void tex_setTexReg(Tim2Picture *pic, TexData *t, int levels, int lv, int clut)
{
    if (ICO_JUN26) {
        tex_setTexReg_jun26(pic, t, levels, lv, clut);
        return;
    }
    unsigned int tfx = 0;

    if (t->ext.animated != 0) {
        tfx = t->ext.file.texFnc;
    }
    gif_StartPacketPri(dl_GetPri());
#ifdef ICO_RD
    /* the record's TEX1 and TEST, which the PS2 chains just before
       this packet by reference (tex_transRegister) */
    setGsReg(t->pkt.tex1.addr, t->pkt.tex1.data);
    setGsReg(t->pkt.test.addr, t->pkt.test.data);
#endif
    switch (clut) {
    case 0:
        setGsReg(6, (long long)t->lv[TEXLV(lv)].tbp[dl_GetPri()] |
                        ((long long)t->lv[TEXLV(lv)].dbw << 14) |
                        ((long long)psmTable[pic->imageType].psm << 20) |
                        ((long long)(getTWTH(pic->imageWidth) - lv) << 26) |
                        ((long long)(getTWTH(pic->imageHeight) - lv) << 30) | ((long long)1 << 34) |
                        ((long long)tfx << 35));
        break;
    case 1:
        setGsReg(6, (long long)t->lv[TEXLV(lv)].tbp[dl_GetPri()] |
                        ((long long)t->lv[TEXLV(lv)].dbw << 14) |
                        ((long long)psmTable[pic->imageType].psm << 20) |
                        ((long long)(getTWTH(pic->imageWidth) - lv) << 26) |
                        ((long long)(getTWTH(pic->imageHeight) - lv) << 30) | ((long long)1 << 34) |
                        ((long long)tfx << 35) | ((long long)t->clut.tbp[dl_GetPri()] << 37) |
                        ((long long)psmTable[pic->clutType & 0x3F].psm << 51) |
                        ((long long)2 << 61));
        break;
    default:
        /* EUC-JP: "a texture type that is neither DIRECT nor CLUT was specified" + ".\n" */
        debug_StdPrintfDummy("DIRECTでもCLUTでもないテクスチャタイプが指定されました.\n");
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(788, 738));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(788, 738), "0");
        break;
    }
#ifdef ICO_RD
    /* the TEX0 just written; the cache samples one level, so MIPTBP1/2 are
       not written */
    texHostBind(dl_GetPri(), (unsigned long long)PacketBufferStruct.ptr.d[-2], t);
#else
    if (2 <= levels) {
        setGsReg(0x34, (long long)t->lv[TEXLV(lv + 1)].tbp[dl_GetPri()] |
                           ((long long)t->lv[TEXLV(lv + 1)].dbw << 14) |
                           ((long long)t->lv[TEXLV(lv + 2)].tbp[dl_GetPri()] << 20) |
                           ((long long)t->lv[TEXLV(lv + 2)].dbw << 34) |
                           ((long long)t->lv[TEXLV(lv + 3)].tbp[dl_GetPri()] << 40) |
                           ((long long)t->lv[TEXLV(lv + 3)].dbw << 54));
    }
    if (5 <= levels) {
        setGsReg(0x36, (long long)t->lv[TEXLV(lv + 4)].tbp[dl_GetPri()] |
                           ((long long)t->lv[TEXLV(lv + 4)].dbw << 14) |
                           ((long long)t->lv[TEXLV(lv + 5)].tbp[dl_GetPri()] << 20) |
                           ((long long)t->lv[TEXLV(lv + 5)].dbw << 34) |
                           ((long long)t->lv[TEXLV(lv + 6)].tbp[dl_GetPri()] << 40) |
                           ((long long)t->lv[TEXLV(lv + 6)].dbw << 54));
    }
#endif
    gif_EndPacket();
}

/* Claim one VRAM buffer per level for the current display list priority. */
static inline void texAllocVram(TexData *t, int levels, int lv) /* derived name */
{
    int i;

    t->clut.tbp[dl_GetPri()] = tex_AllocVramAuto(1, t->clut.vramSize);
    for (i = lv; i < levels - lv; i++) {
        t->lv[i].tbp[dl_GetPri()] = tex_AllocVramAuto(0, t->lv[i].vramSize);
    }
}

/* The level upload, inlined at both call sites; its parameters are ints,
 * narrowed to tex_loadImage's shorts at the call. */
static inline int texLoadLevel(void *addr, TexData *t, int n, int dbp, int dbw, int dpsm, int w,
                               int h) /* derived name */
{
    return tex_loadImage((ICO_WORD)addr, t, n, dbp, dbw, dpsm, 0, 0, w, h);
}

static int tex_transVramClutTex(Tim2Picture *pic, TexData *t, int levels, int lv)
{
    int total;
    int n;
    int i;
    short w = 16, h = 16;

    texAllocVram(t, levels, lv);
    if (pic->clutColors == 16) {
        w = 8;
        h = 2;
    }
    total = texLoadLevel(t->clut.addr, t, levels - lv, t->clut.tbp[dl_GetPri()], t->clut.dbw,
                         psmTable[pic->clutType & 0x3F].psm, w, h);
    for (i = lv; i < levels - lv; i++) {
        n = texLoadLevel(t->lv[i].addr, t, i, t->lv[i].tbp[dl_GetPri()], t->lv[i].dbw,
                         psmTable[pic->imageType].psm, pic->imageWidth >> i, pic->imageHeight >> i);
        total += n;
    }
    return total;
}

/* the same claim loop as texAllocVram's tail without the CLUT */
static inline void texAllocLevels(TexData *t, int levels, int lv) /* derived name */
{
    int i;

    for (i = lv; i < levels - lv; i++) {
        t->lv[i].tbp[dl_GetPri()] = tex_AllocVramAuto(0, t->lv[i].vramSize);
    }
}

static int tex_transVramDirectTex(Tim2Picture *pic, TexData *t, int levels, int lv)
{
    int total = 0;
    int n;
    int i;

    texAllocLevels(t, levels, lv);
    for (i = lv; i < levels - lv; i++) {
        n = texLoadLevel(t->lv[i].addr, t, i, t->lv[i].tbp[dl_GetPri()], t->lv[i].dbw,
                         psmTable[pic->imageType].psm, pic->imageWidth >> i, pic->imageHeight >> i);
        total += n;
    }
    return total;
}

static void tex_transRegister(TexData *t)
{
#ifdef ICO_RD
    /* written into tex_setTexReg's packet, which follows */
    (void)t;
#else
    dl_OpenDma(2, &t->pkt, 5);
    dl_CloseDma();
#endif
}

static int tex_transTM2_jun26(Tim2Picture *pic, TexData *t, int id, int pri)
{
    int ret = 0;
    int levels = t->levelNum;

    if (8 <= levels) {
        /* "tex_transTM2:" + EUC-JP "there are too many mipmap textures" + ".\n" */
        debug_StdPrintfDummy("tex_transTM2:ミップマップテクスチャの枚数が多すぎます.\n");
        debug_assert("src/Texture.c", 790);
        __assert("src/Texture.c", 790, "FALSE");
    }
    dl_SetDLPriority(pri);
    switch (pic->imageType) {
    case 1:
    case 2:
    case 3:
        if (texTable[id].rec.ext.transDone[pri] == 0) {
            ret = tex_transVramDirectTex(pic, t, levels, texTable[id].rec.ext.level);
        }
        if (vramPri[dl_GetPri()].lastTex != id) {
            tex_transRegister(t);
            tex_setTexReg(pic, t, levels, texTable[id].rec.ext.level, 0);
            vramPri[dl_GetPri()].lastTex = id;
            texregs++;
        }
        break;
    case 4:
    case 5:
        if (texTable[id].rec.ext.transDone[pri] == 0) {
            ret = tex_transVramClutTex(pic, t, levels, texTable[id].rec.ext.level);
        }
        if (vramPri[dl_GetPri()].lastTex != id) {
            tex_transRegister(t);
            tex_setTexReg(pic, t, levels, texTable[id].rec.ext.level, 1);
            vramPri[dl_GetPri()].lastTex = id;
            texregs++;
        }
        break;
    default:
        /* EUC-JP "the texture is corrupt" + ".\"%s\"I:%d C:%d iadr:%p cadr:%p hadr:%p\n" */
        debug_StdPrintfDummy("テクスチャが壊れています.\"%s\"I:%d C:%d iadr:%p cadr:%p hadr:%p\n",
                             t, pic->imageType, pic->clutType, t->lv[0].addr, t->clut.addr, t);
        debug_assert("src/Texture.c", 821);
        __assert("src/Texture.c", 821, "FALSE");
        break;
    }
    texTable[id].rec.ext.transDone[pri] = 1;
    return ret;
}

/* "FALSE" */

static int tex_transTM2(Tim2Picture *pic, TexData *t, int id, int pri)
{
    if (ICO_JUN26) {
        return tex_transTM2_jun26(pic, t, id, pri);
    }
    int ret = 0;
    int levels = t->levelNum - texTable[id].rec.ext.level;

    if (8 <= levels) {
        /* "tex_transTM2:" + EUC-JP "there are too many mipmap textures" + ".\n" */
        debug_StdPrintfDummy("tex_transTM2:ミップマップテクスチャの枚数が多すぎます.\n");
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(886, 835));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(886, 835), "FALSE");
    }
    dl_SetDLPriority(pri);
    switch (pic->imageType) {
    case 1:
    case 2:
    case 3:
        if (texTable[id].rec.ext.transDone[pri] == 0) {
            ret = tex_transVramDirectTex(pic, t, levels, texTable[id].rec.ext.level);
        }
        if (vramPri[dl_GetPri()].lastTex != id) {
            tex_transRegister(t);
            tex_setTexReg(pic, t, levels, texTable[id].rec.ext.level, 0);
            vramPri[dl_GetPri()].lastTex = id;
            texregs++;
        }
        break;
    case 4:
    case 5:
        if (texTable[id].rec.ext.transDone[pri] == 0) {
            ret = tex_transVramClutTex(pic, t, levels, texTable[id].rec.ext.level);
        }
        if (vramPri[dl_GetPri()].lastTex != id) {
            tex_transRegister(t);
            tex_setTexReg(pic, t, levels, texTable[id].rec.ext.level, 1);
            vramPri[dl_GetPri()].lastTex = id;
            texregs++;
        }
        break;
    default:
        /* EUC-JP "the texture is corrupt" + ".\"%s\"I:%d C:%d iadr:%p cadr:%p hadr:%p\n" */
        debug_StdPrintfDummy("テクスチャが壊れています.\"%s\"I:%d C:%d iadr:%p cadr:%p hadr:%p\n",
                             t, pic->imageType, pic->clutType, t->lv[0].addr, t->clut.addr, t);
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(919, 868));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(919, 868), "FALSE");
        break;
    }
    texTable[id].rec.ext.transDone[pri] = 1;
    return ret;
}

/* Turn a width in texels into the GS buffer width in units of 64; inlined
 * twice in tex_initClutTexture and once here.  The first arm's eleven formats
 * are PSMCT32, PSMCT24, PSMCT16, PSMCT16S, PSMT8H, PSMT4HL, PSMT4HH, PSMZ32,
 * PSMZ24, PSMZ16 and PSMZ16S; the second arm's PSMT8 and PSMT4 round up to an
 * even number of blocks. */
static inline int texTBW(TexClutEnt *e, int w) /* derived name */
{
    int psm = e->psm;
    int n;
    int odd;

    switch (psm) {
    case 0:
    case 1:
    case 2:
    case 10:
    case 27:
    case 36:
    case 44:
    case 48:
    case 49:
    case 50:
    case 58:
        return (w + 63) >> 6;
    case 19:
    case 20:
        n = (w + 63) >> 6;
        odd = n & 1;
        return n + odd;
    }
    return 0;
}

static void tex_initClutTexture(Tim2Picture *pic, TexData *t)
{
    int i;
    int dbw;

    t->clut.vramSize = 8;

    t->clut.dbw = texTBW(&psmTable[pic->clutType & 0x3F], pic->imageWidth);

    for (i = 0; i < t->levelNum; i++) {
        t->lv[i].vramSize = ((pic->imageWidth >> i) * (pic->imageHeight >> i) /
                             psmTable[pic->imageType].sizeDiv / 2) *
                                psmTable[pic->imageType].sizeMul >>
                            6;

        dbw = texTBW(&psmTable[pic->imageType], pic->imageWidth >> i);

        t->lv[i].dbw = dbw;
    }
}

static void tex_setRegisters_jun26(Tim2Picture *pic, TexData *t)
{
    TexPkt *p;
    TexUV *uv;
    int i;
    int levels = t->levelNum;
    int cw = 0;
    int ch = 0;
    int mmag = 1;
    int mmin = GlobalStageSetting.texSampleMode;
    int aref = 96;
    int atst = 1;
    int k = -165;
    int l = 0;

    if (t->ext.animated != 0) {
        mmag = t->ext.file.smpMag;
        mmin = t->ext.file.smpMin;
        if (t->ext.file.alpTst != 0) {
            aref = t->ext.file.alpTst;
            atst = t->ext.file.alpFai;
        }
        k = t->ext.file.mipmapK;
        l = t->ext.file.mipmapL;
    }

    p = &t->pkt;

    p->head.vif[0] = 0;
    p->head.vif[1] = 0;
    p->head.vif[2] = 0x13000000;
    p->head.vif[3] = 0x6C038000;

    p->head.tag[0] = 0x1000000000008002LL;
    p->head.tag[1] = 14;

    p->tex1.data = ((long long)(levels - 1) << 2) | ((long long)mmag << 5) |
                   ((long long)mmin << 6) | ((long long)l << 19) | ((long long)k << 32);
    p->tex1.addr = 20;
    p->test.data =
        1 | (6 << 1) | ((long long)aref << 4) | ((long long)atst << 12) | (1 << 16) | (2 << 17);
    p->test.addr = 71;

    p->end[0] = 0x15000000;
    p->end[1] = 0;
    p->end[2] = 0;
    p->end[3] = 0;

    uv = &t->uv;

    uv->vif[0] = 0;
    uv->vif[1] = 0;
    uv->vif[2] = 0x13000000;
    uv->vif[3] = 0x6C018000;

    uv->uOfs = 0.0f;
    uv->vOfs = 0.0f;
    uv->zw = 0;

    uv->end[0] = 0x15000002;
    uv->end[1] = 0;
    uv->end[2] = 0;
    uv->end[3] = 0;

    t->levelPkt =
        mallocseki((pic->imageType == 4 || pic->imageType == 5 ? levels + 1 : levels) * 96);

    switch (pic->imageType) {
    case 1:
    case 2:
    case 3:
        break;
    case 4:
        cw = 8;
        ch = 2;
        break;
    case 5:
        cw = 16;
        ch = 16;
        break;
    default:
        debug_StdPrintfDummy("テクスチャが壊れています.\"%s\"I:%d C:%d iadr:%p cadr:%p hadr:%p\n",
                             t, pic->imageType, pic->clutType, t->lv[0].addr, t->clut.addr, t);
        debug_assert("src/Texture.c", 967);
        __assert("src/Texture.c", 967, "FALSE");
    }

    /* a second switch on the same field */
    switch (pic->imageType) {
    case 4:
    case 5:
        t->levelPkt[levels].head.vif[0] = 0;
        t->levelPkt[levels].head.vif[1] = 0;
        t->levelPkt[levels].head.vif[2] = 0x13000000;
        t->levelPkt[levels].head.vif[3] = 0x50000005;

        t->levelPkt[levels].head.tag[0] = 0x1000000000008004LL;
        t->levelPkt[levels].head.tag[1] = 14;

        t->levelPkt[levels].trxpos.data = 0;
        t->levelPkt[levels].trxpos.addr = 81;
        t->levelPkt[levels].trxreg.data = cw | ((long long)ch << 32);
        t->levelPkt[levels].trxreg.addr = 82;

        t->levelPkt[levels].trxdir.data = 0;
        t->levelPkt[levels].trxdir.addr = 83;
        break;
    }

    for (i = 0; i < levels; i++) {
        t->levelPkt[i].head.vif[0] = 0;
        t->levelPkt[i].head.vif[1] = 0;
        t->levelPkt[i].head.vif[2] = 0x13000000;
        t->levelPkt[i].head.vif[3] = 0x50000005;

        t->levelPkt[i].head.tag[0] = 0x1000000000008004LL;
        t->levelPkt[i].head.tag[1] = 14;

        t->levelPkt[i].trxpos.data = 0;
        t->levelPkt[i].trxpos.addr = 81;
        t->levelPkt[i].trxreg.data =
            (pic->imageWidth >> i) | ((long long)(pic->imageHeight >> i) << 32);
        t->levelPkt[i].trxreg.addr = 82;

        t->levelPkt[i].trxdir.data = 0;
        t->levelPkt[i].trxdir.addr = 83;
    }
}

static void tex_setRegisters(Tim2Picture *pic, TexData *t)
{
    if (ICO_JUN26) {
        tex_setRegisters_jun26(pic, t);
        return;
    }
    TexPkt *p;
    TexUV *uv;
    int i;
    int levels = t->levelNum;
    int cw = 0;
    int ch = 0;
    int mmag = 1;
    int mmin = GlobalStageSetting.texSampleMode;
    int aref = 96;
    int atst = 1;
    int k = -165;
    int l = 0;

    if (t->ext.animated != 0) {
        mmag = t->ext.file.smpMag;
        mmin = t->ext.file.smpMin;
        if (t->ext.file.alpTst != 0) {
            aref = t->ext.file.alpTst;
            atst = t->ext.file.alpFai;
        }
        k = t->ext.file.mipmapK;
        l = t->ext.file.mipmapL;
    }

    p = &t->pkt;

    p->head.vif[0] = 0;
    p->head.vif[1] = 0;
    p->head.vif[2] = 0x13000000;
    p->head.vif[3] = 0x6C038000;

    p->head.tag[0] = 0x1000000000008002LL;
    p->head.tag[1] = 14;

    p->tex1.data = ((long long)(levels - 1) << 2) | ((long long)mmag << 5) |
                   ((long long)mmin << 6) | ((long long)l << 19) | ((long long)k << 32);
    p->tex1.addr = 20;
    p->test.data =
        1 | (6 << 1) | ((long long)aref << 4) | ((long long)atst << 12) | (1 << 16) | (2 << 17);
    p->test.addr = 71;

    p->end[0] = 0x15000000;
    p->end[1] = 0;
    p->end[2] = 0;
    p->end[3] = 0;

    uv = &t->uv;

    uv->vif[0] = 0;
    uv->vif[1] = 0;
    uv->vif[2] = 0x13000000;
    uv->vif[3] = 0x6C018000;

    uv->uOfs = 0.0f;
    uv->vOfs = 0.0f;
    uv->zw = 0;

    uv->end[0] = 0x15000002;
    uv->end[1] = 0;
    uv->end[2] = 0;
    uv->end[3] = 0;

    t->levelPkt =
        mallocseki((pic->imageType == 4 || pic->imageType == 5 ? levels + 1 : levels) * 80);

    switch (pic->imageType) {
    case 1:
    case 2:
    case 3:
        break;
    case 4:
        cw = 8;
        ch = 2;
        break;
    case 5:
        cw = 16;
        ch = 16;
        break;
    default:
        debug_StdPrintfDummy("テクスチャが壊れています.\"%s\"I:%d C:%d iadr:%p cadr:%p hadr:%p\n",
                             t, pic->imageType, pic->clutType, t->lv[0].addr, t->clut.addr, t);
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(1066, 1014));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(1066, 1014), "FALSE");
    }

    /* a second switch on the same field */
    switch (pic->imageType) {
    case 4:
    case 5:
        t->levelPkt[levels].head.vif[0] = 0;
        t->levelPkt[levels].head.vif[1] = 0;
        t->levelPkt[levels].head.vif[2] = 0x13000000;
        t->levelPkt[levels].head.vif[3] = 0x50000005;

        t->levelPkt[levels].head.tag[0] = 0x1000000000008004LL;
        t->levelPkt[levels].head.tag[1] = 14;

        t->levelPkt[levels].trxpos.data = 0;
        t->levelPkt[levels].trxpos.addr = 81;
        t->levelPkt[levels].trxreg.data = cw | ((long long)ch << 32);
        t->levelPkt[levels].trxreg.addr = 82;

        t->levelPkt[levels].trxdir.data = 0;
        t->levelPkt[levels].trxdir.addr = 83;
        break;
    }

    for (i = 0; i < levels; i++) {
        t->levelPkt[i].head.vif[0] = 0;
        t->levelPkt[i].head.vif[1] = 0;
        t->levelPkt[i].head.vif[2] = 0x13000000;
        t->levelPkt[i].head.vif[3] = 0x50000005;

        t->levelPkt[i].head.tag[0] = 0x1000000000008004LL;
        t->levelPkt[i].head.tag[1] = 14;

        t->levelPkt[i].trxpos.data = 0;
        t->levelPkt[i].trxpos.addr = 81;
        t->levelPkt[i].trxreg.data =
            (pic->imageWidth >> i) | ((long long)(pic->imageHeight >> i) << 32);
        t->levelPkt[i].trxreg.addr = 82;

        t->levelPkt[i].trxdir.data = 0;
        t->levelPkt[i].trxdir.addr = 83;
    }
}

/* Fill in one VRAM size and one buffer width per mipmap level. */
static inline void texInitMipLevels(Tim2Picture *pic, TexData *t) /* derived name */
{
    int i;
    int dbw;

    for (i = 0; i < t->levelNum; i++) {
        t->lv[i].vramSize =
            ((pic->imageWidth >> i) * (pic->imageHeight >> i) / psmTable[pic->imageType].sizeDiv) *
                psmTable[pic->imageType].sizeMul >>
            6;

        dbw = texTBW(&psmTable[pic->imageType], pic->imageWidth >> i);

        t->lv[i].dbw = dbw;
    }
}

/* "FALSE" */

static void tex_initTM2(Tim2Picture *pic, TexData *t)
{
    int i;
    int j;

    for (i = 0; i < 7; i++) {
        t->lv[i].dbw = 0;
        for (j = 0; j < 13; j++) {
            t->lv[i].tbp[j] = 0;
        }
    }
    t->clut.dbw = 0;
    for (i = 0; i < 13; i++)
        t->clut.tbp[i] = 0;

    switch (pic->imageType) {
    case 4:
    case 5:
        tex_initClutTexture(pic, t);
        break;
    case 1:
    case 2:
    case 3:
        texInitMipLevels(pic, t);
        break;
    default:
        debug_StdPrintfDummy("テクスチャが壊れています.\"%s\"I:%d C:%d iadr:%p cadr:%p hadr:%p\n",
                             t, pic->imageType, pic->clutType, t->lv[0].addr, t->clut.addr, t);
        debug_assert("src/Texture.c", PAL_NTSCAUG6_JUN26(1143, 1091, 1048));
        __assert("src/Texture.c", PAL_NTSCAUG6_JUN26(1143, 1091, 1048), "FALSE");
        break;
    }
    tex_setRegisters(pic, t);
}

/* PC port: the same rearrangement per CLUT entry, of the CLUT's own size.
   The PS2 code below moves 256 words whatever the CLUT holds, which is the
   right order only for 256 32-bit entries; for a 16-entry or 16-bit CLUT
   it reads and writes past the CLUT (the end of the file image).  A
   16-entry CLUT is the same in both orders. */
static void tex_convertClutCSM2ToCSM1(Tim2Picture *pic)
{
    unsigned char tmp[256 * 4];
    unsigned char *clut = (unsigned char *)pic + pic->headerSize + pic->imageSize;
    int n = pic->clutColors;
    int sz;
    int i;
    int j;

    if ((pic->clutType >> 7) == 0 || n != 256) {
        return;
    }
    sz = pic->clutSize / 256;
    if (sz < 2 || sz > 4) {
        return;
    }
    memcpy(tmp, clut, 256 * sz);
    for (i = 0; i < 256; i++) {
        j = (i & 0x18) == 0x08 ? i + 8 : (i & 0x18) == 0x10 ? i - 8 : i;
        memcpy(clut + j * sz, tmp + i * sz, sz);
    }
}

/* graph016 takes short parameters; declared that way, tex_convertImage's frame
 * grows by 16 bytes and its registers move, so this file declares int ones
 * and libgraph.h leaves the call out. */
extern int sceGsSetDefStoreImage(sceGsStoreImage *img, int sbp, int sbw, int spsm, int ssax,
                                 int ssay, int rrw, int rrh);

/* "FALSE" */

/* PC port: the GS load/store round trip (PSMT8/4 stored back as PSMCT32,
   the VRAM order) has no host counterpart, and nothing reaches it:
   tex_makeCopyImage is only called with convert 0.  The image is copied
   in its file order, which is what the texture cache decodes. */
static void tex_convertImage(void *dst, void *src, short fmt, short w, short h)
{
    static int once;

    if (!once) {
        once = 1;
        fprintf(stderr, "tex: tex_convertImage (GS load/store image) is not emulated: the "
                        "image is copied unconverted (reported once)\n");
    }
    malloc_MemCpy(dst, src, psmTable[fmt].psm == 20 ? w * h / 2 : w * h);
}

static void tex_makeCopyImage(Tim2Picture *pic, TexData *t, char *src, int convert)
{
    Tim2Mipmap *mip = (Tim2Mipmap *)(pic + 1);
    int i;
    DpkHead *p;
    int *q;
    int n;

    if (t->levelNum == 1) {
        t->lv[0].addr = mallocseki(pic->imageSize + 48);

        if (convert && 256 <= pic->imageWidth) {
            tex_convertImage((char *)t->lv[0].addr + 32, src, pic->imageType, pic->imageWidth,
                             pic->imageHeight);
        } else {
            malloc_MemCpy((char *)t->lv[0].addr + 32, src, pic->imageSize);
        }

        p = t->lv[0].addr;
        n = pic->imageSize >> 4;
        p->vif[0] = 0;
        p->vif[1] = 0;
        p->vif[2] = 0x13000000;
        p->vif[3] = (n + 1) | 0x50000000;
        p->tag[0] = (n | 0x8000) | ((long long)0x8000 << 44);
        p->tag[1] = 0;
        q = (int *)((char *)p + (pic->imageSize + 32));
        *q++ = 0;
        *q++ = 0;

        *q++ = 0;
        *q++ = 0;
    } else {
        for (i = 0; i < t->levelNum; i++) {
            t->lv[i].addr = mallocseki(mip->sizes[i] + 48);

            if (convert && 256 <= (pic->imageWidth >> i)) {
                tex_convertImage((char *)t->lv[i].addr + 32, src, pic->imageType,
                                 pic->imageWidth >> i, pic->imageHeight >> i);
            } else {
                malloc_MemCpy((char *)t->lv[i].addr + 32, src, mip->sizes[i]);
            }

            p = t->lv[i].addr;
            n = mip->sizes[i] >> 4;
            p->vif[0] = 0;
            p->vif[1] = 0;
            p->vif[2] = 0x13000000;
            p->vif[3] = (n + 1) | 0x50000000;
            p->tag[0] = (n | 0x8000) | ((long long)0x8000 << 44);
            p->tag[1] = 0;
            src += mip->sizes[i];
            q = (int *)((char *)p + (mip->sizes[i] + 32));
            *q++ = 0;
            *q++ = 0;

            *q++ = 0;
            *q++ = 0;
        }
    }
}

/* "ICO" */
/* "e" */
/* "0" */

/* Step over the 16-byte TIM2 file header. */
static inline Tim2Picture *tim2Picture(void *file) /* derived name */
{
    return (Tim2Picture *)((char *)file + 16);
}

/* The CLUT counterpart of tex_makeCopyImage's single-level arm: the same
 * packet header written in front of a copy of the palette. */
static inline void tim2MakeClutPacket(Tim2Picture *pic, TexData *t, char *clut) /* derived name */
{
    DpkHead *p;
    int *q;
    int n;

    if (pic->clutSize != 0) {
        t->clut.addr = mallocseki(pic->clutSize + 80);
        malloc_MemCpy((char *)t->clut.addr + 32, clut, pic->clutSize);

        p = t->clut.addr;
        n = pic->clutSize >> 4;
        p->vif[0] = 0;
        p->vif[1] = 0;
        p->vif[2] = 0x13000000;
        p->vif[3] = (n + 1) | 0x50000000;
        p->tag[0] = (n | 0x8000) | ((long long)0x8000 << 44);
        p->tag[1] = 0;
        q = (int *)((char *)p + (pic->clutSize + 32));
        *q++ = 0;
        *q++ = 0;

        *q++ = 0;
        *q++ = 0;
    }
}

static void tex_makeTexturePacket_jun26(void *file, TexData *t)
{
    char magic[5];
    char buf[1024];
    Tim2Picture *pic;
    Tim2Mipmap *mip;
    Tim2Ext *ext;
    char *image;
    char *clut;
    int i;

    memset(magic, 0, 5);
    pic = tim2Picture(file);
    mip = (Tim2Mipmap *)(pic + 1);
    ext = (Tim2Ext *)((char *)mip + mipmap_header_size[pic->mipMapTextures]);
    image = (char *)pic + pic->headerSize;
    clut = image + pic->imageSize;

    tex_convertClutCSM2ToCSM1(pic);

    t->tim2 = file;
    t->levelNum = pic->mipMapTextures;
    t->clut.addr = 0;

    for (i = 0; i < 7; i++) {
        t->lv[i].addr = 0;
    }

    *&t->pic = *pic;
    if (2 <= pic->mipMapTextures) {
        t->mip = *mip;
    }

    if (strcmp(ext->magic, "ICO") == 0 &&
        pic->headerSize != mipmap_header_size[pic->mipMapTextures] + 48) {
        if (mipmap_header_size[pic->mipMapTextures] + 48 != pic->headerSize - 64) {
            /* "tex_makeTexturePacket:" + EUC-JP "the texture user header is an unknown
             * format" + ".'%s'\n" */
            debug_StdPrintfDummy(
                "tex_makeTexturePacket:テクスチャのユーザースペースフォーマットが異常です.'%s'\n",
                t);
            debug_assert("src/Texture.c", 1296);
            __assert("src/Texture.c", 1296, "0");
        }
        t->ext.file = *ext;
        t->ext.animated = 1;
    } else {
        t->ext.animated = 0;
    }

    switch (pic->imageType) {
    case 4:
    case 5:
        tim2MakeClutPacket(pic, t, clut);
        tex_makeCopyImage(pic, t, image, 0);
        break;
    case 1:
    case 2:
    case 3:
        tex_makeCopyImage(pic, t, image, 0);
        break;
    default:
        debug_DispQW(file, 1);
        debug_DispQW(pic, 1);
        sprintf(buf, "TEXTURE BROKEN. \"%s\"\n    I:%d C:%d iadr:%p cadr:%p hadr:%p\n", t->name,
                pic->imageType, pic->clutType, t->lv[0].addr, t->clut.addr, t);
        debug_StdPrintfDummy(buf);
        debug_assertMessage("src/Texture.c", 1331, buf);
        __assert("src/Texture.c", 1331, "e");
        break;
    }
}

static void tex_makeTexturePacket(void *file, TexData *t)
{
    if (ICO_JUN26) {
        tex_makeTexturePacket_jun26(file, t);
        return;
    }
    char buf[1024];
    Tim2Picture *pic = tim2Picture(file);
    Tim2Mipmap *mip;
    Tim2Ext *ext;
    char *image;
    char *clut;
    int i;

    mip = (Tim2Mipmap *)(pic + 1);
    ext = (Tim2Ext *)((char *)mip + mipmap_header_size[pic->mipMapTextures]);
    image = (char *)pic + pic->headerSize;
    clut = image + pic->imageSize;

    tex_convertClutCSM2ToCSM1(pic);

    t->tim2 = file;
    t->levelNum = pic->mipMapTextures;
    t->clut.addr = 0;

    for (i = 0; i < 7; i++) {
        t->lv[i].addr = 0;
    }

    *&t->pic = *pic;
    if (2 <= pic->mipMapTextures) {
        t->mip = *mip;
    }

    if (strcmp(ext->magic, "ICO") == 0 &&
        pic->headerSize != mipmap_header_size[pic->mipMapTextures] + 48) {
        if (mipmap_header_size[pic->mipMapTextures] + 48 != pic->headerSize - 64) {
            /* "tex_makeTexturePacket:" + EUC-JP "the texture user header is an unknown
             * format" + ".'%s'\n" */
            debug_StdPrintfDummy(
                "tex_makeTexturePacket:テクスチャのユーザースペースフォーマットが異常です.'%s'\n",
                t);
            debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(1392, 1340));
            __assert("src/Texture.c", PAL_NTSCAUG6JUN26(1392, 1340), "0");
        }
        t->ext.file = *ext;
        t->ext.animated = 1;
    } else {
        t->ext.animated = 0;
    }

    switch (pic->imageType) {
    case 4:
    case 5:
        tim2MakeClutPacket(pic, t, clut);
        tex_makeCopyImage(pic, t, image, 0);
        break;
    case 1:
    case 2:
    case 3:
        tex_makeCopyImage(pic, t, image, 0);
        break;
    default:
        debug_DispQW(file, 1);
        debug_DispQW(pic, 1);
        sprintf(buf, "TEXTURE BROKEN. \"%s\"\n    I:%d C:%d iadr:%p cadr:%p hadr:%p\n", t->name,
                pic->imageType, pic->clutType, t->lv[0].addr, t->clut.addr, t);
        debug_StdPrintfDummy(buf);
        debug_assertMessage("src/Texture.c", PAL_NTSCAUG6JUN26(1427, 1375), buf);
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(1427, 1375), "e");
        break;
    }
}

/* "%s" */

/* Cut the directory prefix and the extension off the name in place. */
static inline void texTrimName(char *name) /* derived name */
{
    char tmp[256];
    int i;
    int k;

    k = 0;
    for (i = 0; name[i] != 0; i++) {
        if (name[i] == '/') {
            k = i + 1;
        }
    }
    sprintf(tmp, "%s", &name[k]);
    sprintf(name, "%s", tmp);
    for (i = 0; name[i] != 0; i++) {
        if (name[i] == '.') {
            name[i] = 0;
            break;
        }
    }
}

/* "1:%s\n" */
static int tex_initTextureSub(char *name, void *pkt);

static int tex_initTextureSub_jun26(char *name, void *pkt)
{
    char buf[272];
    int pri;
    int no;
    TexData *t;

    pri = dl_GetPri();

    sprintf(buf, "%s", name);
    texTrimName(buf);

    no = tex_GetTextureNo(buf);
    if (no != -1) {
        if (strcmp(name, texTable[no].rec.file) != 0) {
            /* "\x1b[31m" + EUC-JP "a texture of the same name was read from another path" + ".\n" */
            debug_StdPrintfDummy("\033[31mパスの違う同名のテクスチャを読み込もうとしました.\n");
            debug_StdPrintfDummy("1:%s\n", name);
            debug_StdPrintfDummy("2:%s\033[0m\n", texTable[no].rec.file);
        }
        return -1;
    }

    t = &texTable[texCount].rec;
    texTable[texCount].rec.ext.level = 0;
    texTable[texCount].rec.ext.transDone[pri] = 0;

    sprintf(t->file, "%s", name);
    sprintf(t->name, "%s", buf);
    tex_makeTexturePacket(pkt, t);
    tex_initTM2(&t->pic, t);
    no = texCount;

    t->ext.uLimit = 0;
    t->ext.vLimit = 0;
    t->ext.limitOn = 0;
    t->ext.frame = 0;
    t->ext.clutFrame = 0;
    if (t->ext.animated != 0) {
        t->ext.clutA = mallocseki(t->pic.clutSize);

        t->ext.clutB = mallocseki(t->pic.clutSize);

        t->ext.clutOrg = mallocseki(t->pic.clutSize);

        malloc_MemCpy(t->ext.clutA, (char *)t->clut.addr + 0x20, t->pic.clutSize);

        malloc_MemCpy(t->ext.clutB, (char *)t->clut.addr + 0x20, t->pic.clutSize);

        malloc_MemCpy(t->ext.clutOrg, (char *)t->clut.addr + 0x20, t->pic.clutSize);
    } else {
        t->ext.clutA = 0;
        t->ext.clutB = 0;
        t->ext.clutOrg = 0;
    }
    texTable[texCount].rec.ext.used = 1;

    texTable[texCount].rec.ext.partition = malloc_GetPartition();
    texCount++;
#ifdef ICO_RD
    /* a new picture in the slot: the picture it held leaves the cache
       first (texHostSlotReload), then a new content generation, decoded
       now */
    texHostSlotReload(no);
    texHost.serial[no] = ++texHost.nextSerial;
    texHostTexture(no);
#endif
    if (200 <= texCount) {
        /* EUC-JP "there are too many textures, make the texture list region bigger" */
        debug_StdPrintfDummy("テクスチャが多すぎます.テクスチャリスト領域を増やしてください\n");
        debug_assert("src/Texture.c", 1427);
        __assert("src/Texture.c", 1427, "0");
    }
    return no;
}

/* "1:%s\n" */

static int tex_initTextureSub(char *name, void *pkt)
{
    if (ICO_JUN26) {
        return tex_initTextureSub_jun26(name, pkt);
    }
    char buf[272];
    int pri;
    int no;
    TexData *t;

    pri = dl_GetPri();

    sprintf(buf, "%s", name);
    texTrimName(buf);

    no = tex_GetTextureNo(buf);
    if (no != -1) {
        if (strcmp(name, texTable[no].rec.file) != 0) {
            /* "\x1b[31m" + EUC-JP "a texture of the same name was read from another path" + ".\n" */
            debug_StdPrintfDummy("\033[31mパスの違う同名のテクスチャを読み込もうとしました.\n");
            debug_StdPrintfDummy("1:%s\n", name);
            debug_StdPrintfDummy("2:%s\033[0m\n", texTable[no].rec.file);
        }
        return -1;
    }

    t = &texTable[texCount].rec;
    texTable[texCount].rec.ext.level = 0;
    texTable[texCount].rec.ext.transDone[pri] = 0;

    sprintf(t->file, "%s", name);
    sprintf(t->name, "%s", buf);
    tex_makeTexturePacket(pkt, t);
    tex_initTM2(&t->pic, t);
    no = texCount;

    t->ext.uLimit = 0;
    t->ext.vLimit = 0;
    t->ext.limitOn = 0;
    t->ext.frame = 0;
    t->ext.clutFrame = 0;
    if (t->ext.animated != 0) {
        t->ext.clutA = mallocseki(t->pic.clutSize);

        t->ext.clutB = mallocseki(t->pic.clutSize);

        t->ext.clutOrg = mallocseki(t->pic.clutSize);

        malloc_MemCpy(t->ext.clutA, (char *)t->clut.addr + 0x20, t->pic.clutSize);

        malloc_MemCpy(t->ext.clutB, (char *)t->clut.addr + 0x20, t->pic.clutSize);

        malloc_MemCpy(t->ext.clutOrg, (char *)t->clut.addr + 0x20, t->pic.clutSize);
    } else {
        t->ext.clutA = 0;
        t->ext.clutB = 0;
        t->ext.clutOrg = 0;
    }
    texTable[texCount].rec.ext.used = 1;

    texTable[texCount].rec.ext.partition = malloc_GetPartition();
    texCount++;
#ifdef ICO_RD
    /* a new picture in the slot: the picture it held leaves the cache
       first (texHostSlotReload), then a new content generation, decoded
       now */
    texHostSlotReload(no);
    texHost.serial[no] = ++texHost.nextSerial;
    texHostTexture(no);
#endif
    if (200 <= texCount) {
        /* EUC-JP "there are too many textures, make the texture list region bigger" */
        debug_StdPrintfDummy("テクスチャが多すぎます.テクスチャリスト領域を増やしてください\n");
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(1523, 1471));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(1523, 1471), "0");
    }
    return no;
}

/* "%s" */
/* "%s.tm2" */

/* "FALSE" */
int tex_LoadTexturePart(char *name, int area);

/* "%s" */
/* "%s.tm2" */

/* "FALSE" */

int tex_LoadTexturePart(char *name, int area)
{
    char buf[272];
    void *adr = 0;

    sprintf(buf, "%s.tm2", name);
    if (file_LoadFile(&adr, buf, area) >= 0) {
        texTrimName(buf);
        return tex_initTextureSub(buf, adr);
    } else {
        /* EUC-JP: texture "%s" not found. */
        debug_StdPrintfDummy("テクスチャ \"%s\" がみつかりません.\n", buf);
        debug_assert("src/Texture.c", PAL_NTSCAUG6_JUN26(1590, 1538, 1494));
        __assert("src/Texture.c", PAL_NTSCAUG6_JUN26(1590, 1538, 1494), "FALSE");
        return -1;
    }
}

static int tex_TransTexture_jun26(int id, int ret)
{
    TexData *t = &texTable[id].rec;

    if (id < 0 || texCount <= id) {
        debug_Assert("tex_TransTexture:INVALID TEXTURE ID. %d/%d\n", id, texCount);
    }
    if (id < 0) {
        ret = -1;
    } else if (t->tim2 != 0) {
        ret = tex_transTM2(&t->pic, t, id, ret);
    } else {
        ret = -1;
    }
    if (ret < 0) {
        if (t == 0) {
            /* "tex_TransTexture:" + EUC-JP "texture transfer failed" + ". %d\n" */
            debug_StdPrintfDummy("tex_TransTexture:テクスチャの転送に失敗しました. %d\n", id);
        } else {
            /* the same message with ". %d:%s\n" */
            debug_StdPrintfDummy("tex_TransTexture:テクスチャの転送に失敗しました. %d:%s\n", id, t);
        }
        debug_assert("src/Texture.c", 1589);
        __assert("src/Texture.c", 1589, "FALSE");
    }
    if (ret != 0) {
        textures++;
    }
    dl_OpenDma(2, &t->uv, 3);
    dl_CloseDma();
#ifdef ICO_RD
    /* SET_UVOFFSET reaches the list's VU state (rd_mesh.h) */
    mc_HostDma(2, &t->uv, 3);
#endif
    return ret;
}

/* "FALSE" */

int tex_TransTexture(int id, int ret)
{
    if (ICO_JUN26) {
        return tex_TransTexture_jun26(id, ret);
    }
    TexData *t = &texTable[id].rec;

    if (id < 0 || texCount <= id) {
        debug_Assert("tex_TransTexture:INVALID TEXTURE ID. %d/%d\n", id, texCount);
    }
    if (id < 0) {
        ret = -1;
    } else if (t->tim2 != 0) {
        ret = tex_transTM2(&t->pic, t, id, ret);
    } else {
        ret = -1;
    }
    if (ret < 0) {
        if (t == 0) {
            /* "tex_TransTexture:" + EUC-JP "texture transfer failed" + ". %d\n" */
            debug_StdPrintfDummy("tex_TransTexture:テクスチャの転送に失敗しました. %d\n", id);
        } else {
            /* the same message with ". %d:%s\n" */
            debug_StdPrintfDummy("tex_TransTexture:テクスチャの転送に失敗しました. %d:%s\n", id, t);
        }
        debug_assert("src/Texture.c", PAL_NTSCAUG6JUN26(1685, 1633));
        __assert("src/Texture.c", PAL_NTSCAUG6JUN26(1685, 1633), "FALSE");
    }
    if (ret != 0) {
        textures++;
    }
    dl_OpenDma(2, &t->uv, 3);
    dl_CloseDma();
#ifdef ICO_RD
    /* SET_UVOFFSET reaches the list's VU state (rd_mesh.h) */
    mc_HostDma(2, &t->uv, 3);
#endif
    return ret;
}

/* a texture record by index, which tex_SetUVScroll inlines */
static inline TexData *getTextureData(int idx) /* derived name */
{
    return &texTable[idx].rec;
}

typedef struct TexColor { /* field names derived */
    unsigned char r;
    unsigned char g;
    unsigned char b;
    unsigned char a;
} TexColor; /* derived name */

/* A 256-entry CLUT is held in CSM1 order, the two halves of every other
 * 16-entry block swapped, so an entry index is swizzled before the entry is
 * touched. A 16-entry CLUT is held straight. tex_dispClut walks the same
 * order. */
#define CLUT_CSM1(n, i) /* derived name */                                                         \
    ((n) == 16 ? (i)                                                                               \
     : (((i) & 0xF) >= 8 && (((i) >> 4) & 1) == 0)                                                 \
         ? (i) + 8                                                                                 \
         : ((((i) & 0xF) < 8 && (((i) >> 4) & 1) != 0) ? (i) - 8 : (i)))

static void tex_scrollClut_jun26(void *dstClut, void *curClut, void *srcClut, int sizeDiv,
                                 int colors, void *ext, int frame)
{
    TexColor buf[colors];
    TexExt *e = ext;
    TexColor *dst = dstClut;
    TexColor *cur = curClut;
    TexColor *src = srcClut;
    int lo;
    int hi;
    int step;
    int rem;
    int span;
    int k;
    int i;
    int j;
    int n;

    if (sizeDiv != 2) {
        return;
    }

    lo = e->file.csBgn;
    hi = e->file.csEnd;
    if (colors < lo || colors < hi) {
        debug_StdPrintfDummy("illegal user space data(Clut Scroll) (color:%d start:%d end:%d)\n",
                             colors, lo, hi);
        return;
    }

    /* A swap of start and end whose last line reads lo where the temporary
     * was meant, so it only clamps start to end. */
    if (hi < lo) {
        i = lo;
        lo = hi;
        hi = lo;
    }

    step = ABSF(e->file.csSpd);
    rem = frame % step;
    if (rem == 0) {
        span = hi - lo + 1;
        k = ABSF(e->file.csStp) % span * SIGNF(e->file.csSpd) * SIGNF(e->file.csStp);

        for (i = lo; i <= hi; i++) {
            cur[CLUT_CSM1(colors, i)] = src[CLUT_CSM1(colors, i)];
        }
        for (i = lo; i <= hi; i++) {
            j = i + k;
            while (j < lo) {
                j += span;
            }
            while (hi < j) {
                j -= span;
            }
            buf[CLUT_CSM1(colors, i)] = src[CLUT_CSM1(colors, j)];
        }
        for (i = lo; i <= hi; i++) {
            src[CLUT_CSM1(colors, i)] = buf[CLUT_CSM1(colors, i)];
        }
    }
    for (i = lo; i <= hi; i++) {
        n = CLUT_CSM1(colors, i);
        if (step == 1) {
            dst[n] = src[n];
        } else {
            int dr = src[n].r - cur[n].r;
            int dg = src[n].g - cur[n].g;
            int db = src[n].b - cur[n].b;
            int da = src[n].a - cur[n].a;
            dst[n].r = cur[n].r + dr * rem / step;
            dst[n].g = cur[n].g + dg * rem / step;
            dst[n].b = cur[n].b + db * rem / step;
            dst[n].a = cur[n].a + da * rem / step;
        }
    }
}

/* the scroll step and the offset are ints in the ICO block but their sign is
 * taken through a float comparison (Basic.h's ABSF and SIGNF) */

static void tex_scrollClut(void *dstClut, void *curClut, void *srcClut, int sizeDiv, int colors,
                           void *ext, int frame, void *tex)
{
    if (ICO_JUN26) {
        tex_scrollClut_jun26(dstClut, curClut, srcClut, sizeDiv, colors, ext, frame);
        return;
    }
    TexColor buf[colors];
    TexExt *e = ext;
    TexColor *dst = dstClut;
    TexColor *cur = curClut;
    TexColor *src = srcClut;
    int lo;
    int hi;
    int step;
    int rem;
    int span;
    int k;
    int i;
    int j;
    int n;

    if (sizeDiv != 2) {
        return;
    }

    lo = e->file.csBgn;
    hi = e->file.csEnd;
    if (colors < lo || colors < hi) {
        debug_StdPrintfDummy(
            "illegal user space data [%s] Clut Scroll (color:%d start:%d end:%d)\n", tex, colors,
            lo, hi);
        return;
    }

    /* A swap of start and end whose last line reads lo where the temporary
     * was meant, so it only clamps start to end. */
    if (hi < lo) {
        i = lo;
        lo = hi;
        hi = lo;
    }

    step = ABSF(e->file.csSpd);
    rem = frame % step;
    if (rem == 0) {
        span = hi - lo + 1;
        k = ABSF(e->file.csStp) % span * SIGNF(e->file.csSpd) * SIGNF(e->file.csStp);

        for (i = lo; i <= hi; i++) {
            cur[CLUT_CSM1(colors, i)] = src[CLUT_CSM1(colors, i)];
        }
        for (i = lo; i <= hi; i++) {
            j = i + k;
            while (j < lo) {
                j += span;
            }
            while (hi < j) {
                j -= span;
            }
            buf[CLUT_CSM1(colors, i)] = src[CLUT_CSM1(colors, j)];
        }
        for (i = lo; i <= hi; i++) {
            src[CLUT_CSM1(colors, i)] = buf[CLUT_CSM1(colors, i)];
        }
    }
    for (i = lo; i <= hi; i++) {
        n = CLUT_CSM1(colors, i);
        if (step == 1) {
            dst[n] = src[n];
        } else {
            int dr = src[n].r - cur[n].r;
            int dg = src[n].g - cur[n].g;
            int db = src[n].b - cur[n].b;
            int da = src[n].a - cur[n].a;
            dst[n].r = cur[n].r + dr * rem / step;
            dst[n].g = cur[n].g + dg * rem / step;
            dst[n].b = cur[n].b + db * rem / step;
            dst[n].a = cur[n].a + da * rem / step;
        }
    }
}

#ifdef ICO_RD

/* port/game/photo_mode.c: 1 while photo mode shows the paused game, and
   while it shows it with Deja vu (photo_mode.h ICO_PHOTO_FILM_DEJA) */
extern int ico_photo_active(void);
extern int ico_photo_deja(void);

/* PC port: the one entry tex_textureAnimation advances (-1: all of them).
   Photo mode pauses the game (systemStatus[5]) and with it every texture
   scroll; the film grain's texture alone keeps moving there, so the
   capture holds a fresh pattern */
static int texAnimOnly = -1;

#endif

static void tex_textureAnimation_jun26(void)
{
    int i;

    for (i = 0; i < texCount; i++) {
        TexData *t = &texTable[i].rec;
#ifdef ICO_RD
        if (texAnimOnly >= 0 && i != texAnimOnly) {
            continue;
        }
#endif
        TexExt *e = &t->ext;
        TexUV *uv = &t->uv;

        if (e->animated != 0) {
            if (e->file.ampU != 0.0f) {
                uv->uOfs =
                    e->file.ampU *
                    GetTableSin((short)(int)(e->frame * 3.1415927f * e->file.scrlU /
                                             ((60 - systemStatus[0] * 10) / systemStatus[1]) *
                                             10430.378f));
            } else {
                uv->uOfs = uv->uOfs + e->file.scrlU;
                if (0.0f < e->file.scrlU) {
                    if (1.0f < uv->uOfs) {
                        uv->uOfs = uv->uOfs - 2.0f;
                    }
                    if (e->limitOn != 0 && uv->uOfs < e->uLimit) {
                        uv->uOfs = e->uLimit;
                        e->file.scrlU = 0.0f;
                    }
                } else {
                    if (uv->uOfs < -1.0f) {
                        uv->uOfs = uv->uOfs + 2.0f;
                    }
                    if (e->limitOn != 0 && uv->uOfs > e->uLimit) {
                        uv->uOfs = e->uLimit;
                        e->file.scrlU = 0.0f;
                    }
                }
            }

            if (e->file.ampV != 0.0f) {
                uv->vOfs =
                    e->file.ampV *
                    GetTableSin((short)(int)(e->frame * 3.1415927f * e->file.scrlV /
                                             ((60 - systemStatus[0] * 10) / systemStatus[1]) *
                                             10430.378f));
            } else {
                uv->vOfs = uv->vOfs + e->file.scrlV;
                if (0.0f < e->file.scrlV) {
                    if (1.0f < uv->vOfs) {
                        uv->vOfs = uv->vOfs - 2.0f;
                    }
                    if (e->limitOn != 0 && uv->vOfs < e->vLimit) {
                        uv->vOfs = e->vLimit;
                        e->file.scrlV = 0.0f;
                    }
                } else {
                    if (uv->vOfs < -1.0f) {
                        uv->vOfs = uv->vOfs + 2.0f;
                    }
                    if (e->limitOn != 0 && uv->vOfs > e->vLimit) {
                        uv->vOfs = e->vLimit;
                        e->file.scrlV = 0.0f;
                    }
                }
            }

            e->frame++;
#ifdef ICO_RD
            /* PC port: the sine axes marked in the SET_UVOFFSET quadword's z
             * (U) and w (V), which the microprograms do not move (rd_mesh.h
             * RD_VU_SCROLL_SINE_U): the interpolation must not unwrap them */
            uv->zw = (e->file.ampU != 0.0f ? 1LL : 0LL) | (e->file.ampV != 0.0f ? 1LL << 32 : 0LL);
#endif

            if (e->file.csSpd != 0 && e->file.csStp != 0 && e->file.csBgn != e->file.csEnd) {
                int clut = psmTable[t->pic.clutType & 0x3F].sizeDiv;
                unsigned int n = t->pic.clutSize >> 2;

#ifdef ICO_RD
                texHostClutSnap(t);
#endif
                tex_scrollClut((char *)t->clut.addr + 0x20, e->clutA, e->clutB, clut, n, e,
                               e->clutFrame, 0);
#ifdef ICO_RD
                texHostClutCheck(i, t);
#endif
            }
            e->clutFrame++;
        }
    }
}

static void tex_textureAnimation(void)
{
    if (ICO_JUN26) {
        tex_textureAnimation_jun26();
        return;
    }
    int i;

    for (i = 0; i < texCount; i++) {
        TexData *t = &texTable[i].rec;
#ifdef ICO_RD
        if (texAnimOnly >= 0 && i != texAnimOnly) {
            continue;
        }
#endif
        TexExt *e = &t->ext;
        TexUV *uv = &t->uv;

        if (e->animated != 0) {
            if (e->file.ampU != 0.0f) {
                uv->uOfs =
                    e->file.ampU *
                    GetTableSin((short)(int)(e->frame * 3.1415927f * e->file.scrlU /
                                             ((60 - systemStatus[0] * 10) / systemStatus[1]) *
                                             10430.378f));
            } else {
                uv->uOfs = uv->uOfs + e->file.scrlU;
                if (0.0f < e->file.scrlU) {
                    if (1.0f < uv->uOfs) {
                        uv->uOfs = uv->uOfs - 2.0f;
                    }
                    if (e->limitOn != 0 && uv->uOfs > e->uLimit) {
                        uv->uOfs = e->uLimit;
                        e->file.scrlU = 0.0f;
                    }
                } else {
                    if (uv->uOfs < -1.0f) {
                        uv->uOfs = uv->uOfs + 2.0f;
                    }
                    if (e->limitOn != 0 && uv->uOfs < e->uLimit) {
                        uv->uOfs = e->uLimit;
                        e->file.scrlU = 0.0f;
                    }
                }
            }

            if (e->file.ampV != 0.0f) {
                uv->vOfs =
                    e->file.ampV *
                    GetTableSin((short)(int)(e->frame * 3.1415927f * e->file.scrlV /
                                             ((60 - systemStatus[0] * 10) / systemStatus[1]) *
                                             10430.378f));
            } else {
                uv->vOfs = uv->vOfs + e->file.scrlV;
                if (0.0f < e->file.scrlV) {
                    if (1.0f < uv->vOfs) {
                        uv->vOfs = uv->vOfs - 2.0f;
                    }
                    if (e->limitOn != 0 && uv->vOfs > e->vLimit) {
                        uv->vOfs = e->vLimit;
                        e->file.scrlV = 0.0f;
                    }
                } else {
                    if (uv->vOfs < -1.0f) {
                        uv->vOfs = uv->vOfs + 2.0f;
                    }
                    if (e->limitOn != 0 && uv->vOfs < e->vLimit) {
                        uv->vOfs = e->vLimit;
                        e->file.scrlV = 0.0f;
                    }
                }
            }

            e->frame++;
#ifdef ICO_RD
            /* PC port: the sine axes marked in the SET_UVOFFSET quadword's z
             * (U) and w (V), which the microprograms do not move (rd_mesh.h
             * RD_VU_SCROLL_SINE_U): the interpolation must not unwrap them */
            uv->zw = (e->file.ampU != 0.0f ? 1LL : 0LL) | (e->file.ampV != 0.0f ? 1LL << 32 : 0LL);
#endif

            if (e->file.csSpd != 0 && e->file.csStp != 0 && e->file.csBgn != e->file.csEnd) {
                int clut = psmTable[t->pic.clutType & 0x3F].sizeDiv;
                unsigned int n = t->pic.clutSize >> 2;

#ifdef ICO_RD
                texHostClutSnap(t);
#endif
                tex_scrollClut((char *)t->clut.addr + 0x20, e->clutA, e->clutB, clut, n, e,
                               e->clutFrame, t);
#ifdef ICO_RD
                texHostClutCheck(i, t);
#endif
            }
            e->clutFrame++;
        }
    }
}

static void tex_SetClutAnimation_jun26(int id, int frame)
{
    TexData *t = &texTable[id].rec;
    TexExt *c = &t->ext;

    if (c->animated != 0) {
        int clut = psmTable[t->pic.clutType & 0x3F].sizeDiv;
        unsigned int n = t->pic.clutSize >> 2;

        if (frame != -1) {
            c->clutFrame = frame;
        }
#ifdef ICO_RD
        texHostClutSnap(t);
#endif
        tex_scrollClut((char *)t->clut.addr + 0x20, c->clutA, c->clutB, clut, n, c,
                       frame == -1 ? 0 : c->clutFrame, 0);
#ifdef ICO_RD
        texHostClutCheck(id, t);
#endif
    }
}

void tex_SetClutAnimation(int id, int frame)
{
    if (ICO_JUN26) {
        tex_SetClutAnimation_jun26(id, frame);
        return;
    }
    TexData *t = &texTable[id].rec;
    TexExt *c = &t->ext;

    if (c->animated != 0) {
        int clut = psmTable[t->pic.clutType & 0x3F].sizeDiv;
        unsigned int n = t->pic.clutSize >> 2;

        if (frame != -1) {
            c->clutFrame = frame;
        }
#ifdef ICO_RD
        texHostClutSnap(t);
#endif
        tex_scrollClut((char *)t->clut.addr + 0x20, c->clutA, c->clutB, clut, n, c,
                       frame == -1 ? 0 : c->clutFrame, t);
#ifdef ICO_RD
        texHostClutCheck(id, t);
#endif
    }
}

int tex_FreeTexture(int id)
{
    int i;
    TexData *t = &texTable[id].rec;

    if (texTable[id].rec.ext.used == 0) {
        return -1;
    }
    texTable[id].rec.ext.used = 0;
#ifdef ICO_RD
    /* the cache entry goes (its rd texture after the frames that may
       still draw it) */
    rdtex_drop((unsigned int)id);
    texHost.serial[id] = 0;
    {
        /* no list keeps the freed id as the texture a TEX0 means */
        int l;
        int j;

        for (l = 0; l < 13; l++) {
            for (j = 0; j < TEX_HOST_BINDS; j++) {
                if (texHost.bind[l][j].used && texHost.bind[l][j].id == id) {
                    texHost.bind[l][j].used = 0;
                }
            }
        }
    }
#endif

    if (t->clut.addr != 0) {
        freeseki(t->clut.addr);
    }
    for (i = 0; i < t->levelNum; i++) {
        if (t->lv[i].addr != 0) {
            freeseki(t->lv[i].addr);
        }
    }
    if (t->ext.clutA != 0) {
        freeseki(t->ext.clutA);
    }
    if (t->ext.clutB != 0) {
        freeseki(t->ext.clutB);
    }
    if (t->ext.clutOrg != 0) {
        freeseki(t->ext.clutOrg);
    }
    return 0;
}

/* the reset of one priority's VRAM cursor, which tex_ResetVram,
 * tex_LockHeadTBP and tex_UnlockHeadTBP inline */
static inline void resetVramPri(int pri) /* derived name */
{
    int i;

    dl_SetDLPriority(pri);

    if (ICO_NTSCAUG6JUN26) {
        vramPri[pri].texAddr = 0x2800;
    } else {
        if (headTbp[pri] != 0) {
            vramPri[pri].texAddr = headTbp[pri];
        } else {
            vramPri[pri].texAddr = 0x2800;
        }
    }
    vramPri[pri].clutAddr = 0x3E80;
    vramPri[pri].lastTex = -1;
    for (i = 0; i < texCount; i++) {
        texTable[i].rec.ext.transDone[pri] = 0;
    }
}

/* tex_Init's first-call flag: the table is marked free once, later calls
   recount the loaded entries. */
static int texTableReady = 0; /* derived name */

void tex_ResetVram(void)
{
    int i;

    for (i = 0; i < 13; i++) {
        if (!ICO_NTSCAUG6JUN26) {
            headTbp[i] = 0;
        }
        resetVramPri(i);
    }
    if (systemStatus[5] == 0) {
        tex_textureAnimation();
    }
#ifdef ICO_RD
    else if (ico_photo_active()) {
        /* PC port: photo mode keeps the film grain moving, and with Deja
           vu the veil's (sandstorm.tm2's ICO block: its CLUT entries 0 to
           15 cycled, no UV scroll) */
        texAnimOnly = tex_GetTextureNo("sandstorm_spr");
        if (texAnimOnly >= 0) {
            tex_textureAnimation();
        }
        texAnimOnly = ico_photo_deja() ? tex_GetTextureNo("sandstorm") : -1;
        if (texAnimOnly >= 0) {
            tex_textureAnimation();
        }
        texAnimOnly = -1;
    }
#endif
#ifdef ICO_RD
    /* once per frame; destroys the rd textures retired two frames
       ago */
    rdtex_frame_tick();
    texHostReloadLog();
    /* the texture pack's finished loads go in; the pack (or the
       dump) switched on gives every loaded texture a new generation, so
       each is decoded again and looked up (switched off, rd_set_settings
       has put the originals back) */
    texpack_pump();
    {
        const RdSettings *rs = rd_get_settings();
        int on = (rs->texturePack && texpack_count() > 0) || rs->dumpTextures;

        if (texHost.packOn == 0 && on) {
            for (i = 0; i < 200; i++) {
                if (texHost.serial[i] != 0) {
                    texHost.serial[i] = ++texHost.nextSerial;
                }
            }
        }
        texHost.packOn = on;
    }
    /* a character colour changed (appearance.h): each loaded
       texture it covers gets a new generation and is decoded again now,
       as a load does; the same shape re-expands in place.  Runs while
       paused too, so the menu's scene follows within a frame */
    {
        unsigned int as = ico_appearance_serial();

        if (as != texHost.appearanceSerial) {
            texHost.appearanceSerial = as;
            for (i = 0; i < 200 && i < texCount; i++) {
                if (texHost.serial[i] != 0 && ico_appearance_covers(texTable[i].rec.name)) {
                    texHost.serial[i] = ++texHost.nextSerial;
                    texHostTexture(i);
                }
            }
        }
    }
#endif
}

/* the GS register payloads, spelled as ico2/seki/src/GifPacket.c spells them */
#define GIF_RGBA(c) /* derived name */                                                             \
    ((long long)(c)[0] | ((long long)(c)[1] << 8) | ((long long)(c)[2] << 16) |                    \
     ((long long)(c)[3] << 24))
#define GIF_XY0(x, y, z) ((long long)(x) | ((long long)(y) << 16) | ((z) << 32)) /* derived name */
#define GIF_XY(x, y, z) /* derived name */                                                         \
    ((long long)((x) + 0x8000) | ((long long)((y) + 0x8000) << 16) | ((z) << 32))
/* a 640x224 layout coordinate to the screen, gif_SpriteSensitive's scaling */
#define DISP_X(v) ((v) * ScreenWidth / 640)  /* derived name */
#define DISP_Y(v) ((v) * ScreenHeight / 224) /* derived name */

/* The far corner, x + fx with fx = w + 0x8000, the way gif_MakeSpriteNoTexture
 * in GifPacket.c holds it. */
static inline int dispFar(int x, int w) /* derived name */
{
    int fx = w + 0x8000;

    return x + fx;
}

/* The untextured sprite of gif_SpriteSensitive (uv NULL, prim 0: PRIM 0x406),
 * as a macro: the corner coordinates are substituted into both corners. */
#define dispClutSprite(r, col) /* derived name */                                                  \
    {                                                                                              \
        setGsReg(0x00, 0x406);                                                                     \
        setGsReg(0x01, GIF_RGBA(col));                                                             \
        setGsReg(0x05, GIF_XY(DISP_X((r)[0]), DISP_Y((r)[1]), (long long)-4));                     \
        setGsReg(0x05, GIF_XY0(dispFar(DISP_X((r)[0]), DISP_X((r)[2])),                            \
                               dispFar(DISP_Y((r)[1]), DISP_Y((r)[3])), (long long)-4));           \
    }

/* The CLUT viewer: mode 0 draws a 256-entry CLUT as a 16x16 grid in CSM1
 * order, mode 1 a 16-entry CLUT as one row.  Each cell's rectangle is an
 * initialised block-scope array; the coordinates are pixels scaled to the
 * GS's sixteenths with `<< 4`. */
static void tex_dispClut(unsigned char *clut, int mode)
{
    int i;
    int k;

    gif_StartPacketPri(11);
    switch (mode) {
    case 0:
        for (i = 0; i < 16; i++) {
            for (k = 0; k < 16; k++) {
                int rect[4] = {(i * 10 - 160) << 4, (k * 5) << 4, 8 << 4, 4 << 4};
                int n = CLUT_CSM1(256, i + k * 16);
                dispClutSprite(rect, clut + n * 4);
            }
        }
        break;
    case 1:
        for (i = 0; i < 16; i++) {
            int rect[4] = {(i * 10 - 160) << 4, 0, 8 << 4, 4 << 4};
            dispClutSprite(rect, clut + i * 4);
        }
        break;
    }
    gif_EndPacket();
}

/* TEX1 and TEST_1 for the record's own five-qword GS packet at 0x58: the tool
 * rebuilds them from the block it just edited.  Inlined into tex_Tool. */
static inline void toolMakeRegs(TexData *t, int lv) /* derived name */
{
    int aref = 96;
    int afail = 1;
    int zte = 1;
    int ztst = 2;
    int mmag = t->ext.file.smpMag;
    int mmin = t->ext.file.smpMin;
    TexPkt *reg;

    if (t->ext.file.alpTst != 0) {
        aref = t->ext.file.alpTst;
        afail = t->ext.file.alpFai;
    }
    reg = &t->pkt;
    reg->tex1.data = ((long long)(t->levelNum - lv - 1) << 2) | ((long long)mmag << 5) |
                     ((long long)mmin << 6) | ((long long)t->ext.file.mipmapL << 19) |
                     ((long long)t->ext.file.mipmapK << 32);
    /* 13 is the alpha test switched on with the GEQUAL function in the two
     * fields below AREF */
    reg->test.data = 13 | (long long)aref << 4 | (long long)afail << 12 | (long long)zte << 16 |
                     (long long)ztst << 17;
}

/* the shared pad-state array (main.c's PadState): holding the 0x10 button on
 * pad 0 drops alpha blending from the PRIM word. */

static void tex_printTexture(int id)
{
    TexData *p = &texTable[id].rec;
    int lv = texTable[id].rec.ext.level;
    float st[4];

    debug_PrintfDummy(ScreenWidth - 160, 195, 0xFF800000, "%8s:SIZE=%3dX%3d",
                      textype[p->pic.imageType], p->pic.imageWidth >> lv, p->pic.imageHeight >> lv);

    tex_TransTexture(id, 11);
    gif_StartPacketPri(11);
    {
        float one = 1.0f;
        TexColor col = {128, 128, 128, 128};
        int w = p->pic.imageWidth >> lv;
        int h = p->pic.imageHeight >> lv;
        int rect[4] = {(304 - w) * 16, -1536, w * 16, h / 2 * 16};

        st[0] = p->uv.uOfs;
        st[1] = p->uv.vOfs;
        st[2] = st[0] + one;
        st[3] = st[1] + one;
        FlushCache(0);

        setGsReg(0x49, 0);
        setGsReg(0x42, 0x44);
        setGsReg(0x08, 0);
        setGsReg(0x47, 0x30000);
        setGsReg(0x4E, 0x1300000C0LL);
        *PacketBufferStruct.ptr.d++ = (pad[0].now & 0x10) == 0 ? 0x56 : 0x16;
        *PacketBufferStruct.ptr.d++ = 0x00;
        /* Q is the bits of `one`, read unsigned the way gsb_filmNoise in
         * GsBase.c reads its scale. */
        *PacketBufferStruct.ptr.d++ = GIF_RGBA(&col.r) | ((long long)*(unsigned int *)&one << 32);
        *PacketBufferStruct.ptr.d++ = 0x01;
        *PacketBufferStruct.ptr.d++ =
            (long long)*(unsigned int *)&st[0] | ((long long)*(int *)&st[1] << 32);
        *PacketBufferStruct.ptr.d++ = 0x02;
        *PacketBufferStruct.ptr.d++ = GIF_XY(DISP_X(rect[0]), DISP_Y(rect[1]), 0x7FFFFFFFLL);
        *PacketBufferStruct.ptr.d++ = 0x05;
        *PacketBufferStruct.ptr.d++ =
            (long long)*(unsigned int *)&st[2] | ((long long)*(int *)&st[3] << 32);
        *PacketBufferStruct.ptr.d++ = 0x02;
        *PacketBufferStruct.ptr.d++ =
            GIF_XY0(dispFar(DISP_X(rect[0]), DISP_X(rect[2])),
                    dispFar(DISP_Y(rect[1]), DISP_Y(rect[3])), 0x7FFFFFFFLL);
        *PacketBufferStruct.ptr.d++ = 0x05;
        setGsReg(0x4E, 0x300000C0);
        setGsReg(0x47, 0x50000);
    }
    gif_EndPacket();
}

/* the record printed with %s: the record opens with its name, which the PS2
   code passes as the record's address in an int */
#define TEX_NAME_ARG(t) ((t)->name) /* port */

/* The texture tool's menu table, one row per tunable. `type` picks how `var`
 * is read back: 0 an int, 1 a float, 2 a short. */
typedef struct TexToolRow { /* field names derived */
    char *label;
    float min;
    float max;
    float step;
    int type;
    void *var;
    int _18;
} TexToolRow; /* derived name */

/* One print per row type (was a nested function; m and col are passed in) */
static inline void printInt(int i, TexToolRow *m, unsigned int *col) /* derived name */
{
    debug_PrintfDummy(10, i * 9 + 46, col[i == toolRow], "%s:%d", m[i].label, *(int *)m[i].var);
}

static inline void printShort(int i, TexToolRow *m, unsigned int *col) /* derived name */
{
    debug_PrintfDummy(10, i * 9 + 46, col[i == toolRow], "%s:%d", m[i].label, *(short *)m[i].var);
}

static inline void printFloat(int i, TexToolRow *m, unsigned int *col) /* derived name */
{
    debug_PrintfDummy(10, i * 9 + 46, col[i == toolRow], "%s:%f", m[i].label, *(float *)m[i].var);
}

static int tex_Tool(int *tno)
{
    TexToolRow m[17] = {
        {"SELTEX", 0.0f, (float)(texCount - 1), 1.0f, 0, tno},
        {"SCRL-U", -1.0f, 1.0f, 1e-05f, 1, &toolExt.scrlU},
        {"SCRL-V", -1.0f, 1.0f, 1e-05f, 1, &toolExt.scrlV},
        {"AMP-U ", -1.0f, 1.0f, 0.01f, 1, &toolExt.ampU},
        {"AMP-V ", -1.0f, 1.0f, 0.01f, 1, &toolExt.ampV},
        {"CS-BGN", 0.0f, 255.0f, 1.0f, 0, &toolExt.csBgn},
        {"CS-END", 0.0f, 255.0f, 1.0f, 0, &toolExt.csEnd},
        {"CS-SPD", -120.0f, 120.0f, 1.0f, 0, &toolExt.csSpd},
        {"CS-STP", -127.0f, 127.0f, 1.0f, 0, &toolExt.csStp},
        {"SHINE ", 0.0f, 3.0f, 1.0f, 0, &toolExt.shine},
        {"SMPMAG", 0.0f, 1.0f, 1.0f, 0, &toolExt.smpMag},
        {"SMPMIN", 0.0f, 5.0f, 1.0f, 0, &toolExt.smpMin},
        {"TEXFNC", 0.0f, 3.0f, 1.0f, 0, &toolExt.texFnc},
        {"ALPTST", 0.0f, 128.0f, 1.0f, 0, &toolExt.alpTst},
        {"ALPFAI", 0.0f, 3.0f, 1.0f, 0, &toolExt.alpFai},
        {"MIPMAPK", -2047.0f, 0.0f, 1.0f, 2, &toolExt.mipmapK},
        {"MIPMAPL", 0.0f, 3.0f, 1.0f, 2, &toolExt.mipmapL},
    };
    /* the step multiplier the shoulder button scales by ten at a time */
    static int stepScale = 1; /* derived name */
    unsigned int col[2] = {0xFFFFFF00, 0xFFC0C000};

    int cnt = 0;
    int chg = 0;
    int ret = 0;
    int i;
    TexData *rec;

    for (i = 0; i < texCount; i++) {
        if (texTable[i].rec.ext.animated != 0) {
            cnt++;
        }
    }
    if (cnt == 0) {
        return -1;
    }
    tex_printTexture(*tno);
    while (texTable[*tno].rec.ext.animated == 0) {
        *tno = *tno + 1;
        if (texCount - 1 < *tno) {
            *tno = 0;
        }
    }
    rec = &texTable[*tno].rec;
    toolExt = texTable[*tno].rec.ext.file;
    if (rec->clut.vramSize != 0) {
        tex_dispClut((unsigned char *)rec->clut.addr + 0x20, rec->clut.vramSize < 4);
    }
    debug_PrintfDummy(0x90, 0x2E, col[0], "/%d Name:%s x:x%d", cnt, TEX_NAME_ARG(rec), stepScale);
    switch (m[toolRow].type) {
    case 0:
    case 2:
        if (m[toolRow].type == 0) {
            if (pad[0].rep & 0x2000) {
                *(int *)m[toolRow].var =
                    (int)((float)*(int *)m[toolRow].var + m[toolRow].step * stepScale);
                chg = 1;
            } else if (pad[0].rep & 0x8000) {
                *(int *)m[toolRow].var =
                    (int)((float)*(int *)m[toolRow].var - m[toolRow].step * stepScale);
                chg = -1;
            }
            if (m[toolRow].max < (float)*(int *)m[toolRow].var) {
                *(int *)m[toolRow].var = (int)m[toolRow].min;
            }
            if ((float)*(int *)m[toolRow].var < m[toolRow].min) {
                *(int *)m[toolRow].var = (int)m[toolRow].max;
            }
        } else {
            if (pad[0].rep & 0x2000) {
                *(short *)m[toolRow].var =
                    (short)(int)((float)*(short *)m[toolRow].var + m[toolRow].step * stepScale);
                chg = 1;
            } else if (pad[0].rep & 0x8000) {
                *(short *)m[toolRow].var =
                    (short)(int)((float)*(short *)m[toolRow].var - m[toolRow].step * stepScale);
                chg = -1;
            }
            if (m[toolRow].max < (float)*(short *)m[toolRow].var) {
                *(short *)m[toolRow].var = (short)(int)m[toolRow].min;
            }
            if ((float)*(short *)m[toolRow].var < m[toolRow].min) {
                *(short *)m[toolRow].var = (short)(int)m[toolRow].max;
            }
        }
        if (chg != 0) {
            if (toolRow == 0) {
                /* case -1 breaks and case 1 runs off the end into the one
                 * return */
                switch (chg) {
                case -1:
                    while (texTable[*tno].rec.ext.animated == 0) {
                        *tno = *tno - 1;
                        if (*tno < 0) {
                            *tno = texCount - 1;
                        }
                    }
                    break;
                case 1:
                    while (texTable[*tno].rec.ext.animated == 0) {
                        *tno = *tno + 1;
                        if (texCount - 1 < *tno) {
                            *tno = 0;
                        }
                    }
                }
                return 0;
            }
            malloc_MemCpy((char *)rec->clut.addr + 0x20, rec->ext.clutOrg, rec->pic.clutSize);
            malloc_MemCpy(rec->ext.clutA, rec->ext.clutOrg, rec->pic.clutSize);
            malloc_MemCpy(rec->ext.clutB, rec->ext.clutOrg, rec->pic.clutSize);
            rec->ext.clutFrame = 0;
#ifdef ICO_RD
            texHost.serial[*tno] = ++texHost.nextSerial;
#endif
        }
        toolMakeRegs(rec, texTable[*tno].rec.ext.level);
        break;
    case 1:
        if (pad[0].rep & 0x2000) {
            *(float *)m[toolRow].var = *(float *)m[toolRow].var + m[toolRow].step * stepScale;
        }
        if (pad[0].rep & 0x8000) {
            *(float *)m[toolRow].var = *(float *)m[toolRow].var - m[toolRow].step * stepScale;
        }
        if (pad[0].rep & 0x10) {
            *(float *)m[toolRow].var = 0.0f;
        }
        if (m[toolRow].max < *(float *)m[toolRow].var) {
            *(float *)m[toolRow].var = m[toolRow].min;
        }
        if (*(float *)m[toolRow].var < m[toolRow].min) {
            *(float *)m[toolRow].var = m[toolRow].max;
        }
        break;
    }
    if (rec->ext.animated != 0) {
        for (i = 0; i < 17; i++) {
            switch (m[i].type) {
            case 0:
                printInt(i, m, col);
                break;
            case 1:
                printFloat(i, m, col);
                break;
            case 2:
                printShort(i, m, col);
                break;
            }
        }
        ret = (pad[0].flags & 0x40) ? -1 : 0;
        if (pad[0].rep & 0x1000) {
            toolRow--;
            stepScale = 1;
        }
        if (pad[0].rep & 0x4000) {
            toolRow++;
            stepScale = 1;
        }
        if (toolRow < 0) {
            toolRow = 16;
        }
        if (16 < toolRow) {
            toolRow = 0;
        }
        if (pad[0].flags & 0x20) {
            stepScale = stepScale * 10;
        }
        if (1000 < stepScale) {
            stepScale = 1;
        }
    } else {
        toolRow = 0;
    }
    if (toolExt.scrlU == 0.0f) {
        rec->uv.uOfs = 0.0f;
    }
    if (toolExt.scrlV == 0.0f) {
        rec->uv.vOfs = 0.0f;
    }
    if (toolExt.ampU == 0.0f && toolExt.ampV == 0.0f) {
        rec->ext.frame = 0;
    }
    texTable[*tno].rec.ext.file = toolExt;
    return ret;
}

/* tex_ListTool's short names: per TIM2 image type, per CLUT type and per
   user-header state */
static char *imageTypeName[] = {"NON", "D16", "D24", "D32", "C-4", "C-8"}; /* derived name */

static char *clutTypeName[] = {"--", "16", "24", "32"}; /* derived name */

static char *headerName[] = {" ", "\x80"}; /* derived name */

/* tex_ListTool's state: whether a row is open in tex_Tool, and the texture
   number tex_Tool edits. */
static int listEditing = 0; /* derived name */

static int listTexNo = 0; /* derived name */

static inline void remakeSampling(TexData *t) /* derived name */
{
    int mmag = 1;
    int mmin = GlobalStageSetting.texSampleMode;

    if (t->ext.animated != 0) {
        mmag = t->ext.file.smpMag;
        mmin = t->ext.file.smpMin;
    }
    t->pkt.tex1.data = (t->pkt.tex1.data & ~0xE0) | (mmag << 5) | (mmin << 6);
}

int tex_ListTool(void)
{
    int total;
    int sum;
    int i;
    int j;
    int row;
    int top;
    int end;
    int ret = 0;

    if (listEditing != 0) {
        listEditing = tex_Tool(&listTexNo) == 0;
        return 0;
    }
    total = 0;
    tex_printTexture(listTexNo);

    /* "Texture List [%d] PUSH '\x80' TO EDIT US." */
    debug_PrintfDummy(10, 50, 0xFFFFFF00, "Texture List [%d] PUSH '\200' TO EDIT US.", listTexNo);
    debug_PrintfDummy(10, 58, 0xFF800000, "No.              Name   Size MIP IMG CL US");

    for (i = 0; i < texCount; i++) {
        TexData *t = &texTable[i].rec;

        sum = 0;
        for (j = 0; j < t->levelNum; j++) {
            sum += t->pic.totalSize >> (j * 2);
        }
        total += sum;
    }

    top = listTexNo > 5 ? listTexNo : 6;
    if (texCount - 7 < top) {
        top = texCount - 7;
    }
    end = top + 7;
    row = 2;

    for (i = top - 6; i < end; i++) {
        TexData *t = &texTable[i].rec;

        sum = 0;
        for (j = 0; j < t->levelNum; j++) {
            sum += t->pic.totalSize >> (j * 2);
        }

        if (i == listTexNo) {
            debug_PrintfDummy(10, row * 8 + 50, 0xFF808000, "%03d%18s%7d:%1d/%1d:%s:%s:%s",
                              listTexNo, TEX_NAME_ARG(t), sum,
                              texTable[listTexNo].rec.ext.level + 1, t->levelNum,
                              imageTypeName[t->pic.imageType], clutTypeName[t->pic.clutType & 0x3F],
                              headerName[t->ext.animated]);
        } else {
            debug_PrintfDummy(10, row * 8 + 50, 0xFFFFFF00, "%03d%18s%7d:%1d/%1d:%s:%s:%s", i,
                              TEX_NAME_ARG(t), sum, texTable[i].rec.ext.level + 1, t->levelNum,
                              imageTypeName[t->pic.imageType], clutTypeName[t->pic.clutType & 0x3F],
                              headerName[t->ext.animated]);
        }
        row++;
    }

    debug_PrintfDummy(10, row * 8 + 50, 0xFF800000, "   %17s %7d ", "TotalTextureSize", total);

    if ((pad[0].flags & 0x80) != 0) {
        TexEntry *e = &texTable[listTexNo];
        TexData *t = &e->rec;

        if (++e->rec.ext.level >= t->levelNum) {
            e->rec.ext.level = 0;
        }
        remakeSampling(t);
    }

    if ((pad[0].rep & 0x4000) != 0) {
        listTexNo = listTexNo + 1;
        if (texCount - 1 < listTexNo) {
            listTexNo = 0;
        }
    }
    if ((pad[0].rep & 0x1000) != 0) {
        listTexNo = listTexNo - 1;
        if (listTexNo < 0) {
            listTexNo = texCount - 1;
        }
    }
    if ((pad[0].flags & 0x20) != 0) {
        listEditing = 1;
    }
    if ((pad[0].flags & 0x40) != 0) {
        ret = -1;
    }
    if (ret != 0) {
        listTexNo = 0;
    }
    return ret;
}

int tex_GetTWTH(int size)
{
    return getTWTH(size);
}

int tex_InitTexture(char *name, void *pkt)
{
    return tex_initTextureSub(name, pkt);
}

int tex_LoadTexture(char *name)
{
    return tex_LoadTexturePart(name, 0);
}

/* the name lookup, which tex_SetUVScroll inlines */
static inline int getTextureNo(const char *name) /* derived name */
{
    int i;
    int ret = -1;

    for (i = 0; i < texCount; i++) {
        if (texTable[i].rec.ext.used) {
            if (strcmp(name, texTable[i].rec.name) == 0) {
                ret = i;
                break;
            }
        }
    }
    return ret;
}

int tex_GetTextureNo(const char *name)
{
    return getTextureNo(name);
}

TexData *tex_GetTextureData(int idx)
{
    return getTextureData(idx);
}

char *tex_GetTextureName(int idx)
{
    return texTable[idx].rec.name;
}

void tex_SetSamplingType(TexData *tex, int mag, int min)
{
    tex->pkt.tex1.data = (tex->pkt.tex1.data & ~(long long)0xE0) | (mag << 5) | (min << 6);
}

TexExt *tex_GetTexExtData(int idx)
{
    return &texTable[idx].rec.ext;
}

short tex_GetVramFreeAddress(int pri)
{
    return vramPri[pri].texAddr;
}

void tex_UpdateMipMapLevel(float lv)
{
    int i;
    for (i = 0; i < texCount; i++) {
        TexData *tex = &texTable[i].rec;
        int mxl = tex->levelNum;
        int k, l;
        int mmag, mmin;
        if (tex->ext.animated != 0) {
            k = tex->ext.file.mipmapK;
            l = tex->ext.file.mipmapL;
            mmag = tex->ext.file.smpMag;
            mmin = tex->ext.file.smpMin;
        } else {
            k = -165;
            l = 0;
            mmag = 1;
            mmin = GlobalStageSetting.texSampleMode;
        }
        if (ICO_NTSCAUG6JUN26) {
            k = k * lv / 80.0f; /* the 2001 builds scale the mipmap K by the level */
        }
        tex->pkt.tex1.data = ((long long)(mxl - 1) << 2) | ((long long)mmag << 5) |
                             ((long long)mmin << 6) | ((long long)l << 19) | ((long long)k << 32);
    }
}

void tex_LockHeadTBP(int tbp, int pri)
{
    headTbp[pri] = tbp;
    resetVramPri(pri);
}

void tex_UnlockHeadTBP(int pri)
{
    headTbp[pri] = 0;
    resetVramPri(pri);
}

void tex_ResetVramPri(int pri)
{
    resetVramPri(pri);
}

int tex_GetTextureNum(void)
{
    return texCount;
}

static void tex_SetUVScroll_jun26(const char *name, float u, float v, float su, float sv, float ou,
                                  float ov, int limitOn)
{
    int no = getTextureNo(name);
    TexData *tex = getTextureData(no);
    TexExt *ext = &tex->ext;
    TexUV *uv = &tex->uv;

    if (ext->animated != 0) {
        ext->file.scrlU = su;
        ext->file.scrlV = sv;
        uv->uOfs = u;
        uv->vOfs = v;
        ext->uLimit = ou;
        ext->vLimit = ov;
        ext->limitOn = limitOn;
        ext->frame = 0;
        debug_StdPrintfDummy("%s u:%f v:%f ul:%f vl:%f\n", name, uv->uOfs, uv->vOfs, ext->uLimit,
                             ext->vLimit);
    }
}

/* the int flag is the last parameter, after the six floats */
void tex_SetUVScroll(const char *name, float u, float v, float su, float sv, float ou, float ov,
                     int limitOn)
{
    if (ICO_JUN26) {
        tex_SetUVScroll_jun26(name, u, v, su, sv, ou, ov, limitOn);
        return;
    }
    int no = getTextureNo(name);
    TexData *tex = getTextureData(no);
    TexExt *ext = &tex->ext;
    TexUV *uv = &tex->uv;

    if (ext->animated != 0) {
        ext->file.scrlU = su;
        ext->file.scrlV = sv;
        ext->frame = 0;
        uv->uOfs = u;
        uv->vOfs = v;
        ext->uLimit = ou;
        ext->vLimit = ov;
        ext->limitOn = limitOn;
    }
}

void tex_Init(void)
{
    int i;

#ifdef ICO_RD
    /* GifPacket.c's decoder binds TEX0 through the cache */
    gif_HostSetTex0Resolver(texHostResolve);
#endif
    tex_ResetVram();
    texCount = 0;
    if (texTableReady == 0) {
        for (i = 199; i >= 0; i--) {
            texTable[i].rec.ext.partition = 1;
        }
        texTableReady = 1;
    } else {
        while (texTable[texCount].rec.ext.partition == 0) {
            texCount++;
        }
    }
}

int tex_RemakeRegistersSampleMin(int arg)
{
    int count = texCount;
    int i;
    for (i = 0; i < count; i++) {
        TexData *b = &texTable[i].rec;
        int min = GlobalStageSetting.texSampleMode;
        int mag = 1;
        if (b->ext.animated != 0) {
            mag = b->ext.file.smpMag;
            min = b->ext.file.smpMin;
        }
        b->pkt.tex1.data = (b->pkt.tex1.data & ~0xE0) | (mag << 5) | (min << 6);
    }
    return 0;
}
