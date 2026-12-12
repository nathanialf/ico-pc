/* rd_check_record.c: a start-up self-test's verdict kept between starts
 * (rd_check_record.h). */
#include "rd_check_record.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "rd_internal.h"
#include "rd_ratecard.h"     /* rd__rc_device: the device as the rate card keys it */
#include "rd_start_checks.h" /* rd__checks_digest */
#include "host_fs.h"         /* ico_fopen, ico_rename_replace, ico_fsync */

/* ------------------------------------------------------------ the pure part */

size_t rd_ckr_key(char *out, size_t cap, const char *device, const char *version,
                  const char *inputs)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    const int n =
        snprintf(out, cap, "%s | %s | %s", device && device[0] ? device : "?",
                 version && version[0] ? version : "?", inputs && inputs[0] ? inputs : "?");
    return n < 0 ? 0u : ((size_t)n < cap ? (size_t)n : cap - 1u);
}

/* field i (0-based, tab-separated) of the line at s (up to its newline):
   its start and length; false past the line's fields */
static bool field(const char *s, size_t len, int i, const char **at, size_t *flen)
{
    size_t p = 0;
    for (int k = 0; k < i; k++) {
        while (p < len && s[p] != '\t') {
            p++;
        }
        if (p >= len) {
            return false;
        }
        p++;
    }
    size_t e = p;
    while (e < len && s[e] != '\t') {
        e++;
    }
    *at = s + p;
    *flen = e - p;
    return true;
}

static bool fieldIs(const char *s, size_t len, int i, const char *want)
{
    const char *f;
    size_t fl;
    return field(s, len, i, &f, &fl) && fl == strlen(want) && strncmp(f, want, fl) == 0;
}

static void fieldCopy(const char *s, size_t len, int i, char *out, size_t cap)
{
    const char *f;
    size_t fl;
    if (out == NULL || cap == 0) {
        return;
    }
    if (!field(s, len, i, &f, &fl)) {
        out[0] = '\0';
        return;
    }
    snprintf(out, cap, "%.*s", (int)fl, f);
}

/* a line of the record's form: five fields, the second a verdict */
static int lineVerdict(const char *s, size_t len)
{
    const char *f;
    size_t fl;
    if (!field(s, len, 4, &f, &fl) || field(s, len, 5, &f, &fl)) {
        return RD_CKR_RUN;
    }
    return fieldIs(s, len, 1, "passed")   ? RD_CKR_PASSED
           : fieldIs(s, len, 1, "failed") ? RD_CKR_FAILED
                                          : RD_CKR_RUN;
}

int rd_ckr_decide(const char *text, const char *unit, const char *key, char *date, size_t dateCap,
                  char *detail, size_t detailCap)
{
    if (date && dateCap) {
        date[0] = '\0';
    }
    if (detail && detailCap) {
        detail[0] = '\0';
    }
    if (text == NULL || unit == NULL || key == NULL) {
        return RD_CKR_RUN;
    }
    for (const char *s = text; *s;) {
        const size_t len = strcspn(s, "\n");
        const int v = lineVerdict(s, len);
        if (v != RD_CKR_RUN && fieldIs(s, len, 0, unit) && fieldIs(s, len, 4, key)) {
            fieldCopy(s, len, 2, date, dateCap);
            fieldCopy(s, len, 3, detail, detailCap);
            return v;
        }
        s += len + (s[len] == '\n');
    }
    return RD_CKR_RUN;
}

static size_t append(char *out, size_t cap, size_t at, const char *s, size_t len)
{
    if (at + len + 1u >= cap) {
        return at; /* past the buffer: the line left out */
    }
    memcpy(out + at, s, len);
    out[at + len] = '\n';
    out[at + len + 1u] = '\0';
    return at + len + 1u;
}

size_t rd_ckr_put(const char *text, const char *unit, bool pass, const char *date,
                  const char *detail, const char *key, char *out, size_t cap)
{
    if (out == NULL || cap == 0) {
        return 0;
    }
    out[0] = '\0';
    char line[1024];
    const int n = snprintf(line, sizeof line, "%s\t%s\t%s\t%s\t%s", unit ? unit : "?",
                           pass ? "passed" : "failed", date && date[0] ? date : "?",
                           detail && detail[0] ? detail : "-", key ? key : "?");
    if (n < 0 || (size_t)n >= sizeof line) {
        return 0;
    }
    /* no tab or newline inside a field but the separators */
    for (int i = 0; i < n; i++) {
        if (line[i] == '\n' || line[i] == '\r') {
            line[i] = ' ';
        }
    }
    size_t at = append(out, cap, 0, line, (size_t)n);
    int mine = 1, lines = 1;
    for (const char *s = text ? text : ""; *s;) {
        const size_t len = strcspn(s, "\n");
        if (lineVerdict(s, len) != RD_CKR_RUN && lines < RD_CKR_LINES) {
            const bool same = unit && fieldIs(s, len, 0, unit);
            if (!(same && key && fieldIs(s, len, 4, key)) && !(same && mine >= RD_CKR_PER_UNIT)) {
                at = append(out, cap, at, s, len);
                mine += same;
                lines++;
            }
        }
        s += len + (s[len] == '\n');
    }
    return at;
}

const char *rd_ckr_rerun(const char *word, const char *skip, long lossRow, char *out, size_t cap)
{
    if (out == NULL || cap == 0) {
        return NULL;
    }
    out[0] = '\0';
    if (word != NULL) {
        snprintf(out, cap, "the tests' word %s asks for the test", word);
    } else if (skip != NULL && skip[0] != '\0') {
        snprintf(out, cap, "%s", skip);
    } else if (lossRow > 0) {
        snprintf(out, cap, "the loss ladder: ICO_LOSS_ROW %ld", lossRow);
    } else {
        return NULL;
    }
    return out;
}

/* ------------------------------------------------------- the renderer's part */

const char *rd__ckr_version(void)
{
    const char *v = getenv("ICO_RATECARD_VERSION");
    return v != NULL && v[0] != '\0' ? v : "?";
}

/* the first of the unit's words set, "NAME=value" into buf; NULL when none */
static const char *wordSet(const char *const *names, char *buf, size_t cap)
{
    for (size_t i = 0; names != NULL && names[i] != NULL; i++) {
        const char *v = getenv(names[i]);
        if (v != NULL) {
            snprintf(buf, cap, "%s=%s", names[i], v);
            return buf;
        }
    }
    return NULL;
}

static void keyOf(const char *inputs, char *key, size_t cap)
{
    char device[200], in[400];
    rd__rc_device(device, sizeof device);
    snprintf(in, sizeof in, "%s, checks before %016llx", inputs ? inputs : "?",
             (unsigned long long)rd__checks_digest());
    (void)rd_ckr_key(key, cap, device, rd__ckr_version(), in);
}

static const char *fileName(void)
{
    const char *f = getenv("ICO_CHECKS_FILE");
    return f != NULL && f[0] != '\0' ? f : NULL;
}

static char s_text[16384];

static bool readFile(const char *path)
{
    s_text[0] = '\0';
    FILE *f = path ? ico_fopen(path, "rb") : NULL;
    if (f == NULL) {
        return false;
    }
    const size_t n = fread(s_text, 1, sizeof s_text - 1u, f);
    s_text[n] = '\0';
    fclose(f);
    return true;
}

int rd__ckr_lookup(const char *unit, const char *const *wordNames, const char *inputs, char *date,
                   size_t dateCap, char *detail, size_t detailCap)
{
    if (date && dateCap) {
        date[0] = '\0';
    }
    if (detail && detailCap) {
        detail[0] = '\0';
    }
    const char *file = fileName();
    if (file == NULL || !g_rd.hasDevice) {
        return RD_CKR_RUN; /* no record (the tests' tools) */
    }
    char key[700];
    keyOf(inputs, key, sizeof key);
    const int v = readFile(file)
                      ? rd_ckr_decide(s_text, unit, key, date, dateCap, detail, detailCap)
                      : RD_CKR_RUN;
    char wb[160], why[320];
    const char *lr = getenv("ICO_LOSS_ROW");
    const char *rerun = rd_ckr_rerun(wordSet(wordNames, wb, sizeof wb), getenv("ICO_RATECARD_SKIP"),
                                     lr != NULL ? strtol(lr, NULL, 10) : 0, why, sizeof why);
    if (v != RD_CKR_RUN && rerun != NULL) {
        rd__log("%s: its recorded self-test (%s on %s) not taken: %s; the test runs", unit,
                v == RD_CKR_PASSED ? "passed" : "failed", date, rerun);
        return RD_CKR_RUN;
    }
    return rerun != NULL ? RD_CKR_RUN : v;
}

void rd__ckr_store(const char *unit, const char *const *wordNames, const char *inputs, bool pass,
                   const char *detail)
{
    const char *file = fileName();
    char wb[160];
    const char *lr = getenv("ICO_LOSS_ROW");
    if (file == NULL || !g_rd.hasDevice || wordSet(wordNames, wb, sizeof wb) != NULL ||
        (lr != NULL && strtol(lr, NULL, 10) > 0)) {
        return;
    }
    char key[700], now[32];
    keyOf(inputs, key, sizeof key);
    const time_t t = time(NULL);
    struct tm tmv;
#if defined(_WIN32)
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    if (strftime(now, sizeof now, "%Y-%m-%d %H:%M", &tmv) == 0) {
        snprintf(now, sizeof now, "?");
    }
    (void)readFile(file);
    static char out[sizeof s_text];
    (void)rd_ckr_put(s_text, unit, pass, now, detail, key, out, sizeof out);
    char tmp[1100];
    snprintf(tmp, sizeof tmp, "%s.tmp", file);
    FILE *f = ico_fopen(tmp, "wb");
    if (f == NULL) {
        rd__log("%s: its self-test's record %s could not be written", unit, file);
        return;
    }
    const bool ok = fputs(out, f) >= 0 && fflush(f) == 0;
    (void)ico_fsync(f);
    fclose(f);
    if (!ok || ico_rename_replace(tmp, file) != 0) {
        rd__log("%s: its self-test's record %s could not be written", unit, file);
    }
}
