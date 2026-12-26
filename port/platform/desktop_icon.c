/*
 * port/platform/desktop_icon.c: see desktop_icon.h.
 */
#include "desktop_icon.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

#include <fcntl.h>

#include "miniz.h"

#include "../render/rd_png.h"
#include "../render/texpack.h"
#include "app_icon_image.h"
#include "desktop_entry.h"
#include "host_fs.h"

/* a stored icon is about 260 KB (uncompressed) */
#define ICON_FILE_MAX ((size_t)1 << 20)

/* the ids the game's entries had on ChromeOS before the present one, the
   latest first */
static const char *const s_earlier[] = {ICO_DESKTOP_APP_ID};
#define EARLIER (sizeof(s_earlier) / sizeof(s_earlier[0]))

/* the lock on the entry this run's window belongs to, -1 none */
static int s_held = -1;

/* the entry's file open with the lock how (LOCK_SH, LOCK_EX), or -1; *busy: a
   running copy of the game has it */
static int lock_entry(const char *dataHome, const char *id, int how, int *busy)
{
    char file[4096];
    int fd;

    *busy = 0;
    if (ico_desktop_entry_path(file, sizeof(file), dataHome, id) != 0 ||
        (fd = open(file, O_RDONLY | O_CLOEXEC)) < 0) {
        return -1;
    }
    if (flock(fd, how | LOCK_NB) != 0) {
        *busy = errno == EWOULDBLOCK;
        close(fd);
        return -1;
    }
    return fd;
}

static const char *present_id(int chromeos)
{
    return chromeos ? ICO_DESKTOP_CHROMEOS_ID : ICO_DESKTOP_APP_ID;
}

/* how much of a pixel at distance d from the centre a filled circle covers */
static double discShare(double d, double r)
{
    const double c = r - d + 0.5;
    return c < 0 ? 0 : c > 1 ? 1 : c;
}

void ico_desktop_icon_round(const uint8_t *rgba, int size, IcoDesktopIconRound *out)
{
    const double mid = (size - 1) / 2.0;
    const double c = size / 2; /* whole, as the original's */
    double far = -1;
    int off = 0;

    for (int i = 0; i < size * size; i++) {
        if (rgba[i * 4 + 3] != 0) {
            const double d = hypot(i % size - mid, i / size - mid);
            far = d > far ? d : far;
        }
    }
    out->width = far < 0 ? 0 : far * 2 / size;
    for (int i = 0; far >= 0 && i < size * size; i++) {
        const double d = hypot(i % size + 0.5 - c, i / size + 0.5 - c);
        const double in = discShare(d, far);
        /* the band: a tenth of the circle's width, its middle a quarter of
           that inside the edge */
        const double band = discShare(fabs(d - (far - far * 0.05)), far * 0.1);
        const double left = (rgba[i * 4 + 3] != 0 ? 1 - in : in) * (1 - band);

        off += left * 255 >= 40;
    }
    out->off = (double)off / ((double)size * size);
    out->round = out->width >= 0.625 && out->width <= 1.2 && out->off < 0.02;
}

/* ChromeOS's picture: the letter of a 256 x 256 image in black, its box's
   centre on the image's.  The captured letter lets some of its background
   through, which would leave a grey one: its alpha is stretched so that its
   body is opaque (body: the middle one of its alphas over half).  0, or -1
   (no letter). */
static int black_letter(const uint8_t *src, uint8_t *dst)
{
    const int S = ICO_ICON_SIZE;
    IcoIconBox box;
    int count[256] = {0}, solid = 0, body = 255;

    if (ico_icon_bbox(src, S, S, ICO_ICON_MIN_ALPHA, &box) != 0) {
        return -1;
    }
    for (int i = 0; i < S * S; i++) {
        count[src[i * 4 + 3]]++;
        solid += src[i * 4 + 3] >= 128;
    }
    for (int over = 0; solid > 0 && body > 128; body--) {
        over += count[body];
        if (over * 2 >= solid) {
            break;
        }
    }
    memset(dst, 0, (size_t)S * (size_t)S * 4);
    const int dx = (S - (box.x1 - box.x0 + 1)) / 2 - box.x0;
    const int dy = (S - (box.y1 - box.y0 + 1)) / 2 - box.y0;
    for (int y = box.y0; y <= box.y1; y++) {
        for (int x = box.x0; x <= box.x1; x++) {
            const int a = (src[(y * S + x) * 4 + 3] * 255 + body / 2) / body;
            dst[((y + dy) * S + x + dx) * 4 + 3] = (uint8_t)(a > 255 ? 255 : a);
        }
    }
    return 0;
}

int ico_desktop_icon_png(const char *iconPath, int chromeos, uint8_t **out, size_t *n,
                         IcoDesktopIconRound *round)
{
    uint8_t *file = malloc(ICON_FILE_MAX);
    uint8_t *made = malloc((size_t)ICO_ICON_SIZE * ICO_ICON_SIZE * 4);
    FILE *f = ico_fopen(iconPath, "rb");
    TexpackImage img = {0};
    size_t got = 0;
    int ok = 0;

    *out = NULL;
    *n = 0;
    if (f != NULL) {
        got = file != NULL ? fread(file, 1, ICON_FILE_MAX, f) : 0;
        fclose(f);
    }
    if (got > 0 && made != NULL && texpack_load_png(file, got, iconPath, &img) == 0) {
        ok = img.w == ICO_ICON_SIZE && img.h == ICO_ICON_SIZE &&
             img.lv[0].pitch == ICO_ICON_SIZE * 4 &&
             img.lv[0].size == (size_t)ICO_ICON_SIZE * ICO_ICON_SIZE * 4 &&
             (chromeos ? black_letter(img.lv[0].data, made)
                       : ico_icon_plate(img.lv[0].data, made)) == 0 &&
             rd_write_png_mem(made, ICO_ICON_SIZE, ICO_ICON_SIZE, ICO_ICON_SIZE * 4, 1, out, n);
        if (ok && round != NULL) {
            ico_desktop_icon_round(made, ICO_ICON_SIZE, round);
        }
        texpack_free_image(&img);
    }
    free(made);
    free(file);
    if (!ok) {
        fprintf(stderr, "ico_pc: applications menu: no picture could be made from %s\n", iconPath);
        return -1;
    }
    return 0;
}

static const char *kind_name(IcoDesktopEntryKind k)
{
    return k == ICO_DESKTOP_ENTRY_OURS       ? "the game's"
           : k == ICO_DESKTOP_ENTRY_OWN_EXEC ? "the game's with the player's own Exec line"
           : k == ICO_DESKTOP_ENTRY_CHANGED  ? "changed by somebody (left alone)"
                                             : "none";
}

static const char *round_text(int chromeos, const IcoDesktopIconRound *rd, char *out, size_t size)
{
    snprintf(out, size, "%s%s (%.3f of the width, %.2f %% off a circle)",
             chromeos ? "black letter, " : "", rd->round ? "round" : "not round", rd->width,
             rd->off * 100);
    return out;
}

/* "picture crc32 0123abcd (before: none), round (...)" */
static const char *picture_text(int chromeos, const IcoDesktopEntryChange *ch,
                                const IcoDesktopIconRound *rd, char *out, size_t size)
{
    char before[32] = "none", round[96];

    if (ch->hadPicture) {
        snprintf(before, sizeof(before), "%08x", (unsigned)ch->oldCrc);
    }
    snprintf(out, size, "picture crc32 %08x (before: %s), %s", (unsigned)ch->newCrc, before,
             round_text(chromeos, rd, round, sizeof(round)));
    return out;
}

const char *ico_desktop_icon_id(const char *dataHome, int chromeos)
{
    const char *id = present_id(chromeos);
    IcoDesktopEntryKind now, before = ICO_DESKTOP_ENTRY_NONE;

    if (!chromeos) {
        return id;
    }
    ico_desktop_icon_close(dataHome, chromeos);
    now = ico_desktop_entry_kind(dataHome, id);
    for (size_t i = 0; i < EARLIER && before == ICO_DESKTOP_ENTRY_NONE; i++) {
        before = ico_desktop_entry_kind(dataHome, s_earlier[i]);
        if (before != ICO_DESKTOP_ENTRY_NONE && now == ICO_DESKTOP_ENTRY_NONE) {
            id = s_earlier[i];
        }
    }
    if (id != present_id(chromeos)) {
        int busy;
        s_held = lock_entry(dataHome, id, LOCK_SH, &busy);
    }
    fprintf(stderr,
            "ico_pc: applications menu: ChromeOS: the window is named %s; the entry %s: %s, an "
            "earlier one: %s\n",
            id, present_id(chromeos), kind_name(now), kind_name(before));
    return id;
}

int ico_desktop_icon_press(const char *dataHome, int chromeos, const char *exe,
                           const char *iconPath)
{
    const char *id = present_id(chromeos);
    const IcoDesktopEntryKind before = ico_desktop_entry_kind(dataHome, id);
    IcoDesktopIconRound rd = {0};
    char round[96], text[160] = "no icon made yet";
    uint8_t *png = NULL;
    size_t n = 0;
    int r;

    if (iconPath[0] != '\0') {
        (void)ico_desktop_icon_png(iconPath, chromeos, &png, &n, &rd);
    }
    if (png != NULL) {
        snprintf(text, sizeof(text), "with the icon, crc32 %08x, %s",
                 (unsigned)mz_crc32(MZ_CRC32_INIT, png, n),
                 round_text(chromeos, &rd, round, sizeof(round)));
    }
    r = ico_desktop_entry_install(dataHome, id, exe, png, n);
    fprintf(stderr, "ico_pc: applications menu: %s in %s as %s (%s; entry before: %s): %s\n", exe,
            dataHome, id, text, kind_name(before), r == 0 ? "written" : "failed");
    free(png);
    return r;
}

int ico_desktop_icon_refresh(const char *dataHome, int chromeos, const char *exe,
                             const char *iconPath, int wait)
{
    const char *id = present_id(chromeos);
    const char *from = id;
    IcoDesktopEntryChange ch;
    IcoDesktopEntryKind kind;
    IcoDesktopIconRound rd = {0};
    char entry[4096] = "", text[160], program[2200] = "";
    uint8_t *png;
    size_t n;
    int r;

    if (chromeos && ico_desktop_entry_kind(dataHome, id) == ICO_DESKTOP_ENTRY_NONE) {
        for (size_t i = 0; i < EARLIER; i++) {
            if (ico_desktop_entry_kind(dataHome, s_earlier[i]) != ICO_DESKTOP_ENTRY_NONE) {
                from = s_earlier[i];
                break;
            }
        }
    }
    kind = ico_desktop_entry_kind(dataHome, from);
    if (kind != ICO_DESKTOP_ENTRY_OURS && kind != ICO_DESKTOP_ENTRY_OWN_EXEC) {
        return 0;
    }
    if (from != id && wait) {
        fprintf(stderr,
                "ico_pc: applications menu: the entry %s gets its new name %s once the title "
                "has made this version's icon, or when the game closes\n",
                from, id);
        return ICO_DESKTOP_WAITS;
    }
    if (ico_desktop_icon_png(iconPath, chromeos, &png, &n, &rd) != 0) {
        return 0;
    }
    r = from == id ? ico_desktop_entry_refresh(dataHome, id, exe, png, n, &ch)
                   : ico_desktop_entry_carry(dataHome, from, id, exe, png, n, &ch);
    free(png);
    if (r == 0) {
        return 0;
    }
    (void)ico_desktop_entry_path(entry, sizeof(entry), dataHome, id);
    picture_text(chromeos, &ch, &rd, text, sizeof(text));
    if (ch.program) {
        snprintf(program, sizeof(program), "%s, was %s", exe, ch.was);
    } else if (ch.ownExec) {
        snprintf(program, sizeof(program), "line of the player's own, kept: %s", ch.was);
    } else {
        snprintf(program, sizeof(program), "%s, kept (running: %s)", ch.was, exe);
    }
    if (r < 0) {
        fprintf(stderr, "ico_pc: applications menu: the entry %s could not be brought up to date\n",
                entry);
    } else if (from == id) {
        fprintf(stderr,
                "ico_pc: applications menu: the entry %s brought up to date:%s%s%s; %s; "
                "program %s\n",
                entry, ch.picture ? " picture" : "", ch.keywords ? " keywords line" : "",
                ch.program ? " program" : "", text, program);
    } else {
        fprintf(stderr,
                "ico_pc: applications menu: ChromeOS: the entry %s written again as %s, a name "
                "it has kept no icon for (by Chromium's source d9d082a9, read, not run); %s; "
                "program %s; the old entry goes when the game closes\n",
                from, entry, text, program);
    }
    return r;
}

int ico_desktop_icon_close(const char *dataHome, int chromeos)
{
    int gone = 0;

    if (s_held >= 0) {
        /* this run's window is gone.  Said, not left to close(): a child
           process has the same lock through its copy of the file */
        (void)flock(s_held, LOCK_UN);
        close(s_held);
        s_held = -1;
    }
    if (!chromeos ||
        ico_desktop_entry_kind(dataHome, present_id(chromeos)) == ICO_DESKTOP_ENTRY_NONE) {
        return 0;
    }
    for (size_t i = 0; i < EARLIER; i++) {
        int busy, r;
        const int fd = lock_entry(dataHome, s_earlier[i], LOCK_EX, &busy);

        if (busy) {
            fprintf(stderr,
                    "ico_pc: applications menu: the earlier entry %s stays: another running "
                    "copy of the game has its window under it\n",
                    s_earlier[i]);
            continue;
        }
        r = ico_desktop_entry_remove(dataHome, s_earlier[i], present_id(chromeos));
        if (fd >= 0) {
            (void)flock(fd, LOCK_UN);
            close(fd);
        }
        if (r != 0) {
            fprintf(stderr, "ico_pc: applications menu: the earlier entry %s in %s %s\n",
                    s_earlier[i], dataHome, r > 0 ? "removed" : "could not be removed");
        }
        gone += r > 0;
    }
    return gone;
}
