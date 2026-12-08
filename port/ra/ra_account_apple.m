/*
 * port/ra/ra_account_apple.m
 *
 * iOS: the RetroAchievements account's folder kept out of iCloud and device
 * backups (ra_account.h ico_ra_account_no_backup; docs/port/RA.md, "The
 * account's file").  The token is a credential and must not travel to
 * another device.  The mark is Foundation's NSURLIsExcludedFromBackupKey
 * resource value, set on the folder, so it covers every file written in it
 * whatever its inode (ra_account.c writes <file>.tmp and renames it over
 * the file, which would drop a mark set on the file itself).  Compiled into
 * the iOS program only (port/ra/CMakeLists.txt).  Written to compile with
 * and without automatic reference counting.
 */
#import <Foundation/Foundation.h>

#include <stdio.h>

#include "ra_account.h"

int ico_ra_account_no_backup(const char *dir, char *why, size_t why_n)
{
    int rc = -1;

    if (dir == NULL || dir[0] == '\0') {
        snprintf(why, why_n, "no folder");
        return -1;
    }
    @autoreleasepool {
        NSString *path = [NSString stringWithUTF8String:dir];
        NSURL *url = path != nil ? [NSURL fileURLWithPath:path isDirectory:YES] : nil;
        NSError *err = nil;

        if (url == nil) {
            snprintf(why, why_n, "the folder's name is not UTF-8");
        } else if (![url setResourceValue:[NSNumber numberWithBool:YES]
                                   forKey:NSURLIsExcludedFromBackupKey
                                    error:&err]) {
            const char *text = err != nil ? [[err localizedDescription] UTF8String] : NULL;

            snprintf(why, why_n, "%s", text != NULL ? text : "the system refused the mark");
        } else {
            rc = 0;
        }
    }
    return rc;
}
