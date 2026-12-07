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
#include "ico_version.h" /* ICO_VERSION_LABEL, generated ("" in a development build) */
#include "ra_hash.h"
#include "ra_host_live.h"
#include "ra_host_port.h"

/* what the start's summary line names (window_host.c summary_platform):
   the User-Agent's system part where ico_os_text has no version to read */
static const char *platform_text(void)
{
#if defined(__ANDROID__)
    return "Android arm64";
#elif defined(ICO_IOS)
    return "iOS arm64";
#elif defined(__APPLE__)
    return "macOS arm64";
#elif defined(_WIN32) && (defined(__aarch64__) || defined(_M_ARM64))
    return "Windows arm64";
#elif defined(_WIN32)
    return "Windows x64";
#elif defined(__aarch64__)
    return "Linux arm64";
#else
    return "Linux x64";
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

/* an unlock: the built-in achievements' popup, its body broken into lines
   the same way */
static int notice(const char *title, const char *body)
{
    char text[UI_POPUP_TEXT];

    ico_ach_popup_wrap(body != NULL ? body : "", text, sizeof(text));
    return ui_popup_push(title != NULL ? title : "", text);
}

void ico_ra_host_live_start(void)
{
    IcoRaHostEnv env;
    char dir[1024];

    if (ico_host_pref_dir(dir, sizeof(dir)) != 0) {
        dir[0] = '\0';
    }
    memset(&env, 0, sizeof(env));
    env.peek = ico_gs_peek;
    env.dir = dir;
    env.version = ICO_VERSION_LABEL;
    env.platform = platform_text();
    env.disc_hash = disc_hash;
    env.notice = notice;
    env.suspended = ico_gs_achievements_suspended;
    ico_ra_host_start(&env);
}

int ico_ra_host_state_register(void)
{
    size_t n = 0;
    void *p = ico_ra_host_state_block(&n);

    return ico_state_register("ra.progress", p, n, ICO_STATE_FRESH);
}
