# The diagnostic program for Linux (ico_pc_diagnose)

`ico_pc_diagnose` is a second program built from the port's libraries for desktop Linux. A
reporter runs it once, with no arguments, no questions and no game data, and attaches the one
report file it writes. It exists for reports where the game's own log ends too early to say why a
picture is slow or never comes (a Chromebook whose Linux has no graphics device, an X connection
that closes during the window system's start); the player's page is
[../DIAGNOSE.md](../DIAGNOSE.md).

Sources: `port/diagnose/` (desktop Linux only: `port/diagnose/CMakeLists.txt` returns on any
other system, and on Android). Package: `tools/package_diagnose.sh <label>`, on its own; the
release's asset list does not hold it.

## Shape

One program plays two parts. Started with no `ICO_DIAGNOSE_CHILD` in its environment it is the
parent: it reads files, starts children and writes the report, and never loads a graphics or
window system library itself (no SDL in the parent; `SIGPIPE` ignored). Each child is the same
program (`/proc/self/exe`) with `ICO_DIAGNOSE_CHILD=<probe>` set, and runs one probe:

| Probe | What it does |
| --- | --- |
| `drm` | Opens each `/dev/dri` node read-only, the kernel's DRM version (driver name), and for `virtio_gpu` its parameters and offered capsets (virgl, Venus, cross-domain...). |
| `x11` | Loads `libX11.so.6`, connects, the server's vendor, release and extensions (DRI3, Present, GLX, XWAYLAND...). |
| `wayland` | Loads `libwayland-client.so.0`, connects, lists the compositor's globals with versions (`wl_drm`, `zwp_linux_dmabuf_v1`, `wl_shm`, `zcr_*`, `zaura_*`...). |
| `libs` | Which graphics and sound libraries load and their files, the Vulkan loader's version, EGL's client extensions. |
| `video` | The game's own video start (`ico_video_start_orders` with the order the game picks here, `start_guard_base_order`). |
| `gfx` | One window system with one graphics API (below). |
| `audio` | SDL's audio drivers, the default playback device opened and closed (nothing played), for SDL's own choice and for each of pipewire, pulseaudio and alsa. |
| `window` | The progress window (SDL's software renderer and debug text), reading the progress file the parent writes; it ends on its own once the check is over. |

A child's lines go to one pipe (standard output and error together). A line `@@stage <name>
<seconds>` names the stage the child enters and that stage's time limit; `@@ <key> <value>` is a
result. Every other line is kept as the child's own text (its first 256 KiB and last 32 KiB).
The parent (`dg_child.c`) ends a child that overruns its stage: `SIGTERM` to the child's process
group, `SIGKILL` two seconds later, and it reports a child that does not go even then as stuck.
A child's end (status, signal with its meaning, the stage, the last line) goes into the report
with its results and text, and the next child starts: no child's failure stops the check.
Children run one after the other, so nothing runs flat out at once.

The `gfx` probe's stages, each with its own limit:

| Stage | Limit | What |
| --- | --- | --- |
| `video` | 20 s | SDL's video for that window system only (`SDL_HINT_VIDEO_DRIVER`), as the game sets it. |
| `window` | 20 s | A 640x480 window with the game's flags and GL attributes for that API. |
| `device` | 60 s | `rhi_init` with that backend: every adapter listed (name, why it is or is not suitable, software), the device, the presentation size and mode, timestamps. |
| `present` | 30 s | Five cleared pictures presented, the median time of one. |
| `renderer` | 180 s | The renderer at 512x448 Original in a new window: its pipelines made, which is the game's first start's work. |
| `blend` | 60 s | The renderer's blend self-test, as the game runs it at its start. |
| `ratecard` | 60 s | The renderer's rate card (`rd_rate_card`, the game's measured cost per shaded pixel, textured pixel, vertex, triangle, pass), as the game runs it at its start, within its own budget. |
| `pictures` | 60 s | Ten empty renderer pictures presented, the median, the first and the wait. |

`@@ step` records the last step reached (`video`, `window`, `device`, `presented`, `renderer`,
`measured`); the summary judges a combination by it. The child installs the game's end watch
(`end_watch.h`), so an `exit()` from a library or an ending signal leaves the game's own words in
its text, and the parent records the signal either way.

Mesa's shader cache points at a work folder beside the report (`MESA_SHADER_CACHE_DIR`), so each
run starts cold as a first start of the game does, and nothing is left in the player's caches; the
work folder (the cache and the progress file) is removed at the end. `ICO_RD_RATECARD`,
`ICO_RATECARD_FILE` and `ICO_RHI_BACKEND` are taken out of the children's environment; every
other variable is the player's own, so a driver setting in it counts as it would for the game.

## The report

One text file, `ico-pc-diagnose-report-<date>-<time>.txt`, beside the program, or in the home
folder or the current folder when that cannot be written. `dg_report.c` writes it as the check
goes (each child's part synced to the disk), under a first line saying it is not finished; at the
end it writes the summary and the table on top in a new file and renames it over the first. A
check stopped by `SIGINT`, `SIGTERM` or `SIGHUP` kills the running child, adds a line saying so and
leaves the report as written. The parts:

- **Summary** (`dg_verdict.c`): what to use, whether a graphics chip is reachable and by which
  combination, the cause when it is not, the window systems' lines, the table of six combinations,
  the sound's line, the game's device access line, the progress window's end.
- **A. The system**: kernel, distribution, glibc, the processor's model and features (AVX...), the
  processors the process may use and the cgroup's quota, memory, uptime and boot id, ChromeOS's
  markers, `/proc/version`, the versions of the graphics, window and sound packages from
  `/var/lib/dpkg/status` (no package manager is run), Vulkan drivers and layers, EGL vendors,
  Mesa's driver files, the environment (values only for display and driver variables; presence
  only for paths that could name the user).
- **B. The graphics device and the window systems**: the game's two device access lines
  (`gpu_access_linux.h`), the process's groups, each `/dev/dri` entry with owner, group, mode and
  open result, the virtio GPU's features, the session's sockets, and the `drm`, `x11`, `wayland`,
  `libs` and `video` children.
- **C.** Each window system with each graphics API: one `gfx` child each, with its results and the
  port's own log lines.
- **D. Sound**: the `audio` children.

## The summary's rules

`dg_verdict.c` reads the facts only (unit-tested over fake results, `dg_verdict_test`):

- A combination works when it presented a picture. Among those that work, one on a graphics chip
  is preferred, then the lowest measured cost (textured pixel, then shaded pixel, then the
  picture), then the game's order of APIs (Vulkan, OpenGL, OpenGL ES) and of window systems
  (Wayland first on ChromeOS, X11 first elsewhere, as `start_guard_base_order`).
- The speed class of a processor-drawn combination comes from the rate card's measured costs:
  "slow" below 60 ns a textured pixel and 15 ns a shaded one (a desktop processor with two cores),
  "very slow" below 150 ns and 35 ns, else "far too slow to play" (a Chromebook's Celeron, 229 ns
  and 53 ns). No frame rate is estimated.
- A processor-drawn combination's rate card figures are not trusted when another one measured a
  textured or shaded fragment more than five times slower while this one's rate card took more
  than half as long in wall time (`dg_verdict_check_timers`): OpenGL ES on llvmpipe reads its
  timer that way (1.4 to 1.6 ns a textured pixel against 42 to 49 ns on Vulkan and OpenGL with
  its rate card as long; under a 0.45 core quota 0.16 ns shaded against 8.7 to 21 ns). It is
  shown as "speed unclear" and ranked after the trusted ones; the table gives each rate card's
  wall time.
- A graphics API that fails where its window system opens a window gets a note line.
- When no combination reaches a chip, the cause, in this order: no `/dev/dri` or no render node
  (on ChromeOS: the `chrome://flags#crostini-gpu-support` setting); the node there but refused
  (`EACCES` with a mode that only its owner may open, the user not in its group, the group listed but not held since Linux started,
  another error); the node opens but its driver offers no 3D (virtio_gpu with neither virgl nor
  Venus), or a graphics driver's own first line (`MESA-LOADER`, `libEGL`...). When no window opens
  at all, the window systems' failure is given first.

## What it cannot tell

- Whether a graphics chip that is reachable is fast enough for the game's scenes: the draw tests
  are short and small; the game's own log (its performance lines) says that.
- What ChromeOS itself did: its host's logs and settings are outside Linux. The report gives what
  Linux sees (the device, its driver and capsets, the compositor's globals).
- Why a library ended the process when it wrote nothing: the signal and the stage are recorded, not
  the library's state.

## The tests

- `diagnose_child` (`dg_child_test`): the child runner with `/bin/sh` children: an end by status, a
  crash (`SIGSEGV`), `SIGPIPE`, a hang in a named stage ended at that stage's limit by `SIGTERM`, a
  child that ignores `SIGTERM` (`SIGKILL` after the grace), a program that is not there (127), a
  grandchild holding the pipe, the environment set and dropped, the text's head and tail with the
  middle left out, the protocol's parser. About two seconds.
- `diagnose_report` (`dg_report_test`): the report's name, a second open refused, lines on the
  disk as they are written, the summary put on top, a long line whole, a writer killed after two
  lines leaving them and the unfinished line.
- `diagnose_verdict` (`dg_verdict_test`): the summary's decision table over fake results (a chip
  on OpenGL with Vulkan on the processor, no node on ChromeOS, the node's group not held, listed
  but not held, another refusal, virtio_gpu without 3D, a driver's words, X11 ending by `SIGPIPE`
  with Wayland working, no window at all, a window with every API failing, the quickest processor
  combination and the game's order among equals, a timer that disagrees with its wall time by
  its textured or its shaded figure, the speed classes).
