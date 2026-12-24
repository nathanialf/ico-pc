/* storage_note.h: what the log says of the storage the game runs from
 * (Linux; issue 253: a handheld whose game data failed its checksum and
 * whose log held pieces of other files, with nothing to tell a failing card
 * from the game).
 *
 *   ico_pc: storage: /roms2/ports/ico-pc/userdata is on exfat (/dev/mmcblk1p3
 *     at /roms2; rw,relatime,errors=remount-ro)
 *   ico_pc: storage: the log of the run before (ico-pc-previous.log, 7207 KB)
 *     reads back damaged: 12473 bytes that no log line has in 21 of its 1802
 *     blocks of 4 KB, the first at byte 229376; the game writes no such bytes
 *
 * (what was found, not why: a power cut, a copy cut short and failing
 * storage leave the same bytes)
 *
 * The parser and the check are pure (test/storage_note_test.c). */
#ifndef ICO_PLATFORM_STORAGE_NOTE_H
#define ICO_PLATFORM_STORAGE_NOTE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct StorageMount {
    char type[32], source[96], at[128], options[128];
} StorageMount;

/* the mount of /proc/self/mountinfo's text that holds path (the longest
   mount point that is a folder of it, the last of equals); false: none */
bool storage_mount_of(const char *mountinfo, const char *path, StorageMount *out);

/* A text log read back in pieces: the bytes no log line has (control bytes
   other than tab, line ends and escape) and the 4 KB blocks they are in */
typedef struct StorageLogCheck {
    uint64_t bytes, bad, first; /* first: the block of the first bad byte */
    uint32_t blocks;
    uint64_t lastBlock;
} StorageLogCheck;

void storage_log_check(StorageLogCheck *c, const void *buf, size_t n);
/* the damage's words after "ico_pc: storage: ", 0 and "" when there is none
   (under 8 such bytes is none: a driver's stray byte in a line) */
size_t storage_log_text(const StorageLogCheck *c, const char *name, char *out, size_t cap);

/* At the start: the folder's line now, the log before checked on a thread of
   its own.  Nothing on other systems */
void ico_storage_note_start(const char *folder, const char *logsDir);

#endif /* ICO_PLATFORM_STORAGE_NOTE_H */
