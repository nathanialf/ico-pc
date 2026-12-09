/*
 * port/platform/bench_rows.c
 *
 * The rc bench's rows chosen by the host (bench_rows.h).  Pure C.
 */
#include "bench_rows.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static const struct {
    const char *name;
    unsigned fam;
} k_fams[] = {
    {"effects", ICO_BENCH_FAM_EFFECTS}, {"scene", ICO_BENCH_FAM_SCENE},
    {"shadows", ICO_BENCH_FAM_SHADOWS}, {"glow", ICO_BENCH_FAM_GLOW},
    {"nodual", ICO_BENCH_FAM_NODUAL},   {"floor", ICO_BENCH_FAM_FLOOR},
    {"adreno", ICO_BENCH_FAM_ADRENO},   {"vfetch", ICO_BENCH_FAM_VFETCH},
};

static int wordChar(int c)
{
    return isalnum(c) || c == '_' || c == '-' || c == '\'' || c == '(' || c == ')' || c == ':' ||
           c == '.';
}

int ico_bench_rows_parse(const char *rows, IcoBenchRows *out, char *why, size_t n)
{
    memset(out, 0, sizeof(*out));
    if (n) {
        why[0] = '\0';
    }
    if (rows == NULL || rows[0] == '\0') {
        snprintf(out->text, sizeof(out->text), "all");
        return 0;
    }
    if (strlen(rows) >= sizeof(out->text)) {
        snprintf(why, n, "ROWS is longer than %d characters", ICO_BENCH_ROWS_TEXT - 1);
        return -1;
    }
    snprintf(out->text, sizeof(out->text), "%s", rows);
    int all = 0;
    const char *p = rows;
    for (;;) {
        size_t len = strcspn(p, "+,");
        if (len == 0) {
            snprintf(why, n, "an empty item in ROWS \"%s\"", rows);
            return -1;
        }
        if (len >= ICO_BENCH_ROWS_WORD) {
            snprintf(why, n, "an item of ROWS is longer than %d characters",
                     ICO_BENCH_ROWS_WORD - 1);
            return -1;
        }
        char item[ICO_BENCH_ROWS_WORD];
        for (size_t i = 0; i < len; i++) {
            if (!wordChar((unsigned char)p[i])) {
                snprintf(why, n,
                         "ROWS takes letters, digits and _ - ' ( ) : . in its items (a '_' for a "
                         "space), not '%c'",
                         p[i]);
                return -1;
            }
            item[i] = (char)tolower((unsigned char)p[i]);
        }
        item[len] = '\0';
        unsigned fam = 0;
        for (size_t k = 0; k < sizeof(k_fams) / sizeof(k_fams[0]); k++) {
            if (strcmp(item, k_fams[k].name) == 0) {
                fam = k_fams[k].fam;
            }
        }
        if (strcmp(item, "all") == 0) {
            all = 1;
        } else if (fam) {
            out->fam |= fam;
        } else {
            if (out->nWords >= ICO_BENCH_ROWS_WORDS) {
                snprintf(why, n, "more than %d parts of row names in ROWS", ICO_BENCH_ROWS_WORDS);
                return -1;
            }
            char *w = out->word[out->nWords++];
            for (size_t i = 0; i <= len; i++) {
                w[i] = item[i] == '_' ? ' ' : item[i];
            }
        }
        p += len;
        if (*p == '\0') {
            break;
        }
        p++;
        if (*p == '\0') {
            snprintf(why, n, "an empty item at the end of ROWS \"%s\"", rows);
            return -1;
        }
    }
    out->any = !all;
    if (all) {
        out->fam = 0;
        out->nWords = 0;
    }
    return 0;
}

/* name contains w, ignoring case */
static int contains(const char *name, const char *w)
{
    const size_t lw = strlen(w);
    for (const char *s = name; *s; s++) {
        size_t i = 0;
        while (i < lw && s[i] && tolower((unsigned char)s[i]) == w[i]) {
            i++;
        }
        if (i == lw) {
            return 1;
        }
    }
    return lw == 0;
}

int ico_bench_rows_match(const IcoBenchRows *sel, const char *name, unsigned fam)
{
    if (sel == NULL || !sel->any || (name && strcmp(name, "baseline") == 0)) {
        return 1;
    }
    if ((sel->fam & fam) != 0u) {
        return 1;
    }
    for (int i = 0; name && i < sel->nWords; i++) {
        if (contains(name, sel->word[i])) {
            return 1;
        }
    }
    return 0;
}

int ico_bench_rows_offer(const IcoBenchRows *sel, const char *name, unsigned fam)
{
    if ((fam == ICO_BENCH_FAM_FLOOR || fam == ICO_BENCH_FAM_ADRENO ||
         fam == ICO_BENCH_FAM_VFETCH) &&
        (sel == NULL || !sel->any)) {
        return 0; /* the floor's, the adreno and the vertex fetch rows: only where ROWS takes them */
    }
    return ico_bench_rows_match(sel, name, fam);
}

const char *ico_bench_fam_words(unsigned fam, char *buf, size_t n)
{
    size_t at = 0;
    if (n == 0) {
        return buf;
    }
    buf[0] = '\0';
    for (size_t k = 0; k < sizeof(k_fams) / sizeof(k_fams[0]); k++) {
        if ((fam & k_fams[k].fam) != 0u && at < n) {
            const int w = snprintf(buf + at, n - at, "%s%s", at ? "+" : "", k_fams[k].name);
            at = w > 0 ? at + (size_t)w : at;
        }
    }
    if (buf[0] == '\0') {
        snprintf(buf, n, "none");
    }
    return buf;
}

const char *ico_bench_rows_words(const IcoBenchRows *sel, char *buf, size_t n)
{
    size_t at = 0;
    if (n == 0) {
        return buf;
    }
    buf[0] = '\0';
    if (sel == NULL || !sel->any) {
        snprintf(buf, n, "every row");
        return buf;
    }
    for (size_t k = 0; k < sizeof(k_fams) / sizeof(k_fams[0]); k++) {
        if ((sel->fam & k_fams[k].fam) != 0u && at < n) {
            const int w = snprintf(buf + at, n - at, "%s%s", at ? ", " : "", k_fams[k].name);
            at = w > 0 ? at + (size_t)w : at;
        }
    }
    for (int i = 0; i < sel->nWords && at < n; i++) {
        const int w =
            snprintf(buf + at, n - at, "%srows named like \"%s\"", at ? ", " : "", sel->word[i]);
        at = w > 0 ? at + (size_t)w : at;
    }
    return buf;
}
