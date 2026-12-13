/* start_letters_disc.c: the title letters read from the disc (start_letters.h,
 * steps 1 to 5): the title's pack named by the boot ELF's stage table, the
 * three models and their placement in it, their textures, the picture.
 * Synchronous, on a mount the caller owns; the worker (start_letters.c)
 * and rd_mesh_test's letters_disc case call it. */
#include "start_letters.h"
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "df_pack.h"      /* an index of the worker's own */
#include "rd_tex.h"       /* rdtex_decode: a texture as the renderer decodes it */
#include "texpack_walk.h" /* texpack_walk_tim2: the TIM2's levels and CLUT */
#include "vfs.h"

typedef struct Read {
    IcoDfIndex *idx;
    LettersReport *rep;
    uint8_t *model[START_LETTERS_COUNT];
    size_t modelSize[START_LETTERS_COUNT];
    LettersPlace place[START_LETTERS_COUNT];
    LettersMesh mesh[START_LETTERS_COUNT];
    LettersImage image[START_LETTERS_COUNT][START_LETTERS_MAX_TEX];
    const volatile int *cancel;
} Read;

static int fail(LettersReport *rep, const char *step, const char *fmt, ...)
{
    va_list ap;

    snprintf(rep->step, sizeof(rep->step), "%s", step);
    va_start(ap, fmt);
    vsnprintf(rep->why, sizeof(rep->why), fmt, ap);
    va_end(ap);
    return -1;
}

static int cancelled(const Read *r)
{
    return r->cancel != NULL && *r->cancel;
}

/* the last path component of a member name */
static const char *base_of(const char *name)
{
    const char *s = strrchr(name, '/');

    return s != NULL ? s + 1 : name;
}

static int same_nocase(const char *a, const char *b)
{
    for (; *a != '\0' && *b != '\0'; a++, b++) {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
    }
    return *a == *b;
}

/* "I.p2o" for letter i */
static void model_file(int i, char *out, size_t size)
{
    snprintf(out, size, "%s.p2o", start_letters_names[i]);
}

/* the members of a pack: the letters' models (when want), and the BGA
   files' places */
typedef struct PackScan {
    Read *r;
    int wantModels;
} PackScan;

static int scan_member(void *user, int member, const char *name, const IcoDfMember *m,
                       const uint8_t *data)
{
    PackScan *ps = user;
    Read *r = ps->r;
    const char *base = base_of(name);
    const size_t len = strlen(base);
    int i;

    (void)member;
    if (cancelled(r)) {
        return 1;
    }
    if (ps->wantModels) {
        for (i = 0; i < START_LETTERS_COUNT; i++) {
            char want[16];

            model_file(i, want, sizeof(want));
            if (r->model[i] == NULL && same_nocase(base, want)) {
                r->model[i] = malloc(m->size ? m->size : 1);
                if (r->model[i] != NULL) {
                    memcpy(r->model[i], data, m->size);
                    r->modelSize[i] = m->size;
                }
            }
        }
    }
    if (len > 4 && same_nocase(base + len - 4, ".bga")) {
        (void)start_letters_parse_bga(data, m->size, start_letters_names, START_LETTERS_COUNT,
                                      r->place);
    }
    return 0;
}

/* step 2's fallback: the first folder of the index holding all three (each
   name's first member in index order, as ico_df_find_member answers) */
static int index_models(Read *r, int *pack)
{
    const int n = ico_df_index_member_count(r->idx);
    int i, k;

    for (i = 0; i < n; i++) {
        const char *name = ico_df_index_member_name(r->idx, i);
        char want[16], path[700];
        IcoDfMember m[START_LETTERS_COUNT];
        size_t dir;

        model_file(0, want, sizeof(want));
        if (name == NULL || !same_nocase(base_of(name), want)) {
            continue;
        }
        dir = (size_t)(base_of(name) - name);
        for (k = 0; k < START_LETTERS_COUNT; k++) {
            model_file(k, want, sizeof(want));
            snprintf(path, sizeof(path), "%.*s%s", (int)dir, name, want);
            if (ico_df_index_find(r->idx, path, &m[k]) != 0) {
                break;
            }
        }
        if (k < START_LETTERS_COUNT) {
            continue;
        }
        for (k = 0; k < START_LETTERS_COUNT; k++) {
            free(r->model[k]);
            r->model[k] = malloc(m[k].size ? m[k].size : 1);
            r->modelSize[k] = m[k].size;
            if (r->model[k] == NULL || ico_df_index_read_member(r->idx, &m[k], r->model[k]) != 0) {
                return -1;
            }
        }
        *pack = m[0].pack;
        return 0;
    }
    return -1;
}

/* step 5: the textures the meshes name, from the models' pack */
typedef struct TexScan {
    Read *r;
    TexpackWalkItem *item;
    int failed;
    char failName[140];
} TexScan;

static int decode_into(const TexpackWalkItem *it, LettersImage *out)
{
    const TexpackSource *src = &it->src;
    const TexpackLevel *lv = &src->lv[0];
    RdTexSrc fmt = RD_TEXSRC_RGBA32;
    RdTexImage im;
    size_t count;

    memset(&im, 0, sizeof(im));
    im.w = it->w;
    im.h = it->h;
    im.padW = (1u << lv->tw) >= im.w ? 1u << lv->tw : im.w;
    im.padH = (1u << lv->th) >= im.h ? 1u << lv->th : im.h;
    im.psm = src->psm;
    im.pixels = lv->pixels;
    if (src->clut != NULL) {
        im.cpsm = src->cpsm;
        im.clutColors = src->clutColors;
        im.clutLinear = 0;
        im.clut = src->clut;
    }
    count = (size_t)im.padW * im.padH;
    out->rgba = malloc(count * 4u);
    if (out->rgba == NULL || rdtex_decode(&im, out->rgba, &fmt) != 0) {
        free(out->rgba);
        out->rgba = NULL;
        return -1;
    }
    /* texture coordinates 0..1 span the GS size 2^TW x 2^TH */
    out->w = im.padW;
    out->h = im.padH;
    return 0;
}

static int scan_texture(void *user, int member, const char *name, const IcoDfMember *m,
                        const uint8_t *data)
{
    TexScan *ts = user;
    Read *r = ts->r;
    const char *base = base_of(name);
    const size_t len = strlen(base);
    char stem[140];
    int i, s;

    (void)member;
    if (cancelled(r)) {
        return 1;
    }
    if (len <= 4 || len - 4 >= sizeof(stem) || !same_nocase(base + len - 4, ".tm2")) {
        return 0;
    }
    memcpy(stem, base, len - 4);
    stem[len - 4] = '\0';
    for (i = 0; i < START_LETTERS_COUNT; i++) {
        for (s = 0; s < r->mesh[i].nTex; s++) {
            char want[140];
            char *dot;

            if (r->image[i][s].rgba != NULL) {
                continue;
            }
            snprintf(want, sizeof(want), "%s", r->mesh[i].texName[s]);
            dot = strrchr(want, '.');
            if (dot != NULL) {
                *dot = '\0'; /* a name given with its extension */
            }
            if (!same_nocase(stem, want)) {
                continue;
            }
            if (texpack_walk_tim2(name, TEXPACK_WALK_TM2, data, m->size, ts->item) !=
                    TEXPACK_WALK_OK ||
                decode_into(ts->item, &r->image[i][s]) != 0) {
                ts->failed = 1;
                snprintf(ts->failName, sizeof(ts->failName), "%s", name);
            }
        }
    }
    return 0;
}

static void read_free(Read *r)
{
    int i, s;

    for (i = 0; i < START_LETTERS_COUNT; i++) {
        free(r->model[i]);
        start_letters_mesh_free(&r->mesh[i]);
        for (s = 0; s < START_LETTERS_MAX_TEX; s++) {
            free(r->image[i][s].rgba);
        }
    }
    if (r->idx != NULL) {
        ico_df_index_close(r->idx);
    }
}

uint8_t *start_letters_read_disc(IcoVfs *vfs, const char *pack, LettersOrderFn order,
                                 const volatile int *cancel, uint32_t *w, uint32_t *h,
                                 LettersReport *rep)
{
    Read *r;
    char why[200];
    int titlePack = -1, modelPack = -1, i, s;
    uint8_t *pic = NULL;

    memset(rep, 0, sizeof(*rep));
    if (vfs == NULL) {
        fail(rep, "disc", "no disc known");
        return NULL;
    }
    r = calloc(1, sizeof(*r));
    if (r == NULL) {
        fail(rep, "memory", "no memory");
        return NULL;
    }
    r->rep = rep;
    r->cancel = cancel;
    r->idx = ico_df_index_open(vfs);
    if (r->idx == NULL) {
        fail(rep, "pack", "DATA.DF could not be read");
        goto done;
    }
    if (pack != NULL) {
        titlePack = ico_df_index_entry_find(r->idx, pack);
        if (titlePack < 0) {
            fail(rep, "pack", "DATA.DF has no %s (the title's stage names it)", pack);
            goto done;
        }
    }
    /* step 2 and 3: the models and the places in the title's pack */
    if (titlePack >= 0) {
        PackScan ps = {r, 1};

        if (ico_df_index_read_pack(r->idx, titlePack, scan_member, &ps) < 0) {
            fail(rep, "pack", "%s could not be read", pack);
            goto done;
        }
    }
    if (cancelled(r)) {
        fail(rep, "stopped", "the start went on without it");
        goto done;
    }
    if (titlePack >= 0 && r->model[0] != NULL && r->model[1] != NULL && r->model[2] != NULL) {
        modelPack = titlePack;
        snprintf(rep->where, sizeof(rep->where), "title pack");
    } else if (index_models(r, &modelPack) == 0) {
        PackScan ps = {r, 0};

        snprintf(rep->where, sizeof(rep->where), "index");
        if (modelPack != titlePack) {
            memset(r->place, 0, sizeof(r->place));
            (void)ico_df_index_read_pack(r->idx, modelPack, scan_member, &ps);
        }
    } else {
        fail(rep, "models", "neither %s nor any folder of DATA.DF has I.p2o, C.p2o and O.p2o",
             pack != NULL ? pack : "the title's pack");
        goto done;
    }
    snprintf(rep->pack, sizeof(rep->pack), "%s",
             ico_df_index_entry_name(r->idx, modelPack) != NULL
                 ? ico_df_index_entry_name(r->idx, modelPack)
                 : "?");
    /* step 4: the geometry */
    for (i = 0; i < START_LETTERS_COUNT; i++) {
        char what[24];

        if (start_letters_parse_p2o(r->model[i], r->modelSize[i], start_letters_names[i], order,
                                    &r->mesh[i], why, sizeof(why)) != 0) {
            model_file(i, what, sizeof(what));
            fail(rep, "models", "%s: %s", what, why);
            goto done;
        }
        if (r->place[i].found) {
            rep->placed++;
            for (s = 0; s < 3; s++) {
                const float a = r->place[i].rot[s] < 0 ? -r->place[i].rot[s] : r->place[i].rot[s];

                rep->maxRot = a > rep->maxRot ? a : rep->maxRot;
            }
        }
    }
    if (rep->placed < START_LETTERS_COUNT) {
        fail(rep, "placement",
             "%d of the %d letters have a screen node in %s's animations (they would be drawn "
             "on each other)",
             rep->placed, START_LETTERS_COUNT, rep->pack);
        goto done;
    }
    /* step 5: the textures */
    {
        TexScan ts;

        memset(&ts, 0, sizeof(ts));
        ts.r = r;
        ts.item = malloc(sizeof(*ts.item));
        if (ts.item == NULL || ico_df_index_read_pack(r->idx, modelPack, scan_texture, &ts) < 0 ||
            ts.failed) {
            free(ts.item);
            fail(rep, "textures", "%s%s", ts.failed ? ts.failName : "the pack could not be read",
                 ts.failed ? " is no texture this reader decodes" : "");
            goto done;
        }
        free(ts.item);
    }
    if (cancelled(r)) {
        fail(rep, "stopped", "the start went on without it");
        goto done;
    }
    for (i = 0; i < START_LETTERS_COUNT; i++) {
        for (s = 0; s < r->mesh[i].nTex; s++) {
            if (r->image[i][s].rgba == NULL) {
                char what[200];

                snprintf(what, sizeof(what), "%s.p2o's texture %s", start_letters_names[i],
                         r->mesh[i].texName[s]);
                fail(rep, "textures", "%s is not in %s", what, rep->pack);
                goto done;
            }
        }
    }
    /* step 6: the picture */
    pic = start_letters_draw(r->mesh, r->place,
                             (const LettersImage(*)[START_LETTERS_MAX_TEX])r->image,
                             START_LETTERS_COUNT, w, h, &rep->coverage, why, sizeof(why));
    if (pic == NULL) {
        fail(rep, "drawing", "%s", why);
    }
done:
    read_free(r);
    free(r);
    return pic;
}
