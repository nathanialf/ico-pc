/* rd_fog_test.c: the depth fog of fog_DrawFog.
 *
 * ZFog.c with the 2D layer (GifPacket.c, DisplayList.c, DmaPacket.c),
 * compiled as the window build has them (ICO_HOST, ICO_RD); the rest of the
 * game is stubbed below.  No disc data.
 *
 * CPU only:
 *   s  the Z byte: a small model of GS local memory (the PSMCT32, PSMZ32
 *      and PSMT4 page, block and column layouts of the GS User's Manual)
 *      runs fog_DrawFog's transfers (the Z buffer PSMZ32 -> PSMCT32 at
 *      0x2800, then the PSMT4 8-pixel copies x 16+32j -> 24+32j of every
 *      band) over a 512 x 512 Z buffer of arbitrary 32-bit values, and
 *      reads the copy as PSMT8H: every pixel's index equals bits 16..23 of
 *      its Z (without the PSMT4 copies it would be bits 24..31);
 *   c  the CLUT: the storage order fog_MakeFogClut writes, read through the
 *      CSM1 lookup (index n at storage n with bits 3 and 4 swapped), is the
 *      logical table clut[255 - i] = f(i), and ZFog.c's host path passes
 *      exactly that table to rd_post;
 *   r  the recording, in list 4: fog_DrawFog's register writes as rd state in packet
 *      order, the RD_POST_FOG record (sprite corners, UVs, RGBAQ, Z, LUT),
 *      the fogOffsetA sprite and the restores.
 * On a Vulkan device (exit 77 without one, after the CPU checks):
 *   p  a 16 x 16 grid of quads at known GS Z (fog indices 0..255 spread
 *      over the cells, Z above 0xFFFFFF, the 0xFFFFFF tie, the clear at Z
 *      0) is fogged by fog_DrawFog; every pixel equals the CPU reference
 *      (index = Z >> 16 where Z <= 0xFFFFFF, LUT, MODULATE by the strength,
 *      the GS LERP with As, alpha As) within 1 LSB per blend; with
 *      fogOffsetA the flat quad on top within 2;
 *   d  the fog frame dumped, loaded and replayed again gives the same pixels;
 *      replayed once more on each other way of reading the depth the device
 *      has (rd_fog_path.c: in place, a copy of the depth, the path of
 *      tile-based GPUs and D24S8, and the depth's words through a buffer)
 *      it gives the same pixels byte for byte.  rd_fog_local runs the whole
 *      test with the depth read inside the scene pass from the start
 *      (ICO_RD_FOG_PATH=local: the profile's local read on a device with
 *      it), so case d compares every other path with it; rd_fog_depth_copy
 *      runs the whole test with the copy from the start (ICO_RD_DEPTH_COPY=1),
 *      rd_fog_buffer and rd_fog_buffer_d24s8 with the buffer path
 *      (ICO_RD_FOG_PATH=buffer), and the D24S8 runs start in place
 *      (ICO_RD_DEPTH_COPY=0), so the compare runs on the 24-bit depth too;
 *   e  the edge at 2x: list 0's SCENE target carries the frame head's half
 *      pixel (RD_TARGET_HALF_Y, as on PC every frame), a near band over the
 *      far clear, fog_DrawFog in list 4; the fogged pixels are exactly the
 *      clear's pixels of the same frame drawn without the fog, so the fog's
 *      edge sits on the geometry's row at both edges of the band (the fog
 *      sprite reads the depth texel under each pixel: with the half pixel
 *      it stood one row off at 2x);
 *   a  above 1x, at 2x: a depth ramp across SCENE (one Z a GS column, the
 *      table's sloped part crossed with Z bits 8..15 varying), fogged at
 *      strength 0x60; every texel's alpha is the CPU formula
 *      (above1x_ref.c a1x_fog: the entries n and n + 1 interpolated by Z
 *      bits 8..15, MODULATE, the 8x8 ordered dither from the target's
 *      centre texel) exactly, the colour the LERP by it within 2 LSB (the
 *      fixed-function blend's rounding, as case 1), and
 *      the draws counted (g_rd.above1xDraws); the 1x cases above count
 *      none.  On a 24-bit depth the depth's step can read back one GS Z
 *      unit low, so there the formula at Z - 256 is accepted too.
 * The same checks and tolerances hold on a 24-bit depth buffer
 * (rd_fog_d24s8 and rd_fog_nodual_d24s8: ICO_VK_FAKE_D24S8=1, the Vulkan
 * fallback of a phone GPU without a sampled D32S8): there Z is stored in
 * steps of 256 GS units (2^-32 scale), so bits 16..23 survive except
 * within one step of an index boundary, which the cells stay 0x400 away
 * from; the tie and a Z 64 below it round (to nearest) up to the step at 2^24.
 * Every pipeline created is enumerated; no validation errors; no stubbed
 * command replayed. */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "above1x_ref.h"
#include "rd_fog_one.h"
#include "rd_internal.h"
#include "rd_jitter.h"
#include "shader_consts.h"
#include "vk/rhi_vk.h"
/* the game's side */
#include "typedef.h"
#include "DisplayList.h"
#include "DmaPacket.h"
#include "GifHost.h"
#include "GifPacket.h"
#include "ZFog.h"
#include "debug.h"
#include "main.h"
#include "../../include/ico_frame.h"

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

/* ------------------------------------------------- what the files import */
int ScreenWidth = 512, ScreenHeight = 512;
/* GsBase.c's native frame: 4:3 */
IcoFrame gsFrame = {512, 512, 8, 512.0f, 4.0f / 3.0f};
float center_X = 2048.0f, center_Y = 2048.0f;
int screenOffsetX, screenOffsetY;
int fbKeep;
void *ios_partition_common;
void *dmaVif;
char *matrixptr;
int debug_font_flag;
int debug_fullscreen_effect = 1;
/* video_options.c's Fog switch */
static int s_fogSwitch = 1;

int ico_video_effect_fog(void)
{
    return s_fogSwitch;
}

int ico_video_effect_cinematic_bars(void)
{
    return 1;
}

StageSetting GlobalStageSetting;
PadState pad[16];

static unsigned char s_heap[8u << 20] __attribute__((aligned(16)));

static size_t s_heapAt;

static void *zalloc(size_t n)
{
    n = (n + 15) & ~(size_t)15;
    if (s_heapAt + n > sizeof(s_heap)) {
        printf("test heap exhausted\n");
        abort();
    }
    void *p = s_heap + s_heapAt;
    s_heapAt += n ? n : 16;
    memset(p, 0, n);
    return p;
}

void *iosMallocDebug(void *part, int size, const char *file, int line)
{
    (void)part, (void)file, (void)line;
    return zalloc((size_t)size);
}

void iosFree(void *p)
{
    (void)p;
}

void *mallocseki(int size)
{
    return zalloc((size_t)size);
}

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

void debug_Printf(int a, int b, unsigned int c, const char *fmt, ...)
{
    (void)a, (void)b, (void)c, (void)fmt;
}

void debug_PrintfDummy(int x, int y, unsigned int col, const char *fmt, ...)
{
    (void)x, (void)y, (void)col, (void)fmt;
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

float GetTableSin(short angle)
{
    return sinf((float)angle * (3.14159265f / 32768.0f));
}

float GetTableCos(short angle)
{
    return cosf((float)angle * (3.14159265f / 32768.0f));
}

void FlushCache(int op)
{
    (void)op;
}

void sceDmaSend(void *ch, void *addr)
{
    (void)ch, (void)addr;
}

static int s_vramAllocs, s_vramResets;

int tex_AllocVramAuto(int kind, int size)
{
    (void)kind, (void)size;
    s_vramAllocs++;
    return 0x3F00;
}

/* Texture.c's resetVramPri selects the list it resets (dl_SetDLPriority,
   Texture.c:1804): that is what puts the fog into list 4 */
void tex_ResetVramPri(int pri)
{
    CHECK(pri == 4, "fog_DrawFog resets list 4's VRAM bookkeeping, got %d", pri);
    dl_SetDLPriority(pri);
    s_vramResets++;
}

/* the EE word arena (eeword.h) */
static unsigned char s_arena[1 << 12] __attribute__((aligned(16)));

unsigned char *ico_arena_cached_base = s_arena;

unsigned char *ico_arena_base(void)
{
    return s_arena;
}

int ico_arena_contains(const void *p, __SIZE_TYPE__ n)
{
    const unsigned char *c = p;
    return c >= s_arena && c + n <= s_arena + sizeof(s_arena);
}

#define W 512
#define H 512

/* ================================================== (s) the GS swizzle
 * GS local memory: 4 MB, 8 KB pages of 32 blocks of 256 bytes, each block
 * four 64-byte columns (GS User's Manual, "Local Memory": page, block and
 * column arrangements).  The tables are the documented arrangements: block
 * number at each block position of a page, and the word (PSMCT32/Z32) or
 * nibble (PSMT4) of a column at each pixel position of the column.  The
 * PSMT4 column (32 x 4 pixels, 128 nibbles) is given for the even column
 * (rows 0..3) and the odd column (rows 4..7); nibble n of a column is
 * nibble n & 7 (bits 4 (n & 7) .. +3) of the column's word n >> 3, and the
 * column's word k is the one the PSMCT32 column table numbers k.  Checked
 * against the swizzle visualiser of T. Krinkle (gist bd6c6e17...), whose
 * tables agree with the manual's figures. */
static uint32_t s_vram[1u << 20];

/* PSMCT32: 8 x 4 blocks of 8 x 8 pixels per 64 x 32 page */
static const uint8_t kPageCT32[4][8] = {{0, 1, 4, 5, 16, 17, 20, 21},
                                        {2, 3, 6, 7, 18, 19, 22, 23},
                                        {8, 9, 12, 13, 24, 25, 28, 29},
                                        {10, 11, 14, 15, 26, 27, 30, 31}};

/* PSMZ32: the same page shape, other block numbers */
static const uint8_t kPageZ32[4][8] = {{24, 25, 28, 29, 8, 9, 12, 13},
                                       {26, 27, 30, 31, 10, 11, 14, 15},
                                       {16, 17, 20, 21, 0, 1, 4, 5},
                                       {18, 19, 22, 23, 2, 3, 6, 7}};

/* PSMT4: 4 x 8 blocks of 32 x 16 pixels per 128 x 128 page (the PSMCT16
 * arrangement) */
static const uint8_t kPageT4[8][4] = {{0, 2, 8, 10},    {1, 3, 9, 11},    {4, 6, 12, 14},
                                      {5, 7, 13, 15},   {16, 18, 24, 26}, {17, 19, 25, 27},
                                      {20, 22, 28, 30}, {21, 23, 29, 31}};

/* PSMCT32 / PSMZ32 column: 8 x 2 pixels, the word of each */
static const uint8_t kColCT32[2][8] = {{0, 1, 4, 5, 8, 9, 12, 13}, {2, 3, 6, 7, 10, 11, 14, 15}};

/* PSMT4 column: 32 x 4 pixels, the nibble of each; rows 0..3 even columns,
 * 4..7 odd columns */
static const uint8_t kColT4[8][32] = {
    {0, 8,  32, 40, 64, 72, 96,  104, 2, 10, 34, 42, 66, 74, 98,  106,
     4, 12, 36, 44, 68, 76, 100, 108, 6, 14, 38, 46, 70, 78, 102, 110},
    {16, 24, 48, 56, 80, 88, 112, 120, 18, 26, 50, 58, 82, 90, 114, 122,
     20, 28, 52, 60, 84, 92, 116, 124, 22, 30, 54, 62, 86, 94, 118, 126},
    {65, 73, 97,  105, 1, 9,  33, 41, 67, 75, 99,  107, 3, 11, 35, 43,
     69, 77, 101, 109, 5, 13, 37, 45, 71, 79, 103, 111, 7, 15, 39, 47},
    {81, 89, 113, 121, 17, 25, 49, 57, 83, 91, 115, 123, 19, 27, 51, 59,
     85, 93, 117, 125, 21, 29, 53, 61, 87, 95, 119, 127, 23, 31, 55, 63},
    {64, 72, 96,  104, 0, 8,  32, 40, 66, 74, 98,  106, 2, 10, 34, 42,
     68, 76, 100, 108, 4, 12, 36, 44, 70, 78, 102, 110, 6, 14, 38, 46},
    {80, 88, 112, 120, 16, 24, 48, 56, 82, 90, 114, 122, 18, 26, 50, 58,
     84, 92, 116, 124, 20, 28, 52, 60, 86, 94, 118, 126, 22, 30, 54, 62},
    {1, 9,  33, 41, 65, 73, 97,  105, 3, 11, 35, 43, 67, 75, 99,  107,
     5, 13, 37, 45, 69, 77, 101, 109, 7, 15, 39, 47, 71, 79, 103, 111},
    {17, 25, 49, 57, 81, 89, 113, 121, 19, 27, 51, 59, 83, 91, 115, 123,
     21, 29, 53, 61, 85, 93, 117, 125, 23, 31, 55, 63, 87, 95, 119, 127}};

enum { PSMCT32 = 0x00, PSMT8H = 0x1B, PSMT4 = 0x14, PSMZ32 = 0x30 };

/* word address of a 32-bit pixel; bp in blocks (64 words), bw in units of
 * 64 pixels (one PSMCT32 page across) */
static uint32_t addr32(int psm, uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    const uint8_t (*page)[8] = psm == PSMZ32 ? kPageZ32 : kPageCT32;
    const uint32_t pg = (y >> 5) * bw + (x >> 6);
    const uint32_t blk = page[(y >> 3) & 3][(x >> 3) & 7];
    const uint32_t col = (y >> 1) & 3;
    return (bp + pg * 32 + blk) * 64 + col * 16 + kColCT32[y & 1][x & 7];
}

/* nibble address of a PSMT4 pixel (a PSMT4 page is 128 pixels across, two
 * units of bw) */
static uint32_t addr4(uint32_t bp, uint32_t bw, uint32_t x, uint32_t y)
{
    const uint32_t pg = (y >> 7) * (bw >> 1) + (x >> 7);
    const uint32_t blk = kPageT4[(y >> 4) & 7][(x >> 5) & 3];
    const uint32_t col = (y >> 2) & 3;
    return ((bp + pg * 32 + blk) * 64 + col * 16) * 8 + kColT4[(col & 1) * 4 + (y & 3)][x & 31];
}

static uint32_t rd4(uint32_t a)
{
    return (s_vram[a >> 3] >> ((a & 7) * 4)) & 0xF;
}

static void wr4(uint32_t a, uint32_t v)
{
    const uint32_t sh = (a & 7) * 4;
    s_vram[a >> 3] = (s_vram[a >> 3] & ~(0xFu << sh)) | ((v & 0xF) << sh);
}

/* BITBLTBUF/TRXPOS/TRXREG/TRXDIR 2: a local-to-local transfer, pixel by
 * pixel in raster order */
static void transfer(int spsm, uint32_t sbp, uint32_t sbw, uint32_t sx, uint32_t sy, int dpsm,
                     uint32_t dbp, uint32_t dbw, uint32_t dx, uint32_t dy, uint32_t w, uint32_t h)
{
    for (uint32_t y = 0; y < h; y++) {
        for (uint32_t x = 0; x < w; x++) {
            if (spsm == PSMT4) {
                wr4(addr4(dbp, dbw, dx + x, dy + y), rd4(addr4(sbp, sbw, sx + x, sy + y)));
            } else {
                s_vram[addr32(dpsm, dbp, dbw, dx + x, dy + y)] =
                    s_vram[addr32(spsm, sbp, sbw, sx + x, sy + y)];
            }
        }
    }
}

static uint32_t hash32(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7FEB352Du;
    x ^= x >> 15;
    x *= 0x846CA68Bu;
    x ^= x >> 16;
    return x;
}

static void checkSwizzle(void)
{
    static uint32_t z[H][W];
    memset(s_vram, 0, sizeof(s_vram));
    /* the scene's Z buffer: ZBUF ZBP 0xC0 (block 0x1800), PSMZ32, 512 wide */
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            z[y][x] = hash32(y * W + x + 1);
            s_vram[addr32(PSMZ32, 0x1800, W / 64, x, y)] = z[y][x];
        }
    }
    /* fog_DrawFog's second packet: the Z buffer into 0x2800 as PSMCT32 */
    transfer(PSMZ32, 0x1800, W / 64, 0, 0, PSMCT32, 0x2800, W / 64, 0, 0, W, H);
    /* the PSMCT32 copy read before the PSMT4 copies: index = bits 24..31 */
    int before = 0;
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            before += (s_vram[addr32(PSMCT32, 0x2800, W / 64, x, y)] >> 24) == (z[y][x] >> 24);
        }
    }
    CHECK(before == W * H, "the PSMCT32 copy holds Z pixel for pixel: %d of %d", before, W * H);
    /* per 32-line band i (ScreenHeight / 32 of them), four PSMT4 copies of an
     * 8-pixel column at x 16 + 32 j to x 24 + 32 j, buffer width 2 (128
     * PSMT4 pixels), base i * ScreenWidth / 2 + 0x2800, ScreenWidth / 2 * 4
     * lines */
    for (uint32_t i = 0; i < H / 32; i++) {
        for (uint32_t j = 0; j < 4; j++) {
            const uint32_t bp = i * (W / 2) + 0x2800;
            transfer(PSMT4, bp, 2, 16 + j * 32, 0, PSMT4, bp, 2, 16 + j * 32 + 8, 0, 8, W / 2 * 4);
        }
    }
    /* TEX0: TBP 0x2800, TBW ScreenWidth / 64, PSMT8H: the top byte of each
     * PSMCT32 word */
    int byte2 = 0, other = 0;
    for (uint32_t y = 0; y < H; y++) {
        for (uint32_t x = 0; x < W; x++) {
            const uint32_t w = s_vram[addr32(PSMCT32, 0x2800, W / 64, x, y)];
            const uint32_t idx = w >> 24;
            byte2 += idx == ((z[y][x] >> 16) & 0xFF);
            /* the rest of the word: bytes 0..2 of Z unchanged */
            other += (w & 0xFFFFFF) == (z[y][x] & 0xFFFFFF);
        }
    }
    CHECK(byte2 == W * H, "PSMT8H index = Z bits 16..23 at %d of %d pixels", byte2, W * H);
    CHECK(other == W * H, "Z bytes 0..2 untouched at %d of %d pixels", other, W * H);
    static const uint32_t pts[][2] = {{0, 0},   {7, 1},   {8, 0},    {16, 2},   {24, 3},
                                      {63, 31}, {64, 32}, {200, 77}, {511, 511}};
    for (size_t k = 0; k < sizeof(pts) / sizeof(pts[0]); k++) {
        const uint32_t x = pts[k][0], y = pts[k][1];
        const uint32_t w = s_vram[addr32(PSMCT32, 0x2800, W / 64, x, y)];
        printf("  (s) pixel (%3u,%3u): Z %08X  PSMT8H index %02X  (Z >> 16) & 0xFF %02X\n", x, y,
               z[y][x], w >> 24, (z[y][x] >> 16) & 0xFF);
    }
    printf("  (s) index = Z bits 16..23 at %d of %d pixels (bits 24..31 before the PSMT4 copies)\n",
           byte2, W * H);
}

/* ===================================================== (c) the CLUT */
static const int kFog[3][9] = {
    /* on, R, G, B, A, offsetA, near, far, strength */
    {1, 200, 150, 100, 250, 0, 40, 200, 0x80},
    {1, 90, 120, 230, 128, 0x30, 10, 120, 0xFF},
    {1, 200, 150, 100, 250, 0, 40, 200, 0x60}, /* (a) above 1x */
};

static void setFog(int k)
{
    GlobalStageSetting.fogOn = kFog[k][0];
    GlobalStageSetting.fogColR = kFog[k][1];
    GlobalStageSetting.fogColG = kFog[k][2];
    GlobalStageSetting.fogColB = kFog[k][3];
    GlobalStageSetting.fogColA = kFog[k][4];
    GlobalStageSetting.fogOffsetA = kFog[k][5];
    GlobalStageSetting.fogNear = kFog[k][6];
    GlobalStageSetting.fogFar = kFog[k][7];
    GlobalStageSetting.fogStrength = kFog[k][8];
}

/* the logical table: entry 255 - i is f(i) (fog_MakeFogClut) */
static void logicalLut(int k, uint8_t lut[256 * 4])
{
    const int near = kFog[k][6], far = kFog[k][7], a = kFog[k][4];
    for (int i = 0; i < 256; i++) {
        float v;
        if (i <= near) {
            v = 0.0f;
        } else if (i > far) {
            v = (float)(a / 2);
        } else {
            v = (float)(a * (i - near) / (far - near) / 2);
        }
        uint8_t *e = &lut[(255 - i) * 4];
        e[0] = (uint8_t)kFog[k][1];
        e[1] = (uint8_t)kFog[k][2];
        e[2] = (uint8_t)kFog[k][3];
        e[3] = (uint8_t)(int)v;
    }
}

/* fogClutPacket is static in ZFog.c: the CLUT words are found in the packet
 * fog_DrawFog's first DMA would send; on the host the packet is not sent,
 * so the storage order is read back from the table ZFog.c hands rd_post and
 * from a CSM1 lookup of an independently swizzled copy */
static void checkClut(int k, const uint8_t *got)
{
    uint8_t want[256 * 4];
    logicalLut(k, want);
    CHECK(memcmp(got, want, sizeof(want)) == 0,
          "case %d: the LUT ZFog.c passes is the logical "
          "table clut[255 - i] = f(i) in index order",
          k);
    /* CSM1: the storage order fog_MakeFogClut writes (the middle 8-entry
     * blocks of every 32 traded), looked up as the GS does (index n at
     * storage entry n with bits 3 and 4 swapped) */
    uint32_t stor[256];
    for (int i = 0; i < 8; i++) {
        for (int j = 0; j < 2; j++) {
            for (int kk = 0; kk < 2; kk++) {
                for (int l = 0; l < 8; l++) {
                    const uint8_t *e = &want[(i * 32 + j * 16 + kk * 8 + l) * 4];
                    stor[i * 32 + kk * 16 + j * 8 + l] = (uint32_t)e[0] | ((uint32_t)e[1] << 8) |
                                                         ((uint32_t)e[2] << 16) |
                                                         ((uint32_t)e[3] << 24);
                }
            }
        }
    }
    int same = 0;
    for (int n = 0; n < 256; n++) {
        const int x = (n & 7) | ((n & 0x10) >> 1), y = ((n >> 4) & 0xE) | ((n >> 3) & 1);
        const uint32_t w = stor[y * 16 + x];
        same += w == ((uint32_t)got[n * 4] | ((uint32_t)got[n * 4 + 1] << 8) |
                      ((uint32_t)got[n * 4 + 2] << 16) | ((uint32_t)got[n * 4 + 3] << 24));
    }
    CHECK(same == 256, "case %d: CSM1 lookup of the storage order = the LUT at %d of 256", k, same);
}

/* ================================================= (r) the recording */
static const RdCmd *nextCmd(const RdCmdList *cl, uint32_t *i, uint8_t type, const char *what)
{
    while (*i < cl->count && cl->cmds[*i].type == RDC_NOP) {
        (*i)++;
    }
    if (*i >= cl->count) {
        CHECK(0, "list ends before %s", what);
        return NULL;
    }
    const RdCmd *c = &cl->cmds[(*i)++];
    CHECK(c->type == type, "%s: command %u has type %u, expected %u", what, *i - 1, c->type, type);
    return c->type == type ? c : NULL;
}

static void expectTest(const RdCmdList *cl, uint32_t *i, uint64_t gs, const char *what)
{
    const RdCmd *c = nextCmd(cl, i, RDC_TEST, what);
    const RdTestState t = rd_test_from_gs(gs);
    CHECK(c && c->b[0] == t.ate && c->b[1] == t.atst && c->b[2] == t.aref && c->b[3] == t.afail &&
              c->b[4] == t.date && c->b[5] == t.zte && c->b[6] == t.ztst,
          "%s: TEST 0x%llx", what, (unsigned long long)gs);
}

static void expect1(const RdCmdList *cl, uint32_t *i, uint8_t type, int v, const char *what)
{
    const RdCmd *c = nextCmd(cl, i, type, what);
    CHECK(c && c->b[0] == (uint8_t)v, "%s: %d, got %d", what, v, c ? c->b[0] : -1);
}

static void expectScene(const RdCmdList *cl, uint32_t *i, const char *what)
{
    const RdCmd *c = nextCmd(cl, i, RDC_TARGET, what);
    const uint32_t s = rd_target(RD_TARGET_SCENE).id;
    CHECK(c && c->u[0] == s && c->u[1] == s && c->u[2] == (W | (H << 16)) &&
              c->b[0] == RD_TARGET_OFFSET,
          "%s: SCENE with its depth, %ux%u", what, W, H);
}

static uint8_t s_lutSeen[256 * 4];

/* fog_DrawFog in list 4 of a frame of its own; the commands checked */
static void checkRecording(int k)
{
    setFog(k);
    fog_MakeFogClut();
    dl_SetDLPriority(3); /* where shadow_Draw leaves it */
    const int resets = s_vramResets;
    fog_DrawFog();
    CHECK(dl_GetPri() == 4, "the fog is recorded in list 4");
    CHECK(s_vramResets == resets + 1, "tex_ResetVramPri(4) kept on the host");
    dl_Swap();
    const RdFrame *f = rd__last_frame();
    const RdCmdList *cl = &f->lists[4];
    uint32_t i = 0;
    /* skip the list defaults rd_begin_frame records */
    while (i < cl->count && cl->cmds[i].type != RDC_TARGET) {
        i++;
    }
    expectScene(cl, &i, "FRAME 0x40");
    expect1(cl, &i, RDC_PABE, 0, "PABE 0");
    const RdCmd *c = nextCmd(cl, &i, RDC_ALPHA, "ALPHA");
    CHECK(c && c->b[0] == RD_BLEND_LERP_AS && c->b[1] == 128, "ALPHA 0x44 FIX 128");
    c = nextCmd(cl, &i, RDC_TEXTURE, "TEX0");
    const RdTexRec *tr = c ? rd__tex_rec(c->u[0]) : NULL;
    CHECK(tr && tr->kind == RD_TEXKIND_TARGET && tr->target == rd_target(RD_TARGET_SCENE).id &&
              tr->view == RD_VIEW_DEPTH && c->b[0] == RD_TEXFN_MODULATE && c->b[1] == RD_TCC_RGBA,
          "TEX0: SCENE's depth view, MODULATE, TCC RGBA");
    expect1(cl, &i, RDC_ZWRITE, RD_ZWRITE_OFF, "ZBUF ZMSK");
    expectTest(cl, &i, 0x50000, "TEST 0x50000");
    c = nextCmd(cl, &i, RDC_FILTER, "TEX1 0");
    CHECK(c && c->b[0] == RD_FILTER_NEAREST && c->b[1] == RD_FILTER_NEAREST, "TEX1 0: nearest");
    expect1(cl, &i, RDC_ABE, 1, "PRIM 0x156 ABE");
    expect1(cl, &i, RDC_SHADE, 0, "PRIM 0x156 flat");
    c = nextCmd(cl, &i, RDC_POST_STUB, "the fog sprite");
    if (c) {
        CHECK(c->b[0] == RD_POST_FOG, "RD_POST_FOG");
        RdPostRec r;
        memcpy(&r, f->payload + c->u[1], sizeof(r));
        CHECK(r.rgba[0] == 0x80 && r.rgba[1] == 0x80 && r.rgba[2] == 0x80 &&
                  r.rgba[3] == (uint8_t)kFog[k][8] && r.z == 0xFFFFFF,
              "RGBAQ (0x80, 0x80, 0x80, fogStrength), Z 0xFFFFFF");
        CHECK(r.rect[0] == (float)(0x8000 - W / 2 * 16) &&
                  r.rect[1] == (float)(0x8000 - H / 2 * 16) &&
                  r.rect[2] == (float)(0x8000 + W / 2 * 16) &&
                  r.rect[3] == (float)(0x8000 + H / 2 * 16),
              "corners (%g,%g)-(%g,%g)", r.rect[0], r.rect[1], r.rect[2], r.rect[3]);
        CHECK(r.uv[0] == 8.0f && r.uv[1] == 8.0f && r.uv[2] == (float)(8 + W * 16) &&
                  r.uv[3] == (float)(8 + H * 16),
              "UV 0.5 .. W + 0.5");
        CHECK(r.lutOffset != ~0u, "LUT in the payload");
        if (r.lutOffset != ~0u) {
            memcpy(s_lutSeen, f->payload + r.lutOffset, sizeof(s_lutSeen));
            checkClut(k, s_lutSeen);
        }
    }
    c = nextCmd(cl, &i, RDC_FILTER, "TEX1 0x60");
    CHECK(c && c->b[0] == RD_FILTER_LINEAR && c->b[1] == RD_FILTER_LINEAR, "TEX1 0x60: linear");
    if (kFog[k][5] > 0) {
        expectTest(cl, &i, 0x30000, "TEST 0x30000");
        expect1(cl, &i, RDC_ABE, 1, "PRIM 0x446 ABE");
        expect1(cl, &i, RDC_SHADE, 0, "PRIM 0x446 flat");
        nextCmd(cl, &i, RDC_TEXTURE_OFF, "PRIM 0x446 TME off");
        c = nextCmd(cl, &i, RDC_SCREEN, "the fogOffsetA sprite");
        if (c) {
            const RdScreenVtx *v = (const RdScreenVtx *)(f->payload + c->u[0]);
            CHECK(c->b[0] == RD_PRIM_SPRITES && c->u[1] == 2 && v[1].z == 0xFFFFFFFFu &&
                      v[1].rgba[0] == kFog[k][1] && v[1].rgba[1] == kFog[k][2] &&
                      v[1].rgba[2] == kFog[k][3] && v[1].rgba[3] == kFog[k][5] &&
                      v[0].x == 0x8000 - W / 2 * 16 && v[1].x == 0x8000 + W / 2 * 16,
                  "fogOffsetA sprite: fog colour, alpha fogOffsetA, Z 0xFFFFFFFF, full scene");
        }
        expectTest(cl, &i, 0x50000, "TEST 0x50000 again");
    }
    expect1(cl, &i, RDC_ZWRITE, RD_ZWRITE_ON, "ZBUF write on");
    expectScene(cl, &i, "FRAME 0x40 with the field offset");
    /* fogOn 0: nothing */
    GlobalStageSetting.fogOn = 0;
    dl_SetDLPriority(3);
    const uint32_t b3 = rd__rec_frame() ? rd__rec_frame()->lists[3].count : 0;
    const uint32_t b4 = rd__rec_frame() ? rd__rec_frame()->lists[4].count : 0;
    fog_DrawFog();
    CHECK(rd__rec_frame() && rd__rec_frame()->lists[3].count == b3 &&
              rd__rec_frame()->lists[4].count == b4 && dl_GetPri() == 3,
          "fogOn 0 records nothing");
    dl_Swap();
    /* Options > Effects > Fog off records nothing either, and no
       RD_POST_FOG */
    setFog(k);
    s_fogSwitch = 0;
    dl_SetDLPriority(3);
    const uint32_t o3 = rd__rec_frame() ? rd__rec_frame()->lists[3].count : 0;
    const uint32_t o4 = rd__rec_frame() ? rd__rec_frame()->lists[4].count : 0;
    fog_DrawFog();
    CHECK(rd__rec_frame() && rd__rec_frame()->lists[3].count == o3 &&
              rd__rec_frame()->lists[4].count == o4 && dl_GetPri() == 3,
          "fog off records nothing");
    dl_Swap();
    {
        const RdFrame *g = rd__last_frame();
        int fogs = 0;
        for (int l = 0; l < RD_LIST_COUNT; l++) {
            for (uint32_t j = 0; j < g->lists[l].count; j++) {
                fogs += g->lists[l].cmds[j].type == RDC_POST_STUB &&
                        g->lists[l].cmds[j].b[0] == RD_POST_FOG;
            }
        }
        CHECK(fogs == 0, "fog off: no RD_POST_FOG (%d)", fogs);
    }
    s_fogSwitch = 1;
}

/* ===================================================== (p) the pixels */
#define CELLS 16
#define CELL (W / CELLS)

static uint32_t s_cellZ[CELLS * CELLS];

static uint8_t s_cellCol[CELLS * CELLS][4];

static const uint8_t kClear[4] = {30, 60, 90, 0x80};

/* cell Z: indices 0..255 spread over most cells, the low 16 bits kept
 * 0x400 away from the index boundaries (the D32F depth carries Z to 256
 * near 2^24, D24S8 to 256 everywhere); some cells above 0xFFFFFF (not
 * fogged), one at the 0xFFFFFF tie and one 64 below it (fogged: GEQUAL;
 * on D24S8 both round to the step at 2^24, above the tie), a few left at
 * the clear's Z 0 (index 0) */
static void buildCells(void)
{
    for (int k = 0; k < CELLS * CELLS; k++) {
        const uint32_t h = hash32((uint32_t)k + 77);
        uint32_t z;
        if (k % 17 == 5) {
            z = 0x01000400u + (h & 0x0FFFFF00u); /* above 0xFFFFFF */
        } else if (k == 200) {
            z = 0xFFFFFFu; /* the tie */
        } else if (k == 201) {
            z = 0xFFFFC0u; /* below the tie, in its 24-bit step */
        } else if (k % 31 == 3) {
            z = 0; /* not drawn: the clear */
        } else {
            const uint32_t idx = (uint32_t)(k * 37 + 11) & 0xFF;
            z = (idx << 16) | (0x0400u + (h & 0xF7FFu));
        }
        s_cellZ[k] = z;
        s_cellCol[k][0] = (uint8_t)(h >> 8);
        s_cellCol[k][1] = (uint8_t)(h >> 16);
        s_cellCol[k][2] = (uint8_t)(h >> 24);
        s_cellCol[k][3] = 0x40;
    }
}

static RdScreenVtx sv(int px, int py, uint32_t z, const uint8_t *rgba)
{
    RdScreenVtx v;
    memset(&v, 0, sizeof(v));
    v.x = (2048 - W / 2 + px) * 16;
    v.y = (2048 - H / 2 + py) * 16;
    v.z = z;
    v.q = 1.0f;
    memcpy(v.rgba, rgba, 4);
    return v;
}

static void recordScene(int k)
{
    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), W, H, RD_TARGET_OFFSET);
    rd_clear_target(rd_target(RD_TARGET_SCENE), kClear, 1, 0);
    rd_texture_off();
    rd_abe(0);
    rd_test_gs(0x30000);
    rd_z_write(1);
    rd_fba(0);
    for (int c = 0; c < CELLS * CELLS; c++) {
        if (s_cellZ[c] == 0) {
            continue;
        }
        const int x = (c % CELLS) * CELL, y = (c / CELLS) * CELL;
        RdScreenVtx v[2] = {sv(x, y, s_cellZ[c], s_cellCol[c]),
                            sv(x + CELL, y + CELL, s_cellZ[c], s_cellCol[c])};
        rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_WORLD, 0, 0);
    }
    setFog(k);
    fog_MakeFogClut();
    dl_SetDLPriority(3);
    fog_DrawFog();
    dl_Swap();
}

/* the GS LERP (Cs - Cd) * A >> 7 + Cd, arithmetic shift, clamped */
static int lerp(int cs, int cd, int a)
{
    int v = (((cs - cd) * a) >> 7) + cd;
    return v < 0 ? 0 : (v > 255 ? 255 : v);
}

static uint8_t s_px[W * H * 4];

static void checkPixels(int k, int tol, const char *what)
{
    uint8_t lut[256 * 4];
    logicalLut(k, lut);
    int maxd = 0, bad = 0, fogged = 0;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            const int c = (y / CELL) * CELLS + x / CELL;
            const uint32_t z = s_cellZ[c];
            int want[4];
            const uint8_t *src = z ? s_cellCol[c] : kClear;
            for (int ch = 0; ch < 4; ch++) {
                want[ch] = src[ch];
            }
            if (z <= 0xFFFFFFu) {
                /* PSMT8H index of the Z copy: Z bits 16..23 */
                const uint8_t *t = &lut[((z >> 16) & 0xFF) * 4];
                int as = (t[3] * kFog[k][8]) >> 7;
                as = as > 255 ? 255 : as;
                /* the fixed-function blend stops the factor at 1.0; the
                 * exact blend (rd_dst_read.c) is the GS's, As past 0x80
                 * overshooting */
                const int fa =
                    rd_blend_exact() != RD_BLEND_EXACT_OFF ? as : (as > 0x80 ? 0x80 : as);
                for (int ch = 0; ch < 3; ch++) {
                    want[ch] = lerp((t[ch] * 0x80) >> 7, want[ch], fa);
                }
                want[3] = as;
                fogged++;
            }
            if (kFog[k][5] > 0) {
                for (int ch = 0; ch < 3; ch++) {
                    want[ch] = lerp(kFog[k][1 + ch], want[ch], kFog[k][5]);
                }
                want[3] = kFog[k][5];
            }
            const uint8_t *g = &s_px[(y * W + x) * 4];
            int d = 0;
            for (int ch = 0; ch < 4; ch++) {
                const int e = abs((int)g[ch] - want[ch]);
                d = e > d ? e : d;
            }
            maxd = d > maxd ? d : maxd;
            if (d > tol) {
                if (bad < 5) {
                    printf("  pixel (%d,%d) Z %08X: got %u %u %u %u, want %d %d %d %d\n", x, y, z,
                           g[0], g[1], g[2], g[3], want[0], want[1], want[2], want[3]);
                }
                bad++;
            }
        }
    }
    printf("  (p) %s: %d fogged pixels, max difference %d LSB (tolerance %d)\n", what, fogged, maxd,
           tol);
    CHECK(bad == 0, "%s: %d pixels beyond %d LSB", what, bad, tol);
}

static bool readScene(uint8_t *dst)
{
    uint32_t w = 0, h = 0;
    bool ok = rd__read_target(rd_target(RD_TARGET_SCENE), dst, (size_t)W * H * 4, &w, &h) &&
              w == W && h == H;
    CHECK(ok, "SCENE readback");
    return ok;
}

static void checkDump(void)
{
    const char *path = "rd_fog_test.rddump";
    CHECK(rd__dump_frame(rd__last_frame(), path), "dump the fog frame");
    RdFrame g;
    memset(&g, 0, sizeof(g));
    if (!rd__load_frame(path, &g)) {
        CHECK(0, "load the fog frame");
        return;
    }
    static uint8_t again[W * H * 4];
    CHECK(rd__replay_frame(&g, 0, false), "replay the loaded frame");
    rhi_wait_idle();
    if (readScene(again)) {
        int diff = 0;
        for (size_t i = 0; i < sizeof(again); i++) {
            diff += again[i] != s_px[i];
        }
        printf("  (d) dump -> load -> replay: %d bytes differ\n", diff);
        CHECK(diff == 0, "the replayed dump equals the recorded frame");
    }
    /* the other ways of reading the depth: the same pixels */
    const int start = g_rd.fogPath;
    for (int p = 0; p < RD_FOG_PATH_COUNT; p++) {
        if (p == start || !rd__fog_path_supported(p)) {
            continue;
        }
        rd__set_fog_path(p);
        CHECK(rd__replay_frame(&g, 0, false), "replay the loaded frame on the %s path",
              rd__fog_path_name(p));
        rhi_wait_idle();
        if (readScene(again)) {
            int diff = 0;
            for (size_t i = 0; i < sizeof(again); i++) {
                diff += again[i] != s_px[i];
            }
            printf("  (d) the fog on the %s path: %d bytes differ from %s\n", rd__fog_path_name(p),
                   diff, rd__fog_path_name(start));
            CHECK(diff == 0, "the fog on the %s path equals the fog on %s", rd__fog_path_name(p),
                  rd__fog_path_name(start));
        }
    }
    rd__set_fog_path(start);
    rd__frame_free(&g);
    remove(path);
}

/* ============================================ (e) the edge at 2x */
#define EDGE_S 2
#define EDGE_Z 0x40000000u /* above 0xFFFFFF: not fogged */

static uint8_t s_edge[2][W * EDGE_S * H * EDGE_S * 4];

/* a near band over the clear, under the frame head's half pixel, and the
 * fog of case 0 when fog is set */
static void recordEdge(int fog)
{
    static const uint8_t band[4] = {220, 40, 40, 0x80};
    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), W, H,
                  RD_TARGET_OFFSET | RD_TARGET_HALF_Y);
    rd_clear_target(rd_target(RD_TARGET_SCENE), kClear, 1, 0);
    rd_texture_off();
    rd_abe(0);
    rd_test_gs(0x30000);
    rd_z_write(1);
    rd_fba(0);
    RdScreenVtx v[2] = {sv(64, 100, EDGE_Z, band), sv(448, 200, EDGE_Z, band)};
    v[0].y += 4; /* rows from 100.25 to 200.25 GS pixels */
    v[1].y += 4;
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_WORLD, 0, 0);
    s_fogSwitch = fog;
    setFog(0);
    fog_MakeFogClut();
    dl_SetDLPriority(3);
    fog_DrawFog();
    dl_Swap();
    s_fogSwitch = 1;
}

static bool readEdge(uint8_t *dst)
{
    uint32_t w = 0, h = 0;
    const bool ok = rd__read_target(rd_target(RD_TARGET_SCENE), dst,
                                    (size_t)W * EDGE_S * H * EDGE_S * 4, &w, &h) &&
                    w == W * EDGE_S && h == H * EDGE_S;
    CHECK(ok, "SCENE readback at %dx (%ux%u)", EDGE_S, w, h);
    return ok;
}

static void checkEdge(void)
{
    recordEdge(0);
    if (!readEdge(s_edge[0])) {
        return;
    }
    recordEdge(1);
    if (!readEdge(s_edge[1])) {
        return;
    }
    const uint32_t tw = W * EDGE_S, th = H * EDGE_S;
    int bad = 0, top = -1, bottom = -1, fogTop = -1, fogBottom = -1;
    for (uint32_t y = 0; y < th; y++) {
        for (uint32_t x = 0; x < tw; x++) {
            const uint8_t *a = &s_edge[0][(y * tw + x) * 4];
            const uint8_t *b = &s_edge[1][(y * tw + x) * 4];
            const int clear = a[0] == kClear[0] && a[1] == kClear[1] && a[2] == kClear[2];
            const int fogged = memcmp(a, b, 4) != 0;
            if (x == tw / 2) {
                if (!clear) {
                    top = top < 0 ? (int)y : top;
                    bottom = (int)y;
                }
                if (!fogged) {
                    fogTop = fogTop < 0 ? (int)y : fogTop;
                    fogBottom = (int)y;
                }
            }
            if (clear != fogged) {
                if (bad < 5) {
                    printf("  (e) pixel (%u,%u): %s, %s\n", x, y, clear ? "the clear" : "the band",
                           fogged ? "fogged" : "not fogged");
                }
                bad++;
            }
        }
    }
    printf("  (e) %dx: the band covers rows %d..%d, the unfogged rows are %d..%d\n", EDGE_S, top,
           bottom, fogTop, fogBottom);
    CHECK(top >= 0 && fogTop == top && fogBottom == bottom,
          "%dx: the fog's edge rows %d..%d, the band's %d..%d", EDGE_S, fogTop, fogBottom, top,
          bottom);
    CHECK(bad == 0, "%dx: %d pixels fogged where the band is or unfogged where the clear is",
          EDGE_S, bad);
}

/* ============================================ (a) above 1x */
#define RAMP_S 2

static uint8_t s_ramp[W * RAMP_S * H * RAMP_S * 4];

/* GS column c's Z: entries 0x37 .. 0xD7 (the table's slope at case 2's
 * near and far) across the frame, bits 8..15 stepping by 0x50 */
static uint32_t rampZ(int c)
{
    return 0x370000u + (uint32_t)c * 0x5000u;
}

/* not 0: every texel at this GS Z (case j's flat quad), else the ramp */
static uint32_t s_flatZ;

static void recordRamp(void)
{
    dl_SetDLPriority(0);
    rd_set_target(rd_target(RD_TARGET_SCENE), rd_target(RD_TARGET_SCENE), W, H, RD_TARGET_OFFSET);
    rd_clear_target(rd_target(RD_TARGET_SCENE), kClear, 1, 0);
    rd_texture_off();
    rd_abe(0);
    rd_test_gs(0x30000);
    rd_z_write(1);
    rd_fba(0);
    for (int c = 0; c < W; c++) {
        const uint32_t z = s_flatZ ? s_flatZ : rampZ(c);
        RdScreenVtx v[2] = {sv(c, 0, z, kClear), sv(c + 1, H, z, kClear)};
        rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_WORLD, 0, 0);
    }
    setFog(2);
    fog_MakeFogClut();
    dl_SetDLPriority(3);
    fog_DrawFog();
    dl_Swap();
}

/* the alpha of texel (x, y) of the ramp at GS Z z (a1x_fog) */
static uint32_t rampAlpha(const uint8_t *lut, uint32_t z, uint32_t x, uint32_t y, uint32_t tw,
                          uint32_t th)
{
    const uint32_t n = (z >> 16) & 0xFFu, f = (z >> 8) & 0xFFu;
    const uint32_t lo = lut[n * 4 + 3], hi = lut[(n < 255u ? n + 1u : 255u) * 4 + 3];
    return a1x_fog(lo, hi, f, (uint32_t)kFog[2][8], a1x_bayer8(x - tw / 2u, y - th / 2u));
}

static void checkRamp(void)
{
    const uint32_t before = g_rd.above1xDraws;
    recordRamp();
    uint32_t w = 0, h = 0;
    const uint32_t tw = W * RAMP_S, th = H * RAMP_S;
    if (!rd__read_target(rd_target(RD_TARGET_SCENE), s_ramp, sizeof(s_ramp), &w, &h) || w != tw ||
        h != th) {
        CHECK(0, "SCENE readback at %dx (%ux%u)", RAMP_S, w, h);
        return;
    }
    CHECK(g_rd.above1xDraws > before, "%dx: the fog counted above 1x (%u)", RAMP_S,
          g_rd.above1xDraws - before);
    uint8_t lut[256 * 4];
    logicalLut(2, lut);
    const bool d24 = rd__depth_unorm_steps() > 0.0f;
    int bad = 0, badRgb = 0, levels[256] = {0}, distinct = 0, low = 0;
    for (uint32_t y = 0; y < th; y++) {
        for (uint32_t x = 0; x < tw; x++) {
            const uint32_t z = rampZ((int)(x / RAMP_S));
            const uint8_t *g = &s_ramp[(y * tw + x) * 4];
            uint32_t a = rampAlpha(lut, z, x, y, tw, th);
            if (g[3] != a && d24 && g[3] == rampAlpha(lut, z - 256u, x, y, tw, th)) {
                a = g[3];
                low++;
            }
            if (g[3] != a) {
                if (bad < 5) {
                    printf("  (a) texel (%u,%u) Z %08X: alpha %u, the formula %u\n", x, y, z, g[3],
                           a);
                }
                bad++;
            }
            levels[g[3]]++;
            for (int ch = 0; ch < 3; ch++) {
                const int want = lerp(kFog[2][1 + ch], kClear[ch], (int)a);
                if (abs((int)g[ch] - want) > 2) {
                    if (badRgb < 5) {
                        printf("  (a) texel (%u,%u) channel %d: %u, want %d\n", x, y, ch, g[ch],
                               want);
                    }
                    badRgb++;
                }
            }
        }
    }
    for (int v = 0; v < 256; v++) {
        distinct += levels[v] > 0;
    }
    printf("  (a) %dx: %u texels, %d alpha values, %d beyond the formula, %d colours beyond 2 "
           "LSB%s\n",
           RAMP_S, tw * th, distinct, bad, badRgb, d24 ? " (24-bit depth)" : "");
    if (low) {
        printf("  (a) %d texels at the formula for Z - 256 (the 24-bit step)\n", low);
    }
    CHECK(bad == 0, "%dx: %d texels' alpha beyond the formula", RAMP_S, bad);
    CHECK(badRgb == 0, "%dx: %d texels' colour beyond 2 LSB", RAMP_S, badRgb);
}

/* (j) the dither's phase follows the frame's jitter (issue 203): a flat quad
 * at a Z between two LUT entries that differ, fogged at 2x with the scene
 * jittered by 0, 0 (SCENE byte for byte as without a jitter) and by real
 * jitters, inside the (-0.5, 0.5) texel range FSR's sequence takes (the
 * fixture's fraction chosen so the pattern has period 8, jitterFixtureOk): the Bayer
 * cell moves by floor(jitter * 16 + 0.5) cells, so every interior texel at
 * jitter (0.25, 0) is the 0, 0 picture's 4 texels to the right, at (0.125, 0)
 * 2, at (-0.25, 0) 4 to the left and at (0, 0.25) 4 down, each alpha the
 * formula's at the moved cell.  The 0, 0 picture has more than one level and
 * differs from itself moved 2 and 4 texels (the test could not pass on a
 * constant, or on a jitter that left the cell where it was: the index at the
 * pixel less the jitter floored back to the same cell for every jitter under
 * half a texel) */
/* case j's fixture check on the CPU: the alpha a1x_fog gives over the 8x8
 * Bayer sheet at entries n, n + 1 and fraction f has two levels and differs
 * from itself shifted 2 and 4 cells in x and in y */
static bool jitterFixtureOk(const uint8_t *lut, uint32_t n, uint32_t f)
{
    const uint32_t lo = lut[n * 4 + 3], hi = lut[(n < 255u ? n + 1u : 255u) * 4 + 3];
    uint32_t a[8][8];
    bool two = false;
    for (uint32_t y = 0; y < 8; y++) {
        for (uint32_t x = 0; x < 8; x++) {
            a[y][x] = a1x_fog(lo, hi, f, (uint32_t)kFog[2][8], a1x_bayer8(x, y));
            two |= a[y][x] != a[0][0];
        }
    }
    if (!two) {
        return false;
    }
    static const uint32_t kShift[] = {2, 4};
    for (int k = 0; k < 2; k++) {
        bool dx = false, dy = false;
        for (uint32_t y = 0; y < 8; y++) {
            for (uint32_t x = 0; x < 8; x++) {
                dx |= a[y][x] != a[y][(x + kShift[k]) & 7u];
                dy |= a[y][x] != a[(y + kShift[k]) & 7u][x];
            }
        }
        if (!dx || !dy) {
            return false;
        }
    }
    return true;
}

static void checkJitter(void)
{
    static const struct {
        float jx, jy;
        int dx, dy;
    } kCase[] = {
        {0.25f, 0.0f, 4, 0}, {0.125f, 0.0f, 2, 0}, {-0.25f, 0.0f, -4, 0}, {0.0f, 0.25f, 0, 4}};

    enum { NCASE = sizeof(kCase) / sizeof(kCase[0]), M = 8 };

    uint8_t lut[256 * 4];
    logicalLut(2, lut);
    /* the fixture: entries n, n + 1 and a fraction f whose alpha pattern
     * (a1x_fog over the 8x8 Bayer sheet) has period 8 in both axes, at f
     * and at f - 1 (the 24-bit depth's step): a shift of 2 or 4 cells
     * changes it.  A fraction near 1/2 lights every other cell (gs_bayer8's
     * top bit is (x ^ y) & 1: a checkerboard), which shifts of 2 and 4
     * leave as it was */
    uint32_t n = 0x37, f = 0;
    for (; n < 255 && f == 0; n++) {
        if (lut[n * 4 + 3] == lut[(n + 1) * 4 + 3]) {
            continue;
        }
        for (uint32_t c = 2; c < 256 && f == 0; c++) {
            f = jitterFixtureOk(lut, n, c) && jitterFixtureOk(lut, n, c - 1) ? c : 0;
        }
        if (f) {
            break;
        }
    }
    CHECK(f != 0, "(j) no LUT entries and fraction give a dither of period 8");
    if (f == 0) {
        return;
    }
    printf("  (j) the fixture: entries %u and %u (alpha %u, %u) at the fraction %u/256\n", n, n + 1,
           lut[n * 4 + 3], lut[(n + 1) * 4 + 3], f);
    const uint32_t z = (n << 16) | (f << 8), tw = W * RAMP_S, th = H * RAMP_S;
    static uint8_t img[2 + NCASE][W * RAMP_S * H * RAMP_S * 4];
    uint32_t w = 0, h = 0;
    bool ok = true;
    s_flatZ = z;
    rd__frame_jitter_clear();
    recordRamp();
    ok &= rd__read_target(rd_target(RD_TARGET_SCENE), img[0], sizeof(img[0]), &w, &h);
    rd__frame_jitter_set(0.0f, 0.0f);
    recordRamp();
    ok &= rd__read_target(rd_target(RD_TARGET_SCENE), img[1], sizeof(img[1]), &w, &h);
    for (int c = 0; c < NCASE; c++) {
        rd__frame_jitter_set(kCase[c].jx, kCase[c].jy);
        recordRamp();
        ok &= rd__read_target(rd_target(RD_TARGET_SCENE), img[2 + c], sizeof(img[0]), &w, &h);
    }
    rd__frame_jitter_clear();
    s_flatZ = 0;
    if (!ok || w != tw || h != th) {
        CHECK(0, "(j) SCENE readback (%ux%u)", w, h);
        return;
    }
    CHECK(memcmp(img[0], img[1], tw * th * 4) == 0, "(j) jitter 0, 0 differs from no jitter");
    const bool d24 = rd__depth_unorm_steps() > 0.0f;
    int levels[256] = {0}, distinct = 0, moved2 = 0, moved4 = 0;
    for (uint32_t y = M; y < th - M; y++) {
        for (uint32_t x = M; x < tw - M; x++) {
            const uint8_t *a = &img[0][(y * tw + x) * 4];
            levels[a[3]]++;
            moved2 += memcmp(a, &img[0][(y * tw + x + 2) * 4], 4) != 0;
            moved4 += memcmp(a, &img[0][(y * tw + x + 4) * 4], 4) != 0;
        }
    }
    for (int v = 0; v < 256; v++) {
        distinct += levels[v] > 0;
    }
    printf("  (j) %d alpha levels at 0, 0; %d interior texels the pattern moved 2 texels "
           "changes, %d moved 4\n",
           distinct, moved2, moved4);
    CHECK(distinct >= 2, "(j) the flat quad's fog has %d levels (no dither to follow)", distinct);
    CHECK(moved2 > 0 && moved4 > 0, "(j) the pattern is the same 2 or 4 texels over (the test "
                                    "could not tell)");
    for (int c = 0; c < NCASE; c++) {
        const int dx = kCase[c].dx, dy = kCase[c].dy;
        int bad = 0, badFormula = 0, same = 0;
        for (uint32_t y = M; y < th - M; y++) {
            for (uint32_t x = M; x < tw - M; x++) {
                const uint32_t sx = (uint32_t)((int)x + dx), sy = (uint32_t)((int)y + dy);
                const uint8_t *b = &img[2 + c][(y * tw + x) * 4];
                bad += memcmp(b, &img[0][(sy * tw + sx) * 4], 4) != 0;
                same += memcmp(b, &img[0][(y * tw + x) * 4], 4) == 0;
                badFormula += b[3] != rampAlpha(lut, z, sx, sy, tw, th) &&
                              (!d24 || b[3] != rampAlpha(lut, z - 256u, sx, sy, tw, th));
            }
        }
        const uint32_t interior = (tw - 2 * M) * (th - 2 * M);
        printf("  (j) jitter %.3f, %.3f: %d interior texels not the 0, 0 picture moved %d, %d "
               "cells, %d beyond the formula at the moved cell, %u of %u as at 0, 0\n",
               (double)kCase[c].jx, (double)kCase[c].jy, bad, dx, dy, badFormula, (unsigned)same,
               (unsigned)interior);
        CHECK(bad == 0, "(j) jitter %.3f, %.3f: %d texels are not the 0, 0 pattern moved %d, %d",
              (double)kCase[c].jx, (double)kCase[c].jy, bad, dx, dy);
        CHECK(badFormula == 0,
              "(j) jitter %.3f, %.3f: %d texels beyond the formula at the moved "
              "cell",
              (double)kCase[c].jx, (double)kCase[c].jy, badFormula);
        CHECK((uint32_t)same < interior, "(j) jitter %.3f, %.3f: the pattern did not move",
              (double)kCase[c].jx, (double)kCase[c].jy);
    }
}

static void checkPipelines(void)
{
    static RdPipeKeyInt keys[RD_PIPELINE_REACHABLE_MAX];
    const uint32_t n = rd__enumerate_reachable(keys, RD_PIPELINE_REACHABLE_MAX);
    CHECK(n < RD_PIPELINE_REACHABLE_MAX, "reachable pipelines %u", n);
    int fog = 0, fogWords = 0;
    for (uint32_t i = 0; i < rd__pipeline_count(); i++) {
        const RdPipeKeyInt *k = rd__pipeline_key_at(i);
        int found = 0;
        for (uint32_t j = 0; j < n && j < RD_PIPELINE_REACHABLE_MAX; j++) {
            found |= rd__pipe_key_equal(&keys[j], k);
        }
        fog += k->fs == RD_FS_FOG;
        fogWords += k->fs == RD_FS_FOG_BUFFER;
        CHECK(found, "created pipeline %u (prog %u vs %u fs %u blend %u) is not enumerated", i,
              k->gs.program, k->vs, k->fs, k->gs.blend);
    }
    printf("  pipelines: %u created (%d fog, %d fog on the buffer path), %u reachable\n",
           rd__pipeline_count(), fog, fogWords, n);
    /* the fog's LERP takes a colour and an alpha pass in the
     * two-pass blend fallback (rd_fog_nodual), with either fragment shader
     * the paths case d replayed took; the exact blend (rd_dst_read.c)
     * computes it in the shader in one pass either way */
    /* with dynamic blend state the two passes share one pipeline
     * (rd__key_dynamic_normalise): one fog pipeline then too */
    const int wantFog =
        rd_no_dual() && rd_blend_exact() == RD_BLEND_EXACT_OFF && !g_rd.dynBlend ? 2 : 1;
    const bool sampled =
        rd__fog_path_supported(RD_FOG_INPLACE) || rd__fog_path_supported(RD_FOG_COPY);
    CHECK(fog == (sampled ? wantFog : 0), "%d fog pipeline(s), %d expected", fog, wantFog);
    CHECK(fogWords == (rd__fog_path_supported(RD_FOG_BUFFER) ? wantFog : 0),
          "%d fog pipeline(s) on the buffer path, %d expected", fogWords, wantFog);
}

/* ============================================ (o) the outer columns' probe
 * rd_fog_path.c's edge probe (issues 129 and 26).  On the CPU: the rows at
 * GS Z 0 of a pair of depth words a row (D32F bits and D24 steps), the
 * texel each GS column is read at (whole and fractional scales, Full
 * pixel's window leaving GS column 0 out), and the line of the first 8 and
 * last 8 GS columns they make, with each of the four places those columns
 * go (rd__scene_border_state: open, cropped, closed, Full pixel's window,
 * whose columns not held print "-").  On a device, Full pixel on at 4:3
 * (the frame its exact width, the reduction's border open): the cells'
 * scene with its few cells left at the clear's Z 0, two of them at the
 * frame's edges (cell 96 over GS columns 0..31, rows 192..223; cell 127
 * over 480..511, rows 224..255), fogged a few frames: the probe's line
 * gives 32 rows in each of the 16 columns and the left's run; with Full
 * pixel off (the run before) the probe runs too, and a line it logged says
 * the border is closed. */
static void checkEdgeLine(void)
{
    /* 10 rows of a pair of words, 16 bytes a row (a padded pitch) */
    uint8_t buf[10 * 16];
    memset(buf, 0xEE, sizeof(buf));
    const float half = 0.5f, zero = 0.0f;
    for (uint32_t y = 0; y < 10; y++) {
        memcpy(&buf[y * 16], y >= 3 && y <= 5 ? &zero : &half, 4);
        memcpy(&buf[y * 16 + 4], &half, 4);
    }
    RdFogEdgeColumn c[4];
    rd__fog_edge_column(buf, 16, 10, 0, false, 1.0f / 8589934592.0f, 0, &c[0]);
    rd__fog_edge_column(buf, 16, 10, 1, false, 1.0f / 8589934592.0f, 1, &c[1]);
    CHECK(c[0].zero == 3 && c[0].first == 3 && c[0].last == 5 && c[0].rows == 10 && c[1].zero == 0,
          "(o) D32F: column 0 at Z 0 in rows 3..5 (%u, %u..%u), column 1 none (%u)", c[0].zero,
          c[0].first, c[0].last, c[1].zero);
    /* D24: the low 24 bits, the top byte undefined */
    uint8_t b24[4 * 8];
    for (uint32_t y = 0; y < 4; y++) {
        const uint32_t w0 = y == 0 || y == 3 ? 0xAB000000u : 0x00000100u, w1 = 0x01000001u;
        memcpy(&b24[y * 8], &w0, 4);
        memcpy(&b24[y * 8 + 4], &w1, 4);
    }
    rd__fog_edge_column(b24, 8, 4, 0, true, 1.0f / 16777216.0f, 1662, &c[2]);
    rd__fog_edge_column(b24, 8, 4, 1, true, 1.0f / 16777216.0f, 1663, &c[3]);
    CHECK(c[2].zero == 2 && c[2].first == 0 && c[2].last == 3 && c[3].zero == 0,
          "(o) D24: column 1662 at Z 0 in rows 0 and 3 (%u, %u..%u), 1663 none (%u)", c[2].zero,
          c[2].first, c[2].last, c[3].zero);

    /* the texel each GS column is read at: its first, through the scale
       and Full pixel's crop; -1 where the target holds none of it */
    static const struct {
        float sx, ox;
        uint32_t tw;
        int32_t x, want;
    } kTexel[] = {
        {1.0f, 0.0f, 512, 0, 0},          {1.0f, 0.0f, 512, 7, 7},
        {1.0f, 0.0f, 512, 511, 511},      {1.0f, 0.0f, 512, 512, -1},
        {2.8125f, 0.0f, 2340, 1, 3},      {2.8125f, 0.0f, 2340, 7, 20},
        {2.8125f, 0.0f, 2340, 831, 2338}, {2.8125f, 0.0f, 2340, 832, -1},
        {2.0f, 3.0f, 1830, 0, -1}, /* the window: GS column 0 left out */
        {2.0f, 3.0f, 1830, 1, 0},         {2.0f, 3.0f, 1830, 2, 1},
        {2.0f, 3.0f, 1830, 916, 1829},    {2.0f, 3.0f, 1830, 917, -1},
    };

    for (size_t i = 0; i < sizeof(kTexel) / sizeof(kTexel[0]); i++) {
        const int32_t t = rd__fog_edge_texel(kTexel[i].sx, kTexel[i].ox, kTexel[i].tw, kTexel[i].x);
        CHECK(t == kTexel[i].want,
              "(o) GS column %d at %.4f x, crop %.1f, %u texels: texel %d, %d "
              "expected",
              kTexel[i].x, (double)kTexel[i].sx, (double)kTexel[i].ox, kTexel[i].tw, t,
              kTexel[i].want);
    }

    /* the line: the first 8 and last 8 GS columns, the left's first held
       column's run */
    RdFogEdgeColumn e[2 * RD_FOG_EDGE_COLS];
    for (int k = 0; k < 2 * RD_FOG_EDGE_COLS; k++) {
        memset(&e[k], 0, sizeof(e[k]));
        e[k].column = k < RD_FOG_EDGE_COLS ? (uint32_t)k : 832u - (uint32_t)(16 - k);
        e[k].rows = 10;
    }
    e[0] = c[0];
    e[14].zero = 1;
    e[14].first = e[14].last = 4;
    e[15].zero = 2;
    e[15].first = 0;
    e[15].last = 9;
    char line[512];
    static const uint8_t lut0[4] = {0xF0, 0xE8, 0xD0, 0x80};
    rd__fog_edge_line(line, sizeof(line), e, 832, 0.0f, RD_BORDER_OPEN, lut0);
    static const char *want =
        "fog: probe: outer columns: depth 0 per column [3 0 0 0 0 0 0 0] of 10 rows (rows 3..5) | "
        "[0 0 0 0 0 0 1 2]; frame 832 GS wide, crop 0.00 columns a side, border open at the "
        "frame's exact width: they reach the screen, SCENE repeats columns 2 and 829 over them "
        "before the glow, table entry 0 = F0E8D0";
    CHECK(strcmp(line, want) == 0, "(o) the line:\n  %s\n  wanted\n  %s", line, want);

    /* Full pixel's window: GS column 0 not held ("-"), the run is column 1's */
    RdFogEdgeColumn wv[2 * RD_FOG_EDGE_COLS];
    memcpy(wv, e, sizeof(wv));
    memset(&wv[0], 0, sizeof(wv[0]));
    wv[1].zero = 4;
    wv[1].first = 2;
    wv[1].last = 5;
    memset(&wv[15], 0, sizeof(wv[15]));
    rd__fog_edge_line(line, sizeof(line), wv, 912, 1.5f, RD_BORDER_WINDOW, NULL);
    static const char *wantWindow =
        "fog: probe: outer columns: depth 0 per column [- 4 0 0 0 0 0 0] of 10 rows (rows 2..5) | "
        "[0 0 0 0 0 0 1 -]; frame 912 GS wide, crop 1.50 columns a side, border in Full pixel's "
        "window: SCENE repeats columns 2 and 909 over the texels of them it holds before the "
        "glow, table entry 0 = n/a";
    CHECK(strcmp(line, wantWindow) == 0, "(o) the window's line:\n  %s\n  wanted\n  %s", line,
          wantWindow);

    /* the other places those columns go: the line names each, so a
       16:9 log carries the count too (issue 26) */
    static const struct {
        int state;
        uint32_t gsW;
        float crop;
        const char *tail;
    } kTails[3] = {
        {RD_BORDER_CROPPED, 688, 2.67f,
         "; frame 688 GS wide, crop 2.67 columns a side, border cropped by the present: the glow "
         "reads them, SCENE repeats columns 2 and 685 over them before it, table entry 0 = n/a"},
        {RD_BORDER_CLOSED, 512, 0.0f,
         "; frame 512 GS wide, crop 0.00 columns a side, border closed: the reduction shows black "
         "there but the glow reads them, SCENE keeps them (the PS2's picture), table entry 0 = "
         "n/a"},
        {RD_BORDER_CLOSED, 832, 0.0f,
         "; frame 832 GS wide, crop 0.00 columns a side, border closed (wider than the PS2's): the "
         "reduction shows black there but the glow reads them, SCENE repeats columns 2 and 829 "
         "over them before it, table entry 0 = n/a"},
    };

    for (int i = 0; i < 3; i++) {
        rd__fog_edge_line(line, sizeof(line), e, kTails[i].gsW, kTails[i].crop, kTails[i].state,
                          NULL);
        const char *tail = strchr(line, ';');
        CHECK(tail && strcmp(tail, kTails[i].tail) == 0,
              "(o) the line (state %d):\n  %s\n  wanted "
              "the tail\n  %s",
              kTails[i].state, line, kTails[i].tail);
    }
    char shortLine[40];
    const size_t n =
        rd__fog_edge_line(shortLine, sizeof(shortLine), e, 832, 0.0f, RD_BORDER_OPEN, NULL);
    CHECK(n == sizeof(shortLine) - 1 && strlen(shortLine) == n,
          "(o) a short buffer holds the line's start (%zu)", n);
}

static void checkEdgeProbe(void)
{
    /* Vulkan and OpenGL copy a region of a depth into a buffer
     * (rd_fog_path.c depthRegionCopies); D3D12 a depth only whole, D3D11
     * only into a readback buffer */
    if (rhi_backend() != RHI_BACKEND_VULKAN && !rhi_backend_is_gl(rhi_backend()) &&
        g_rd.fogPath != RD_FOG_BUFFER) {
        printf("  (o) skipped: this backend copies no region of a depth to a buffer\n");
        return;
    }
    for (int i = 0; i < 2 + RHI_FRAMES_IN_FLIGHT; i++) {
        recordScene(0);
    }
    static const char *want =
        "fog: probe: outer columns: depth 0 per column [32 32 32 32 32 32 32 32] of 512 rows "
        "(rows 192..223) | [32 32 32 32 32 32 32 32]; frame 512 GS wide, crop 0.00 columns a "
        "side, border open at the frame's exact width: they reach the screen, SCENE repeats "
        "columns 2 and 509 over them before the glow, table entry 0 = C89664";
    const char *got = rd__fog_edge_last();
    printf("  (o) %s\n", got[0] ? got : "(no line)");
    CHECK(strcmp(got, want) == 0, "(o) the probe's line:\n  %s\n  wanted\n  %s", got, want);
}

int main(void)
{
    rd__set_not_implemented_fatal(true); /* a stub command replayed stops the test */
    printf("rd_fog_test\n");
    checkSwizzle();
    checkEdgeLine();

    /* (c), (r) recording */
    if (!rd__init_record_only(W, H)) {
        printf("FAIL rd__init_record_only\n");
        return 1;
    }
    dl_Init();
    for (int k = 0; k < 2; k++) {
        checkRecording(k);
    }
    rd_shutdown();
    if (failures) {
        printf("rd_fog_test: %d failures\n", failures);
        return 1;
    }

    RdSettings st;
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    if (!rd_init(W, H, &st, NULL)) {
        printf("rd_fog_test: CPU checks ok; SKIP the pixel checks: no usable Vulkan device\n");
        return 77;
    }
    {
        /* the D24S8 runs must really have the 24-bit depth */
        const char *fake = getenv("ICO_VK_FAKE_D24S8");
        const char *ds = rhi_limits()->depthStencilFormatName;
        printf("  depth-stencil format %s\n", ds ? ds : "?");
        if (fake && fake[0] && fake[0] != '0') {
            CHECK(ds && strcmp(ds, "D24S8") == 0, "ICO_VK_FAKE_D24S8 set but %s in use",
                  ds ? ds : "?");
            CHECK(rd__depth_unorm_steps() == 16777215.0f, "D24S8: the fog compares 24-bit steps");
        } else {
            const bool d24 = ds && strcmp(ds, "D24S8") == 0;
            CHECK(rd__depth_unorm_steps() == (d24 ? 16777215.0f : 0.0f), "%s: the fog compares %s",
                  ds ? ds : "?", d24 ? "24-bit steps" : "float depths");
        }
        /* the fog's path: as ICO_RD_FOG_PATH or ICO_RD_DEPTH_COPY says,
         * else the copy on D24S8 and on a tile-based GPU whose order puts
         * the copy first (rd_fog_path.c platformOrder: the tiler order reads
         * in place first unless ICO_RD_FOG_TILER=0 or a loss row), in place
         * on the others; the depth copy (stencil kept) with every path but
         * in place.  A tile-based GPU on llvmpipe's OpenGL ES comes from
         * ICO_GL_FAKE_VENDOR_ID (rd_fog_gles_tiler) */
        const char *fp = getenv("ICO_RD_FOG_PATH");
        const char *dc = getenv("ICO_RD_DEPTH_COPY");
        const bool d24 = ds && strcmp(ds, "D24S8") == 0;
        const bool tilerCopy = rhi_limits()->tiler && !rd__fog_tiler_inplace();
        /* the local read first where it is offered (rd_fog_path.c
           kOrderLocal: the profile's fogLocal with the device's read; on
           llvmpipe's OpenGL ES as a tile-based vendor, the framebuffer
           fetch, port/rhi/gl/gl_es_local.c) */
        int want = rd__fog_local_offered() ? RD_FOG_LOCAL
                   : d24 || tilerCopy      ? RD_FOG_COPY
                                           : RD_FOG_INPLACE;
        if (fp && fp[0]) {
            /* local: the profile's local read where the device has it
             * (rd_fog_local), else the platform's first path */
            want = strcmp(fp, "buffer") == 0  ? RD_FOG_BUFFER
                   : strcmp(fp, "copy") == 0  ? RD_FOG_COPY
                   : strcmp(fp, "local") == 0 ? (rd__fog_local_offered()      ? RD_FOG_LOCAL
                                                 : d24 || rhi_limits()->tiler ? RD_FOG_COPY
                                                                              : RD_FOG_INPLACE)
                                              : RD_FOG_INPLACE;
        } else if (dc && dc[0]) {
            want = dc[0] != '0' ? RD_FOG_COPY : RD_FOG_INPLACE;
        }
        printf("  fog path %s, depth copy %s\n", rd__fog_path_name(g_rd.fogPath),
               g_rd.depthCopy ? "on" : "off");
        CHECK(g_rd.fogPath == want, "the fog path is %s, %s expected",
              rd__fog_path_name(g_rd.fogPath), rd__fog_path_name(want));
        CHECK(g_rd.depthCopy == (want != RD_FOG_INPLACE), "the depth copy is %s",
              g_rd.depthCopy ? "on" : "off");
    }
    gif_HostForgetTextures();
    gif_HostFrameReset();
    dl_Clear();

    buildCells();
    recordScene(0);
    if (readScene(s_px)) {
        checkPixels(0, 1, "case 0 (strength 0x80)");
        checkDump();
    }
    recordScene(1);
    if (readScene(s_px)) {
        checkPixels(1, 2, "case 1 (strength 0xFF, fogOffsetA 0x30)");
    }

    checkPipelines();
    /* the probe runs with the border closed too (issue 26): any line it
       logged here names it */
    CHECK(rd__fog_edge_last()[0] == '\0' ||
              strstr(rd__fog_edge_last(), "; frame 512 GS wide, crop 0.00 columns a side, "
                                          "border closed: ") != NULL,
          "(o) Full pixel off: the outer columns' line says the border is closed (%s)",
          rd__fog_edge_last());
    CHECK(g_rd.above1xDraws == 0, "1x: %u draws above 1x", g_rd.above1xDraws);
    CHECK(rhi_vk_validation_error_count() == 0, "%u validation errors",
          rhi_vk_validation_error_count());
    CHECK(rd__not_implemented_count() == 0, "no stubbed command replayed");
    rd_shutdown();

    /* (o) the outer columns' probe: Full pixel on at 4:3 */
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ORIGINAL;
    st.fullPixel = 1;
    if (rd_init(W, H, &st, NULL)) {
        gif_HostForgetTextures();
        gif_HostFrameReset();
        dl_Clear();
        checkEdgeProbe();
        CHECK(rhi_vk_validation_error_count() == 0, "(o) %u validation errors",
              rhi_vk_validation_error_count());
        rd_shutdown();
    } else {
        CHECK(0, "rd_init with Full pixel on");
    }

    /* (e) the edge at 2x, in Enhanced */
    memset(&st, 0, sizeof(st));
    st.preset = RD_PRESET_ENHANCED;
    st.outputWidth = 640;
    st.outputHeight = 480;
    st.aspect = 4.0f / 3.0f;
    st.sceneScale = (float)EDGE_S;
    if (rd_init(W, H, &st, NULL)) {
        gif_HostForgetTextures();
        gif_HostFrameReset();
        dl_Clear();
        checkEdge();
        checkRamp();
        checkJitter();
        CHECK(rhi_vk_validation_error_count() == 0, "%dx: %u validation errors", EDGE_S,
              rhi_vk_validation_error_count());
        rd_shutdown();
    } else {
        CHECK(0, "rd_init at %dx", EDGE_S);
    }
    if (failures) {
        printf("rd_fog_test: %d failures\n", failures);
        return 1;
    }
    printf("rd_fog_test: ok\n");
    return 0;
}
