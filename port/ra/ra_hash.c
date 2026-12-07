/*
 * port/ra/ra_hash.c
 *
 * The disc's RetroAchievements hash (ra_hash.h).
 */
#include "ra_hash.h"

#include <string.h>

#include "rhash/md5.h"

static int space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

size_t ico_ra_hash_boot_name(const char *cnf, size_t len, char *out, size_t n)
{
    static const char key[] = "BOOT2";
    static const char prefix[] = "cdrom0:";
    const size_t kl = sizeof(key) - 1, pl = sizeof(prefix) - 1;
    size_t i;

    if (out != NULL && n > 0) {
        out[0] = '\0';
    }
    if (cnf == NULL || out == NULL || n == 0) {
        return 0;
    }
    if (len > ICO_RA_HASH_CNF_MAX) {
        len = ICO_RA_HASH_CNF_MAX;
    }
    /* rcheevos reads the sector as a C string: the text ends at a 0 byte */
    {
        const char *z = memchr(cnf, '\0', len);

        if (z != NULL) {
            len = (size_t)(z - cnf);
        }
    }
    for (i = 0; i + kl <= len; i++) {
        size_t p, start;

        if (memcmp(cnf + i, key, kl) != 0) {
            continue;
        }
        p = i + kl;
        while (p < len && space(cnf[p])) {
            p++;
        }
        if (p >= len || cnf[p] != '=') {
            continue; /* not the line's key: look on */
        }
        p++;
        while (p < len && space(cnf[p])) {
            p++;
        }
        if (len - p >= pl && memcmp(cnf + p, prefix, pl) == 0) {
            p += pl;
        }
        while (p < len && cnf[p] == '\\') {
            p++;
        }
        start = p;
        while (p < len && !space(cnf[p]) && cnf[p] != ';') {
            p++;
        }
        if (p == start || p - start >= n) {
            return 0;
        }
        memcpy(out, cnf + start, p - start);
        out[p - start] = '\0';
        return p - start;
    }
    return 0;
}

int ico_ra_hash_compute(const char *name, uint64_t size, IcoRaHashReadFn fn, void *user,
                        char out[33])
{
    static const char hex[] = "0123456789abcdef";
    unsigned char buf[64 * 1024];
    md5_state_t md5;
    md5_byte_t digest[16];
    uint64_t at = 0;
    int i;

    if (out != NULL) {
        out[0] = '\0';
    }
    if (name == NULL || fn == NULL || out == NULL) {
        return -1;
    }
    if (size > ICO_RA_HASH_FILE_MAX) {
        size = ICO_RA_HASH_FILE_MAX;
    }
    md5_init(&md5);
    md5_append(&md5, (const md5_byte_t *)name, (int)strlen(name));
    while (at < size) {
        const size_t want = size - at < sizeof(buf) ? (size_t)(size - at) : sizeof(buf);
        const int64_t got = fn(user, at, buf, want);

        if (got != (int64_t)want) {
            return -1;
        }
        md5_append(&md5, buf, (int)want);
        at += want;
    }
    md5_finish(&md5, digest);
    for (i = 0; i < 16; i++) {
        out[2 * i] = hex[digest[i] >> 4];
        out[2 * i + 1] = hex[digest[i] & 15];
    }
    out[32] = '\0';
    return 0;
}
