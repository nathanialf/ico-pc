/*
 * port/platform/test/remote_status_test.c
 *
 * An rc build's remote: its signals out (remote_status.h), over made-up
 * states and a folder under the build folder:
 *   - the status's text: every key once, in order, seq first and end=1
 *     last, a value's line breaks flattened, "none" where nothing was read,
 *     the rc paths each on its line, cut to a short buffer as snprintf;
 *   - the touch screen's line (none, or its fingers, the remote's, shown,
 *     acting, the editor and what they hold) and the camera stick's lines
 *     (the bytes given and as pushed, the source, the turn, Mirror, the
 *     reads);
 *   - what counts as a change of state (the stage, the screen, control, the
 *     pause, the bench, a path, the commands, ready, the load, the touch
 *     screen's fingers, shown, acting, the editor) and what does not (the
 *     clocks, the counters, the rates, the temperatures, what the fingers
 *     hold, the camera stick);
 *   - the logcat line's fields;
 *   - the atomic write: the file whole after each write, the temporary name
 *     gone, a second write replacing the first (seq 1 then 2), a folder that
 *     is not there refused with its reason and nothing left;
 *   - the manifest's text;
 *   - the bench's screen words read into frame, phase, percent and round.
 * argv[1]: a folder the test may write in (the build folder).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_fs.h"
#include "remote_status.h"

static int fails;

#define CHECK(cond, ...)                                                                           \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                            \
            printf(__VA_ARGS__);                                                                   \
            printf("\n");                                                                          \
            fails++;                                                                               \
        }                                                                                          \
    } while (0)

static void base(IcoRemoteStatus *s)
{
    memset(s, 0, sizeof(*s));
    s->seq = 7;
    snprintf(s->version, sizeof(s->version), "v0.0.0-rc1");
    snprintf(s->commit, sizeof(s->commit), "0123456789");
    snprintf(s->run, sizeof(s->run), "20261201-120000-42");
    s->uptime = 12.5;
    snprintf(s->stage, sizeof(s->stage), "play");
    s->stageNo = 3;
    s->layout = 1;
    s->control = 1;
    s->mainTick = 900;
    s->vsync = 1800;
    s->pictures = 450;
    s->fps = 14.6;
    s->gpuMs = -1.0;
    s->thermal = 1;
    s->headroom = 0.42;
    s->batteryC = -1000.0;
    snprintf(s->batteryWhy, sizeof(s->batteryWhy), "not readable\n(errno 13)");
    s->nPaths = 2;
    snprintf(s->path[0].name, sizeof(s->path[0].name), "remote");
    snprintf(s->path[0].state, sizeof(s->path[0].state), "on");
    snprintf(s->path[1].name, sizeof(s->path[1].name), "fog-fill");
    snprintf(s->path[1].state, sizeof(s->path[1].state), "failed: a draw after the fog");
    snprintf(s->bench, sizeof(s->bench), "idle");
    s->padRemote = 1;
    s->cmdSeen = 5;
    s->cmdLast = 5;
    snprintf(s->cmdLastVerb, sizeof(s->cmdLastVerb), "press");
    snprintf(s->cmdLastState, sizeof(s->cmdLastState), "done");
    snprintf(s->cmdLastResult, sizeof(s->cmdLastResult), "Main ticks 100 to 102");
    s->ready = 1;
}

static const char *const k_keys[] = {
    "seq",
    "version",
    "commit",
    "run",
    "uptime",
    "stage",
    "stage_no",
    "screen",
    "control",
    "first_room",
    "pause_menu",
    "scene",
    "movie",
    "main_tick",
    "vsync",
    "pictures",
    "fps",
    "gpu_ms",
    "thermal",
    "headroom",
    "battery_c",
    "path.remote",
    "path.fog-fill",
    "bench",
    "bench_phase",
    "bench_frame",
    "bench_frames",
    "bench_percent",
    "bench_round",
    "bench_rounds",
    "bench_text",
    "bench_kept",
    "bench_held",
    "bench_list",
    "bench_runs",
    "bench_ended",
    "pad",
    "touch",
    "cam_stick",
    "cam_stick_pushed",
    "cam_stick_from",
    "cam_stick_turn",
    "cam_stick_mirror",
    "cam_stick_reads",
    "cmd_seen",
    "cmd_queued",
    "cmd_running",
    "cmd_running_verb",
    "cmd_last",
    "cmd_last_verb",
    "cmd_last_state",
    "cmd_last_result",
    "load",
    "load_tick",
    "ready",
    "held_mode",
    "held_frames",
    "held_mb",
    "held_worst",
    "held_at",
    "trial",
    "end",
};

static void text(void)
{
    IcoRemoteStatus s;
    char out[ICO_REMOTE_STATUS_MAX], small[40];
    const char *p;
    size_t n;
    int lines = 0;

    base(&s);
    n = ico_remote_status_text(&s, out, sizeof(out));
    CHECK(n == strlen(out) && n > 0, "the length (%zu)", n);
    p = out;
    for (size_t i = 0; i < sizeof(k_keys) / sizeof(k_keys[0]); i++) {
        char key[40];
        const size_t kl = strlen(k_keys[i]);
        CHECK(strncmp(p, k_keys[i], kl) == 0 && p[kl] == '=', "key %zu is %s (at \"%.30s\")", i,
              k_keys[i], p);
        snprintf(key, sizeof(key), "\n%s=", k_keys[i]);
        if (i > 0) {
            const char *q = strstr(out, key);
            CHECK(q != NULL && strstr(q + 1, key) == NULL, "%s once", k_keys[i]);
        }
        p = strchr(p, '\n');
        if (p == NULL) {
            break;
        }
        p++;
        lines++;
    }
    CHECK(p != NULL && *p == '\0', "nothing after end=1");
    CHECK(lines == (int)(sizeof(k_keys) / sizeof(k_keys[0])), "%d lines", lines);
    CHECK(strncmp(out, "seq=7\n", 6) == 0, "seq first");
    CHECK(strstr(out, "\ngpu_ms=none\n") != NULL, "no GPU time: none");
    CHECK(strstr(out, "\nbattery_c=none (not readable (errno 13))\n") != NULL,
          "no battery: none, its reason on one line");
    CHECK(strstr(out, "\npath.fog-fill=failed: a draw after the fog\n") != NULL, "a path's line");
    CHECK(strstr(out, "\npad=remote\n") != NULL && strstr(out, "\nready=1\n") != NULL,
          "pad and ready");
    CHECK(strstr(out, "\nfps=14.6\n") != NULL && strstr(out, "\nheadroom=0.42\n") != NULL,
          "the rates");
    CHECK(strstr(out, "\npad=remote\ntouch=none\ncam_stick=0,0\ncam_stick_pushed=0,0\n"
                      "cam_stick_from=none\ncam_stick_turn=none\ncam_stick_mirror=0\n"
                      "cam_stick_reads=0\ncmd_seen=") != NULL,
          "no touch screen, no read: %s", out);
    s.touchDevice = 1;
    s.touchFingers = 2;
    s.touchRemote = 1;
    s.touchShown = 1;
    s.touchActs = 1;
    snprintf(s.touchHolds, sizeof(s.touchHolds), "look+r2");
    s.camFrom = 1;
    s.camRx = 0;
    s.camRy = 128;
    s.camPushedRx = 255;
    s.camPushedRy = 128;
    s.camTurned = 1;
    s.camMirror = 0;
    s.camReads = 4321;
    (void)ico_remote_status_text(&s, out, sizeof(out));
    CHECK(strstr(out, "\ntouch=fingers:2 remote:1 shown:1 acts:1 editor:0 holds:look+r2\n"
                      "cam_stick=0,128\ncam_stick_pushed=255,128\ncam_stick_from=live\n"
                      "cam_stick_turn=x\ncam_stick_mirror=0\ncam_stick_reads=4321\n") != NULL,
          "a remote finger dragging the look pad right, Invert X: %s", out);
    s.touchHolds[0] = '\0';
    s.camFrom = 2;
    s.camTurned = 3;
    s.camMirror = 1;
    (void)ico_remote_status_text(&s, out, sizeof(out));
    CHECK(strstr(out, " holds:none\n") != NULL && strstr(out, "\ncam_stick_from=script\n") &&
              strstr(out, "\ncam_stick_turn=x+y\ncam_stick_mirror=1\n") != NULL,
          "nothing held, a script, both axes, Mirror: %s", out);
    s.camTurned = 2;
    (void)ico_remote_status_text(&s, out, sizeof(out));
    CHECK(strstr(out, "\ncam_stick_turn=y\n") != NULL, "y alone");
    s.touchDevice = s.touchFingers = s.touchRemote = s.touchShown = s.touchActs = 0;
    s.camFrom = 0;
    s.camRx = s.camRy = s.camPushedRx = s.camPushedRy = s.camTurned = 0;
    s.camMirror = 0;
    s.camReads = 0;
    CHECK(strstr(out, "\nheld_mode=off\n") != NULL && strstr(out, "\nheld_worst=\n") != NULL,
          "no held frames: the mode off, the lists empty");
    snprintf(s.heldMode, sizeof(s.heldMode), "worst+at");
    snprintf(s.heldWorst, sizeof(s.heldWorst), "40@11716#11716:57.40/-,42@4430#4429:41.10/40.20");
    snprintf(s.heldAt, sizeof(s.heldAt), "45@9923:pending");
    s.heldFrames = 2;
    s.heldMb = 21;
    (void)ico_remote_status_text(&s, out, sizeof(out));
    CHECK(
        strstr(
            out,
            "\nheld_mode=worst+at\nheld_frames=2\nheld_mb=21\nheld_worst=40@11716#"
            "11716:57.40/-,42@4430#4429:41.10/40.20\nheld_at=45@9923:pending\ntrial=none\nend=1\n") !=
            NULL,
        "the held frames' lines: %s", out);
    memset(s.heldMode, 0, sizeof(s.heldMode));
    memset(s.heldWorst, 0, sizeof(s.heldWorst));
    memset(s.heldAt, 0, sizeof(s.heldAt));
    s.heldFrames = 0;
    s.heldMb = 0;
    s.gpuMs = 31.25;
    s.batteryC = 30.2;
    (void)ico_remote_status_text(&s, out, sizeof(out));
    CHECK(strstr(out, "\ngpu_ms=31.25\n") != NULL && strstr(out, "\nbattery_c=30.2\n") != NULL,
          "read values");
    n = ico_remote_status_text(&s, small, sizeof(small));
    CHECK(n == sizeof(small) - 1 && strlen(small) == sizeof(small) - 1, "cut to the buffer (%zu)",
          n);
}

static void changes(void)
{
    IcoRemoteStatus a, b;

    base(&a);
    b = a;
    CHECK(!ico_remote_status_changed(&a, &b), "the same");
    b.seq = 99;
    b.uptime = 99.0;
    b.mainTick = 5000;
    b.vsync = 9000;
    b.pictures = 9999;
    b.fps = 3.0;
    b.gpuMs = 80.0;
    b.thermal = 3;
    b.headroom = 0.9;
    b.batteryC = 41.0;
    snprintf(b.benchText, sizeof(b.benchText), "Measuring the picture: frame 1 of 2, 40 %%");
    b.benchPercent = 40;
    snprintf(b.cmdLastResult, sizeof(b.cmdLastResult), "another text");
    snprintf(b.touchHolds, sizeof(b.touchHolds), "look");
    b.camFrom = 1;
    b.camRx = 255;
    b.camPushedRx = 0;
    b.camTurned = 1;
    b.camMirror = 1;
    b.camReads = 77;
    CHECK(!ico_remote_status_changed(&a, &b),
          "the clocks, counters, rates, words, holds and the camera stick alone");
#define FIELD(stmt, what)                                                                          \
    do {                                                                                           \
        b = a;                                                                                     \
        stmt;                                                                                      \
        CHECK(ico_remote_status_changed(&a, &b), "a change of %s", what);                          \
    } while (0)
    FIELD(snprintf(b.stage, sizeof(b.stage), "pause"), "stage");
    FIELD(b.stageNo = 4, "stage_no");
    FIELD(b.layout = 9, "screen");
    FIELD(b.control = 0, "control");
    FIELD(b.firstRoom = 1, "first_room");
    FIELD(snprintf(b.benchList, sizeof(b.benchList), "boat@42#13994:held"), "bench_list");
    FIELD(b.pauseMenu = 1, "pause_menu");
    FIELD(b.scene = 1, "scene");
    FIELD(b.movie = 1, "movie");
    FIELD(snprintf(b.bench, sizeof(b.bench), "running"), "bench");
    FIELD(b.benchFrame = 2, "bench_frame");
    FIELD(b.benchFrames = 3, "bench_frames");
    FIELD(snprintf(b.benchPhase, sizeof(b.benchPhase), "checking"), "bench_phase");
    FIELD(b.benchRound = 2, "bench_round");
    FIELD(b.benchKept = 1, "bench_kept");
    FIELD(b.benchHeld = 1, "bench_held");
    FIELD(b.benchRuns = 1, "bench_runs");
    FIELD(snprintf(b.path[1].state, sizeof(b.path[1].state), "on"), "a path");
    FIELD(b.nPaths = 1, "the paths");
    FIELD(b.padRemote = 0, "pad");
    FIELD(b.touchDevice = 1, "touch: a touch screen");
    FIELD(b.touchFingers = 1, "touch: fingers");
    FIELD(b.touchRemote = 1, "touch: the remote's fingers");
    FIELD(b.touchShown = 1, "touch: shown");
    FIELD(b.touchActs = 1, "touch: acting");
    FIELD(b.touchEditor = 1, "touch: the editor");
    FIELD(b.cmdSeen = 6, "cmd_seen");
    FIELD(b.cmdQueued = 1, "cmd_queued");
    FIELD(b.cmdRun = 6, "cmd_running");
    FIELD(b.cmdLast = 6, "cmd_last");
    FIELD(snprintf(b.cmdLastState, sizeof(b.cmdLastState), "failed"), "cmd_last_state");
    FIELD(b.ready = 0, "ready");
    FIELD(snprintf(b.load, sizeof(b.load), "exact slot 4"), "load");
    FIELD(b.loadTick = 77, "load_tick");
    FIELD(snprintf(b.heldMode, sizeof(b.heldMode), "worst"), "held_mode");
    FIELD(snprintf(b.heldWorst, sizeof(b.heldWorst), "40@1#1:1.00/-"), "held_worst");
    FIELD(snprintf(b.heldAt, sizeof(b.heldAt), "45@9923:missed"), "held_at");
    FIELD(b.heldFrames = 1, "held_frames");
    FIELD(snprintf(b.trial, sizeof(b.trial), "waiting-button"), "trial");
#undef FIELD
}

static void line(void)
{
    IcoRemoteStatus s;
    char out[512];

    base(&s);
    (void)ico_remote_status_line(&s, out, sizeof(out));
    CHECK(
        strcmp(
            out,
            "seq=7 stage=play stage_no=3 screen=1 control=1 first_room=0 pause_menu=0 "
            "scene=0 movie=0 main_tick=900 fps=14.6 bench=idle bench_frame=0/0 "
            "bench_runs=0 bench_held=0 cmd_seen=5 cmd_last=5 cmd_last_state=done load_tick=0 ready=1") ==
            0,
        "the line: %s", out);
    s.cmdLastState[0] = '\0';
    (void)ico_remote_status_line(&s, out, sizeof(out));
    CHECK(strstr(out, " cmd_last_state=none ") != NULL, "no command yet: none");
}

static int read_file(const char *path, char *out, size_t n)
{
    FILE *f = ico_fopen(path, "rb");
    size_t len;

    if (f == NULL) {
        return -1;
    }
    len = fread(out, 1, n - 1, f);
    out[len] = '\0';
    fclose(f);
    return (int)len;
}

static void writes(const char *root)
{
    char dir[1024], path[1100], tmp[1100], buf[ICO_REMOTE_STATUS_MAX], why[200], missing[1100];
    IcoRemoteStatus s;
    size_t len;

    /* not "remote_status_test": the folder given is the build's, where this
       program itself is that name, so the folder was never made and every
       write met ENOTDIR */
    snprintf(dir, sizeof(dir), "%s/remote_status_test.d", root);
    (void)ico_mkdir(dir);
    snprintf(path, sizeof(path), "%s/%s", dir, ICO_REMOTE_STATUS_FILE);
    snprintf(tmp, sizeof(tmp), "%s/%s.tmp", dir, ICO_REMOTE_STATUS_FILE);
    (void)ico_remove(path);
    base(&s);
    s.seq = 1;
    len = ico_remote_status_text(&s, buf, sizeof(buf));
    CHECK(ico_remote_write_atomic(dir, ICO_REMOTE_STATUS_FILE, buf, len, why, sizeof(why)) == 0,
          "the first write (%s)", why);
    {
        char got[ICO_REMOTE_STATUS_MAX];
        CHECK(read_file(path, got, sizeof(got)) == (int)len && strcmp(got, buf) == 0,
              "the file whole");
        CHECK(ico_path_kind(tmp, NULL, NULL) == -1, "no temporary name left");
    }
    s.seq = 2;
    snprintf(s.stage, sizeof(s.stage), "pause");
    len = ico_remote_status_text(&s, buf, sizeof(buf));
    CHECK(ico_remote_write_atomic(dir, ICO_REMOTE_STATUS_FILE, buf, len, why, sizeof(why)) == 0,
          "the second write (%s)", why);
    {
        char got[ICO_REMOTE_STATUS_MAX];
        CHECK(read_file(path, got, sizeof(got)) == (int)len && strncmp(got, "seq=2\n", 6) == 0 &&
                  strstr(got, "\nstage=pause\n") != NULL,
              "replaced by the second");
        CHECK(ico_path_kind(tmp, NULL, NULL) == -1, "no temporary name left after it");
    }
    snprintf(missing, sizeof(missing), "%s/not-there", dir);
    (void)ico_remove_tree(missing);
    CHECK(ico_remote_write_atomic(missing, ICO_REMOTE_STATUS_FILE, buf, len, why, sizeof(why)) ==
                  -1 &&
              strstr(why, "could not be made") != NULL,
          "a folder that is not there: %s", why);
    CHECK(ico_path_kind(missing, NULL, NULL) == -1, "nothing made there");
    (void)ico_remove(path);
    (void)ico_rmdir(dir);
}

static void manifest(void)
{
    IcoRemoteManifest m;
    char out[2048];

    memset(&m, 0, sizeof(m));
    snprintf(m.run, sizeof(m.run), "20261201-120000-42");
    m.benchRun = 2;
    snprintf(m.where, sizeof(m.where), "by a command");
    snprintf(m.ended, sizeof(m.ended), "the time cap");
    m.frames = 2;
    m.framesRun = 1;
    m.rows = 41;
    m.variants = 64;
    m.ran = 40;
    m.picCompared = 162;
    m.picDiffering = 59;
    m.seconds = 300.4;
    m.held = 1;
    snprintf(m.list, sizeof(m.list), "play3@3#5130:run,boat@42#13994:held");
    m.nFiles = 2;
    snprintf(m.file[0], sizeof(m.file[0]), "logs/ico-pc.log");
    snprintf(m.file[1], sizeof(m.file[1]), "logs/bench-20261201-120500.csv");
    (void)ico_remote_manifest_text(&m, out, sizeof(out));
    CHECK(strcmp(out, "run=20261201-120000-42\nbench_run=2\nwhere=by a command\nended=the time "
                      "cap\nframes=2\nframes_timed=1\nrows=41\nvariants=64\nvariants_timed=40\n"
                      "pictures_compared=162\npictures_differing=59\nseconds=300.4\nheld=1\n"
                      "list=play3@3#5130:run,boat@42#13994:held\nfiles=2\n"
                      "file=logs/ico-pc.log\nfile=logs/bench-20261201-120500.csv\nend=1\n") == 0,
          "the manifest:\n%s", out);
}

static void bench_words(void)
{
    IcoRemoteStatus s;

    memset(&s, 0, sizeof(s));
    CHECK(ico_remote_bench_words("Measuring the picture: frame 2 of 3, 45 %", &s) == 1 &&
              s.benchFrame == 2 && s.benchFrames == 3 && s.benchPercent == 45 &&
              strcmp(s.benchPhase, "timing") == 0,
          "timing: %d of %d, %d %%, %s", s.benchFrame, s.benchFrames, s.benchPercent, s.benchPhase);
    CHECK(ico_remote_bench_words("Measuring the picture: frame 1 of 2, getting ready", &s) == 1 &&
              s.benchFrame == 1 && s.benchPercent == -1 && strcmp(s.benchPhase, "ready") == 0,
          "getting ready");
    CHECK(ico_remote_bench_words("Checking the pictures: frame 1 of 2, round 3 of 24", &s) == 1 &&
              s.benchRound == 3 && s.benchRounds == 24 && strcmp(s.benchPhase, "checking") == 0,
          "checking: round %d of %d", s.benchRound, s.benchRounds);
    CHECK(ico_remote_bench_words("Checking the pictures: frame 2 of 2, why", &s) == 1 &&
              s.benchFrame == 2 && s.benchRound == 0 && strcmp(s.benchPhase, "checking") == 0,
          "checking: why");
    CHECK(ico_remote_bench_words("getting ready", &s) == 0, "no frame: not read");
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        printf("usage: remote_status_test FOLDER\n");
        return 2;
    }
    text();
    changes();
    line();
    writes(argv[1]);
    manifest();
    bench_words();
    if (fails) {
        printf("remote_status: %d failures\n", fails);
        return 1;
    }
    printf("remote_status: ok\n");
    return 0;
}
