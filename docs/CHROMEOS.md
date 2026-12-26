# Playing on a Chromebook

[Back to the front page](../README.md)

> [!NOTE]
> One player has run the game on a Chromebook so far: an ASUS Chromebook
> CX15 with a two-core Celeron. There, Linux was not using the graphics
> chip, so the processor drew every picture and the game ran at 2 to 4
> pictures a second at Original: too slow to play. When that happens the
> game says so on screen, with the cause and every step to take, and
> **Options > Graphics > Why is the game slow?** shows it again; this
> page explains the reasons ([Graphics](#graphics)). Those messages and
> the way the game looks for the graphics chip are new and have not been
> tried on a Chromebook yet. How fast the game runs on a Chromebook whose
> graphics chip Linux does use has not been measured.

A Chromebook runs the **Linux version** of the game, inside ChromeOS's
**Linux development environment** (a Linux system that ChromeOS runs in a
window of its own). The Android version is built for ARM processors only;
on a Chromebook with an Intel or AMD processor it may not install or run,
and it has not been tried there.

## What you need

- **A Chromebook with an Intel or AMD processor** that offers the Linux
  development environment. Most Chromebooks from 2019 on do. A Chromebook
  from a school or a workplace may have it switched off by whoever manages
  it; then the game cannot run there.
- **Free storage** for the Linux environment (ChromeOS suggests a size
  when you set it up), and beside it your disc image and about 1 GB for
  the files the game makes from it.
- **Your own disc image of ICO**, as on every other device
  ([The seven discs](../README.md#the-seven-discs)).
- A controller is optional: the keyboard works. See
  [Controllers](#controllers).

## 1. Turn on the Linux environment

1. Open **Settings**, choose **About ChromeOS**, then **Developers**.
2. Beside **Linux development environment**, choose **Set up** and follow
   the steps. It takes a few minutes.
3. When it is done a **Terminal** window opens. You can open it again
   later from the launcher: it is the app named **Terminal**.

If there is no **Linux development environment** row, your Chromebook does
not offer it (or its manager has switched it off).

### If Linux was set up a long time ago

The game needs the Linux environment to be **Debian 12** or newer. One set
up in the last few years is. A very old one can still be Debian 11, which
stays so through ChromeOS updates; the game does not start there (the
Terminal prints a line that names `GLIBC`).

To see which one you have, type this in the Terminal and press Enter:

```
cat /etc/os-release
```

The first line names the version. If it is older than 12, the simplest way
is to remove Linux (**Settings > About ChromeOS > Developers > Linux
development environment > Remove**) and set it up again. **Removing it
deletes everything in "Linux files"**, so copy what you want to keep to
another folder first.

## 2. Download the game and unpack it

1. On the [releases page](https://github.com/nathanialf/ico-pc/releases/latest),
   download the file whose name ends in **`-linux.tar.gz`**. Do not take the
   AppImage: it needs a part that the Linux environment does not come with.
2. Open the **Files** app and drag the downloaded file from **Downloads**
   into **Linux files**.
3. In the Terminal, type this and press Enter (the `*` stands for the
   version in the file's name):

   ```
   tar -xzf ico-pc-*-linux.tar.gz
   ```

   A folder whose name starts with `ico-pc-` appears in **Linux files**.

## 3. Put your disc image beside the game

In the **Files** app, drag your disc image into the game's folder inside
**Linux files** (the folder with `ico_pc` in it), and give it the name the
game looks for:

| Your disc | Name |
|---|---|
| European | `Ico_PAL.iso` |
| Japanese | `Ico_JPN.iso` |
| Korean | `Ico_KOR.iso` |
| North American | `Ico_USA.iso` |
| Asian | `Ico_CN.iso` |
| August 2001 preview | `Ico_AUG6.iso` |
| June 2001 magazine demo | `Ico_JUN26.iso` |

An image that ends in `.chd`, `.bin` or `.cue` keeps its own ending. The
file must be inside **Linux files**: the game cannot see **Downloads** or
a USB drive unless you right-click that folder in the Files app and choose
**Share with Linux**.

## 4. Start the game

In the Terminal, type these two lines, pressing Enter after each (press
the Tab key after `ico-pc-` to fill in the rest of the folder's name):

```
cd ico-pc-*/
./ico_pc
```

The first start copies the game's files out of your disc image and
prepares its graphics, which takes a while; later starts are quick. Your
saves and settings are kept in the Linux environment
(`~/.local/share/ico-pc/ico-pc/`), and the `logs` folder is in the game's
folder.

### Find your saves and the pictures F12 makes

The folder with your saves also holds the `dumps` folder, where **F12**
puts the files for a bug report. It is inside a folder named `.local`,
and the Files app does not show folders whose names start with a dot
until you ask for them:

1. Open the **Files** app and choose **Linux files**.
2. Press **Ctrl + .** (Ctrl and the full stop key). Hidden folders appear;
   the same keys hide them again.
3. Open `.local`, then `share`, `ico-pc`, `ico-pc` and `dumps`.

The game also shows the whole path itself, after you press F12 and on
**Options > Save a picture for a bug report**. The shortcut is on
[Google's list](https://support.google.com/chromebook/answer/183101); we
have not tried it on a Chromebook ourselves.

## Graphics

You do not need this section to get the game going: **the game itself
tells you what to do**, on screen, when something here is wrong. This
section explains why it asks for what it asks.

Everything described here is new. It was written from the one player's
reports and logs, from ChromeOS's source code and from Google's notes on
ChromeOS, and the game's messages have not been seen on a Chromebook yet.
If a message says something else than this page, or what it asks for
does not help, tell us what it said and send the log
([below](#if-something-goes-wrong)).

### What the game shows

The game should draw with the Chromebook's graphics chip. When Linux
cannot use it, the processor draws every picture instead, and the game is
far too slow to play: 2 to 4 pictures a second on the one Chromebook
measured.

The first start that draws with the graphics chip takes longer than the
later ones: ChromeOS prepares the game's drawing programs one after
another while the start-up screen is up. The screen can stand still for
half a minute at a time on a small processor; that is not a crash. Let it
finish. When the game's version changes it can happen once more.

The game checks this each time it starts. If the processor is drawing, a
box on screen says so for about 20 seconds, with the
cause it found and, when there is something you can do, every step to
take. The steps are all there; nothing has to be looked up.

You can read the box again whenever you like: open **Options >
Graphics** and choose **Why is the game slow?**. It shows the same box
again, for the cause found on your Chromebook. The row is only there
while the processor is drawing. On the same page, **Graphics API** shows
**(processor)** after the way of drawing, for example
`Automatic (processor)`. When the graphics chip draws the game, the line
under that row says so.

### Why the Chromebook has to be turned off and on

ChromeOS decides whether Linux gets the graphics chip from one of its
own settings, `chrome://flags#crostini-gpu-support`. That setting is
outside Linux, so the game cannot change it for you, and in ChromeOS's
current source code it is off unless someone switches it on.

ChromeOS looks at that setting at one moment only: when it starts Linux.
Changing it while Linux is running changes nothing yet.

The page with the setting offers a **Restart** button once you change
something. That button restarts Chrome only. Linux keeps running
underneath with the old setting, so the game still has no graphics chip.

It also does harm. Chrome is the part of ChromeOS that puts the windows
of Linux apps on the screen. After that button has restarted Chrome, the
Linux that kept running gets no answer from it any more, and Linux apps,
the game among them, may show no window at all. This is what happened to
the one player who has tried: for two days no Linux app opened a window,
and the game waited and closed without showing anything.

Turning the Chromebook fully off and on again starts Linux afresh. That
is the moment ChromeOS reads the setting, and the windows of Linux apps
work again with it. So the one step does both, and that is why the
game's box says to leave the **Restart** button alone and to turn the
Chromebook off and on instead.

### When the setting is on and the processor still draws

On that player's Chromebook, with the setting on and the Chromebook
turned off and on, Linux did have the graphics chip, and the game still
drew with the processor. ChromeOS makes your Linux user without the
right to open the chip the usual way, so the game was turned away.

The game now gets there by another way, by itself. You do not have to do
anything, and the game never asks for administrator rights.

Linux apps on a Chromebook show their windows through a small ChromeOS
program that carries their pictures to the screen. The game starts one
of its own, for itself alone, and tells it to use the graphics chip
through a second door that your Linux user is allowed to open. The game
then draws with the chip through that program.

Before it relies on this, the game tests it. The first time you start
the game after turning the Chromebook on, a small black window named
ICO opens and closes once, just before the game's own window. On
our test setup the test took about a second. It checks that the chip is
really reached, that pictures arrive on the screen, and that drawing is
not slower than with the processor. The game remembers the answer until
the Chromebook is turned off, so later starts do not test again.

If the test passes, the game uses the chip and shows no box about being
slow. Its window then has no title bar for now, so you cannot drag it:
ChromeOS gives none to a window that is opened this way. When the game
draws with the processor, its window has ChromeOS's own title bar. When
you close the game, the small program closes with it. Nothing is
installed or changed on the Chromebook.

If the test does not pass, the game starts exactly as it did before, with
the processor, and the box says that Linux has the graphics chip but the
game could not use it. In that case the game has found no setting that
fixes it: the box asks you to send us the log
([below](#if-something-goes-wrong)), which says what the test found, so
we can fix the game. To let the game test again, set **Options >
Graphics > Graphics API** to **Automatic**, turn the Chromebook off and on
again, then start the game again. That may not help.

If the small ChromeOS program does not answer, the game waits about ten
seconds for it and then starts with the processor. After two such starts
in a row it does not ask again until the Chromebook is turned off and on.

If you chose the **Graphics API** yourself in **Options > Graphics**,
that choice can keep the game from the graphics chip:

- With **Vulkan** the game does not use this way at all.
- With **OpenGL** or **OpenGL ES** it tries this way with that one only.
- If you change to one that the processor draws while the game is
  running, the game gets slow from that moment.

The game looks for the graphics chip only when it starts. A game that
started with Vulkan stays on the processor, also after you change the
**Graphics API** to OpenGL, OpenGL ES or Automatic and choose **Apply** and **Keep**:
the box then says that this start did not try the chip and that the next
one will. Close the game and start it again.

If the box says that you chose the Graphics API yourself, set it to
**Automatic** and start the game again; the box says so if the game
cannot use the chip. If the box says that the next start may use the
graphics chip, start the game again to try it. The game never changes
your choice itself.

If the box says the cause is not known, send us the log as well.

Google's own notes say that in the newer Linux environment (the one
ChromeOS sets up from version M147 on) the graphics chip may still work
but is not supported and will not be fixed
([ChromeOS developer news](https://developers.google.com/chromeos/app-development/develop/news)).

This way of reaching the chip has been tried on the project's own test
setup, a copy of ChromeOS's Linux made for the purpose, and not yet on a
Chromebook.

### How the game looks for the graphics chip

The game normally draws with Vulkan. In the Linux environment Vulkan is
often there only as a stand-in that draws with the processor. When the
setting is **Automatic** (as it is from the start), the game passes over
such a Vulkan and tries **OpenGL**, then **OpenGL ES**, and keeps the
first one that has the graphics chip. Only if none has it does it go back
to Vulkan on the processor. You do not need to choose anything; if you
have set **Graphics API** to something other than Automatic yourself, the
game keeps your choice, so set it back to Automatic first.

If the game says it could not open its window, it lists each way of
drawing it tried and why that one did not start. Send us the log
([below](#if-something-goes-wrong)).

## The game's name and icon on the shelf

Started from the Terminal, the game may show on the shelf with no name and
a plain icon. Once the title screen has shown, open **Options > Extras**
and choose **Add to the applications menu**: the game then has its name
and icon in the launcher's **Linux apps** folder, and can be started from
there. The icon is a black I on ChromeOS's white circle. A player's
Chromebook has written the entry this way. An entry from a different
version, whose icon was too pale to see on that circle, is replaced by one
with the black icon when you start and close the game; that part has not
been tried on a Chromebook yet. If you had pinned the game to the shelf, pin it once more.

## Controllers

- The **keyboard** works; the keys are in [Controls](CONTROLS.md).
- A **USB controller** may need to be handed to Linux first: plug it in,
  then open **Settings > About ChromeOS > Developers > Linux development
  environment > Manage USB devices** and switch it on there. While it is
  switched on there, ChromeOS itself and Android apps do not see it.
- A **Bluetooth controller** is not passed on to Linux by ChromeOS, as far
  as its documents say. If yours works, tell us.

Which controllers work this way has not been tried.

## Sound

Sound goes through the Linux environment to the Chromebook's speakers or
headphones with no setup. If there is none, see
[No sound on Linux](TROUBLESHOOTING.md#no-sound-on-linux).

## The window

On a Chromebook the game opens its window through ChromeOS's own window
system first (Wayland), and through the older X11 way only if that one
does not open. When the processor draws the game it is the other way
round: there the game opens an X11 window first, because ChromeOS gives
only that kind a title bar to drag it by. ChromeOS enlarges the picture of
an X11 window to fit its screen, so it can look a little softer than in a
Wayland window. Other Linux computers keep X11 first. If a start ever
closes by itself before the game's picture shows, the next start tries
both ways in a short test of its own and opens the game with the one
that works; after two such starts in a row it uses the other way. You do
not need to do anything for this.

The game opens in a window. **Options > Display > Window mode** switches
to the whole screen, as on any Linux PC; the key at the top of the
keyboard that makes a window fill the screen works too.

The Chromebook's screenshot key may do nothing while the game's window is
selected (one player found this): open the menu at the clock in the corner
of the screen and choose **Screen capture** there instead.

## What to expect

- **Speed.** On the one Chromebook that has run the game, Linux was not
  using the graphics chip, and the game ran at 2 to 4 pictures a second
  (the game says on screen what to do; [Graphics](#graphics) explains it). With the graphics chip in
  use, Linux in ChromeOS still draws through an extra layer, which costs
  speed, and many Chromebooks have small processors; this has not been
  measured. If it is slow, open **Options > Display** and set **Preset**
  and **Frame rate** to **Original**.
- The sound and controllers on a Chromebook are untested. A report of
  what works on yours helps, even if everything does.

## If something goes wrong

If the game closes right after you start it, without a message, start
it once more: the second start tries another way by itself, and its log
says how the first one ended.

### The game waits and no window ever opens

Here the game cannot show you anything on screen, so it says what it
found in the Terminal you started it from, and in its log: ChromeOS's
window service for Linux apps is not answering, and it comes back when
the Chromebook is turned off and on again. This part explains what that
means.

The window service is the part of ChromeOS that shows a Linux app's
window on the Chromebook's screen. Chrome runs it, and makes its side of
it once, when Linux starts. If Chrome is restarted while Linux keeps
running, as the **Restart** button on `chrome://flags` does, the new
Chrome does not answer the Linux that is still running
([why](#why-the-chromebook-has-to-be-turned-off-and-on)). Every Linux
app is affected then, not only the game, and nothing inside Linux can
open a window.

Before it opens its window the game asks that service for an answer. If
none comes, it first tries to reach ChromeOS in a way of its own. This
works when only Linux's side of the service has stopped: the game then
opens its window as usual, and you do not have to do anything. It
changes nothing on the Chromebook and touches no other app's windows.

When ChromeOS's own side has stopped answering, the game closes by
itself within about ten seconds with the message above. **Turning the
Chromebook off and on again** starts Linux and the window service
afresh; after that, open the **Terminal** and start the game.

Not yet tried on a real Chromebook: this was written from one player's
report and from ChromeOS's source code. The
[diagnostic program](DIAGNOSE.md) checks for this too. If the game still
opens no window after the Chromebook was turned off and on, send us the
log, or the diagnostic program's report, on the [issue tracker](https://github.com/nathanialf/ico-pc/issues).

Open the game's folder in **Linux files**, then `logs`, and send
`ico-pc.log` with a [problem report](TROUBLESHOOTING.md#send-a-problem-report),
with the model of your Chromebook. The log's line that starts with
`ico_pc: graphics device access:` says what the game found about the
graphics chip. If you also saved a picture with F12, send its `.zip` from
the hidden `dumps` folder
([how to find it](#find-your-saves-and-the-pictures-f12-makes)). If the game printed lines in the
Terminal and closed before making a log, copy those lines instead.
