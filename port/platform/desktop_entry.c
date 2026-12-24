/*
 * port/platform/desktop_entry.c: see desktop_entry.h.
 */
#include "desktop_entry.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "app_icon.h" /* ico_app_icon_png_flat */
#include "host_fs.h"

#define PATH_MAX_ICO 4096

/* the entry's text around the quoted program path */
#define ENTRY_HEAD                                                                                 \
    "[Desktop Entry]\n"                                                                            \
    "Type=Application\n"                                                                           \
    "Name=ICO\n"                                                                                   \
    "Exec=\""
#define ENTRY_TAIL                                                                                 \
    "\"\n"                                                                                         \
    "Icon=" ICO_DESKTOP_APP_ID "\n"                                                                \
    "Categories=Game;\n"                                                                           \
    "Terminal=false\n"                                                                             \
    "StartupWMClass=" ICO_DESKTOP_APP_ID "\n"
/* the last line of an entry whose icon is in place (desktop_entry.h) */
#define ENTRY_KEYWORDS "Keywords=ICO;\n"

int ico_desktop_entry_text(char *out, size_t size, const char *exe, int icon)
{
    char q[PATH_MAX_ICO * 4 + 8];
    size_t n = 0;
    int w;

    if (size > 0) {
        out[0] = '\0';
    }
    if (exe == NULL || exe[0] == '\0' || size == 0) {
        return -1;
    }
    /* two levels, in the order the specification reads them back in
       reverse: the Exec quoting first (inside the double quotes a
       backslash, double quote, backtick or dollar takes a backslash, a
       percent sign is doubled), then the string value's own escaping,
       which doubles every backslash of that result (the reader unescapes
       the string before it applies the quoting rule).  So a literal
       backslash is four, and a dollar is two backslashes and the dollar */
    for (const unsigned char *p = (const unsigned char *)exe; *p != '\0'; p++) {
        const int escape = *p == '\\' || *p == '"' || *p == '`' || *p == '$';

        if (*p < 0x20 || *p == 0x7f || n + 5 >= sizeof(q)) {
            return -1;
        }
        if (escape) {
            q[n++] = '\\'; /* the quoting's backslash, doubled */
            q[n++] = '\\';
        } else if (*p == '%') {
            q[n++] = '%';
        }
        if (*p == '\\') {
            q[n++] = '\\'; /* the literal backslash, doubled */
        }
        q[n++] = (char)*p;
    }
    q[n] = '\0';
    w = snprintf(out, size, ENTRY_HEAD "%s" ENTRY_TAIL "%s", q, icon ? ENTRY_KEYWORDS : "");
    if (w < 0 || (size_t)w >= size) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

int ico_desktop_entry_data_home(char *out, size_t size)
{
    const char *x = getenv("XDG_DATA_HOME");
    const char *h = getenv("HOME");
    int w;

    if (size == 0) {
        return -1;
    }
    out[0] = '\0';
    if (x != NULL && x[0] == '/') {
        w = snprintf(out, size, "%s", x);
    } else if (h != NULL && h[0] == '/') {
        w = snprintf(out, size, "%s/.local/share", h);
    } else {
        return -1;
    }
    if (w < 0 || (size_t)w >= size) {
        out[0] = '\0';
        return -1;
    }
    return 0;
}

/* one folder: made, or there already */
static int make_dir(const char *path)
{
    return ico_mkdir(path) == 0 || errno == EEXIST ? 0 : -1;
}

/* mkdir -p: every folder of dir (a path with '/' separators) */
static int make_dirs(const char *dir)
{
    char b[PATH_MAX_ICO];
    const size_t n = strlen(dir);

    if (n == 0 || n >= sizeof(b)) {
        return -1;
    }
    memcpy(b, dir, n + 1);
    for (size_t i = 1; i < n; i++) {
        if (b[i] == '/') {
            b[i] = '\0';
            if (make_dir(b) != 0) {
                return -1;
            }
            b[i] = '/';
        }
    }
    return make_dir(b);
}

/* the bytes to path through a .tmp name and a rename; 0, or -1 */
static int write_atomic(const char *path, const void *data, size_t n)
{
    char tmp[PATH_MAX_ICO];
    FILE *f;
    int ok;

    if (snprintf(tmp, sizeof(tmp), "%s.tmp", path) >= (int)sizeof(tmp)) {
        return -1;
    }
    f = ico_fopen(tmp, "wb");
    if (f == NULL) {
        return -1;
    }
    ok = (n == 0 || fwrite(data, 1, n, f) == n) && ico_fsync(f) == 0;
    ok = fclose(f) == 0 && ok;
    if (!ok || ico_rename_replace(tmp, path) != 0) {
        ico_remove(tmp);
        return -1;
    }
    return 0;
}

/* the whole file at path (malloc'd), or NULL */
static unsigned char *slurp(const char *path, size_t *n)
{
    FILE *f = ico_fopen(path, "rb");
    unsigned char *buf = NULL;
    size_t cap = 0, len = 0;

    if (f == NULL) {
        return NULL;
    }
    for (;;) {
        unsigned char *nb;
        size_t got;

        if (len == cap) {
            cap = cap ? cap * 2 : 65536;
            if (cap > ((size_t)64 << 20) || (nb = realloc(buf, cap)) == NULL) {
                free(buf);
                fclose(f);
                return NULL;
            }
            buf = nb;
        }
        got = fread(buf + len, 1, cap - len, f);
        len += got;
        if (got == 0) {
            break;
        }
    }
    fclose(f);
    *n = len;
    return buf;
}

/* the two files' paths under dataHome, and the icon's folder; 0, or -1 */
static int entry_path(char *out, size_t size, const char *dataHome)
{
    const int w = snprintf(out, size, "%s/applications/" ICO_DESKTOP_APP_ID ".desktop", dataHome);
    return w < 0 || (size_t)w >= size ? -1 : 0;
}

#define ICON_DIR "icons/hicolor/256x256/apps"

static int icon_path(char *out, size_t size, const char *dataHome)
{
    const int w = snprintf(out, size, "%s/" ICON_DIR "/" ICO_DESKTOP_APP_ID ".png", dataHome);
    return w < 0 || (size_t)w >= size ? -1 : 0;
}

/* the icon through its folder (made when missing) */
static int write_icon(const char *dataHome, const unsigned char *png, size_t pngN)
{
    char dir[PATH_MAX_ICO], file[PATH_MAX_ICO];

    if (snprintf(dir, sizeof(dir), "%s/" ICON_DIR, dataHome) >= (int)sizeof(dir) ||
        icon_path(file, sizeof(file), dataHome) != 0 || make_dirs(dir) != 0) {
        return -1;
    }
    return write_atomic(file, png, pngN);
}

int ico_desktop_entry_install(const char *dataHome, const char *exe, const unsigned char *png,
                              size_t pngN)
{
    char text[PATH_MAX_ICO * 2 + 256];
    char appDir[PATH_MAX_ICO], file[PATH_MAX_ICO];
    const int haveIcon = png != NULL && pngN > 0;

    if (dataHome == NULL || dataHome[0] == '\0' ||
        ico_desktop_entry_text(text, sizeof(text), exe, haveIcon) != 0 ||
        snprintf(appDir, sizeof(appDir), "%s/applications", dataHome) >= (int)sizeof(appDir) ||
        entry_path(file, sizeof(file), dataHome) != 0) {
        return -1;
    }
    if (haveIcon && write_icon(dataHome, png, pngN) != 0) {
        return -1;
    }
    return make_dirs(appDir) == 0 ? write_atomic(file, text, strlen(text)) : -1;
}

/* the entry's bytes when it is one this game wrote, else NULL; *keywords:
   its last line is the keywords' */
static unsigned char *own_entry(const char *dataHome, size_t *n, int *keywords)
{
    const size_t head = strlen(ENTRY_HEAD), tail = strlen(ENTRY_TAIL), kw = strlen(ENTRY_KEYWORDS);
    char file[PATH_MAX_ICO];
    unsigned char *t;
    size_t end;

    if (dataHome == NULL || dataHome[0] == '\0' || entry_path(file, sizeof(file), dataHome) != 0 ||
        (t = slurp(file, n)) == NULL) {
        return NULL;
    }
    end = *n;
    *keywords = end > kw && memcmp(t + end - kw, ENTRY_KEYWORDS, kw) == 0;
    end -= *keywords ? kw : 0;
    /* one line of a path between the two: more lines are somebody's change */
    if (end <= head + tail || memcmp(t, ENTRY_HEAD, head) != 0 ||
        memcmp(t + end - tail, ENTRY_TAIL, tail) != 0 ||
        memchr(t + head, '\n', end - tail - head) != NULL) {
        free(t);
        return NULL;
    }
    return t;
}

int ico_desktop_entry_ours(const char *dataHome)
{
    size_t n = 0;
    int keywords = 0;
    unsigned char *t = own_entry(dataHome, &n, &keywords);

    free(t);
    return t != NULL;
}

int ico_desktop_entry_refresh(const char *dataHome, const unsigned char *png, size_t pngN)
{
    char file[PATH_MAX_ICO];
    unsigned char *entry, *old;
    size_t n = 0, oldN = 0;
    int keywords = 0, same, r = 0;

    if (png == NULL || pngN == 0 || (entry = own_entry(dataHome, &n, &keywords)) == NULL) {
        return 0;
    }
    if (icon_path(file, sizeof(file), dataHome) != 0) {
        free(entry);
        return -1;
    }
    old = slurp(file, &oldN);
    if (old == NULL && ico_path_kind(file, NULL, NULL) != -1) {
        free(entry); /* there, but not to be read: not known to be the game's */
        return 0;
    }
    same = old != NULL && oldN == pngN && memcmp(old, png, pngN) == 0;
    if (old != NULL && !same && ico_app_icon_png_flat(old, oldN, NULL) < 0) {
        free(old);
        free(entry); /* a picture the player put there */
        return 0;
    }
    free(old);
    if (!same) {
        r = write_icon(dataHome, png, pngN) == 0 ? 1 : -1;
    }
    /* the entry after its icon: its change is what makes ChromeOS look */
    if (r >= 0 && !keywords) {
        const size_t kw = strlen(ENTRY_KEYWORDS);
        unsigned char *t = realloc(entry, n + kw);

        r = -1;
        if (t != NULL) {
            entry = t;
            memcpy(entry + n, ENTRY_KEYWORDS, kw);
            if (entry_path(file, sizeof(file), dataHome) == 0 &&
                write_atomic(file, entry, n + kw) == 0) {
                r = 1;
            }
        }
    }
    free(entry);
    return r;
}
