/*
 * port/ra/ra_host_live.c
 *
 * The program's wiring of RetroAchievements (ra_host_port.h), compiled into
 * ico_pc only: the game's memory through ico_gs_peek, the user folder, the
 * package label, the disc's hash from the mounted game data, the unlock
 * notice through the built-in achievements' popup, and the save state's
 * block.  main_host.c calls ico_ra_host_live_start; host_loop.c,
 * state_host.c and state_checkpoint_live.c call ra_host_port.h directly.
 */
#include <stdio.h>
#include <string.h>

#include "../data/vfs.h"
#include "../game/achievements.h"
#include "../include/ico_gamestate.h"
#include "../platform/host_config.h"
#include "../platform/state_port.h"
#include "../platform/state_registry.h"
#include "../ui/popup.h"
#include "../ui/strings.h"
#include "ico_version.h" /* ICO_VERSION_LABEL, generated ("" in a development build) */
#include "ra_account.h"
#include "ra_hash.h"
#include "ra_host.h"
#include "ra_host_live.h"
#include "ra_host_port.h"

#if defined(__ANDROID__)
#include <SDL3/SDL_system.h>

#include "net.h" /* ico_net_android_prepare */
#elif defined(ICO_IOS)
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>
#endif

/* the User-Agent's system part where ico_os_text cannot read the system's
   version: the system's name alone (the owner's rule: the system's name and
   version, never the architecture or the device) */
static const char *platform_text(void)
{
#if defined(__ANDROID__)
    return "Android";
#elif defined(ICO_IOS)
    return "iOS";
#elif defined(__APPLE__)
    return "macOS";
#elif defined(_WIN32)
    return "Windows";
#else
    return "Linux";
#endif
}

static int64_t read_boot(void *user, uint64_t offset, void *dst, size_t n)
{
    return ico_vfs_read((const IcoVfsFile *)user, offset, dst, n);
}

/* rcheevos's PlayStation 2 hash of the mounted disc (ra_hash.h) */
static int disc_hash(char out[33], char *why, size_t why_n)
{
    IcoVfs *vfs = ico_vfs_disc();
    IcoVfsFile f;
    char cnf[ICO_RA_HASH_CNF_MAX];
    char name[256];
    int64_t got;

    out[0] = '\0';
    if (vfs == NULL) {
        snprintf(why, why_n, "no disc is mounted");
        return -1;
    }
    if (ico_vfs_open(vfs, "SYSTEM.CNF", &f) != 0) {
        snprintf(why, why_n, "the game data has no SYSTEM.CNF");
        return -1;
    }
    got = ico_vfs_read(&f, 0, cnf, sizeof(cnf));
    if (got <= 0) {
        snprintf(why, why_n, "SYSTEM.CNF could not be read");
        return -1;
    }
    if (ico_ra_hash_boot_name(cnf, (size_t)got, name, sizeof(name)) == 0) {
        snprintf(why, why_n, "SYSTEM.CNF names no boot file");
        return -1;
    }
    if (ico_vfs_open(vfs, name, &f) != 0) {
        snprintf(why, why_n, "the boot file %s is not in the game data", name);
        return -1;
    }
    if (ico_ra_hash_compute(name, ico_vfs_size(&f), read_boot, &f, out) != 0) {
        snprintf(why, why_n, "the boot file %s could not be read whole (%u bytes)", name,
                 (unsigned)ico_vfs_size(&f));
        return -1;
    }
    fprintf(stderr, "ra: the hash is MD5 of the boot file's name %s and its %u bytes\n", name,
            (unsigned)ico_vfs_size(&f));
    return 0;
}

/* an unlock: the port's list shows it (one popup when the port unlocked the
   same row a moment before, achievements.h ICO_ACH_PAIR_SECONDS) */
static int notice(unsigned int id, const char *title, const char *body)
{
    return ico_ach_remote_unlocked(id, title, body);
}

/* the port's list for the merged rows (ra_host.h IcoRaHostRow) */
static unsigned local_count(void)
{
    return (unsigned)ico_ach_count();
}

static int local_row(unsigned i, IcoRaHostLocal *out)
{
    const int k = (int)i;

    if (k >= ico_ach_count()) {
        return 0;
    }
    out->ra_id = ico_ach_ra_id(k);
    out->points = ico_ach_points(k);
    out->title = ui_str((UiStrId)ico_ach_title_str(k));
    out->description = ui_str((UiStrId)ico_ach_desc_str(k));
    out->unlocked = ico_ach_state(k) == ICO_ACH_UNLOCKED;
    out->time = ico_ach_time(k);
    out->play_secs = ico_ach_play_time(k);
    out->from_account = ico_ach_from_account(k);
    return 1;
}

/* the account's unlocks at the set's load: the port's list takes them */
static void account_unlocks(const unsigned *ids, const long long *times, unsigned n)
{
    (void)ico_ach_account_unlocks(ids, times, (int)n);
}

/* RetroAchievements' own text of an achievement, for the port's popup of the
   same row: from the loaded set's list (signed in, the set loaded) */
static int remote_text(unsigned ra_id, char *title, size_t title_n, char *desc, size_t desc_n)
{
    const unsigned n = ico_ra_host_achievement_count();
    IcoRaHostAch a;

    for (unsigned i = 0; i < n; i++) {
        if (ico_ra_host_achievement(i, &a) && a.id == ra_id) {
            snprintf(title, title_n, "%s", a.title);
            snprintf(desc, desc_n, "%s", a.description);
            return 1;
        }
    }
    return 0;
}

/* The account's file's folder (docs/port/RA.md, "The account's file"): the
   user folder beside config.toml, except where that folder is one other
   apps or the Files app can open.  Android: the user folder is the app's
   folder on the shared storage (Android/data/<package>/files), which a USB
   cable reaches and which, up to Android 9, any app with the storage
   permission may read; the account goes in the app's internal files folder
   (Context.getFilesDir()), which only the app can read and which the
   backup rules (res/xml/backup_rules.xml, data_extraction_rules.xml) do
   not name.  iOS: the user folder is Documents, which the Files app shows
   (Info.plist UIFileSharingEnabled); the account goes in a folder of its
   own, retroachievements in SDL's preference folder under Library, which
   the Files app does not show, marked excluded from iCloud and device
   backups (ra_account_apple.m) at every start, so the token never travels
   to another device; when the mark cannot be set the folder is not used
   (nothing is kept, the sign-in lasts the session).  0, or -1 (out ""). */
static int account_dir(char *out, size_t n)
{
#if defined(__ANDROID__)
    const char *p = SDL_GetAndroidInternalStoragePath();

    if (p == NULL || p[0] == '\0' || strlen(p) >= n) {
        out[0] = '\0';
        return -1;
    }
    snprintf(out, n, "%s", p);
    return 0;
#elif defined(ICO_IOS)
    char *p = SDL_GetPrefPath("ico-pc", "ico-pc"); /* made if missing */
    char why[160];
    size_t len;
    int k;

    if (p == NULL) {
        out[0] = '\0';
        return -1;
    }
    len = strlen(p);
    while (len > 1 && p[len - 1] == '/') {
        p[--len] = '\0';
    }
    k = snprintf(out, n, "%s/retroachievements", p);
    SDL_free(p);
    if (k < 0 || (size_t)k >= n || ico_make_dir(out) != 0) {
        out[0] = '\0';
        return -1;
    }
    if (ico_ra_account_no_backup(out, why, sizeof(why)) != 0) {
        fprintf(stderr,
                "ra: the account's folder %s could not be kept out of backups (%s): no account "
                "is kept on this device\n",
                out, why);
        out[0] = '\0';
        return -1;
    }
    fprintf(stderr, "ra: the account's folder %s is kept out of iCloud and device backups\n", out);
    return 0;
#else
    if (ico_host_pref_dir(out, n) != 0) {
        out[0] = '\0';
        return -1;
    }
    return 0;
#endif
}

void ico_ra_host_live_start(void)
{
    IcoRaHostEnv env;
    char dir[1024];

    if (account_dir(dir, sizeof(dir)) != 0) {
        dir[0] = '\0';
    }
#if defined(__ANDROID__)
    /* the network layer's Java class, found here on the main thread's own
       stack before the boot: a sign-in from the Settings page runs in the
       game's Main fiber, where Java refuses calls (net_android.c) */
    if (ico_net_android_prepare() != 0) {
        fprintf(stderr,
                "net: the app's Java side for HTTPS was not found at start: %s; looked for "
                "again when a queue is made on a thread's own stack\n",
                ico_net_android_prepare_why());
    }
#endif
    memset(&env, 0, sizeof(env));
    env.peek = ico_gs_peek;
    env.dir = dir;
    env.version = ICO_VERSION_LABEL;
    env.platform = platform_text();
    env.disc_hash = disc_hash;
    env.notice = notice;
    env.local_count = local_count;
    env.local_row = local_row;
    env.account_unlocks = account_unlocks;
    env.suspended = ico_gs_achievements_suspended;
    ico_ra_host_start(&env);
    ico_ach_set_remote_text(remote_text);
}

int ico_ra_host_state_register(void)
{
    size_t n = 0;
    void *p = ico_ra_host_state_block(&n);

    return ico_state_register(ICO_RA_HOST_STATE_BLOCK, p, n, ICO_STATE_FRESH);
}
