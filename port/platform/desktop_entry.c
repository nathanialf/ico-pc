/*
 * port/platform/desktop_entry.c: see desktop_entry.h.
 */
#include "desktop_entry.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "miniz.h"

#include "app_icon.h" /* ico_app_icon_png_flat */
#include "host_fs.h"

#define PATH_MAX_ICO 4096

/* the entry's text around the quoted program path */
#define ENTRY_HEAD                                                                                 \
    "[Desktop Entry]\n"                                                                            \
    "Type=Application\n"                                                                           \
    "Name=ICO\n"                                                                                   \
    "Exec=\""
/* %s: the entry's id, twice */
#define ENTRY_TAIL                                                                                 \
    "\"\n"                                                                                         \
    "Icon=%s\n"                                                                                    \
    "Categories=Game;\n"                                                                           \
    "Terminal=false\n"                                                                             \
    "StartupWMClass=%s\n"
/* the last line of an entry whose icon is in place (desktop_entry.h) */
#define ENTRY_KEYWORDS "Keywords=ICO;\n"

int ico_desktop_entry_text(char *out, size_t size, const char *id, const char *exe, int icon)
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
    w = snprintf(out, size, ENTRY_HEAD "%s" ENTRY_TAIL "%s", q, id, id, icon ? ENTRY_KEYWORDS : "");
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

/* the two files' paths under dataHome; 0, or -1 */
int ico_desktop_entry_path(char *out, size_t size, const char *dataHome, const char *id)
{
    const int w = snprintf(out, size, "%s/applications/%s.desktop", dataHome, id);
    return w < 0 || (size_t)w >= size ? -1 : 0;
}

#define ICON_DIR "icons/hicolor/256x256/apps"

static int icon_path(char *out, size_t size, const char *dataHome, const char *id)
{
    const int w = snprintf(out, size, "%s/" ICON_DIR "/%s.png", dataHome, id);
    return w < 0 || (size_t)w >= size ? -1 : 0;
}

/* the icon through its folder (made when missing) */
static int write_icon(const char *dataHome, const char *id, const unsigned char *png, size_t pngN)
{
    char dir[PATH_MAX_ICO], file[PATH_MAX_ICO];

    if (snprintf(dir, sizeof(dir), "%s/" ICON_DIR, dataHome) >= (int)sizeof(dir) ||
        icon_path(file, sizeof(file), dataHome, id) != 0 || make_dirs(dir) != 0) {
        return -1;
    }
    return write_atomic(file, png, pngN);
}

int ico_desktop_entry_install(const char *dataHome, const char *id, const char *exe,
                              const unsigned char *png, size_t pngN)
{
    char text[PATH_MAX_ICO * 2 + 256];
    char appDir[PATH_MAX_ICO], file[PATH_MAX_ICO];
    const int haveIcon = png != NULL && pngN > 0;

    if (dataHome == NULL || dataHome[0] == '\0' ||
        ico_desktop_entry_text(text, sizeof(text), id, exe, haveIcon) != 0 ||
        snprintf(appDir, sizeof(appDir), "%s/applications", dataHome) >= (int)sizeof(appDir) ||
        ico_desktop_entry_path(file, sizeof(file), dataHome, id) != 0) {
        return -1;
    }
    if (haveIcon && write_icon(dataHome, id, png, pngN) != 0) {
        return -1;
    }
    return make_dirs(appDir) == 0 ? write_atomic(file, text, strlen(text)) : -1;
}

/* the entry's bytes when it is one this game wrote, else NULL; *exe and
   *exeN: the program's path as it is quoted there, *keywords: its last line
   is the keywords' */
static unsigned char *own_entry(const char *dataHome, const char *id, size_t *n, size_t *exe,
                                size_t *exeN, int *keywords)
{
    const size_t head = strlen(ENTRY_HEAD), kw = strlen(ENTRY_KEYWORDS);
    char file[PATH_MAX_ICO], tailText[512];
    const int tw = snprintf(tailText, sizeof(tailText), ENTRY_TAIL, id, id);
    unsigned char *t;
    size_t end, tail;

    if (dataHome == NULL || dataHome[0] == '\0' || tw < 0 || (size_t)tw >= sizeof(tailText) ||
        ico_desktop_entry_path(file, sizeof(file), dataHome, id) != 0 ||
        (t = slurp(file, n)) == NULL) {
        return NULL;
    }
    tail = (size_t)tw;
    end = *n;
    *keywords = end > kw && memcmp(t + end - kw, ENTRY_KEYWORDS, kw) == 0;
    end -= *keywords ? kw : 0;
    /* one line of a path between the two: more lines are somebody's change */
    if (end <= head + tail || memcmp(t, ENTRY_HEAD, head) != 0 ||
        memcmp(t + end - tail, tailText, tail) != 0 ||
        memchr(t + head, '\n', end - tail - head) != NULL) {
        free(t);
        return NULL;
    }
    *exe = head;
    *exeN = end - tail - head;
    return t;
}

/* the path the entry's quoted text q[0..n) names (ico_desktop_entry_text's
   two levels read back) into out: 0, or -1 for text the game does not write */
static int unquote(const unsigned char *q, size_t n, char *out, size_t size)
{
    size_t i = 0, o = 0;

    while (i < n && o + 1 < size) {
        if (q[i] == '\\') {
            const size_t left = n - i;
            if (left >= 4 && memcmp(q + i, "\\\\\\\\", 4) == 0) {
                out[o++] = '\\';
                i += 4;
            } else if (left >= 3 && q[i + 1] == '\\' &&
                       (q[i + 2] == '"' || q[i + 2] == '`' || q[i + 2] == '$')) {
                out[o++] = (char)q[i + 2];
                i += 3;
            } else {
                break;
            }
        } else if (q[i] == '%') {
            if (i + 1 >= n || q[i + 1] != '%') {
                break;
            }
            out[o++] = '%';
            i += 2;
        } else {
            out[o++] = (char)q[i++];
        }
    }
    out[i == n ? o : 0] = '\0';
    return i == n ? 0 : -1;
}

static const char *base_name(const char *path)
{
    const char *s = strrchr(path, '/');
    return s != NULL ? s + 1 : path;
}

int ico_desktop_entry_same_program(const char *was, const char *now)
{
    static const char image[] = ".AppImage";
    const char *a = base_name(was), *b = base_name(now);
    const size_t an = strlen(a), bn = strlen(b), in = sizeof(image) - 1;
    const size_t head = strcspn(a, "0123456789");

    if (strcmp(a, b) == 0) {
        return a[0] != '\0';
    }
    return an > in && bn > in && strcmp(a + an - in, image) == 0 &&
           strcmp(b + bn - in, image) == 0 && head > 0 && head < an &&
           strcspn(b, "0123456789") == head && strncmp(a, b, head) == 0;
}

/* whether the running program exe takes the place of the quoted path q[0..n):
   carry 1 for the change of id, 0 for an entry that stays; ch->was filled */
static int takes_over(const unsigned char *q, size_t n, const char *exe, int carry,
                      IcoDesktopEntryChange *ch)
{
    int same, there;

    /* a name without a folder is looked up by the desktop, not here */
    if (unquote(q, n, ch->was, sizeof(ch->was)) != 0 || ch->was[0] != '/' || exe == NULL ||
        exe[0] != '/' || strcmp(ch->was, exe) == 0 || ico_path_kind(exe, NULL, NULL) != 0) {
        return 0;
    }
    same = ico_desktop_entry_same_program(ch->was, exe);
    there = ico_path_kind(ch->was, NULL, NULL) == 0;
    return carry ? same || !there : same && !there;
}

/* an entry of the game's with its picture, for the program at exe, or with
   the path as it is quoted in q[0..n) (exe NULL): 0, or -1 */
static int entry_again(char *out, size_t size, const char *id, const unsigned char *q, size_t n,
                       const char *exe)
{
    int w;

    if (exe != NULL) {
        return ico_desktop_entry_text(out, size, id, exe, 1);
    }
    if (n > PATH_MAX_ICO * 5) {
        return -1;
    }
    w = snprintf(out, size, ENTRY_HEAD "%.*s" ENTRY_TAIL ENTRY_KEYWORDS, (int)n, (const char *)q,
                 id, id);
    return w > 0 && (size_t)w < size ? 0 : -1;
}

IcoDesktopEntryKind ico_desktop_entry_kind(const char *dataHome, const char *id)
{
    char file[PATH_MAX_ICO];
    size_t n = 0, exe = 0, exeN = 0;
    int keywords = 0;
    unsigned char *t = own_entry(dataHome, id, &n, &exe, &exeN, &keywords);

    if (t != NULL) {
        free(t);
        return ICO_DESKTOP_ENTRY_OURS;
    }
    if (dataHome == NULL || dataHome[0] == '\0' ||
        ico_desktop_entry_path(file, sizeof(file), dataHome, id) != 0 ||
        ico_path_kind(file, NULL, NULL) == -1) {
        return ICO_DESKTOP_ENTRY_NONE;
    }
    return ICO_DESKTOP_ENTRY_CHANGED;
}

/* the picture beside the entry id: 0 there is none, 1 one this game wrote
   (its bytes in *old when asked for), -1 the player's own or not to be read */
static int own_picture(const char *dataHome, const char *id, unsigned char **old, size_t *oldN)
{
    char file[PATH_MAX_ICO];
    unsigned char *t;
    size_t n = 0;

    if (old != NULL) {
        *old = NULL;
        *oldN = 0;
    }
    if (icon_path(file, sizeof(file), dataHome, id) != 0) {
        return -1;
    }
    t = slurp(file, &n);
    if (t == NULL) {
        return ico_path_kind(file, NULL, NULL) == -1 ? 0 : -1;
    }
    if (old != NULL) {
        *old = t;
        *oldN = n;
    }
    if (ico_app_icon_png_flat(t, n, NULL) < 0) {
        free(t);
        if (old != NULL) {
            *old = NULL;
        }
        return -1;
    }
    if (old == NULL) {
        free(t);
    }
    return 1;
}

int ico_desktop_entry_refresh(const char *dataHome, const char *id, const char *exe,
                              const unsigned char *png, size_t pngN, IcoDesktopEntryChange *ch)
{
    char file[PATH_MAX_ICO], text[PATH_MAX_ICO * 5 + 512];
    unsigned char *entry, *old;
    size_t n = 0, oldN = 0, at = 0, atN = 0;
    int keywords = 0, had, same, r = 0;

    memset(ch, 0, sizeof(*ch));
    if (png == NULL || pngN == 0 ||
        (entry = own_entry(dataHome, id, &n, &at, &atN, &keywords)) == NULL) {
        return 0;
    }
    had = own_picture(dataHome, id, &old, &oldN);
    same = had == 1 && oldN == pngN && memcmp(old, png, pngN) == 0;
    ch->hadPicture = had == 1;
    ch->oldCrc = had == 1 ? (uint32_t)mz_crc32(MZ_CRC32_INIT, old, oldN) : 0;
    ch->newCrc = (uint32_t)mz_crc32(MZ_CRC32_INIT, png, pngN);
    free(old);
    if (had < 0) {
        free(entry); /* a picture the player put there, or not known to be the game's */
        return 0;
    }
    if (!same) {
        r = write_icon(dataHome, id, png, pngN) == 0 ? 1 : -1;
        ch->picture = r > 0;
    }
    ch->program = r >= 0 && takes_over(entry + at, atN, exe, 0, ch);
    if (r >= 0 && (!keywords || ch->program)) {
        ch->keywords = !keywords;
        r = ico_desktop_entry_path(file, sizeof(file), dataHome, id) == 0 &&
                    entry_again(text, sizeof(text), id, entry + at, atN,
                                ch->program ? exe : NULL) == 0 &&
                    write_atomic(file, text, strlen(text)) == 0
                ? 1
                : -1;
    }
    free(entry);
    return r;
}

int ico_desktop_entry_carry(const char *dataHome, const char *from, const char *to, const char *exe,
                            const unsigned char *png, size_t pngN, IcoDesktopEntryChange *ch)
{
    char file[PATH_MAX_ICO];
    char text[PATH_MAX_ICO * 5 + 512];
    unsigned char *entry, *old;
    size_t n = 0, oldN = 0, at = 0, atN = 0;
    int keywords = 0, had, ok, r = -1;

    memset(ch, 0, sizeof(*ch));
    if (png == NULL || pngN == 0 ||
        ico_desktop_entry_kind(dataHome, to) != ICO_DESKTOP_ENTRY_NONE ||
        (entry = own_entry(dataHome, from, &n, &at, &atN, &keywords)) == NULL) {
        return 0;
    }
    had = own_picture(dataHome, from, &old, &oldN);
    ch->hadPicture = had == 1;
    ch->oldCrc = had == 1 ? (uint32_t)mz_crc32(MZ_CRC32_INIT, old, oldN) : 0;
    ch->newCrc = (uint32_t)mz_crc32(MZ_CRC32_INIT, png, pngN);
    free(old);
    if (had < 0 || own_picture(dataHome, to, NULL, NULL) < 0) {
        free(entry);
        return 0;
    }
    ch->program = takes_over(entry + at, atN, exe, 1, ch);
    ok = entry_again(text, sizeof(text), to, entry + at, atN, ch->program ? exe : NULL) == 0 &&
         ico_desktop_entry_path(file, sizeof(file), dataHome, to) == 0;
    if (ok && write_icon(dataHome, to, png, pngN) == 0 &&
        write_atomic(file, text, strlen(text)) == 0) {
        ch->picture = ch->keywords = 1;
        r = 1;
    }
    free(entry);
    return r;
}

int ico_desktop_entry_remove(const char *dataHome, const char *id)
{
    char file[PATH_MAX_ICO], pic[PATH_MAX_ICO];
    int had;

    if (ico_desktop_entry_kind(dataHome, id) != ICO_DESKTOP_ENTRY_OURS ||
        (had = own_picture(dataHome, id, NULL, NULL)) < 0 ||
        ico_desktop_entry_path(file, sizeof(file), dataHome, id) != 0 ||
        icon_path(pic, sizeof(pic), dataHome, id) != 0) {
        return 0;
    }
    if (ico_remove(file) != 0) {
        return -1;
    }
    return had == 0 || ico_remove(pic) == 0 ? 1 : -1;
}
