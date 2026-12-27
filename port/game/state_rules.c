/*
 * port/game/state_rules.c
 *
 * The save states' decisions without the game (state_rules.h).
 */
#include "state_rules.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "difficulty.h" /* IcoDifficulty: a state's record, read by its bytes */
#include "host_fs.h"

int ico_state_on_pause_menu(const IcoStateConds *c)
{
    return c->paused != 0 && c->stage > c->stage_title &&
           (c->layout == c->layout_pause || c->layout >= c->layout_count);
}

IcoStateResult ico_state_conditions(const IcoStateConds *c, int saving, const char **what)
{
    const char *w = "";
    IcoStateResult r = ICO_STATE_OK;

    if (!c->available) {
        r = ICO_STATE_OFF;
    } else if (c->locked) {
        /* Permadeath: a game over ends the journey, so no state may take
           it back to before one: a load is refused, and so is a save (a
           state of this journey could never be loaded, ico_state_list
           and the load refuse it by its own record) */
        r = ICO_STATE_PERMADEATH;
        w = saving ? "the journey has Permadeath on: a state of it could never be loaded"
                   : "the journey has Permadeath on";
    } else if (saving && !ico_state_on_pause_menu(c)) {
        r = ICO_STATE_NOT_PAUSED;
    } else if (c->stage_switch != 0) {
        r = ICO_STATE_STAGE_SWITCH;
    } else if (c->card_busy) {
        r = ICO_STATE_CARD_BUSY;
    } else if (!c->disc_idle) {
        r = ICO_STATE_DISC_BUSY;
    } else if (c->movie) {
        r = ICO_STATE_MOVIE;
    } else if (c->photo || c->credits || c->gallery) {
        r = ICO_STATE_PHOTO;
        w = c->photo ? "photo mode" : c->credits ? "the credits" : "the music gallery";
    } else if (c->unused) {
        /* a test room has no save stage, and a state of it would come
           back without the room's flag; a load there would leave the
           flag set in normal play (the achievements suspended, a game
           over's Continue sent to the title): both refused */
        r = ICO_STATE_PHOTO;
        w = "a test room";
    }
    if (what != NULL) {
        *what = w;
    }
    return r;
}

const char *ico_state_result_text(IcoStateResult r)
{
    switch (r) {
    case ICO_STATE_OK:
        return "ok";
    case ICO_STATE_OFF:
        return "save states are off on this build";
    case ICO_STATE_NOT_PAUSED:
        return "not on the pause menu";
    case ICO_STATE_STAGE_SWITCH:
        return "a stage switch is under way";
    case ICO_STATE_CARD_BUSY:
        return "the memory card is busy";
    case ICO_STATE_DISC_BUSY:
        return "the disc is busy";
    case ICO_STATE_MOVIE:
        return "a movie is playing";
    case ICO_STATE_PHOTO:
        return "another mode is on";
    case ICO_STATE_EMPTY:
        return "the slot is empty";
    case ICO_STATE_BAD_FILE:
        return "the file is damaged or not a state";
    case ICO_STATE_OTHER_BUILD:
        return "saved by another build";
    case ICO_STATE_OTHER_DISC:
        return "saved from another disc";
    case ICO_STATE_OTHER_PLATFORM:
        return "saved on another platform";
    case ICO_STATE_OTHER_SETTINGS:
        return "settings differ";
    case ICO_STATE_SELF_CHECK:
        return "the restored memory failed its checks";
    case ICO_STATE_IO:
        return "the file could not be written";
    case ICO_STATE_BUSY:
        return "a save or load is in flight";
    case ICO_STATE_PERMADEATH:
        return "save states are off on a Permadeath journey";
    }
    return "unknown";
}

int ico_state_slot_path(char *out, size_t size, const char *dir, int slot, const char *ext)
{
    int n;

    if (size > 0) {
        out[0] = '\0';
    }
    if (slot < 1 || slot > ICO_STATE_SLOT_REPLACED || dir == NULL || dir[0] == '\0') {
        return -1;
    }
    n = slot == ICO_STATE_SLOT_SWITCH ? snprintf(out, size, "%s/renderer-switch%s", dir, ext)
        : slot == ICO_STATE_SLOT_KEPT ? snprintf(out, size, "%s/undo%s", dir, ext)
        : slot == ICO_STATE_SLOT_REPLACED
            ? snprintf(out, size, "%s/slot%d-replaced%s", dir, ICO_STATE_SHORTCUT_SLOT, ext)
            : snprintf(out, size, "%s/slot%d%s", dir, slot, ext);
    if (n < 0 || (size_t)n >= size) {
        if (size > 0) {
            out[0] = '\0';
        }
        return -1;
    }
    return 0;
}

static int file_exists(const char *path)
{
    FILE *f = ico_fopen(path, "rb");

    if (f == NULL) {
        return 0;
    }
    fclose(f);
    return 1;
}

void ico_state_list_dir(const char *dir, const IcoStateHeader *now,
                        IcoStateSlotInfo out[ICO_STATE_SLOTS])
{
    /* the header is about 6 KB with its section table: one at a time */
    IcoStateHeader *h = (IcoStateHeader *)malloc(sizeof *h);
    int i;

    for (i = 0; i < ICO_STATE_SLOTS; i++) {
        IcoStateSlotInfo *s = &out[i];
        char path[1024];
        IcoStateResult r;

        memset(s, 0, sizeof *s);
        s->why_not = ICO_STATE_EMPTY;
        /* the state the Quick save shortcut replaced in slot 1, by its header */
        s->replaced =
            i + 1 == ICO_STATE_SHORTCUT_SLOT && h != NULL &&
            ico_state_slot_path(path, sizeof path, dir, ICO_STATE_SLOT_REPLACED, ".ics") == 0 &&
            ico_state_file_read_header(path, h) == ICO_STATE_OK;
        if (h == NULL || ico_state_slot_path(path, sizeof path, dir, i + 1, ".ics") != 0) {
            continue;
        }
        r = ico_state_file_read_header(path, h);
        if (r == ICO_STATE_EMPTY) {
            continue;
        }
        s->present = 1;
        if (r != ICO_STATE_OK) {
            s->why_not = r;
            continue;
        }
        s->play_frames = h->play_frames;
        s->stage_no = h->stage_no;
        s->saved_at = (long long)h->saved_at;
        snprintf(s->build_commit, sizeof s->build_commit, "%s", h->commit);
        r = now != NULL ? ico_state_header_check(h, now, NULL, 0) : ICO_STATE_OFF;
        s->loadable = r == ICO_STATE_OK;
        s->why_not = r;
        if (ico_state_slot_path(path, sizeof path, dir, i + 1, ".png") == 0 &&
            strlen(path) < sizeof s->png_path && file_exists(path)) {
            memcpy(s->png_path, path, strlen(path) + 1);
        }
    }
    free(h);
}

int ico_state_settings_line(int slot, const char *saved_keys, const char *now_keys, char *out,
                            size_t size)
{
    char diffs[ICO_STATE_KEYS_MAX];
    const int n = ico_state_keys_diff(saved_keys, now_keys, diffs, sizeof diffs);

    if (out != NULL && size > 0) {
        out[0] = '\0';
        if (n > 0) {
            snprintf(out, size,
                     "state: slot %d was saved with other settings (%s): it loads under this "
                     "run's",
                     slot, diffs);
        }
    }
    return n;
}

int ico_state_parse_at(const char *s, unsigned int *tick, int *slot)
{
    char *end;
    unsigned long long t;
    long n = 0;

    *tick = 0;
    if (slot != NULL) {
        *slot = 0;
    }
    if (s == NULL || s[0] < '0' || s[0] > '9') {
        return -1;
    }
    t = strtoull(s, &end, 10);
    if (t == 0 || t > 0xFFFFFFFFull) {
        return -1;
    }
    if (slot != NULL) {
        if (*end != ':' || end[1] < '0' || end[1] > '9') {
            return -1;
        }
        n = strtol(end + 1, &end, 10);
        if (n < 1 || n > ICO_STATE_SLOTS) {
            return -1;
        }
    }
    if (*end != '\0') {
        return -1;
    }
    *tick = (unsigned int)t;
    if (slot != NULL) {
        *slot = (int)n;
    }
    return 0;
}

int ico_state_parse_load_at(const char *s, unsigned int *tick, int *slot, unsigned int *back)
{
    const char *c = s != NULL ? strchr(s, ':') : NULL;
    char first[32];

    *back = 0;
    c = c != NULL ? strchr(c + 1, ':') : NULL;
    if (c == NULL) {
        return ico_state_parse_at(s, tick, slot);
    }
    *tick = 0;
    *slot = 0;
    if ((size_t)(c - s) >= sizeof first) {
        return -1;
    }
    memcpy(first, s, (size_t)(c - s));
    first[c - s] = '\0';
    if (ico_state_parse_at(c + 1, back, NULL) != 0) {
        return -1;
    }
    if (ico_state_parse_at(first, tick, slot) != 0) {
        *back = 0;
        return -1;
    }
    return 0;
}

int ico_state_swap_replaced(const char *dir, int slot)
{
    static const char *const exts[2] = {".ics", ".png"};
    char now[1100], old[1100], mid[1120];
    int i;

    for (i = 0; i < 2; i++) {
        int had, back;

        if (ico_state_slot_path(now, sizeof now, dir, slot, exts[i]) != 0 ||
            ico_state_slot_path(old, sizeof old, dir, ICO_STATE_SLOT_REPLACED, exts[i]) != 0) {
            return i == 0 ? -1 : 0;
        }
        snprintf(mid, sizeof mid, "%s.swap.tmp", now);
        had = file_exists(now);
        back = file_exists(old);
        if (i == 0 && !back) {
            return -1;
        }
        if (had && ico_rename_replace(now, mid) != 0) {
            if (i == 0) {
                return -2;
            }
            continue;
        }
        if (back && ico_rename_replace(old, now) != 0) {
            if (had) {
                (void)ico_rename_replace(mid, now);
            }
            if (i == 0) {
                return -2;
            }
            continue;
        }
        if (had) {
            (void)ico_rename_replace(mid, old);
        }
    }
    return 0;
}

void ico_state_thumb_size(int w, int h, double aspect, int *dw, int *dh)
{
    int ow = w < ICO_STATE_THUMB_W ? w : ICO_STATE_THUMB_W;
    double a = aspect;
    double oh;

    if (!(a > 0.0)) {
        a = w > 0 && h > 0 ? (double)w / (double)h : 1.0;
    }
    if (ow < 1) {
        ow = 1;
    }
    oh = (double)ow / a + 0.5;
    if (oh > (double)ICO_STATE_THUMB_H) {
        /* taller than the limit: the limit's height, the width in
           proportion (narrower than the picture) */
        const double nw = (double)ICO_STATE_THUMB_H * a + 0.5;

        oh = ICO_STATE_THUMB_H;
        ow = nw < 1.0 ? 1 : (int)nw;
    }
    *dw = ow;
    *dh = oh < 1.0 ? 1 : (int)oh;
}

int ico_state_pause_path(char *out, size_t size, const char *dir)
{
    int n;

    if (size > 0) {
        out[0] = '\0';
    }
    if (dir == NULL || dir[0] == '\0') {
        return -1;
    }
    n = snprintf(out, size, "%s/pause.png", dir);
    if (n < 0 || (size_t)n >= size) {
        if (size > 0) {
            out[0] = '\0';
        }
        return -1;
    }
    return 0;
}

int ico_state_copy_file(const char *from, const char *to)
{
    enum { MAX_COPY = 8 << 20 };

    char tmp[1100];
    FILE *in, *out;
    unsigned char *buf;
    size_t n;
    int ok;

    if (snprintf(tmp, sizeof tmp, "%s.tmp", to) >= (int)sizeof tmp) {
        return -1;
    }
    in = ico_fopen(from, "rb");
    if (in == NULL) {
        return -1;
    }
    buf = (unsigned char *)malloc((size_t)MAX_COPY + 1);
    n = buf != NULL ? fread(buf, 1, (size_t)MAX_COPY + 1, in) : 0;
    fclose(in);
    if (n == 0 || n > (size_t)MAX_COPY) {
        free(buf);
        return -1;
    }
    out = ico_fopen(tmp, "wb");
    ok = out != NULL && fwrite(buf, 1, n, out) == n;
    if (out != NULL) {
        ok = fclose(out) == 0 && ok;
    }
    free(buf);
    if (ok && ico_rename_replace(tmp, to) == 0) {
        return 0;
    }
    (void)ico_remove(tmp);
    return -1;
}

int ico_state_picture_to_pause(const char *dir, int slot, int *w, int *h)
{
    static const unsigned char sig[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    char from[1100], to[1100];
    unsigned char head[24];
    FILE *f;
    size_t n = 0;

    *w = *h = 0;
    if (ico_state_slot_path(from, sizeof from, dir, slot, ".png") != 0 ||
        ico_state_pause_path(to, sizeof to, dir) != 0 || ico_state_copy_file(from, to) != 0) {
        return -1;
    }
    /* the size, for the log: the signature, then IHDR's width and height
       (big-endian) */
    f = ico_fopen(to, "rb");
    if (f != NULL) {
        n = fread(head, 1, sizeof head, f);
        fclose(f);
    }
    if (n == sizeof head && memcmp(head, sig, sizeof sig) == 0 &&
        memcmp(head + 12, "IHDR", 4) == 0) {
        *w = (int)(((uint32_t)head[16] << 24 | (uint32_t)head[17] << 16 | (uint32_t)head[18] << 8 |
                    head[19]) &
                   0x7FFFFFFFu);
        *h = (int)(((uint32_t)head[20] << 24 | (uint32_t)head[21] << 16 | (uint32_t)head[22] << 8 |
                    head[23]) &
                   0x7FFFFFFFu);
    }
    return 0;
}

IcoStateShotStep ico_state_shot_step(int *last, int layout, int layout_play, int layout_pause)
{
    const int was = *last;

    *last = layout;
    if (layout == layout_play) {
        return ICO_STATE_SHOT_DROP;
    }
    if (was == layout_play && layout == layout_pause) {
        return ICO_STATE_SHOT_TAKE;
    }
    return ICO_STATE_SHOT_KEEP;
}

void ico_state_thumb_scale(const uint8_t *src, int w, int h, uint8_t *dst, int dw, int dh)
{
    int x, y;

    for (y = 0; y < dh; y++) {
        const int y0 = (int)((long long)y * h / dh);
        int y1 = (int)((long long)(y + 1) * h / dh);

        y1 = y1 > y0 ? y1 : y0 + 1;
        for (x = 0; x < dw; x++) {
            const int x0 = (int)((long long)x * w / dw);
            int x1 = (int)((long long)(x + 1) * w / dw);
            unsigned long sum[3] = {0, 0, 0};
            unsigned long n;
            int sx, sy, c;

            x1 = x1 > x0 ? x1 : x0 + 1;
            n = (unsigned long)(x1 - x0) * (unsigned long)(y1 - y0);
            for (sy = y0; sy < y1; sy++) {
                const uint8_t *p = src + ((size_t)sy * (size_t)w + (size_t)x0) * 4;

                for (sx = x0; sx < x1; sx++, p += 4) {
                    sum[0] += p[0];
                    sum[1] += p[1];
                    sum[2] += p[2];
                }
            }
            for (c = 0; c < 3; c++) {
                dst[((size_t)y * (size_t)dw + (size_t)x) * 4 + (size_t)c] =
                    (uint8_t)((sum[c] + n / 2) / n);
            }
            dst[((size_t)y * (size_t)dw + (size_t)x) * 4 + 3] = 255;
        }
    }
}

int ico_state_record_permadeath(const unsigned char *reg, uint64_t reg_n, uint64_t off, uint64_t n)
{
    IcoDifficulty d;

    if (reg == NULL || n != sizeof d || off > reg_n || reg_n - off < n) {
        return 0;
    }
    memcpy(&d, reg + off, sizeof d);
    return d.version == ICO_DIFF_VERSION && d.row[ICO_DIFF_PERMADEATH] != 0;
}

int ico_state_fibers_parse(const void *p, uint64_t n, const void *tables, uint64_t tables_n,
                           IcoSchedImage *img)
{
    const unsigned char *q = (const unsigned char *)p;
    const unsigned char *end = q + n;
    int k, i;

    img->tables = tables;
    img->tables_bytes = (size_t)tables_n;
    img->n_fibers = 0;
    if (q == NULL || n < 16) {
        return -1;
    }
    memcpy(&k, q, sizeof k);
    if (k < 0 || k > ICO_SCHED_MAX_THREADS) {
        return -1;
    }
    q += 16;
    for (i = 0; i < k; i++) {
        IcoFiberImage *f = &img->fibers[i];
        IcoStateFiberRec r;

        if ((size_t)(end - q) < sizeof r) {
            return -1;
        }
        memcpy(&r, q, sizeof r);
        q += sizeof r;
        if ((uint64_t)(end - q) < ICO_STATE_PAD16(r.ctrl_bytes) ||
            (uint64_t)(end - q) - ICO_STATE_PAD16(r.ctrl_bytes) < ICO_STATE_PAD16(r.stack_bytes)) {
            return -1;
        }
        f->slot_base = r.slot_base;
        f->slot = r.slot;
        f->ctrl_bytes = r.ctrl_bytes;
        f->stack_off = r.stack_off;
        f->stack_bytes = r.stack_bytes;
        f->ctrl = q;
        q += ICO_STATE_PAD16(r.ctrl_bytes);
        f->stack = q;
        q += ICO_STATE_PAD16(r.stack_bytes);
    }
    img->n_fibers = k;
    return 0;
}

int ico_state_checkpoint_may_start(const IcoStateConds *c)
{
    return ico_state_on_pause_menu(c) || c->stage == c->stage_title;
}
