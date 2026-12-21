# Playing on a Chromebook

[Back to the front page](../README.md)

> [!NOTE]
> One player has run the game on a Chromebook so far: an ASUS Chromebook
> CX15 with a two-core Celeron. There, Linux was not using the graphics
> chip, so the processor drew every picture and the game ran at 2 to 4
> pictures a second at Original: too slow to play. The game now says so on
> screen and names the cause ([Graphics](#graphics)). That message, the
> causes it names and the way the game looks for the graphics chip are
> new and have not been tried on a Chromebook yet. How
> fast the game runs on a Chromebook whose graphics chip Linux does use
> has not been measured.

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

## Graphics

Everything in this section is new and has not been tried on a Chromebook
yet: the box the game shows, the causes it names, the
steps below and the way Automatic looks for the graphics chip. It was
written from the one player's log, from ChromeOS's source code and from
Google's notes on ChromeOS. If
the box says something else than this page, or a step does not help, tell
us what the box said and send the log
([below](#if-something-goes-wrong)).

The game should draw with the Chromebook's graphics chip. When Linux does
not let it, the processor draws every picture instead and the game is far
too slow to play. The game checks this itself each time it starts: if the
processor is drawing, a box says so for about 20 seconds with the cause it
found and what to do, and **Options > Graphics > Graphics API** shows
**(processor)** after the way of drawing, for example
`Automatic (processor)`. On a Chromebook the cause is one of these:

- **ChromeOS is not giving Linux the graphics chip.** Type
  `chrome://flags#crostini-gpu-support` in Chrome's address bar and set
  that setting to **Enabled**, then **turn the Chromebook off and on
  again** and start the game again. The **Restart** button on that page
  is not enough: it restarts Chrome only, Linux keeps running with the
  old setting. This setting is outside Linux, so the game cannot change
  it for you. In ChromeOS's current source code it is off unless
  switched on, for every Chromebook.
- **Linux is not letting the game use the graphics chip.** ChromeOS makes
  your Linux user without the graphics chip's group. The game never
  changes that itself: it never asks for administrator rights and never
  runs `sudo`. Its box shows one line for you to type in the Terminal
  yourself, most often:

  ```
  sudo usermod -aG render $USER
  ```

  The line starts with `sudo` because it changes your Linux user, which
  only an administrator may do. ChromeOS's Linux asks no password for it.

  Then **turn the Chromebook off and on again** and start the game
  again. Closing the Terminal window is not enough.
- **The line above was typed, but the Chromebook has not been turned off
  and on since.** Turn the Chromebook off and on again and start the
  game again.

If the box says the cause is not known, send us the log
([below](#if-something-goes-wrong)).

Google's own notes say that in the newer Linux environment (the one
ChromeOS sets up from version M147 on) the graphics chip may still work
but is not supported and will not be fixed
([ChromeOS developer news](https://developers.google.com/chromeos/app-development/develop/news)).
On some Chromebooks none of the steps above may help.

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
there. This has not been tried on a Chromebook yet; tell us if it does not
work.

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
does not open. Other Linux computers keep X11 first. If a start ever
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
  ([Graphics](#graphics) says what to try). With the graphics chip in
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

If you start the game and nothing appears, or the game says in the
Terminal that its window did not open, ChromeOS's window service for
Linux apps has stopped answering. That service is the part of ChromeOS
that shows a Linux app's window on the Chromebook's screen. It is known
to happen after Chrome was restarted while Linux was running, for
example by the **Restart** button on `chrome://flags`. Every Linux app
is affected then, not only the game.

Before it opens its window the game asks that service for an answer. If
none comes, it first tries to reach ChromeOS in a way of its own. This
works when only Linux's side of the service has stopped: the game then
opens its window as usual, and you do not have to do anything. It
changes nothing on the Chromebook and touches no other app's windows.

When ChromeOS's own side has stopped answering, nothing inside Linux can
open a window. The game then closes by itself within about ten seconds
and says so in the Terminal and in its log.

The window service comes back when you **turn the Chromebook off and on
again**. Then open the **Terminal** and start the game.

Not yet tried on a real Chromebook: this was written from one player's
report and from ChromeOS's source code. The
[diagnostic program](DIAGNOSE.md) checks for this too. If the game still
opens no window after the Chromebook was turned off and on, send us the
log, or the diagnostic program's report, on the [issue tracker](https://github.com/nathanialf/ico-pc/issues).

Open the game's folder in **Linux files**, then `logs`, and send
`ico-pc.log` with a [problem report](TROUBLESHOOTING.md#send-a-problem-report),
with the model of your Chromebook. The log's line that starts with
`ico_pc: graphics device access:` says what the game found about the
graphics chip. If the game printed lines in the
Terminal and closed before making a log, copy those lines instead.
