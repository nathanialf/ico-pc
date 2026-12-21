# The diagnostic program for Linux

The diagnostic program is a small separate download for Linux on x86-64 computers, Chromebooks
included. It checks how this computer can show the game's pictures and play its sound, and writes
what it finds into one text file you can attach to a report on GitHub. You need no game files for
it, and it does not start the game.

## What it does

- It looks at the system: the processor, the memory, the Linux version, the graphics and sound
  libraries, and the graphics device and its permissions.
- On a Chromebook it also looks at the part of Linux that shows windows (ChromeOS calls it
  sommelier). That part has two services, one for each kind of Linux app, and each can run once
  for each of two displays, so the program asks about four: whether they are running, as the
  system's own `systemctl --user` reports them, whether their programs are running, and the last
  40 lines they wrote to the system's journal. It reads the lines of those services only, nothing
  else from the journal and no other service's lines, it leaves the computer's name out of them,
  and it starts, stops and changes none of them.
- On a Chromebook it also asks ChromeOS's window service for an answer, and then starts a copy
  of that part of its own for a few seconds, as the game does, to see whether ChromeOS answers a
  new one. The copy belongs to the program only, is ended with the program at the latest, and
  no other app's windows are touched.
- It opens a few small windows, one after the other, with each way the game can draw (Vulkan,
  OpenGL and OpenGL ES) on each window system (X11 and Wayland). In each it draws a few plain
  pictures and times a short drawing test, a few seconds at most.
- It opens the sound device for a moment, silently, and closes it.
- When this user may not open the graphics device's usual entry (its "render node") but may open
  its other one (its "primary node", `/dev/dri/card0`), it tries the ways to the graphics chip
  through that one: drawing on it with OpenGL and OpenGL ES, showing those pictures in a small
  window, a second copy of ChromeOS's window part told to use it, and Vulkan. Each try runs in a
  process of its own and takes from a second or two to about a quarter of a minute. Nothing on
  the system is changed and no rights are asked for.
- It shows its progress in a small window, when one can open, and in the Terminal.
- It writes everything into one file beside itself, named like
  `ico-pc-diagnose-report-20261220-153000.txt`, with a short summary at the top.

The whole check takes about two minutes, longer on a slow computer. You do not need to do anything
while it runs.

## What it does not do

- It installs nothing and changes no setting. It asks for no password and needs no administrator
  rights.
- It sends nothing anywhere. It does not use the network. The report only leaves your computer if
  you attach it yourself.
- It reads no personal files. The report holds facts about the system's graphics and sound: names
  and versions of the parts, which ones answered, and how quickly. It does not hold your user
  name, the computer's name or the path of your home folder: where a line would name them, it
  says "this user" or `~` instead. Your user number (usually 1000) and the names of the system's
  groups you belong to are in it, because they decide whether the graphics chip may be used.
- It leaves no file behind but the report: the work folder it uses while it runs is deleted at the
  end, and none of its parts keeps a graphics cache in your own folders. (Opening the sound
  device may make the system's sound service note that a program used it; that is the system's
  own record, not a file of this program.) Its small progress window, when one was shown, stays
  open after the end so that the last lines can be read: it closes when you close it, or by
  itself after two minutes.

## How to run it

1. Download `ico-pc-diagnose-<version>-linux-x64.tar.gz` and unpack it (in the Files app: double
   click it, or open a Terminal in the folder and type `tar -xzf ico-pc-diagnose-*.tar.gz`).
2. Open the folder it made, `ico-pc-diagnose-<version>`. Double click `ico_pc_diagnose`, or open
   a Terminal in that folder and type `./ico_pc_diagnose` then Enter.
3. Wait until it says it is done. The last lines name the report file. Attach that file to your
   report on GitHub.

On a Chromebook, run it from the Terminal app's Linux (penguin) tab: move the downloaded file into
the Linux files folder in the Files app first.

If the folder of the program cannot be written to, the report goes to your home folder instead,
and the last lines say where. If no file can be written at all, copy the Terminal's text into the
report. The Terminal's text names the report's folder with your home folder written as `~`; the
line you typed the command on (the prompt) usually shows your user name, so leave that line out
if you do not want it in the issue.

If the program is stopped before its end, the report keeps what was found until then. Its first
line then says it is not finished.

## Reading the summary

The summary at the top of the report says:

- **Use**: the window system and drawing method that worked best here, if any did.
- **Graphics chip**: whether the computer's graphics chip could be reached, and by which way. When
  it cannot, the game draws with the processor, which is much slower.
- **Cause**: when the graphics chip cannot be reached, why: no graphics device in Linux, a device
  this user may not open, or a device whose driver does not start. On a Chromebook the usual cause
  is the setting at `chrome://flags#crostini-gpu-support`, which is off unless it was turned on.
  ChromeOS only looks at that setting when Linux starts, and the Restart button on that page
  restarts Chrome only, with Linux still running. So after changing it, turn the Chromebook off
  and on again. The summary also says about how long Linux has been running, since a setting
  changed after Linux started is not in use yet.
- **What is known**: on a Chromebook, when no window opened at all because ChromeOS's window
  service for Linux apps has stopped answering, the summary says so. This happens after Chrome
  was restarted while Linux kept running, for example by the Restart button on `chrome://flags`:
  ChromeOS makes its side of that service once, when Linux starts. It comes back when the
  Chromebook is turned off and on again. Then run the program again.
  If ChromeOS does answer the copy of that service's Linux part that the program starts for
  itself, the summary says so in a line **Window service**: then only Linux's side has stopped,
  the game opens its window by itself, and the program's Wayland results were measured the same
  way.
- **Not told apart**: when the program could not start that copy (no such program on this Linux,
  or it did not start), it cannot tell whether ChromeOS's side or Linux's side has stopped, and
  says so in place of "What is known", with both known causes. Turning the Chromebook off and on
  again brings the service back in both cases.
- **Try this first**: on other computers, when no window opened at all because the system's
  windows have stopped answering, the summary says so and names the step to try before anything
  else: log out and in again, or restart the computer. We do not know whether that always helps.
- **Progress window**: whether the program's own small window was shown.
- **Window systems**: whether X11 and Wayland each opened a window, and how one failed.
- **Not finished**: a step that the program ended because it took too long (a very slow or busy
  disk can do that). The report is then short of what that step reads.
- **Graphics chip through /dev/dri/card0** and **Route**: only when the usual entry to the
  graphics device does not open for this user and the other one does. One line for each way tried
  with what answered and how fast it drew, then the Route line, which names the ways that reached
  the graphics chip, or says that none did. Where the graphics device was reached but ChromeOS
  itself draws without a graphics chip behind it, each line says so. The block starts by saying
  that it is for the game's makers and asks nothing of you: it tells us how the game can use the
  graphics chip on such a computer by itself.

Then a table gives each window system with each drawing method: whether it worked, where it failed
if it did not, and how fast it drew.
