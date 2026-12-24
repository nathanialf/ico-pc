/*
 * port/platform/test/legacy_dir.h
 *
 * A legacy table's files (state_legacy.h) held in memory for the tests that
 * make one: put under their paths, read by lj_read as an IcoLegacyRead.
 */
#ifndef ICO_PLATFORM_TEST_LEGACY_DIR_H
#define ICO_PLATFORM_TEST_LEGACY_DIR_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "miniz.h"

/* a legacy table's files in memory, read as the game reads its assets */
typedef struct LjFile {
    char path[64];
    void *data;
    size_t n;
} LjFile;

typedef struct LjDir {
    LjFile f[12];
    int n;
} LjDir;

static inline int lj_read(void *user, const char *path, void **data, size_t *n, char *err,
                          size_t err_n)
{
    const LjDir *d = (const LjDir *)user;
    int i;

    for (i = 0; i < d->n; i++) {
        if (strcmp(d->f[i].path, path) == 0) {
            *data = malloc(d->f[i].n + 1);
            if (*data == NULL) {
                break;
            }
            memcpy(*data, d->f[i].data, d->f[i].n);
            *n = d->f[i].n;
            return 0;
        }
    }
    snprintf(err, err_n, "no such file");
    return -1;
}

static inline void lj_put(LjDir *d, const char *path, const void *b, size_t n)
{
    LjFile *f = &d->f[d->n++];

    snprintf(f->path, sizeof f->path, "%s", path);
    f->data = malloc(n ? n : 1);
    if (f->data != NULL) {
        memcpy(f->data, b, n);
    }
    f->n = n;
}

static inline void lj_put_z(LjDir *d, const char *path, const void *b, size_t n)
{
    size_t zn = 0;
    void *z = tdefl_compress_mem_to_heap(b, n, &zn, TDEFL_DEFAULT_MAX_PROBES);

    lj_put(d, path, z, zn);
    free(z);
}

static inline void lj_free(LjDir *d)
{
    int i;

    for (i = 0; i < d->n; i++) {
        free(d->f[i].data);
    }
    d->n = 0;
}

/* text gzipped into gz (at most 4096 bytes): its size */
static inline size_t lj_gzip(const char *text, size_t n, uint8_t *gz)
{
    size_t zn = 0, gn;
    void *z = tdefl_compress_mem_to_heap(text, n, &zn, TDEFL_DEFAULT_MAX_PROBES);
    const mz_ulong crc = mz_crc32(MZ_CRC32_INIT, (const unsigned char *)text, n);
    int k;

    static const uint8_t head[10] = {0x1f, 0x8b, 8, 0, 0, 0, 0, 0, 0, 0xff};

    if (z == NULL || zn > 4096 - 18) {
        free(z);
        return 0;
    }
    memcpy(gz, head, sizeof head);
    memcpy(gz + 10, z, zn);
    gn = 10 + zn;
    for (k = 0; k < 4; k++) {
        gz[gn++] = (uint8_t)(crc >> (8 * k));
    }
    for (k = 0; k < 4; k++) {
        gz[gn++] = (uint8_t)(n >> (8 * k));
    }
    free(z);
    return gn;
}

#endif /* ICO_PLATFORM_TEST_LEGACY_DIR_H */
