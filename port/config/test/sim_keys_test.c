/*
 * port/config/test/sim_keys_test.c
 *
 * The config keys that change the simulation (port/platform/sim_keys.h),
 * over a config.toml in the folder given that does not exist (every key
 * unset):
 *
 *   the list    NULL-terminated, "section.key" names, no repeats, the pad
 *               recording's keys (mirror, shadow speed, a variant) among
 *               them
 *   the text    "key=value\n" for every key in the list's order, "" for an
 *               unset key; a short buffer gets the start, NUL-terminated,
 *               and the hash of the whole
 *   the hash    changes when one key's value does and comes back when the
 *               value does; an empty value hashes as an unset key
 *   first_diff  NULL against the current text; names the first key whose
 *               value differs ("key=saved (now cur)"), the earliest in the
 *               list when two differ; a key the saved text lacks (a key a
 *               later version added) reads as its default: equal while the
 *               key is unset or at its default, else "key=(absent) (now cur)"
 *   defaults    every key's default: unset is always the default, the
 *               default's text is, another value is not, a key without one
 *               fixed text only unset, a key not in the list never; the
 *               first-run config.toml writes every listed key it holds at
 *               that key's default
 *   retired     the fifteen difficulty rows (port/game/difficulty.h) left
 *               the list for ICO_SIM_KEYS_RETIRED: none in both, each found
 *               by ico_sim_key_retired, none in the hash or the text, and an
 *               older state's text that lists them at any value is equal;
 *               through the save state's own header check (state_file.h,
 *               the two functions state_host.c sets): a v0.11.2 state's
 *               text loads whatever it holds (the fifteen at any value, a
 *               damaged hash, a still-listed key that differs), and the
 *               load's difference list (ico_state_keys_diff) passes over
 *               the fifteen and names gameplay.door_fix
 *   carry       every key declares what a load does when the state's value
 *               is not this run's (kCarry, the size rule), the fix-up keys
 *               and the one kept (video.video_mode) as sim_keys.c's table
 *               says, a key not in the list -1; a saved text's value read
 *               back (ico_sim_keys_value)
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "config.h"
#include "host_config.h"
#include "sim_keys.h"
#include "state_file.h"
#include "xxh3.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static int listed(const char *key)
{
    int i;

    for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
        if (strcmp(ICO_SIM_KEYS[i], key) == 0) {
            return 1;
        }
    }
    return 0;
}

static void test_list(void)
{
    int i, j, n = 0;

    for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
        const char *dot = strchr(ICO_SIM_KEYS[i], '.');

        CHECK(dot != NULL && dot != ICO_SIM_KEYS[i] && dot[1] != '\0');
        CHECK(strchr(ICO_SIM_KEYS[i], '=') == NULL && strchr(ICO_SIM_KEYS[i], '\n') == NULL);
        for (j = 0; j < i; j++) {
            CHECK(strcmp(ICO_SIM_KEYS[i], ICO_SIM_KEYS[j]) != 0);
        }
        n++;
    }
    CHECK(n >= 16);
    CHECK(listed("gameplay.mirror"));
    CHECK(listed("variants.ignore_cutscene_cameras") && listed("variants.no_cutscene_look"));
    CHECK(strcmp(ico_sim_key_default("variants.ignore_cutscene_cameras"), "false") == 0);
    /* the chain rows change the swing's pace: the game's own 4 and 4 */
    CHECK(listed("variants.chain_swing_speed") && listed("variants.chain_swing_damping"));
    CHECK(strcmp(ico_sim_key_default("variants.chain_swing_speed"), "4") == 0 &&
          strcmp(ico_sim_key_default("variants.chain_swing_damping"), "4") == 0);
    /* the weapon rows change the weapon objects' kinds */
    CHECK(listed("variants.sword_colour") && listed("variants.weapon"));
    CHECK(strcmp(ico_sim_key_default("variants.sword_colour"), "original") == 0 &&
          strcmp(ico_sim_key_default("variants.weapon"), "original") == 0);
    CHECK(listed("developer.free_movement") &&
          strcmp(ico_sim_key_default("developer.free_movement"), "false") == 0);
    /* Controls > Zoom type changes when the camera zooms: the game's own Hold */
    CHECK(listed("gameplay.zoom_type") &&
          strcmp(ico_sim_key_default("gameplay.zoom_type"), "hold") == 0);
    /* Controls > Camera reset changes the look-around: off, the game's own */
    CHECK(listed("gameplay.camera_reset") &&
          strcmp(ico_sim_key_default("gameplay.camera_reset"), "off") == 0);
    /* Controls > Look at Yorda changes the boy's look and the camera: off,
       the game's own */
    CHECK(listed("gameplay.yorda_look") &&
          strcmp(ico_sim_key_default("gameplay.yorda_look"), "off") == 0);
    /* Gameplay > Cutscenes > Keep zoom between shots changes the zoom at a
       cutscene's shot change: false, the game's own */
    CHECK(listed("gameplay.zoom_keep_on_cut") &&
          strcmp(ico_sim_key_default("gameplay.zoom_keep_on_cut"), "false") == 0);
    /* Developer > Keep stage settings between areas carries an area's camera
       limits and zoom into the next: false, the game's own */
    CHECK(listed("developer.keep_stage_settings") &&
          strcmp(ico_sim_key_default("developer.keep_stage_settings"), "false") == 0);
    CHECK(listed("video.video_mode"));
}

static void test_text_and_hash(void)
{
    static char t0[4096], t1[4096], t2[4096];
    char shortbuf[10];
    char out[160];
    uint64_t h0, h1, h2, hs;
    int i;
    const char *k;

    h0 = ico_sim_keys_hash(t0, sizeof t0);
    /* every key, in order, unset */
    {
        const char *p = t0;

        for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
            const size_t kn = strlen(ICO_SIM_KEYS[i]);

            CHECK(strncmp(p, ICO_SIM_KEYS[i], kn) == 0 && p[kn] == '=' && p[kn + 1] == '\n');
            p += kn + 2;
        }
        CHECK(*p == '\0');
    }
    CHECK(ico_sim_keys_first_diff(t0, out, sizeof out) == NULL);
    CHECK(out[0] == '\0');
    /* the same twice; NULL text */
    CHECK(ico_sim_keys_hash(NULL, 0) == h0);
    /* a short buffer: the start, and the whole text's hash */
    hs = ico_sim_keys_hash(shortbuf, sizeof shortbuf);
    CHECK(hs == h0);
    CHECK(strlen(shortbuf) == sizeof shortbuf - 1 &&
          strncmp(shortbuf, t0, sizeof shortbuf - 1) == 0);

    /* one value changes the hash and is named */
    CHECK(ico_config_set_string("gameplay.mirror", "true") == 0);
    h1 = ico_sim_keys_hash(t1, sizeof t1);
    CHECK(h1 != h0);
    CHECK(strstr(t1, "\ngameplay.mirror=true\n") != NULL);
    k = ico_sim_keys_first_diff(t0, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.mirror") == 0);
    CHECK(strcmp(out, "gameplay.mirror= (now true)") == 0);
    CHECK(ico_sim_keys_first_diff(t1, out, sizeof out) == NULL);

    /* two differ: the earlier in the list is named */
    CHECK(ico_config_set_string("variants.ignore_cutscene_cameras", "true") == 0);
    h2 = ico_sim_keys_hash(t2, sizeof t2);
    CHECK(h2 != h1 && h2 != h0);
    k = ico_sim_keys_first_diff(t0, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.mirror") == 0);
    k = ico_sim_keys_first_diff(t1, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "variants.ignore_cutscene_cameras") == 0);
    CHECK(strcmp(out, "variants.ignore_cutscene_cameras= (now true)") == 0);

    /* back to empty values: the unset text and hash again */
    CHECK(ico_config_set_string("gameplay.mirror", "") == 0);
    CHECK(ico_config_set_string("variants.ignore_cutscene_cameras", "") == 0);
    CHECK(ico_sim_keys_hash(NULL, 0) == h0);
    CHECK(ico_sim_keys_first_diff(t0, NULL, 0) == NULL);

    /* a saved text without a key reads it as its default */
    CHECK(ico_sim_keys_first_diff("", out, sizeof out) == NULL);
    CHECK(ico_sim_keys_first_diff(NULL, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("gameplay.hold_type", "toggle") == 0);
    k = ico_sim_keys_first_diff("gameplay.mirror=\n", out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.hold_type") == 0);
    CHECK(strcmp(out, "gameplay.hold_type=(absent) (now toggle)") == 0);
    /* a short out buffer is cut, NUL-terminated */
    k = ico_sim_keys_first_diff("", out, 8);
    CHECK(k != NULL && strlen(out) == 7);
    /* the key at its default now: an older state without it is equal */
    CHECK(ico_config_set_string("gameplay.hold_type", "disc") == 0);
    CHECK(ico_sim_keys_first_diff("gameplay.mirror=\n", out, sizeof out) == NULL && out[0] == '\0');
    CHECK(ico_config_set_string("gameplay.hold_type", "") == 0);
}

/* the text of t without the line of key (a state saved before the key
   existed) */
static void drop_line(const char *t, const char *key, char *out, size_t size)
{
    const size_t kn = strlen(key);
    size_t at = 0;
    const char *line = t;

    while (*line != '\0' && at + 1 < size) {
        const char *end = strchr(line, '\n');
        const size_t len = end != NULL ? (size_t)(end - line) + 1 : strlen(line);

        if (!(len > kn && memcmp(line, key, kn) == 0 && line[kn] == '=') && at + len < size) {
            memcpy(out + at, line, len);
            at += len;
        }
        line += len;
    }
    out[at] = '\0';
}

static void test_defaults(const char *dir)
{
    static char t[4096], older[4096];
    char out[160], toml[ICO_PATH_MAX];
    const char *k;
    int i;

    /* every key: unset is its default; a key not in the list never is */
    for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
        CHECK(ico_sim_key_is_default(ICO_SIM_KEYS[i], strlen(ICO_SIM_KEYS[i]), "", 0) == 1);
    }
    CHECK(ico_sim_key_is_default("gameplay.no_such", 16, "", 0) == 0);
    CHECK(ico_sim_key_default("gameplay.no_such") == NULL && ico_sim_key_default(NULL) == NULL);
    /* the default's text is, another value is not; the key's length counts */
    CHECK(ico_sim_key_default("gameplay.door_fix") != NULL &&
          strcmp(ico_sim_key_default("gameplay.door_fix"), "false") == 0);
    CHECK(ico_sim_key_is_default("gameplay.door_fix", 17, "false", 5) == 1);
    CHECK(ico_sim_key_is_default("gameplay.door_fix", 17, "true", 4) == 0);
    CHECK(ico_sim_key_is_default("gameplay.door_fixX", 17, "false", 5) == 1);
    CHECK(ico_sim_key_is_default("gameplay.door_fi", 16, "false", 5) == 0);
    CHECK(strcmp(ico_sim_key_default("gameplay.hold_type"), "disc") == 0 &&
          strcmp(ico_sim_key_default("video.anti_aliasing"), "off") == 0 &&
          strcmp(ico_sim_key_default("variants.weapon"), "original") == 0);
    /* a key without one fixed text: only unset */
    CHECK(ico_sim_key_default("dev.start_stage") == NULL &&
          ico_sim_key_default("video.video_mode") == NULL);
    CHECK(ico_sim_key_is_default("dev.start_stage", 15, "5", 1) == 0);

    /* a state saved before gameplay.door_fix existed */
    (void)ico_sim_keys_hash(t, sizeof t);
    drop_line(t, "gameplay.door_fix", older, sizeof older);
    CHECK(strstr(older, "gameplay.door_fix=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL); /* unset now: equal */
    CHECK(ico_config_set_bool("gameplay.door_fix", 0) == 0);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL); /* false, the default */
    CHECK(ico_config_set_bool("gameplay.door_fix", 1) == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.door_fix") == 0 &&
          strcmp(out, "gameplay.door_fix=(absent) (now true)") == 0);
    CHECK(ico_config_set_string("gameplay.door_fix", "") == 0);
    /* a state saved before gameplay.skip_opening existed: loads with the
       option off, is refused with it on */
    CHECK(strcmp(ico_sim_key_default("gameplay.skip_opening"), "false") == 0);
    drop_line(t, "gameplay.skip_opening", older, sizeof older);
    CHECK(strstr(older, "gameplay.skip_opening=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_config_set_bool("gameplay.skip_opening", 0) == 0);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_bool("gameplay.skip_opening", 1) == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.skip_opening") == 0 &&
          strcmp(out, "gameplay.skip_opening=(absent) (now true)") == 0);
    CHECK(ico_config_set_string("gameplay.skip_opening", "") == 0);
    /* a state saved before developer.free_movement existed: loads with the row
       off, is refused with it on */
    drop_line(t, "developer.free_movement", older, sizeof older);
    CHECK(strstr(older, "developer.free_movement=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_config_set_bool("developer.free_movement", 0) == 0);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_bool("developer.free_movement", 1) == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "developer.free_movement") == 0 &&
          strcmp(out, "developer.free_movement=(absent) (now true)") == 0);
    CHECK(ico_config_set_string("developer.free_movement", "") == 0);
    /* a state saved before gameplay.zoom_type existed: loads under Hold (the
       game's own zoom), is refused under Toggle */
    drop_line(t, "gameplay.zoom_type", older, sizeof older);
    CHECK(strstr(older, "gameplay.zoom_type=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("gameplay.zoom_type", "hold") == 0);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("gameplay.zoom_type", "toggle") == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.zoom_type") == 0 &&
          strcmp(out, "gameplay.zoom_type=(absent) (now toggle)") == 0);
    CHECK(ico_config_set_string("gameplay.zoom_type", "") == 0);
    /* a state saved before gameplay.camera_reset existed: loads with it off,
       is refused with it on */
    drop_line(t, "gameplay.camera_reset", older, sizeof older);
    CHECK(strstr(older, "gameplay.camera_reset=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("gameplay.camera_reset", "off") == 0);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("gameplay.camera_reset", "on") == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.camera_reset") == 0 &&
          strcmp(out, "gameplay.camera_reset=(absent) (now on)") == 0);
    CHECK(ico_config_set_string("gameplay.camera_reset", "") == 0);
    /* a state saved before gameplay.yorda_look existed: the same with it off,
       a difference with it on */
    drop_line(t, "gameplay.yorda_look", older, sizeof older);
    CHECK(strstr(older, "gameplay.yorda_look=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("gameplay.yorda_look", "off") == 0);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("gameplay.yorda_look", "toggle") == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.yorda_look") == 0 &&
          strcmp(out, "gameplay.yorda_look=(absent) (now toggle)") == 0);
    CHECK(ico_config_set_string("gameplay.yorda_look", "") == 0);
    /* a state saved before gameplay.zoom_keep_on_cut existed: the same with
       it off, a difference with it on */
    drop_line(t, "gameplay.zoom_keep_on_cut", older, sizeof older);
    CHECK(strstr(older, "gameplay.zoom_keep_on_cut=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_bool("gameplay.zoom_keep_on_cut", 0) == 0);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_bool("gameplay.zoom_keep_on_cut", 1) == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.zoom_keep_on_cut") == 0 &&
          strcmp(out, "gameplay.zoom_keep_on_cut=(absent) (now true)") == 0);
    CHECK(ico_config_set_string("gameplay.zoom_keep_on_cut", "") == 0);
    /* and before developer.keep_stage_settings */
    drop_line(t, "developer.keep_stage_settings", older, sizeof older);
    CHECK(strstr(older, "developer.keep_stage_settings=") == NULL && strlen(older) < strlen(t));
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_bool("developer.keep_stage_settings", 1) == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "developer.keep_stage_settings") == 0 &&
          strcmp(out, "developer.keep_stage_settings=(absent) (now true)") == 0);
    CHECK(ico_config_set_string("developer.keep_stage_settings", "") == 0);
    /* a key without one fixed default, absent, set now: differs */
    drop_line(t, "dev.start_stage", older, sizeof older);
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL);
    CHECK(ico_config_set_string("dev.start_stage", "7") == 0);
    k = ico_sim_keys_first_diff(older, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "dev.start_stage") == 0);
    CHECK(ico_config_set_string("dev.start_stage", "") == 0);

    /* the first-run config.toml: every listed key it writes is at its
       default (the table and the file agree) */
    snprintf(toml, sizeof toml, "%s/sim-keys-test-first-run.toml", dir);
    remove(toml);
    ico_config_reset(toml, "no-such.ini");
    CHECK(ico_config_write_first_run() == 0);
    ico_config_reset(toml, "no-such.ini");
    for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
        const char *v = ico_config_get_string(ICO_SIM_KEYS[i], NULL);

        if (v != NULL &&
            !ico_sim_key_is_default(ICO_SIM_KEYS[i], strlen(ICO_SIM_KEYS[i]), v, strlen(v))) {
            printf("  the first run writes %s = %s, its default %s\n", ICO_SIM_KEYS[i], v,
                   ico_sim_key_default(ICO_SIM_KEYS[i]) ? ico_sim_key_default(ICO_SIM_KEYS[i])
                                                        : "(none)");
            CHECK(0);
        }
    }
    CHECK(ico_config_get_string("gameplay.skip_opening", NULL) != NULL);
    CHECK(ico_config_get_string("gameplay.hold_type", NULL) != NULL);
    remove(toml);
}

/* the fifteen difficulty rows: out of the list, in the retired one */
static void test_retired(void)
{
    static const char *const kMoved[15] = {
        "gameplay.yorda_safe",  "gameplay.pit_time",          "gameplay.shadow_speed",
        "gameplay.yorda_trips", "gameplay.shadows_together",  "variants.shade_toughness",
        "variants.one_hit",     "variants.never_dodge",       "variants.aggression",
        "variants.no_hints",    "variants.barrier_hits",      "variants.auto_guard",
        "variants.attack_turn", "variants.shadows_wait_down", "variants.peaceful_shadows"};
    static char t0[4096], t1[4096], older[8192];
    char out[160];
    int i, n = 0;
    size_t at;
    uint64_t h0;

    for (i = 0; ICO_SIM_KEYS_RETIRED[i] != NULL; i++) {
        n++;
        CHECK(!listed(ICO_SIM_KEYS_RETIRED[i]));
        CHECK(ico_sim_key_retired(ICO_SIM_KEYS_RETIRED[i], strlen(ICO_SIM_KEYS_RETIRED[i])));
        CHECK(ico_sim_key_default(ICO_SIM_KEYS_RETIRED[i]) == NULL);
    }
    CHECK(n == 15);
    for (i = 0; i < 15; i++) {
        CHECK(ico_sim_key_retired(kMoved[i], strlen(kMoved[i])));
        CHECK(!listed(kMoved[i]));
    }
    CHECK(!ico_sim_key_retired("gameplay.mirror", 15));
    CHECK(!ico_sim_key_retired("gameplay.pit_tim", 16)); /* the length counts */
    CHECK(!ico_sim_key_retired(NULL, 0));
    for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
        CHECK(!ico_sim_key_retired(ICO_SIM_KEYS[i], strlen(ICO_SIM_KEYS[i])));
    }
    /* a retired key set in config: neither the hash nor the text moves */
    h0 = ico_sim_keys_hash(t0, sizeof t0);
    CHECK(ico_config_set_string("gameplay.pit_time", "8") == 0);
    CHECK(ico_config_set_string("variants.one_hit", "true") == 0);
    CHECK(ico_sim_keys_hash(t1, sizeof t1) == h0 && strcmp(t0, t1) == 0);
    CHECK(strstr(t1, "pit_time") == NULL && strstr(t1, "one_hit") == NULL);
    /* an older state's text: every key of today plus the fifteen at other
       values; equal (the record is the state's own block) */
    at = (size_t)snprintf(older, sizeof older, "%s", t0);
    for (i = 0; i < 15 && at < sizeof older; i++) {
        at += (size_t)snprintf(older + at, sizeof older - at, "%s=%s\n", kMoved[i],
                               i % 2 ? "true" : "7");
    }
    CHECK(ico_sim_keys_first_diff(older, out, sizeof out) == NULL && out[0] == '\0');
    /* the save state's header check as state_host.c sets it up */
    {
        static IcoStateHeader sv, nw;
        static char names[2048];
        char detail[160];

        ico_state_header_init(&nw, "v0.11.3");
        snprintf(nw.disc, sizeof nw.disc, "pal");
        nw.settings_hash = ico_sim_keys_hash(nw.keys, sizeof nw.keys);
        sv = nw;
        CHECK(strlen(older) < sizeof sv.keys);
        memcpy(sv.keys, older, strlen(older) < sizeof sv.keys ? strlen(older) + 1 : 1);
        sv.keys[sizeof sv.keys - 1] = '\0';
        sv.settings_hash = xxh3_64(sv.keys, strlen(sv.keys));
        ico_state_set_key_default(ico_sim_key_is_default);
        ico_state_set_key_retired(NULL);
        CHECK(ico_state_header_check(&sv, &nw, detail, sizeof detail) == ICO_STATE_OK);
        CHECK(ico_state_keys_diff(sv.keys, nw.keys, names, sizeof names) == 15);
        CHECK(strncmp(names,
                      "gameplay.yorda_safe=7 (now absent), gameplay.pit_time=true (now absent)",
                      71) == 0);
        ico_state_set_key_retired(ico_sim_key_retired);
        CHECK(ico_state_header_check(&sv, &nw, detail, sizeof detail) == ICO_STATE_OK);
        CHECK(ico_state_header_check_other_build(&sv, &nw, detail, sizeof detail) == ICO_STATE_OK);
        CHECK(ico_state_keys_diff(sv.keys, nw.keys, names, sizeof names) == 0 && names[0] == '\0');
        sv.settings_hash ^= 1;
        CHECK(ico_state_header_check(&sv, &nw, detail, sizeof detail) == ICO_STATE_OK);
        /* a key still listed that differs: the door fix on in the state */
        memcpy(sv.keys, nw.keys, sizeof sv.keys);
        {
            char *door = strstr(sv.keys, "gameplay.door_fix=\n"); /* unset now */

            CHECK(door != NULL && strlen(sv.keys) + 4 < sizeof sv.keys);
            if (door != NULL && strlen(sv.keys) + 4 < sizeof sv.keys) {
                door += 18;
                memmove(door + 4, door, strlen(door) + 1);
                memcpy(door, "true", 4);
            }
        }
        sv.settings_hash = xxh3_64(sv.keys, strlen(sv.keys));
        CHECK(ico_state_header_check(&sv, &nw, detail, sizeof detail) == ICO_STATE_OK);
        CHECK(ico_state_keys_diff(sv.keys, nw.keys, names, sizeof names) == 1);
        CHECK(strcmp(names, "gameplay.door_fix=true (now )") == 0);
        ico_state_set_key_retired(NULL);
        ico_state_set_key_default(NULL);
    }
    CHECK(ico_config_set_string("gameplay.pit_time", "") == 0);
    CHECK(ico_config_set_string("variants.one_hit", "") == 0);
}

/* a state's load as state_host.c sets it up: saved with the keys text
   `saved` (its own hash, or a damaged one), now this run's config.  The
   header check is OK whatever the keys (a state is never refused for a
   setting: a failure counts otherwise); the load's differences
   (ico_state_keys_diff) into detail, their count returned */
static int check_saved(const char *saved, char *detail, size_t n, int hash_ok)
{
    static IcoStateHeader sv, nw;

    ico_state_header_init(&nw, "v0.11.9");
    snprintf(nw.disc, sizeof nw.disc, "ntsc");
    nw.settings_hash = ico_sim_keys_hash(nw.keys, sizeof nw.keys);
    sv = nw;
    snprintf(sv.keys, sizeof sv.keys, "%s", saved);
    sv.settings_hash = xxh3_64(sv.keys, strlen(sv.keys)) ^ (hash_ok ? 0u : 1u);
    CHECK(ico_state_header_check(&sv, &nw, NULL, 0) == ICO_STATE_OK);
    return ico_state_keys_diff(sv.keys, nw.keys, detail, n);
}

/* issue 218: a key unset when the state was saved and written at its
   default since (the Debug menu writes gameplay.developer_mode = false once
   it is opened) is the same setting; so is the reverse; every key with one
   default text, not only that one */
static void test_unset_is_default(void)
{
    static char unset[4096], t[4096];
    char out[160], detail[160];
    const char *k;
    int i, n_fixed = 0;

    ico_state_set_key_default(ico_sim_key_is_default);
    ico_state_set_key_retired(ico_sim_key_retired);
    (void)ico_sim_keys_hash(unset, sizeof unset); /* every key unset */
    CHECK(strstr(unset, "\ngameplay.developer_mode=\n") != NULL);

    /* the reporter's case: saved unset, now "false" (equal), now "true" (not) */
    CHECK(ico_config_set_bool("gameplay.developer_mode", 0) == 0);
    CHECK(strcmp(ico_config_get_string("gameplay.developer_mode", ""), "false") == 0);
    CHECK(ico_sim_keys_first_diff(unset, out, sizeof out) == NULL && out[0] == '\0');
    CHECK(check_saved(unset, detail, sizeof detail, 1) == 0 && detail[0] == '\0');
    /* a damaged hash changes nothing: the text alone is read */
    CHECK(check_saved(unset, detail, sizeof detail, 0) == 0);
    /* without the key-default function (tools, tests) it is a difference */
    ico_state_set_key_default(NULL);
    CHECK(check_saved(unset, detail, sizeof detail, 1) == 1);
    CHECK(strcmp(detail, "gameplay.developer_mode= (now false)") == 0);
    ico_state_set_key_default(ico_sim_key_is_default);
    CHECK(ico_config_set_bool("gameplay.developer_mode", 1) == 0);
    k = ico_sim_keys_first_diff(unset, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "gameplay.developer_mode") == 0 &&
          strcmp(out, "gameplay.developer_mode= (now true)") == 0);
    CHECK(check_saved(unset, detail, sizeof detail, 1) == 1);
    CHECK(strcmp(detail, "gameplay.developer_mode= (now true)") == 0);

    /* the reverse: saved "false", unset now */
    CHECK(ico_config_set_bool("gameplay.developer_mode", 0) == 0);
    (void)ico_sim_keys_hash(t, sizeof t);
    CHECK(ico_config_set_string("gameplay.developer_mode", "") == 0);
    CHECK(ico_sim_keys_first_diff(t, out, sizeof out) == NULL);
    CHECK(check_saved(t, detail, sizeof detail, 1) == 0);

    /* every key with one default text: unset saved, the default now */
    for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
        const char *d = ico_sim_key_default(ICO_SIM_KEYS[i]);

        if (d == NULL) {
            continue;
        }
        n_fixed++;
        CHECK(ico_config_set_string(ICO_SIM_KEYS[i], d) == 0);
        if (ico_sim_keys_first_diff(unset, out, sizeof out) != NULL ||
            check_saved(unset, detail, sizeof detail, 1) != 0) {
            printf("  %s unset in the state and %s now: a difference (%s)\n", ICO_SIM_KEYS[i], d,
                   detail);
            CHECK(0);
        }
        CHECK(ico_config_set_string(ICO_SIM_KEYS[i], "") == 0);
    }
    CHECK(n_fixed == 21); /* the list's 23 keys less the two without one text */

    /* a key without one default text: unset is the disc's own choice, so
       unset and a value still differ */
    CHECK(ico_config_set_string("video.video_mode", "pal") == 0);
    k = ico_sim_keys_first_diff(unset, out, sizeof out);
    CHECK(k != NULL && strcmp(k, "video.video_mode") == 0);
    CHECK(check_saved(unset, detail, sizeof detail, 1) == 1);
    CHECK(strcmp(detail, "video.video_mode= (now pal)") == 0);
    CHECK(ico_config_set_string("video.video_mode", "") == 0);
    /* two values neither of which is the default: differ */
    CHECK(ico_config_set_string("variants.weapon", "mace") == 0);
    (void)ico_sim_keys_hash(t, sizeof t);
    CHECK(ico_config_set_string("variants.weapon", "sword") == 0);
    CHECK(check_saved(t, detail, sizeof detail, 1) == 1);
    CHECK(strcmp(detail, "variants.weapon=mace (now sword)") == 0);
    CHECK(ico_config_set_string("variants.weapon", "") == 0);
    ico_state_set_key_retired(NULL);
    ico_state_set_key_default(NULL);
}

/* what a load does about each key (sim_keys.h IcoSimKeyCarry): every key
   declares one; the ones the load puts back, the one a state keeps */
static void test_carry(void)
{
    static const char *const kFixup[] = {"game.language",
                                         "gameplay.developer_mode",
                                         "gameplay.door_fix",
                                         "gameplay.hold_type",
                                         "gameplay.hold_type_chosen",
                                         "variants.no_cutscene_look",
                                         "variants.ignore_cutscene_cameras",
                                         "variants.chain_swing_speed",
                                         "variants.chain_swing_damping"};
    char v[16];
    int i, n = 0, fixups = 0, kept = 0;

    for (i = 0; ICO_SIM_KEYS[i] != NULL; i++) {
        const int c = ico_sim_key_carry(ICO_SIM_KEYS[i]);
        size_t j;
        int listed_fixup = 0;

        n++;
        CHECK(c == ICO_SIM_CARRY_HARMLESS || c == ICO_SIM_CARRY_FIXUP || c == ICO_SIM_CARRY_KEPT);
        CHECK(strcmp(ico_sim_key_carry_name(c), "?") != 0);
        for (j = 0; j < sizeof kFixup / sizeof kFixup[0]; j++) {
            listed_fixup |= strcmp(kFixup[j], ICO_SIM_KEYS[i]) == 0;
        }
        if (c == ICO_SIM_CARRY_FIXUP) {
            fixups++;
        }
        if (c == ICO_SIM_CARRY_KEPT) {
            kept++;
            CHECK(strcmp(ICO_SIM_KEYS[i], "video.video_mode") == 0);
        }
        if (listed_fixup != (c == ICO_SIM_CARRY_FIXUP)) {
            printf("  %s: carry %s\n", ICO_SIM_KEYS[i], ico_sim_key_carry_name(c));
            CHECK(0);
        }
    }
    CHECK(n >= 21);
    CHECK(fixups == (int)(sizeof kFixup / sizeof kFixup[0]));
    CHECK(kept == 1);
    CHECK(ico_sim_key_carry("gameplay.mirror") == ICO_SIM_CARRY_HARMLESS);
    CHECK(ico_sim_key_carry("gameplay.zoom_type") == ICO_SIM_CARRY_HARMLESS &&
          ico_sim_key_carry("gameplay.camera_reset") == ICO_SIM_CARRY_HARMLESS &&
          ico_sim_key_carry("gameplay.yorda_look") == ICO_SIM_CARRY_HARMLESS &&
          ico_sim_key_carry("gameplay.zoom_keep_on_cut") == ICO_SIM_CARRY_HARMLESS &&
          ico_sim_key_carry("developer.keep_stage_settings") == ICO_SIM_CARRY_HARMLESS);
    CHECK(ico_sim_key_carry("gameplay.pit_time") == -1); /* retired */
    CHECK(ico_sim_key_carry("no.such") == -1 && ico_sim_key_carry(NULL) == -1);
    CHECK(strcmp(ico_sim_key_carry_name(ICO_SIM_CARRY_FIXUP), "fix-up") == 0 &&
          strcmp(ico_sim_key_carry_name(ICO_SIM_CARRY_KEPT), "kept") == 0 &&
          strcmp(ico_sim_key_carry_name(ICO_SIM_CARRY_HARMLESS), "harmless") == 0 &&
          strcmp(ico_sim_key_carry_name(7), "?") == 0);
    /* a saved text's value */
    CHECK(ico_sim_keys_value("a=1\ngameplay.developer_mode=true\nb=\n", "gameplay.developer_mode",
                             v, sizeof v) == 1 &&
          strcmp(v, "true") == 0);
    CHECK(ico_sim_keys_value("a=1\nb=\n", "b", v, sizeof v) == 1 && v[0] == '\0');
    CHECK(ico_sim_keys_value("a=1\nb=\n", "c", v, sizeof v) == 0 && v[0] == '\0');
    CHECK(ico_sim_keys_value("xa=1\n", "a", v, sizeof v) == 0);
    CHECK(ico_sim_keys_value("a=12345\n", "a", v, 3) == 1 && strcmp(v, "12") == 0);
    CHECK(ico_sim_keys_value(NULL, "a", v, sizeof v) == 0 && v[0] == '\0');
}

int main(int argc, char **argv)
{
    char toml[ICO_PATH_MAX];

    snprintf(toml, sizeof toml, "%s/sim-keys-test-absent.toml", argc > 1 ? argv[1] : ".");
    remove(toml);
    ico_config_reset(toml, "no-such.ini");
    test_list();
    test_text_and_hash();
    test_defaults(argc > 1 ? argv[1] : ".");
    test_retired();
    test_unset_is_default();
    test_carry();
    if (fails != 0) {
        printf("sim_keys_test: %d failure(s)\n", fails);
        return 1;
    }
    printf("sim_keys_test: ok\n");
    return 0;
}
