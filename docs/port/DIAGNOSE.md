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
| `libs` | Which graphics and sound libraries load and their files (`dg_lib_file`: the loader's own record of each handle, `dlinfo`'s link map; a symbol's address would name a library the handle depends on, as it did: `libxcb-dri3.so.0` read as libxcb's file and `libpulse.so.0` as libX11's), the Vulkan loader's version, EGL's client extensions. |
| `video` | The game's own video start (`ico_video_start_orders` with the order the game picks here, `start_guard_base_order`). |
| `gfx` | One window system with one graphics API (below). |
| `audio` | SDL's audio drivers, the default playback device opened and closed (nothing played), for SDL's own choice and for each of pipewire, pulseaudio and alsa. |
| `card` | The graphics device's primary node (`dg_probe_card.c`): a GBM device on the first `/dev/dri/card*` that opens for reading and writing, EGL on it (`EGL_PLATFORM_GBM_KHR`), an OpenGL (4.3, 4.2, 3.3 core) or OpenGL ES (3.2, 3.1, 3.0) context, its vendor, renderer, version and extension count, what the game's backend needs of it (`gl_es_needs_judge` for OpenGL ES; OpenGL 4.3, or 4.2 with the backend's list, and clip control), then a draw test into a 512x448 texture (a shaded and a textured pixel in ns by the wall clock around `glFinish`) and `glReadPixels` of 640x448 and of the display's size in ms. With `soft` in place of `card` the same test on Mesa's surfaceless platform with `LIBGL_ALWAYS_SOFTWARE=1`, for the comparison. libgbm, libEGL and the GL entry points (through `eglGetProcAddress`, so `libGLESv2.so.2` is not needed) are loaded at run time. |
| `cardshow` | Pictures drawn on the primary node and shown in a window of `x11` or `wayland`: `shm` reads each back (`glReadPixels`) into shared memory (X11: SDL's window surface; Wayland: `wl_shm` buffers of its own on SDL's surface), `dmabuf` (Wayland) hands the GBM surface's buffer to the session's `zwp_linux_dmabuf_v1` without a copy and reports the compositor's `created`, `failed` or protocol error. 30 pictures of 960x720 (the game's window size) or of `ICO_DIAGNOSE_SIZE`; how many were shown, in what time, and a picture's drawing apart from its presenting (the read back and the hand-over to the window), since on issue 243's Chromebook the game's log put the present calls (106 ms a picture on X11) ahead of the drawing. On Wayland the wait for the compositor's frame after the hand-over is a third figure (`show_wait_ms`), not part of the presenting: it is the compositor's pace and its own work on the picture. The rows through a bridge of the check's own end with the bridge program's status; when the row ran to its last step a line says that the end is the bridge program's own. A combination whose device reads `virgl (...)` counts as having reached the virtual graphics device whatever the host draws with. |
| `venus` | Mesa's Vulkan driver for a virtual GPU alone (`VK_DRIVER_FILES` set to `virtio_icd.json` by the parent, `VN_DEBUG=init`): the instance, the devices it lists. |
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
work folder (the cache, the progress file and the lines of a bridge instance of the check's own)
is removed at the end. Every child gets its cache variable from one function
(`dg_child_cache_var`): the folder's cache, or no cache at all (`MESA_SHADER_CACHE_DISABLE=true`)
for the progress window and when there is no work folder. The progress window needs it because
SDL shows a window surface through OpenGL where the window system has no surface of its own
(Wayland), and it has no cache folder because it outlives the work folder by two minutes: a cache
there would be written to after the folder's removal. The parent loads no graphics library. The
lines a new bridge instance writes to its standard error while it starts and runs go to a file of
the work folder and from there into the report (`bridge: the new instance's own line: ...`), not
into the Terminal. `ICO_RD_RATECARD`,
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
  processors the process may use and the cgroup's quota, memory, uptime (seconds, and "about" hours and minutes to the nearest minute) and boot id, ChromeOS's
  markers, `/proc/version`, the versions of the graphics, window and sound packages from
  `/var/lib/dpkg/status` (no package manager is run), Vulkan drivers and layers, EGL vendors,
  Mesa's driver files, the environment (values only for display and driver variables; presence
  only for paths that could name the user).
- **B. The graphics device and the window systems**: the game's two device access lines
  (`gpu_access_linux.h`), the process's groups, each `/dev/dri` entry with owner, group, mode and
  open result, the virtio GPU's features, the session's sockets, and the `drm`, `x11`, `wayland`,
  `libs` and `video` children. On ChromeOS's Linux environment also its window bridge
  (sommelier; `dg_bridge_write`, `bridge_tools`): whether the units' template files are
  installed (`ico_gpu_access_bridge_units`), `/dev/wl0` and the Wayland socket's file with owner
  and mode, the processes named sommelier or Xwayland from `/proc` with their state letter and
  start time (no command lines), and, each in a child with an 8 s limit, `systemctl --user show
  -p LoadState,ActiveState,SubState,Result,NRestarts,ExecMainStatus,ActiveEnterTimestamp,InactiveEnterTimestamp`
  for `sommelier@0`, `sommelier-x@0`, `sommelier@1` and `sommelier-x@1`,
  `systemctl --user list-units 'sommelier*' --all`, and `journalctl --user -u` those four units
  `-n 40 --no-pager -o short-iso` (those units' lines only, each cut to 300 bytes; nothing else
  of the journal). The four are the bridge's two services, `sommelier@` for Wayland programs and
  `sommelier-x@` for X11 programs, each for the displays numbered 0 and 1 (the unit's
  "Parent sommelier listening on socket wayland-%i",
  https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-sommelier/sommelier@.service;
  the second display's variables in `sommelier.sh` beside it); the summary reads display 0's.
  `cros-garcon.service`, which was read too, is not: it is not the window bridge but ChromeOS's
  daemon for "application launching, accessibility, handling intents, opening files"
  (https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/README.md), so its
  journal lines are about what the player started and opened, not about windows. A system without `systemctl` or `journalctl` gets a line saying so. Nothing
  is started, stopped or changed. The Terminal's step for it ends with `done (N s)` or `no
  answer from the service manager (N s)`, or `not asked: this system has no systemctl (N s)`. Then, on ChromeOS only, a window bridge of the check's
  own (`bridge_own`, the game's `port/platform/win_bridge.h`): three `bridge:` lines, the
  session's Wayland socket asked for its globals and the X display's socket asked for its
  connection setup, each over a plain socket with a limit (4 s and 2 s) and with the answer's kind and
  time, then `a new bridge instance (<program> --parent on a socket of its own, started
  and ended by this check): <result>`, the result one of `win_bridge_private_words`. The program
  is looked for in every place of `WIN_BRIDGE_PROGRAM_PLACES` (`win_bridge_program_find`):
  `/usr/bin/sommelier`, which the unit runs (`ExecStart=/usr/bin/sommelier`,
  https://chromium.googlesource.com/chromiumos/containers/cros-container-guest-tools/+/HEAD/cros-sommelier/sommelier@.service,
  one unit file for the container and for the Linux without one), then
  `/opt/google/cros-containers/bin/sommelier` (the folder ChromeOS shares its own programs into
  Linux through: the same package's `BUILD` links `sommelier.elf` there) and
  `/usr/local/bin/sommelier`; with none there the line lists the places. The Terminal's step
  gives the time the session's own sockets took and the new instance's result with its own time. When the new
  instance answers, the `video` child runs once more with `WAYLAND_DISPLAY` naming its socket
  (the row `A new bridge instance: the game's window system start through it`), and a fourth
  line says `opens the window system: yes`, `no` or `not tried` with the reason (no bridge program
  was found, the new instance did not start, or it gave no answer). The instance
  is a child of the check, ended and collected before the next section, except when the
  session's Wayland socket gave no answer and the instance's window system started: then it
  stays to the check's end, `WAYLAND_DISPLAY` names it for the children and every Wayland row of
  sections B and C goes through it, as the game plays through its own (a fifth `bridge:` line
  says so; `DgFacts.bridgeOwnUsed`), and the summary has a `Window service:` line after `Use:`
  with the bridge's sentence and what other Linux apps can expect. No service and no other
  app's window is touched. The summary's sentence for it follows the bridge's in the stalled
  cause's line (`DgFacts.bridgeOwn`, `bridgeOwnVideo`): no answer from ChromeOS either, the
  connection closed, not started, or ChromeOS's answer; with the answer the "What is known"
  line says that Linux's own bridge services have stopped and that the game starts a bridge of
  its own, in place of the Chrome restart's words.
- **C.** Each window system with each graphics API: one `gfx` child each, with its results and the
  port's own log lines.
- **D. Sound**: the `audio` children.
- **E.** The graphics chip through the graphics device's primary node (`card_section`), only when
  the render node did not open for this user and a `/dev/dri/card*` does. The kernel lets a
  client of the primary node that is not the DRM master use every ioctl marked
  `DRM_RENDER_ALLOW` (`drm_ioctl_permit`,
  https://elixir.bootlin.com/linux/v6.6/source/drivers/gpu/drm/drm_ioctl.c#L530), and virtio_gpu
  marks all of its own so since Linux 5.4 ("drm/virtio: drop DRM_AUTH usage from the driver"), so
  the question is which of Mesa's and ChromeOS's ways use that node. One child each, in this
  order: `session:` lines for each sommelier and Xwayland process with the `/dev/dri` nodes it
  holds open (`/proc/<pid>/fd`); `card` with OpenGL, `soft` with OpenGL, `card` with OpenGL ES,
  `soft` with OpenGL ES; when a context was made, `cardshow` with shared memory on X11 and on
  Wayland and without a copy on Wayland, each at the game's window size and again at the
  display's; with a bridge program on the system, the `gfx` child
  for Wayland with OpenGL and with OpenGL ES started as the only program of a sommelier of the
  check's own (`<program> --force-drm-device=<node> --enable-linux-dmabuf --stable-scaling
  <this program>`: sommelier hands its program the connection as `WAYLAND_SOCKET` and ends with
  it; not `--parent`, which does not hand that option on to the process it starts for each
  program; without the option sommelier looks for render nodes only); the `venus` child as the
  system is; where a render node exists, the `venus` child with `ICO_DIAGNOSE_NS=<node>`, which
  first puts the primary node in the render node's place for itself alone (`dg_card_ns_enter`: a
  user and mount namespace of its own, the one node bound over the other; no rights asked for,
  nothing outside the process changed) and reports `ns entered` or `ns refused` with the reason;
  and, when that lists a device, the `gfx` child with Vulkan on Wayland and on X11 the same way.

**Nothing personal.** The report is attached to a public issue, and its second line promises
facts about the system's graphics and sound only. So (`dg_report.h`):

- A journal line loses its host field (`dg_journal_cut_host`, in the parent, on every line of the
  `journalctl` child and on that child's quoted last line): `-o short-iso` prints
  `<stamp> <host> <program>[<pid>]: <text>`, and the host is the machine's name, the owner's to
  choose. A line that does not begin with such a stamp (`-- No entries --`) or whose second
  field is already the program's (it ends with a colon) is left whole.
- The user's name is not written. The game's device access line prints `user 1000 (<name>)` in
  the game's log, which stays on the player's computer; the report's copy of that line reads
  `user 1000 (this user)` (`dg_access_write`). A `/dev/dri` entry owned by the user reads
  `owner this user`, and the user's own group, which carries the user's name, reads
  `1000 (this user's own group)` in the process's groups (`dg_name_shown`). The user's number and
  the other groups' names stay: the device's access is decided by them.
- No line carries the home folder's path: `dg_report_hide_home` (from `HOME`) makes every line
  written pass `dg_home_cut`, which puts `~` for the folder and for a path under it (a library
  loaded from it, a driver's message naming a cache in it; the children's own text is not the
  program's to word). The report's own path and the work folder's are on the Terminal and in the
  progress window only.
- The host name is read nowhere (`uname`'s node name is not printed), no process's command line is
  written, and the environment's values are printed for the display and driver settings only.
  A `DISPLAY` that names another machine (`host:0`) is printed as it is set, in the report's
  lines and in the game's own.

## The summary's rules

`dg_verdict.c` reads the facts only (unit-tested over fake results, `dg_verdict_test`):

- A combination works when it presented a picture. Among those that work, one on a graphics chip
  is preferred; then, among those whose measured cost (textured pixel, else shaded pixel) is
  within 10 % of the lowest (`DG_PICK_MARGIN`), the first in the game's order of APIs (Vulkan,
  OpenGL, OpenGL ES) and of window systems (Wayland first on ChromeOS, X11 first elsewhere, as
  `start_guard_base_order`). The margin is there because a plain "lowest wins" changed the line
  between two runs of one machine: X11 on llvmpipe and lavapipe read 41.87 ns on Vulkan against
  42.27 on OpenGL in one run and 41.42 against 41.01 in the next, and one row's own figure
  ranged over 6.4 % in four runs (Vulkan 41.42 to 44.09 ns; OpenGL 40.68 to 42.30, 4.0 %). 10 %
  is above that spread and far below a difference that matters (the speed classes are 2.5 times
  apart).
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
  wall time. The Terminal's progress line for a row uses the same judgement over the rows run so
  far, and a row judged before the one that gives it away is said again after the last row
  (`... with every row measured: ...`).
- A graphics API that fails where its window system opens a window gets a note line.
- When no combination reaches a chip, the cause, in this order: no `/dev/dri` or no render node
  (on ChromeOS: the `chrome://flags#crostini-gpu-support` setting); the node there but refused
  (`EACCES` with a mode that only its owner may open, the user not in its group, the group listed but not held since Linux started
  (on ChromeOS `turn the Chromebook off and on again`, elsewhere `log out and in again, or restart the computer`),
  another error); the node opens but its driver offers no 3D (virtio_gpu with neither virgl nor
  Venus), or a graphics driver's own first line (`MESA-LOADER`, `libEGL`...). When no window opens
  at all, the window systems' failure is given first.
- On ChromeOS the no-node cause says what is known of the setting: `chrome://flags#crostini-gpu-support
  set to Enabled, then the Chromebook turned off and on again: ChromeOS reads the setting when
  Linux starts, and the Restart button on that page restarts Chrome only, with Linux still
  running.` ChromeOS reads the setting when the Linux virtual machine starts
  (`CrostiniManager::StartTerminaVm` sets `enable_gpu` on the request that starts it,
  https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ash/crostini/crostini_manager.cc),
  the flags page's Restart button restarts Chrome inside the user's session
  (`FlagsUIHandler::HandleRestartBrowser`,
  https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ui/webui/flags/flags_ui_handler.cc),
  and the virtual machines' service stops with the session, not with Chrome (`stop on stopping
  ui`,
  https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/init/vm_concierge.conf).
  With the uptime read, the line ends `Linux has been running for about 39 h 57 min; a setting
  changed since then is not in force.` (`dg_uptime_words`: seconds under a minute, else to the
  nearest minute with "about"): the fact, not a guess at what the player did.
- When no window opened and the session's window system does not answer
  (`dg_verdict_session_stalled`: `DISPLAY`'s socket named but refusing or missing, or the Wayland
  socket taking a connection while the compositor stayed silent in its own probe or in a
  combination's video start), that is the first cause, before every other (`cause_stalled`).
  Issue 243's report of 2026-12-20 is the case: a Chromebook's Linux up for 144333 s whose
  `DISPLAY :0` socket refused and whose `wayland-0` socket answered with the compositor silent
  for 10 s, in the boot in which the game had opened an X11 window two days before. The
  Terminal's older advice for a display that does not answer (start the program from the
  desktop's Terminal app) is left out then.
  - On ChromeOS: `Cause: ChromeOS's window service for Linux apps has stopped answering, so no
    Linux app can open a window:` with what was found, then `What is known: this happens after
    Chrome was restarted while Linux kept running (for example by the Restart button on
    chrome://flags): ChromeOS makes its side of the window service once, when Linux starts. It
    comes back when the Chromebook is turned off and on again; then run this check again. Linux
    has been running for about 40 h 6 min. Nothing below can be judged before a window opens.`
    This is known from ChromeOS's source, not from a run on a Chromebook, and the words do not
    say it was tried. Linux's only window path is one Wayland socket that the virtual machines'
    service makes when the virtual machine starts and hands to Chrome
    (https://chromium.googlesource.com/chromiumos/platform2/+/HEAD/vm_tools/concierge/vm_wl_interface.cc);
    Chrome's side of it lives in the Chrome process and is not made again after Chrome restarts
    (https://chromium.googlesource.com/chromium/src/+/HEAD/chrome/browser/ash/guest_os/public/guest_os_wayland_server.cc),
    while Linux keeps running through a restart of Chrome (the two sources of the item above).
    So the socket still takes connections and nobody answers, which is the report's pattern, and
    only a new start of the virtual machine makes a new one. The summary names the Chromebook
    turned off and on again, and nothing to do inside Linux: no menu of the Terminal's icon and
    no line to type.
  - Elsewhere: `Cause: the window system of this session has stopped answering, so no window
    can open:` and `Try this first: log out and in again, or restart the computer, then run this
    check again.`, with `This system has been running for about N min.` and that whether it
    cures it is not known until it is tried.
- On ChromeOS that cause's line also says what is known of the window bridge inside Linux
  (`bridge_words`), the first that holds: a service of it failed (`ActiveState=failed`, inactive
  with a result other than success, or activating with restarts counted: its state, result and
  restarts); a sommelier process stopped or a zombie (`its one process is stopped ...` for a
  single one, else `N of its M processes ...`); `sommelier@0` active with a process there:
  running but not answering; a process there otherwise: `is running (N processes)` with what its
  services say (`this Linux has no services for it` when systemctl answered and neither unit
  exists, its service's state when the unit is there but not active, `Linux's service manager
  gave no answer about its services` when there is no systemctl or its user manager did not
  answer); no process, systemctl answered and neither unit exists (and no unit file): no such
  services; no sommelier process. The units and where their files are installed:
  cros-container-guest-tools, `cros-sommelier/BUILD` (`/usr/lib/systemd/user/`) and
  `sommelier-x@.service` (`Restart=always`, `WantedBy=default.target`). These are facts for the
  report's reader; the summary asks for nothing to be done with them.
- On ChromeOS with no new bridge instance asked (`bridgeOwn` not tried, no program found, or not
  started) the line after the cause is `Not told apart:` in place of `What is known:`: the test
  that separates ChromeOS's side from Linux's side was not made, both known causes are given,
  and a failed service adds that its state points to Linux's side. `What is known: this happens
  after Chrome was restarted ...` is said only when a new instance got no answer from ChromeOS
  either.
- `Not finished:` (`DgFacts.shortStep`): the libraries step ended by the check at its limit; the
  report is short of that step's lines.
- After the window systems' line, when section E ran (`dg_card_text` over `DgCard`): a first
  line saying that the lines up to `Route:` are for the game's makers and ask nothing of the
  player, `Graphics chip through <node> (...)`, a row for OpenGL and for OpenGL ES on it (no
  context and why, or who draws with renderer and version, whether the game's needs are met and
  what is missing, the textured and shaded pixel with the processor's figures of the same test,
  the read-back times), the pictures in a window by shared memory and without a copy (each size
  named; a second size that failed as the first reads `failed the same way`), a second bridge of
  the check's own, Vulkan as the system is and with the node in the render node's place, the
  session's own X server and bridge, then one `Route:` line.
- Who draws is read from the renderer's or device's name by one rule for every row and the Route
  line (`dg_reach_of`, the game's `ico_gpu_reach_of` in `port/platform/gpu_reach.h`, which its own
  way to the device judges by as well): Mesa's virtual graphics device (`virgl (...)`, `Virtio-GPU Venus (...)`)
  is reached whatever is behind it, and when the host's name in it is a processor renderer
  (llvmpipe, softpipe, swiftshader, lavapipe, swrast, software rasterizer, in any case of
  letters) the row says `reaches the virtual graphics device, but the host behind it (ChromeOS's
  side) draws with the processor`; any other name with one of those words is `drawn by the
  processor all the same` (Mesa's GBM platform falls back to it without an error) and counts as
  not reached; any other name `reaches the graphics chip`. The game's own software flag is not
  used for these rows: it calls the virtual device on a processor host software, which is true
  of the speed and not of the route.
- The Route line names every route that reached the device (drawn on the node and shown without
  a copy; drawn on the node and read back; a second window bridge of this check's own on the
  node; Vulkan with the node in the render node's place), each figure with its measure: `a
  picture presented in` is the hand-over to the window with the wait for the window system's
  frame given apart (`then ... ms until the window system's frame`), a bridge or Vulkan row's
  `an empty picture shown in ... ms, its wait for the frame included` is the game's renderer's
  own figure. It ends `these reached the graphics chip`, or, when a route's host draws with the
  processor, `these reached the virtual graphics device, but the host behind it (ChromeOS's
  side) draws with the processor, so no graphics chip is in use`; else `..., but none of its
  pictures reached a window` or `no route through <node> reached the graphics device`.
- When the session's bridge gave no answer and the Wayland rows went through the check's own new
  instance (`DgCard.ownBridge`), the copy-free row names that instance, not the session's
  service. The session's line reads the session's processes alone: the check's own instance and
  the processes it started are left out (`win_bridge_pid`, each process's parent), and with none
  left the line says `no process of its window bridge is running` (`bridgeHolds` -2).
- A row through the second bridge whose process ran to its last step, after which the bridge
  program ended badly (`bridge_row_end`): the row's heading and Terminal line are the row's own
  end, a line under the heading and the Terminal add that the bridge program ended with a fault
  after it, and the summary's row says `works, ...; after the row had ended the bridge program
  itself ended with a fault (SIGSEGV)`. A row that did not run to its end quotes the last of its
  lines that names a failure (FATAL, ERROR, error, failed), not the bridge program's last line
  whatever it says.
- With section E in the summary (`DgFacts.cardTried`), a stalled window service's cause ends `The
  rows that need a window cannot be judged before one opens; the lines on the graphics device
  further down that need none stand.` in place of `Nothing below can be judged before a window
  opens.` A summary has one `Cause:` line: beside a stalled window service the graphics device's
  finding starts `Also found:`.
- The window's closing sentence in the Terminal is printed only when the window was shown and its
  process is there; the Terminal's `Done in` and the report's `The check took` are one figure.
- The progress window's line says what is known (`dg_window_words`): the helper writes a mark
  when its window system's start returned, when its window was made and at its first picture
  (`DG_WINDOW_MARKS_SUFFIX`, a file beside the progress file), and only the last makes the line
  `shown on Wayland`. A helper still waiting in its window system's start at the check's end is
  ended by the check and reported `never shown`; before, a helper that was merely running read
  `open`.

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
  middle left out, the protocol's parser. About two seconds. Also the libraries probe's file
  names (`dg_lib_file`) with the C library's own files: `libm.so.6` is named by its own file
  though a symbol found through its handle (`printf`) belongs to `libc.so.6`, and a soname that
  does not exist gives no handle and no file. And the shader cache variable every child is
  started with (`dg_child_cache_var`): the work folder's cache, or no cache at all with no
  folder, an empty one or a path with no room.
- `diagnose_report` (`dg_report_test`): the report's name, a second open refused, lines on the
  disk as they are written, the summary put on top, a long line whole, a writer killed after two
  lines leaving them and the unfinished line; and what the report must not carry, over made-up
  lines: a journal line without its host field (a plain name, one with dots and dashes, a line
  with no host such as `-- No entries --`, a line whose second field is the program's), the home
  folder's path as `~` in a line and in the file with the head put on top, the user's own name
  as "this user".
- `diagnose_verdict` (`dg_verdict_test`): the summary's decision table over fake results (a chip
  on OpenGL with Vulkan on the processor, no node on ChromeOS, the node's group not held, listed
  but not held, another refusal, virtio_gpu without 3D, a driver's words, X11 ending by `SIGPIPE`
  with Wayland working, no window at all, a window with every API failing, the quickest processor
  combination and the game's order among those within 10 % of it (both sides of the margin, on
  and off ChromeOS, the two runs of one machine that read Vulkan and OpenGL, chips), a timer that disagrees with its wall time by
  its textured or its shaded figure, the speed classes; issue 243's report by hand, the window
  system that has stopped answering: on ChromeOS the cause and "What is known" word for word
  and before the flag, each half of the pattern alone, the cases that are not it, elsewhere the
  step to try; the no-node cause's words with and without the uptime; the window bridge's cases
  over made-up `systemctl show` lines (a failed service, running but silent, a held process as
  one of several and as the only one, a service started again and again, a process with no
  services, with a service that is not active and with no answer from systemctl, no such
  services, no process) and the check's own bridge instance (no answer from ChromeOS, its
  connection closed, not started, nothing said without sommelier, and ChromeOS's answer with
  and without the window system's start, whose cause and "What is known" name Linux's own
  services, and the `Window service:` line when the rows went through it and one presented);
  with no new instance asked (not tried, no program, not started) `Not told apart:` in place
  of "What is known", a failed service pointed to; a step ended at its limit (`Not finished:`);
  the primary node's lines (`card_cases`: not tried, OpenGL ES reaching the chip with both ways
  to a window, the copy-free way refused, reached with nothing shown, the game's needs not met,
  a context drawn by the processor, a second bridge of the check's own and its program's fault
  after a finished row, Vulkan with the node in the render node's place and that place refused;
  the one rule for who draws (`dg_reach_of`) and one renderer read the same in every row and
  the Route line, the virtual device on a processor host reached with the host's clause; the
  check's own instance named in the copy-free row and no session process running; a row failed
  at both sizes; every Route figure with its measure; no "the port" and no "the game's own"
  bridge in the block); one `Cause:` line beside a stalled window service and the sentence on
  what can be judged with and without the primary node's lines;
  every summary made there is checked to hold none of the words that ask the
  player to end Linux or to type a line (the test's `summary`); the
  uptime's words (to the nearest minute, "about", seconds exact under a minute); the progress
  window's words, never "open" for a helper that is
  only running).
