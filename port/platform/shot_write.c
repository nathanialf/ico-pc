/*
 * port/platform/shot_write.c
 *
 * The files of one press of F12, on the worker (shot_write.h).
 */
#include "shot_write.h"

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dump_auto.h"
#include "dump_zip.h"
#include "host_fs.h"
#include "ico_thread.h"
#include "rd_png.h"
#include "upscale_pictures.h"

static int s_ok;

static const char *shot_base_name(const char *path)
{
    const char *b = strrchr(path, '/');
#ifdef _WIN32
    const char *b2 = strrchr(path, '\\');

    b = b2 != NULL && (b == NULL || b2 > b) ? b2 : b;
#endif
    return b != NULL ? b + 1 : path;
}

static int shot_file_write(const char *path, const void *data, size_t len)
{
    FILE *f = ico_fopen(path, "wb");
    int ok = f != NULL && fwrite(data, 1, len, f) == len;

    if (f != NULL) {
        ok = fclose(f) == 0 && ok;
    }
    return ok;
}

static void shot_scene_add(const ShotWrite *s)
{
    const size_t n = strlen(s->dump), stem = n > 7 ? n - 7 : 0;
    char path[ICO_PATH_MAX + 16];
    int ok;

    if (s->scene == NULL) {
        return;
    }
    snprintf(path, sizeof path, "%.*s-scene.txt", (int)stem, s->dump);
    ok = shot_file_write(path, s->scene, s->sceneLen) &&
         ico_zip_add_file(s->zip, path, "scene.txt", NULL, 0, NULL) == 0;
    ico_remove(path);
    if (!ok) {
        /* no path: it can hold the player's name */
        fprintf(stderr, "window: F12: scene.txt is not in the zip\n");
    }
}

/* the zip; as ico_frame_dump_zip's result, the frame kept loose on a -1 */
static int shot_zip_write(const ShotWrite *s, char *why, size_t whySize, const char **kept)
{
    int r;

    *kept = "";
    if (s->frame == NULL || s->beforeFile) {
        /* one of the two is a file already: both go through files */
        if (s->frame != NULL ? !shot_file_write(s->dump, s->frame, s->frameLen) : !s->frameFile) {
            snprintf(why, whySize, "no dump");
            return -1;
        }
        r = ico_frame_dump_zip(s->zip, s->dump, s->beforeFile ? s->prev : NULL, s->log, why,
                               whySize);
        *kept = r < 0 ? "; the .rddump is kept" : "";
        return r;
    }
    const IcoZipMem e[2] = {{shot_base_name(s->dump), s->frame, s->frameLen},
                            {shot_base_name(s->prev), s->before, s->beforeLen}};

    r = ico_zip_mem_files(s->zip, e, s->before != NULL ? 2 : 1, s->log, 0, why, whySize);
    if (r < 0) {
        *kept = shot_file_write(s->dump, s->frame, s->frameLen) ? "; the .rddump is kept"
                                                                : "; the .rddump could not be kept";
        if (s->before != NULL) {
            (void)shot_file_write(s->prev, s->before, s->beforeLen);
        }
    }
    return r;
}

void shot_write_run(void *arg)
{
    ShotWrite *s = arg;
    const double t0 = ico_thread_now_ms();
    const bool shot = s->px != NULL && rd_write_png(s->png, s->px, s->w, s->h, s->w * 4, 0);
    const bool have = s->frame != NULL || s->frameFile;
    const bool before = s->before != NULL || s->beforeFile;
    char why[160] = "";
    const char *kept;

    if (!shot) {
        fprintf(stderr, "window: F12: no screenshot %s\n", s->png);
    }
    const int zr = shot_zip_write(s, why, sizeof why, &kept);

    if (zr >= 0) {
        shot_scene_add(s); /* the zoom, the rates, the characters */
        if (s->forReport == 1) {
            /* the run's automatic zips still on disk, so one attachment
               brings them (the slow-scene and skin-check zips stay on a
               phone) */
            char bl[320];

            (void)ico_dump_auto_bundle(s->zip, bl, sizeof(bl));
            fprintf(stderr, "window: bug report: %s\n", bl);
        }
    } else {
        fprintf(stderr, "window: dump: zip not written: %s%s\n", why, kept);
    }
    fprintf(stderr, "window: %s: %s %s%s%s (%s%s); %.0f ms on the worker\n", s->head,
            shot && have ? "wrote" : "could not write all of", s->png, zr >= 0 ? " and " : "",
            zr >= 0 ? s->zip : "",
            before ? "with the tick before: rd_replay_tool --interp rebuilds the pictures between"
                   : "without the tick before",
            s->tail, ico_thread_now_ms() - t0);
    s_ok = shot && have;
    free(s->frame);
    free(s->before);
    free(s->px);
    free(s->scene);
    free(s);
}

int shot_write_ok(void)
{
    return s_ok;
}

void shot_present_run(void *arg)
{
    ShotPresent *p = arg;

    (void)ico_upscale_pictures_after(p->png, p->zip, p->outcome);
    if (p->zip[0] != '\0') {
        char why[160] = "";
        size_t bytes = 0;

        if (p->result > 0 && ico_zip_add_file(p->zip, p->png, shot_base_name(p->png), why,
                                              sizeof(why), &bytes) == 0) {
            fprintf(stderr, "window: bug report: %s (%zu bytes) added to %s\n",
                    shot_base_name(p->png), bytes, p->zip);
        } else {
            fprintf(stderr, "window: bug report: the picture is not in %s: %s\n", p->zip,
                    p->result > 0 ? why : "it could not be written");
        }
    }
    free(p);
}
