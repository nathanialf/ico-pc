/*
 * port/ui/font.c
 *
 * Runtime text on rd (font.h): the embedded Arimo Regular
 * through stb_truetype into per-size R8 atlases, drawn as GS sprites; and
 * the menus' coverage strips on the sheets' texel grid that menu_font.c
 * caches and draws (ui_internal.h, ui__sheet_*).
 */
#include "font.h"

#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ICO_RD
#include "rd.h"
#endif

/* stb_truetype (port/third_party/stb, MIT), compiled here and nowhere else */
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wsign-compare"
#pragma GCC diagnostic ignored "-Wcast-qual"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#pragma GCC diagnostic ignored "-Wimplicit-fallthrough"
#pragma GCC diagnostic ignored "-Wmissing-prototypes"
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#pragma GCC diagnostic ignored "-Wpedantic"
#pragma GCC diagnostic ignored "-Wunused-parameter"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include "ui_internal.h"

/* the font files, embedded at build time (port/ui/embed_font.cmake): Arimo,
   Noto Sans JP's subset for the characters Arimo has no glyph for (the
   Japanese table, the language names, the PlayStation button marks) and
   Noto Sans KR's for those neither has (the Korean table's Hangul, 한국어
   in every table) and Noto Sans TC's for the rest (the Chinese table's
   ideographs, 繁體中文 in every table; first of the three while the
   language is Chinese, ui__font_prefer_chinese) */
extern const unsigned char ui_font_ttf[];
extern const unsigned int ui_font_ttf_size;
extern const unsigned char ui_font_ja_ttf[];
extern const unsigned int ui_font_ja_ttf_size;
extern const unsigned char ui_font_ko_ttf[];
extern const unsigned int ui_font_ko_ttf_size;
extern const unsigned char ui_font_zh_ttf[];
extern const unsigned int ui_font_zh_ttf_size;

/* A size's pages are PAGE_MIN to PAGE_MAX texels wide, wider for big
   pixel sizes (an Enhanced 4K output rasterises the menu's 27 units at
   about 130 px, which four 512-texel pages could not hold), and PAGE_TRIM
   texels less high: not a power of two, so the Enhanced texture filter
   never gives a page a mip chain (rd_upload.c texLevels), whose 2 x 2 box
   levels would average neighbouring glyphs across the gutter and scale
   their alpha (rdtex_keep_alpha_coverage). Glyph cells are GUTTER texels
   apart and from the page's edges: bilinear sampling inside a quad reaches
   at most one texel past the glyph's box, which is then zero coverage. */
#define PAGE_MIN 512
#define PAGE_MAX 2048
#define PAGE_TRIM 8
#define GUTTER 2
#define MAX_PAGES 4
/* Size sets live at once.  Measuring makes none (its advances come from the
   font's metrics); a draw makes its size's set, and when every slot is
   taken the set drawn least recently goes, once EVICT_FRAMES rd frames have
   closed since its last draw (a frame still replayed may name its pages). */
#define MAX_SIZES 32
#define EVICT_FRAMES 4
#define GLYPH_SLOTS 1024 /* per size, open addressing; a power of two */
#define MAX_QUADS 512    /* glyphs per draw call */

typedef struct Page {
    uint8_t *cov; /* pageW x pageH coverage (SizeSet) */
    uint32_t tex; /* R8 RdTex id (rd_create_texture_r8), 0 until the page is first drawn */
    int shelfX, shelfY, shelfH;
} Page;

typedef struct GlyphSlot {
    uint32_t cp;
    int used;
    UiGlyph g;
} GlyphSlot;

typedef struct SizeSet {
    int px;             /* 0: free */
    uint32_t lastUse;   /* s_font.useClock at its last lookup (least recent goes) */
    uint32_t lastFrame; /* rd_frame_number at its last lookup (ICO_RD) */
    float scale;        /* stb scale for px */
    int pageW, pageH;
    int pageCount;
    Page pages[MAX_PAGES];
    GlyphSlot *slots;
} SizeSet;

static struct {
    int inited, failed;
    stbtt_fontinfo info;
    stbtt_fontinfo ja; /* the second font (hasJa) */
    int hasJa;
    float jaK;         /* its em scale over Arimo's: Arimo's units per one of its own */
    stbtt_fontinfo ko; /* the third font (hasKo) */
    int hasKo;
    float koK;         /* its em scale over Arimo's */
    stbtt_fontinfo zh; /* the fourth font (hasZh) */
    int hasZh;
    float zhK;    /* its em scale over Arimo's */
    int preferZh; /* the port's language is Chinese: the fourth font before the second */
    int ascent, descent, lineGap, capHeight; /* font units (Arimo's: every line's metrics) */
    UiGsFrame frame;
    float scale;
    SizeSet sizes[MAX_SIZES];
    void (*recordHook)(void);
    void (*syncHook)(void);
    void (*menuShutdown)(void), (*menuForget)(void); /* ui__set_menu_font_hooks */
    void (*padShutdown)(void), (*padForget)(void);   /* ui__set_pad_glyph_hooks */
    int suppress;
    int warnedSizes, warnedPages;
    uint32_t useClock;
} s_font = {.frame = {512, 512, 2048.0f, 2048.0f, UI_LAYOUT_Z}, .scale = 1.0f};

/* --------------------------------------------------------------- UTF-8 */

uint32_t ui_utf8_next(const char **sp)
{
    const unsigned char *s = (const unsigned char *)*sp;
    uint32_t c = s[0], min;
    int n;

    if (c == 0) {
        return 0;
    }
    if (c < 0x80) {
        *sp += 1;
        return c;
    }
    if ((c & 0xE0) == 0xC0) {
        n = 1;
        c &= 0x1F;
        min = 0x80;
    } else if ((c & 0xF0) == 0xE0) {
        n = 2;
        c &= 0x0F;
        min = 0x800;
    } else if ((c & 0xF8) == 0xF0) {
        n = 3;
        c &= 0x07;
        min = 0x10000;
    } else {
        *sp += 1;
        return 0xFFFD;
    }
    for (int i = 1; i <= n; i++) {
        if ((s[i] & 0xC0) != 0x80) {
            *sp += 1;
            return 0xFFFD;
        }
        c = (c << 6) | (s[i] & 0x3F);
    }
    if (c < min || c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF)) {
        *sp += 1;
        return 0xFFFD;
    }
    *sp += n + 1;
    return c;
}

/* ----------------------------------------------------------- lifecycle */

bool ui_font_init(void)
{
    if (s_font.inited) {
        return true;
    }
    if (s_font.failed) {
        return false;
    }
    const unsigned char *data = ui_font_ttf;
    /* the size first: stbtt_GetFontOffsetForIndex reads the header */
    int off = ui_font_ttf_size < 12 ? -1 : stbtt_GetFontOffsetForIndex(data, 0);
    if (off < 0 || !stbtt_InitFont(&s_font.info, data, off)) {
        fprintf(stderr, "ui: the embedded font does not parse; no runtime text\n");
        s_font.failed = 1;
        return false;
    }
    stbtt_GetFontVMetrics(&s_font.info, &s_font.ascent, &s_font.descent, &s_font.lineGap);
    {
        int x0, y0, x1, y1;
        if (stbtt_GetCodepointBox(&s_font.info, 'H', &x0, &y0, &x1, &y1)) {
            s_font.capHeight = y1;
        } else {
            s_font.capHeight = s_font.ascent * 2 / 3;
        }
    }
    off = ui_font_ja_ttf_size < 12 ? -1 : stbtt_GetFontOffsetForIndex(ui_font_ja_ttf, 0);
    if (off >= 0 && stbtt_InitFont(&s_font.ja, ui_font_ja_ttf, off)) {
        s_font.hasJa = 1;
        s_font.jaK = stbtt_ScaleForMappingEmToPixels(&s_font.ja, 1.0f) /
                     stbtt_ScaleForMappingEmToPixels(&s_font.info, 1.0f);
    } else {
        fprintf(stderr, "ui: the embedded Japanese font does not parse; Japanese drawn as '?'\n");
    }
    off = ui_font_ko_ttf_size < 12 ? -1 : stbtt_GetFontOffsetForIndex(ui_font_ko_ttf, 0);
    if (off >= 0 && stbtt_InitFont(&s_font.ko, ui_font_ko_ttf, off)) {
        s_font.hasKo = 1;
        s_font.koK = stbtt_ScaleForMappingEmToPixels(&s_font.ko, 1.0f) /
                     stbtt_ScaleForMappingEmToPixels(&s_font.info, 1.0f);
    } else {
        fprintf(stderr, "ui: the embedded Korean font does not parse; Hangul drawn as '?'\n");
    }
    off = ui_font_zh_ttf_size < 12 ? -1 : stbtt_GetFontOffsetForIndex(ui_font_zh_ttf, 0);
    if (off >= 0 && stbtt_InitFont(&s_font.zh, ui_font_zh_ttf, off)) {
        s_font.hasZh = 1;
        s_font.zhK = stbtt_ScaleForMappingEmToPixels(&s_font.zh, 1.0f) /
                     stbtt_ScaleForMappingEmToPixels(&s_font.info, 1.0f);
    } else {
        fprintf(stderr, "ui: the embedded Chinese font does not parse; Chinese drawn as '?'\n");
    }
    s_font.inited = 1;
    return true;
}

void ui__font_prefer_chinese(int on)
{
    s_font.preferZh = on != 0;
}

int ui__font_chinese_first(void)
{
    return s_font.preferZh;
}

static void freeSize(SizeSet *z, int destroyTex)
{
    for (int p = 0; p < z->pageCount; p++) {
#ifdef ICO_RD
        if (destroyTex && z->pages[p].tex) {
            rd_destroy_texture((RdTex){z->pages[p].tex});
        }
#else
        (void)destroyTex;
#endif
        free(z->pages[p].cov);
    }
    free(z->slots);
    memset(z, 0, sizeof(*z));
}

void ui_font_shutdown(void)
{
    for (int i = 0; i < MAX_SIZES; i++) {
        if (s_font.sizes[i].px) {
            freeSize(&s_font.sizes[i], 1);
        }
    }
    if (s_font.menuShutdown) {
        s_font.menuShutdown();
    }
    if (s_font.padShutdown) {
        s_font.padShutdown();
    }
    s_font.inited = 0;
    s_font.failed = 0;
    s_font.warnedSizes = s_font.warnedPages = 0;
}

void ui_font_forget_textures(void)
{
    if (s_font.menuForget) {
        s_font.menuForget();
    }
    if (s_font.padForget) {
        s_font.padForget();
    }
    for (int i = 0; i < MAX_SIZES; i++) {
        SizeSet *z = &s_font.sizes[i];
        for (int p = 0; p < z->pageCount; p++) {
            z->pages[p].tex = 0;
        }
    }
}

void ui__set_record_hook(void (*fn)(void))
{
    s_font.recordHook = fn;
}

void ui__run_record_hook(void)
{
    if (s_font.recordHook) {
        s_font.recordHook();
    }
}

void ui__suppress_record_hook(int delta)
{
    s_font.suppress += delta;
}

void ui__set_menu_font_hooks(void (*shutdown)(void), void (*forget)(void))
{
    s_font.menuShutdown = shutdown;
    s_font.menuForget = forget;
}

void ui__set_pad_glyph_hooks(void (*shutdown)(void), void (*forget)(void))
{
    s_font.padShutdown = shutdown;
    s_font.padForget = forget;
}

/* pad_glyphs.c's outlines through stb_truetype's own scanline rasteriser:
   stbtt__rasterize is the step of stbtt_Rasterize after its curve
   flattening, taken directly so the points stay floats (stbtt_vertex holds
   shorts) and the caller's flattening is the only one */
int ui__raster_polys(uint8_t *cov, int w, int h, int stride, const float *xy, const int *counts,
                     int n)
{
    if (!cov || w <= 0 || h <= 0 || stride < w || n < 0 || (n > 0 && (!xy || !counts))) {
        return -1;
    }
    for (int y = 0; y < h; y++) {
        memset(cov + (size_t)y * (size_t)stride, 0, (size_t)w);
    }
    size_t total = 0;
    for (int i = 0; i < n; i++) {
        if (counts[i] < 0) {
            return -1;
        }
        total += (size_t)counts[i];
    }
    if (total == 0) {
        return 0;
    }
    stbtt__point *pts = malloc(sizeof(*pts) * total);
    int *wc = malloc(sizeof(*wc) * (size_t)n);
    if (!pts || !wc) {
        free(pts);
        free(wc);
        return -1;
    }
    for (size_t i = 0; i < total; i++) {
        pts[i].x = xy[2 * i];
        pts[i].y = xy[2 * i + 1];
    }
    memcpy(wc, counts, sizeof(*wc) * (size_t)n);
    stbtt__bitmap bm = {w, h, stride, cov};
    stbtt__rasterize(&bm, pts, wc, n, 1.0f, 1.0f, 0.0f, 0.0f, 0, 0, 0, NULL);
    free(wc);
    free(pts);
    return 0;
}

void ui__set_sync_hook(void (*fn)(void))
{
    s_font.syncHook = fn;
}

void ui__sync(void)
{
    if (s_font.syncHook) {
        s_font.syncHook();
    }
}

void ui_set_gs_frame(const UiGsFrame *f)
{
    if (f) {
        s_font.frame = *f;
    }
}

const UiGsFrame *ui_get_gs_frame(void)
{
    return &s_font.frame;
}

/* overlay mode (font.h ui_begin_overlay) */
static struct {
    int active;
    float left, top;  /* the 4:3 picture's top-left corner, output pixels */
    float sx, sy;     /* output pixels per grid unit */
    float savedScale; /* the scale ui_end_overlay restores */
} s_ov;

void ui_set_scale(float scale)
{
    const float s = scale > 0.25f ? scale : 0.25f;
    if (s_ov.active) {
        s_ov.savedScale = s;
        return;
    }
    s_font.scale = s;
}

float ui_get_scale(void)
{
    return s_font.scale;
}

float ui_scale_for(int preset, uint32_t outputHeight)
{
    if (preset == 0 || outputHeight == 0) {
        return 1.0f;
    }
    float s = (float)outputHeight / 448.0f;
    return s < 1.0f ? 1.0f : s;
}

/* -------------------------------------------------------------- atlas */

/* the rd frame a lookup belongs to (no frames without rd: nothing to wait for) */
static uint32_t frameNow(void)
{
#ifdef ICO_RD
    return rd_frame_number();
#else
    return 0;
#endif
}

/* a set no recorded or replayed frame can still name */
static int evictable(const SizeSet *z, uint32_t now)
{
#ifdef ICO_RD
    return now - z->lastFrame >= EVICT_FRAMES;
#else
    (void)z;
    (void)now;
    return 1;
#endif
}

static SizeSet *sizeSet(int px)
{
    SizeSet *freeSlot = NULL, *nearest = NULL, *oldest = NULL;
    int bestDist = 1 << 30;
    const uint32_t now = frameNow();

    s_font.useClock++;
    for (int i = 0; i < MAX_SIZES; i++) {
        SizeSet *z = &s_font.sizes[i];
        if (z->px == px) {
            z->lastUse = s_font.useClock;
            z->lastFrame = now;
            return z;
        }
        if (!z->px && !freeSlot) {
            freeSlot = z;
        }
        if (z->px) {
            int d = abs(z->px - px);
            if (d < bestDist) {
                bestDist = d;
                nearest = z;
            }
            if (evictable(z, now) && (!oldest || z->lastUse < oldest->lastUse)) {
                oldest = z;
            }
        }
    }
    if (!freeSlot && oldest) {
        /* the size drawn least recently, not drawn for EVICT_FRAMES frames */
        freeSize(oldest, 1);
        freeSlot = oldest;
    }
    if (!freeSlot) {
        /* every slot drawn in the last EVICT_FRAMES frames (draws recorded
           may name their textures): the nearest size stands in */
        if (!s_font.warnedSizes) {
            fprintf(stderr, "ui: more than %d text sizes; reusing the nearest\n", MAX_SIZES);
            s_font.warnedSizes = 1;
        }
        return nearest;
    }
    freeSlot->slots = calloc(GLYPH_SLOTS, sizeof(GlyphSlot));
    if (!freeSlot->slots) {
        return NULL;
    }
    freeSlot->px = px;
    freeSlot->lastUse = s_font.useClock;
    freeSlot->lastFrame = now;
    freeSlot->scale = stbtt_ScaleForMappingEmToPixels(&s_font.info, (float)px);
    /* about 32 cells of a px-high glyph a page at least */
    freeSlot->pageW = PAGE_MIN;
    while (freeSlot->pageW < PAGE_MAX && freeSlot->pageW < px * 6) {
        freeSlot->pageW *= 2;
    }
    freeSlot->pageH = freeSlot->pageW - PAGE_TRIM;
    freeSlot->pageCount = 0;
    return freeSlot;
}

static Page *newPage(SizeSet *z)
{
    if (z->pageCount == MAX_PAGES) {
        return NULL;
    }
    Page *p = &z->pages[z->pageCount];
    memset(p, 0, sizeof(*p));
    p->cov = calloc((size_t)z->pageW * (size_t)z->pageH, 1);
    if (!p->cov) {
        return NULL;
    }
    p->shelfX = GUTTER;
    p->shelfY = GUTTER;
    p->shelfH = 0;
    z->pageCount++;
    return p;
}

/* a w x h cell GUTTER texels from its neighbours and the page's edges,
   shelf packing */
static int allocCell(SizeSet *z, int w, int h, int *page, int *x, int *y)
{
    if (w + 2 * GUTTER > z->pageW || h + 2 * GUTTER > z->pageH) {
        return 0;
    }
    for (int attempt = 0; attempt < 2; attempt++) {
        Page *p = z->pageCount ? &z->pages[z->pageCount - 1] : newPage(z);
        if (!p) {
            return 0;
        }
        if (p->shelfX + w + GUTTER > z->pageW) {
            p->shelfY += p->shelfH + GUTTER;
            p->shelfX = GUTTER;
            p->shelfH = 0;
        }
        if (p->shelfY + h + GUTTER <= z->pageH) {
            *page = z->pageCount - 1;
            *x = p->shelfX;
            *y = p->shelfY;
            p->shelfX += w + GUTTER;
            if (h > p->shelfH) {
                p->shelfH = h;
            }
            return 1;
        }
        if (!newPage(z)) {
            if (!s_font.warnedPages) {
                fprintf(stderr, "ui: the %d px atlas is full\n", z->px);
                s_font.warnedPages = 1;
            }
            return 0;
        }
    }
    return 0;
}

#ifdef ICO_RD
/* the texels rd gets: coverage in GS alpha units (255 -> 0x80, rounded) */
static void gsCoverage(uint8_t *dst, const uint8_t *cov, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        dst[i] = (uint8_t)((cov[i] * 128 + 127) / 255);
    }
}
#endif

/* The code points drawn as '?' so far (the font has no glyph for them): each
   is logged once.  A fixed set; past it the log stops, the drawing does not. */
#define MISSING_MAX 64
static uint32_t s_missing[MISSING_MAX];
static int s_missingN;

static void noteMissing(uint32_t cp)
{
    for (int i = 0; i < s_missingN; i++) {
        if (s_missing[i] == cp) {
            return;
        }
    }
    if (s_missingN < MISSING_MAX) {
        s_missing[s_missingN++] = cp;
        fprintf(stderr, "ui: no glyph for U+%04X; drawn as '?'\n", (unsigned)cp);
    }
}

/* A character's glyph: Arimo's, else the second font's (k its scale over
   Arimo's, so its metrics in Arimo's units are its own times k), else the
   third's (Hangul), else the fourth's (the Chinese ideographs the second
   lacks), else Arimo's '?' (noted once).  While the port's language is
   Chinese the fourth comes before the second: the same ideograph is drawn
   in its Traditional form, not the Japanese one. */
typedef struct FontGlyph {
    const stbtt_fontinfo *info;
    int g;
    float k;
} FontGlyph;

static int fromFace(FontGlyph *f, const stbtt_fontinfo *face, int has, float k, uint32_t cp)
{
    if (!has) {
        return 0;
    }
    const int g = stbtt_FindGlyphIndex(face, (int)cp);
    if (g == 0) {
        return 0;
    }
    f->info = face;
    f->g = g;
    f->k = k;
    return 1;
}

static FontGlyph fontGlyph(uint32_t cp)
{
    FontGlyph f = {&s_font.info, stbtt_FindGlyphIndex(&s_font.info, (int)cp), 1.0f};
    if (f.g != 0 || cp == '?') {
        return f;
    }
    if (s_font.preferZh && fromFace(&f, &s_font.zh, s_font.hasZh, s_font.zhK, cp)) {
        return f;
    }
    if (fromFace(&f, &s_font.ja, s_font.hasJa, s_font.jaK, cp) ||
        fromFace(&f, &s_font.ko, s_font.hasKo, s_font.koK, cp) ||
        fromFace(&f, &s_font.zh, s_font.hasZh, s_font.zhK, cp)) {
        return f;
    }
    noteMissing(cp);
    f.g = stbtt_FindGlyphIndex(&s_font.info, '?');
    return f;
}

/* a glyph's advance and a pair's kerning in Arimo's font units (a pair
   across the two fonts has none) */
static float advanceUnits(FontGlyph f)
{
    int adv, lsb;
    stbtt_GetGlyphHMetrics(f.info, f.g, &adv, &lsb);
    return (float)adv * f.k;
}

static float kernUnits(uint32_t a, uint32_t b)
{
    const FontGlyph x = fontGlyph(a), y = fontGlyph(b);
    if (x.info != y.info) {
        return 0.0f;
    }
    return (float)stbtt_GetGlyphKernAdvance(x.info, x.g, y.g) * x.k;
}

static const UiGlyph *glyphIn(SizeSet *z, uint32_t cp)
{
    /* a slot is the code point and the face order's bit (the same
       ideograph is another glyph in Chinese text, ui__font_prefer_chinese) */
    const uint32_t key = cp | (s_font.preferZh ? 0x80000000u : 0u);
    uint32_t h = (key * 2654435761u) & (GLYPH_SLOTS - 1);
    GlyphSlot *slot = NULL;

    for (int i = 0; i < GLYPH_SLOTS; i++) {
        GlyphSlot *s = &z->slots[(h + (uint32_t)i) & (GLYPH_SLOTS - 1)];
        if (s->used && s->cp == key) {
            return &s->g;
        }
        if (!s->used) {
            slot = s;
            break;
        }
    }
    if (!slot) {
        return NULL;
    }
    const FontGlyph f = fontGlyph(cp);
    const float gs = z->scale * f.k;
    int x0, y0, x1, y1;
    stbtt_GetGlyphBitmapBox(f.info, f.g, gs, gs, &x0, &y0, &x1, &y1);
    UiGlyph out;
    memset(&out, 0, sizeof(out));
    out.advance = advanceUnits(f) * z->scale;
    out.xoff = (float)x0;
    out.yoff = (float)y0;
    int w = x1 - x0, hgt = y1 - y0;
    if (w > 0 && hgt > 0) {
        int page, x, y;
        if (!allocCell(z, w, hgt, &page, &x, &y)) {
            return NULL;
        }
        Page *p = &z->pages[page];
        stbtt_MakeGlyphBitmap(f.info, p->cov + (size_t)y * (size_t)z->pageW + (size_t)x, w, hgt,
                              z->pageW, gs, gs, f.g);
#ifdef ICO_RD
        /* R8: a page already on the GPU gets the glyph's cell alone; a page
           not yet drawn is created whole when it is (pageTexture) */
        if (p->tex) {
            uint8_t *cell = malloc((size_t)w * (size_t)hgt);
            if (cell) {
                for (int r = 0; r < hgt; r++) {
                    gsCoverage(cell + (size_t)r * (size_t)w,
                               p->cov + (size_t)(y + r) * (size_t)z->pageW + (size_t)x, (size_t)w);
                }
                rd_update_texture_rect((RdTex){p->tex}, (uint32_t)x, (uint32_t)y, (uint32_t)w,
                                       (uint32_t)hgt, cell);
                free(cell);
            }
        }
#endif
        out.page = page;
        out.x = x;
        out.y = y;
        out.w = w;
        out.h = hgt;
    }
    slot->used = 1;
    slot->cp = key;
    slot->g = out;
    return &slot->g;
}

bool ui_font_glyph(uint32_t cp, int px, UiGlyph *out)
{
    if (!ui_font_init() || px < 1) {
        return false;
    }
    SizeSet *z = sizeSet(px);
    const UiGlyph *g = z ? glyphIn(z, cp) : NULL;
    if (!g) {
        return false;
    }
    *out = *g;
    return true;
}

float ui_font_kern(uint32_t a, uint32_t b, int px)
{
    if (!ui_font_init() || px < 1) {
        return 0.0f;
    }
    float sc = stbtt_ScaleForMappingEmToPixels(&s_font.info, (float)px);
    return kernUnits(a, b) * sc;
}

int ui_font_missing_seen(uint32_t *cps, int cap)
{
    for (int i = 0; cps && i < s_missingN && i < cap; i++) {
        cps[i] = s_missing[i];
    }
    return s_missingN;
}

bool ui_font_has_glyph(uint32_t cp)
{
    return ui_font_init() && (stbtt_FindGlyphIndex(&s_font.info, (int)cp) != 0 ||
                              (s_font.hasJa && stbtt_FindGlyphIndex(&s_font.ja, (int)cp) != 0) ||
                              (s_font.hasKo && stbtt_FindGlyphIndex(&s_font.ko, (int)cp) != 0) ||
                              (s_font.hasZh && stbtt_FindGlyphIndex(&s_font.zh, (int)cp) != 0));
}

const uint8_t *ui_font_page(int px, int page, int *w, int *h)
{
    for (int i = 0; i < MAX_SIZES; i++) {
        SizeSet *z = &s_font.sizes[i];
        if (z->px == px && page >= 0 && page < z->pageCount) {
            *w = z->pageW;
            *h = z->pageH;
            return z->pages[page].cov;
        }
    }
    return NULL;
}

uint32_t ui_font_page_tex(int px, int page)
{
    for (int i = 0; i < MAX_SIZES; i++) {
        SizeSet *z = &s_font.sizes[i];
        if (z->px == px && page >= 0 && page < z->pageCount) {
            return z->pages[page].tex;
        }
    }
    return 0;
}

#ifdef ICO_RD
/* the page as rd sees it: R8, the coverage in GS alpha units (255 ->
   0x80, rounded; rd_create_texture_r8), drawn by font_ps as a white texel
   with that alpha; created whole the first time the page is drawn, after
   that each new glyph's cell is uploaded alone (glyphIn) */
static uint32_t pageTexture(SizeSet *z, int page)
{
    Page *p = &z->pages[page];
    if (!p->tex) {
        const size_t texels = (size_t)z->pageW * (size_t)z->pageH;
        uint8_t *gs = malloc(texels);
        if (!gs) {
            return 0;
        }
        gsCoverage(gs, p->cov, texels);
        char name[32];
        snprintf(name, sizeof(name), "ui font %dpx p%d", z->px, page);
        p->tex = rd_create_texture_r8((uint32_t)z->pageW, (uint32_t)z->pageH, gs, name).id;
        free(gs);
        if (!p->tex) {
            static int s_logged; /* once a session: the page is asked for again at each draw */
            if (!s_logged) {
                s_logged = 1;
                fprintf(stderr,
                        "ui: text: a menu texture could not be uploaded (no texture slot "
                        "or memory: \"%s\"); text drawn from it is missing\n",
                        name);
            }
        }
    }
    return p->tex;
}
#endif

/* ---------------------------------------------------------------- layout */

typedef struct Quad {
    float x0, y0, x1, y1; /* grid */
    int page;
    int u0, v0, u1, v1; /* texels */
} Quad;

static int pxFor(float size)
{
    int px = (int)lrintf(size * s_font.scale);
    return px < 1 ? 1 : px;
}

void ui_font_metrics(float size, float *ascent, float *descent, float *capHeight)
{
    if (!ui_font_init()) {
        if (ascent) {
            *ascent = 0.0f;
        }
        if (descent) {
            *descent = 0.0f;
        }
        if (capHeight) {
            *capHeight = 0.0f;
        }
        return;
    }
    const int px = pxFor(size);
    const float sc = stbtt_ScaleForMappingEmToPixels(&s_font.info, (float)px) / s_font.scale;
    if (ascent) {
        *ascent = (float)s_font.ascent * sc;
    }
    if (descent) {
        *descent = (float)-s_font.descent * sc;
    }
    if (capHeight) {
        *capHeight = (float)s_font.capHeight * sc;
    }
}

/* Lays utf8 out with the pen at (0, 0) on the first baseline, in atlas
   pixels; calls back per glyph with a bitmap; returns the widest line's
   advance in atlas pixels and the line count. */
typedef void (*GlyphFn)(void *user, const UiGlyph *g, float penX, float penY);

static float layoutRun(SizeSet *z, const char *utf8, GlyphFn fn, void *user, float *lineWidths,
                       int maxLines, int *lines)
{
    const float lineStep = (float)(s_font.ascent - s_font.descent + s_font.lineGap) * z->scale;
    float penX = 0.0f, penY = 0.0f, widest = 0.0f;
    uint32_t prev = 0;
    int line = 0;
    const char *s = utf8;
    uint32_t cp;

    while ((cp = ui_utf8_next(&s)) != 0) {
        if (cp == '\n') {
            if (lineWidths && line < maxLines) {
                lineWidths[line] = penX;
            }
            if (penX > widest) {
                widest = penX;
            }
            line++;
            penX = 0.0f;
            penY += lineStep;
            prev = 0;
            continue;
        }
        if (prev) {
            penX += kernUnits(prev, cp) * z->scale;
        }
        const UiGlyph *g = glyphIn(z, cp);
        if (g) {
            if (fn && g->w > 0) {
                fn(user, g, penX, penY);
            }
            penX += g->advance;
        }
        prev = cp;
    }
    if (lineWidths && line < maxLines) {
        lineWidths[line] = penX;
    }
    if (penX > widest) {
        widest = penX;
    }
    if (lines) {
        *lines = line + 1;
    }
    return widest;
}

/* a glyph's advance at stb scale sc, atlas pixels (glyphIn's) */
static float advanceAt(uint32_t cp, float sc)
{
    return advanceUnits(fontGlyph(cp)) * sc;
}

/* layoutRun's widest line without the atlas: the advances and the kerning
   from the font's metrics at stb scale sc */
static float measureRun(const char *utf8, float sc)
{
    float penX = 0.0f, widest = 0.0f;
    uint32_t prev = 0, cp;
    const char *s = utf8;
    while ((cp = ui_utf8_next(&s)) != 0) {
        if (cp == '\n') {
            widest = penX > widest ? penX : widest;
            penX = 0.0f;
            prev = 0;
            continue;
        }
        if (prev) {
            penX += kernUnits(prev, cp) * sc;
        }
        penX += advanceAt(cp, sc);
        prev = cp;
    }
    return penX > widest ? penX : widest;
}

float ui_measure_text(float size, const char *utf8)
{
    if (!utf8 || !ui_font_init()) {
        return 0.0f;
    }
    /* the font's metrics at the size's pixels, as layoutRun advances a
       drawn line: no size set made for a measure */
    const float sc = stbtt_ScaleForMappingEmToPixels(&s_font.info, (float)pxFor(size));
    return measureRun(utf8, sc) * (UI_X_PER_Y / s_font.scale);
}

#define MAX_LINES 16

typedef struct Collect {
    Quad *q;
    int n, max;
    int line;
    float lineStep;
    float originX[MAX_LINES]; /* per-line start in atlas pixels (alignment) */
} Collect;

static void collectGlyph(void *user, const UiGlyph *g, float penX, float penY)
{
    Collect *c = user;
    if (c->n == c->max) {
        return;
    }
    int line = c->lineStep > 0.0f ? (int)lrintf(penY / c->lineStep) : 0;
    if (line < 0) {
        line = 0;
    }
    if (line >= MAX_LINES) {
        line = MAX_LINES - 1;
    }
    Quad *q = &c->q[c->n++];
    q->x0 = c->originX[line] + penX + g->xoff;
    q->y0 = penY + g->yoff;
    q->x1 = q->x0 + (float)g->w;
    q->y1 = q->y0 + (float)g->h;
    q->page = g->page;
    q->u0 = g->x;
    q->v0 = g->y;
    q->u1 = g->x + g->w;
    q->v1 = g->y + g->h;
}

#ifdef ICO_RD
static int32_t gsX(float gx)
{
    const UiGsFrame *f = &s_font.frame;
    return (int32_t)lrintf(f->centerX * 16.0f +
                           (gx - UI_GRID_CX) * 16.0f * (float)f->screenW / 640.0f);
}

static int32_t gsY(float gy)
{
    const UiGsFrame *f = &s_font.frame;
    return (int32_t)lrintf(f->centerY * 16.0f +
                           (gy - UI_GRID_CY) * 8.0f * (float)f->screenH / 224.0f);
}

static void mapXf(const UiXform *xf, float *x, float *y)
{
    if (xf) {
        *x = (*x - xf->originX) * xf->scaleX + xf->originX + xf->offsetX;
        *y = (*y - xf->originY) * xf->scaleY + xf->originY + xf->offsetY;
    }
}

static void setState(unsigned flags)
{
    if (s_font.recordHook && s_font.suppress <= 0) {
        s_font.recordHook();
    }
    if (!(flags & UI_KEEP_STATE)) {
        rd_blend((flags & UI_ADDITIVE) ? RD_BLEND_CS_AS_ADD_CD : RD_BLEND_LERP_AS, 0, 1);
        rd_test_gs(0x30000); /* Z test on, ALWAYS; no alpha test */
        rd_z_write(0);
        rd_fba(0);
        rd_pabe(0);
    }
    rd_abe(1);
}
#endif

/* ------------------------------------------------------------ overlay */

/* the frame's 448 lines are grid y 2 .. 450 (centre 226) */
#define OV_GRID_TOP (UI_GRID_CY - 224.0f)

int ui_overlay_active(void)
{
    return s_ov.active;
}

void ui_overlay_map(float gx, float gy, float *x16, float *y16)
{
    if (x16) {
        *x16 = (s_ov.left + gx * s_ov.sx) * 16.0f;
    }
    if (y16) {
        *y16 = (s_ov.top + (gy - OV_GRID_TOP) * s_ov.sy) * 16.0f;
    }
}

#ifdef ICO_RD
static UiOverlaySink s_ovSink;

void ui__set_overlay_sink(UiOverlaySink fn)
{
    s_ovSink = fn;
}

void ui_begin_overlay(const struct RdOverlayCtx *ctx)
{
    if (!ctx || s_ov.active || !ctx->box.w || !ctx->box.h) {
        return;
    }
    const float bw = (float)ctx->box.w, bh = (float)ctx->box.h;
    const float w = bw < bh * (4.0f / 3.0f) ? bw : bh * (4.0f / 3.0f);
    s_ov.left = (float)ctx->box.x + (bw - w) * 0.5f;
    s_ov.top = (float)ctx->box.y;
    s_ov.sx = w / UI_GRID_W;
    s_ov.sy = bh / 448.0f;
    s_ov.savedScale = s_font.scale;
    s_font.scale = ctx->boxScale > 0.25f ? ctx->boxScale : 0.25f;
    s_ov.active = 1;
}

void ui_end_overlay(void)
{
    if (s_ov.active) {
        s_ov.active = 0;
        s_font.scale = s_ov.savedScale;
    }
}

static void ovEmit(const RdScreenVtx *v, uint32_t n, uint32_t tex, unsigned flags)
{
    const RdBlend blend = (flags & UI_ADDITIVE) ? RD_BLEND_CS_AS_ADD_CD : RD_BLEND_LERP_AS;
    if (s_ovSink) {
        s_ovSink(RD_PRIM_SPRITES, v, n, (RdTex){tex}, blend);
    } else {
        rd_overlay_prims(RD_PRIM_SPRITES, v, n, (RdTex){tex}, blend);
    }
}

/* whole output pixels, in 12.4 */
static int32_t ovPix(float p16)
{
    return (int32_t)lrintf(p16 / 16.0f) * 16;
}
#else
void ui_begin_overlay(const struct RdOverlayCtx *ctx)
{
    (void)ctx;
}

void ui_end_overlay(void) {}
#endif

/* the draws' keys (font.h ui_set_draw_key) */
static uint64_t s_keyOwner;

uint64_t ui_set_draw_key(uint64_t owner)
{
    const uint64_t prev = s_keyOwner;
    s_keyOwner = owner;
    return prev;
}

#ifdef ICO_RD
static uint64_t keyMix(uint64_t h, uint64_t v)
{
    h ^= v + 0x9E3779B97F4A7C15ull + (h << 6) + (h >> 2);
    return h;
}

static uint64_t textKey(const char *utf8, unsigned flags, int page)
{
    uint64_t h = 0xCBF29CE484222325ull; /* FNV-1a */
    for (const char *s = utf8; *s; s++) {
        h = (h ^ (uint8_t)*s) * 0x100000001B3ull;
    }
    h = keyMix(h, flags & (UI_ALIGN_MASK | UI_VALIGN_MASK));
    h = keyMix(h, (uint64_t)page);
    h = keyMix(h, s_keyOwner);
    return h ? h : 1;
}

static uint64_t rectKey(void)
{
    if (!s_keyOwner) {
        return 0;
    }
    const uint64_t h = keyMix(s_keyOwner, 0x52454354u); /* "RECT" */
    return h ? h : 1;
}
#endif

int ui__font_size_sets(int *px, int cap)
{
    int n = 0;
    for (int i = 0; i < MAX_SIZES; i++) {
        if (s_font.sizes[i].px) {
            if (px && n < cap) {
                px[n] = s_font.sizes[i].px;
            }
            n++;
        }
    }
    return n;
}

int ui__font_reused_nearest(void)
{
    return s_font.warnedSizes;
}

void ui_draw_text_xf(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                     unsigned flags, const UiXform *xf)
{
    if (!utf8 || !*utf8 || !ui_font_init()) {
        return;
    }
    const int px = pxFor(size);
    SizeSet *z = sizeSet(px);
    if (!z) {
        return;
    }
    /* y units per atlas pixel (a stand-in size scales too) */
    const float ys = (float)px / (float)z->px / s_font.scale;
    const float xs = ys * UI_X_PER_Y;
    float widths[MAX_LINES];
    int lines = 1;
    memset(widths, 0, sizeof(widths));
    layoutRun(z, utf8, NULL, NULL, widths, MAX_LINES, &lines);

    Collect c;
    memset(&c, 0, sizeof(c));
    c.q = malloc(sizeof(Quad) * MAX_QUADS);
    if (!c.q) {
        return;
    }
    c.max = MAX_QUADS;
    c.lineStep = (float)(s_font.ascent - s_font.descent + s_font.lineGap) * z->scale;
    for (int i = 0; i < MAX_LINES; i++) {
        float w = i < lines ? widths[i] : 0.0f;
        switch (flags & UI_ALIGN_MASK) {
        case UI_ALIGN_CENTER:
            c.originX[i] = -w * 0.5f;
            break;
        case UI_ALIGN_RIGHT:
            c.originX[i] = -w;
            break;
        default:
            c.originX[i] = 0.0f;
            break;
        }
    }
    layoutRun(z, utf8, collectGlyph, &c, NULL, 0, NULL);

    /* the first baseline, in grid units */
    float base;
    switch (flags & UI_VALIGN_MASK) {
    case UI_VALIGN_MIDDLE:
        base = y + (float)s_font.capHeight * z->scale * ys * 0.5f;
        break;
    case UI_VALIGN_BASELINE:
        base = y;
        break;
    default:
        base = y + (float)s_font.ascent * z->scale * ys;
        break;
    }
    for (int i = 0; i < c.n; i++) {
        Quad *q = &c.q[i];
        q->x0 = x + q->x0 * xs;
        q->x1 = x + q->x1 * xs;
        q->y0 = base + q->y0 * ys;
        q->y1 = base + q->y1 * ys;
    }
#ifdef ICO_RD
    if (c.n > 0 && s_ov.active) {
        /* on the output, each quad's corner on a whole pixel,
           its size kept (a texel a pixel) */
        RdScreenVtx *v = malloc(sizeof(RdScreenVtx) * 2 * (size_t)c.n);
        for (int page = 0; v && page < z->pageCount; page++) {
            uint32_t n = 0;
            for (int i = 0; i < c.n; i++) {
                const Quad *q = &c.q[i];
                if (q->page != page) {
                    continue;
                }
                float ax = q->x0, ay = q->y0, bx = q->x1, by = q->y1;
                mapXf(xf, &ax, &ay);
                mapXf(xf, &bx, &by);
                float ax16, ay16, bx16, by16;
                ui_overlay_map(ax, ay, &ax16, &ay16);
                ui_overlay_map(bx, by, &bx16, &by16);
                RdScreenVtx *a = &v[n++], *b = &v[n++];
                memset(a, 0, sizeof(*a));
                memset(b, 0, sizeof(*b));
                a->x = ovPix(ax16);
                a->y = ovPix(ay16);
                b->x = a->x + ovPix(bx16 - ax16);
                b->y = a->y + ovPix(by16 - ay16);
                a->s = (float)(q->u0 * 16);
                a->t = (float)(q->v0 * 16);
                b->s = (float)(q->u1 * 16);
                b->t = (float)(q->v1 * 16);
                a->q = b->q = 1.0f;
                memcpy(a->rgba, rgba, 4);
                memcpy(b->rgba, rgba, 4);
            }
            const uint32_t tex = n ? pageTexture(z, page) : 0;
            if (tex) {
                ovEmit(v, n, tex, flags);
            }
        }
        free(v);
    } else if (c.n > 0) {
        RdScreenVtx *v = malloc(sizeof(RdScreenVtx) * 2 * (size_t)c.n);
        if (v) {
            setState(flags);
            rd_sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
            for (int page = 0; page < z->pageCount; page++) {
                uint32_t n = 0;
                for (int i = 0; i < c.n; i++) {
                    const Quad *q = &c.q[i];
                    if (q->page != page) {
                        continue;
                    }
                    float ax = q->x0, ay = q->y0, bx = q->x1, by = q->y1;
                    mapXf(xf, &ax, &ay);
                    mapXf(xf, &bx, &by);
                    RdScreenVtx *a = &v[n++], *b = &v[n++];
                    memset(a, 0, sizeof(*a));
                    memset(b, 0, sizeof(*b));
                    a->x = gsX(ax);
                    a->y = gsY(ay);
                    b->x = gsX(bx);
                    b->y = gsY(by);
                    a->z = b->z = s_font.frame.z;
                    a->s = (float)(q->u0 * 16);
                    a->t = (float)(q->v0 * 16);
                    b->s = (float)(q->u1 * 16);
                    b->t = (float)(q->v1 * 16);
                    a->q = b->q = 1.0f;
                    memcpy(a->rgba, rgba, 4);
                    memcpy(b->rgba, rgba, 4);
                }
                if (n == 0) {
                    continue;
                }
                uint32_t tex = pageTexture(z, page);
                if (!tex) {
                    continue;
                }
                rd_texture((RdTex){tex}, RD_TEXFN_MODULATE, RD_TCC_RGBA);
                /* continuous quads (no GS-pixel snap on a scaled target) */
                rd_screen_prims(RD_PRIM_SPRITES, v, n, RD_SPACE_UI, RD_UV_FIXED_CONTINUOUS,
                                textKey(utf8, flags, page));
            }
            free(v);
        }
    }
#else
    (void)rgba;
    (void)xf;
#endif
    free(c.q);
}

void ui_draw_text(float x, float y, float size, const uint8_t rgba[4], const char *utf8,
                  unsigned flags)
{
    ui_draw_text_xf(x, y, size, rgba, utf8, flags, NULL);
}

/* ------------------------------------------------ sheet text (ui_internal.h) */

/* stb's scales of a sheet em of emRows texel rows: a texel row is a field
   line (two y units) and a texel column an x unit, so the horizontal scale
   is the vertical one times 2 * UI_X_PER_Y (the typeface's proportions on
   the 4:3 screen), times the sheets' width (ui_internal.h UI_SHEET_WIDTH)
   and the item's wx */
static float s_sheetWidth = UI_SHEET_WIDTH;

float ui__sheet_set_width(float k)
{
    const float old = s_sheetWidth;
    s_sheetWidth = k;
    return old;
}

/* The Japanese, Korean and Chinese glyphs set proportionally (ui_internal.h
   ui__sheet_set_kana_gap): below 0 off, else each Noto Sans JP, KR or TC glyph with
   an outline advances by its outline's width plus this many texels, its
   ink starting at the pen */
static float s_kanaGap = -1.0f;

float ui__sheet_set_kana_gap(float gap)
{
    const float old = s_kanaGap;
    s_kanaGap = gap;
    return old;
}

/* a glyph's advance in texels at the horizontal scale sx (scale strip
   texels a sheet texel), and in *lead the texels its outline is moved left
   by (the proportional Japanese and Korean glyphs: their left bearing) */
static float sheetAdvance(FontGlyph f, float sx, int scale, float *lead)
{
    *lead = 0.0f;
    if (s_kanaGap >= 0.0f &&
        (f.info == &s_font.ja || f.info == &s_font.ko || f.info == &s_font.zh)) {
        int x0, y0, x1, y1;
        if (stbtt_GetGlyphBox(f.info, f.g, &x0, &y0, &x1, &y1) && x1 > x0) {
            *lead = (float)x0 * f.k * sx;
            return (float)(x1 - x0) * f.k * sx + s_kanaGap * (float)scale;
        }
    }
    return advanceUnits(f) * sx;
}

static void sheetScales(float emRows, float wx, float *sx, float *sy)
{
    const float y = stbtt_ScaleForMappingEmToPixels(&s_font.info, emRows > 0.01f ? emRows : 0.01f);
    *sy = y;
    *sx = y * 2.0f * UI_X_PER_Y * s_sheetWidth * wx;
}

void ui__sheet_v_metrics(float emRows, float *ascent, float *descent, float *lineStep, float *cap)
{
    float sx = 0.0f, sy = 0.0f;
    const int ok = ui_font_init();
    if (ok) {
        sheetScales(emRows, 1.0f, &sx, &sy);
    }
    if (ascent) {
        *ascent = ok ? (float)s_font.ascent * sy : 0.0f;
    }
    if (descent) {
        *descent = ok ? (float)-s_font.descent * sy : 0.0f;
    }
    if (lineStep) {
        *lineStep = ok ? (float)(s_font.ascent - s_font.descent + s_font.lineGap) * sy : 0.0f;
    }
    if (cap) {
        *cap = ok ? (float)s_font.capHeight * sy : 0.0f;
    }
}

float ui__sheet_line_width(float emRows, float wx, float track, const char *utf8, size_t len)
{
    if (!utf8 || !ui_font_init()) {
        return 0.0f;
    }
    float sx, sy;
    sheetScales(emRows, wx, &sx, &sy);
    const char *s = utf8, *end = utf8 + len;
    float pen = 0.0f;
    uint32_t prev = 0, cp;
    while (s < end && (cp = ui_utf8_next(&s)) != 0) {
        const FontGlyph f = fontGlyph(cp);
        if (prev) {
            pen += kernUnits(prev, cp) * sx + track;
        }
        float lead;
        pen += sheetAdvance(f, sx, 1, &lead);
        prev = cp;
    }
    return pen;
}

int ui__sheet_line_glyphs(uint8_t *cov, int w, int h, int stride, float emRows, float wx,
                          float track, float penX, float baseY, const char *utf8, size_t len,
                          int scale, int from, int to, UiSheetGlyph *out, int max)
{
    if (!utf8 || w <= 0 || h <= 0 || scale < 1 || !ui_font_init()) {
        return 0;
    }
    float sx, sy;
    sheetScales(emRows, wx, &sx, &sy);
    /* scale texels a sheet texel: the em, the pen, the baseline and
       the tracking in the strip's own texels (1: as they are) */
    if (scale > 1) {
        const float k = (float)scale;
        sx *= k;
        sy *= k;
        track *= k;
        penX *= k;
        baseY *= k;
    }
    const char *s = utf8, *end = utf8 + len;
    uint32_t prev = 0, cp;
    const float by = floorf(baseY), fy = baseY - by;
    uint8_t *tmp = NULL;
    size_t tmpSize = 0;
    int n = 0;
    for (; s < end; n++) {
        const char *const at = s;
        if ((cp = ui_utf8_next(&s)) == 0) {
            break;
        }
        const FontGlyph f = fontGlyph(cp);
        if (prev) {
            penX += kernUnits(prev, cp) * sx + track;
        }
        prev = cp;
        float lead;
        const float adv = sheetAdvance(f, sx, scale, &lead);
        /* the glyph at its fractional pen: the whole part places the
           bitmap, the fraction shifts the outline inside it */
        const float gx = penX - lead;
        const float bx = floorf(gx), fx = gx - bx;
        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBoxSubpixel(f.info, f.g, sx * f.k, sy * f.k, fx, fy, &x0, &y0, &x1,
                                        &y1);
        const int gw = x1 - x0, gh = y1 - y0;
        if (out && n < max) {
            out[n] = (UiSheetGlyph){cp, (int)(at - utf8), penX, adv, (int)bx + x0, (int)bx + x1};
        }
        if (cov && gw > 0 && gh > 0 && n >= from && n < to) {
            const size_t need = (size_t)gw * (size_t)gh;
            if (need > tmpSize) {
                uint8_t *t = realloc(tmp, need);
                if (!t) {
                    break;
                }
                tmp = t;
                tmpSize = need;
            }
            stbtt_MakeGlyphBitmapSubpixel(f.info, tmp, gw, gh, gw, sx * f.k, sy * f.k, fx, fy, f.g);
            const int ox = (int)bx + x0, oy = (int)by + y0;
            for (int r = 0; r < gh; r++) {
                const int yy = oy + r;
                if (yy < 0 || yy >= h) {
                    continue;
                }
                for (int k = 0; k < gw; k++) {
                    const int xx = ox + k;
                    if (xx < 0 || xx >= w) {
                        continue;
                    }
                    /* overlapping glyphs (kerned pairs): the larger coverage */
                    uint8_t *d = &cov[(size_t)yy * (size_t)stride + (size_t)xx];
                    const uint8_t c = tmp[(size_t)r * (size_t)gw + (size_t)k];
                    if (c > *d) {
                        *d = c;
                    }
                }
            }
        }
        penX += adv;
    }
    free(tmp);
    return n;
}

void ui__sheet_raster_line(uint8_t *cov, int w, int h, int stride, float emRows, float wx,
                           float track, float penX, float baseY, const char *utf8, size_t len,
                           int scale)
{
    if (cov) {
        (void)ui__sheet_line_glyphs(cov, w, h, stride, emRows, wx, track, penX, baseY, utf8, len,
                                    scale, 0, INT_MAX, NULL, 0);
    }
}

uint64_t ui__text_key(const char *utf8, unsigned flags, int page)
{
#ifdef ICO_RD
    return textKey(utf8 ? utf8 : "", flags, page);
#else
    (void)utf8;
    (void)flags;
    (void)page;
    return 0;
#endif
}

#ifdef ICO_RD
/* n sprites of texture tex: on the output in overlay mode, else into the
   current list */
static void emitTexSprites(uint32_t tex, const RdScreenVtx *v, int n, unsigned flags, uint64_t key)
{
    if (s_ov.active) {
        ovEmit(v, (uint32_t)(2 * n), tex, flags);
    } else {
        setState(flags);
        rd_sampler(RD_FILTER_LINEAR, RD_FILTER_LINEAR, RD_WRAP_CLAMP, RD_WRAP_CLAMP);
        rd_texture((RdTex){tex}, RD_TEXFN_MODULATE, RD_TCC_RGBA);
        rd_screen_prims(RD_PRIM_SPRITES, v, (uint32_t)(2 * n), RD_SPACE_UI, RD_UV_FIXED_CONTINUOUS,
                        key);
    }
}

void ui__draw_tex_quads(uint32_t tex, const UiTexQuad *q, int n, const uint8_t rgba[4],
                        unsigned flags, const UiXform *xf, uint64_t key)
{
    if (!tex || !q || n <= 0) {
        return;
    }
    RdScreenVtx *v = malloc(sizeof(RdScreenVtx) * 2 * (size_t)n);
    if (!v) {
        return;
    }
    memset(v, 0, sizeof(RdScreenVtx) * 2 * (size_t)n);
    for (int i = 0; i < n; i++) {
        float ax = q[i].x0, ay = q[i].y0, bx = q[i].x1, by = q[i].y1;
        mapXf(xf, &ax, &ay);
        mapXf(xf, &bx, &by);
        RdScreenVtx *a = &v[2 * i], *b = &v[2 * i + 1];
        if (s_ov.active) {
            /* magnified onto the output: continuous, the shader rebuilds
               the sheet's texels and blends them bilinearly */
            float ax16, ay16, bx16, by16;
            ui_overlay_map(ax, ay, &ax16, &ay16);
            ui_overlay_map(bx, by, &bx16, &by16);
            a->x = (int32_t)lrintf(ax16);
            a->y = (int32_t)lrintf(ay16);
            b->x = (int32_t)lrintf(bx16);
            b->y = (int32_t)lrintf(by16);
        } else {
            a->x = gsX(ax);
            a->y = gsY(ay);
            b->x = gsX(bx);
            b->y = gsY(by);
            a->z = b->z = s_font.frame.z;
        }
        a->s = q[i].u0 * 16.0f;
        a->t = q[i].v0 * 16.0f;
        b->s = q[i].u1 * 16.0f;
        b->t = q[i].v1 * 16.0f;
        a->q = b->q = 1.0f;
        memcpy(a->rgba, rgba, 4);
        memcpy(b->rgba, rgba, 4);
    }
    emitTexSprites(tex, v, n, flags, key);
    free(v);
}
#endif

#ifdef ICO_RD
void ui__draw_tex_slices(uint32_t tex, const UiTexSlice *sl, int n, const UiTexQuad *whole,
                         const uint8_t rgba[4], unsigned flags, const UiXform *xf, uint64_t key)
{
    const float cols = whole ? whole->u1 - whole->u0 : 0.0f;
    if (!tex || !sl || n <= 0 || !(cols > 0.0f)) {
        return;
    }
    RdScreenVtx *v = calloc(2 * (size_t)n, sizeof(*v));
    if (!v) {
        return;
    }
    /* the whole quad's corners as ui__draw_tex_quads puts them */
    float ax = whole->x0, ay = whole->y0, bx = whole->x1, by = whole->y1;
    mapXf(xf, &ax, &ay);
    mapXf(xf, &bx, &by);
    int32_t x0, y0, x1, y1;
    if (s_ov.active) {
        float ax16, ay16, bx16, by16;
        ui_overlay_map(ax, ay, &ax16, &ay16);
        ui_overlay_map(bx, by, &bx16, &by16);
        x0 = (int32_t)lrintf(ax16);
        y0 = (int32_t)lrintf(ay16);
        x1 = (int32_t)lrintf(bx16);
        y1 = (int32_t)lrintf(by16);
    } else {
        x0 = gsX(ax);
        y0 = gsY(ay);
        x1 = gsX(bx);
        y1 = gsY(by);
    }
    int m = 0;
    for (int i = 0; i < n; i++) {
        /* a cut on the sixteenth of a pixel nearest its column, and the
           column at that sixteenth: the texels a pixel reads are the
           whole quad's */
        int32_t x[2];
        float u[2];
        for (int e = 0; e < 2; e++) {
            const double c = e ? sl[i].c1 : sl[i].c0;
            x[e] = c <= 0.0            ? x0
                   : c >= (double)cols ? x1
                                       : x0 + (int32_t)lrint((double)(x1 - x0) * c / (double)cols);
            u[e] = x1 != x0 ? (float)((double)(x[e] - x0) * (double)cols / (double)(x1 - x0) +
                                      (double)(sl[i].u - sl[i].c0))
                            : (float)sl[i].u;
        }
        if (x[0] == x[1]) {
            continue;
        }
        RdScreenVtx *a = &v[2 * m], *b = &v[2 * m + 1];
        a->x = x[0];
        a->y = y0;
        b->x = x[1];
        b->y = y1;
        if (!s_ov.active) {
            a->z = b->z = s_font.frame.z;
        }
        a->s = u[0] * 16.0f;
        a->t = (float)sl[i].v * 16.0f;
        b->s = u[1] * 16.0f;
        b->t = ((float)sl[i].v + (whole->v1 - whole->v0)) * 16.0f;
        a->q = b->q = 1.0f;
        memcpy(a->rgba, rgba, 4);
        memcpy(b->rgba, rgba, 4);
        m++;
    }
    if (m > 0) {
        emitTexSprites(tex, v, m, flags, key);
    }
    free(v);
}
#endif

void ui_draw_rect(float x0, float y0, float x1, float y1, const uint8_t rgba[4])
{
#ifdef ICO_RD
    RdScreenVtx v[2];
    memset(v, 0, sizeof(v));
    if (s_ov.active) {
        /* both corners on whole output pixels */
        float ax, ay, bx, by;
        ui_overlay_map(x0, y0, &ax, &ay);
        ui_overlay_map(x1, y1, &bx, &by);
        v[0].x = ovPix(ax);
        v[0].y = ovPix(ay);
        v[1].x = ovPix(bx);
        v[1].y = ovPix(by);
        v[0].q = v[1].q = 1.0f;
        memcpy(v[0].rgba, rgba, 4);
        memcpy(v[1].rgba, rgba, 4);
        ovEmit(v, 2, 0, 0);
        return;
    }
    v[0].x = gsX(x0);
    v[0].y = gsY(y0);
    v[1].x = gsX(x1);
    v[1].y = gsY(y1);
    v[0].z = v[1].z = s_font.frame.z;
    v[0].q = v[1].q = 1.0f;
    memcpy(v[0].rgba, rgba, 4);
    memcpy(v[1].rgba, rgba, 4);
    setState(0);
    rd_texture_off();
    rd_screen_prims(RD_PRIM_SPRITES, v, 2, RD_SPACE_UI, 0, rectKey());
#else
    (void)x0;
    (void)y0;
    (void)x1;
    (void)y1;
    (void)rgba;
#endif
}
