/*
 * port/platform/host_config.c
 *
 * The executable's folder, ico-pc.ini, SHA-1, the file dialog and the error
 * box (host_config.h). Windows needs user32 (MessageBoxW) and comdlg32
 * (GetOpenFileNameW). Paths are UTF-8 throughout and reach the file system
 * through host_fs.h's wide helpers.
 */
#include "host_config.h"
#include "host_fs.h"
#include "startup_retry.h"
#include <ctype.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif

/* ICO_HOST_FORCE_PORTABLE (the Android build of ico_pc, and
   host_config_portable_test): the user folder is always the executable's
   folder itself, whatever portable= says. On Android that folder is the
   app's files folder (port/platform/android/host_android.h) and the error
   paths show SDL's message box. */
#if defined(__ANDROID__) && defined(ICO_HOST_FORCE_PORTABLE)
#define ICO_HOST_ANDROID 1
#include "android/host_android.h"
#endif
#if defined(ICO_HOST_SDL_PREFPATH) || defined(ICO_IOS)

#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_messagebox.h>

#endif
#ifdef _WIN32

#include <windows.h>
#include <commdlg.h>
#include <direct.h>

#define SEP '\\'
#else

#include <sys/stat.h>
#include <unistd.h>

#define SEP '/'
#endif

static void copy(char *out, size_t size, const char *s)
{
    size_t n = strlen(s);

    if (size == 0) {
        return;
    }
    if (n >= size) {
        n = size - 1;
    }
    memcpy(out, s, n);
    out[n] = '\0';
}

/* --- paths --------------------------------------------------------------- */

int ico_host_exe_dir(char *out, size_t size)
{
#ifdef ICO_IOS
    const char *documents = SDL_GetUserFolder(SDL_FOLDER_DOCUMENTS);
    if (!documents || strlen(documents) >= size || ico_make_dir(documents) != 0) {
        copy(out, size, ".");
        return -1;
    }
    copy(out, size, documents);
    return 0;
#elif defined(ICO_HOST_ANDROID)
    /* no folder of its own: the app's files folder */
    if (ico_android_files_dir(out, size) != 0) {
        copy(out, size, ".");
        return -1;
    }
    return 0;
#else
    char buf[ICO_PATH_MAX];
    char *slash;

#ifdef _WIN32
    {
        wchar_t wbuf[ICO_PATH_MAX];
        DWORD wn = GetModuleFileNameW(NULL, wbuf, (DWORD)(sizeof(wbuf) / sizeof(wbuf[0])));

        if (wn == 0 || wn >= sizeof(wbuf) / sizeof(wbuf[0]) ||
            ico_narrow(wbuf, buf, sizeof(buf)) != 0) {
            copy(out, size, ".");
            return -1;
        }
    }
    slash = strrchr(buf, '\\');
    if (strrchr(buf, '/') > slash) {
        slash = strrchr(buf, '/');
    }
#elif defined(__APPLE__)
    {
        uint32_t n = (uint32_t)sizeof(buf);
        char resolved[ICO_PATH_MAX];

        if (_NSGetExecutablePath(buf, &n) != 0 || realpath(buf, resolved) == NULL) {
            copy(out, size, ".");
            return -1;
        }
        copy(buf, sizeof(buf), resolved);
    }
    slash = strrchr(buf, '/');
#else
    /* inside an AppImage the program runs from the file's read-only mount:
       the program's folder is then the folder of the AppImage file itself
       (host_fs.h ico_appimage_file), so ico-pc.ini, logs/, userdata/, the
       disc image and the texture folders sit beside the file the player
       sees. The link map is still read from the mount (diag_host.c). */
    if (!ico_appimage_file(buf, sizeof(buf), NULL)) {
        long n = (long)readlink("/proc/self/exe", buf, sizeof(buf) - 1);

        if (n <= 0) {
            copy(out, size, ".");
            return -1;
        }
        buf[n] = '\0';
    }
    slash = strrchr(buf, '/');
#endif
    if (slash == NULL) {
        copy(out, size, ".");
        return -1;
    }
    if (slash == buf) {
        slash++; /* the root folder */
    }
    *slash = '\0';
    copy(out, size, buf);
    return 0;
#endif
}

int ico_path_is_absolute(const char *path)
{
    if (path[0] == '/' || path[0] == '\\') {
        return 1;
    }
#ifdef _WIN32
    if (isalpha((unsigned char)path[0]) && path[1] == ':') {
        return 1;
    }
#endif
    return 0;
}

int ico_path_join(char *out, size_t size, const char *dir, const char *name)
{
    size_t n;
    int len;

    if (size == 0) {
        return -1;
    }
    if (ico_path_is_absolute(name) || dir == NULL || dir[0] == '\0') {
        len = snprintf(out, size, "%s", name);
    } else {
        n = strlen(dir);
        if (n > 0 && (dir[n - 1] == '/' || dir[n - 1] == '\\')) {
            len = snprintf(out, size, "%s%s", dir, name);
        } else {
            len = snprintf(out, size, "%s%c%s", dir, SEP, name);
        }
    }
    if (len < 0 || (size_t)len >= size) {
        out[0] = '\0'; /* never a cut-off path that names another file */
        return -1;
    }
    return 0;
}

int ico_file_exists(const char *path)
{
    FILE *f = ico_fopen(path, "rb");

    if (f == NULL) {
        return 0;
    }
    fclose(f);
    return 1;
}

int ico_make_dir(const char *path)
{
    if (ico_mkdir(path) == 0 || errno == EEXIST) {
        return 0;
    }
    return -1;
}

/* --- ico-pc.ini ---------------------------------------------------------- */

/* Splits one line into trimmed key and value; 1 if it is a setting. */
static int split_line(char *line, char **key, char **value)
{
    char *p = line;
    char *eq;
    char *end;

    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    if (*p == '\0' || *p == '#' || *p == ';') {
        return 0;
    }
    eq = strchr(p, '=');
    if (eq == NULL) {
        return 0;
    }
    *key = p;
    end = eq;
    while (end > p && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';
    p = eq + 1;
    while (*p != '\0' && isspace((unsigned char)*p)) {
        p++;
    }
    end = p + strlen(p);
    while (end > p && isspace((unsigned char)end[-1])) {
        end--;
    }
    *end = '\0';
    if (end - p >= 2 && p[0] == '"' && end[-1] == '"') {
        end[-1] = '\0';
        p++;
    }
    *value = p;
    return (*key)[0] != '\0';
}

void ico_ini_parse(IcoIni *ini, const char *text)
{
    const char *p = text;

    memset(ini, 0, sizeof(*ini));
    while (*p != '\0') {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[ICO_PATH_MAX + 128];
        char *key;
        char *value;

        if (len >= sizeof(line)) {
            len = sizeof(line) - 1;
        }
        memcpy(line, p, len);
        line[len] = '\0';
        if (split_line(line, &key, &value) && ini->count < ICO_INI_MAX_KEYS &&
            ico_ini_get(ini, key) == NULL) {
            copy(ini->key[ini->count], sizeof(ini->key[0]), key);
            copy(ini->value[ini->count], sizeof(ini->value[0]), value);
            ini->count++;
        }
        p = eol ? eol + 1 : p + len;
    }
}

static char *read_text(const char *path)
{
    FILE *f = ico_fopen(path, "rb");
    char *text = NULL;
    size_t len = 0;
    size_t cap = 0;
    size_t got;

    if (f == NULL) {
        return NULL;
    }
    do {
        if (cap - len < 1024) {
            char *grown = realloc(text, cap + 16384);

            if (grown == NULL) {
                free(text);
                fclose(f);
                return NULL;
            }
            text = grown;
            cap += 16384;
        }
        got = fread(text + len, 1, cap - len - 1, f);
        len += got;
    } while (got != 0);
    if (ferror(f)) {
        /* a read error mid-file: no text (a caller that rewrites the file
           must not write back a cut copy) */
        free(text);
        fclose(f);
        return NULL;
    }
    fclose(f);
    text[len] = '\0';
    return text;
}

/* dump_every=N: the renderer (port/render, which does not
   link this file) writes every Nth frame it replays as an rd dump into the
   folder dump_dir= names (default: dumps beside the ini; created), for
   rd_replay_tool.  Handed over in the environment, ICO_RD_DUMP_EVERY and
   ICO_RD_DUMP_DIR, which rd_init reads.  dump_interp=1 also
   writes each dumped frame interpolated half way from the one
   before (rd-NNNNN-i50.rddump), handed over as ICO_RD_DUMP_INTERP, which is
   always set with the other two so the ini or config.toml decides.
   dump_from=N dumps no frame numbered below N, handed over as
   ICO_RD_DUMP_FROM (0 when unset). */
static void export_dump_keys(const IcoIni *ini, const char *path)
{
    const char *every = ico_ini_get(ini, "dump_every");
    const char *dir = ico_ini_get(ini, "dump_dir");
    const char *interp = ico_ini_get(ini, "dump_interp");
    const char *from = ico_ini_get(ini, "dump_from");
    const char *interpOn = "0";
    char base[ICO_PATH_MAX], full[ICO_PATH_MAX];
    const char *slash;
    size_t n;

    if (every == NULL || atoi(every) <= 0) {
        return;
    }
    slash = strrchr(path, '/');
#ifdef _WIN32
    if (strrchr(path, '\\') > slash) {
        slash = strrchr(path, '\\');
    }
#endif
    n = slash != NULL ? (size_t)(slash - path) : 1;
    if (n >= sizeof(base)) {
        n = sizeof(base) - 1;
    }
    memcpy(base, slash != NULL ? path : ".", n);
    base[n] = '\0';
    if (ico_path_join(full, sizeof(full), base, dir != NULL ? dir : "dumps") != 0 ||
        ico_make_dir(full) != 0) {
        fprintf(stderr, "ico_pc: dump_dir: no usable folder; no dumps\n");
        return;
    }
    if (interp != NULL && (strcmp(interp, "1") == 0 || strcmp(interp, "true") == 0 ||
                           strcmp(interp, "on") == 0 || strcmp(interp, "yes") == 0)) {
        interpOn = "1";
    }
#ifdef _WIN32
    _putenv_s("ICO_RD_DUMP_EVERY", every);
    _putenv_s("ICO_RD_DUMP_DIR", full);
    _putenv_s("ICO_RD_DUMP_INTERP", interpOn);
    _putenv_s("ICO_RD_DUMP_FROM", from != NULL ? from : "0");
#else
    setenv("ICO_RD_DUMP_EVERY", every, 1);
    setenv("ICO_RD_DUMP_DIR", full, 1);
    setenv("ICO_RD_DUMP_INTERP", interpOn, 1);
    setenv("ICO_RD_DUMP_FROM", from != NULL ? from : "0", 1);
#endif
}

/* audio_dump=PATH and audio=0: handed to port/audio/audio_host.c
   (which ico_platform does not link to here) in the environment, as
   ICO_AUDIO_DUMP (PATH joined to the ini's folder; audio_dump=1 means
   logs/audio.wav there) and ICO_AUDIO. */
static void export_audio_keys(const IcoIni *ini, const char *path)
{
    const char *dump = ico_ini_get(ini, "audio_dump");
    const char *enable = ico_ini_get(ini, "audio");
    char base[ICO_PATH_MAX], full[ICO_PATH_MAX];
    const char *slash = strrchr(path, '/');
    size_t n;

#ifdef _WIN32
    if (strrchr(path, '\\') > slash) {
        slash = strrchr(path, '\\');
    }
#endif
    if (enable != NULL) {
#ifdef _WIN32
        _putenv_s("ICO_AUDIO", enable);
#else
        setenv("ICO_AUDIO", enable, 1);
#endif
    }
    if (dump == NULL || dump[0] == '\0' || strcmp(dump, "0") == 0) {
        return;
    }
    n = slash != NULL ? (size_t)(slash - path) : 1;
    if (n >= sizeof(base)) {
        n = sizeof(base) - 1;
    }
    memcpy(base, slash != NULL ? path : ".", n);
    base[n] = '\0';
    if (strcmp(dump, "1") == 0) {
        char logs[ICO_PATH_MAX];

        if (ico_path_join(logs, sizeof(logs), base, "logs") != 0 || ico_make_dir(logs) != 0 ||
            ico_path_join(full, sizeof(full), logs, "audio.wav") != 0) {
            fprintf(stderr, "ico_pc: audio_dump: cannot use the logs folder; no dump\n");
            return;
        }
    } else if (ico_path_join(full, sizeof(full), base, dump) != 0) {
        fprintf(stderr, "ico_pc: audio_dump: the path is too long; no dump\n");
        return;
    }
#ifdef _WIN32
    _putenv_s("ICO_AUDIO_DUMP", full);
#else
    setenv("ICO_AUDIO_DUMP", full, 1);
#endif
}

static void put_env(const char *name, const char *value)
{
#ifdef _WIN32
    _putenv_s(name, value);
#else
    setenv(name, value, 1);
#endif
}

int ico_ini_load_file(IcoIni *ini, const char *path)
{
    char *text = read_text(path);

    if (text == NULL) {
        memset(ini, 0, sizeof(*ini));
        return -1;
    }
    ico_ini_parse(ini, text);
    free(text);
    return 0;
}

/* config.toml paths and the ini keys they stand for; the ini wins when it has
   the key */
static const struct {
    const char *toml;
    const char *ini;
} ini_map[] = {
    {"paths.iso", "iso"},
    {"paths.saves", "saves"},
    /* the port-1 card folder; empty or absent: no card in port 1 */
    {"paths.saves2", "saves2"},
    /* Android: 1 keeps the first start's copy of the disc image
       (main_host.c); else it is deleted once the game data is ready */
    {"paths.keep_image", "keep_image"},
    {"audio.enabled", "audio"},
    {"dev.ticks", "ticks"},
    {"dev.watchdog", "watchdog"},
    /* the bound for one wait the system holds (the window's event pump):
       seconds, default 600, 0 no limit (diag_host.h, issue 105) */
    {"dev.watchdog_pump", "watchdog_pump"},
    {"dev.trace", "trace"},
    {"dev.dump_every", "dump_every"},
    {"dev.dump_dir", "dump_dir"},
    /* 1: each dump also half way interpolated */
    {"dev.dump_interp", "dump_interp"},
    /* the first frame number dump_every dumps */
    {"dev.dump_from", "dump_from"},
    {"dev.audio_dump", "audio_dump"},
    /* true: the audio rendered on the game's clock, as the dump does
       (port/audio/audio_host.h, the mode) */
    {"dev.audio_sync", "audio_sync"},
    {"dev.pad_script", "pad_script"},
    /* the pad recording, logs/input-<time>.txt (main_host.c:
       default on in the window build, off headless; a path writes there) */
    {"dev.input_record", "input_record"},
    {"dev.verify", "verify"},
    {"dev.headless", "headless"},
    {"dev.fixed_clock", "fixed_clock"},
    /* 1: mount the disc image directly instead of the extracted ico.o2r
       (main_host.c; default 1 headless, 0 in the window build) */
    {"dev.use_iso", "use_iso"},
    /* 1: write config.toml with its defaults when there is none (main_host.c;
       default 1 in the window build, 0 headless, so test runs leave no file) */
    {"dev.write_config", "write_config"},
    /* the stage Main starts in (developer key) */
    {"dev.start_stage", "start_stage"},
    /* one forced stage change: the stage, and the Main tick from which it
       is taken (developer keys; common/src/main.c,
       ico_dev_switch_stage) */
    {"dev.switch_to", "switch_to"},
    {"dev.switch_at", "switch_at"},
    /* Options > Graphics > Apply to each renderer in turn, the window
       build's switch test (port/platform/window_switch.c) */
    {"dev.backend_switch_test", "backend_switch_test"},
    /* Settings > Extras > Credits unlocked whatever the achievements say
       (port/game/credits.c) */
    {"dev.unlock_credits", "unlock_credits"},
    /* test popups from Main tick 100 (port/ui/popup.h) */
    {"dev.popup_test", "popup_test"},
    /* save states at a Main tick, for the headless round trip
       (port/platform/state.h ico_state_dev_set; main_host.c): "<tick>:<slot>",
       "<tick>:<slot>" and "<tick>" */
    {"dev.state_save_at", "state_save_at"},
    {"dev.state_load_at", "state_load_at"},
    {"dev.state_hash_at", "state_hash_at"},
    /* the arena and the game's data and bss written raw at a Main tick
       (state.h ico_state_dev_set_dump; tools/state_region_diff.py): "<tick>" */
    {"dev.state_dump_at", "state_dump_at"},
    /* the renderer backend of the window build: "" (Automatic: Vulkan,
       then Direct3D 12 where linked, then OpenGL; never OpenGL ES),
       "vulkan" (also "vk"), "d3d12", "opengl" (also "gl"), "d3d11" or
       "opengles" (also "gles"; Linux and Android), where the build links it
       (window_host.c, port/rhi/rhi.h rhi_create_backend; the Options >
       Graphics row writes it) */
    {"video.backend", "backend"},
    /* the graphics card by its name, "" automatic (window_host.c
       ico_window_open, port/rhi/rhi.h rhi_set_adapter_wanted; the Options >
       Graphics > Graphics card row writes it) */
    {"video.adapter", "adapter"},
    /* the A/B switches a bug report may ask for (ico_dev_env_value):
       fixed-function blending, the fog's depth path, the GPU loss
       diagnostics */
    {"dev.blend", "blend"},
    {"dev.fog_path", "fog_path"},
    /* GS state as shader data: auto (the default: on where a tile-based
       GPU reads the colour attachment in rasterization order), on, off
       (port/render/rd_uber.c rd__uber_wanted) */
    {"dev.uber", "uber"},
    /* the device profile's flags, one at a time (port/render/rd_profile.c):
       DATE's path, the depth store plan, the folded blur, the UINT views,
       the alpha/blend planner, the frame-size post sprites' plan and their
       destination by local read, the VU planes at a fractional scale */
    {"dev.date_path", "date_path"},
    {"dev.store_plan", "store_plan"},
    {"dev.blur_fold", "blur_fold"},
    {"dev.uint_view", "uint_view"},
    {"dev.alpha_plan", "alpha_plan"},
    {"dev.fx_plan", "fx_plan"},
    {"dev.fx_dst_local", "fx_dst_local"},
    {"dev.vu_planes", "vu_planes"},
    /* false: the shadow count's seven stencil-tested draws instead of its
       one draw reading the stencil (an A/B; port/render/rd_replay.c
       shadowCountOne) */
    {"dev.shadow_one", "shadow_one"},
    /* true: the shadow composites above 1x through the cubic B-spline
       instead of one bilinear tap (an A/B; port/render/rd_fx_plan.c
       rd__sprite_above1x) */
    {"dev.shadow_bspline", "shadow_bspline"},
    /* the Vulkan dynamic depth and blend state: true (the default) as the
       device offers it, depth the depth alone, false neither (every
       pipeline static; port/rhi/vk/vk_device.c) */
    {"dev.dynamic_state", "dynamic_state"},
    /* the bind cache: true (the default), false records every bind and state
       set as given, on every backend (port/rhi/rhi_bind_cache.c) */
    {"dev.bind_cache", "bind_cache"},
    {"dev.gpu_checkpoints", "gpu_checkpoints"},
    {"dev.gpu_robust", "gpu_robust"},
    {"dev.pass_split", "pass_split"},
    {"dev.attachment_read", "attachment_read"},
    /* the render passes as VkRenderPass objects: true on any device, false
       dynamic rendering wherever offered; unset, the Intel driver row
       (port/rhi/rhi_pass_row.h) */
    {"dev.legacy_passes", "legacy_passes"},
    /* the Vulkan VkRenderPass path's subpass read: unset, the device's
       first-start probe decides (port/rhi/rhi_subpass_verdict.h); on forces
       it without the probe, still gated by DATE's self-test; off forces it
       off */
    {"dev.subpass_read", "subpass_read"},
    {"dev.storage_pass_merge", "storage_pass_merge"},
    /* retired: the VU vertex shaders' plain variants only and the override
       of the device table (one module set on every device now); read so a
       file that holds them gets its line (ico_ini_export, retired_dev), not
       exported */
    {"dev.vu_plain_only", "vu_plain_only"},
    {"dev.vu_extended", "vu_extended"},
    /* the VU vertex shaders' set for the draws without the pre-pass: auto
       (the device table's), plain (no card test, no tick cameras) or
       extended (an A/B; port/render/rd_pipeline.c rd__vu_policy_init) */
    {"dev.vu_set", "vu_set"},
    /* true: the menu text through the sheet shader at every scale instead
       of its baked texels at 1x and 2x (an A/B; port/render/rd_core.c
       rd_init, rd_tex.c rd__sheet_baked) */
    {"dev.sheet_shader", "sheet_shader"},
    /* gs: the aura's feedback read of the frame drawn with the GS's own taps
       instead of the box above 1x, a measurement of the box's cost (the
       picture differs; port/render/rd_aura_kernel.c) */
    {"dev.aura_kernel", "aura_kernel"},
    /* auto (the default: on on a tile-based GPU), on or off: the aura's
       feedback read of the frame above 1x in two passes, the same bytes
       (port/render/rd_aura_box.c) */
    {"dev.aura_box", "aura_box"},
    /* auto (the default: on on a tile-based GPU), on or off: a pass on the
       picture whose draws are all flat and placed before it begins loads
       and stores only the tiles they touch, the same picture
       (port/render/rd_pass_area.c) */
    {"dev.pass_area", "pass_area"},
    /* auto (the default: on on a tile-based GPU), on or off each: a
       pending clear carried into the next pass on its target, a clear
       nothing reads not drawn, the depth store of the pass holding its
       last touch dropped, the same picture (port/render/rd_pass_cut.c) */
    {"dev.clear_carry", "clear_carry"},
    {"dev.clear_skip", "clear_skip"},
    {"dev.last_store", "last_store"},
    /* false: the VU vertex pre-pass off, every VU draw the old way (an
       A/B; port/render/rd_replay_vu.c rd__vu_prepass_init); true written
       here: on over the device table's row (issue 123) */
    {"dev.vu_prepass", "vu_prepass"},
    /* false: the VU pre-pass's draws one an entry and stage instead of one a
       batch (an A/B; port/render/rd_replay_vu.c preBatchInit) */
    {"dev.vu_prepass_batch", "vu_prepass_batch"},
    /* auto (the default: stored by the vertex shaders where the device
       can, else by compute dispatches where it can), targets, stores or
       compute: how the VU pre-pass writes its record (an A/B; issue 179;
       port/render/rd_vu_record.c) */
    {"dev.vu_record", "vu_record"},
    /* N: a frame whose pre-pass would record fewer than N vertex and
       triangle slots draws every VU command the old way (0, the default:
       never; port/render/rd_vu_record.c rd__vu_record_skip) */
    {"dev.vu_prepass_min", "vu_prepass_min"},
    /* true: the temporal upscaler's motion vectors drawn (VELOCITY; a
       developer switch, FSR 3.1 turns them on by itself), and -1 or 1: the sign the
       upscaler takes them with (port/render/rd_velocity.c) */
    {"dev.velocity_test", "velocity_test"},
    {"dev.velocity_sign", "velocity_sign"},
    /* true: the upscale point's test: the scene drawn below the display's
       scale and upscaled at the reduction by a plain bilinear pass (a
       developer switch; port/render/rd_upscale.c) */
    {"dev.upscale_test", "upscale_test"},
    /* false: under a temporal upscaler the game's 2D (lists 11-12: the text,
       the save tile, the fades) drawn into the scene and upscaled with it,
       and keep frames upscaled again, as before the display layer (an A/B;
       port/render/rd_layer.c) */
    {"dev.display_layer", "display_layer"},
    /* on: FSR 3.1's context takes the device's fp16, the half-precision
       speed path; off (the default; auto, the old default's word, is the
       same): every pass in full precision (issue 203: thin vertical lines
       from the fp16 maths on a GTX 1660; tools/ffx/patches/0004,
       port/render/rd_fsr3.c) */
    {"dev.fsr3_fp16", "fsr3_fp16"},
    /* true: FSR 3.1 draws its debug view in place of the picture, and
       checks its inputs with its messages in the log (Upscaling = FSR 3.1;
       port/render/rd_fsr3.c) */
    {"dev.upscale_debug_view", "upscale_debug_view"},
    {"dev.upscale_debug_checks", "upscale_debug_checks"},
    /* false: every VU draw one GPU draw instead of consecutive ones with the
       same state merged into one (an A/B; port/render/rd_replay_vu.c
       vuMergeInit) */
    {"dev.vu_merge", "vu_merge"},
    /* false: code 36's cut and kick draws of a batch under their own
       pipelines instead of the kick under the cut's, its pixels unblended,
       so the merge joins them (an A/B; port/render/rd_replay_vu.c
       vuFuseVerdict) */
    {"dev.vu_fuse", "vu_fuse"},
    /* false: the skinned draws' bone-block check off (issue 163: one
       skinned draw every 100 ms drawn again as a probe beside the picture
       and compared with the CPU; on by default only on an Adreno with a
       window; an A/B; port/render/rd_vu_skin_check.c); true: on where it
       is off by default */
    {"dev.vu_skin_check", "vu_skin_check"},
    /* ring: the skinned draws' bones read through the ring (a storage
       buffer) instead of a uniform block, issue 123's ladder step 1; cbuffer
       (absent: the default) the uniform block (port/render/rd_pipeline.c
       rd__vu_policy_init).  The skin check writes it with its mark,
       vu_bones_by (port/platform/window_bones.c, bones_ladder.h) */
    {"dev.vu_bones", "vu_bones"},
    {"dev.vu_bones_by", "vu_bones_by"},
    /* the scene draws' visibility test: frustum (the default: a draw wholly
       off its target or behind the eye is not replayed, the same picture),
       full (the occlusion test too: a list-0 draw wholly behind the depth
       the opaque draws before it wrote, port/render/rd_vis_hiz.c) or off
       (port/render/rd_vis.c) */
    {"dev.cull", "cull"},
    /* what the VU draws of a triangle its region test fails: camera (the
       default: the camera decides; a triangle the PS2 drops is drawn
       clipped when it faces the eye, in every preset) or ps2 (the PS2's
       drops, the side bands beside a wide picture: the A/B and the escape;
       port/render/rd_pipeline.c rd__region_camera) */
    {"dev.region_rule", "region_rule"},
    /* "x,y": the scene's sub-pixel jitter in texels, each -0.5..0.5, on
       every frame (a developer A/B of the temporal upscaler's jitter;
       port/render/rd_jitter.c) */
    {"dev.jitter_test", "jitter_test"},
    /* false: the Vulkan swapchain keeps identity on a surface the system
       shows turned (an Android phone held sideways), the compositor turning
       every image, instead of being made in the surface's own turn with the
       present turning the picture (port/rhi/vk/vk_swapchain.c,
       port/render/rd_prerotate.c) */
    {"dev.prerotate", "prerotate"},
    /* false: a post sprite whose source target holds only its last clear
       reads the target as before instead of being drawn in the clear's
       colour (an A/B; port/render/rd_const_read.c) */
    {"dev.constant_reads", "constant_reads"},
    /* false: the crack filler above 1x off (an A/B), true: on, as the
       device profile has it on every class (port/render/rd_crack_fill.c
       rd__crack_fill_init) */
    {"dev.crack_fill", "crack_fill"},
    /* true: every replay timed pass by pass, logs/ico-pc-passes.csv
       (port/render/rd_perf.c rd__perf_passes_init, window_host.c) */
    {"dev.perf_passes", "perf_passes"},
    /* false: no GPU timestamp inside a render pass (the lists' and the
       effects' times read 0; port/render/rd_perf.c stamp) */
    {"dev.perf_list_stamps", "perf_list_stamps"},
    /* false: every between-tick present rendered, none shown again (an A/B;
       port/render/rd_reshow.c switchOn) */
    {"dev.still_represent", "still_represent"},
    /* true: every between-tick present draws the glow's chain again instead
       of pasting the tick's (an A/B; port/render/rd_glow_hold.c) */
    {"dev.glow_redraw", "glow_redraw"},
    /* false: the glow's mask drawn into WORK2 and read by its reduction (the
       tile-based GPUs' default); true: computed in the reduction (the
       immediate-mode ones'); an A/B either way (port/render/rd_profile.c
       glowFold, rd_glow_fold.c rd__glow_fold_on) */
    {"dev.glow_fold", "glow_fold"},
    /* false: SDL's DirectInput controller scan off (issue 105; window_host.c
       joystick_scan_hints) */
    {"dev.joystick_directinput", "joystick_directinput"},
    /* the FIFO fallback: auto (the default) presents FIFO for the rest of a
       run after 3 presents blocked 200 ms or more in 30 s under mailbox
       with vsync off, off keeps mailbox, fifo presents FIFO from the start
       (port/platform/present_fallback.h, window_host.c present_blocked) */
    {"dev.present_fallback", "present_fallback"},
    /* Android: auto (the default) asks the system to hold the Frame rate
       row's cap as a fixed rate, off never asks (display_rate.h,
       window_display_rate.c window_frame_rate_pin) */
    {"dev.frame_rate_pin", "frame_rate_pin"},
    /* the window's render thread: auto (the default: on with Vulkan and
       Direct3D 12), on, off (the submit and the present on the game thread,
       as before) or sync (on, the game thread waiting for each picture: the
       A/B; port/platform/render_thread.c, frame_mailbox.c fm_mode_choose) */
    {"dev.render_thread", "render_thread"},
    /* false: the render thread submits and presents its pictures itself
       instead of handing them to the submit thread (issue 123's A/B: the
       pictures' queue one shorter; port/render/rd_submit_thread.c
       rd__submit_thread_start) */
    {"dev.submit_thread", "submit_thread"},
    /* false: on Android the render thread and the submit thread are left
       where the system places them instead of kept to the faster cores (a
       diagnostic escape, not a performance switch; port/platform/
       render_thread.c place_init, cpu_place.h) */
    {"dev.big_cores", "big_cores"},
    /* "lazy": no start-up set, the pipelines made as the game needs them
       (issues 93 and 107; written by window_host.c after a start that
       ended while preparing them), "careful" the set under the careful
       policy (small batches on one thread), "full" the set (the default;
       the careful one on a device of the table) */
    {"dev.pipeline_set", "pipeline_set"},
    /* the start-up set's free-memory floor on Android in MB (issue 161;
       diag_host.c memory_floor_stop): auto, the default, by the driver
       (memory_floor.h: 17 % of the device's memory, at most 2048 MB above
       8 GB on Qualcomm's own driver, at most 512 MB above 8 GB on any
       other); 0 off */
    {"dev.pipeline_memory_floor_mb", "pipeline_memory_floor_mb"},
    /* the texture decode pool's worker threads: auto (the default: 2, 1 on
       a machine with 2 hardware threads or fewer), 0 every decode on the
       game thread as before (an A/B), 1 to 4 (port/render/rd_tex_decode.c) */
    {"dev.texture_decode_threads", "texture_decode_threads"},
    /* the disc's reads: thread (the window build's default) on a thread of
       their own, completed at the next vsync as before; sync on the game
       thread (issue 126; port/data/cdvd_host.c reader_choose) */
    {"dev.disc_reader", "disc_reader"},
    /* the disc reader thread's read-ahead in KB: 256 by default, 0 off, at
       most 4096 (port/data/cdvd_host.c reader_choose) */
    {"dev.disc_read_ahead_kb", "disc_read_ahead_kb"},
};

/* the [dev] keys exported as the environment switches the renderer and the
   graphics backends read (docs/port/CONFIG.md): ini key, variable */
static const struct {
    const char *key;
    const char *env;
} dev_env[] = {
    {"blend", "ICO_RD_BLEND"},       /* port/render/rd_dst_read.c rd__dst_init */
    {"uber", "ICO_RD_UBER"},         /* port/render/rd_uber.c rd__uber_wanted: auto, 1, 0 */
    {"fog_path", "ICO_RD_FOG_PATH"}, /* port/render/rd_fog_path.c rd__fog_path_init */
    /* port/render/rd_profile.c rd__profile_init: the profile's flags */
    {"date_path", "ICO_RD_DATE_PATH"},
    {"store_plan", "ICO_RD_STORE_PLAN"},
    {"blur_fold", "ICO_RD_BLUR_FOLD"},
    {"uint_view", "ICO_RD_UINT_VIEW"},
    {"alpha_plan", "ICO_RD_ALPHA_PLAN"},
    {"fx_plan", "ICO_RD_FX_PLAN"},
    {"fx_dst_local", "ICO_RD_FX_DST_LOCAL"},
    {"vu_planes", "ICO_RD_VU_PLANES"},
    {"shadow_one", "ICO_RD_SHADOW_ONE"},
    {"shadow_bspline", "ICO_RD_SHADOW_BSPLINE"},
    /* port/rhi/vk/vk_device.c (the dynamic state): 1 both static, blend the
       blend static, 0 as the device offers */
    {"dynamic_state", "ICO_VK_FAKE_NO_DYNAMIC"},
    {"bind_cache", "ICO_RHI_BIND_CACHE"},          /* port/rhi/rhi_bind_cache.c: 1 (on), 0 */
    {"prerotate", "ICO_VK_PREROTATE"},             /* port/rhi/vk/vk_swapchain.c: 1 (on), 0 */
    {"gpu_checkpoints", "ICO_GPU_CHECKPOINTS"},    /* port/rhi vk_device.c, d3d12_device.c */
    {"gpu_robust", "ICO_GPU_ROBUST"},              /* port/rhi/vk/vk_device.c */
    {"pass_split", "ICO_RD_PASS_SPLIT"},           /* port/render/rd_replay_vu.c passSplit */
    {"attachment_read", "ICO_VK_ATTACHMENT_READ"}, /* port/rhi/vk/vk_device.c */
    /* port/rhi/vk/vk_device.c vkr_pass_row_apply (port/rhi/rhi_pass_row.h):
       1 the render passes as VkRenderPass objects on any device, 0 dynamic
       rendering wherever offered (the Intel driver row off) */
    {"legacy_passes", "ICO_VK_LEGACY_PASSES"},
    /* port/rhi/vk/vk_device.c vkr_subpass_read_decide: 1 the subpass read
       on any VkRenderPass path without its probe, 0 off; unset, the probe's
       verdict */
    {"subpass_read", "ICO_VK_SUBPASS_READ"},
    /* port/render/rd_dst_read.c rd__dst_merge_ok, rd_core.c rd_init */
    {"storage_pass_merge", "ICO_RD_PASS_MERGE"},
    /* port/render/rd_replay_vu.c rd__vu_prepass_init: 0 draws without the
       vertex pre-pass; on (true written in the file) draws with it on a
       device the device table keeps it off (issue 123) */
    {"vu_prepass", "ICO_RD_VU_PREPASS"},
    /* port/render/rd_pipeline.c rd__vu_policy_init: auto, plain or
       extended (the program entries' set) */
    {"vu_set", "ICO_RD_VU_SET"},
    /* port/render/rd_core.c rd_init: 1 draws every menu text page through
       font_sheet_ps (no bake) */
    {"sheet_shader", "ICO_RD_SHEET_SHADER"},
    /* port/render/rd_thread.c rd_set_thread_host: 0 makes the next
       picture's wait for room in the present queue inside its reads (no
       display's wait ahead) */
    {"acquire_ahead", "ICO_RD_ACQUIRE_AHEAD"},
    /* port/render/rd_thread.c rd_set_thread_host: 0 replays Frame rate
       Original's pictures inside the game step, the game thread waiting
       (no hand-over to the render thread) */
    {"original_async", "ICO_RD_ORIGINAL_ASYNC"},
    /* port/render/rd_aura_kernel.c rd__aura_kernel_steps: gs or box */
    {"aura_kernel", "ICO_RD_AURA_KERNEL"},
    /* port/render/rd_aura_box.c rd__aura_box_init: auto, 1 or 0 */
    {"aura_box", "ICO_RD_AURA_BOX"},
    /* port/render/rd_pass_area.c rd__pass_area_init: auto, 1 or 0 */
    {"pass_area", "ICO_RD_PASS_AREA"},
    /* port/render/rd_pass_cut.c rd__pass_cut_init: auto, 1 or 0 each */
    {"clear_carry", "ICO_RD_CLEAR_CARRY"},
    {"clear_skip", "ICO_RD_CLEAR_SKIP"},
    {"last_store", "ICO_RD_LAST_STORE"},
    /* port/render/rd_replay_vu.c preBatchInit: 0 draws the pre-pass one
       draw an entry and stage */
    {"vu_prepass_batch", "ICO_RD_VU_PREPASS_BATCH"},
    /* port/render/rd_vu_record.c rd__vu_record_init: auto, targets, stores or compute */
    {"vu_record", "ICO_RD_VU_RECORD"},
    /* port/render/rd_vu_record.c rd__vu_record_init: a count of record slots */
    {"vu_prepass_min", "ICO_RD_VU_PREPASS_MIN"},
    /* port/render/rd_velocity.c rd__velocity_on: 1 draws the motion
       vectors; rd__velocity_sign: -1 or 1 */
    {"velocity_test", "ICO_RD_VELOCITY"},
    {"velocity_sign", "ICO_RD_VELOCITY_SIGN"},
    /* port/render/rd_upscale.c readSwitch: 1 draws the scene at the display
       scale over 1.5 and upscales it at the reduction */
    {"upscale_test", "ICO_RD_UPSCALE_TEST"},
    /* port/render/rd_layer.c rd__layer_on: 0 draws lists 11-12 into SCENE
       under a temporal upscaler (the path before the display layer) */
    {"display_layer", "ICO_RD_DISPLAY_LAYER"},
    /* tools/ffx/patches/0004 (GetDeviceCapabilitiesVK) and rd_fsr3.c
       rd__fsr3_fp16_dev_on: 1 gives FSR 3.1's context the device's fp16,
       anything else (0, unset) full precision */
    {"fsr3_fp16", "ICO_RD_FSR3_FP16"},
    /* port/render/rd_fsr3.c readDebug: 1 sets FSR 3.1's
       FFX_UPSCALE_FLAG_DRAW_DEBUG_VIEW, and FFX_UPSCALE_ENABLE_DEBUG_CHECKING */
    {"upscale_debug_view", "ICO_RD_UPSCALE_DEBUG_VIEW"},
    {"upscale_debug_checks", "ICO_RD_UPSCALE_DEBUG_CHECKS"},
    /* port/render/rd_replay_vu.c vuMergeInit: 0 draws every VU draw as a
       GPU draw of its own, through the programs' plain builds */
    {"vu_merge", "ICO_RD_VU_MERGE"},
    /* port/render/rd_replay_vu.c vuMergeInit: 0 draws code 36's kicks
       under their own pipeline (no fused pair) */
    {"vu_fuse", "ICO_RD_VU_FUSE"},
    /* port/render/rd_vu_skin_check.c skMode: 0 leaves the skinned draws'
       bone-block check off (1 turns it on on any device, headless too) */
    {"vu_skin_check", "ICO_RD_VU_SKIN_CHECK"},
    /* port/render/rd_pipeline.c rd__vu_policy_init: ring or cbuffer; its
       mark as it is, for the start line (rd_vu_bones.c) */
    {"vu_bones", "ICO_RD_VU_BONES"},
    {"vu_bones_by", "ICO_RD_VU_BONES_BY"},
    /* port/render/rd_vis.c rd__vis_init: off, frustum or full */
    {"cull", "ICO_RD_CULL"},
    /* port/render/rd_pipeline.c rd__region_camera: camera or ps2 */
    {"region_rule", "ICO_RD_REGION_RULE"},
    /* port/render/rd_jitter.c rd__frame_jitter_get: x,y */
    {"jitter_test", "ICO_RD_JITTER_TEST"},
    /* port/render/rd_const_read.c rd__const_reads_on: 0 reads a cleared
       source as before */
    {"constant_reads", "ICO_RD_CONSTANT_READS"},
    /* port/render/rd_crack_fill.c rd__crack_fill_init: 0 leaves the pixels
       no draw covered above 1x to the fog, 1 fills them on a tile-based GPU
       too */
    {"crack_fill", "ICO_RD_CRACK_FILL"},
    /* port/render/rd_perf.c rd__perf_passes_init: 1 times every replay pass
       by pass (the window writes ico-pc-passes.csv) */
    {"perf_passes", "ICO_RD_PERF_PASSES"},
    /* port/render/rd_perf.c rd__perf_passes_init: 0 writes no list or effect
       timestamp (none inside a render pass) */
    {"perf_list_stamps", "ICO_RD_PERF_LIST_STAMPS"},
    /* port/render/rd_reshow.c switchOn: 0 renders every present */
    {"still_represent", "ICO_RD_STILL_REPRESENT"},
    /* port/render/rd_glow_hold.c redrawOn: 1 draws the glow at every present */
    {"glow_redraw", "ICO_RD_GLOW_REDRAW"},
    /* port/render/rd_glow_fold.c rd__glow_fold_on: 0 draws the glow's mask
       into WORK2, 1 computes it in the reduction even without an output */
    {"glow_fold", "ICO_RD_GLOW_FOLD"},
    /* port/platform/window_host.c joystick_scan_hints: 0 sets
       SDL_HINT_JOYSTICK_DIRECTINPUT to 0 before SDL_Init */
    {"joystick_directinput", "ICO_JOYSTICK_DIRECTINPUT"},
    /* port/platform/window_host.c ico_window_open: auto, off or fifo
       (present_fallback.c ico_present_fallback_mode) */
    {"present_fallback", "ICO_PRESENT_FALLBACK"},
    /* port/platform/window_display_rate.c: auto or off (display_rate.h
       display_pin_mode) */
    {"frame_rate_pin", "ICO_FRAME_RATE_PIN"},
    /* port/render/rd_submit_thread.c rd__submit_thread_start: 0 submits and
       presents on the render thread */
    {"submit_thread", "ICO_RD_SUBMIT_THREAD"},
    /* port/platform/window_host.c: "lazy" skips the start-up set,
       "careful" makes it under the careful policy */
    {"pipeline_set", "ICO_PIPELINE_SET"},
    /* port/platform/diag_host.c memory_floor_stop: the floor in MB, 0 off */
    {"pipeline_memory_floor_mb", "ICO_PIPELINE_MEMORY_FLOOR_MB"},
    /* port/audio/audio_host.c ico_audio_host_init: 1 renders the audio on
       the game's clock (the sync path) instead of the device's */
    {"audio_sync", "ICO_AUDIO_SYNC"},
    /* port/render/rd_tex_decode.c choose: auto, or 0..4 worker threads */
    {"texture_decode_threads", "ICO_RD_TEXTURE_DECODE_THREADS"},
    /* port/data/cdvd_host.c reader_choose: thread or sync */
    {"disc_reader", "ICO_DISC_READER"},
    /* port/data/cdvd_host.c reader_choose: KB, 0 off */
    {"disc_read_ahead_kb", "ICO_DISC_READ_AHEAD_KB"},
};

/* [dev] keys a file may hold that nothing reads now: read (ini_map) and
   ignored with one line each (ico_ini_export). vu_plain_only and
   vu_extended chose between the VU vertex shaders' plain and extended
   variants (issue 107); every device compiles one module set now, the
   window writes neither, and a file that holds one (the window wrote
   vu_plain_only = true after two starts that ended inside an extended
   batch) draws as without it. */
static const char *const retired_dev[] = {"vu_plain_only", "vu_extended"};

static int value_is(const char *v, const char *const *words)
{
    for (; *words != NULL; words++) {
        if (strcmp(v, *words) == 0) {
            return 1;
        }
    }
    return 0;
}

const char *ico_dev_env_name(const char *key)
{
    size_t i;

    for (i = 0; key != NULL && i < sizeof(dev_env) / sizeof(dev_env[0]); i++) {
        if (strcmp(dev_env[i].key, key) == 0) {
            return dev_env[i].env;
        }
    }
    return NULL;
}

const char *ico_dev_env_value(const char *key, const char *value)
{
    static const char *const on[] = {"1", "true", "on", "yes", NULL};
    static const char *const off[] = {"0", "false", "off", "no", NULL};
    static const char *const paths[] = {"local", "inplace", "copy", "buffer", NULL};
    static const char *const blends[] = {"fixed", "attachment", "storage", "exact", NULL};
    static const char *const datePaths[] = {"stencil", "snapshot", NULL};
    static const char *const sets[] = {"full", "careful", "lazy", NULL};
    static const char *const fallbacks[] = {"auto", "off", "fifo", NULL};
    static const char *const pins[] = {"auto", "off", NULL};
    static const char *const readers[] = {"thread", "sync", NULL};
    static const char *const vuSets[] = {"auto", "plain", "extended", NULL};
    static const char *const vuRecords[] = {"auto", "targets", "stores", "compute", NULL};
    static const char *const auraKernels[] = {"box", "gs", NULL};
    static const char *const culls[] = {"off", "frustum", "full", NULL};
    static const char *const regionRules[] = {"camera", "ps2", NULL};
    static const char *const vuBones[] = {"ring", "cbuffer", NULL};

    if (key == NULL || value == NULL || ico_dev_env_name(key) == NULL) {
        return NULL;
    }
    if (strcmp(key, "blend") == 0) {
        /* fixed is the default (the fixed-function blend on every device);
           attachment or storage opt into that exact blend, exact (the old
           default's word) into the best exact mode the device has
           (rd_dst_read.c rd__dst_asked_env, rd__dst_init) */
        return value_is(value, blends) ? value : NULL;
    }
    if (strcmp(key, "fog_path") == 0) {
        return value_is(value, paths) ? value : NULL;
    }
    if (strcmp(key, "fsr3_fp16") == 0 && strcmp(value, "auto") == 0) {
        return "0"; /* the old default's word: the default, full precision */
    }
    if (strcmp(key, "uber") == 0 && strcmp(value, "auto") == 0) {
        return "auto"; /* else on/off as 1/0 below (rd_uber.c rd__uber_asked_env) */
    }
    if (strcmp(key, "aura_box") == 0 && strcmp(value, "auto") == 0) {
        return "auto"; /* else on/off as 1/0 below (rd_aura_box.c rd__aura_box_pick) */
    }
    if (strcmp(key, "pass_area") == 0 && strcmp(value, "auto") == 0) {
        return "auto"; /* else on/off as 1/0 below (rd_pass_area.c rd__pass_area_pick) */
    }
    if ((strcmp(key, "clear_carry") == 0 || strcmp(key, "clear_skip") == 0 ||
         strcmp(key, "last_store") == 0) &&
        strcmp(value, "auto") == 0) {
        return "auto"; /* else on/off as 1/0 below (rd_pass_cut.c, pass_area's words) */
    }
    if (strcmp(key, "date_path") == 0) {
        return value_is(value, datePaths) ? value : NULL;
    }
    if (strcmp(key, "uint_view") == 0 && strcmp(value, "work") == 0) {
        return "work"; /* the work buffers' view only; true both, false none */
    }
    if (strcmp(key, "dynamic_state") == 0) {
        /* the variable says what is turned off: true (on) exports 0, false
           1 (depth and blend static), depth "blend" (the blend static) */
        if (strcmp(value, "depth") == 0) {
            return "blend";
        }
        return value_is(value, on) ? "0" : value_is(value, off) ? "1" : NULL;
    }
    if (strcmp(key, "pipeline_set") == 0) {
        return value_is(value, sets) ? value : NULL;
    }
    if (strcmp(key, "vu_set") == 0) {
        /* auto, plain or extended as they are (no boolean form) */
        return value_is(value, vuSets) ? value : NULL;
    }
    if (strcmp(key, "vu_record") == 0) {
        /* auto, targets, stores or compute as they are (no boolean form) */
        return value_is(value, vuRecords) ? value : NULL;
    }
    if (strcmp(key, "vu_prepass_min") == 0) {
        /* a whole count of record slots, 0 (never) to 2^31; false/off/no is 0 */
        char *end = NULL;
        const long n = strtol(value, &end, 10);
        if (end != value && *end == '\0' && n >= 0 && n <= 2147483647L) {
            return value;
        }
        return value_is(value, off) ? "0" : NULL;
    }
    if (strcmp(key, "vu_bones") == 0) {
        /* ring or cbuffer as they are (no boolean form) */
        return value_is(value, vuBones) ? value : NULL;
    }
    if (strcmp(key, "vu_bones_by") == 0) {
        /* the skin check's mark, any words (the start line repeats them) */
        return value[0] != '\0' ? value : NULL;
    }
    if (strcmp(key, "region_rule") == 0) {
        /* camera or ps2 as they are (no boolean form) */
        return value_is(value, regionRules) ? value : NULL;
    }
    if (strcmp(key, "jitter_test") == 0) {
        /* two numbers -0.5..0.5, a comma between, as they are (the renderer
           parses them again: rd_jitter.c rd__frame_jitter_parse) */
        char *end = NULL;
        const double x = strtod(value, &end);
        if (end == value) {
            return NULL;
        }
        while (*end == ' ') {
            end++;
        }
        if (*end != ',') {
            return NULL;
        }
        const char *t = end + 1;
        const double y = strtod(t, &end);
        if (end == t) {
            return NULL;
        }
        while (*end == ' ') {
            end++;
        }
        return *end == '\0' && x >= -0.5 && x <= 0.5 && y >= -0.5 && y <= 0.5 ? value : NULL;
    }
    if (strcmp(key, "cull") == 0) {
        /* off, frustum or full as they are; false/0/no is off, true/1/on/yes
           the default, frustum */
        if (value_is(value, culls)) {
            return value;
        }
        return value_is(value, off) ? "off" : value_is(value, on) ? "frustum" : NULL;
    }
    if (strcmp(key, "aura_kernel") == 0) {
        /* box (the default) or gs as they are */
        return value_is(value, auraKernels) ? value : NULL;
    }
    if (strcmp(key, "present_fallback") == 0) {
        /* auto, off or fifo as they are; false/0/no is off */
        if (value_is(value, fallbacks)) {
            return value;
        }
        return value_is(value, off) ? "off" : NULL;
    }
    if (strcmp(key, "frame_rate_pin") == 0) {
        /* auto or off as they are; false/0/no is off */
        if (value_is(value, pins)) {
            return value;
        }
        return value_is(value, off) ? "off" : NULL;
    }
    if (strcmp(key, "disc_reader") == 0) {
        /* thread or sync as they are; false/0/no/off is sync */
        if (value_is(value, readers)) {
            return value;
        }
        return value_is(value, off) ? "sync" : NULL;
    }
    if (strcmp(key, "disc_read_ahead_kb") == 0) {
        /* whole KB 0 (off) to 4096; false/off/no is 0 */
        char *end = NULL;
        const long n = strtol(value, &end, 10);
        if (end != value && *end == '\0' && n >= 0 && n <= 4096) {
            return value;
        }
        return value_is(value, off) ? "0" : NULL;
    }
    if (strcmp(key, "pipeline_memory_floor_mb") == 0) {
        /* auto, or whole MB 0 (off) to 1048576 (memory_floor.h
           ico_memory_floor_setting reads it) */
        char *end = NULL;
        const long n = strtol(value, &end, 10);
        if (strcmp(value, "auto") == 0 ||
            (end != value && *end == '\0' && n >= 0 && n <= 1048576L)) {
            return value;
        }
        return value_is(value, off) ? "0" : NULL;
    }
    if (strcmp(key, "texture_decode_threads") == 0) {
        /* auto, 0 (off: the game thread decodes) to 4 worker threads */
        if (strcmp(value, "auto") == 0 || (value[0] >= '0' && value[0] <= '4' && !value[1])) {
            return value;
        }
        return value_is(value, off) ? "0" : NULL;
    }
    if (strcmp(key, "velocity_sign") == 0) {
        /* 1 (current to previous, the default) or -1 as they are */
        return strcmp(value, "1") == 0 || strcmp(value, "-1") == 0 ? value : NULL;
    }
    if (strcmp(key, "vu_prepass") == 0) {
        /* written in the file (the default, true, is never written): true
           exports "on", which also passes the device table's no-pre-pass
           row (rd_replay_vu.c rd__vu_prepass_init, the row
           adreno-740-qualcomm's VU_PREPASS_OFF, issue 123); false "0" */
        return value_is(value, on) ? "on" : value_is(value, off) ? "0" : NULL;
    }
    if (strcmp(key, "pass_split") == 0) {
        /* a count of VU draws, 1..65536; 0 or off: none */
        char *end = NULL;
        const long n = strtol(value, &end, 10);
        if (end != value && *end == '\0' && n >= 0 && n <= 65536) {
            return value;
        }
        return value_is(value, off) ? "0" : NULL;
    }
    return value_is(value, on) ? "1" : value_is(value, off) ? "0" : NULL;
}

const char *ico_dev_env_export_value(const char *key, const char *value, const char *retry)
{
    /* a run started again after the graphics card stopped responding, or
       after a driver crash in a pipeline that read the screen for the exact
       blend, draws with the fixed-function blend (startup_retry.h, the loss
       steps and fixedblend); the step is not taken against a player's
       blend= other than fixed (attachment, storage), so this never
       overrides a choice */
    if (key != NULL && strcmp(key, "blend") == 0 && startup_retry_value_draws_fixed(retry)) {
        return "fixed";
    }
    /* ... and a run at the crash order's noprepass step or after it, or at
       any loss step, draws without the VU vertex pre-pass (startup_retry.h
       startup_retry_value_no_prepass): its pictures are the same */
    if (key != NULL && strcmp(key, "vu_prepass") == 0 && startup_retry_value_no_prepass(retry)) {
        return "0";
    }
    /* ... and a run at the crash order's targets step or the loss order's
       losstargets draws the pre-pass's record into render targets
       (startup_retry.h startup_retry_value_targets): the same pictures */
    if (key != NULL && strcmp(key, "vu_record") == 0 && startup_retry_value_targets(retry)) {
        return "targets";
    }
    /* ... and the loss order's robust step draws with robust access on
       (startup_retry.h startup_retry_value_robust) */
    if (key != NULL && strcmp(key, "gpu_robust") == 0 && startup_retry_value_robust(retry)) {
        return "1";
    }
    return ico_dev_env_value(key, value);
}

const char *ico_config_ini_key(const char *toml_path)
{
    size_t i;

    for (i = 0; i < sizeof(ini_map) / sizeof(ini_map[0]); i++) {
        if (strcmp(ini_map[i].toml, toml_path) == 0) {
            return ini_map[i].ini;
        }
    }
    return NULL;
}

static void ini_add(IcoIni *ini, const char *key, const char *value)
{
    if (ini->count < ICO_INI_MAX_KEYS && ico_ini_get(ini, key) == NULL) {
        copy(ini->key[ini->count], sizeof(ini->key[0]), key);
        copy(ini->value[ini->count], sizeof(ini->value[0]), value);
        ini->count++;
    }
}

int ico_host_fixed_clock(const IcoIni *ini)
{
    const char *v = ico_ini_get(ini, "fixed_clock");

    if (v != NULL && v[0] != '\0') {
        return strcmp(v, "1") == 0 || strcmp(v, "true") == 0;
    }
#ifdef ICO_HEADLESS
    return 1;
#else
    v = ico_ini_get(ini, "headless");
    if (v != NULL && (strcmp(v, "1") == 0 || strcmp(v, "true") == 0)) {
        return 1;
    }
    v = ico_ini_get(ini, "trace");
    return v != NULL && v[0] != '\0' && strcmp(v, "0") != 0 && strcmp(v, "none") != 0 &&
           strcmp(v, "false") != 0;
#endif
}

/* the executable's own ini over config.toml: the file's keys, the missing
   ones filled from the toml (ini > toml). No environment, no folders. */
int ico_ini_load_layered(IcoIni *ini, const char *path)
{
    char own[ICO_PATH_MAX];
    int r = ico_ini_load_file(ini, path);

    ico_host_ini_path(own, sizeof(own));
    if (strcmp(own, path) == 0) {
        char dir[ICO_PATH_MAX], toml_path[ICO_PATH_MAX];
        IcoToml *t = NULL;
        size_t i;

        /* before the first look at the user folder: portable= says where it is */
        ico_host_set_portable(ico_host_portable_value(ico_ini_get(ini, "portable")));
        ico_host_pref_dir(dir, sizeof(dir));
        if (ico_path_join(toml_path, sizeof(toml_path), dir, "config.toml") == 0) {
            t = ico_toml_load(toml_path);
        }
        for (i = 0; t != NULL && i < sizeof(ini_map) / sizeof(ini_map[0]); i++) {
            const char *v = ico_toml_get(t, ini_map[i].toml);

            if (v != NULL && v[0] != '\0') {
                ini_add(ini, ini_map[i].ini,
                        strcmp(v, "true") == 0    ? "1"
                        : strcmp(v, "false") == 0 ? "0"
                                                  : v);
            }
        }
        ico_toml_free(t);
    }
    return r;
}

/* The keys other libraries read from the environment, and the folders they
   write into (dumps, logs); once, at start-up (main_host.c), and for the
   executable's own ini only. */
void ico_ini_export(const IcoIni *ini, const char *path, int r)
{
    char own[ICO_PATH_MAX], dir[ICO_PATH_MAX], toml_path[ICO_PATH_MAX];

    ico_host_ini_path(own, sizeof(own));
    if (strcmp(own, path) == 0) {
        IcoToml *t = NULL;

        ico_host_pref_dir(dir, sizeof(dir));
        if (ico_path_join(toml_path, sizeof(toml_path), dir, "config.toml") == 0) {
            t = ico_toml_load(toml_path);
        }
        /* the audio host's gains and device (port/audio/audio_host.h) */
        if (t != NULL && ico_toml_get(t, "audio.volume") != NULL) {
            put_env("ICO_AUDIO_VOLUME", ico_toml_get(t, "audio.volume"));
        }
        if (t != NULL && ico_toml_get(t, "audio.music") != NULL) {
            put_env("ICO_AUDIO_MUSIC", ico_toml_get(t, "audio.music"));
        }
        if (t != NULL && ico_toml_get(t, "audio.effects") != NULL) {
            put_env("ICO_AUDIO_EFFECTS", ico_toml_get(t, "audio.effects"));
        }
        /* Voice volume: a file from before the row (no voice key) gives it
           the file's Effects volume, which those sounds followed until then;
           the file is not written for it */
        if (t != NULL &&
            (ico_toml_get(t, "audio.voice") != NULL || ico_toml_get(t, "audio.effects") != NULL)) {
            put_env("ICO_AUDIO_VOICE", ico_toml_get(t, "audio.voice") != NULL
                                           ? ico_toml_get(t, "audio.voice")
                                           : ico_toml_get(t, "audio.effects"));
        }
        if (t != NULL && ico_toml_get(t, "audio.device") != NULL) {
            put_env("ICO_AUDIO_DEVICE", ico_toml_get(t, "audio.device"));
        }
        /* [dev] keys the game itself wrote after a start that ended while it
           prepared the graphics (window_host.c): an old fallback still in
           force shows in the log */
        {
            /* and issue 123's ladder: the bones through the ring, TU_DEBUG
               on a Turnip package, each with the skin check's mark */
            static const char *const kept[] = {
                "dev.pipeline_set", "dev.vu_prepass",  "dev.gpu_robust",   "dev.pipeline_skip",
                "dev.vu_bones",     "dev.vu_bones_by", "dev.turnip_debug", "dev.turnip_debug_by"};
            char line[768] = "";
            size_t i;

            for (i = 0; t != NULL && i < sizeof(kept) / sizeof(kept[0]); i++) {
                const char *v = ico_toml_get(t, kept[i]);

                if (v != NULL && v[0] != '\0') {
                    const size_t len = strlen(line);

                    snprintf(line + len, sizeof(line) - len, "%s%s = %s", len ? ", " : "",
                             kept[i] + 4, v);
                }
            }
            if (line[0] != '\0') {
                fprintf(stderr, "ico_pc: [dev] keys kept from an earlier start: %s\n", line);
            }
        }
        ico_toml_free(t);
        put_env("ICO_FIXED_CLOCK", ico_host_fixed_clock(ini) ? "1" : "0");
    }
    if (r == 0 || ini->count > 0) {
        export_dump_keys(ini, path);
        export_audio_keys(ini, path);
        /* start_stage=N (developer key): the stage Main starts in instead
           of stage 1, through debug_TryToGetStartStage (common/src/debug.c),
           which reads ICO_START_STAGE */
        if (ico_ini_get(ini, "start_stage") != NULL) {
            put_env("ICO_START_STAGE", ico_ini_get(ini, "start_stage"));
        }
        /* switch_to=N, switch_at=T (developer keys): one
           forced stage change to N from Main tick T, through an exit of the
           current stage (common/src/main.c, ico_dev_switch_stage, which
           reads ICO_SWITCH_TO and ICO_SWITCH_AT) */
        if (ico_ini_get(ini, "switch_to") != NULL) {
            put_env("ICO_SWITCH_TO", ico_ini_get(ini, "switch_to"));
        }
        if (ico_ini_get(ini, "switch_at") != NULL) {
            put_env("ICO_SWITCH_AT", ico_ini_get(ini, "switch_at"));
        }
        /* popup_test=true (developer key): port/ui/ui_host.c
           queues a test popup at Main tick 100 and every 150 ticks after;
           it reads ICO_UI_POPUP_TEST (1, true, on, yes) */
        if (ico_ini_get(ini, "popup_test") != NULL) {
            put_env("ICO_UI_POPUP_TEST", ico_ini_get(ini, "popup_test"));
        }
        /* blend=, fog_path=, gpu_checkpoints=, gpu_robust= (the A/B
           switches a bug report asks for: a double-clicked program has no
           environment of its own to set them in) */
        {
            size_t i;

            for (i = 0; i < sizeof(retired_dev) / sizeof(retired_dev[0]); i++) {
                const char *v = ico_ini_get(ini, retired_dev[i]);

                if (v != NULL && v[0] != '\0') {
                    fprintf(stderr,
                            "ico_pc: [dev] %s = %s is not used (every device compiles one set "
                            "of 3D shaders); ignored\n",
                            retired_dev[i], v);
                }
            }

            for (i = 0; i < sizeof(dev_env) / sizeof(dev_env[0]); i++) {
                const char *v = ico_dev_env_value(dev_env[i].key, ico_ini_get(ini, dev_env[i].key));

                if (v != NULL) {
                    put_env(dev_env[i].env, v);
                }
            }
        }
    }
    /* a run started again after the graphics card stopped responding or
       at the fixedblend crash step (ICO_STARTUP_RETRY, startup_retry.h)
       draws with the fixed-function
       blend: ICO_RD_BLEND=fixed over the ini's blend= and the environment,
       with or without an ini (ico_dev_env_export_value); and one at a step
       that draws without the VU vertex pre-pass gets ICO_RD_VU_PREPASS=0,
       one at the loss order's robust step ICO_GPU_ROBUST=1 */
    {
        const char *v = ico_dev_env_export_value("blend", NULL, getenv(STARTUP_RETRY_ENV));

        if (v != NULL) {
            put_env("ICO_RD_BLEND", v);
        }
        /* ICO_RD_VU_PREPASS=0 at the steps that draw without the pre-pass */
        v = ico_dev_env_export_value("vu_prepass", NULL, getenv(STARTUP_RETRY_ENV));
        if (v != NULL) {
            put_env("ICO_RD_VU_PREPASS", v);
        }
        /* ICO_RD_VU_RECORD=targets at the targets and losstargets steps */
        v = ico_dev_env_export_value("vu_record", NULL, getenv(STARTUP_RETRY_ENV));
        if (v != NULL) {
            put_env("ICO_RD_VU_RECORD", v);
        }
        /* ICO_GPU_ROBUST=1 at the loss order's robust step */
        v = ico_dev_env_export_value("gpu_robust", NULL, getenv(STARTUP_RETRY_ENV));
        if (v != NULL) {
            put_env("ICO_GPU_ROBUST", v);
        }
    }
}

int ico_ini_load(IcoIni *ini, const char *path)
{
    int r = ico_ini_load_layered(ini, path);

    ico_ini_export(ini, path, r);
    return r;
}

const char *ico_ini_get(const IcoIni *ini, const char *key)
{
    int i;

    for (i = 0; i < ini->count; i++) {
        if (strcmp(ini->key[i], key) == 0) {
            return ini->value[i];
        }
    }
    return NULL;
}

/* The ini rewritten into <path>.tmp, then moved over it, so a failed or
   interrupted write leaves the old file whole. */
int ico_ini_store(const char *path, const char *key, const char *value)
{
    char *text = read_text(path);
    const char *p = text ? text : "";
    char tmp[ICO_PATH_MAX + 8];
    FILE *f;
    int done = 0;
    int ok;

    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = ico_fopen(tmp, "wb");
    if (f == NULL) {
        free(text);
        return -1;
    }
    while (*p != '\0') {
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        char line[ICO_PATH_MAX + 128];
        char *k;
        char *v;
        int replace = 0;

        if (len < sizeof(line)) {
            memcpy(line, p, len);
            line[len] = '\0';
            replace = !done && split_line(line, &k, &v) && strcmp(k, key) == 0;
        }
        if (replace) {
            fprintf(f, "%s=%s\r\n", key, value);
            done = 1;
        } else {
            fwrite(p, 1, len, f);
            fputc('\n', f);
        }
        p = eol ? eol + 1 : p + len;
    }
    if (!done) {
        fprintf(f, "%s=%s\r\n", key, value);
    }
    free(text);
    ok = ico_fsync(f) == 0 && !ferror(f); /* on the disk before the move */
    ok = fclose(f) == 0 && ok;
    if (!ok || ico_rename_replace(tmp, path) != 0) {
        ico_remove(tmp);
        return -1;
    }
    return 0;
}

/* --- SHA-1 (FIPS 180-4) -------------------------------------------------- */

#define ROL(x, n) (((x) << (n)) | ((x) >> (32 - (n))))

static void sha1_block(IcoSha1 *s, const unsigned char *b)
{
    unsigned int w[80];
    unsigned int a, bb, c, d, e, t;
    int i;

    for (i = 0; i < 16; i++) {
        w[i] = (unsigned int)b[4 * i] << 24 | (unsigned int)b[4 * i + 1] << 16 |
               (unsigned int)b[4 * i + 2] << 8 | b[4 * i + 3];
    }
    for (i = 16; i < 80; i++) {
        t = w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16];
        w[i] = ROL(t, 1);
    }
    a = s->h[0];
    bb = s->h[1];
    c = s->h[2];
    d = s->h[3];
    e = s->h[4];
    for (i = 0; i < 80; i++) {
        unsigned int f;
        unsigned int k;

        if (i < 20) {
            f = (bb & c) | (~bb & d);
            k = 0x5A827999u;
        } else if (i < 40) {
            f = bb ^ c ^ d;
            k = 0x6ED9EBA1u;
        } else if (i < 60) {
            f = (bb & c) | (bb & d) | (c & d);
            k = 0x8F1BBCDCu;
        } else {
            f = bb ^ c ^ d;
            k = 0xCA62C1D6u;
        }
        t = ROL(a, 5) + f + e + k + w[i];
        e = d;
        d = c;
        c = ROL(bb, 30);
        bb = a;
        a = t;
    }
    s->h[0] += a;
    s->h[1] += bb;
    s->h[2] += c;
    s->h[3] += d;
    s->h[4] += e;
}

void ico_sha1_init(IcoSha1 *s)
{
    s->h[0] = 0x67452301u;
    s->h[1] = 0xEFCDAB89u;
    s->h[2] = 0x98BADCFEu;
    s->h[3] = 0x10325476u;
    s->h[4] = 0xC3D2E1F0u;
    s->length = 0;
    s->used = 0;
}

void ico_sha1_update(IcoSha1 *s, const void *data, size_t n)
{
    const unsigned char *p = data;

    s->length += n;
    if (s->used != 0) {
        size_t take = 64 - s->used < n ? 64 - s->used : n;

        memcpy(s->block + s->used, p, take);
        s->used += (unsigned int)take;
        p += take;
        n -= take;
        if (s->used < 64) {
            return;
        }
        sha1_block(s, s->block);
        s->used = 0;
    }
    while (n >= 64) {
        sha1_block(s, p);
        p += 64;
        n -= 64;
    }
    memcpy(s->block, p, n);
    s->used = (unsigned int)n;
}

void ico_sha1_final(IcoSha1 *s, unsigned char digest[20])
{
    unsigned long long bits = s->length * 8;
    unsigned char pad[72];
    size_t padlen = (s->used < 56 ? 56 : 120) - s->used;
    int i;

    memset(pad, 0, sizeof(pad));
    pad[0] = 0x80;
    for (i = 0; i < 8; i++) {
        pad[padlen + i] = (unsigned char)(bits >> (56 - 8 * i));
    }
    ico_sha1_update(s, pad, padlen + 8);
    for (i = 0; i < 20; i++) {
        digest[i] = (unsigned char)(s->h[i / 4] >> (24 - 8 * (i % 4)));
    }
}

int ico_sha1_file(const char *path, char hex[41], unsigned long long *bytes)
{
    enum { CHUNK = 1 << 20 };

    FILE *f = ico_fopen(path, "rb");
    unsigned char *buf;
    unsigned char digest[20];
    IcoSha1 s;
    size_t got;
    int i;

    if (f == NULL) {
        return -1;
    }
    buf = malloc(CHUNK);
    if (buf == NULL) {
        fclose(f);
        return -1;
    }
    ico_sha1_init(&s);
    while ((got = fread(buf, 1, CHUNK, f)) != 0) {
        ico_sha1_update(&s, buf, got);
    }
    i = ferror(f);
    fclose(f);
    free(buf);
    if (i) {
        return -1;
    }
    *bytes = s.length;
    ico_sha1_final(&s, digest);
    for (i = 0; i < 20; i++) {
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    }
    return 0;
}

/* --- output ------------------------------------------------------------- */

#ifndef _WIN32

static int console_fd = -1; /* the original stderr, kept for fatal errors */

#endif

static int redirect_output(const char *log_path, int keep);

int ico_host_redirect_output(const char *log_path)
{
    return redirect_output(log_path, 0);
}

int ico_host_redirect_output_keep(const char *log_path)
{
    return redirect_output(log_path, 1);
}

static int redirect_output(const char *log_path, int keep)
{
    FILE *probe = ico_fopen(log_path, keep ? "a" : "w");

    if (probe == NULL) {
        return -1;
    }
    fclose(probe);
    fflush(stdout);
    fflush(stderr);
#ifndef _WIN32
    if (console_fd < 0) {
        console_fd = dup(2);
    }
#endif
#ifdef ICO_HOST_ANDROID
    /* the file and logcat (the streams' fds go to the mirror's pipe) */
    if (ico_android_log_mirror_start(log_path) == 0) {
        return 0;
    }
#endif
    /* the probe emptied the file (unless keep); both streams append, so neither overwrites
       the other's lines (unbuffered on POSIX, so they interleave in order;
       on Windows each is flushed whole, below) */
#ifdef _WIN32
    {
        wchar_t *wp = ico_widen(log_path);
        int bad = wp == NULL || _wfreopen(wp, L"a", stdout) == NULL ||
                  _wfreopen(wp, L"a", stderr) == NULL;

        free(wp);
        if (bad) {
            return -1;
        }
    }
#else
    if (freopen(log_path, "a", stdout) == NULL) {
        return -1;
    }
    if (freopen(log_path, "a", stderr) == NULL) {
        return -1;
    }
#endif
#ifdef _WIN32
    /* Fully buffered, flushed by the host loop once a vsync
       (ico_host_log_flush) and by the fatal paths (diag_host.c).  msvcrt
       has no line buffering and writes an unbuffered stream one character
       per OS call, each after a seek to the end (append mode): a player's
       10 s window lines (about 1 KB) took 225 ms on a network drive and
       stalled the pacer every block. */
    setvbuf(stdout, NULL, _IOFBF, 16 * 1024);
    setvbuf(stderr, NULL, _IOFBF, 64 * 1024);
#else
    /* glibc formats each call before its one write */
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
#endif
    return 0;
}

void ico_host_log_flush(void)
{
    fflush(stdout);
    fflush(stderr);
}

void ico_host_log_flush_all(void)
{
    ico_host_log_flush();
#ifdef ICO_HOST_ANDROID
    ico_android_log_mirror_flush();
#endif
}

#ifdef ICO_HOST_ANDROID

/* the log written out before the process ends without exit() */
static void flush_all(void)
{
    fflush(stdout);
    fflush(stderr);
    ico_android_log_mirror_flush();
}

#endif

/* --- the dialog and the error box --------------------------------------- */

int ico_host_pick_iso(const char *title, char *out, size_t size)
{
#ifdef _WIN32
    OPENFILENAMEW ofn;
    wchar_t path[ICO_PATH_MAX] = L"";
    char utf8[ICO_PATH_MAX];
    wchar_t *wtitle = title != NULL ? ico_widen(title) : NULL;
    BOOL chosen;

    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.lpstrFilter =
        L"ICO disc image (*.iso, *.chd, *.bin, *.cue)\0*.iso;*.chd;*.bin;*.cue\0All files\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = (DWORD)(sizeof(path) / sizeof(path[0]));
    /* no disc names here: this file is built without the discs table
       (port/data/discs.c) in several test programs */
    ofn.lpstrTitle =
        wtitle != NULL ? wtitle : L"Choose your ICO disc image (one of the supported discs)";
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    chosen = GetOpenFileNameW(&ofn);
    free(wtitle);
    if (!chosen || ico_narrow(path, utf8, sizeof(utf8)) != 0) {
        return -1;
    }
    copy(out, size, utf8);
    return 0;
#else
    (void)title;
    (void)out;
    (void)size;
    return -1;
#endif
}

int ico_host_attach_console(void)
{
#ifdef _WIN32
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);

    if (err != NULL && err != INVALID_HANDLE_VALUE) {
        return 1; /* a console program, or redirected by the parent */
    }
    if (!AttachConsole(ATTACH_PARENT_PROCESS)) {
        return 0;
    }
    if (freopen("CONOUT$", "w", stdout) == NULL || freopen("CONOUT$", "w", stderr) == NULL) {
        return 0;
    }
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    return 1;
#else
    return 1;
#endif
}

void ico_host_message_box(const char *text, int error)
{
#if defined(ICO_HOST_ANDROID)
    flush_all();
    ico_android_message_box(text, error);
#elif defined(ICO_IOS)
    SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, "ICO", text,
                             NULL);
#elif defined(_WIN32)
    wchar_t *w = ico_widen(text);

    if (w != NULL) {
        MessageBoxW(NULL, w, L"ICO PC", MB_OK | (error ? MB_ICONERROR : MB_ICONINFORMATION));
        free(w);
    } else {
        MessageBoxA(NULL, text, "ICO PC", MB_OK | (error ? MB_ICONERROR : MB_ICONINFORMATION));
    }
#else
    /* Linux and macOS: the line (the log, or the terminal), then SDL's box
       in the window build (callable before SDL_Init and without a window;
       with no display it fails and the line is all there is). The headless
       build has no SDL here: the line only. */
    fprintf(stderr, "%s\n", text);
    fflush(stderr);
#ifdef ICO_HOST_SDL_PREFPATH
    SDL_ShowSimpleMessageBox(error ? SDL_MESSAGEBOX_ERROR : SDL_MESSAGEBOX_INFORMATION, "ICO PC",
                             text, NULL);
#else
    (void)error;
#endif
#endif
}

void (*ico_host_exit_known_hook)(const char *why);

void ico_host_fatal(const char *log_path, const char *fmt, ...)
{
    char msg[2048];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(msg, sizeof(msg), fmt, ap);
    va_end(ap);
    fprintf(stderr, "ico_pc: error: %s\n", msg);
    fflush(stderr);
    fflush(stdout);
    if (ico_host_exit_known_hook != NULL) {
        ico_host_exit_known_hook("the fatal error box"); /* not a silent exit (end_watch.h) */
    }
#if defined(ICO_HOST_ANDROID)
    /* the box, the log written out, then _exit: the next start is a fresh
       process (exit()'s handlers would run on this thread while SDL's Java
       side still holds the activity) */
    {
        char box[3072];

        snprintf(box, sizeof(box), "%s\n\nLog: %s", msg, log_path ? log_path : "(none)");
        ico_host_message_box(box, 1);
    }
    flush_all();
    _exit(1);
#elif defined(_WIN32) || defined(ICO_IOS)
    {
        char box[3072];

        snprintf(box, sizeof(box), "%s\n\nLog: %s", msg, log_path ? log_path : "(none)");
        ico_host_message_box(box, 1);
    }
#else
    /* Linux and macOS: the line on the terminal the game was started from
       (when there is one), then the box (ico_host_message_box: the window
       build only) */
    if (console_fd >= 0) {
        char line[2304];
        int n = snprintf(line, sizeof(line), "ico_pc: error: %s (log: %s)\n", msg,
                         log_path ? log_path : "none");

        if (n > 0 && write(console_fd, line,
                           (size_t)(n < (int)sizeof(line) ? n : (int)sizeof(line) - 1)) < 0) {
            /* nowhere left to report it */
        }
    }
#ifdef ICO_HOST_SDL_PREFPATH
    {
        char box[3072];

        snprintf(box, sizeof(box), "%s\n\nLog: %s", msg, log_path ? log_path : "(none)");
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "ICO PC", box, NULL);
    }
#endif
#endif
    exit(1);
}

void ico_host_console_text(const char *text)
{
#ifdef _WIN32
    (void)text;
#else
    const int fd = console_fd >= 0 ? console_fd : 2;
    size_t n = text != NULL ? strlen(text) : 0;

    while (n > 0) {
        const ssize_t w = write(fd, text, n);

        if (w <= 0) {
            break; /* nowhere left to say it */
        }
        text += w;
        n -= (size_t)w;
    }
#endif
}

/* --- config.toml: a small TOML subset ------------------------------------ */

typedef struct IcoTomlEntry {
    char *path;  /* "section.key", or "key" before any section */
    char *value; /* the text, a quoted string without its quotes */
    int raw;     /* 1: written bare (bool, number, array); 0: a quoted string */
} IcoTomlEntry;

struct IcoToml {
    IcoTomlEntry *entry;
    int count;
    int cap;
};

static char *dup_range(const char *s, size_t n)
{
    char *p = malloc(n + 1);

    if (p != NULL) {
        memcpy(p, s, n);
        p[n] = '\0';
    }
    return p;
}

static int toml_find(const IcoToml *t, const char *path)
{
    int i;

    for (i = 0; i < t->count; i++) {
        if (strcmp(t->entry[i].path, path) == 0) {
            return i;
        }
    }
    return -1;
}

/* Takes ownership of path and value. */
static int toml_put(IcoToml *t, char *path, char *value, int raw)
{
    int i = toml_find(t, path);

    if (i >= 0) { /* the later line wins */
        free(t->entry[i].value);
        free(path);
        t->entry[i].value = value;
        t->entry[i].raw = raw;
        return 0;
    }
    if (t->count == t->cap) {
        int cap = t->cap != 0 ? t->cap * 2 : 32;
        IcoTomlEntry *grown = realloc(t->entry, (size_t)cap * sizeof(*grown));

        if (grown == NULL) {
            free(path);
            free(value);
            return -1;
        }
        t->entry = grown;
        t->cap = cap;
    }
    t->entry[t->count].path = path;
    t->entry[t->count].value = value;
    t->entry[t->count].raw = raw;
    t->count++;
    return 0;
}

/* A value's text: a "..." or '...' string loses its quotes (and "\\" and
   "\"" are unescaped; *raw is 0), else a trailing # comment and blanks are
   dropped; an array (one line, [a, "b"]) stays as written, brackets
   included (*raw is 1). */
static char *toml_value(const char *s, int *raw)
{
    size_t n = strlen(s);
    char *out;
    size_t i, o = 0;
    char q;

    while (*s == ' ' || *s == '\t') {
        s++;
        n--;
    }
    out = malloc(n + 1);
    if (out == NULL) {
        return NULL;
    }
    if (*s == '"' || *s == '\'') {
        *raw = 0;
        q = *s++;
        for (i = 0; s[i] != '\0' && s[i] != q; i++) {
            if (q == '"' && s[i] == '\\' && (s[i + 1] == '\\' || s[i + 1] == '"')) {
                i++;
            }
            out[o++] = s[i];
        }
        out[o] = '\0';
        return out;
    }
    *raw = 1;
    q = 0;
    for (i = 0; s[i] != '\0'; i++) {
        if (q != 0) {
            if (s[i] == q) {
                q = 0;
            }
        } else if (s[i] == '"' || s[i] == '\'') {
            q = s[i];
        } else if (s[i] == '#') {
            break;
        }
        out[o++] = s[i];
    }
    while (o > 0 && (out[o - 1] == ' ' || out[o - 1] == '\t' || out[o - 1] == '\r')) {
        o--;
    }
    out[o] = '\0';
    return out;
}

enum { LINE_NONE, LINE_SECTION, LINE_KEY };

/* Reads one line [line, eol): a section header updates `section` (the name
   trimmed); a key gives its range and where its value text starts (after the
   '='); anything else, and what the reader ignores (a header without ']', a
   key of length 0 or over 120), is LINE_NONE. */
static int toml_scan(const char *line, const char *eol, char *section, size_t secsize,
                     const char **kb, size_t *kn, const char **val)
{
    const char *eq;
    const char *k1;
    size_t n;

    while (line < eol && (*line == ' ' || *line == '\t')) {
        line++;
    }
    if (line == eol || *line == '#' || *line == '\r') {
        return LINE_NONE;
    }
    if (*line == '[') {
        const char *end = memchr(line, ']', (size_t)(eol - line));
        const char *a = line + 1;

        if (end == NULL) {
            return LINE_NONE;
        }
        while (a < end && (*a == ' ' || *a == '\t')) {
            a++;
        }
        n = (size_t)(end - a);
        while (n > 0 && (a[n - 1] == ' ' || a[n - 1] == '\t')) {
            n--;
        }
        if (n >= secsize) {
            n = secsize - 1;
        }
        memcpy(section, a, n);
        section[n] = '\0';
        return LINE_SECTION;
    }
    eq = memchr(line, '=', (size_t)(eol - line));
    if (eq == NULL) {
        return LINE_NONE;
    }
    k1 = eq;
    while (k1 > line && (k1[-1] == ' ' || k1[-1] == '\t')) {
        k1--;
    }
    n = (size_t)(k1 - line);
    if (n == 0 || n > 120) {
        return LINE_NONE;
    }
    *kb = line;
    *kn = n;
    *val = eq + 1;
    return LINE_KEY;
}

/* "section.key", or "key" before any section; malloc'd. */
static char *toml_path(const char *section, const char *key, size_t n)
{
    size_t sl = strlen(section);
    char *path = malloc(sl + 1 + n + 1);

    if (path == NULL) {
        return NULL;
    }
    if (sl != 0) {
        memcpy(path, section, sl);
        path[sl] = '.';
        memcpy(path + sl + 1, key, n);
        path[sl + 1 + n] = '\0';
    } else {
        memcpy(path, key, n);
        path[n] = '\0';
    }
    return path;
}

IcoToml *ico_toml_parse(const char *text)
{
    IcoToml *t = calloc(1, sizeof(*t));
    char section[128] = "";
    const char *p = text;

    if (t == NULL) {
        return NULL;
    }
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
        p += 3;
    }
    while (*p != '\0') {
        const char *eol = p;
        const char *line = p;
        const char *kb;
        const char *val;
        size_t kn;

        while (*eol != '\0' && *eol != '\n') {
            eol++;
        }
        p = *eol != '\0' ? eol + 1 : eol;
        if (toml_scan(line, eol, section, sizeof(section), &kb, &kn, &val) == LINE_KEY) {
            char *path = toml_path(section, kb, kn);
            char *lineval = dup_range(val, (size_t)(eol - val));
            char *value;
            int raw = 1;

            if (path == NULL || lineval == NULL) {
                free(path);
                free(lineval);
                break;
            }
            value = toml_value(lineval, &raw);
            free(lineval);
            if (value == NULL || toml_put(t, path, value, raw) != 0) {
                free(value);
                break;
            }
        }
    }
    return t;
}

IcoToml *ico_toml_load(const char *path)
{
    char *text = read_text(path);
    IcoToml *t;

    if (text == NULL) {
        return NULL;
    }
    t = ico_toml_parse(text);
    free(text);
    return t;
}

void ico_toml_free(IcoToml *t)
{
    int i;

    if (t == NULL) {
        return;
    }
    for (i = 0; i < t->count; i++) {
        free(t->entry[i].path);
        free(t->entry[i].value);
    }
    free(t->entry);
    free(t);
}

const char *ico_toml_get(const IcoToml *t, const char *path)
{
    int i;

    if (t == NULL) {
        return NULL;
    }
    i = toml_find(t, path);
    return i >= 0 ? t->entry[i].value : NULL;
}

int ico_toml_has(const IcoToml *t, const char *path)
{
    return t != NULL && toml_find(t, path) >= 0;
}

int ico_toml_get_bool(const IcoToml *t, const char *path, int def)
{
    const char *v = ico_toml_get(t, path);

    if (v == NULL) {
        return def;
    }
    if (strcmp(v, "true") == 0 || strcmp(v, "1") == 0) {
        return 1;
    }
    if (strcmp(v, "false") == 0 || strcmp(v, "0") == 0) {
        return 0;
    }
    return def;
}

double ico_toml_get_float(const IcoToml *t, const char *path, double def)
{
    const char *v = ico_toml_get(t, path);
    char *end;
    double d;

    if (v == NULL || v[0] == '\0') {
        return def;
    }
    d = strtod(v, &end);
    return *end == '\0' ? d : def;
}

long long ico_toml_get_int(const IcoToml *t, const char *path, long long def)
{
    const char *v = ico_toml_get(t, path);
    char *end;
    long long n;

    if (v == NULL || v[0] == '\0') {
        return def;
    }
    n = strtoll(v, &end, 10);
    return *end == '\0' ? n : def;
}

static int toml_set(IcoToml *t, const char *path, const char *value, int raw)
{
    char *p = dup_range(path, strlen(path));
    char *v = dup_range(value, strlen(value));

    if (p == NULL || v == NULL) {
        free(p);
        free(v);
        return -1;
    }
    return toml_put(t, p, v, raw);
}

int ico_toml_set_string(IcoToml *t, const char *path, const char *value)
{
    return toml_set(t, path, value, 0);
}

int ico_toml_set_bool(IcoToml *t, const char *path, int value)
{
    return toml_set(t, path, value ? "true" : "false", 1);
}

int ico_toml_set_int(IcoToml *t, const char *path, long long value)
{
    char buf[32];

    snprintf(buf, sizeof(buf), "%lld", value);
    return toml_set(t, path, buf, 1);
}

int ico_toml_set_float(IcoToml *t, const char *path, double value)
{
    char buf[48];

    snprintf(buf, sizeof(buf), "%.9g", value);
    if (strpbrk(buf, ".en") == NULL) { /* TOML floats need a fraction or an exponent */
        strcat(buf, ".0");
    }
    return toml_set(t, path, buf, 1);
}

/* --- writing config.toml -------------------------------------------------- */

typedef struct Buf {
    char *p;
    size_t len;
    size_t cap;
    int bad;
} Buf;

static void buf_add(Buf *b, const char *s, size_t n)
{
    if (b->bad || n == 0) {
        return;
    }
    if (b->len + n + 1 > b->cap) {
        size_t cap = b->cap != 0 ? b->cap : 1024;
        char *grown;

        while (b->len + n + 1 > cap) {
            cap *= 2;
        }
        grown = realloc(b->p, cap);
        if (grown == NULL) {
            b->bad = 1;
            return;
        }
        b->p = grown;
        b->cap = cap;
    }
    memcpy(b->p + b->len, s, n);
    b->len += n;
    b->p[b->len] = '\0';
}

static void buf_str(Buf *b, const char *s)
{
    buf_add(b, s, strlen(s));
}

/* The value as it is written: bare, or quoted with \\ and \" escaped. */
static void buf_value(Buf *b, const IcoTomlEntry *e)
{
    const char *s;

    if (e->raw) {
        buf_str(b, e->value);
        return;
    }
    buf_add(b, "\"", 1);
    for (s = e->value; *s != '\0'; s++) {
        if (*s == '\\' || *s == '"') {
            buf_add(b, "\\", 1);
        }
        buf_add(b, s, 1);
    }
    buf_add(b, "\"", 1);
}

enum { SEC_ENDS = 64 };

typedef struct SecEnd {
    char name[128];
    size_t off; /* where a new key of that section goes in the output */
} SecEnd;

typedef struct Insert {
    size_t off;
    int seq;
    Buf text;
} Insert;

static void sec_end_set(SecEnd *ends, int *n, const char *name, size_t off)
{
    int i;

    for (i = 0; i < *n; i++) {
        if (strcmp(ends[i].name, name) == 0) {
            ends[i].off = off;
            return;
        }
    }
    if (*n < SEC_ENDS) {
        snprintf(ends[*n].name, sizeof(ends[*n].name), "%s", name);
        ends[*n].off = off;
        (*n)++;
    }
}

/* The section part of an entry path: everything before its last '.'. */
static size_t path_section_len(const char *path)
{
    const char *dot = strrchr(path, '.');

    return dot != NULL ? (size_t)(dot - path) : 0;
}

char *ico_toml_render(const IcoToml *t, const char *existing)
{
    Buf out = {0};
    Buf result = {0};
    char *used = calloc((size_t)(t->count > 0 ? t->count : 1), 1);
    SecEnd ends[SEC_ENDS];
    int n_ends = 0;
    size_t first_header = (size_t)-1;
    const char *nl = "\n";
    char section[128] = "";
    const char *p;
    Insert *ins;
    int n_ins = 0;
    int seq = 0;
    int i, j;

    if (used == NULL) {
        return NULL;
    }
    ins = calloc((size_t)(t->count + 1), sizeof(*ins));
    if (ins == NULL) {
        free(used);
        return NULL;
    }
    if (existing == NULL) {
        existing = "";
    }
    if (strstr(existing, "\r\n") != NULL) {
        nl = "\r\n";
    }
    p = existing;
    if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
        buf_add(&out, p, 3);
        p += 3;
    }
    while (*p != '\0') {
        const char *eol = strchr(p, '\n');
        const char *line_end = eol != NULL ? eol : p + strlen(p);
        const char *kb;
        const char *val;
        size_t kn;
        int kind = toml_scan(p, line_end, section, sizeof(section), &kb, &kn, &val);

        if (kind == LINE_SECTION) {
            if (first_header == (size_t)-1) {
                first_header = out.len;
            }
            buf_add(&out, p, (size_t)(line_end - p));
            if (eol != NULL) {
                buf_add(&out, "\n", 1);
            } else {
                buf_str(&out, nl);
            }
            sec_end_set(ends, &n_ends, section, out.len);
        } else if (kind == LINE_KEY) {
            char *path = toml_path(section, kb, kn);
            int idx = path != NULL ? toml_find(t, path) : -1;
            int same = 0;

            free(path);
            if (idx >= 0) {
                char *lineval = dup_range(val, (size_t)(line_end - val));
                int raw = 1;
                char *cur = lineval != NULL ? toml_value(lineval, &raw) : NULL;

                same = cur != NULL && strcmp(cur, t->entry[idx].value) == 0 &&
                       raw == t->entry[idx].raw;
                free(cur);
                free(lineval);
                used[idx] = 1;
            }
            if (idx >= 0 && !same) {
                const char *cr = line_end > p && line_end[-1] == '\r' ? line_end - 1 : line_end;

                buf_add(&out, p, (size_t)(val - p)); /* up to and including the '=' */
                buf_str(&out, " ");
                buf_value(&out, &t->entry[idx]);
                buf_add(&out, cr, (size_t)(line_end - cr));
            } else {
                buf_add(&out, p, (size_t)(line_end - p));
            }
            if (eol != NULL) {
                buf_add(&out, "\n", 1);
            } else {
                buf_str(&out, nl);
            }
            sec_end_set(ends, &n_ends, section, out.len);
        } else {
            buf_add(&out, p, (size_t)(line_end - p));
            if (eol != NULL) {
                buf_add(&out, "\n", 1);
            } else {
                buf_str(&out, nl);
            }
        }
        p = eol != NULL ? eol + 1 : line_end;
    }

    /* the keys the text does not have, one insert per section in the order t
       holds them; a section the text has gets them after its last key, a new
       one is added at the end, top-level keys go before the first header */
    for (i = 0; i < t->count; i++) {
        size_t sl;
        char name[128];
        Buf block = {0};
        int existing_sec = 0;
        size_t off = 0;
        int seq_add = 0;

        if (used[i]) {
            continue;
        }
        sl = path_section_len(t->entry[i].path);
        if (sl >= sizeof(name)) {
            sl = sizeof(name) - 1;
        }
        memcpy(name, t->entry[i].path, sl);
        name[sl] = '\0';
        for (j = i; j < t->count; j++) {
            const char *path = t->entry[j].path;

            if (!used[j] && path_section_len(path) == sl && strncmp(path, name, sl) == 0) {
                const char *key = sl != 0 ? path + sl + 1 : path;

                buf_str(&block, key);
                buf_str(&block, " = ");
                buf_value(&block, &t->entry[j]);
                buf_str(&block, nl);
                used[j] = 2; /* handled */
            }
        }
        for (j = 0; j < n_ends; j++) {
            if (strcmp(ends[j].name, name) == 0) {
                existing_sec = 1;
                off = ends[j].off;
            }
        }
        if (sl == 0 && !existing_sec) { /* no top-level key yet: before the first header */
            existing_sec = 1;
            off = first_header != (size_t)-1 ? first_header : out.len;
            if (first_header != (size_t)-1) {
                buf_str(&block, nl);
            }
        }
        if (!existing_sec) {
            Buf text = {0};

            if (out.len > 0 || n_ins > 0) {
                if (!(n_ins == 0 && out.len >= 2 && memcmp(out.p + out.len - 2, "\n\n", 2) == 0) &&
                    !(n_ins == 0 && out.len >= 4 &&
                      memcmp(out.p + out.len - 4, "\r\n\r\n", 4) == 0)) {
                    buf_str(&text, nl);
                }
            }
            buf_str(&text, "[");
            buf_str(&text, name);
            buf_str(&text, "]");
            buf_str(&text, nl);
            buf_add(&text, block.p != NULL ? block.p : "", block.len);
            free(block.p);
            block = text;
            off = out.len;
            seq_add = 1000000;
        }
        ins[n_ins].off = off;
        ins[n_ins].seq = seq++ + seq_add;
        ins[n_ins].text = block;
        n_ins++;
    }
    /* by offset, then in the order made (appended sections last) */
    for (i = 1; i < n_ins; i++) {
        Insert key = ins[i];

        for (j = i; j > 0 && (ins[j - 1].off > key.off ||
                              (ins[j - 1].off == key.off && ins[j - 1].seq > key.seq));
             j--) {
            ins[j] = ins[j - 1];
        }
        ins[j] = key;
    }
    {
        size_t pos = 0;

        for (i = 0; i < n_ins; i++) {
            buf_add(&result, out.p + pos, ins[i].off - pos);
            buf_add(&result, ins[i].text.p != NULL ? ins[i].text.p : "", ins[i].text.len);
            pos = ins[i].off;
            free(ins[i].text.p);
        }
        buf_add(&result, out.p != NULL ? out.p + pos : "", out.len - pos);
    }
    free(used);
    free(ins);
    free(out.p);
    if (result.bad) {
        free(result.p);
        return NULL;
    }
    if (result.p == NULL) {
        result.p = calloc(1, 1);
    }
    return result.p;
}

char *ico_toml_read_text(const char *path)
{
    return read_text(path);
}

int ico_toml_write_text(const char *text, const char *path)
{
    char tmp[ICO_PATH_MAX + 8];
    FILE *f;
    size_t n;
    int ok;

    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = ico_fopen(tmp, "wb");
    if (f == NULL) {
        return -1;
    }
    n = strlen(text);
    ok = fwrite(text, 1, n, f) == n;
    ok = ico_fsync(f) == 0 && ok; /* on the disk before the move */
    ok = fclose(f) == 0 && ok;
    if (ok) {
        ok = ico_rename_replace(tmp, path) == 0;
    }
    if (!ok) {
        ico_remove(tmp);
        return -1;
    }
    return 0;
}

int ico_toml_save(const IcoToml *t, const char *path)
{
    char *existing = read_text(path);
    char *text = ico_toml_render(t, existing);
    int rc;

    free(existing);
    if (text == NULL) {
        return -1;
    }
    rc = ico_toml_write_text(text, path);
    free(text);
    return rc;
}

/* portable mode: -1 the folder decides, 0 off (portable=0), 1 on */
#ifndef ICO_HOST_FORCE_PORTABLE
static int portable_setting = -1;
#endif
/* the reason portable mode could not be used was logged */
static int portable_logged;

int ico_host_portable_value(const char *v)
{
    char w[8];
    size_t n = 0;

    if (v == NULL) {
        return -1;
    }
    while (isspace((unsigned char)*v)) {
        v++;
    }
    while (*v != '\0' && !isspace((unsigned char)*v)) {
        if (n + 1 >= sizeof(w)) {
            return 1; /* longer than any word for off */
        }
        w[n++] = (char)tolower((unsigned char)*v++);
    }
    w[n] = '\0';
    if (n == 0) {
        return -1;
    }
    return strcmp(w, "0") != 0 && strcmp(w, "false") != 0 && strcmp(w, "no") != 0 &&
           strcmp(w, "off") != 0;
}

void ico_host_set_portable(int setting)
{
#ifdef ICO_HOST_FORCE_PORTABLE
    if (setting >= 0 && !portable_logged) {
        portable_logged = 1;
        fprintf(stderr,
                "ico_pc: portable=%d in ico-pc.ini is ignored: the settings and saves "
                "always live in the program's own folder here\n",
                setting != 0);
    }
#else
    portable_setting = setting < 0 ? -1 : (setting != 0);
    portable_logged = 0;
#endif
}

/* the userdata folder beside the program when portable mode is on (made if
   missing), else 0 */
static int portable_dir(char *out, size_t size)
{
#ifdef ICO_HOST_FORCE_PORTABLE
    /* the executable's folder itself (Android: the app's files folder) */
    return ico_host_exe_dir(out, size) == 0;
#else
    char exe[ICO_PATH_MAX], dir[ICO_PATH_MAX];

    if (portable_setting == 0 || ico_host_exe_dir(exe, sizeof(exe)) != 0 ||
        ico_path_join(dir, sizeof(dir), exe, "userdata") != 0) {
        return 0;
    }
    if (portable_setting < 0 && ico_path_kind(dir, NULL, NULL) != 1) {
        return 0;
    }
    if (ico_make_dir(dir) != 0) {
        /* cannot be made: the user profile rather than no saves, and the
           log says so once (a program folder the player may not write to,
           such as Program Files) */
        if (!portable_logged) {
            portable_logged = 1;
            fprintf(stderr,
                    "ico_pc: portable mode is on, but the folder %s cannot be made (%s); "
                    "using the user folder instead\n",
                    dir, strerror(errno));
        }
        return 0;
    }
    copy(out, size, dir);
    return 1;
#endif
}

int ico_host_pref_is_portable(void)
{
    char dir[ICO_PATH_MAX];

    return portable_dir(dir, sizeof(dir));
}

int ico_host_pref_dir(char *out, size_t size)
{
    if (portable_dir(out, size)) {
        return 0;
    }
#ifdef ICO_HOST_SDL_PREFPATH
    static char cached[ICO_PATH_MAX];

    if (cached[0] == '\0') {
        char *p = SDL_GetPrefPath("ico-pc", "ico-pc");

        if (p != NULL) {
            size_t n = strlen(p);

            while (n > 1 && (p[n - 1] == '/' || p[n - 1] == '\\')) {
                p[--n] = '\0';
            }
            copy(cached, sizeof(cached), p);
            SDL_free(p);
        }
    }
    if (cached[0] != '\0') {
        copy(out, size, cached);
        return 0;
    }
#endif
    return ico_host_exe_dir(out, size);
}

int ico_host_ini_path(char *out, size_t size)
{
    char dir[ICO_PATH_MAX];

    /* a folder lookup that fails leaves "." (the working folder), which
       main_host.c then uses: only a path that does not fit fails */
#if defined(__APPLE__) && !defined(ICO_IOS) && defined(ICO_HOST_SDL_PREFPATH)
    ico_host_pref_dir(dir, sizeof(dir));
#else
    ico_host_exe_dir(dir, sizeof(dir));
#endif
    return ico_path_join(out, size, dir, "ico-pc.ini") != 0 ? -1 : 0;
}

/* the logs folder main_host.c fell back to (ico_host_set_logs_dir), or "" */
static char logs_override[ICO_PATH_MAX];

void ico_host_set_logs_dir(const char *dir)
{
    copy(logs_override, sizeof(logs_override), dir != NULL ? dir : "");
}

int ico_host_logs_dir(char *out, size_t size)
{
    char dir[ICO_PATH_MAX];

    if (logs_override[0] != '\0') {
        if (strlen(logs_override) >= size) {
            if (size > 0) {
                out[0] = '\0';
            }
            return -1;
        }
        copy(out, size, logs_override);
        return 0;
    }

#if defined(__APPLE__) && !defined(ICO_IOS)
    if (ico_host_pref_dir(dir, sizeof(dir)) != 0) {
        if (size > 0) {
            out[0] = '\0';
        }
        return -1;
    }
#else
    /* a folder lookup that fails gives "./logs", as ico_host_ini_path */
    ico_host_exe_dir(dir, sizeof(dir));
#endif
#if ICO_DIAG179
    /* issue 179's test build: its every file under logs/diag179 (the
       game's own logs, marks and records left as they are) */
    return ico_path_join(out, size, dir, "logs/diag179") != 0 ? -1 : 0;
#else
    return ico_path_join(out, size, dir, "logs") != 0 ? -1 : 0;
#endif
}

/* ico_host_saves2_dir and ico_host_saves_dir (below) are a read of the
   game's own ico-pc.ini (ico_host_ini_path: the per-user folder in a macOS
   app bundle) over config.toml and nothing else: no environment variable is
   set and no folder made, so they can be called from the game fiber
   (sceMcInit). PC port: they give the folder every disc's card shares but
   the August 2001 preview's, which sceMcInit moves beside it
   (ico_host_card_dir_beside). */

/* The folder a card path key names: relative paths from the executable's
   folder. 1 when the key is set, 0 when it is absent or empty, -1 when the
   path does not fit. */
static int card_dir_key(const IcoIni *ini, const char *dir, const char *key, char *out, size_t size)
{
    const char *v = ico_ini_get(ini, key);

    if (v == NULL || v[0] == '\0') {
        return 0;
    }
    return ico_path_join(out, size, dir, v) == 0 ? 1 : -1;
}

/* PC port: the August 2001 preview's card is a folder of its own beside the
   configured one (<card>-preview: memcard-preview beside memcard, and the
   same for saves= and saves2=). The preview's game names the North American
   disc's directory, BASCUS-97113ico, but its records are not that disc's
   (its product file lists the files as stage, cleared, play time, sofa;
   its story flags from 300 on are one lower), so on one card each disc
   would misread and rewrite the other's saves. The game still writes its
   own BASCUS-97113ico inside the folder. port/save/mc_host.c sceMcInit
   applies it (port/core/region.h mc_card_suffix) to what
   ico_host_saves_dir and ico_host_saves2_dir give. */
int ico_host_card_dir_beside(char *dir, size_t size, const char *suffix)
{
    size_t n;

    if (suffix == NULL || suffix[0] == '\0' || dir == NULL || dir[0] == '\0') {
        return 0;
    }
    n = strlen(dir);
    /* "cards/" names the folder cards: its sibling is cards-preview */
    while (n > 1 && (dir[n - 1] == '/' || dir[n - 1] == '\\')) {
        n--;
    }
    if (n + strlen(suffix) + 1 > size) {
        return -1;
    }
    memcpy(dir + n, suffix, strlen(suffix) + 1);
    return 0;
}

/* Options > Gameplay > Second memory card: -1 until the options module sets
   it (host_config.h) */
static int second_card = -1;

void ico_host_set_second_card(int on)
{
    second_card = on < 0 ? -1 : on != 0;
}

int ico_host_second_card(void)
{
    char dir[ICO_PATH_MAX], toml_path[ICO_PATH_MAX];
    IcoToml *t = NULL;
    int on;

    if (second_card >= 0) {
        return second_card;
    }
    if (ico_host_pref_dir(dir, sizeof(dir)) == 0 &&
        ico_path_join(toml_path, sizeof(toml_path), dir, "config.toml") == 0) {
        t = ico_toml_load(toml_path);
    }
    on = t != NULL && ico_toml_get_bool(t, "gameplay.second_memory_card", 0) != 0;
    ico_toml_free(t);
    return on;
}

int ico_host_saves2_dir(char *out, size_t size)
{
    char dir[ICO_PATH_MAX];
    char ini_path[ICO_PATH_MAX];
    IcoIni *ini = malloc(sizeof(*ini));
    int r;

    if (size > 0) {
        out[0] = '\0';
    }
    if (ini == NULL || ico_host_exe_dir(dir, sizeof(dir)) != 0 ||
        ico_host_ini_path(ini_path, sizeof(ini_path)) != 0) {
        free(ini);
        return -1;
    }
    ico_ini_load_layered(ini, ini_path);
    r = card_dir_key(ini, dir, "saves2", out, size);
    free(ini);
    /* no saves2: the Second memory card option's folder, beside memcard */
    if (r == 0 && ico_host_second_card()) {
        r = ico_host_pref_dir(dir, sizeof(dir)) == 0 &&
                    ico_path_join(out, size, dir, "memcard2") == 0
                ? 1
                : -1;
    }
    if (r < 0 && size > 0) {
        out[0] = '\0';
    }
    return r;
}

int ico_host_saves_dir(char *out, size_t size)
{
    char dir[ICO_PATH_MAX];
    char ini_path[ICO_PATH_MAX];
    IcoIni *ini = malloc(sizeof(*ini));
    const char *v;
    int r = 0;

    if (ini == NULL || ico_host_exe_dir(dir, sizeof(dir)) != 0 ||
        ico_host_ini_path(ini_path, sizeof(ini_path)) != 0) {
        free(ini);
        copy(out, size, "memcard");
        return -1;
    }
    ico_ini_load_layered(ini, ini_path);
    v = ico_ini_get(ini, "saves");
    if (v != NULL && v[0] != '\0') {
        r = card_dir_key(ini, dir, "saves", out, size) == 1 ? 0 : -1;
    } else {
        r = ico_host_pref_dir(dir, sizeof(dir));
        if (ico_path_join(out, size, dir, "memcard") != 0) {
            r = -1;
        }
    }
    free(ini);
    if (r != 0 && out[0] == '\0') {
        copy(out, size, "memcard");
    }
    return r;
}

int ico_host_disc_archive_present(const char *archive_name)
{
    char dir[ICO_PATH_MAX], path[ICO_PATH_MAX];

    if (archive_name == NULL || archive_name[0] == '\0') {
        return 0;
    }
    ico_host_pref_dir(dir, sizeof(dir));
    if (ico_path_join(path, sizeof(path), dir, archive_name) == 0 && ico_file_exists(path)) {
        return 1;
    }
    ico_host_exe_dir(dir, sizeof(dir));
    return ico_path_join(path, sizeof(path), dir, archive_name) == 0 && ico_file_exists(path);
}

int ico_host_choose_image(unsigned found, unsigned have, int last, int count, const char **why)
{
    const unsigned rows = count >= 32 ? 0xFFFFFFFFu : count > 0 ? (1u << count) - 1u : 0u;
    unsigned pool = found & rows & ~have;
    const char *rule = "the disc not set up yet";
    int row = -1, i, n = 0;

    if (pool == 0) {
        pool = found & rows;
        rule = NULL;
    }
    for (i = 0; i < count && i < 32; i++) {
        if (pool & (1u << i)) {
            if (row < 0) {
                row = i;
            }
            n++;
        }
    }
    if (n > 1) {
        if (last >= 0 && last < count && (pool & (1u << last))) {
            row = last;
            rule = rule != NULL ? "the disc not set up yet, the disc played last"
                                : "the disc played last";
        } else {
            const char *first = row == 0 ? "the European disc" : "the first row there";

            rule = rule != NULL ? (row == 0 ? "the disc not set up yet, the European disc"
                                            : "the disc not set up yet, the first row there")
                                : first;
        }
    } else if (rule == NULL) {
        rule = "the only image there";
    }
    if (why != NULL) {
        *why = row >= 0 ? rule : "no image";
    }
    return row;
}

int ico_host_choose_disc(int pin, int given, unsigned have, int last, int count, const char **why)
{
    const char *rule = "the European disc";
    int row = 0, i, n = 0, only = -1;

    for (i = 0; i < count && i < 32; i++) {
        if (have & (1u << i)) {
            n++;
            only = i;
        }
    }
    if (pin >= 0 && pin < count) {
        row = pin;
        rule = "[game] disc";
    } else if (given >= 0 && given < count) {
        row = given;
        rule = "the disc image given";
    } else if (n == 1) {
        row = only;
        rule = "the only game data there";
    } else if (last >= 0 && last < count) {
        row = last;
        rule = "the disc played last";
    }
    if (why != NULL) {
        *why = rule;
    }
    return row;
}
