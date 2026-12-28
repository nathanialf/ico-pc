/* rd_sheet_pages.c: the pages of menu text at strip scale 3, baked where the
 * free memory allows (rd_sheet_pages.h says what and why). */
#include "rd_sheet_pages.h"

#include <stdio.h>

#include "rd_internal.h"
#include "rd_ring.h"
#include "rd_tex_need.h"
#include "rd_tex_phases.h"
#include "shader_consts.h"

#define MB (1024.0 * 1024.0)

/* draws by [scale - 1][baked], since the last 10 s line; the window's thread
   takes them */
static uint32_t s_drawn[ICO_SHEET_SCALE_MAX][2];
static uint32_t s_pages;     /* of scale 3, baked */
static uint32_t s_pagesKb;   /* their bytes */
static uint32_t s_goneLines; /* the refusals said, 16 at most */
static uint32_t s_askLines;  /* the first 16 said */

static uint64_t pageBytes(const RdTexRec *t)
{
    return ((uint64_t)t->w + 2u * ICO_SHEET_BAKE_AX) * ((uint64_t)t->h + 2u * ICO_SHEET_BAKE_AY) *
           4u;
}

/* the bytes its first upload takes, or one after its ink changed
   (rd_tex.c rd__sheet_bake_rows: the coverage half and the apron) */
static uint64_t pageUploadBytes(const RdTexRec *t)
{
    return ((uint64_t)t->w + 2u * ICO_SHEET_BAKE_AX) *
           ((uint64_t)t->h / 2u + 2u * ICO_SHEET_BAKE_AY) * 4u;
}

/* the pages of 3x that have their room, but t (NULL none): how many, their
   bytes and their uploads' */
static uint32_t pagesHeld(const RdTexRec *t, uint64_t *held, uint64_t *up)
{
    uint32_t pages = 0;
    *held = *up = 0;
    for (uint32_t i = 0; g_rd.textures && i < RD_MAX_TEXTURES; i++) {
        const RdTexRec *o = &g_rd.textures[i];
        if (o != t && rd__tex_live(o) && o->kind == RD_TEXKIND_IMAGE && o->sheetFits) {
            *held += pageBytes(o);
            *up += pageUploadBytes(o);
            pages++;
        }
    }
    return pages;
}

static void pagesStore(uint32_t pages, uint64_t held)
{
    __atomic_store_n(&s_pages, pages, __ATOMIC_RELAXED);
    __atomic_store_n(&s_pagesKb, (uint32_t)(held / 1024u), __ATOMIC_RELAXED);
}

bool rd__sheet_page_fits(uint64_t bytes, uint64_t held, uint64_t rings, uint64_t avail,
                         uint64_t *most)
{
    *most = (avail + held) / 8u;
    return held + bytes + rings <= *most;
}

void rd__sheet_page_ask(RdTexRec *t)
{
    const bool had = t->sheetFits != 0;
    t->sheetFits = 0;
    if (t->sheetScale != 3u || !g_rd.profile.sheetBake2x) {
        return;
    }
    uint64_t held = 0, up = 0, avail = 0, most = 0;
    uint32_t pages = pagesHeld(t, &held, &up);
    const uint64_t bytes = pageBytes(t);
    const uint64_t rings = rd__ring_growth(up + pageUploadBytes(t));
    const bool said = rd__tex_phases_available(&avail);
    /* a page that had its room keeps it: its memory is out of `avail` */
    t->sheetFits = had || (said && rd__sheet_page_fits(bytes, held, rings, avail, &most));
    if (t->sheetFits) {
        held += bytes;
        pages++;
    }
    pagesStore(pages, held);
    if (had || ++s_askLines > 16u) {
        return;
    }
    if (!said) {
        rd__log("text: a page of menu text at 3x (%ux%u) drawn by the sheet shader: the system "
                "does not say how much memory is free, and baked it takes %.1f MB",
                t->w, t->h, (double)bytes / MB);
        return;
    }
    rd__log("text: a page of menu text at 3x (%ux%u) %s: %.1f MB on the graphics side (%.1f MB "
            "unbaked), %u such pages hold %.1f MB, and the upload rings grow by up to %.1f MB "
            "where one picture uploads them all and this one; at most %.1f MB together: an eighth "
            "of the memory available without them, %.0f MB available now",
            t->w, t->h, t->sheetFits ? "baked (four reads a pixel)" : "drawn by the sheet shader",
            (double)bytes / MB, (double)t->w * t->h / MB, pages, (double)held / MB,
            (double)rings / MB, (double)most / MB, (double)avail / MB);
}

bool rd__sheet_page_refused(RdTexRec *t, const char *why)
{
    if (!rd__sheet_baked(t)) {
        return false;
    }
    t->sheetFits = 0;
    t->sheetShader = 1; /* not asked for again: a page made anew asks */
    uint64_t held = 0, up = 0;
    const uint32_t pages = pagesHeld(NULL, &held, &up);
    pagesStore(pages, held);
    if (++s_goneLines <= 16u) {
        rd__log("text: a page of menu text at %ux (%ux%u): %s, %.1f MB baked: drawn by the sheet "
                "shader from its %.1f MB of coverage instead",
                t->sheetScale, t->w, t->h, why, (double)pageBytes(t) / MB,
                (double)t->w * t->h / MB);
    }
    return true;
}

uint32_t rd__sheet_pages_ring_refused(void)
{
    uint32_t n = 0;
    for (uint32_t i = 0; g_rd.textures && i < RD_MAX_TEXTURES; i++) {
        RdTexRec *t = &g_rd.textures[i];
        if (!rd__tex_live(t) || !t->dirty || !rd__sheet_baked(t) || rd__tex_need_waits(t)) {
            continue;
        }
        /* a strip's own rectangle takes less than the coverage would */
        const uint64_t rect = (uint64_t)(t->dirtyX1 - t->dirtyX0) * (t->dirtyY1 - t->dirtyY0) * 4u;
        if (!t->rhi.id || !t->sheetBaked || rect > (uint64_t)t->w * t->h) {
            n += rd__sheet_page_refused(t, "no upload ring large enough");
        }
    }
    return n;
}

void rd__sheet_pages_drawn(const RdTexRec *t)
{
    if (t && t->kind == RD_TEXKIND_IMAGE && t->format == RD_TEXEL_SHEET && t->sheetScale >= 1u &&
        t->sheetScale <= ICO_SHEET_SCALE_MAX) {
        __atomic_fetch_add(&s_drawn[t->sheetScale - 1u][t->sheetBaked != 0], 1u, __ATOMIC_RELAXED);
    }
}

int rd__sheet_pages_block(char *out, size_t size)
{
    uint32_t n[2] = {0, 0};
    char by[2][96] = {"", ""};
    for (int b = 0; b < 2; b++) {
        size_t at = 0;
        for (uint32_t s = 0; s < ICO_SHEET_SCALE_MAX; s++) {
            const uint32_t d = __atomic_exchange_n(&s_drawn[s][b], 0u, __ATOMIC_RELAXED);
            const int m = d && at < sizeof(by[b])
                              ? snprintf(by[b] + at, sizeof(by[b]) - at, "%s%u at %ux",
                                         at ? ", " : " (", d, s + 1u)
                              : 0;
            at += m > 0 ? (size_t)m : 0;
            n[b] += d;
        }
        if (at && at + 1u < sizeof(by[b])) {
            by[b][at] = ')';
            by[b][at + 1u] = '\0';
        }
    }
    if (n[0] + n[1] == 0u) {
        if (size) {
            out[0] = '\0';
        }
        return 0;
    }
    return snprintf(out, size,
                    "window: menu text: %u draws from baked pages%s, %u by the sheet shader%s; %u "
                    "pages of 3x baked, %.1f MB",
                    n[1], by[1], n[0], by[0], __atomic_load_n(&s_pages, __ATOMIC_RELAXED),
                    (double)__atomic_load_n(&s_pagesKb, __ATOMIC_RELAXED) / 1024.0);
}

void rd__sheet_pages_line(void)
{
    char line[400];
    if (rd__sheet_pages_block(line, sizeof(line)) > 0) {
        fprintf(stderr, "%s\n", line);
    }
}
