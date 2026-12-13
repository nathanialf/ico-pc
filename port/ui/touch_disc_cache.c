/*
 * port/ui/touch_disc_cache.c
 *
 * The touch buttons' kept pictures as a file's bytes (touch_disc_cache.h).
 */
#include "touch_disc_cache.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "xxh3.h"

#define AT_VERSION 8
#define AT_FLAGS 12
#define AT_ID 16
#define AT_SRC 40
#define AT_COUNT 44
#define AT_HASH 48

static void put32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static uint32_t get32(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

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

/* a held picture's rectangle in range; 0 for none held (w = h = 0), -1 bad */
static int rectKind(const int uv[4])
{
    if (uv[2] == 0 && uv[3] == 0) {
        return 0;
    }
    return uv[0] >= 0 && uv[1] >= 0 && uv[0] <= 0x7FFF && uv[1] <= 0x7FFF && uv[2] > 0 &&
                   uv[3] > 0 && uv[2] <= UI_TOUCH_DISC_MAX_SIDE && uv[3] <= UI_TOUCH_DISC_MAX_SIDE
               ? 1
               : -1;
}

uint8_t *ui_touch_disc_cache_encode(const UiTouchDiscCache *c, const char *discId, size_t *n)
{
    const size_t body =
        UI_TOUCH_DISC_CACHE_HEAD + UI_TOUCH_DISC_PICTURES * (size_t)UI_TOUCH_DISC_CACHE_RECORD;
    size_t total = body, at = body;
    uint8_t *b;
    uint64_t hash;

    if (c == NULL || n == NULL || discId == NULL || discId[0] == '\0' ||
        strlen(discId) >= UI_TOUCH_DISC_CACHE_ID) {
        return NULL;
    }
    for (int g = 0; g < UI_TOUCH_DISC_PICTURES; g++) {
        const int k = rectKind(c->uv[g]);
        if (k < 0 || (k > 0 && c->px[g] == NULL)) {
            return NULL;
        }
        total += k > 0 ? (size_t)c->uv[g][2] * (size_t)c->uv[g][3] * 4u : 0u;
    }
    b = calloc(total, 1);
    if (b == NULL) {
        return NULL;
    }
    memcpy(b, UI_TOUCH_DISC_CACHE_MAGIC, 8);
    put32(b + AT_VERSION, UI_TOUCH_DISC_CACHE_VERSION);
    put32(b + AT_FLAGS, c->pack ? 1u : 0u);
    snprintf((char *)b + AT_ID, UI_TOUCH_DISC_CACHE_ID, "%s", discId);
    put32(b + AT_SRC, (uint32_t)c->src);
    put32(b + AT_COUNT, UI_TOUCH_DISC_PICTURES);
    for (int g = 0; g < UI_TOUCH_DISC_PICTURES; g++) {
        uint8_t *r = b + UI_TOUCH_DISC_CACHE_HEAD + (size_t)g * UI_TOUCH_DISC_CACHE_RECORD;
        const int k = rectKind(c->uv[g]);
        for (int i = 0; i < 4; i++) {
            put32(r + i * 4, k > 0 ? (uint32_t)c->uv[g][i] : 0u);
        }
        if (k > 0) {
            const size_t px = (size_t)c->uv[g][2] * (size_t)c->uv[g][3] * 4u;
            snprintf((char *)r + 16, UI_TOUCH_DISC_NAME, "%s", c->sheet[g]);
            memcpy(b + at, c->px[g], px);
            at += px;
        }
    }
    hash = xxh3_64(b + UI_TOUCH_DISC_CACHE_HEAD, total - UI_TOUCH_DISC_CACHE_HEAD);
    put32(b + AT_HASH, (uint32_t)hash);
    put32(b + AT_HASH + 4, (uint32_t)(hash >> 32));
    *n = total;
    return b;
}

int ui_touch_disc_cache_decode(const uint8_t *buf, size_t n, const char *discId, int pack,
                               const int (*rows)[4], UiTouchDiscCache *out, int *held, char *why,
                               size_t whySize)
{
    const size_t body =
        UI_TOUCH_DISC_CACHE_HEAD + UI_TOUCH_DISC_PICTURES * (size_t)UI_TOUCH_DISC_CACHE_RECORD;
    char id[UI_TOUCH_DISC_CACHE_ID + 1];
    size_t at = body;
    uint64_t hash;
    int count = 0;

    if (held != NULL) {
        *held = 0;
    }
    if (buf == NULL || out == NULL || n < UI_TOUCH_DISC_CACHE_HEAD ||
        memcmp(buf, UI_TOUCH_DISC_CACHE_MAGIC, 8) != 0) {
        say(why, whySize, "damaged (no header in %zu bytes)", n);
        return -1;
    }
    if (get32(buf + AT_VERSION) != UI_TOUCH_DISC_CACHE_VERSION) {
        say(why, whySize, "another version's (%u, this one keeps %u)",
            (unsigned)get32(buf + AT_VERSION), (unsigned)UI_TOUCH_DISC_CACHE_VERSION);
        return -1;
    }
    memcpy(id, buf + AT_ID, UI_TOUCH_DISC_CACHE_ID);
    id[UI_TOUCH_DISC_CACHE_ID] = '\0';
    if (discId == NULL || strcmp(id, discId) != 0) {
        say(why, whySize, "another disc's (%.24s)", id);
        return -1;
    }
    if (n < body || n > UI_TOUCH_DISC_CACHE_MAX ||
        get32(buf + AT_COUNT) != UI_TOUCH_DISC_PICTURES) {
        say(why, whySize, "damaged (%u pictures in %zu bytes)", (unsigned)get32(buf + AT_COUNT), n);
        return -1;
    }
    hash = xxh3_64(buf + UI_TOUCH_DISC_CACHE_HEAD, n - UI_TOUCH_DISC_CACHE_HEAD);
    if (get32(buf + AT_HASH) != (uint32_t)hash ||
        get32(buf + AT_HASH + 4) != (uint32_t)(hash >> 32)) {
        say(why, whySize, "damaged (its %zu bytes do not match their hash)", n);
        return -1;
    }
    if ((get32(buf + AT_FLAGS) & 1u) != (pack ? 1u : 0u)) {
        say(why, whySize, "written with the texture pack option %s", pack ? "off" : "on");
        return -1;
    }
    memset(out, 0, sizeof(*out));
    out->pack = pack ? 1 : 0;
    out->src = (int)get32(buf + AT_SRC);
    for (int g = 0; g < UI_TOUCH_DISC_PICTURES; g++) {
        const uint8_t *r = buf + UI_TOUCH_DISC_CACHE_HEAD + (size_t)g * UI_TOUCH_DISC_CACHE_RECORD;
        int uv[4];
        for (int i = 0; i < 4; i++) {
            uv[i] = (int)(int32_t)get32(r + i * 4);
        }
        const int k = rectKind(uv);
        if (k == 0) {
            continue;
        }
        const size_t px = k > 0 ? (size_t)uv[2] * (size_t)uv[3] * 4u : 0u;
        if (k < 0 || px > n - at) {
            say(why, whySize, "damaged (picture %d: %d x %d at %d, %d)", g, uv[2], uv[3], uv[0],
                uv[1]);
            return -1;
        }
        if (rows != NULL && memcmp(rows[g], uv, sizeof(uv)) != 0) {
            say(why, whySize,
                "another layout's (picture %d: %d x %d at %d, %d, this disc's %d x %d at %d, %d)",
                g, uv[2], uv[3], uv[0], uv[1], rows[g][2], rows[g][3], rows[g][0], rows[g][1]);
            return -1;
        }
        memcpy(out->uv[g], uv, sizeof(uv));
        memcpy(out->sheet[g], r + 16, UI_TOUCH_DISC_NAME);
        out->sheet[g][UI_TOUCH_DISC_NAME - 1] = '\0';
        out->px[g] = buf + at;
        at += px;
        count++;
    }
    if (at != n) {
        say(why, whySize, "damaged (%zu bytes after its pictures)", n - at);
        return -1;
    }
    if (held != NULL) {
        *held = count;
    }
    return 0;
}

int ui_touch_disc_cache_path(char *out, size_t size, const char *dir, const char *discId)
{
    int r;

    if (out == NULL || size == 0 || dir == NULL || dir[0] == '\0' || discId == NULL ||
        discId[0] == '\0') {
        return -1;
    }
#ifdef _WIN32
    r = snprintf(out, size, "%s\\icon\\touch-%s.bin", dir, discId);
#else
    r = snprintf(out, size, "%s/icon/touch-%s.bin", dir, discId);
#endif
    return r < 0 || (size_t)r >= size ? -1 : 0;
}
