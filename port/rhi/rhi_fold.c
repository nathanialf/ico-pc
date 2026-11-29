/* rhi_fold.c: the tests' fold of the command stream and of the bytes
 * written for the GPU (rhi_fold.h). */
#include "rhi_fold.h"

#include <stdlib.h>
#include <string.h>

bool g_rhiFoldOn;

static bool s_read;
static uint64_t s_cmd = 14695981039346656037ull, s_calls;
static uint64_t s_byte = 14695981039346656037ull, s_bytes;

/* the upload buffers written this frame and their highest byte */
#define FOLD_BUFS 32

static struct {
    uint32_t id;
    uint64_t hi;
} s_buf[FOLD_BUFS];

static uint32_t s_nbuf;

void rhi_fold_setup(void)
{
    if (s_read) {
        return;
    }
    s_read = true;
    const char *e = getenv("ICO_RHI_FOLD");
    g_rhiFoldOn = e != NULL && strcmp(e, "1") == 0;
}

static uint64_t fold32(uint64_t h, uint32_t w)
{
    for (int i = 0; i < 4; i++) {
        h = (h ^ (w & 0xFFu)) * 1099511628211ull;
        w >>= 8;
    }
    return h;
}

void rhi_fold_call(uint32_t op, const uint32_t *w, uint32_t n)
{
    s_cmd = fold32(s_cmd, 0xC0DE0000u | op);
    for (uint32_t i = 0; i < n; i++) {
        s_cmd = fold32(s_cmd, w[i]);
    }
    s_calls++;
}

void rhi_fold_words(const uint32_t *w, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        s_cmd = fold32(s_cmd, w[i]);
    }
}

void rhi_fold_written(RhiBuffer b, uint64_t hi)
{
    for (uint32_t i = 0; i < s_nbuf; i++) {
        if (s_buf[i].id == b.id) {
            s_buf[i].hi = hi > s_buf[i].hi ? hi : s_buf[i].hi;
            return;
        }
    }
    if (s_nbuf < FOLD_BUFS) {
        s_buf[s_nbuf].id = b.id;
        s_buf[s_nbuf].hi = hi;
        s_nbuf++;
    }
}

void rhi_fold_list_end(void *(*map)(RhiBuffer))
{
    for (uint32_t i = 0; i < s_nbuf; i++) {
        const uint8_t *p = map((RhiBuffer){s_buf[i].id});
        if (p == NULL) {
            continue;
        }
        uint64_t h = s_byte;
        for (uint64_t k = 0; k < s_buf[i].hi; k++) {
            h = (h ^ p[k]) * 1099511628211ull;
        }
        s_byte = h;
        s_bytes += s_buf[i].hi;
    }
    s_nbuf = 0;
}

void rhi_fold_take(RhiFoldSums *out)
{
    out->cmdFold = s_cmd;
    out->cmdCalls = s_calls;
    out->byteFold = s_byte;
    out->bytes = s_bytes;
}
