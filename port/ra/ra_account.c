/*
 * port/ra/ra_account.c
 *
 * The RetroAchievements account's file (ra_account.h).
 */
#include "ra_account.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#ifndef _WIN32
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "host_fs.h"

static const char k_head[] =
    "# ICO PC: the RetroAchievements account this game signs in with.\n"
    "# It holds a sign-in token, not the password. Do not share this file.\n"
    "# Signing out in Settings deletes it.\n";

int ico_ra_account_path(char *out, size_t n, const char *dir)
{
    int k;

    if (out == NULL || n == 0 || dir == NULL || dir[0] == '\0') {
        return -1;
    }
    k = snprintf(out, n, "%s/%s", dir, ICO_RA_ACCOUNT_FILE);
    return k > 0 && (size_t)k < n ? 0 : -1;
}

/* 1 when s is a value the file can hold: not empty, at most max bytes, no
   control character, no '=' when eq is 0 */
static int value_ok(const char *s, size_t max, int eq)
{
    size_t i, n = s != NULL ? strlen(s) : 0;

    if (n == 0 || n > max) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)s[i];

        if (c < 0x20 || c == 0x7F || (!eq && c == '=')) {
            return 0;
        }
    }
    /* spaces around a value would be trimmed by the reader */
    return s[0] != ' ' && s[n - 1] != ' ';
}

size_t ico_ra_account_format(char *out, size_t n, const IcoRaAccount *a)
{
    int k;

    if (out == NULL || n == 0 || a == NULL || !value_ok(a->user, ICO_RA_ACCOUNT_USER_MAX, 0) ||
        !value_ok(a->token, ICO_RA_ACCOUNT_TOKEN_MAX, 1)) {
        if (out != NULL && n > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    k = snprintf(out, n, "%suser = %s\ntoken = %s\n", k_head, a->user, a->token);
    if (k <= 0 || (size_t)k >= n) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)k;
}

/* [s, e) without the spaces and tabs at either end */
static void trim(const char **s, const char **e)
{
    while (*s < *e && (**s == ' ' || **s == '\t')) {
        (*s)++;
    }
    while (*e > *s && ((*e)[-1] == ' ' || (*e)[-1] == '\t')) {
        (*e)--;
    }
}

int ico_ra_account_parse(const char *text, size_t len, IcoRaAccount *out)
{
    const char *p = text;
    const char *end = text + len;
    int have_user = 0, have_token = 0;

    if (text == NULL || out == NULL) {
        return -1;
    }
    memset(out, 0, sizeof(*out));
    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        const char *le = nl != NULL ? nl : end;
        const char *ks = p, *ke, *vs, *ve;
        const char *eq;

        p = nl != NULL ? nl + 1 : end;
        if (le > ks && le[-1] == '\r') {
            le--;
        }
        eq = memchr(ks, '=', (size_t)(le - ks));
        trim(&ks, &le);
        if (ks == le || *ks == '#' || eq == NULL) {
            continue;
        }
        ke = eq;
        vs = eq + 1;
        ve = le;
        trim(&ks, &ke);
        trim(&vs, &ve);
        if ((size_t)(ke - ks) == 4 && memcmp(ks, "user", 4) == 0) {
            if (ve == vs || (size_t)(ve - vs) > ICO_RA_ACCOUNT_USER_MAX) {
                return -1;
            }
            memcpy(out->user, vs, (size_t)(ve - vs));
            out->user[ve - vs] = '\0';
            have_user = 1;
        } else if ((size_t)(ke - ks) == 5 && memcmp(ks, "token", 5) == 0) {
            if (ve == vs || (size_t)(ve - vs) > ICO_RA_ACCOUNT_TOKEN_MAX) {
                return -1;
            }
            memcpy(out->token, vs, (size_t)(ve - vs));
            out->token[ve - vs] = '\0';
            have_token = 1;
        }
    }
    if (!have_user || !have_token) {
        memset(out, 0, sizeof(*out));
        return -1;
    }
    return 0;
}

static void say(char *why, size_t n, const char *text)
{
    if (why != NULL && n > 0) {
        snprintf(why, n, "%s", text);
    }
}

int ico_ra_account_read(const char *path, IcoRaAccount *out, char *why, size_t why_n)
{
    char buf[ICO_RA_ACCOUNT_FILE_MAX + 1];
    size_t got;
    FILE *f;

    say(why, why_n, "");
    if (out != NULL) {
        memset(out, 0, sizeof(*out));
    }
    if (path == NULL || out == NULL) {
        say(why, why_n, "no path");
        return -1;
    }
    if (ico_path_kind(path, NULL, NULL) < 0) {
        return 1;
    }
    f = ico_fopen(path, "rb");
    if (f == NULL) {
        say(why, why_n, "it cannot be opened");
        return -1;
    }
    got = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    if (got > ICO_RA_ACCOUNT_FILE_MAX) {
        memset(buf, 0, sizeof(buf));
        say(why, why_n, "it is too long");
        return -1;
    }
    if (ico_ra_account_parse(buf, got, out) != 0) {
        memset(buf, 0, sizeof(buf));
        say(why, why_n, "it holds no user name and token");
        return -1;
    }
    memset(buf, 0, sizeof(buf));
    return 0;
}

/* the temporary file, created owner-only where the system has that */
static FILE *open_tmp(const char *tmp)
{
#ifdef _WIN32
    return ico_fopen(tmp, "wb");
#else
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    FILE *f;

    if (fd < 0) {
        return NULL;
    }
    /* an earlier .tmp kept its mode: owner-only either way */
    (void)fchmod(fd, 0600);
    f = fdopen(fd, "wb");
    if (f == NULL) {
        close(fd);
    }
    return f;
#endif
}

int ico_ra_account_write(const char *path, const IcoRaAccount *a, char *why, size_t why_n)
{
    char text[ICO_RA_ACCOUNT_FILE_MAX];
    char tmp[1024];
    size_t n;
    FILE *f;
    int ok;

    say(why, why_n, "");
    n = ico_ra_account_format(text, sizeof(text), a);
    if (path == NULL || n == 0) {
        say(why, why_n, "the user name or the token cannot be kept in the file");
        return -1;
    }
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        memset(text, 0, sizeof(text));
        say(why, why_n, "the path is too long");
        return -1;
    }
    f = open_tmp(tmp);
    if (f == NULL) {
        memset(text, 0, sizeof(text));
        if (why != NULL && why_n > 0) {
            snprintf(why, why_n, "it cannot be created (%s)", strerror(errno));
        }
        return -1;
    }
    ok = fwrite(text, 1, n, f) == n;
    memset(text, 0, sizeof(text));
    ok = ico_fsync(f) == 0 && ok;
    ok = fclose(f) == 0 && ok;
    if (!ok) {
        (void)ico_remove(tmp);
        say(why, why_n, "it could not be written");
        return -1;
    }
    if (ico_rename_replace(tmp, path) != 0) {
        if (why != NULL && why_n > 0) {
            snprintf(why, why_n, "it could not be put in place (%s)", strerror(errno));
        }
        (void)ico_remove(tmp);
        return -1;
    }
    return 0;
}

int ico_ra_account_remove(const char *path)
{
    char tmp[1024];

    if (path == NULL) {
        return -1;
    }
    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) < (int)sizeof(tmp)) {
        (void)ico_remove(tmp);
    }
    (void)ico_remove(path);
    return ico_path_kind(path, NULL, NULL) < 0 ? 0 : -1;
}
