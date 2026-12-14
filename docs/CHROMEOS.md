# Playing on a Chromebook

[Back to the front page](../README.md)

> [!NOTE]
> Nobody has run the game on a Chromebook yet. This page says how it is
> meant to work and what to send us if it does not. How fast it runs on a
> Chromebook has not been measured.

A Chromebook runs the **Linux version** of the game, inside ChromeOS's
**Linux development environment** (a Linux system that ChromeOS runs in a
window of its own). The Android version does not install on a Chromebook
with an Intel or AMD processor: it is built for ARM processors only.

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

### If Linux was already set up a long time ago

The game needs a recent Linux system: **Debian 13** or newer. A Linux
environment set up for the first time on ChromeOS 147 or later is Debian
13. One set up before that can be Debian 12 or 11, and stays so through
ChromeOS updates; the game does not start there (the Terminal prints a
line that names `GLIBC`).

To see which one you have, type this in the Terminal and press Enter:

```
cat /etc/os-release
```

The first line names the version. If it is older than 13, the simplest way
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
cd ico-pc-*
./ico_pc
```

The first start copies the game's files out of your disc image and
prepares its graphics, which takes a while; later starts are quick. Your
saves and settings are kept in the Linux environment
(`~/.local/share/ico-pc/ico-pc/`), and the `logs` folder is in the game's
folder.

## Graphics

The Linux environment has no Vulkan, the way the game normally draws, so
the game goes on by itself with **OpenGL**. You do not need to choose
anything. ChromeOS must let Linux use the graphics chip for this; on
Chromebooks that support it, it is on from the start.

If the game says it could not open its window, it lists what the graphics
offered and what the game needs. Two things to try, in this order:

1. Type `chrome://flags#crostini-gpu-support` in the Chrome address bar.
   If there is a setting with that name, set it to **Enabled**, then
   restart the Chromebook and start the game again.
2. Try the game's other way to draw, OpenGL ES. Open `ico-pc.ini` in the
   game's folder with the **Text** app, find the line that starts with
   `backend` under `[video]`, and make it read `backend = "opengles"`.
   Save and start the game again.

If neither helps, send us the log ([below](#if-something-goes-wrong)).

If the game starts but is far too slow to play, open `ico-pc.log` and look
for a line with the word `renderer` near the top. If it names `llvmpipe`,
Linux is not using the graphics chip at all and the processor is drawing
every picture; step 1 above is the thing to try. Google's notes for the
newest Linux environment say that its use of the graphics chip may work
but is not looked after any more, so on some Chromebooks this cannot be
fixed from the game's side.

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

The game opens in a window. **Options > Display > Window mode** switches
to the whole screen, as on any Linux PC; the key at the top of the
keyboard that makes a window fill the screen works too.

## What to expect

- **Speed: not measured.** A Chromebook's Linux environment draws through
  an extra layer, which costs speed, and many Chromebooks have small
  processors. If it is slow, open **Options > Display** and set
  **Preset** and **Frame rate** to **Original**.
- The graphics, the sound and controllers on a Chromebook are untested. A
  report of what works on yours helps, even if everything does.

## If something goes wrong

Open the game's folder in **Linux files**, then `logs`, and send
`ico-pc.log` with a [problem report](TROUBLESHOOTING.md#send-a-problem-report),
with the model of your Chromebook. If the game printed lines in the
Terminal and closed before making a log, copy those lines instead.
