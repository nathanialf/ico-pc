/*
 * port/platform/start_guard.c
 *
 * Starts that end before their first picture: the pure part
 * (start_guard.h).
 */
#include "start_guard.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_name(char *dst, const char *src, size_t n)
{
    size_t k = 0;
    while (src != NULL && src[k] != '\0' && k + 1 < START_GUARD_NAME_MAX && k < n) {
        const char c = src[k];
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
            break;
        }
        dst[k] = c;
        k++;
    }
    dst[k] = '\0';
}

/* the word after head in text, as a name ("" none) */
static int name_after(const char *text, const char *head, char *out)
{
    const char *p = strstr(text, head);
    out[0] = '\0';
    if (p == NULL) {
        return 0;
    }
    p += strlen(head);
    copy_name(out, p, strcspn(p, " ("));
    return out[0] != '\0';
}

void start_guard_classify(const LastRunFacts *f, int stillRunning, StartEnd *out)
{
    static const char starting[] = "starting: ";
    memset(out, 0, sizeof *out);
    if (f == NULL || !f->found) {
        return;
    }
    out->known = 1;
    if (f->phase != LAST_RUN_PHASE_STARTING) {
        /* the start-up set, a self-test, the game, a picture, play: past
           the window and the renderer (the set's own ends have their own
           steps, diag_host.h) */
        out->passed = f->phase != LAST_RUN_PHASE_UNKNOWN;
        return;
    }
    if (!stillRunning && f->end != LAST_RUN_END_RUNNING && f->end != LAST_RUN_END_CRASH &&
        f->end != LAST_RUN_END_UNKNOWN) {
        /* a clean end, a loss, a hang, the watchdog: not this file's */
        out->passed = f->end == LAST_RUN_END_CLEAN;
        return;
    }
    const char *v = f->value[LAST_RUN_PHASE];
    if (f->state[LAST_RUN_PHASE] != LAST_RUN_SLOT_READ ||
        strncmp(v, starting, sizeof starting - 1) != 0) {
        return;
    }
    if (!stillRunning && f->end == LAST_RUN_END_UNKNOWN &&
        f->state[LAST_RUN_END] == LAST_RUN_SLOT_READ) {
        /* an end someone asked for (end_watch.c's words): the terminal
           closed, Ctrl+C, the session's logout; no failed start */
        static const char *const asked[] = {"ended by SIGTERM ", "ended by SIGINT ",
                                            "ended by SIGHUP ", "ended by SIGQUIT "};
        for (size_t i = 0; i < sizeof asked / sizeof asked[0]; i++) {
            if (strncmp(f->value[LAST_RUN_END], asked[i], strlen(asked[i])) == 0) {
                out->requested = 1;
                return;
            }
        }
    }
    v += sizeof starting - 1;
    /* last_run.c writes a "window: start: " step without that head */
    static const char head[] = "window: start: ";
    if (strncmp(v, head, sizeof head - 1) == 0) {
        v += sizeof head - 1;
    }
    if (name_after(v, &START_GUARD_STEP_DISPLAY[sizeof head - 1], out->name)) {
        out->at = START_AT_DISPLAY;
    } else if (name_after(v, "creating the ", out->name) ||
               name_after(v, "starting the renderer on ", out->name)) {
        if (stillRunning) {
            /* still making its window or renderer: a cold start can take a
               minute or more there (shaders on a processor-drawn computer);
               a second launch meanwhile is no failed start */
            out->stillStarting = 1;
        } else {
            out->at = START_AT_RENDERER;
        }
    }
}

int start_guard_parse(const char *text, StartGuardState *s)
{
    memset(s, 0, sizeof *s);
    while (text != NULL && *text != '\0') {
        const size_t len = strcspn(text, "\n");
        char line[32 + START_GUARD_VERSION_MAX], key[32], name[32];
        int count = 0;
        snprintf(line, sizeof line, "%.*s", (int)(len < sizeof line - 1 ? len : sizeof line - 1),
                 text);
        text += len;
        if (*text == '\n') {
            text++;
        }
        if (line[0] == '#') {
            continue;
        }
        const int got = sscanf(line, "%31s %31s %d", key, name, &count);
        if (got < 2) {
            continue;
        }
        if (count < 0 || count > 1000) {
            count = 0;
        }
        if (strcmp(key, "display") == 0 && got == 3) {
            copy_name(s->displayName, name, sizeof name);
            s->displayCount = s->displayName[0] != '\0' ? count : 0;
        } else if (strcmp(key, "renderer") == 0 && got == 3) {
            copy_name(s->rendererName, name, sizeof name);
            s->rendererCount = s->rendererName[0] != '\0' ? count : 0;
        } else if (strcmp(key, "display_worked") == 0) {
            copy_name(s->displayWorked, name, sizeof name);
        } else if (strcmp(key, "renderer_avoid") == 0) {
            copy_name(s->rendererAvoid, name, sizeof name);
        } else if (strcmp(key, "version") == 0) {
            /* the rest of the line, spaces included */
            const char *v = line + strcspn(line, " ");
            v += strspn(v, " ");
            snprintf(s->version, sizeof s->version, "%s", v);
        }
    }
    return 0;
}

size_t start_guard_format(const StartGuardState *s, char *out, size_t size)
{
    int n = snprintf(out, size,
                     "# ico-pc: starts that ended before their first picture "
                     "(port/platform/start_guard.h); delete this file to forget them\n");
    if (s->displayName[0] != '\0' && s->displayCount > 0 && n >= 0 && (size_t)n < size) {
        n +=
            snprintf(out + n, size - (size_t)n, "display %s %d\n", s->displayName, s->displayCount);
    }
    if (s->rendererName[0] != '\0' && s->rendererCount > 0 && n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n, "renderer %s %d\n", s->rendererName,
                      s->rendererCount);
    }
    if (s->displayWorked[0] != '\0' && n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n, "display_worked %s\n", s->displayWorked);
    }
    if (s->rendererAvoid[0] != '\0' && n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n, "renderer_avoid %s\n", s->rendererAvoid);
    }
    if (s->version[0] != '\0' && n >= 0 && (size_t)n < size) {
        n += snprintf(out + n, size - (size_t)n, "version %s\n", s->version);
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < size ? (size_t)n : size - 1;
}

void start_guard_count(StartGuardState *s, const StartEnd *e)
{
    if (!e->known) {
        return;
    }
    if (e->passed) {
        s->displayCount = 0;
        s->rendererCount = 0;
        return;
    }
    if (e->at == START_AT_DISPLAY) {
        if (strcmp(s->displayName, e->name) == 0) {
            s->displayCount++;
        } else {
            snprintf(s->displayName, sizeof s->displayName, "%s", e->name);
            s->displayCount = 1;
        }
        s->rendererCount = 0;
    } else if (e->at == START_AT_RENDERER) {
        if (strcmp(s->rendererName, e->name) == 0) {
            s->rendererCount++;
        } else {
            snprintf(s->rendererName, sizeof s->rendererName, "%s", e->name);
            s->rendererCount = 1;
        }
        s->displayCount = 0; /* the display came up */
    }
}

int start_guard_version(StartGuardState *s, const char *now, char *was)
{
    char v[START_GUARD_VERSION_MAX];
    size_t k = 0;
    int had = 0;
    if (was != NULL) {
        was[0] = '\0';
    }
    if (now == NULL || now[0] == '\0') {
        return 0;
    }
    /* as the file keeps it: one line, no leading or trailing blanks */
    now += strspn(now, " \t");
    while (now[k] != '\0' && now[k] != '\n' && now[k] != '\r' && k + 1 < sizeof v) {
        v[k] = now[k];
        k++;
    }
    while (k > 0 && (v[k - 1] == ' ' || v[k - 1] == '\t')) {
        k--;
    }
    v[k] = '\0';
    if (v[0] == '\0' || strcmp(s->version, v) == 0) {
        return 0;
    }
    if (s->rendererAvoid[0] != '\0') {
        had = 1;
        if (was != NULL) {
            snprintf(was, START_GUARD_NAME_MAX, "%s", s->rendererAvoid);
        }
    }
    s->rendererAvoid[0] = '\0';
    s->rendererName[0] = '\0';
    s->rendererCount = 0;
    snprintf(s->version, sizeof s->version, "%s", v);
    return had;
}

const char *start_guard_base_order(int cros)
{
    return cros ? "wayland,x11" : "x11,wayland";
}

int start_guard_display_probe_wanted(const StartGuardState *s)
{
    return s->displayCount >= 1 && s->displayName[0] != '\0';
}

int start_guard_display_order(int cros, const StartGuardState *s, const int probe[2], char *out,
                              size_t outSize, char *why, size_t whySize)
{
    const char *base = start_guard_base_order(cros);
    const char *first = cros ? "wayland" : "x11";
    const char *second = cros ? "x11" : "wayland";
    const char *pick = first;
    snprintf(why, whySize, "%s",
             cros ? "ChromeOS's Linux environment: its window bridge is a Wayland one "
                    "(sommelier); X11 programs go through an X server behind it"
                  : "this build's order");
    if (s->displayWorked[0] != '\0' && strcmp(s->displayWorked, second) == 0) {
        pick = second;
        snprintf(
            why, whySize,
            "%s first: it opened the display after %s ended two starts in a row (" START_GUARD_FILE
            ")",
            start_guard_pretty(second), start_guard_pretty(first));
    }
    if (start_guard_display_probe_wanted(s) && probe != NULL) {
        const int pFirst = probe[0], pSecond = probe[1];
        const char *other = strcmp(pick, first) == 0 ? second : first;
        const int pPick = strcmp(pick, first) == 0 ? pFirst : pSecond;
        const int pOther = strcmp(pick, first) == 0 ? pSecond : pFirst;
        if (pPick == 0 && pOther == 1) {
            snprintf(why, whySize,
                     "%s first: the last start ended while opening the display with %s, and a "
                     "test in a separate process opened it with %s only",
                     start_guard_pretty(other), start_guard_pretty(s->displayName),
                     start_guard_pretty(other));
            pick = other;
        } else if (s->displayCount >= 2 && strcmp(s->displayName, pick) == 0) {
            snprintf(why, whySize,
                     "%s first: %s ended %d starts in a row while opening the display",
                     start_guard_pretty(other), start_guard_pretty(pick), s->displayCount);
            pick = other;
        }
    } else if (s->displayCount >= 2 && strcmp(s->displayName, pick) == 0) {
        const char *other = strcmp(pick, first) == 0 ? second : first;
        snprintf(why, whySize, "%s first: %s ended %d starts in a row while opening the display",
                 start_guard_pretty(other), start_guard_pretty(pick), s->displayCount);
        pick = other;
    }
    snprintf(out, outSize, "%s,%s", pick, strcmp(pick, "x11") == 0 ? "wayland" : "x11");
    return strcmp(out, base) != 0;
}

const char *start_guard_renderer(const char *backend, StartGuardState *s, const char *const *have,
                                 int n, char *why, size_t whySize, int *fresh)
{
    int at = -1;
    if (why != NULL && whySize > 0) {
        why[0] = '\0';
    }
    if (fresh != NULL) {
        *fresh = 0;
    }
    if (backend == NULL || have == NULL || n < 2) {
        return NULL;
    }
    if (s->rendererCount >= 2 && strcmp(s->rendererName, backend) == 0 &&
        strcmp(s->rendererAvoid, backend) != 0) {
        snprintf(s->rendererAvoid, sizeof s->rendererAvoid, "%s", backend);
        if (fresh != NULL) {
            *fresh = 1;
        }
    }
    if (strcmp(s->rendererAvoid, backend) != 0) {
        return NULL;
    }
    for (int i = 0; i < n; i++) {
        if (have[i] != NULL && strcmp(have[i], backend) == 0) {
            at = i;
        }
    }
    for (int k = 1; k < n; k++) {
        const char *next = have[((at < 0 ? 0 : at) + k) % n];
        if (next != NULL && strcmp(next, backend) != 0) {
            snprintf(why, whySize,
                     "%s ended %s while the window or the renderer was being made; this start "
                     "uses %s (until a Graphics API is applied in Options > Graphics)",
                     start_guard_pretty(backend),
                     s->rendererCount >= 2 && strcmp(s->rendererName, backend) == 0
                         ? "the last two starts"
                         : "two starts in a row before",
                     start_guard_pretty(next));
            return next;
        }
    }
    return NULL;
}

const char *start_guard_pretty(const char *name)
{
    static const char *const map[][2] = {
        {"vulkan", "Vulkan"},     {"opengl", "OpenGL"},     {"opengles", "OpenGL ES"},
        {"d3d12", "Direct3D 12"}, {"d3d11", "Direct3D 11"}, {"x11", "X11"},
        {"wayland", "Wayland"},
    };
    for (size_t i = 0; name != NULL && i < sizeof map / sizeof map[0]; i++) {
        if (strcmp(name, map[i][0]) == 0) {
            return map[i][1];
        }
    }
    return name != NULL ? name : "";
}

int start_guard_stat_fields(const char *stat, char *state, unsigned long long *startTicks)
{
    /* "pid (comm) S ppid ... field 22 starttime": the comm may hold spaces
       and parentheses, so the fields count from the last ')' */
    const char *p = stat != NULL ? strrchr(stat, ')') : NULL;
    int field = 2;
    if (p == NULL) {
        return -1;
    }
    p++;
    while (*p != '\0') {
        while (*p == ' ') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        field++;
        if (field == 3 && state != NULL) {
            *state = *p;
        }
        if (field == 22) {
            char *end;
            const unsigned long long v = strtoull(p, &end, 10);
            if (end == p) {
                return -1;
            }
            if (startTicks != NULL) {
                *startTicks = v;
            }
            return 0;
        }
        while (*p != '\0' && *p != ' ') {
            p++;
        }
    }
    return -1;
}

int start_guard_tail_lines(const char *text, size_t len, int n, char *out, size_t size)
{
    size_t end = len, starts[16];
    int got = 0;
    if (size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (n > 16) {
        n = 16;
    }
    while (end > 0 && got < n) {
        size_t e = end;
        while (e > 0 && (text[e - 1] == '\n' || text[e - 1] == '\r')) {
            e--;
        }
        size_t b = e;
        while (b > 0 && text[b - 1] != '\n') {
            b--;
        }
        if (e > b) {
            starts[got] = b;
            got++;
        }
        end = b;
    }
    size_t at = 0;
    for (int i = got - 1; i >= 0; i--) {
        const size_t b = starts[i];
        size_t e = b;
        while (e < len && text[e] != '\n' && text[e] != '\r') {
            e++;
        }
        const int w =
            snprintf(out + at, size - at, "%s%.*s", at ? " | " : "", (int)(e - b), text + b);
        if (w < 0 || (size_t)w >= size - at) {
            break;
        }
        at += (size_t)w;
    }
    return got;
}

int start_guard_x_socket(const char *display, char *out, size_t size)
{
    const char *colon;
    char *end;
    long n;
    out[0] = '\0';
    if (display == NULL || (colon = strrchr(display, ':')) == NULL) {
        return -1;
    }
    if (colon != display && strncmp(display, "unix:", 5) != 0) {
        return 0; /* a host: TCP, not checked */
    }
    n = strtol(colon + 1, &end, 10);
    if (end == colon + 1 || n < 0 || (*end != '\0' && *end != '.')) {
        return -1;
    }
    snprintf(out, size, "/tmp/.X11-unix/X%ld", n);
    return 0;
}

int start_guard_wayland_socket(const char *waylandDisplay, const char *runtimeDir, char *out,
                               size_t size)
{
    out[0] = '\0';
    if (waylandDisplay == NULL || waylandDisplay[0] == '\0') {
        return -1;
    }
    if (waylandDisplay[0] == '/') {
        snprintf(out, size, "%s", waylandDisplay);
        return 0;
    }
    if (runtimeDir == NULL || runtimeDir[0] == '\0') {
        return -1;
    }
    snprintf(out, size, "%s/%s", runtimeDir, waylandDisplay);
    return 0;
}

int start_guard_dbus_socket(const char *address, char *out, size_t size, int *abstract)
{
    static const char unixHead[] = "unix:";
    const char *p;
    size_t len;
    out[0] = '\0';
    *abstract = 0;
    if (address == NULL || address[0] == '\0') {
        return -1;
    }
    if (strncmp(address, unixHead, sizeof unixHead - 1) != 0) {
        return 0; /* tcp:, systemd:, ...: not checked */
    }
    len = strcspn(address, ";");
    for (p = address + sizeof unixHead - 1; p < address + len;) {
        const size_t k = strcspn(p, ",;");
        if (strncmp(p, "path=", 5) == 0 || strncmp(p, "abstract=", 9) == 0) {
            const int abs = p[0] == 'a';
            const size_t head = abs ? 9 : 5;
            snprintf(out, size, "%.*s", (int)(k - head), p + head);
            *abstract = abs;
            return 0;
        }
        p += k;
        if (*p == ',') {
            p++;
        } else {
            break;
        }
    }
    return 0;
}

size_t start_guard_window_step(int cros, int hung, int displaySet, int bridgeUnits, char *out,
                               size_t size)
{
    int n = 0;
    if (out == NULL || size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (cros && (hung || displaySet)) {
        n = snprintf(out, size,
                     "Linux's window system on this Chromebook has stopped answering, so no "
                     "window can open. Linux has to start again. Try this: right-click the "
                     "Terminal icon on the shelf, choose \"Shut down Linux\", then open the "
                     "Terminal and start the game again.%s",
                     bridgeUnits ? " If you would rather keep Linux running, this line in the "
                                   "Terminal may also work (it restarts Linux's window system "
                                   "alone and asks for no password): " START_GUARD_BRIDGE_RESTART
                                 : "");
    } else if (hung) {
        n = snprintf(out, size,
                     "The window system of this session does not answer, so no window can open. "
                     "Try logging out and in again, or restart the computer, then start the game "
                     "again.");
    }
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < size ? (size_t)n : size - 1;
}

size_t start_guard_limit_words(int cros, int bridgeUnits, unsigned seconds, const char *driver,
                               const char *logs, char *out, size_t size)
{
    char step[START_GUARD_STEP_MAX];
    int n;
    if (out == NULL || size == 0) {
        return 0;
    }
    (void)start_guard_window_step(cros, 1, 1, bridgeUnits, step, sizeof step);
    const int named = driver != NULL && driver[0] != '\0';
    const int logged = logs != NULL && logs[0] != '\0';
    /* the log's place before the step: the step may end in a line to type */
    n = snprintf(out, size,
                 "ico_pc: the game's window did not open: the window system gave no answer for "
                 "%u s%s%s%s.%s%s%s\nico_pc: %s\n",
                 seconds, named ? " (the game asked " : "", named ? start_guard_pretty(driver) : "",
                 named ? " first)" : "", logged ? " The log is in " : "", logged ? logs : "",
                 logged ? "." : "", step);
    if (n < 0) {
        out[0] = '\0';
        return 0;
    }
    return (size_t)n < size ? (size_t)n : size - 1;
}

static void (*s_firstPictureFn)(void);

void start_guard_set_first_picture_fn(void (*fn)(void))
{
    s_firstPictureFn = fn;
}

void start_guard_first_picture(void)
{
    if (s_firstPictureFn != NULL) {
        s_firstPictureFn();
    }
}
