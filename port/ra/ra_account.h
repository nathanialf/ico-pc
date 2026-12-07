/*
 * port/ra/ra_account.h
 *
 * The RetroAchievements account's file (docs/port/RA.md, "The account's
 * file"): the user name and the token the server gave at sign-in, in a file
 * of their own: in the user folder beside config.toml (ico_host_pref_dir, the
 * portable folder in portable mode) on Windows, Linux and macOS, in the
 * app's private folders on Android and iOS (ra_host_live.c account_dir,
 * folders other apps and the Files app cannot open). Never in
 * ico-pc.ini or config.toml: a bug report's zip carries both
 * (port/platform/report.c), and it never carries this file. The password
 * is never in it.
 *
 *   # ICO PC: the RetroAchievements account this game signs in with.
 *   # It holds a sign-in token, not the password. Do not share this file.
 *   # Signing out in Settings deletes it.
 *   user = Tester
 *   token = abcdEFGH12345678
 *
 * Written whole to <file>.tmp and moved over the file (host_fs.h
 * ico_rename_replace), so a crash leaves the old file or the new one, never
 * half of one; created owner-only (0600) where the system has such
 * permissions (POSIX); on Windows it takes the user folder's permissions.
 * Pure C over host_fs.h: no SDL, no game, no log lines.
 */
#ifndef ICO_PORT_RA_ACCOUNT_H
#define ICO_PORT_RA_ACCOUNT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the file's name in its folder */
#define ICO_RA_ACCOUNT_FILE "retroachievements-account.txt"
/* the longest name and token kept, without the end; the file itself is read
   up to ICO_RA_ACCOUNT_FILE_MAX bytes (a longer one is refused) */
#define ICO_RA_ACCOUNT_USER_MAX 63
#define ICO_RA_ACCOUNT_TOKEN_MAX 255
#define ICO_RA_ACCOUNT_FILE_MAX 4096

typedef struct IcoRaAccount {
    char user[ICO_RA_ACCOUNT_USER_MAX + 1];
    char token[ICO_RA_ACCOUNT_TOKEN_MAX + 1];
} IcoRaAccount;

/* the file's path in dir; 0, or -1 when it does not fit */
int ico_ra_account_path(char *out, size_t n, const char *dir);

/* The file's text for an account (the comment lines, then user = and
   token =): its length, or 0 when the name or the token is empty, too long
   or holds a line break, a '=' (the name) or a control character. */
size_t ico_ra_account_format(char *out, size_t n, const IcoRaAccount *a);
/* Reads such a text: 0 with both fields set, -1 when either is missing,
   empty or too long (comments, blank lines, spaces around '=' and the
   line ends of any system are taken). */
int ico_ra_account_parse(const char *text, size_t len, IcoRaAccount *out);

/* The account at path: 0 read, 1 no file, -1 a file that cannot be read
   or is not an account (why says which in a few words) */
int ico_ra_account_read(const char *path, IcoRaAccount *out, char *why, size_t why_n);
/* Writes the account (atomically, owner-only where possible): 0, or -1
   with why */
int ico_ra_account_write(const char *path, const IcoRaAccount *a, char *why, size_t why_n);
#ifdef __APPLE__
/* iOS (ra_account_apple.m, in the iOS program only): marks the folder
   excluded from iCloud and device backups (NSURLIsExcludedFromBackupKey),
   which covers every file in it: 0, or -1 with why */
int ico_ra_account_no_backup(const char *dir, char *why, size_t why_n);
#endif

/* Deletes the file and a .tmp left beside it: 0 when neither is there
   afterwards, -1 when the file could not be deleted */
int ico_ra_account_remove(const char *path);

#ifdef __cplusplus
}
#endif

#endif
