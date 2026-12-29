#include "typedef.h"
#include "debug.h"
#include "cdvd.h"
#include "memory.h"
#include "ios.h"
#include <string.h>
#include <ctype.h>
#include <eekernel.h>
#include "FileManager.h"
#include "debug_exception.h"
#include <libcdvd.h>
#include <sifrpc.h>
#include <assert.h>

/* libcdvd.h leaves sceCdlFILE incomplete.  This file's entry is 48 bytes,
   with a 32-byte name. */
typedef struct sceCdlFILE {
    unsigned int lsn;
    unsigned int size;
    char name[32];
    unsigned char date[8];
} sceCdlFILE;

/* Wait for the disc; inlined at all seven wait sites. */
static inline void file_WaitDisc(void) /* derived name */
{
    sceCdDiskReady(0);
    while (sceCdStatus() != 10)
        ;
}

void file_Init(void)
{
    debug_StdPrintfDummy("-------------------------------- read from CD\n");
    debug_StdPrintfDummy("initialize CD device.\n");
    sceSifInitRpc(0);
    sceCdInit(0);
    sceCdMmode(iosCdvdMediaType);
    debug_StdPrintfDummy("done.\n");
    debug_StdPrintfDummy("load default module.\n");
    /* The host has no IOP: no IOPRP224.IMG reboot and no IRX modules
       (port/data/sif_host.c).  The disc wait stays, so a missing disc image
       stops boot here as an empty drive did. */
    file_WaitDisc();
    debug_StdPrintfDummy("done.\n");
    debug_StdPrintfDummy("loading iop modules.\n");
    debug_StdPrintfDummy("done.\n");
}

/* the load report every switch arm calls (was nested; fname, adr and size are
   passed in) */
static inline void PrintLoad(char *fname, void **adr, int size) /* derived name */
{
    debug_StdPrintfDummy(
        "loading:\"\033[33m%s\033[m\" (address:\033[35m%p\033[m/size:\033[35m%d\033[m)", fname,
        *adr, size);
}

static int file_LoadCDFile_ntsc(void **adr, char *fname, int area)
{
    char path[256];
    sceCdlFILE fp;
    CdRMode mode;
    char *d;
    char *s;
    int c;
    int t;
    int size;
    int asize;
    int sec;
    int err;

    path[0] = '\\';
    d = &path[1];
    s = fname;
    do {
        c = *s;
        if (c == '/') {
            *d = '\\';
            d++;
            continue;
        }
        t = c - 'a' + 'A';
        if (!islower(c))
            t = c;
        *d = t;
        d++;
    } while (*s++ != 0);
    strcat(path, ";1");

    while (sceCdDiskReady(0) == 6)
        ;
    if (sceCdSearchFile(&fp, path) == 0) {
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", fname);
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", path);
        return -1;
    }

    size = fp.size;
    asize = (size / 2048 + 1) * 2048;

    switch (area) {
    default:
    case 0:
    case 2:
    case 4:
        *adr = iosMallocDebug(ios_partition_seki, asize, "src/FileManager.c",
                              LN(349, 331, 331, 312, 312, 312, 331, 331));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to seki area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_seki->start) *
                                 100.0f / 10092544.0f);
        break;
    case 1:
        *adr = iosMallocDebug(ios_partition_sugipon, asize, "src/FileManager.c",
                              LN(357, 339, 339, 320, 320, 320, 339, 339));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sugi area.(%2.1f%%/%2.1f%%)\n", asize * 100.0f / 524288.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_sugipon->start) *
                                 100.0f / 524288.0f);
        break;
    case 3:
        *adr = iosMallocDebug(ios_partition_smotion, asize, "src/FileManager.c",
                              LN(366, 348, 348, 329, 329, 329, 348, 348));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to static motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 1179648.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_smotion->start) *
                                 100.0f / 1179648.0f);
        break;
    case 5:
        *adr = iosMallocDebug(ios_partition_dmotion, asize, "src/FileManager.c",
                              LN(375, 357, 357, 338, 338, 338, 357, 357));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to dynamic motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 3670016.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_dmotion->start) *
                                 100.0f / 3670016.0f);
        break;
    case 6:
        *adr = iosMallocDebug(ios_partition_hara, asize, "src/FileManager.c",
                              LN(384, 366, 366, 347, 347, 347, 366, 366));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to hara-area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_hara->start) *
                                 100.0f);
        break;
    case 7:
        *adr = iosMallocDebug(ios_partition_oomori, asize, "src/FileManager.c",
                              LN(392, 374, 374, 355, 355, 355, 374, 374));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to oomori area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_oomori->start) *
                                 100.0f / 327680.0f);
        break;
    case 8:
        *adr = iosMallocDebug(ios_partition_horagai, asize, "src/FileManager.c",
                              LN(400, 382, 382, 363, 363, 363, 382, 382));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to horagai-area.\n");
        break;
    case 9:
        *adr = iosMallocDebug(ios_partition_sound, asize, "src/FileManager.c",
                              LN(405, 387, 387, 368, 368, 368, 387, 387));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound-area.\n");
        break;
    case 10:
        *adr = iosMallocDebug(ios_partition_sound_semi, asize, "src/FileManager.c", 373);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound_semi-area.\n");
        break;
    }

    mode.trycount = 0;
    mode.spindlctrl = 1;
    mode.datapattern = 0;
    sec = (size - 1) / 2048 + 1;

    FlushCache(0);
    sceCdRead(fp.lsn, sec, *adr, &mode);
    while (sceCdSync(0))
        ;
    while (sceCdDiskReady(0) == 6)
        ;

    err = sceCdGetError();
    switch (err) {
    case 0x32:
        debug_StdPrintfDummy("file_LoadCDFile:Reach to CD end.\n");
        break;
    case 0x31:
        debug_StdPrintfDummy("file_LoadCDFile:Open tray at reading.\n");
        break;
    case 0x30:
        debug_StdPrintfDummy("file_LoadCDFile:Read error.\n");
        break;
    case 0x14:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid Disc.\n");
        break;
    case 0x21:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer length.\n");
        break;
    case 0x20:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer address.\n");
        break;
    case 0x13:
        debug_StdPrintfDummy("file_LoadCDFile:Not ready.\n");
        break;
    case 0x12:
        debug_StdPrintfDummy("file_LoadCDFile:No Disc.\n");
        break;
    case 0x11:
        debug_StdPrintfDummy("file_LoadCDFile:Tray is opened.\n");
        break;
    case 0x10:
        debug_StdPrintfDummy("Undefined command.\n");
    case 0x01:
        debug_StdPrintfDummy("file_LoadCDFile:Aborted.\n");
        break;
    case -1:
        debug_StdPrintfDummy("file_LoadCDFile:Fail\n");
    }

    if (err != 0) {
        debug_assert("src/FileManager.c", LN(440, 422, 422, 403, 403, 403, 422, 422));
        __assert("src/FileManager.c", LN(440, 422, 422, 403, 403, 403, 422, 422), "FALSE");
    }
    return size;
}

static int file_LoadCDFile_jun26(void **adr, char *fname, int area)
{
    char path[256];
    sceCdlFILE fp;
    CdRMode mode;
    char *d;
    char *s;
    int c;
    int t;
    int size;
    int asize;
    int sec;
    int err;

    path[0] = '\\';
    d = &path[1];
    s = fname;
    do {
        c = *s;
        if (c == '/') {
            *d = '\\';
            d++;
            continue;
        }
        t = c - 'a' + 'A';
        if (!islower(c))
            t = c;
        *d = t;
        d++;
    } while (*s++ != 0);
    strcat(path, ";1");

    while (sceCdDiskReady(0) == 6)
        ;
    if (sceCdSearchFile(&fp, path) == 0) {
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", fname);
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", path);
        return -1;
    }

    size = fp.size;
    asize = (size / 2048 + 1) * 2048;

    switch (area) {
    default:
    case 0:
    case 2:
    case 4:
        *adr = iosMallocDebug(ios_partition_seki, asize, "src/FileManager.c", 306);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to seki area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_seki->start) *
                                 100.0f / 10092544.0f);
        break;
    case 1:
        *adr = iosMallocDebug(ios_partition_sugipon, asize, "src/FileManager.c", 314);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sugi area.(%2.1f%%/%2.1f%%)\n", asize * 100.0f / 524288.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_sugipon->start) *
                                 100.0f / 524288.0f);
        break;
    case 3:
        *adr = iosMallocDebug(ios_partition_smotion, asize, "src/FileManager.c", 323);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to static motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 1703936.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_smotion->start) *
                                 100.0f / 1703936.0f);
        break;
    case 5:
        *adr = iosMallocDebug(ios_partition_dmotion, asize, "src/FileManager.c", 332);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to dynamic motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 3145728.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_dmotion->start) *
                                 100.0f / 3145728.0f);
        break;
    case 6:
        *adr = iosMallocDebug(ios_partition_hara, asize, "src/FileManager.c", 341);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to hara-area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_hara->start) *
                                 100.0f);
        break;
    case 7:
        *adr = iosMallocDebug(ios_partition_oomori, asize, "src/FileManager.c", 349);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to oomori area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_oomori->start) *
                                 100.0f / 262144.0f);
        break;
    case 8:
        *adr = iosMallocDebug(ios_partition_horagai, asize, "src/FileManager.c", 357);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to horagai-area.\n");
        break;
    case 9:
        *adr = iosMallocDebug(ios_partition_sound, asize, "src/FileManager.c", 362);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound-area.\n");
        break;
    case 10:
        *adr = iosMallocDebug(ios_partition_sound_semi, asize, "src/FileManager.c", 367);
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound_semi-area.\n");
        break;
    }

    mode.trycount = 0;
    mode.spindlctrl = 1;
    mode.datapattern = 0;
    sec = (size - 1) / 2048 + 1;

    FlushCache(0);
    sceCdRead(fp.lsn, sec, *adr, &mode);
    while (sceCdSync(0))
        ;
    while (sceCdDiskReady(0) == 6)
        ;

    err = sceCdGetError();
    switch (err) {
    case 0x32:
        debug_StdPrintfDummy("file_LoadCDFile:Reach to CD end.\n");
        break;
    case 0x31:
        debug_StdPrintfDummy("file_LoadCDFile:Open tray at reading.\n");
        break;
    case 0x30:
        debug_StdPrintfDummy("file_LoadCDFile:Read error.\n");
        break;
    case 0x14:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid Disc.\n");
        break;
    case 0x21:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer length.\n");
        break;
    case 0x20:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer address.\n");
        break;
    case 0x13:
        debug_StdPrintfDummy("file_LoadCDFile:Not ready.\n");
        break;
    case 0x12:
        debug_StdPrintfDummy("file_LoadCDFile:No Disc.\n");
        break;
    case 0x11:
        debug_StdPrintfDummy("file_LoadCDFile:Tray is opened.\n");
        break;
    case 0x10:
        debug_StdPrintfDummy("Undefined command.\n");
    case 0x01:
        debug_StdPrintfDummy("file_LoadCDFile:Aborted.\n");
        break;
    case -1:
        debug_StdPrintfDummy("file_LoadCDFile:Fail\n");
    }

    if (err != 0) {
        debug_assert("src/FileManager.c", 397);
        __assert("src/FileManager.c", 397, "FALSE");
    }
    return size;
}

static int file_LoadCDFile_aug6(void **adr, char *fname, int area)
{
    char path[256];
    sceCdlFILE fp;
    CdRMode mode;
    char *d;
    char *s;
    int c;
    int t;
    int size;
    int asize;
    int sec;
    int err;

    path[0] = '\\';
    d = &path[1];
    s = fname;
    do {
        c = *s;
        if (c == '/') {
            *d = '\\';
            d++;
            continue;
        }
        t = c - 'a' + 'A';
        if (!islower(c))
            t = c;
        *d = t;
        d++;
    } while (*s++ != 0);
    strcat(path, ";1");

    while (sceCdDiskReady(0) == 6)
        ;
    if (sceCdSearchFile(&fp, path) == 0) {
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", fname);
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", path);
        return -1;
    }

    size = fp.size;
    asize = (size / 2048 + 1) * 2048;

    switch (area) {
    default:
    case 0:
    case 2:
    case 4:
        *adr = iosMallocDebug(ios_partition_seki, asize, "src/FileManager.c",
                              LN(349, 331, 331, 312, 312, 312, 331, 331));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to seki area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_seki->start) *
                                 100.0f / 10092544.0f);
        break;
    case 1:
        *adr = iosMallocDebug(ios_partition_sugipon, asize, "src/FileManager.c",
                              LN(357, 339, 339, 320, 320, 320, 339, 339));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sugi area.(%2.1f%%/%2.1f%%)\n", asize * 100.0f / 524288.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_sugipon->start) *
                                 100.0f / 524288.0f);
        break;
    case 3:
        *adr = iosMallocDebug(ios_partition_smotion, asize, "src/FileManager.c",
                              LN(366, 348, 348, 329, 329, 329, 348, 348));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to static motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 1179648.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_smotion->start) *
                                 100.0f / 1179648.0f);
        break;
    case 5:
        *adr = iosMallocDebug(ios_partition_dmotion, asize, "src/FileManager.c",
                              LN(375, 357, 357, 338, 338, 338, 357, 357));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to dynamic motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 3670016.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_dmotion->start) *
                                 100.0f / 3670016.0f);
        break;
    case 6:
        *adr = iosMallocDebug(ios_partition_hara, asize, "src/FileManager.c",
                              LN(384, 366, 366, 347, 347, 347, 366, 366));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to hara-area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_hara->start) *
                                 100.0f);
        break;
    case 7:
        *adr = iosMallocDebug(ios_partition_oomori, asize, "src/FileManager.c",
                              LN(392, 374, 374, 355, 355, 355, 374, 374));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to oomori area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_oomori->start) *
                                 100.0f / 262144.0f);
        break;
    case 8:
        *adr = iosMallocDebug(ios_partition_horagai, asize, "src/FileManager.c",
                              LN(400, 382, 382, 363, 363, 363, 382, 382));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to horagai-area.\n");
        break;
    case 9:
        *adr = iosMallocDebug(ios_partition_sound, asize, "src/FileManager.c",
                              LN(405, 387, 387, 368, 368, 368, 387, 387));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound-area.\n");
        break;
    case 10:
        *adr = iosMallocDebug(ios_partition_sound_semi, asize, "src/FileManager.c",
                              LN(410, 392, 392, 410, 373, 373, 392, 392));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound_semi-area.\n");
        break;
    }

    mode.trycount = 0;
    mode.spindlctrl = 1;
    mode.datapattern = 0;
    sec = (size - 1) / 2048 + 1;

    FlushCache(0);
    sceCdRead(fp.lsn, sec, *adr, &mode);
    while (sceCdSync(0))
        ;
    while (sceCdDiskReady(0) == 6)
        ;

    err = sceCdGetError();
    switch (err) {
    case 0x32:
        debug_StdPrintfDummy("file_LoadCDFile:Reach to CD end.\n");
        break;
    case 0x31:
        debug_StdPrintfDummy("file_LoadCDFile:Open tray at reading.\n");
        break;
    case 0x30:
        debug_StdPrintfDummy("file_LoadCDFile:Read error.\n");
        break;
    case 0x14:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid Disc.\n");
        break;
    case 0x21:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer length.\n");
        break;
    case 0x20:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer address.\n");
        break;
    case 0x13:
        debug_StdPrintfDummy("file_LoadCDFile:Not ready.\n");
        break;
    case 0x12:
        debug_StdPrintfDummy("file_LoadCDFile:No Disc.\n");
        break;
    case 0x11:
        debug_StdPrintfDummy("file_LoadCDFile:Tray is opened.\n");
        break;
    case 0x10:
        debug_StdPrintfDummy("Undefined command.\n");
    case 0x01:
        debug_StdPrintfDummy("file_LoadCDFile:Aborted.\n");
        break;
    case -1:
        debug_StdPrintfDummy("file_LoadCDFile:Fail\n");
    }

    if (err != 0) {
        debug_assert("src/FileManager.c", LN(440, 422, 422, 403, 403, 403, 422, 422));
        __assert("src/FileManager.c", LN(440, 422, 422, 403, 403, 403, 422, 422), "FALSE");
    }
    return size;
}

static int file_LoadCDFile(void **adr, char *fname, int area)
{
    if (ICO_JUN26) {
        return file_LoadCDFile_jun26(adr, fname, area);
    }
    if (ICO_NTSC) {
        return file_LoadCDFile_ntsc(adr, fname, area);
    }
    if (ICO_AUG6) {
        return file_LoadCDFile_aug6(adr, fname, area);
    }
    char path[256];
    sceCdlFILE fp;
    CdRMode mode;
    char *d;
    char *s;
    int c;
    int t;
    int size;
    int asize;
    int sec;
    int err;

    path[0] = '\\';
    d = &path[1];
    s = fname;
    do {
        c = *s;
        if (c == '/') {
            *d = '\\';
            d++;
            continue;
        }
        t = c - 'a' + 'A';
        if (!islower(c))
            t = c;
        *d = t;
        d++;
    } while (*s++ != 0);
    strcat(path, ";1");

    while (sceCdDiskReady(0) == 6)
        ;
    if (sceCdSearchFile(&fp, path) == 0) {
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", fname);
        debug_StdPrintfDummy("file_LoadCDFile:file is not exists? (%s)\n", path);
        return -1;
    }

    size = fp.size;
    asize = (size / 2048 + 1) * 2048;

    switch (area) {
    default:
    case 0:
    case 2:
    case 4:
        *adr = iosMallocDebug(ios_partition_seki, asize, "src/FileManager.c",
                              LN(349, 331, 331, 312, 312, 312, 331, 331));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to seki area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_seki->start) *
                                 100.0f / 10059776.0f);
        break;
    case 1:
        *adr = iosMallocDebug(ios_partition_sugipon, asize, "src/FileManager.c",
                              LN(357, 339, 339, 320, 320, 320, 339, 339));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sugi area.(%2.1f%%/%2.1f%%)\n", asize * 100.0f / 524288.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_sugipon->start) *
                                 100.0f / 524288.0f);
        break;
    case 3:
        *adr = iosMallocDebug(ios_partition_smotion, asize, "src/FileManager.c",
                              LN(366, 348, 348, 329, 329, 329, 348, 348));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to static motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 1179648.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_smotion->start) *
                                 100.0f / 1179648.0f);
        break;
    case 5:
        *adr = iosMallocDebug(ios_partition_dmotion, asize, "src/FileManager.c",
                              LN(375, 357, 357, 338, 338, 338, 357, 357));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to dynamic motion area.(%2.1f%%/%2.1f%%)\n",
                             asize * 100.0f / 3670016.0f,
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_dmotion->start) *
                                 100.0f / 3670016.0f);
        break;
    case 6:
        *adr = iosMallocDebug(ios_partition_hara, asize, "src/FileManager.c",
                              LN(384, 366, 366, 347, 347, 347, 366, 366));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to hara-area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_hara->start) *
                                 100.0f);
        break;
    case 7:
        *adr = iosMallocDebug(ios_partition_oomori, asize, "src/FileManager.c",
                              LN(392, 374, 374, 355, 355, 355, 374, 374));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to oomori area.(%2.1f%%)\n",
                             ((ICO_WORD)*adr + asize - (ICO_WORD)ios_partition_oomori->start) *
                                 100.0f / 327680.0f);
        break;
    case 8:
        *adr = iosMallocDebug(ios_partition_horagai, asize, "src/FileManager.c",
                              LN(400, 382, 382, 363, 363, 363, 382, 382));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to horagai-area.\n");
        break;
    case 9:
        *adr = iosMallocDebug(ios_partition_sound, asize, "src/FileManager.c",
                              LN(405, 387, 387, 368, 368, 368, 387, 387));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound-area.\n");
        break;
    case 10:
        *adr = iosMallocDebug(ios_partition_sound_semi, asize, "src/FileManager.c",
                              LN(410, 392, 392, 410, 373, 373, 392, 392));
        PrintLoad(fname, adr, size);
        debug_StdPrintfDummy(" to sound_semi-area.\n");
        break;
    }

    mode.trycount = 0;
    mode.spindlctrl = 1;
    mode.datapattern = 0;
    sec = (size - 1) / 2048 + 1;

    FlushCache(0);
    sceCdRead(fp.lsn, sec, *adr, &mode);
    while (sceCdSync(0))
        ;
    while (sceCdDiskReady(0) == 6)
        ;

    err = sceCdGetError();
    switch (err) {
    case 0x32:
        debug_StdPrintfDummy("file_LoadCDFile:Reach to CD end.\n");
        break;
    case 0x31:
        debug_StdPrintfDummy("file_LoadCDFile:Open tray at reading.\n");
        break;
    case 0x30:
        debug_StdPrintfDummy("file_LoadCDFile:Read error.\n");
        break;
    case 0x14:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid Disc.\n");
        break;
    case 0x21:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer length.\n");
        break;
    case 0x20:
        debug_StdPrintfDummy("file_LoadCDFile:Invalid transfer address.\n");
        break;
    case 0x13:
        debug_StdPrintfDummy("file_LoadCDFile:Not ready.\n");
        break;
    case 0x12:
        debug_StdPrintfDummy("file_LoadCDFile:No Disc.\n");
        break;
    case 0x11:
        debug_StdPrintfDummy("file_LoadCDFile:Tray is opened.\n");
        break;
    case 0x10:
        debug_StdPrintfDummy("Undefined command.\n");
    case 0x01:
        debug_StdPrintfDummy("file_LoadCDFile:Aborted.\n");
        break;
    case -1:
        debug_StdPrintfDummy("file_LoadCDFile:Fail\n");
    }

    if (err != 0) {
        debug_assert("src/FileManager.c", LN(440, 422, 422, 403, 403, 403, 422, 422));
        __assert("src/FileManager.c", LN(440, 422, 422, 403, 403, 403, 422, 422), "FALSE");
    }
    return size;
}

int file_LoadFile(void **adr, char *fname, int area)
{
    return file_LoadCDFile(adr, fname, area);
}
