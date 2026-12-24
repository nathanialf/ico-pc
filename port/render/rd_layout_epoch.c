/* rd_layout_epoch.c: the layout a frame was recorded for (rd_layout_epoch.h). */
#include "rd_layout_epoch.h"

#include "rd_internal.h"

static struct {
    uint32_t gsW, gsH;
    int preset;
    float aspect;
    uint32_t number;
} s_layout = {.number = 1u};

/* the number the last line was written at; the presenting thread's */
static uint32_t s_said;

bool rd__layout_note(void)
{
    if (s_layout.gsW == g_rd.gsW && s_layout.gsH == g_rd.gsH &&
        s_layout.preset == (int)g_rd.settings.preset && s_layout.aspect == g_rd.settings.aspect) {
        return false;
    }
    s_layout.gsW = g_rd.gsW;
    s_layout.gsH = g_rd.gsH;
    s_layout.preset = (int)g_rd.settings.preset;
    s_layout.aspect = g_rd.settings.aspect;
    const uint32_t n = s_layout.number + 1u;
    __atomic_store_n(&s_layout.number, n != 0u ? n : 1u, __ATOMIC_RELEASE);
    return true;
}

uint32_t rd__layout_now(void)
{
    return __atomic_load_n(&s_layout.number, __ATOMIC_ACQUIRE);
}

bool rd__layout_stale(const RdFrame *f)
{
    const uint32_t now = rd__layout_now();
    if (f == NULL || f->layout == 0u || f->layout == now) {
        return false;
    }
    if (__atomic_exchange_n(&s_said, now, __ATOMIC_ACQ_REL) != now) {
        rd__log("display change: frame %u, recorded for the layout before it (%ux%u), is not "
                "shown: the next picture is the first one recorded after the change (%ux%u)",
                f->number, f->gsW, f->gsH, g_rd.gsW, g_rd.gsH);
    }
    return true;
}

/* rd_set_layout_size: in force, and waiting for the settings after it */
static struct {
    uint32_t w, h;
} s_size, s_sizeNext;

void rd_set_layout_size(uint32_t width, uint32_t height)
{
    s_sizeNext.w = width;
    s_sizeNext.h = height;
}

void rd__layout_size_take(void)
{
    s_size = s_sizeNext;
}

bool rd__layout_size(uint32_t *w, uint32_t *h)
{
    if (s_size.w == 0u || s_size.h == 0u) {
        return false;
    }
    if (w != NULL && h != NULL) {
        *w = s_size.w;
        *h = s_size.h;
    }
    return true;
}
