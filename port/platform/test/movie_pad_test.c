/*
 * port/platform/test/movie_pad_test.c
 *
 * The pad as a movie sees it.  The attract movie's skip is main.c's
 * movie_abort_check: once a vsync, ExecKeyInput() and then
 * (pad[0].flags & 0x800), from inside the movie player's busy loop
 * (port/fmv/movie.c next_vsync: RotateThreadReadyQueue, then
 * ico_sched_spin_vsync).  This runs that path with the game's own code:
 *
 *   sugipon/src/keyInput.c   InitKeyInput, ExecKeyInput
 *   fumi/ios/pad.c           iosPadDevInit, iosPadDevRead, the pad manager
 *                            thread (priority 17), iosPadRead
 *   fumi/ios/shockdriver.c   the vibration driver pad.c calls every read
 *   fumi/ios/thread.c, message.c, memory.c   the thread and message layer
 *   port/input               libpad (pad_host.c), the binding layer
 *
 * on the fiber scheduler, with a thread (priority 27) that does what
 * the movie loop does: spin to the next vsync, poll.  The host side feeds
 * the input layer as input_sdl.c does each vsync (ico_bindings_step on a
 * snapshot of the devices, ico_input_set_vpad): a gamepad's Start button,
 * then the key bound to Start, then a one vsync tap of each.
 *
 * Asserted: the START edge (pad[0].flags & 0x800) reaches the poll within a
 * vsync of the press for every source, exactly once per press, with the
 * button held the pad's word (pad[0].now) shows it, and
 * ico_input_start_source names the source for the log line
 * "fmv: skip (START, <source>)" (port/fmv/movie.c).
 *
 * Second, the debug camera tools' second controller (pad_host.c
 * ico_input_debug_pad2_claim) through the same game code: Main claims each
 * tick as Free Camera and the Camera Editor do, then runs ExecKeyInput, with
 * one gamepad and then the Android remote's pad scripts (a script loaded,
 * cleared and loaded again between taps).  Asserted on pad[1], what
 * camera-root.c CameraEditManual and camera-editor.c's menus read: the right
 * stick reaches pad[1].ana[0] (the camera's turn) and the left stick
 * pad[1].ana[2] (its move), past the tool's dead zone, a D-pad Down and Up tap
 * each make one edge (the editor's cursor), a Triangle tap one 0x10 edge (the
 * editor's and the tools' leave), a script's stick and Triangle the same,
 * and pad[0] reads none of it; a script loaded one tick before its Triangle
 * still gives the edge (port 1 is not walked up again between taps).
 */
#include <stdio.h>
#include <string.h>

#include <eekernel.h>
#include <eeregs.h>
#include <libvu0.h>

#include "input.h"
#include "ios.h"
#include "keyInput.h"
#include "main.h"
#include "memory.h"
#include "message.h"
#include "pad.h"
#include "thread.h"

#include "../arena.h"
#include "../kernel_host.h"
#include "../sched.h"

static int fails;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                 \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

/* --- what the rest of the game would define ---------------------------------- */

void debug_StdPrintfDummy(const char *fmt, ...);
void debug_assertMessage(const char *file, int line, const char *mes);
void debug_assert(const char *file, int line);

void debug_StdPrintfDummy(const char *fmt, ...)
{
    (void)fmt;
}

void debug_assertMessage(const char *file, int line, const char *mes)
{
    printf("FAIL debug_assertMessage %s:%d: %s\n", file, line, mes);
    fails++;
}

void debug_assert(const char *file, int line)
{
    printf("FAIL debug_assert %s:%d\n", file, line);
    fails++;
}

int odd_even;
int frame_count;
char *matrixptr;
int debug_hand_camera;
int systemStatus[12];
PadState pad[16];
int IosPadLock;
IosMemPart *ios_partition_root;
IosMemPart *ios_partition_event;
const PadActDef shockList[1] = {{0}};

/* the camera and stick arithmetic pad.c links against (port/math and the game
   in the program): not read by the Start poll, so inert here */
float FSqrt(float x);
void sceVu0ApplyMatrix(void *dst, void *m, void *v);
void sceVu0Normalize(void *dst, void *src);
void sceVu0TransposeMatrix(void *dst, void *src);

float FSqrt(float x)
{
    float r = x > 1.0f ? x : 1.0f;
    int i;

    for (i = 0; x > 0.0f && i < 16; i++) {
        r = 0.5f * (r + x / r);
    }
    return x > 0.0f ? r : 0.0f;
}

void sceVu0ApplyMatrix(void *dst, void *m, void *v)
{
    (void)m;
    memcpy(dst, v, 16);
}

void sceVu0Normalize(void *dst, void *src)
{
    memcpy(dst, src, 16);
}

void sceVu0TransposeMatrix(void *dst, void *src)
{
    memcpy(dst, src, 64);
}

float _GetDirection(float *dir);
void _PushVu0Registers(void);
void _PopVu0Registers(void);

float _GetDirection(float *dir)
{
    (void)dir;
    return 0.0f;
}

void _PushVu0Registers(void) {}

void _PopVu0Registers(void) {}

/* --- the miniature game ------------------------------------------------------ */

#define TICKS 120
#define START 0x800

static IOSThread idleTh;
static IOSThread schedTh;
static IOSThread mainTh;
static char idleStack[0x1800] __attribute__((aligned(16)));
static char schedStack[0x1800] __attribute__((aligned(16)));
static char mainStack[0x1800] __attribute__((aligned(16)));
static IosMsgQueue schedQ;
static IosMsgWord schedBuf[8];

/* per vsync: what Main's poll read */
static int g_edge[TICKS];
static int g_now[TICKS];
static int g_done;
static unsigned int g_lastVsync = ~0u;

static void idle(void)
{
    iosThreadSetPri(0, 0x20);
    for (;;) {
        ico_sched_spin_vsync();
    }
}

/* the vsync message sink main.c's scheduler() would be */
static void scheduler(void)
{
    IosMsgWord msg[4];
    iosMsgQueueCreate(&schedQ, schedBuf, 8);
    iosMsgSetEvent(2, &schedQ, 2);
    for (;;) {
        iosMsgRecv(&schedQ, msg, 1);
    }
}

/* main.c movie_abort_check, as the game has it */
static int abort_check(void)
{
    int ret = 0;
    if (g_lastVsync != ico_sched_vsync_count()) {
        g_lastVsync = ico_sched_vsync_count();
        ExecKeyInput();
        ret = 0;
        ret = (pad[0].flags & START) != ret;
    }
    return ret;
}

/* the pad2 scenario: Main claims the second controller from this tick on
   (-1: the movie scenario), and what pad[0] and pad[1] read each tick */
static int g_claimFrom = -1;
/* no claim in [g_gapFrom, g_gapTo) (the tool left, another opened) nor from
   g_claimTo on */
static int g_gapFrom = -1, g_gapTo = -1, g_claimTo = TICKS;
static int g_p1edge[TICKS], g_p1ana0[TICKS], g_p1ana2[TICKS], g_p0now[TICKS], g_p0ana2[TICKS];

static void mainThread(void)
{
    struct SemaParam sp = {0, 1, 0, 0, 0, 0};
    int tick;
    IosPadLock = CreateSema(&sp);
    systemStatus[0] = 0;
    systemStatus[1] = 1;
    InitKeyInput(0);
    if (g_claimFrom >= 0) {
        for (tick = 0; tick < TICKS; tick++) {
            RotateThreadReadyQueue(27);
            ico_sched_spin_vsync();
            if (tick >= g_claimFrom && tick < g_claimTo && !(tick >= g_gapFrom && tick < g_gapTo)) {
                ico_input_debug_pad2_claim(); /* debug_FreeCamera, debug_CameraEditor */
            }
            ExecKeyInput();
            g_p1edge[tick] = pad[1].flags;
            g_p1ana0[tick] = pad[1].ana[0];
            g_p1ana2[tick] = pad[1].ana[2];
            g_p0now[tick] = pad[0].now;
            g_p0ana2[tick] = pad[0].ana[2];
        }
        g_done = 1;
        for (;;) {
            iosThreadSleep();
        }
    }
    for (tick = 0; tick < TICKS; tick++) {
        /* movie.c next_vsync */
        RotateThreadReadyQueue(27);
        ico_sched_spin_vsync();
        g_edge[tick] = abort_check();
        g_now[tick] = pad[0].now;
    }
    g_done = 1;
    for (;;) {
        iosThreadSleep();
    }
}

static void boot(void *arg)
{
    (void)arg;
    ChangeThreadPriority(GetThreadId(), 14);
    iosThreadInit();
    ios_partition_root =
        iosMallocInitPartition(ico_arena_ee_addr(0x760000), ico_arena_ee_addr(0x1FEFFF0));
    ios_partition_event = iosMallocSetPartition(ios_partition_root, 262144, 16);
    iosMsgInit();
    iosThreadCreate(&idleTh, 1, idle, 0, idleStack, sizeof idleStack, 0x1B);
    iosThreadStart(&idleTh);
    iosThreadCreate(&schedTh, 1, scheduler, 0, schedStack, sizeof schedStack, 0xF);
    iosThreadStart(&schedTh);
    iosThreadCreate(&mainTh, 3, mainThread, 0, mainStack, sizeof mainStack, 27);
    iosThreadStart(&mainTh);
    iosThreadSleep();
}

/* --- the host side ----------------------------------------------------------- */

static IcoBindings s_bind;

/* input_sdl.c's ico_input_sdl_update for one snapshot of the devices */
static void feed(const IcoInputRaw *raw)
{
    IcoVirtualPad v;

    ico_bindings_step(&s_bind, raw, &v);
    ico_input_set_start_sources(ico_bindings_start_sources(&s_bind, raw));
    ico_input_set_vpad(&v);
}

static void vsync(int field)
{
    ico_sched_vsync_advance();
    if (field) {
        *GS_CSR |= 1ull << 13;
    } else {
        *GS_CSR &= ~(1ull << 13);
    }
    ico_kernel_raise_intc(2);
    CHECK(ico_sched_run() == ICO_SCHED_SPINNING);
}

/* one source's presses: hold [from, to) */
typedef struct Press {
    int from, to;
    int gamepad; /* else the keyboard */
    const char *name;
} Press;

/* the ticks in [from, to) whose pad[1] edge word has bit */
static int edges1(int from, int to, int bit, int *first)
{
    int n = 0;

    *first = -1;
    for (int t = from; t < to && t < TICKS; t++) {
        if (g_p1edge[t] & bit) {
            n++;
            if (*first < 0) {
                *first = t;
            }
        }
    }
    return n;
}

/* Free Camera's and the Camera Editor's pad 2 with one gamepad, then with
   the remote's pad scripts */
static void pad2Scenario(void)
{
    IcoInputRaw raw;
    int t, first;

    /* the remote: "stick" (left stick right, ticks 70..79), "press triangle"
       at 84, the script cleared at 90, "press down" loaded at 96 for 97, a
       script loaded at 105 for a Triangle at 106 */
    static const struct {
        int at;
        const char *text; /* NULL: cleared */
    } scripts[] = {
        {66, "70 0000 255 128 128 128\n80 0000\n84 0010\n86 0000\n"},
        {90, NULL},
        {96, "97 4000\n99 0000\n"},
        {103, NULL},
        {105, "106 0010\n108 0000\n"},
        {112, NULL},
    };

    size_t si = 0;

    ico_sched_reset();
    ico_kernel_reset();
    memset(pad, 0, sizeof(pad));
    g_done = 0;
    g_claimFrom = 10;
    ico_pad_script_clear();
    ico_input_set_live(1);
    ico_input_set_gamepad_present(1, 0);
    ico_sched_boot(boot, NULL, 1);
    CHECK(ico_sched_run() == ICO_SCHED_SPINNING);
    for (t = 0; t < TICKS; t++) {
        ico_pad_script_set_tick((unsigned int)t);
        while (si < sizeof(scripts) / sizeof(scripts[0]) && scripts[si].at == t) {
            if (scripts[si].text != NULL) {
                CHECK(ico_pad_script_parse(scripts[si].text, "remote") == 0);
            } else {
                ico_pad_script_clear();
            }
            si++;
        }
        memset(&raw, 0, sizeof(raw));
        raw.gamepads = 1;
        raw.dt = 1.0f / 60.0f;
        if (t >= 25 && t < 40) {
            raw.axis[0] = 1.0f;  /* the left stick right: the camera moves */
            raw.axis[2] = -1.0f; /* the right stick left: it turns */
        }
        if (t >= 45 && t < 47) {
            raw.gp[ICO_GP_DPDOWN] = 1.0f;
        }
        if (t >= 50 && t < 52) {
            raw.gp[ICO_GP_DPUP] = 1.0f;
        }
        if (t >= 55 && t < 57) {
            raw.gp[ICO_GP_NORTH] = 1.0f; /* Triangle */
        }
        feed(&raw);
        vsync(t & 1);
    }
    CHECK(g_done);
    /* the gamepad: the sticks reach pad[1] (the walk up done by tick 25),
       past CameraEditManual's dead zone of 50 from 128, not pad[0]; ana[0]
       is the right stick (the turn), ana[2] the left (the move) */
    printf("pad2: pad[1].ana[0] %d ana[2] %d at tick 30, %d %d at tick 42; pad[0].now 0x%x\n",
           g_p1ana0[30], g_p1ana2[30], g_p1ana0[42], g_p1ana2[42], g_p0now[30]);
    CHECK(g_p1ana0[30] < 128 - 50 && g_p1ana2[30] > 128 + 50);
    CHECK(g_p1ana0[42] > 128 - 50 && g_p1ana0[42] < 128 + 50);
    CHECK(g_p1ana2[42] > 128 - 50 && g_p1ana2[42] < 128 + 50);
    CHECK(edges1(44, 49, 0x4000, &first) == 1 && first <= 46);
    CHECK(edges1(49, 54, 0x1000, &first) == 1 && first <= 51);
    CHECK(edges1(54, 60, 0x10, &first) == 1 && first <= 56);
    for (t = 20; t < 60; t++) {
        CHECK((g_p0now[t] & 0x50FF) == 0); /* Ico reads none of it */
    }
    /* the remote's scripts: the stick, Triangle, Down after a clear, and a
       Triangle one tick after its script was loaded */
    printf("pad2: script stick pad[1].ana[2] %d at tick 75\n", g_p1ana2[75]);
    CHECK(g_p1ana2[75] > 128 + 50);
    CHECK(edges1(83, 88, 0x10, &first) == 1 && first <= 85);
    CHECK(edges1(96, 101, 0x4000, &first) == 1 && first <= 98);
    CHECK(edges1(105, 110, 0x10, &first) == 1 && first <= 107);
    for (t = 66; t < 112; t++) {
        CHECK((g_p0now[t] & 0x50FF) == 0);
    }
    ico_pad_script_clear();
    ico_sched_reset();
    g_claimFrom = -1;
}

/* Free Camera, left, then the Camera Editor, then the walk: the second
   claim's pad 2 is read again (the game's walk up of port 1 after it read
   as disconnected: the host's pad starts over in digital mode, as an
   unplugged DualShock; it stayed analog before and pad.c's walk, which
   switches only a digital pad, never ended), the editor's Down and
   Triangle reach pad[1], and once the claim lapses the left stick is
   Ico's (pad[0]) again */
static void pad2TwiceScenario(void)
{
    IcoInputRaw raw;
    int t, first;

    ico_sched_reset();
    ico_kernel_reset();
    memset(pad, 0, sizeof(pad));
    memset(g_p1edge, 0, sizeof(g_p1edge));
    g_done = 0;
    g_claimFrom = 10;
    g_gapFrom = 40; /* Free Camera left with Select */
    g_gapTo = 55;   /* the Camera Editor opened */
    g_claimTo = 95; /* the editor left with Triangle */
    ico_pad_script_clear();
    ico_input_set_live(1);
    ico_input_set_gamepad_present(1, 0);
    ico_sched_boot(boot, NULL, 1);
    CHECK(ico_sched_run() == ICO_SCHED_SPINNING);
    for (t = 0; t < TICKS; t++) {
        ico_pad_script_set_tick((unsigned int)t);
        memset(&raw, 0, sizeof(raw));
        raw.gamepads = 1;
        raw.dt = 1.0f / 60.0f;
        if (t >= 25 && t < 30) {
            raw.gp[ICO_GP_DPDOWN] = 1.0f; /* Free Camera's speed */
        }
        if (t >= 75 && t < 77) {
            raw.gp[ICO_GP_DPDOWN] = 1.0f; /* the editor's cursor */
        }
        if (t >= 80 && t < 82) {
            raw.gp[ICO_GP_DPUP] = 1.0f;
        }
        if (t >= 88 && t < 90) {
            raw.gp[ICO_GP_NORTH] = 1.0f; /* Triangle: the editor's leave */
        }
        if (t >= 105) {
            raw.axis[0] = 1.0f; /* the left stick right: Ico walks */
        }
        feed(&raw);
        vsync(t & 1);
    }
    CHECK(g_done);
    printf("pad2 twice: Down edges %d (first claim), %d (second); Triangle %d; pad[0].ana[2] %d "
           "at tick 110\n",
           edges1(24, 31, 0x4000, &first), edges1(74, 79, 0x4000, &first),
           edges1(87, 92, 0x10, &first), g_p0ana2[110]);
    CHECK(edges1(24, 31, 0x4000, &first) == 1 && first <= 26);
    CHECK(edges1(74, 79, 0x4000, &first) == 1 && first <= 76);
    CHECK(edges1(79, 84, 0x1000, &first) == 1 && first <= 81);
    CHECK(edges1(87, 92, 0x10, &first) == 1 && first <= 89);
    for (t = 60; t < 95; t++) {
        CHECK((g_p0now[t] & 0x50FF) == 0); /* Ico reads none of the editor's */
    }
    /* the claim released: port 0 is Ico's, the stick reaches the game */
    CHECK(g_p0ana2[110] > 128 + 50);
    ico_pad_script_clear();
    ico_sched_reset();
    g_claimFrom = -1;
    g_gapFrom = g_gapTo = -1;
    g_claimTo = TICKS;
}

int main(void)
{
    static const Press presses[] = {
        {20, 26, 1, "gamepad"},  /* held for six vsyncs */
        {40, 46, 0, "keyboard"}, /* the key bound to Start */
        {60, 61, 1, "gamepad"},  /* a one vsync tap */
        {80, 81, 0, "keyboard"},
    };
    static char nameAt[TICKS][16];
    IcoInputRaw raw;
    int i, t, edges, first;

    CHECK(ico_arena_init() == 0);
    ico_sched_reset();
    ico_kernel_reset();
    ico_bindings_defaults(&s_bind);
    s_bind.gamepad = 1;
    s_bind.keyboard = 1;
    ico_input_set_live(1);
    ico_sched_boot(boot, NULL, 1);
    CHECK(ico_sched_run() == ICO_SCHED_SPINNING);
    for (t = 0; t < TICKS; t++) {
        memset(&raw, 0, sizeof(raw));
        raw.gamepads = 1;
        raw.dt = 1.0f / 60.0f;
        for (i = 0; i < (int)(sizeof(presses) / sizeof(presses[0])); i++) {
            if (t >= presses[i].from && t < presses[i].to) {
                if (presses[i].gamepad) {
                    raw.gp[ICO_GP_START] = 1.0f;
                } else {
                    raw.key[ICO_KEY_RETURN] = 1;
                }
            }
        }
        feed(&raw);
        vsync(t & 1);
        strncpy(nameAt[t], ico_input_start_source(), sizeof(nameAt[t]) - 1);
    }
    CHECK(g_done);

    /* nothing before the first press: the pad came up and reads released */
    for (t = 0; t < presses[0].from; t++) {
        CHECK(!g_edge[t] && !(g_now[t] & START));
    }
    for (i = 0; i < (int)(sizeof(presses) / sizeof(presses[0])); i++) {
        const Press *p = &presses[i];

        edges = 0;
        first = -1;
        for (t = p->from; t < p->to + 4; t++) {
            if (g_edge[t]) {
                edges++;
                if (first < 0) {
                    first = t;
                }
            }
        }
        printf("%s press at vsync %d: START edge %d time(s), first at vsync %d, word 0x%x\n",
               p->name, p->from, edges, first, first >= 0 ? g_now[first] : 0);
        /* exactly one edge, within a vsync of the press */
        CHECK(edges == 1);
        CHECK(first >= p->from && first <= p->from + 1);
        /* the word shows the button while it is held */
        if (p->to - p->from > 2) {
            CHECK((g_now[p->from + 2] & START) != 0);
        }
        /* and the log line names the source */
        CHECK(strcmp(nameAt[p->from], p->name) == 0);
        /* released again */
        CHECK(!(g_now[p->to + 3] & START));
    }
    CHECK(strcmp(nameAt[5], "none") == 0);
    ico_sched_reset();
    pad2Scenario();
    pad2TwiceScenario();

    if (fails != 0) {
        printf("%d failure(s)\n", fails);
        return 1;
    }
    printf("all passed\n");
    return 0;
}
