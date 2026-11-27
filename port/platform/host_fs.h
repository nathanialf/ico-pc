/*
 * port/platform/host_fs.h
 *
 * Host file calls on UTF-8 paths. Every path the port builds is UTF-8: the
 * per-user folder (SDL_GetPrefPath), the executable's folder
 * (host_config.c, from GetModuleFileNameW on Windows), the file dialog's
 * answer and the ini's values. On Windows the C library's fopen, _mkdir,
 * rename and stat, and the A Win32 calls, read a path in the process code
 * page, which is UTF-8 only under the executable's activeCodePage manifest
 * (port/platform/win/ico_pc.manifest, Windows 10 1903 and later). These
 * helpers convert to UTF-16 and call the wide functions, so a name outside
 * the ANSI code page works on every Windows the port runs on; a path that
 * is not valid UTF-8 falls back to the narrow call. Elsewhere they are the
 * plain POSIX calls.
 */
#ifndef ICO_PLATFORM_HOST_FS_H
#define ICO_PLATFORM_HOST_FS_H

#include <stddef.h>
#include <stdio.h>

/* fopen */
FILE *ico_fopen(const char *path, const char *mode);
#if ICO_DIAG179
/* Issue 179's test build (port/platform/window_diag179.h): from here every
   ico_fopen for writing, ico_mkdir, ico_rmdir, ico_remove and
   ico_rename_replace of a path outside dir (the build's logs folder) is
   refused (-1 or NULL, errno EACCES, the first 32 said on stderr), so the
   player's settings, saves, states, marks and the game's own logs are not
   touched; the refusals so far (the results and the tests). POSIX alone
   (Android and the host test build) */
void ico_fs_diag179_root(const char *dir);
unsigned ico_fs_diag179_refused(void);
#endif
/* mkdir (0777 on POSIX): 0, or -1 with errno (EEXIST when it exists) */
int ico_mkdir(const char *path);
/* rmdir: 0 or -1 */
int ico_rmdir(const char *path);
/* remove a file: 0 or -1 */
int ico_remove(const char *path);
/* rename from over to, replacing to when it exists (MoveFileExW with
   MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH on Windows, rename(2)
   elsewhere, atomic on one volume): 0 or -1 with errno. On POSIX the
   containing folder is fsynced afterwards, so the new name survives a power
   cut (a failure of that sync alone is not reported: the move happened). On
   Windows a failure maps GetLastError() to errno (ENOENT, EACCES, EEXIST,
   EBUSY for a sharing violation, else EIO). */
int ico_rename_replace(const char *from, const char *to);
/* fflush, then the file's bytes onto the disk (_commit, i.e. FlushFileBuffers,
   on Windows; fsync elsewhere), for a file about to be moved over another
   with ico_rename_replace: without it a power cut can leave the new name on
   a file whose data never reached the disk. 0, or -1 with errno */
int ico_fsync(FILE *f);
/* 1 a directory, 0 another file, -1 nothing there; *size and *mtime (Unix
   seconds) when not NULL */
int ico_path_kind(const char *path, unsigned long long *size, long long *mtime);

/* The files under the folder dir and, depth levels down, its folders'
   (0: dir's own files only), each folder's entries in byte order of their
   names, hidden ones (a leading '.') left out: fn(the file's path, dir and
   the names joined with '/', its name, user) for each, until fn returns
   non-zero.  The number of files visited, or -1 when dir cannot be read (a
   folder below it that cannot be read is skipped).  dir itself may be
   reached through a link; below it, links to files are followed and links
   to folders (symbolic links, Windows junctions) are not, so a link back
   up cannot repeat the walk. */
typedef int (*IcoDirWalkFn)(const char *path, const char *name, void *user);
int ico_dir_walk(const char *dir, int depth, IcoDirWalkFn fn, void *user);

/* The entries of the folder dir itself (no deeper), in byte order of
   their names, "." and ".." left out and the hidden ones (a leading '.')
   too unless hidden is 1: fn(name, kind, user) for each, kind 0 a file, 1
   a folder, 2 a link to a folder or a link to nothing (a link to a file is
   0), until fn returns non-zero.  The number visited, or -1 when dir
   cannot be read. */
typedef int (*IcoDirEntryFn)(const char *name, int kind, void *user);
int ico_dir_entries(const char *dir, int hidden, IcoDirEntryFn fn, void *user);
/* Deletes path: a file, or a folder with everything below it, the hidden
   entries too; a link (to a file or a folder, a symbolic link or a Windows
   junction) is deleted itself, never followed.  0 when nothing is left at
   path (nothing there is 0 too), -1 when something could not be deleted
   (what could be is gone). */
int ico_remove_tree(const char *path);

/* The AppImage this program runs from (Linux). The AppImage runtime mounts
   the file's contents read-only at $APPDIR (or extracts them there, with
   --appimage-extract-and-run) and starts the program inside with $APPIMAGE
   the file's full path. $APPIMAGE is trusted only when $APPDIR is set and
   the running program (/proc/self/exe) lies under it (APPDIR resolved with
   realpath, and not the root folder), and $APPIMAGE is a full path to a
   file: a stray APPIMAGE in the environment does not move the player's
   folders. 1 with that path in out; else 0 and out "", with *why (when
   not NULL) the reason when APPIMAGE is set but not trusted, NULL when it
   is unset or empty. 0 on every other platform. */
int ico_appimage_file(char *out, size_t size, const char **why);

#ifdef _WIN32

#include <wchar.h>

/* UTF-8 to a malloc'd UTF-16 string; NULL when s is not valid UTF-8 */
wchar_t *ico_widen(const char *s);
/* UTF-16 to UTF-8 into out: 0, or -1 when it does not fit */
int ico_narrow(const wchar_t *s, char *out, size_t size);

#endif

/* The kind of drive the path sits on, as a word in out: "fixed", "removable",
   "network", "RAM disk", "CD-ROM", "fuse" (a user-space file system whose
   medium is not known) or "unknown" (the path is empty or cannot be asked
   about). Windows: GetDriveTypeW on the path's root (a UNC path is
   network). Linux and Android: the file system type of statfs (nfs, smb,
   cifs, ceph, afs and 9p are network; tmpfs and ramfs are RAM disk).
   macOS and iOS: f_fstypename (nfs, smbfs, afpfs, webdav are network).
   Returns 0, or -1 when out is too small (out is then empty). */
int ico_host_drive_kind(const char *path, char *out, size_t n);
/* The file system the path sits on, as its name in out ("NTFS", "exFAT",
   "ext4", "apfs"). Windows: GetVolumeInformationW's file-system name of
   the path's volume (GetVolumePathNameW). macOS and iOS: f_fstypename.
   Linux and Android: the name of statfs's f_type for the common ones (ext4
   for ext2 to ext4, btrfs, xfs, f2fs, NTFS, FAT, exFAT, tmpfs, overlay,
   FUSE, NFS, SMB, ...). Returns 0, or -1 when it is not known or out is too
   small (out is then empty). */
int ico_host_drive_fs_name(const char *path, char *out, size_t n);

/* Notes a place the port reads or writes (which: ICO_DRIVE_DATA or
   ICO_DRIVE_USER) for the start-up lines: returns the words to append to the
   place's line (" on a network drive", " on a removable drive", else "") and
   remembers the kind for the summary. */
enum { ICO_DRIVE_DATA = 0, ICO_DRIVE_USER = 1 };

const char *ico_host_drive_note(int which, const char *path);
/* After that line: the one warning line to stderr when the noted drive is a
   network, removable or CD one ("the game data is on a network drive: ..."). */
void ico_host_drive_warn(int which);
/* "drives: data fixed, user network" for the summary line (a place not yet
   noted reads "unknown") */
void ico_host_drive_summary(char *out, size_t n);

#endif /* ICO_PLATFORM_HOST_FS_H */
