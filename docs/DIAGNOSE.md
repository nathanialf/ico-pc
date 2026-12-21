# The diagnostic program for Linux

The diagnostic program is a small separate download for Linux on x86-64 computers, Chromebooks
included. It checks how this computer can show the game's pictures and play its sound, and writes
what it finds into one text file you can attach to a report on GitHub. You need no game files for
it, and it does not start the game.

## What it does

- It looks at the system: the processor, the memory, the Linux version, the graphics and sound
  libraries, and the graphics device and its permissions.
- On a Chromebook it also looks at the part of Linux that shows windows (ChromeOS calls it
  sommelier): whether its two services are running, as the system's own `systemctl --user`
  reports them, whether its programs are running, and the last 40 lines those services wrote to
  the system's journal. It reads the lines of those services only, nothing else from the journal,
  and it starts, stops and changes nothing.
- It opens a few small windows, one after the other, with each way the game can draw (Vulkan,
  OpenGL and OpenGL ES) on each window system (X11 and Wayland). In each it draws a few plain
  pictures and times a short drawing test, a few seconds at most.
- It opens the sound device for a moment, silently, and closes it.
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
  and versions of the parts, which ones answered, and how quickly.
- It leaves nothing behind but the report: the work folder it uses while it runs is deleted at the
  end.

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
report.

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
  ChromeOS only looks at that setting when Linux starts, so after changing it, right-click the
  Terminal icon, choose **Shut down Linux** and open the Terminal again. The summary also says how
  long Linux has been running, since a setting changed after Linux started is not in use yet.
- **Try this first**: when no window opened at all because the system's windows have stopped
  answering, the summary says so and names the step to try before anything else. On a Chromebook:
  right-click the Terminal icon, choose **Shut down Linux**, open the Terminal again and run the
  program again. We do not know yet whether that always helps. When the part of Linux that shows
  windows can be started again on its own, the summary also gives one line to type in the
  Terminal that may work without shutting Linux down. The program never runs it itself.
- **Progress window**: whether the program's own small window was shown.
- **Window systems**: whether X11 and Wayland each opened a window, and how one failed.

Then a table gives each window system with each drawing method: whether it worked, where it failed
if it did not, and how fast it drew.
