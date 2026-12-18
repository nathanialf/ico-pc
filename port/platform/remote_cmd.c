/*
 * port/platform/remote_cmd.c
 *
 * A release candidate's remote: the commands' parser and the helpers'
 * decisions (remote_cmd.h).  Pure C.
 */
#include "remote_cmd.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bench_held.h" /* held-at's moments */
#include "bench_plan.h" /* the bench's kinds */
#include "blind_ab.h"   /* blind-ab's run length */
#include "blind_rows.h" /* blind-ab's rows */

/* the pad word's bits (pad_script.h ICO_PAD_*), by name */
static const struct {
    const char *name;
    unsigned bit;
} k_buttons[] = {
    {"l2", 0x0001u},       {"r2", 0x0002u},     {"l1", 0x0004u},    {"r1", 0x0008u},
    {"triangle", 0x0010u}, {"circle", 0x0020u}, {"cross", 0x0040u}, {"square", 0x0080u},
    {"select", 0x0100u},   {"l3", 0x0200u},     {"r3", 0x0400u},    {"start", 0x0800u},
    {"up", 0x1000u},       {"right", 0x2000u},  {"down", 0x4000u},  {"left", 0x8000u},
};

static int blind_ab(int extra, char *const *arg, IcoRemoteCmd *out, char *why, size_t n);

static const char *const k_verbs[ICO_RV_COUNT] = {
    "?",          "ping",         "press",      "hold",       "release",    "stick",
    "idle",       "skip-opening", "title",      "play",       "skip",       "pause",
    "unpause",    "state-load",   "state-save", "bench-keep", "bench-file", "bench-run",
    "bench-stop", "snap",         "quit",       "new-game",   "bench-save", "frame-save",
    "held-at",    "held-worst",   "held-save",  "finger",     "drag",       "graphics-api",
    "blind-ab",   "asan-check",
};

/* a SPOT's control names: touch.h's ICO_TOUCH_B_* in order, then the stick
   and the look pad (remote_touch.c checks the order) */
static const char *const k_ctls[ICO_RSPOT_CTLS] = {
    "up", "down", "left", "right",  "cross", "circle", "square", "triangle", "l1",
    "r1", "l2",   "r2",   "select", "start", "l3",     "r3",     "stick",    "look",
};

static const struct {
    const char *name;
    int kind;
} k_kinds[] = {
    {"lamps-volume", ICO_BENCH_LAMPS_VOLUME},
    {"lamps", ICO_BENCH_LAMPS_PLAIN},
    {"dark", ICO_BENCH_DARK},
    {"sun", ICO_BENCH_SUN},
    {"pause", ICO_BENCH_PAUSE},
    {"boat", ICO_BENCH_BOAT},
    {"hall43", ICO_BENCH_HALL43},
    {"hall45", ICO_BENCH_HALL45},
    {"room3", ICO_BENCH_ROOM3},
    {"effects", ICO_BENCH_EFFECTS},
    {"play3", ICO_BENCH_PLAY3},
    {"deja", ICO_BENCH_DEJA},
    {"title", ICO_BENCH_TITLE},
};

const char *ico_remote_verb_name(int verb)
{
    return verb > 0 && verb < ICO_RV_COUNT ? k_verbs[verb] : "?";
}

int ico_remote_kind_from_name(const char *name)
{
    for (size_t i = 0; i < sizeof(k_kinds) / sizeof(k_kinds[0]); i++) {
        if (strcmp(name, k_kinds[i].name) == 0) {
            return k_kinds[i].kind;
        }
    }
    return -1;
}

const char *ico_remote_kind_name(int kind)
{
    for (size_t i = 0; i < sizeof(k_kinds) / sizeof(k_kinds[0]); i++) {
        if (k_kinds[i].kind == kind) {
            return k_kinds[i].name;
        }
    }
    return "?";
}

int ico_remote_buttons(const char *names, unsigned *mask, char *why, size_t n)
{
    char word[32];
    const char *p = names;

    *mask = 0;
    if (names == NULL || *names == '\0') {
        snprintf(why, n, "no button named");
        return -1;
    }
    while (*p != '\0') {
        const char *end = strchr(p, '+');
        const size_t len = end != NULL ? (size_t)(end - p) : strlen(p);
        size_t i;

        if (len == 0 || len >= sizeof(word)) {
            snprintf(why, n, "a button name is empty or too long in \"%s\"", names);
            return -1;
        }
        memcpy(word, p, len);
        word[len] = '\0';
        for (i = 0; i < sizeof(k_buttons) / sizeof(k_buttons[0]); i++) {
            if (strcmp(word, k_buttons[i].name) == 0) {
                *mask |= k_buttons[i].bit;
                break;
            }
        }
        if (i == sizeof(k_buttons) / sizeof(k_buttons[0])) {
            snprintf(why, n,
                     "no button \"%s\" (cross, circle, square, triangle, start, select, "
                     "l1, r1, l2, r2, l3, r3, up, down, left, right)",
                     word);
            return -1;
        }
        p += len;
        if (*p == '+') {
            p++;
            if (*p == '\0') {
                snprintf(why, n, "a '+' with no button after it in \"%s\"", names);
                return -1;
            }
        }
    }
    return 0;
}

const char *ico_remote_buttons_words(unsigned mask, char *buf, size_t n)
{
    size_t at = 0;

    if (n == 0) {
        return buf;
    }
    buf[0] = '\0';
    for (size_t i = 0; i < sizeof(k_buttons) / sizeof(k_buttons[0]); i++) {
        if ((mask & k_buttons[i].bit) != 0 && at < n) {
            const int w = snprintf(buf + at, n - at, "%s%s", at ? "+" : "", k_buttons[i].name);
            at = w > 0 ? at + (size_t)w : at;
        }
    }
    if (buf[0] == '\0') {
        snprintf(buf, n, "none");
    }
    return buf;
}

/* a decimal number lo .. hi in the whole text: 0 and *v, -1 */
static int number(const char *text, unsigned long lo, unsigned long hi, unsigned long *v)
{
    char *end = NULL;
    unsigned long x;

    if (text == NULL || !isdigit((unsigned char)text[0])) {
        return -1;
    }
    x = strtoul(text, &end, 10);
    if (end == NULL || *end != '\0' || x < lo || x > hi) {
        return -1;
    }
    *v = x;
    return 0;
}

int ico_remote_stick(const char *dir, unsigned char *x, unsigned char *y)
{
    static const struct {
        const char *name;
        unsigned char x, y;
    } k_dirs[] = {
        {"centre", 128, 128}, {"up", 128, 0},        {"down", 128, 255},
        {"left", 0, 128},     {"right", 255, 128},   {"up-left", 0, 0},
        {"up-right", 255, 0}, {"down-left", 0, 255}, {"down-right", 255, 255},
    };

    const char *comma;

    for (size_t i = 0; i < sizeof(k_dirs) / sizeof(k_dirs[0]); i++) {
        if (strcmp(dir, k_dirs[i].name) == 0) {
            *x = k_dirs[i].x;
            *y = k_dirs[i].y;
            return 0;
        }
    }
    comma = strchr(dir, ',');
    if (comma != NULL && (size_t)(comma - dir) < 8) {
        char a[8];
        unsigned long vx, vy;

        memcpy(a, dir, (size_t)(comma - dir));
        a[comma - dir] = '\0';
        if (number(a, 0, 255, &vx) == 0 && number(comma + 1, 0, 255, &vy) == 0) {
            *x = (unsigned char)vx;
            *y = (unsigned char)vy;
            return 0;
        }
    }
    return -1;
}

const char *ico_remote_spot_ctl_name(int ctl)
{
    return ctl >= 0 && ctl < ICO_RSPOT_CTLS ? k_ctls[ctl] : "?";
}

/* a number with an optional sign and point in the whole text: 0 and *v */
static int real(const char *text, float *v)
{
    char *end = NULL;
    const char *p = text;
    float x;

    if (*p == '+' || *p == '-') {
        p++;
    }
    if (!isdigit((unsigned char)*p) && !(*p == '.' && isdigit((unsigned char)p[1]))) {
        return -1;
    }
    x = strtof(text, &end);
    if (end == NULL || *end != '\0' || !(x == x)) {
        return -1;
    }
    *v = x;
    return 0;
}

/* "A,B" split into its two numbers' texts (each under 16 bytes): 0 */
static int pair(const char *text, char a[16], char b[16])
{
    const char *comma = strchr(text, ',');
    size_t la, lb;

    if (comma == NULL || strchr(comma + 1, ',') != NULL) {
        return -1;
    }
    la = (size_t)(comma - text);
    lb = strlen(comma + 1);
    if (la == 0 || lb == 0 || la >= 16 || lb >= 16) {
        return -1;
    }
    memcpy(a, text, la);
    a[la] = '\0';
    memcpy(b, comma + 1, lb + 1);
    return 0;
}

int ico_remote_spot(const char *text, IcoRemoteSpot *out, char *why, size_t n)
{
    char a[16], b[16];

    memset(out, 0, sizeof(*out));
    if (text == NULL || *text == '\0') {
        snprintf(why, n, "no SPOT");
        return -1;
    }
    if (isalpha((unsigned char)text[0])) {
        const char *colon = strchr(text, ':');
        const size_t len = colon != NULL ? (size_t)(colon - text) : strlen(text);

        for (int i = 0; i < ICO_RSPOT_CTLS; i++) {
            if (strlen(k_ctls[i]) == len && strncmp(text, k_ctls[i], len) == 0) {
                out->kind = ICO_RSPOT_CTL;
                out->ctl = i;
                break;
            }
        }
        if (out->kind != ICO_RSPOT_CTL) {
            snprintf(why, n,
                     "no touch control \"%.*s\" (up, down, left, right, cross, circle, square, "
                     "triangle, l1, r1, l2, r2, select, start, l3, r3, stick, look)",
                     (int)(len < 32 ? len : 32), text);
            return -1;
        }
        if (colon != NULL &&
            (pair(colon + 1, a, b) != 0 || real(a, &out->x) != 0 || real(b, &out->y) != 0 ||
             out->x < -ICO_RSPOT_OFFSET_MAX || out->x > ICO_RSPOT_OFFSET_MAX ||
             out->y < -ICO_RSPOT_OFFSET_MAX || out->y > ICO_RSPOT_OFFSET_MAX)) {
            snprintf(why, n,
                     "a control's offset is NAME:DX,DY, each -4 .. 4 of its radius, not \"%s\"",
                     text);
            out->kind = ICO_RSPOT_NONE;
            return -1;
        }
        return 0;
    }
    if (pair(text, a, b) != 0 || real(a, &out->x) != 0 || real(b, &out->y) != 0 || out->x < 0.0f ||
        out->y < 0.0f) {
        snprintf(why, n,
                 "SPOT is X,Y (fractions 0 .. 1 of the window, or its pixels) or a touch "
                 "control's name, not \"%s\"",
                 text);
        return -1;
    }
    if (strchr(text, '.') != NULL) {
        if (out->x > 1.0f || out->y > 1.0f) {
            snprintf(why, n, "fractions of the window are 0 .. 1 (\"%s\")", text);
            return -1;
        }
        out->kind = ICO_RSPOT_FRAC;
        return 0;
    }
    if (out->x > 65535.0f || out->y > 65535.0f) {
        snprintf(why, n, "window pixels are 0 .. 65535 (\"%s\")", text);
        return -1;
    }
    out->kind = ICO_RSPOT_PX;
    return 0;
}

const char *ico_remote_spot_words(const IcoRemoteSpot *s, char *buf, size_t n)
{
    switch (s->kind) {
    case ICO_RSPOT_FRAC:
        snprintf(buf, n, "%.3f,%.3f", (double)s->x, (double)s->y);
        break;
    case ICO_RSPOT_PX:
        snprintf(buf, n, "%.0f,%.0f px", (double)s->x, (double)s->y);
        break;
    case ICO_RSPOT_CTL:
        if (s->x != 0.0f || s->y != 0.0f) {
            snprintf(buf, n, "%s:%g,%g", ico_remote_spot_ctl_name(s->ctl), (double)s->x,
                     (double)s->y);
        } else {
            snprintf(buf, n, "%s", ico_remote_spot_ctl_name(s->ctl));
        }
        break;
    default:
        snprintf(buf, n, "none");
        break;
    }
    return buf;
}

#define ARGS_MAX 6

/* bench-file's and frame-save's NAME: a plain name in the remote folder (no
   folder part, no hidden file) ending in .rddump, the frame files' ending */
static int frame_name(const char *nm, IcoRemoteCmd *out, char *why, size_t n)
{
    const size_t nl = strlen(nm);

    if (nl >= sizeof(out->name) || nl < 8 || strchr(nm, '/') != NULL || strchr(nm, '\\') != NULL ||
        nm[0] == '.' || strcmp(nm + nl - 7, ".rddump") != 0) {
        snprintf(why, n,
                 "NAME is a file name ending in .rddump in the remote folder, with no folder "
                 "part");
        return -1;
    }
    memcpy(out->name, nm, nl + 1);
    return 1;
}

int ico_remote_parse_line(const char *line, IcoRemoteCmd *out, char *why, size_t n)
{
    char buf[ICO_REMOTE_LINE_MAX];
    char *arg[ARGS_MAX + 1];
    int argc = 0;
    size_t len;
    unsigned long v;
    char *p;

    memset(out, 0, sizeof(*out));
    why[0] = '\0';
    len = strlen(line);
    while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) {
        len--;
    }
    if (len >= sizeof(buf)) {
        snprintf(why, n, "the line is longer than %d bytes", ICO_REMOTE_LINE_MAX - 1);
        return -1;
    }
    memcpy(buf, line, len);
    buf[len] = '\0';
    if ((p = strchr(buf, '#')) != NULL) {
        *p = '\0';
    }
    p = buf;
    while (argc <= ARGS_MAX) {
        while (*p == ' ' || *p == '\t') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        arg[argc++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t') {
            p++;
        }
        if (*p != '\0') {
            *p++ = '\0';
        }
    }
    if (argc == 0) {
        return 0;
    }
    if (number(arg[0], 1, 2147483647ul, &v) != 0) {
        snprintf(why, n, "no command id (a number 1 .. 2147483647) first: \"%s\"", arg[0]);
        return -1;
    }
    out->id = (uint32_t)v;
    if (argc > ARGS_MAX) {
        snprintf(why, n, "too many words");
        return -1;
    }
    if (argc < 2) {
        snprintf(why, n, "no verb after the id");
        return -1;
    }
    for (int i = 1; i < argc; i++) {
        const size_t at = strlen(out->text);
        snprintf(out->text + at, sizeof(out->text) - at, "%s%s", i > 1 ? " " : "", arg[i]);
    }
    for (int i = 1; i < ICO_RV_COUNT; i++) {
        if (strcmp(arg[1], k_verbs[i]) == 0) {
            out->verb = i;
            break;
        }
    }
    const int extra = argc - 2; /* the arguments after the verb */
    switch (out->verb) {
    case ICO_RV_PING:
    case ICO_RV_RELEASE:
    case ICO_RV_SKIP_OPENING:
    case ICO_RV_PAUSE:
    case ICO_RV_UNPAUSE:
    case ICO_RV_BENCH_STOP:
    case ICO_RV_BENCH_SAVE:
    case ICO_RV_HELD_WORST:
    case ICO_RV_HELD_SAVE:
    case ICO_RV_SNAP:
    case ICO_RV_QUIT:
        if (extra != 0) {
            snprintf(why, n, "%s takes no argument", arg[1]);
            return -1;
        }
        out->ticks =
            out->verb == ICO_RV_PAUSE || out->verb == ICO_RV_UNPAUSE ? ICO_REMOTE_HELPER_TICKS : 0;
        return 1;
    case ICO_RV_BENCH_RUN:
        /* ROWS: the rows each frame times beside its baseline (bench_rows.h) */
        if (extra > 1) {
            snprintf(why, n, "bench-run [ROWS]: ROWS is one word (items joined by '+' or ',')");
            return -1;
        }
        if (ico_bench_rows_parse(extra == 1 ? arg[2] : NULL, &out->rowSel, why, n) != 0) {
            return -1;
        }
        if (extra == 1 && out->rowSel.any) {
            snprintf(out->rows, sizeof(out->rows), "%s", arg[2]);
        }
        return 1;
    case ICO_RV_PRESS:
    case ICO_RV_HOLD:
        if (extra < 1 || extra > (out->verb == ICO_RV_PRESS ? 2 : 1)) {
            snprintf(why, n, out->verb == ICO_RV_PRESS ? "press BUTTONS [TICKS]" : "hold BUTTONS");
            return -1;
        }
        if (ico_remote_buttons(arg[2], &out->buttons, why, n) != 0) {
            return -1;
        }
        out->ticks = out->verb == ICO_RV_HOLD ? 0u : ICO_REMOTE_TICKS_DEFAULT;
        if (extra == 2) {
            if (number(arg[3], 1, ICO_REMOTE_TICKS_MAX, &v) != 0) {
                snprintf(why, n, "TICKS is a number 1 .. %u, not \"%s\"", ICO_REMOTE_TICKS_MAX,
                         arg[3]);
                return -1;
            }
            out->ticks = (unsigned)v;
        }
        return 1;
    case ICO_RV_STICK:
        if (extra < 2 || extra > 3 || (strcmp(arg[2], "l") != 0 && strcmp(arg[2], "r") != 0)) {
            snprintf(why, n, "stick l|r DIR|X,Y [TICKS]");
            return -1;
        }
        out->stick = arg[2][0] == 'r';
        if (ico_remote_stick(arg[3], &out->x, &out->y) != 0) {
            snprintf(why, n,
                     "no stick direction \"%s\" (up, down, left, right, up-left, up-right, "
                     "down-left, down-right, centre, or X,Y 0 .. 255)",
                     arg[3]);
            return -1;
        }
        out->ticks = ICO_REMOTE_TICKS_DEFAULT;
        if (extra == 3) {
            if (number(arg[4], 1, ICO_REMOTE_TICKS_MAX, &v) != 0) {
                snprintf(why, n, "TICKS is a number 1 .. %u, not \"%s\"", ICO_REMOTE_TICKS_MAX,
                         arg[4]);
                return -1;
            }
            out->ticks = (unsigned)v;
        }
        return 1;
    case ICO_RV_IDLE:
        if (extra != 1 || number(arg[2], 1, ICO_REMOTE_TICKS_MAX, &v) != 0) {
            snprintf(why, n, "idle TICKS (1 .. %u)", ICO_REMOTE_TICKS_MAX);
            return -1;
        }
        out->ticks = (unsigned)v;
        return 1;
    case ICO_RV_TITLE:
    case ICO_RV_PLAY:
    case ICO_RV_NEW_GAME:
    case ICO_RV_SKIP:
        out->ticks = ICO_REMOTE_HELPER_TICKS;
        if (extra > 1) {
            snprintf(why, n, "%s [TICKS]", arg[1]);
            return -1;
        }
        if (extra == 1) {
            if (number(arg[2], 1, ICO_REMOTE_HELPER_TICKS_MAX, &v) != 0) {
                snprintf(why, n, "TICKS is a number 1 .. %u, not \"%s\"",
                         ICO_REMOTE_HELPER_TICKS_MAX, arg[2]);
                return -1;
            }
            out->ticks = (unsigned)v;
        }
        return 1;
    case ICO_RV_STATE_LOAD:
    case ICO_RV_STATE_SAVE:
        if (extra != 1 || number(arg[2], 1, 4, &v) != 0) {
            snprintf(why, n, "%s SLOT (1 .. 4)", arg[1]);
            return -1;
        }
        out->slot = (int)v;
        return 1;
    case ICO_RV_HELD_AT: {
        IcoHeldAt at[ICO_HELD_AT_MAX];
        if (extra != 1) {
            snprintf(why, n, "held-at STAGE:TICK[,STAGE:TICK...] (one word)");
            return -1;
        }
        if (ico_held_at_read(arg[2], at, ICO_HELD_AT_MAX, why, n) < 0) {
            return -1;
        }
        snprintf(out->list, sizeof(out->list), "%s", arg[2]);
        return 1;
    }
    case ICO_RV_FINGER: {
        static const char *const moves[3] = {"down", "move", "up"};
        if (extra < 2 || extra > 3 || number(arg[2], 1, ICO_REMOTE_FINGERS, &v) != 0) {
            snprintf(why, n, "finger ID down|move SPOT, finger ID up (ID 1 .. %d)",
                     ICO_REMOTE_FINGERS);
            return -1;
        }
        out->finger = (int)v;
        out->touch = -1;
        for (int i = 0; i < 3; i++) {
            if (strcmp(arg[3], moves[i]) == 0) {
                out->touch = i;
            }
        }
        if (out->touch < 0 || (out->touch == ICO_RF_UP) != (extra == 2)) {
            snprintf(why, n, "finger ID down|move SPOT, finger ID up (ID 1 .. %d)",
                     ICO_REMOTE_FINGERS);
            return -1;
        }
        if (out->touch != ICO_RF_UP && ico_remote_spot(arg[4], &out->spot[0], why, n) != 0) {
            return -1;
        }
        return 1;
    }
    case ICO_RV_DRAG:
        if (extra < 3 || extra > 4) {
            snprintf(why, n, "drag SPOT SPOT TICKS [HOLD]");
            return -1;
        }
        if (ico_remote_spot(arg[2], &out->spot[0], why, n) != 0 ||
            ico_remote_spot(arg[3], &out->spot[1], why, n) != 0) {
            return -1;
        }
        if (number(arg[4], 1, ICO_REMOTE_TICKS_MAX, &v) != 0) {
            snprintf(why, n, "TICKS is a number 1 .. %u, not \"%s\"", ICO_REMOTE_TICKS_MAX, arg[4]);
            return -1;
        }
        out->ticks = (unsigned)v;
        out->hold = ICO_REMOTE_HOLD_DEFAULT;
        if (extra == 4) {
            if (number(arg[5], 0, ICO_REMOTE_TICKS_MAX, &v) != 0) {
                snprintf(why, n, "HOLD is a number 0 .. %u, not \"%s\"", ICO_REMOTE_TICKS_MAX,
                         arg[5]);
                return -1;
            }
            out->hold = (unsigned)v;
        }
        return 1;
    case ICO_RV_FRAME_SAVE:
        if (extra != 1) {
            snprintf(why, n, "frame-save NAME");
            return -1;
        }
        return frame_name(arg[2], out, why, n);
    case ICO_RV_GRAPHICS_API: {
        /* a renderer's config name (the Graphics API row's: vulkan, opengles,
           ...), keep or revert; the window says whether the build has it */
        size_t len = extra == 1 ? strlen(arg[2]) : 0;
        int ok = len > 0 && len < ICO_REMOTE_API_MAX;
        for (size_t i = 0; ok && i < len; i++) {
            ok = (arg[2][i] >= 'a' && arg[2][i] <= 'z') || (arg[2][i] >= '0' && arg[2][i] <= '9');
        }
        if (!ok) {
            snprintf(why, n, "graphics-api NAME|keep|revert (NAME: vulkan, opengles, opengl, ...)");
            return -1;
        }
        snprintf(out->name, sizeof(out->name), "%s", arg[2]);
        return 1;
    }
    case ICO_RV_BLIND_AB:
        return blind_ab(extra, arg, out, why, n);
    case ICO_RV_ASAN_CHECK:
        /* the heap, or the game's own blocks in the arena (the window
           refuses both outside the sanitizer build) */
        if (extra != 1 || (strcmp(arg[2], "heap") != 0 && strcmp(arg[2], "arena") != 0)) {
            snprintf(why, n, "asan-check heap|arena");
            return -1;
        }
        snprintf(out->name, sizeof(out->name), "%s", arg[2]);
        return 1;
    case ICO_RV_BENCH_KEEP:
    case ICO_RV_BENCH_FILE:
        if (extra != (out->verb == ICO_RV_BENCH_KEEP ? 1 : 2)) {
            snprintf(why, n,
                     out->verb == ICO_RV_BENCH_KEEP ? "bench-keep KIND" : "bench-file KIND NAME");
            return -1;
        }
        if ((out->kind = ico_remote_kind_from_name(arg[2])) < 0) {
            snprintf(why, n,
                     "no frame kind \"%s\" (lamps-volume, lamps, dark, sun, pause, boat, hall43, "
                     "hall45, room3, effects, play3, deja)",
                     arg[2]);
            return -1;
        }
        if (out->verb == ICO_RV_BENCH_FILE) {
            return frame_name(arg[3], out, why, n);
        }
        return 1;
    default:
        snprintf(why, n, "no verb \"%s\"", arg[1]);
        return -1;
    }
}

int ico_remote_press_script(char *out, size_t n, unsigned from, unsigned buttons,
                            const unsigned char sticks[4], unsigned ticks, unsigned rest,
                            unsigned *end)
{
    int w;

    if (ticks == 0) {
        w = snprintf(out, n, "%u %x %u %u %u %u\n", from, buttons & 0xFFFFu, sticks[0], sticks[1],
                     sticks[2], sticks[3]);
        *end = from;
        return w;
    }
    w = snprintf(out, n, "%u %x %u %u %u %u\n%u %x\n", from, buttons & 0xFFFFu, sticks[0],
                 sticks[1], sticks[2], sticks[3], from + ticks, rest & 0xFFFFu);
    *end = from + ticks;
    return w;
}

int ico_remote_env_line(const char *line, char name[ICO_REMOTE_ENV_MAX],
                        char value[ICO_REMOTE_ENV_MAX], char *why, size_t n)
{
    static const char *const prefixes[] = {"ICO_VK_", "ICO_RD_", "ICO_RHI_"};
    size_t a = 0, len, eq;
    int ok = 0;

    name[0] = value[0] = '\0';
    while (line[a] == ' ' || line[a] == '\t') {
        a++;
    }
    len = strcspn(line + a, "\r\n");
    while (len > 0 && (line[a + len - 1] == ' ' || line[a + len - 1] == '\t')) {
        len--;
    }
    if (len == 0 || line[a] == '#') {
        return 0;
    }
    eq = 0;
    while (eq < len && line[a + eq] != '=') {
        eq++;
    }
    if (eq == len || eq == 0 || eq >= ICO_REMOTE_ENV_MAX || len - eq - 1 == 0 ||
        len - eq - 1 >= ICO_REMOTE_ENV_MAX) {
        snprintf(why, n, "not NAME=VALUE (each 1 to %d characters)", ICO_REMOTE_ENV_MAX - 1);
        return -1;
    }
    memcpy(name, line + a, eq);
    name[eq] = '\0';
    memcpy(value, line + a + eq + 1, len - eq - 1);
    value[len - eq - 1] = '\0';
    for (size_t i = 0; i < sizeof(prefixes) / sizeof(prefixes[0]); i++) {
        const size_t p = strlen(prefixes[i]);
        if (strncmp(name, prefixes[i], p) == 0 && name[p] != '\0') {
            ok = 1;
        }
    }
    for (size_t i = 0; ok && name[i] != '\0'; i++) {
        const char c = name[i];
        ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
    }
    if (!ok) {
        snprintf(why, n, "%s is not a renderer or backend switch (ICO_VK_, ICO_RD_ or ICO_RHI_)",
                 name);
        name[0] = value[0] = '\0';
        return -1;
    }
    for (size_t i = 0; value[i] != '\0'; i++) {
        const char c = value[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
              strchr("_.,:+-", c) != NULL)) {
            snprintf(why, n, "%s's value is not one word of letters, digits and _.,:+-", name);
            name[0] = value[0] = '\0';
            return -1;
        }
    }
    return 1;
}

int ico_remote_file_complete(const char *text, size_t len)
{
    return text != NULL && len > 0 && text[len - 1] == '\n';
}

uint32_t ico_remote_file_id(const char *name)
{
    unsigned long v;
    char digits[16];
    size_t len;

    if (strncmp(name, "cmd-", 4) != 0) {
        return 0;
    }
    len = strlen(name);
    if (len < 9 || strcmp(name + len - 4, ".txt") != 0 || len - 8 >= sizeof(digits)) {
        return 0;
    }
    memcpy(digits, name + 4, len - 8);
    digits[len - 8] = '\0';
    if (number(digits, 1, 2147483647ul, &v) != 0) {
        return 0;
    }
    return (uint32_t)v;
}

/* ---------------------------------------------------------- the helpers */

int ico_remote_control(int titleStage, int playLayout, int movie, int loading, int paused, int boy)
{
    return !titleStage && playLayout && !movie && !loading && !paused && boy;
}

int ico_remote_go(int verb, const IcoRemoteSeen *s, const char **why)
{
    const char *w = NULL;
    int r = ICO_RG_WAIT;

    switch (verb) {
    case ICO_RV_TITLE:
        if (s->boot) {
            w = "the boot: before the game's first stage (the title's)";
        } else if (s->attract) {
            r = s->movie ? ICO_RG_START : ICO_RG_WAIT;
            w = s->movie ? "the attract movie (the title timed out): START back to the title"
                         : "the title timed out: the attract movie begins";
        } else if (!s->titleStage) {
            r = ICO_RG_FAILED;
            w = "not at the title (the game is past it: quit and start again)";
        } else if (s->titleMenu) {
            r = ICO_RG_DONE;
            w = "the title menu is up";
        } else if (s->movie || s->sceneLayout) {
            r = ICO_RG_START;
            w = "the opening or the attract movie: START";
        } else if (s->loading) {
            w = "loading";
        } else {
            r = ICO_RG_MENU;
            w = "a screen of the title";
        }
        break;
    case ICO_RV_PLAY:
    case ICO_RV_SKIP:
        if (s->control) {
            r = ICO_RG_DONE;
            w = "the boy is in play";
        } else if (s->titleStage) {
            if (verb == ICO_RV_SKIP) {
                r = ICO_RG_FAILED;
                w = "at the title (play starts a new game)";
            } else if (s->movie || s->sceneLayout) {
                r = ICO_RG_START;
                w = "the opening or the attract movie: START";
            } else if (s->loading) {
                w = "loading";
            } else {
                r = ICO_RG_MENU;
                w = "the title's screens: towards New Game";
            }
        } else if (s->loading) {
            w = "loading";
        } else if (s->movie || s->sceneLayout) {
            r = ICO_RG_START;
            w = "a scene or a movie: START";
        } else if (s->pauseLayout) {
            r = ICO_RG_START;
            w = "the pause menu: START";
        } else {
            w = "waiting for play";
        }
        break;
    case ICO_RV_NEW_GAME:
        /* the title's screens alone: nothing once the game left the title
           for the new game, so its scenes play untouched; the attract movie
           the title times out into (its own stage) is not the new game: START
           skips it back to the title, as a player's press would; the boot
           before the first stage is not past the title */
        if (s->boot) {
            w = "the boot: before the game's first stage (the title's)";
        } else if (s->attract) {
            r = s->movie ? ICO_RG_START : ICO_RG_WAIT;
            w = s->movie ? "the attract movie (the title timed out): START back to the title"
                         : "the title timed out: the attract movie begins";
        } else if (!s->titleStage) {
            r = ICO_RG_DONE;
            w = "the game left the title (the new game began)";
        } else if (s->movie || s->sceneLayout) {
            r = ICO_RG_START;
            w = "the opening or the attract movie: START";
        } else if (s->loading) {
            w = "loading";
        } else {
            r = ICO_RG_MENU;
            w = "the title's screens: towards New Game";
        }
        break;
    case ICO_RV_PAUSE:
        if (s->pauseLayout) {
            r = ICO_RG_DONE;
            w = "the pause menu is up";
        } else if (s->control) {
            r = ICO_RG_START;
            w = "in play: START";
        } else if (s->titleStage) {
            r = ICO_RG_FAILED;
            w = "at the title: no pause menu there";
        } else {
            w = "waiting for play (a scene, a load)";
        }
        break;
    case ICO_RV_UNPAUSE:
        if (!s->pauseLayout) {
            r = ICO_RG_DONE;
            w = "the pause menu is not up";
        } else {
            r = ICO_RG_START;
            w = "the pause menu: START";
        }
        break;
    default:
        r = ICO_RG_FAILED;
        w = "not a helper";
        break;
    }
    if (why != NULL) {
        *why = w;
    }
    return r;
}

/* blind-ab NAME [SECONDS] / blind-ab stop: NAME a row of blind_rows.h */
#define BLIND_ROW_NAME(name, a, b, fn) name,

static int blind_ab(int extra, char *const *arg, IcoRemoteCmd *out, char *why, size_t n)
{
    static const char *const rows[] = {ICO_BLIND_ROWS(BLIND_ROW_NAME)};
    unsigned long v = ICO_BLIND_SECONDS_DEFAULT;
    char names[128] = "";
    size_t i;

    if (extra < 1 || extra > 2 || (strcmp(arg[2], "stop") == 0 && extra != 1)) {
        snprintf(why, n, "blind-ab NAME [SECONDS] or blind-ab stop");
        return -1;
    }
    snprintf(out->name, sizeof(out->name), "%s", arg[2]);
    if (strcmp(arg[2], "stop") == 0) {
        out->seconds = 0;
        return 1;
    }
    for (i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
        if (strcmp(arg[2], rows[i]) == 0) {
            break;
        }
    }
    if (i == sizeof(rows) / sizeof(rows[0])) {
        for (i = 0; i < sizeof(rows) / sizeof(rows[0]); i++) {
            const size_t at = strlen(names);
            snprintf(names + at, sizeof(names) - at, "%s%s", i ? ", " : "", rows[i]);
        }
        snprintf(why, n, "no blind test row \"%s\" (%s)", arg[2], names);
        return -1;
    }
    if (extra == 2 && number(arg[3], ICO_BLIND_SECONDS_MIN, ICO_BLIND_SECONDS_MAX, &v) != 0) {
        snprintf(why, n, "SECONDS is a number %u .. %u, not \"%s\"", ICO_BLIND_SECONDS_MIN,
                 ICO_BLIND_SECONDS_MAX, arg[3]);
        return -1;
    }
    out->seconds = (unsigned)v;
    return 1;
}
