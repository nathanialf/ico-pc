/* start_letters_pack.c: the title letters' step 1 (start_letters.h): the
 * title's pack named by the boot ELF's stage table, read through the table
 * loader's descriptor sets (port/data/tables.h ico_tables_peek), so no
 * offset or name of a disc is written here. */
#include "start_letters.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../core/region.h" /* ico_region_info: the title's stage */
#include "tables.h"         /* ico_tables_peek: one stage record from the ELF */
#include "vfs.h"

/* the stage table's field naming the stage's pack (StgPre.dataFile) */
#define PACK_FIELD "dataFile"

static int fail(LettersReport *rep, const char *fmt, ...)
{
    va_list ap;

    snprintf(rep->step, sizeof(rep->step), "pack");
    va_start(ap, fmt);
    vsnprintf(rep->why, sizeof(rep->why), fmt, ap);
    va_end(ap);
    return -1;
}

int start_letters_title_pack(IcoVfs *vfs, int region, char *pack, size_t size, LettersReport *rep)
{
    const IcoTableSet *set;
    const IcoRegionInfo *reg;
    const IcoTableRecord *rec = NULL;
    const IcoTableField *fld;
    const uint8_t *row;
    IcoVfsFile f;
    uint8_t *elf;
    uint32_t n;
    char err[256], name[40];
    size_t i;

    if (vfs == NULL || region < 0 || region >= ICO_REGION_COUNT) {
        return fail(rep, "no disc known");
    }
    set = ico_table_sets[region];
    reg = ico_region_info[region];
    if (ico_vfs_open(vfs, set->boot_elf, &f) != 0) {
        return fail(rep, "the disc has no %s", set->boot_elf);
    }
    n = ico_vfs_size(&f);
    elf = malloc(n ? n : 1);
    if (elf == NULL || ico_vfs_read(&f, 0, elf, n) != (int64_t)n) {
        free(elf);
        return fail(rep, "%s could not be read", set->boot_elf);
    }
    row = ico_tables_peek(set, elf, n, ICO_TID_stageData, (uint32_t)reg->stage_title, &rec, err,
                          sizeof(err));
    fld = ico_tables_field(rec, PACK_FIELD);
    if (row == NULL || fld == NULL || fld->ee_size != 1 || fld->count == 0 ||
        (size_t)fld->ee_offset + fld->count > rec->ee_size) {
        free(elf);
        return fail(rep, "the stage table's title row: %s",
                    row == NULL ? err : "no dataFile field");
    }
    for (i = 0; i < fld->count && i < sizeof(name) - 1 && row[fld->ee_offset + i] != 0; i++) {
        name[i] = (char)row[fld->ee_offset + i];
    }
    name[i] = '\0';
    free(elf);
    if (name[0] == '\0') {
        return fail(rep, "the title's stage names no pack");
    }
    snprintf(pack, size, "%s.DF", name);
    return 0;
}
