/*
 * port/platform/desktop_icon.c: see desktop_icon.h.
 */
#include "desktop_icon.h"

#include <stdio.h>
#include <stdlib.h>

#include "../render/rd_png.h"
#include "../render/texpack.h"
#include "app_icon_image.h"
#include "desktop_entry.h"
#include "host_fs.h"

/* a stored icon is about 260 KB (uncompressed) */
#define ICON_FILE_MAX ((size_t)1 << 20)

int ico_desktop_icon_png(const char *iconPath, uint8_t **out, size_t *n)
{
    uint8_t *file = malloc(ICON_FILE_MAX);
    uint8_t *plated = malloc((size_t)ICO_ICON_SIZE * ICO_ICON_SIZE * 4);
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
    if (got > 0 && plated != NULL && texpack_load_png(file, got, iconPath, &img) == 0) {
        ok = img.w == ICO_ICON_SIZE && img.h == ICO_ICON_SIZE &&
             img.lv[0].pitch == ICO_ICON_SIZE * 4 &&
             img.lv[0].size == (size_t)ICO_ICON_SIZE * ICO_ICON_SIZE * 4 &&
             ico_icon_plate(img.lv[0].data, plated) == 0 &&
             rd_write_png_mem(plated, ICO_ICON_SIZE, ICO_ICON_SIZE, ICO_ICON_SIZE * 4, 1, out, n);
        texpack_free_image(&img);
    }
    free(plated);
    free(file);
    if (!ok) {
        fprintf(stderr, "ico_pc: applications menu: no picture could be made from %s\n", iconPath);
        return -1;
    }
    return 0;
}

int ico_desktop_icon_refresh(const char *dataHome, const char *iconPath)
{
    uint8_t *png;
    size_t n;
    int r;

    if (!ico_desktop_entry_ours(dataHome) || ico_desktop_icon_png(iconPath, &png, &n) != 0) {
        return 0;
    }
    r = ico_desktop_entry_refresh(dataHome, png, n);
    free(png);
    if (r != 0) {
        fprintf(stderr, "ico_pc: applications menu: the icon of the entry in %s %s\n", dataHome,
                r > 0 ? "refreshed" : "could not be refreshed");
    }
    return r;
}
