# When something goes wrong

[Back to the front page](../README.md)

## The log file

Every time the game runs, it writes what it is doing into a text file
named `ico-pc.log`, in a `logs` folder. Where that folder is:

- Windows: beside the program, so the file is `x64\logs\ico-pc.log`.
- Linux and Steam Deck: beside `ico_pc`, or for the AppImage, beside the
  AppImage file.
- Mac: in the game's folder, usually
  `~/Library/Application Support/ico-pc/ico-pc/logs`.
- iPhone: in ICO's Documents folder.
- Android: in the game's folder
  ([where that is](ANDROID.md#where-your-files-are)).

If the game cannot make the `logs` folder there (for example, an AppImage
kept in a folder you cannot write to), it uses the `logs` folder in your
user folder instead
([where that is](PORTABLE_MODE.md#where-your-saves-are)), and the log's
first lines say so.

Each run starts the file again and keeps the one from the run before as
`ico-pc-previous.log` in the same folder, so the log of a run that went
wrong is still there after you start the game once more.

If you start the game from a launcher (RecompLauncher, for example), the
problem report the launcher writes for you shows only the last few lines
of `ico-pc.log`. That is rarely enough to find the cause. Please attach
the whole `ico-pc.log` and the newest `report-` zip from the same `logs`
folder (the launcher's report names the folder: it is the `logs` folder
beside the game, such as `...\ico-pc\x64\logs`). When the game closes
with an error, the last lines of the log also say in short what went
wrong, which graphics card and settings were in use, and the name of the
report file.

When the game closes with an error, stops responding and closes itself,
loses the graphics card, or cannot start its graphics, it also writes a
report file in the same `logs` folder: its name starts with `report-` and
goes on with the date and time, ending in `.zip` (for example
`report-20261016-142301.zip`). It holds the log, the log of the run
before, your settings, a short summary and a list of what each of the
last few areas you played contained and what was left out of its
pictures, so it is the one file a problem report needs. It also holds a
diary of what happened in the game (each room entered, each time a Shadow
carried Yorda off and how that ended, each fight, fall and save) and the
game settings in force, so a report about how the game played says what
happened without anyone having to ask. The same diary is in the log.
The report also holds the buttons pressed, by both players, since you
entered the room you are in (or one a little earlier, when you went
through rooms quickly) or last saved at a save point. Only the game's
buttons and sticks are written down, not the keys you typed. On a
computer the game also keeps a copy of the game as it was at that same
moment, in memory, and writes it to a file only when you save a picture
for a bug report (see [below](#save-a-picture-of-a-problem)). With that copy and the buttons, the developers can
try to play the problem again from there. The copy is not one of your
saves and is never loaded by itself. Phones and tablets keep no such copy,
so the game never pauses to make one there; the buttons pressed are still
in the report. On Android 11 and later it also says how Android
ended the game the time before (for example, when the phone ran low on
memory). The message the game shows names it. The five
newest are kept. Whenever you report a problem, also say which disc you
play (the European, Japanese, Korean, North American or Asian disc, the August 2001 preview or the June 2001 magazine demo).

On Linux with the AppImage (the Steam Deck among them), Steam or the
system can take the game's own files away while it is closing. When that
happens after your saves were written, it is not counted as an error: no
report file is written, and the last line of the log says the game's
files could not be read while it was closing.

The first lines of the log say which version of the game you have and
which disc it is playing (SCES-50760 for the European disc, SCPS-11003 for
the Japanese disc, SCPS-56001 for the Korean disc, SCUS-97113 for the North
American disc, SCPS-55001 for the Asian disc, PROTO-20010806 for the August
2001 preview, SCUS-97158 for the June 2001 magazine demo). The log also records your display settings, every
change you make to them, and
every 10 seconds how fast the game is running (every second for 30 seconds
after you press F11). When something goes wrong, it says what.

## The first start takes a long time

The first start after you install the game or a new version of it shows
the start-up screen: the game's title letters in the middle (drawn from
your disc; the plain word **ICO** when the disc is not set up yet) and a
thin bar along the bottom that fills from left to right. The game is getting its graphics ready for
your graphics card or phone. On a computer this usually takes a few
seconds. On a phone or a handheld it can take a few minutes. The bar never
goes back, and it fills once for the whole start (on a phone that includes
opening the disc image and starting the game), so a part that goes slowly
makes it move slowly for a while. The game keeps working meanwhile: leave
it open until the bar is full. Music from the game plays while you
wait; the speaker at the top right turns it off or on (tap or click it, or
press a button or the M key), as does Options > Audio > Music while the
game prepares. It is as loud as the game (Options > Audio > Volume and
Music volume set it), and a low gong plays when the bar at the bottom is full. On a phone the very first start has no music and no
speaker: they come once your disc image has been set up.

What happens at the first start after an update depends on the Graphics
API (Options > Graphics):

- **Vulkan:** when the update changed the graphics, the game
  prepares them from nothing, because what was prepared for the old
  graphics is thrown away. An update that leaves the graphics as they were
  keeps what was prepared.
- **OpenGL and OpenGL ES:** the game keeps what it prepared before and
  prepares only what the update changed, so this start is much shorter
  than the very first one. On a Pixel 4 XL with OpenGL ES the first start
  after an update takes about 12 seconds (about two minutes when
  everything was prepared again), and later starts take about 6 seconds. A wait of minutes after an update
  is normal only the first time you use OpenGL or OpenGL ES on a device,
  or after the graphics driver itself was updated.

The game keeps what it prepares, and later starts show this screen only
for a few seconds or not at all. If you close the game while it shows, the next
start shows it again. If the game closes by itself
on this screen, see [The game closes by itself](#the-game-closes-by-itself).

If the game stops on the start-up screen (it closes, or the
phone takes you back to its home screen), start it again. The game sees
that the last start stopped there and, for that one start, prepares the
graphics more carefully: in small steps, one at a time, writing down what
it has finished after each step, so nothing finished is prepared twice. If
the device runs short of memory meanwhile, the game stops preparing, goes
on to the title and prepares the rest the first time the game needs it.
The start after that tries the usual way again, because the stop may not
have been the graphics' fault (closing the game with Task Manager on a
computer looks the same to it). If the careful start stops there too, the
game skips this screen from then on and prepares each piece of graphics
the first time the game needs it, and writes that into `config.toml`. The
title then comes at once; the first minutes of play can pause for a moment
here and there while graphics are prepared, and the game keeps what it
prepared, so later starts pause less. On a phone, a stop while the game was
in the background (you switched to another app, or closed the game from
the recent apps) does not count. On the AYN Thor and the AYN Odin 2 Portal
the game prepares the graphics the careful way on every start; if a start
stops there, the next one skips this screen for that start, and a second
stop in a row makes that last. You can also tell the game yourself: close
it, open `config.toml` from the folder with your saves
([where that is](PORTABLE_MODE.md#where-your-saves-are)) in a text editor
and add these two lines at the end (if the file already has a `[dev]`
line, add only the second line under it):

```toml
[dev]
pipeline_set = "lazy"
```

With `pipeline_set = "careful"` instead the game keeps this screen but
always prepares the graphics the careful way.
To have the game prepare everything at the start again, delete that line.
If the game still stops, send the log of the start that stopped and the
log of the start after it: they say what was being prepared and how much
memory the game was using.

On a phone or a handheld the system tells the game when the device itself
runs low on memory, and the game also checks how much memory the device has
free. On a phone or handheld using Qualcomm's own graphics driver (most
Snapdragon devices without a Turnip driver package) it stops when less than
about 17 % of the device's memory is free (never
asking for more than 2 GB free on a device with more than 8 GB); on every
other phone it stops only when less than about 512 MB is free on a device
with more than 8 GB (17 % on smaller ones), which is what preparing the
graphics needs with room to spare. `pipeline_memory_floor_mb` under `[dev]`
in `config.toml` sets that in MB, 0 turns the check off.

If the free memory runs short while the game prepares its graphics, the
game stops preparing and goes on to the title. On most phones it then
finishes preparing quietly in the background while you play, a little at a
time, and waits whenever the game is busy, so the first new rooms do not
freeze for seconds; the next start prepares everything at the start again.
On a device using Qualcomm's own graphics driver (above), on one whose
graphics driver the game cannot tell, and whenever the system itself said it
was low on memory, the game prepares the rest the first time the game needs
it instead for that start, and the first minutes of play can pause for a
moment here and there while graphics are prepared. The next start picks the
preparation up where the earlier one stopped, in smaller steps (half the
size each time it stops again, down to a small least size), and the log says
where it resumed. Once it finishes, later starts prepare everything at the
start again. Apps left open in the
background hold memory too: close them before you start the game. A new
version of the game tries preparing everything at the start again. The log
says how much memory the device had left each time the system asked the
game to free some, and how far the preparing in the background got.

If the whole phone or handheld freezes on the start-up screen and you
have to restart it, restart the device and start the game again: the game
sees where the last start stopped and, for that start, prepares the
graphics the careful way, or, when it stopped on the 3D graphics, draws 3D
scenes another way that looks the same. If a later
start freezes at the same place again, the game keeps to that from then on
and writes it into `config.toml`. If it keeps freezing, send the log from
the start after the freeze: it lists how long each group of graphics took
to prepare before the freeze and how much memory the game was using.

On a phone or a handheld, if the graphics driver stops answering while
the game prepares a piece of graphics, the game now closes itself after
about 10 seconds with a message that says so, instead of waiting until
the device closes it or freezes. Start it again. When the piece it stopped
on is one of the shapes the game can draw another way, the next start
shows a message that says so, and from then on the game draws those shapes
the other way on that device and never prepares the piece again. The
other way can make a few of those shapes' colours a shade different. It
writes this into `config.toml` as a `pipeline_skip` line under `[dev]`,
which names the device and its graphics driver: after an update of the
graphics driver the game tries the usual way again. To try it yourself
before that, set the line to `pipeline_skip = ""` or delete it.

If your `config.toml` has a line `vu_plain_only = true` or
`vu_extended = true`, the game ignores it: the game picks the 3D graphics
for each device itself. You can delete the line.

If you had to restart the phone by force while an update was installing or
while the game was on the start-up screen for the first time after it,
the game may then refuse to open and show a box titled "SDL Error" saying a
library "has bad ELF magic". The restart cut the update's files short, so
the installed copy of the game is damaged. The game did not cause this and
cannot repair it: the forced restart came before the phone had finished
writing the update. Your saves and settings are not what is damaged. To fix it, uninstall the game and install the same
download again. Uninstalling also deletes the game's folder with your
saves, so first copy the `memcard` folder to a computer
([where it is](ANDROID.md#where-your-files-are)). Before you install an
update, close the other apps: after every update the game prepares its
graphics in full once, and that needs the memory.

## The screen stays black

If the screen stays black but you can hear the game, the game is running
and only the picture is missing. See
[The screen stays black but I hear the game](FAQ.md#the-screen-stays-black-but-i-hear-the-game):
updating the graphics driver usually fixes it.

**A black screen that never changes.** If the picture freezes or stays
black and nothing changes, the graphics driver may have stopped
responding without saying so. Wait: the game closes by itself, after
about 15 seconds when it draws with Vulkan (as a phone does unless you
chose OpenGL ES) and after about a minute with the other Graphics API choices. Windows, Linux and
Android show a message ("The graphics card stopped responding while the
game was drawing", on a phone "The graphics driver stopped responding while
the game was drawing"). Your last save is kept. On a phone that uses its own
Qualcomm (Adreno) driver, the message ends by pointing at **Options >
Graphics driver > Add a driver**: a Turnip driver package often runs the
game without the stop (see
["ICO could not start the game's graphics with this phone's driver"](#error-messages)
for where to get one and how to add it). Start the game
again: the game treats this like any other time the graphics stop (see
[The game closes by itself](#the-game-closes-by-itself) and the messages
under [Error messages](#error-messages)): it keeps a copy of the picture
it was drawing for the report, and on a phone the next start has the
graphics driver check every read for that start. If it happens again, report it and attach the
newest file in `logs` that starts with `report-` (the message names it),
and say which disc you play (the European, Japanese, Korean, North American or Asian disc, the August 2001 preview or the June 2001 magazine demo).

## The music stops

If a piece of music goes quiet while the sounds around it still play, or
never starts in a scene where it should, the log of that run has what is
needed to find out why: it writes down when each piece of music starts and
ends, and how loud it is playing at its start, half way and at its end.
Send `ico-pc.log` from that run (if you have started the game again since,
it is `ico-pc-previous.log`) with a [problem report](#send-a-problem-report),
and say roughly where in the game it happened and for how long the music
was missing. The log is worth sending even from a run where the music
played well: its last lines count how often a piece of music started while
the game had a lot of sound to send at once, which is when music can go
missing.

## Sound that crackles or cuts out

The game keeps its sound playing on its own while a scene loads or the
picture takes a moment, so the sound carries on through short pauses. When
the game itself stops for longer (a long load on a slow phone), the sound
pauses with it, so it never runs ahead of the game. If you still hear
crackling or gaps, send `ico-pc.log` from that run (if you
have started the game again since, it is `ico-pc-previous.log`) with a
[problem report](#send-a-problem-report): every ten seconds the log counts
the moments the sound could not keep up. A short click when you go from one
area to the next is the game stopping its sounds all at once, as it does on
the PlayStation 2; the log writes down how loud each one was.

## The sound cuts out or the game pauses briefly during loads

The game reads its data and writes your saves where you put them. If that
is a network drive, a USB stick or another slow drive, a load can take a
fraction of a second or more, the game stops for that long, and the sound
can cut out while it does. Open `ico-pc.log` (see [the log
file](#the-log-file)) and look at the lines that start with `ico_pc: game
data` and `ico_pc: user folder`: they say "on a network drive" or "on a
removable drive" when that is where the folder is, and a line right after
says so again. The `summary` line near the top ends with the same
information ("drives: data fixed, user network"). Copy the game to a drive
inside the computer and start it from there. In
[portable mode](PORTABLE_MODE.md#keep-everything-in-one-folder) the saves
sit beside the game, so a game on a network drive has its saves there too:
turn portable mode off to keep the saves on the computer.

## No sound on Linux

Open `ico-pc.log` (see [The log file](#the-log-file)) and look for the
lines that start with `audio:`. The first says which sound systems this
copy of the game can talk to and which one it picked, for example
`audio: SDL audio drivers built in: pipewire pulseaudio alsa disk dummy;
using pipewire`. If it says `using pipewire` or `using pulseaudio`, the game
is playing through your desktop's sound system, and the speakers it uses are
the ones your desktop has chosen. If the next line says `no sound server
found`, the game did not find PipeWire or PulseAudio running and is using
the sound card directly, which can be a different output than the one you
listen on.

Open **Options > Audio** and look at the **Output device** row: it lists
the outputs the game can see. Pick the one you listen on. The game talks to
PipeWire and PulseAudio directly. If the log has no line saying which sound
systems the game can use, you have a copy of the game that talks to the sound
card only, which gives silence on some desktops: download the newest version
from the front page. If you have no sound with the newest version, send the
`audio:` lines of `ico-pc.log` with a [problem report](#send-a-problem-report).

## The game is slow on an older graphics card

When the graphics card cannot draw every picture in time, the game keeps
its normal speed and leaves some pictures out, so it looks less smooth
instead of slowing down. This works at every frame rate.
If the game stutters, or your graphics card is always at full load, these
settings lower the load the most (Options):

- **Frame rate** Original draws one picture per game step, as on the PS2,
  instead of also drawing the pictures in between: about half the work.
  The game does not wait for the screen to take each picture: if the card
  cannot draw them all in time, the game keeps its speed and some pictures
  are left out, so it looks less smooth, which is the best choice on a
  slow phone.
- **Resolution** 1x is the PS2's own sharpness and the lightest of all.

On a Mac the game runs fast with anti-aliasing on or off: it draws with
the faster method by default, whatever the anti-aliasing setting.

If it is still slow, play for a minute or two with your usual settings, in
a place where it is slow, and send `ico-pc.log` with a
[problem report](#send-a-problem-report) before you start the game again
(the log of the run before is kept as `ico-pc-previous.log`; the
[first section](#the-log-file) says where the file is on each system).
Every 10 seconds the log writes a few lines with how long the graphics
card spent on the scene, the glow, the fog and the other effects, how many
drawing steps the game took for each picture and which steps took longest.
Those lines are what is needed, and the first lines of the log say which
graphics card and driver you have. If you changed the Resolution or the
other graphics settings to find what helps, say which ones: the log
records each change you make to them. If it is slow only at one place or
after one change, say where or which, and send one run that is slow and, if
you can, one at Resolution 1x for comparison.

## The picture freezes, flickers or the game closes during play

The pictures are drawn and shown by a thread of their own, beside the
game. If the picture stops moving, flickers or shows something out of
place, or the game closes during play, and turning the game's own options
back does not help, try it with everything on one thread: close the game,
open `config.toml` from the folder with your saves
([where that is](PORTABLE_MODE.md#where-your-saves-are)) in a text editor
and add these two lines at the end (if the file already has a `[dev]`
line, add only the second line under it):

```toml
[dev]
render_thread = "off"
```

If that helps, send the log of a start with the problem and of one
without it ([the log file](#the-log-file)): its line starting with
`window: render thread:` says which way the game ran. To go back, delete
the line.

If the problem is in what is drawn (an object with the wrong picture on
it, the wrong colours, or a shape that is missing) and it stays with the
render thread off, try `bind_cache = false` under the same `[dev]` line
instead: the game then gives the graphics card every drawing setting
again before each step, rather than only the ones that changed. If that
helps, say so in the report; the log's line starting with `bind cache:`
says which way the game ran. To go back, delete the line.

## The game runs on the slower graphics card of a laptop

Many laptops have two graphics cards: a fast one and a power-saving one built into the processor.
The game picks the fast one by itself. If it uses the slower one anyway, or you want the other
one, open Options > Graphics and pick it in the **Graphics card** row, then Apply and Keep. The
graphics setting for each app in Windows (Settings > System > Display > Graphics) and the NVIDIA
or AMD control panel do not change the card the game uses; the row does. The line with
`devices:` near the top of `logs/ico-pc.log` names every card the game found and the one it
picked ([Choosing the graphics card](OPTIONS.md#choosing-the-graphics-card)).

## The game stutters on Windows and the log says the video memory is near its budget

On Windows, the lines that start with `window: memory:` in the log end with the video memory the
game uses and the budget Windows gives it, for example "video memory 870 MB of a budget of 920
MB". If the log also has a line that says the driver may be paging, the graphics card has run out
of memory and is swapping to the computer's own memory, which makes the game stop for a moment.
Lower **Resolution** in Options, and close other programs that use the graphics card (a browser
with many tabs, other games). Cards with 1 GB of memory are the ones that run into this at 2x or
higher.

## White lines along walls while the camera moves

While the camera turns or moves, white or light wedges and lines can show
along the edges where two pieces of a wall or a floor meet. The light
colour is the room's mist showing through a gap between the pieces. The
game draws extra pictures between its own steps to look smooth, which only
happens at a Frame rate of 60 or more. In those pictures every piece is
placed from the same viewpoint, so pieces that have just come into view or
crossed the edge of the screen line up with their neighbours. If you still
see such lines:

1. Set **Options > Display > Frame rate** to **Original** and turn the
   camera in the same place. If the lines are gone, they come from the
   pictures the game draws between its own steps; if they stay, they are in
   the game's own pictures too.
2. Set **Frame rate** back and play for a few minutes where the lines show.
   The log (`ico-pc.log`) then holds lines that say how many pictures had
   pieces placed from different moments.
3. On Windows, while the lines show, press **F12**
   ([Save a picture of a problem](#save-a-picture-of-a-problem)). The
   message the game writes in the log for it says which moment between two
   steps the picture shows, so the picture can be drawn again exactly.
4. Send a [problem report](#send-a-problem-report) with the newest `report-`
   file (or `ico-pc.log`), and on Windows the `.zip` F12 saved (it holds that
   moment and the moment before it) and the picture ending in
   `-present.png` (the lines as your screen showed them). Say which Frame
   rate showed the lines and where in the game you were. On a phone, a short
   screen recording of the lines helps.

## Something close to the camera looks wrong

On the PlayStation 2, walls, water and mist that come very close to the
camera vanish all at once. The game now draws them to the edge of the
picture instead, in every preset. If something close to the camera looks
wrong since (a shape that should not be there, a surface seen from the
wrong side), you can bring back the PlayStation 2's way to compare: close
the game, open `config.toml` from the folder with your saves
([where that is](PORTABLE_MODE.md#where-your-saves-are)) in a text editor
and add these two lines at the end (if the file already has a `[dev]`
line, add only the second line under it):

```toml
[dev]
region_rule = "ps2"
```

If that changes what you saw, say so in the report with a picture of the
spot both ways ([save a picture of a problem](#save-a-picture-of-a-problem));
the log's line with `region rule:` in it says which way the game
ran. To go back, delete the line.

## A piece of the scenery is missing

To save work, the game leaves out pieces of scenery so small that they
would not cover a single pixel of the picture. Before it does, it checks at
start that this works on your graphics card or phone, and it uses it only
when that check passes. If a part of a room, a wall or an object is missing
all the same, save a picture of it while it shows
([save a picture of a problem](#save-a-picture-of-a-problem)) and send it
with a [problem report](#send-a-problem-report), saying where you were and
what should be there. On a phone, use **Save a picture for a bug report**
([how](ANDROID.md#send-a-problem-report)).

## A piece of the scenery looks wrong or has stray dots

On some phones the game draws some of the scenery in a simpler way that
lets the graphics chip skip hidden parts sooner. It checks at start that
the picture comes out the same, and it keeps this only where it makes the
game faster. If a piece of the scenery looks wrong all the same, for example
stray dots or small black or coloured specks on a wall, a dock or a boat
close to the camera, save a picture of it while it shows
([save a picture of a problem](#save-a-picture-of-a-problem)) and send it
with a [problem report](#send-a-problem-report), saying where you were. On
a phone, use **Save a picture for a bug report**
([how](ANDROID.md#send-a-problem-report)).

## A program that adds frames or scales the game (Lossless Scaling) does not work

Programs that scale the game's window, add frames to it or draw over it,
such as Lossless Scaling and overlays, need the game in a window that
other programs can draw over:

1. Set **Options > Display > Window mode** to **Borderless**. The game
   still fills the screen, without a frame.
2. Start the program and pick the game's window.

**Windowed** works too. **Fullscreen** does not: it takes the whole screen
for the game, and those programs cannot work on that. If the program still
does not work, send a [problem report](#send-a-problem-report) with
`ico-pc.log` and say which program and which settings you use.

## Send a problem report

1. Open a report on the
   [issues page](https://github.com/nathanialf/ico-pc/issues).
2. Say what happened and what you were doing.
3. Say which version of the game you have, and whether you play the
   the European, Japanese, Korean, North American or Asian disc, the August 2001 preview or the June 2001 magazine demo. A downloaded release shows its version
   in the top-right corner of the Options menu's first page, and the log
   says both at the top. On Android the log
   also has a `window: device:` line with the Android version and the phone.
4. Attach the newest file in `logs` that starts with `report-`, when the
   game wrote one for the problem (it already holds the log and your
   settings). Otherwise attach `ico-pc.log`. If the problem is in a
   picture, also attach the `.zip` that **F12** saves
   ([below](#save-a-picture-of-a-problem)).
5. If you are asked for it, also attach `config.toml` from the folder with
   your saves ([where that is](PORTABLE_MODE.md#where-your-saves-are)).
6. On Android, if the game closed by itself or its graphics stopped, you
   can also add the phone's own bug report
   ([below](#adding-the-phones-own-bug-report)).

### Adding the phone's own bug report

When the graphics driver of a phone stops, its own record of what went
wrong is kept where no app can read it, the game included. The phone's bug
report is the only file that can hold it. To make one:

1. Turn on Developer options: in the phone's **Settings**, open **About
   phone** and tap **Build number** seven times (the steps can differ a
   little from phone to phone).
2. Soon after the problem (the phone keeps its records for a short time
   only), open **Settings > System > Developer options** and tap **Take
   bug report**.
3. Choose the full report and wait for the notification that it is ready
   (this can take a few minutes), then tap the notification to share the
   zip.

What it holds: the phone's own logs, including messages from every app
that ran, the list of the apps installed and their versions, and details
of the phone and its settings. It may hold things you consider personal,
such as which apps you used and where the phone was. Look through it
before you share it, and share it only where you are happy for others to
read it; the game's own `report-` zip does not hold any of that.

The game's own files say what they can without it: after the graphics
stopped, the `loss-` zip in `logs` (inside the `report-` zip too) holds
what the game was drawing, and on Android the phone's log lines of the
game's own process from those moments; after the game closed by itself,
the next start saves the phone's log lines of the run that closed as
`system-log-previous.txt` in `logs`, which the next `report-` zip holds.

If you are asked for a timing file, close the game, open `config.toml` in a
text editor and add these two lines at the end:

```toml
[dev]
perf_log = true
```

If the file already has a `[dev]` line, add only the `perf_log = true` line
under it. On every system except the iPhone the game then also writes
`ico-pc-perf.csv` in the same `logs` folder as `ico-pc.log`, one line for
each picture it draws. Play until the problem
shows, close the game, and attach that file with the log. Then delete what
you added, so the game stops writing the file.

## Save a picture of a problem

If something looks wrong on screen, press **F12** while it is showing. The
game saves three files in a `dumps` folder in the folder with your saves
([where that is](PORTABLE_MODE.md#where-your-saves-are)) and shows the
folder's full path on the screen. On a Chromebook that folder is hidden at
first ([how to see it](CHROMEOS.md#find-your-saves-and-the-pictures-f12-makes)).
The files are all named `frame-` and the date and time:

- a `.zip` file with files that let the developers see exactly how that
  moment and the moment before it were drawn (and so the pictures the game
  draws between them), and a copy of the log (`ico-pc.log`);
- a `.png` picture of the whole frame the game drew at that moment;
- a picture ending in `-present.png`: that moment as your window showed it.

Without a keyboard (a phone, a handheld), choose **Save a picture for a
bug report** on the Options menu's first page (the row just above
Developer; you do not need Developer mode for it) and leave the menu
at once: 3 seconds later the game saves the same files. On Android the
`dumps` folder is in the game's folder
([where it is](ANDROID.md#where-your-files-are)).

Attach the `.zip` to your report on the issues page. The pictures are
optional, and can be very large when the Resolution is high; for something
that shows only while the picture moves (lines or flicker), attach the
`-present.png` too.

On a computer, saving a picture this way also writes the game's copy of
the game as it was when you entered the room (or one a little earlier, or
when you last saved at a save point), with the buttons pressed since then:
`capsule-a.ics` or `capsule-b.ics`, beside `capsule-a.txt` and
`capsule-a-inputs.txt` (or the `-b` ones), in the folder of your disc
inside the `states` folder of your user folder
([where that is](PORTABLE_MODE.md#where-your-saves-are)). If the problem
is in how the game played (Yorda, a Shadow, a fall), attach the newest
three, about 13 MB in all. They are a copy of the game's memory, so, like
the pictures, share them only for a bug report. They are not save states, take
no slot and are replaced as you play. Phones and tablets do not write
the copy.

The files contain pictures from your disc, so use them only for a bug
report, and do not share them anywhere else.

**Puddles, ripples or water look broken.** First, two things are the
game's own and look the same on a PlayStation 2: the rings in the drained
Waterfall room have eight sides, and the puddles' edges follow the small
stencil picture the game paints them with, so at a high resolution they
show small steps. Sad Origami's texture pack carries a smoother version of
that stencil, so with **Texture pack** on the puddles' edges are smooth
([Texture packs](TEXTURE_PACKS.md)). For anything else, press **F12** while
it shows and attach the `.zip`. Then try these one at a time, each with the others as
they were, and say in the report which one changed the water: set
**Anti-aliasing** to **Off**, then (with your anti-aliasing back) set
**Texture pack** to **Off** ([Options](OPTIONS.md)). The log line the game
writes when you press F12 says what the water was drawn with, so press F12
once for each try.

## The game asks for the disc image again

The game only needs your disc image the first time. If it asks again, and the
box lists two folders it looked in for your game data, the new program is not
seeing the folder the old one used. That happens when you moved to a new
version and the old one kept its data in a folder named `userdata` beside the
program (the portable download), or in your user folder
([where that is](PORTABLE_MODE.md#where-your-saves-are)) while the new one
looks elsewhere.

- Copy the old `userdata` folder next to the new program (on Windows, into
  the `x64` folder, beside `ico_pc_x64.exe`), or extract the new version over
  the old folder, and start again. Your saves, save states and settings are
  in it.
- If you do not have the old folder any more, choose your disc image in the
  window that opens: the game sets itself up again from it. Saves you had
  are gone with the old folder unless you kept a copy of its `memcard`
  folder.

More in [moving to a new version](FAQ.md#moving-to-a-new-version).

## Error messages

When the game finds a problem it cannot get past, it shows a message box
and closes, and the same text is in the log. Here is what the common ones
mean.

**"No ICO disc image was found or chosen."** The game needs your disc
image the first time. If you played a previous version, the box says which
two folders it looked in for your game data: see
[the game asks for the disc image again](#the-game-asks-for-the-disc-image-again).
Otherwise start it again and choose the file, or put the image
beside the program named `Ico_PAL.iso` for the European disc,
`Ico_JPN.iso` for the Japanese disc, `Ico_KOR.iso` for the Korean disc,
`Ico_USA.iso` for the North American disc, `Ico_CN.iso` for the Asian disc,
`Ico_AUG6.iso` for the August 2001 preview or `Ico_JUN26.iso` for the June 2001
magazine demo (on Windows inside the `x64`
folder; on a Mac, add a line `iso=` with the image's full path to
`ico-pc.ini` in the user folder instead,
[where that is](PORTABLE_MODE.md#where-your-saves-are)).

**"... is not a disc image this port plays."** The file is not one of the
seven discs (the European release of ICO, SCES-50760, the Japanese release
SCPS-11003, the Korean release SCPS-56001, the North American release
SCUS-97113, the Asian release SCPS-55001, the August 2001 preview disc and the
June 2001 magazine demo SCUS-97158), or it is damaged or changed. Other
editions do not work. For the magazine demo the file must be the **whole**
magazine disc image: a copy of only ICO's files is not recognised.

**"Cannot read the disc image ..."** The file is incomplete or not a disc
image. A `.chd` must be complete on its own: one made as a difference from
another `.chd` does not work, so use the full `.chd`, the `.iso` or the
`.bin`. A `.cue` file with several files listed in it does not work either:
choose the `.bin` of the data track. With a `.cue`, its `.bin` must be in
the same folder, under the name the `.cue` gives it.

**"Could not extract the game's data ..."** There is not enough free space
(about 1 GB is needed for each disc you set up; on an Android phone the
June 2001 magazine demo needs about 5.6 GB, because its 4.4 GB image is copied
into the app first), or the disc image is incomplete. Free some space and try again.

**"The game's data just written to ... cannot be read back."** The copy of
the game's files that the first start made is damaged. Delete the file the
message names and start the game again: it copies the files out of the
disc image once more.

**"Could not open the game window."** (on a computer) or **"Could not start the
game's graphics."** (on a phone) None of the ways the game can draw with
started on your graphics driver or graphics chip. The message has a line for
each one it tried and why it did not start: for Vulkan the game needs Vulkan
1.1, or Vulkan 1.0 with one addition; for OpenGL it needs
OpenGL 4.3, or OpenGL 4.2 with some additions, and the line says which
version your driver offers. Updating the graphics driver usually fixes it.
On a phone, install the latest system update. The lines in the log that
mention Vulkan or OpenGL say what is missing. If you added `backend=d3d12`
to `ico-pc.ini` on Windows, delete that line and try again.

**"Could not open the game window. No display could be opened ..."** (Linux)
The game could not reach your desktop at all, so this is not about the
graphics driver. The message says which window system was asked for (for
example `wayland`), what it tried after that, and each one's reason. It
means no desktop session was found to show a window on: for example the
game was started from a text console or over a remote login without a
desktop, or a sandbox hides the desktop from it. If your system sets
`SDL_VIDEODRIVER` or `SDL_VIDEO_DRIVER` to something unusual, remove that
and try again. A copy of the game without Wayland support shows "Could not
open the game window. The game's graphics could not start." instead, on
every desktop that sets `SDL_VIDEODRIVER=wayland`: update the game, or start
that copy with the setting removed (in a terminal,
`env -u SDL_VIDEODRIVER -u SDL_VIDEO_DRIVER` in front of the program's
name).

**The game does not start: no Vulkan.** On a computer whose graphics card or driver has no
Vulkan, Automatic goes on with Direct3D 12 (Windows) and then OpenGL by itself, and on Linux with OpenGL ES after that. If it still
does not start, choose OpenGL yourself: on Windows add the line `backend=opengl` to `ico-pc.ini`
in the `x64` folder, beside the program's `.exe`; on any computer, if the game opens, set
Options > Graphics > Graphics API to OpenGL and start it again, or write `backend = "opengl"`
under `[video]` in `config.toml` ([more](OPTIONS.md#choosing-the-renderer)). OpenGL needs a graphics driver with OpenGL 4.3,
or OpenGL 4.2 with the additions the game needs; the log says which version your driver offers
and names anything missing. OpenGL has been checked on a software renderer and started on one
older Intel graphics chip, so if it fails or looks wrong, send `logs/ico-pc.log` (the lines starting `window:`
and `rhi_gl:`) with your graphics card and driver.

**The game is far too slow and says the processor is drawing.** When no
graphics driver is in use, the system draws every picture with the
processor (a "software renderer"), and the game runs at a few pictures a
second. The game then shows a box when it starts, and Options > Graphics >
Graphics API shows **(processor)** after the way of drawing. On Linux, with
the Graphics API on Automatic, the game first passes over a Vulkan that
draws with the processor and tries OpenGL, then OpenGL ES, keeping the
first one on a graphics chip; only if none has one does it go back to
Vulkan on the processor. A Graphics API you chose yourself is kept as it
is. The fix is outside the game: install or repair the graphics driver for
your graphics chip. On a Chromebook the box names the cause and every
step to take; [Playing on a Chromebook](CHROMEOS.md#graphics) explains
why. To read the box again, choose **Why is the game slow?** in Options >
Graphics (the row is there while the processor draws). The box,
the causes it names on a Chromebook and Automatic's search are new and
have not been tried on a Chromebook yet: if a step does not help, tell us
what the box said. The log's
line that starts with `window:` and ends with `notice shown` says which
renderer was in use, and on Linux the line that starts with
`ico_pc: graphics device access:` says what the game found about the
graphics device.

**Vulkan crashes, freezes or draws wrongly on my phone or ARM device: try OpenGL ES.** On
Android and Linux the game can also draw with OpenGL ES. On Android it is never chosen for you;
on Linux, Automatic tries it only when Vulkan and OpenGL find no graphics chip or do not start.
To choose it yourself, set Options > Graphics > Graphics API to OpenGL ES; where the game does not open far enough to reach
it, write `backend = "opengles"` under `[video]` in `config.toml` instead
([more](OPTIONS.md#choosing-the-renderer)).
The row lists OpenGL ES only when the device can run it: OpenGL ES 3.2, or OpenGL ES 3.1 with
the additions the game needs. The log's line that starts with `window: OpenGL ES on this device:`
says whether it can, and when it cannot, what is missing; if the line says it cannot run, OpenGL
ES will not help on that device. One addition has no stand-in: the one that lets the game keep
its own depth range (the line calls it clip control). Without it, surfaces the game draws close
behind each other would show through one another, so the game does not start with OpenGL ES
there and Vulkan is the way to play. A handheld with a Mali-G31 graphics chip, as a player
reported it, is such a device: it plays on Vulkan. On Android, changing it restarts the game, which then asks
whether to keep it. The first start with OpenGL ES shows the start-up screen for a while; later
starts reuse what it prepared. If OpenGL ES does not start, a message says so and
the game uses Vulkan that time; the log's lines that start with `rhi_gl:` say why. On the one
phone it has been tried on it runs slower than Vulkan, so keep Vulkan when Vulkan works. Send
`logs/ico-pc.log` with your device's name if it fails or looks wrong.

**The window goes black and "Not Responding" after switching the Graphics API to OpenGL.**
Some graphics drivers take a very long time, or never finish, getting OpenGL's graphics ready.
The game now keeps its window responding meanwhile, and from the first second it shows a screen
that says "Changing the graphics" with a thin bar along the bottom that fills, the same bar going
on until the switch is done. On some graphics cards (NVIDIA among them, and some older Intel
graphics) the first switch to OpenGL can take minutes. Once one part takes more than two seconds,
a line under the title says which part it is and for how long, and either "the graphics driver is working" (it is busy: wait, it gets there) or "no answer
from the driver" with for how long. The game only gives up when the driver has done no work at
all for about 15 seconds (half the watchdog time in `ico-pc.ini`); a driver that is slow but
working is waited for. Some of the 3D graphics are now prepared after the game starts instead of
before, so the picture can stop the first time something appears that needs a part still being
prepared: a moment on most computers, longer on a slow driver. That is the driver finishing it,
once for each part, not a freeze. If the driver stops answering, the game goes back to the
Graphics API you had before and shows a message that says "OpenGL could not start: the graphics
driver stalled compiling ...". Keep the Graphics API you had, or update the graphics driver and
try again. If no part of the graphics gets ready for a whole minute during a switch, the game
closes itself with a message and writes a report file, even if the second line still says the
driver is working; the next start uses the Graphics API you had before. Either way the log says how far the switch got: its last
lines start with `window: switch` and name each step, a line with `compiling for` in it names what
the driver was busy with and whether it was working, and the lines with `start-up set` in them
say how far it got. Send the newest file in `logs` that starts with `report-` (or `ico-pc.log`)
with your graphics card and driver.

**The game crashed when I closed it after trying OpenGL.** If the switch to OpenGL did not
start and you closed the game later, the game could crash on the way out. The game has an
attempted fix. If it still happens, send the newest file in `logs` that starts with
`report-` (or `ico-pc.log`); on Linux its crash lines name the part of the graphics driver the
crash was in.

**I chose Direct3D 11 and the game does not start.** Direct3D 11 has not been tried on any
Windows computer, so this can happen. Open `ico-pc.ini` in the `x64` folder with Notepad and
delete the line `backend=d3d11` (or change it to `backend=` with nothing after it, which is
Automatic), then start the game. If you can still reach Options > Graphics, pick Automatic
there. Please send `logs/ico-pc.log` (the lines starting `window:` and `rhi_d3d11:`) so we can
see what stopped it.

**"ICO could not start the game's graphics with this phone's driver."**
(on a phone) The phone's own graphics driver cannot run the game (the log
may say "the Vulkan loader is 1.0", or "device 0 (...) unsuitable" and the missing part). A driver package is loaded by the game
itself, without the phone's own Vulkan loader, so it can work where the
phone's driver does not. The box names the folder to copy the zip into if
the file picker does not open (`Android/data/com.defnf.icopc/files/drivers`).
The box
offers **Choose a driver file**: on a phone with an Adreno (Qualcomm
Snapdragon) chip, pick a graphics driver package, a zip file such as
Turnip from the "AdrenoToolsDrivers" releases by K11MCH1 on GitHub. The
game adds it and asks you to close it and open it again: the driver is
used from the next start. If the file is not a driver package, the box
comes back so you can pick another one. If the driver does not start at
the next start either, the game says so and the box comes back.
**Quit** closes the game. Once the game runs, you can change the driver
later in Options > Graphics driver. See
[Using a different graphics driver](ANDROID.md#using-a-different-graphics-driver).

**"This driver package is not built for this phone's 16 KB memory pages."**
(on a phone, after **Add a driver**) The phone uses 16 KB memory pages and
the driver package was built for 4 KB ones, so it could not be loaded. The
game did not add it. Download a build made for 16 KB pages (the release's
text may say) or use another driver. See
[Using a different graphics driver](ANDROID.md#using-a-different-graphics-driver).

**The game uses the phone's own driver after the graphics stopped
responding with a driver you added.** (on a phone) If the graphics stop responding within the first
30 seconds of playing with a driver package, the game counts it against the
driver: the next start uses the phone's own driver and says so, as when a
driver does not start. The driver is not removed. To try it again, set
**Driver** to it in Options > Graphics driver. If you report the stop,
attach the report file: its log says how many seconds after the first
picture it happened, and which driver and version ran
(`gpu driver: this start runs ...`).

**"The file picker did not open."** (on a phone, after **Add a
driver**) The phone would not open its file picker. Copy the driver's zip
file into `Android/data/com.defnf.icopc/files/drivers` (the `drivers` folder
in the game's folder; the message names the path) with the USB cable, then
choose **Add from the drivers folder** in Options > Graphics driver (see
[Using a different graphics driver](ANDROID.md#using-a-different-graphics-driver)).
If you report it, send `ico-pc.log` from right after you pressed **Add a
driver**: the line that starts `gpu driver: the file picker` says what the
phone answered.

**"No app here can choose a file."** (on a phone) The phone has no
app that can offer a file to pick. Use the same way: copy the zip into the
`drivers` folder and choose **Add from the drivers folder**. The
`gpu driver: the file picker` line in `ico-pc.log` says what the phone
answered.

**"No file chosen."** (on a phone, after **Add a driver**, or in the box
at the start) The file picker closed without a file: either you backed out,
or the phone's picker closes at once. The game names the folder to use
instead, `Android/data/com.defnf.icopc/files/drivers`: copy the zip into it
and choose **Add from the drivers folder** (at the start, the box adds the
first zip from that folder by itself). If the picker never answered at all,
the game stops waiting after the picker's screen has closed, or after two
minutes. The `gpu driver:` and `file picker:` lines in `ico-pc.log` say what
the phone answered.

**Driver note after the graphics stopped (Options > Graphics driver).** On a
phone with a Qualcomm Snapdragon chip, when the graphics stopped responding
on the phone's own driver, the note under the page names the Turnip driver
package route and the folder. A package is loaded by the game itself and may
not stop where the phone's own driver does. On a tablet, also set
**Vertical sync** on and **Frame rate** to 60 instead of Uncapped, and do not
use the highest Resolution.

**"No disc image was chosen."** (on a phone) You left the file picker
without choosing a file. Start the game again and choose your ICO disc
image. The message lists the discs the game plays and the kinds of file it
takes (with a `.bin` and a `.cue`, choose the `.bin`); the screen behind the
picker only says **Choose your ICO disc image**, because the picker covers
most of it.

**The game closed and started again at the title screen.** The graphics
card stopped responding while you played. On Windows, Linux and Mac the
game then starts itself again with safer graphics settings, one more each
time the card stops: first a simpler way of drawing 3D scenes that looks
the same, then extra checks on every read the graphics card makes, which
some cards need when pushed hard; if that card stops again, on Windows it
tries the other graphics driver type. It starts at the title screen, so
anything you had not saved is lost, as when you quit. Nothing is changed
in your settings: the next start is normal again. If it keeps happening,
set an overclocked card back to its stock clocks (see below).

**What the game keeps when the graphics stop.** Whenever the graphics card
or the phone's graphics driver stops responding, the game saves a copy of
the picture it was drawing in the `logs` folder, next to the log: a file
whose name starts with `loss-` and goes on with the date and time, ending
in `.zip`. The three newest are kept. Before the title, the game checks
the picture step by step at the next start and writes what it finds into
the log: first which part of the picture makes the graphics stop, then
which single drawing in it, a few tries at a time. While it does, the
screen says "Checking the graphics problem" and may stay dark a little
longer. If the graphics stop during the check, the next start
carries on where it left off (it gives up after a few starts). Then the
game starts as usual, whatever it found. If you report the problem, attach
the newest file in `logs` that starts with `report-` (it holds the `loss-`
file) together with the log of the start after it, and say which disc
you play (the European, Japanese, Korean, North American or Asian disc, the August 2001 preview or the June 2001 magazine demo).

**"The game checked why the graphics stopped last time, and the graphics
driver needs a fresh start now."** The check above stopped the graphics
driver again, as it was meant to find out, and the driver could not carry
on in the same start. Start the game again: the check carries on where it
left off if it was not finished, and the game then starts as usual.

**"The graphics driver stopped responding while the game was drawing ..."**
(on a phone) The phone's graphics driver failed while drawing a picture,
and the game has to close; your last save is kept. When the driver stops
without saying so, the game notices within about 15 seconds of a still
picture and shows this message. On a phone with a Qualcomm Snapdragon chip
that uses its own graphics driver, the message ends with the other route:
a Turnip driver package, chosen under **Options > Graphics driver > Add a
driver** and used from the next start (see the driver note above). Start the game again.
That start has the graphics driver check every read it makes, for that
start only, which can keep it from stopping (the game may run a little
slower). If the graphics driver stops again in that start or in the one
after it, the game keeps the checks on and writes `gpu_robust = true`
(with a `gpu_robust_by` line beside it) into `config.toml`. The game turns
them off again by itself, and removes both lines, after three starts in a
row that end without the graphics driver stopping, or at once after an
update; the log says how many of the three have passed.
A `gpu_robust = true` line without the `gpu_robust_by` line beside it (left by an older copy of the game, or written by hand) is removed at the next start, so the checks are off from then on, and the game turns them back on by itself as above if the graphics driver stops again. Delete the lines yourself to turn the checks off sooner. If it happens every time at the same place, report it and attach
the newest file in `logs` that starts with `report-` (the message names
it; it shows what was being drawn) and say which disc you play, the
European or the Japanese.

**"The graphics card stopped responding ..."** The graphics driver was
reset, updated or crashed while you played, and the game has to close.
When the message also says the game restarted itself with safer graphics
settings and the card still stopped, the game already tried those. Your last save is
kept, and the log says why. The message stays until you close it. Start
the game again. This is usually a driver reset: if it keeps happening,
update the graphics driver and send the newest file in `logs` that starts
with `report-` (the message names it), saying which disc you play, the
European or the Japanese. If the graphics card is
overclocked (its speed or memory raised above the maker's settings, in a
tool such as MSI Afterburner), set it back to its stock clocks first and
try again: a card pushed past what it can do steadily makes the driver
reset, even in a game that asks little of it. The log also lists what the
game was drawing when the card stopped.

If you report it, the developers may ask you to try a few lines in
`ico-pc.ini` (on Windows in the `x64` folder; open it with Notepad, add the
line at the end, start the game, and send the new log). Each one changes
one thing, so use only the ones you are asked for, and delete them again
afterwards:

- `blend=fixed` draws see-through effects the simpler way.
- `fog_path=copy` (or `inplace`, or `buffer`) picks another way of drawing
  the fog.
- `gpu_checkpoints=true` makes the log say more exactly what the graphics
  card was doing when it stopped. The game may run a little slower with it.
- `gpu_robust=true` makes the graphics card check every read and write the game asks for. The game may run a little slower with it. It is off unless you turn it on. This line stays in `ico-pc.ini` until you delete it: the game never changes this file. Separately, on a phone the game turns the same check on by itself for one start after the graphics driver stopped responding (see above), and its own setting for it in `config.toml` turns off again after three clean starts or an update. `gpu_robust=false` keeps it off.

## The game closes by itself

If the game closes with an error, Windows and Android show a message that
says so; on Linux, the Steam Deck, a Mac and an iPhone the game just
closes. Either way the log says why: near the end of the log there is a
line of `=` signs, and the line after it has `CRASH:` in it; a few lines
further on, the place in the game where it happened is named (on
Windows, Linux, the Steam Deck and Android). Send the
newest file in `logs` that starts with `report-`: it holds the log and
everything else a report needs. Say which disc you play, the European or
the Japanese.

**The game closes or restarts itself right after it starts.** Some graphics
drivers crash while the game gets its graphics ready. On Windows, Linux and
Mac the game notices and starts itself again, up to four times, each time
trying a gentler way: first without the graphics it saved last time, then
with simpler blending (when the crash was in the way the game draws
see-through effects), then (on Windows) with Direct3D 12, then getting the
graphics ready as you play instead of all at once. You need do nothing, and
your settings are left as they are. If it still cannot start, Windows shows
a message that the graphics driver crashed; on Linux and Mac the game
closes and the log says why. On an Android phone a message says the
graphics driver crashed and the game closes; on an iPhone the game closes.
On every system, when the game closed while it was getting its graphics
ready (with a message or without one), the next start gets the graphics
ready as you play instead of all at once, and the log of that start says
where the one before stopped. It keeps doing that until you install a new
version of the game, which tries getting the graphics ready at the start
again. To make the game try that again sooner, delete the file
`startup-activity.txt` in the `logs` folder. Updating the graphics driver usually fixes this. On Windows you can
also open `ico-pc.ini` in the `x64` folder with Notepad and add the line
`backend=d3d12` at the end to always use Direct3D 12
([how](OPTIONS.md#choosing-the-renderer)). If you report it,
attach the log: it shows every attempt.

**The game closes right after it starts, with no message (Linux and Mac).**
A part of the system the game uses, such as the window system, can end the
game without a word, or a start can get stuck before the window shows. The
log then ends with a line that says how it ended (`the run ended:` or `the
process is ending through exit`), and the next start's log says where the
one before stopped and shows the last lines of that run's log
(`ico-pc-previous.log` in `logs`).

On Linux only, the game also changes how it starts after such an end. When
a start ends while the window is being opened, the next start first tries
each window system in a small test of its own and opens the game with the
one that works; after two such ends in a row it uses the other window
system. When a start ends twice in a row while getting a Graphics API
ready, the next start uses the next Graphics API and says so on the screen
for a few seconds, that once; the starts after it keep using that Graphics
API without the message. Choosing a Graphics API in **Options > Graphics**
makes the game try yours again, and so does installing a new version of the
game. Closing the game yourself while it starts, or starting it a second
time while the first is still starting, is not counted. On Windows the game
starts itself again as the paragraph above says; on a Mac it only writes
the lines. You need do nothing: send the log of the start that worked, and
the one before it, `ico-pc-previous.log`.

If the game stops responding, it closes itself after a while: 30 seconds
while it is starting, 60 seconds once it is running. Windows, Linux and
Android show a message that says so. The log then has a line of `=` signs, and the
line after it has `WATCHDOG:` in it and says what the game was doing.
When the game was waiting for the graphics card, the next line says `the
graphics driver did not finish the picture`, and the message says the
graphics card (or the graphics driver) stopped responding: the game then
keeps a copy of the picture as it does whenever the graphics stop (see
[Error messages](#error-messages)).
Send the newest file in `logs` that starts with `report-`, and say which
disc you play (the European, Japanese, Korean, North American or Asian disc, the August 2001 preview or the June 2001 magazine demo).
With [ReShade](RESHADE.md) loaded, the game gives itself 60 seconds to
start as well, as ReShade takes a while to get ready.

**The game stopped after being left alone.** Sometimes Windows holds the
game's window for a while, for example when a controller turns itself off
or the computer would go idle. The game counts that time as Windows' and
waits; it only gives up when Windows has held the window for 10 minutes.
The game also keeps the screen and the computer awake while it runs, as a
console does: quit the game to let them sleep. If the game still stops
after being left alone, the log says which message from Windows held the
window: look for lines with `has not returned` or `the event pump's` in
them, and send the log.

If such a line says `the controllers' scan`, Windows held the game while
it looked for controllers, which can happen right after a controller is
plugged in, unplugged or turns itself off. To check whether that is the
cause, close the game, open `config.toml` from the folder with your saves
([where that is](PORTABLE_MODE.md#where-your-saves-are)) in a text editor
and add these two lines at the end (if the file already has a `[dev]`
line, add only the second line under it):

```toml
[dev]
joystick_directinput = false
```

The game then skips Windows' older way of finding controllers. Xbox and
PlayStation controllers and most others still work; some older wheels,
flight sticks and plain USB pads are found only that way and stop working.
Play as before and send the log either way: it says whether the long waits
stopped. If a controller of yours stops working, delete the line.

## A save state will not load or save

The game says why on the screen. In the Save states list, a slot that cannot
be loaded is greyed and the line under the cards gives the reason:

- **Loads from its last checkpoint (made by another version).** The
  slot is not greyed: the game cannot resume this state where it was saved,
  so Load continues from the last checkpoint the state holds (the place a
  game over would have taken you back to), and a message says it continued from there.
  Until version 1.0 this can happen to any state from another version: exact
  resuming across versions is not guaranteed before 1.0.
- **Made by version ...: it cannot be resumed and has no checkpoint.** The state
  was saved in a new game before its first
  checkpoint, or its checkpoint could not be found. Go back to the version
  that saved it to resume it, or start from your memory card save.
- **Made by version ...; version ... changed that part of the game (or how
  progress is kept), so it cannot load.** The version you play now cannot
  continue that state where it was saved, and it has no checkpoint to fall
  back on. Go back to the version that saved it, or use your memory card
  save. **Made by version ..., too old to load** is the same for a state
  made before save states could move to newer versions.
- **Saved from another disc.** Each disc has its own four slots. Start the
  game from the disc the state was saved on.
- **Save states are off on a Permadeath journey.** None can be saved or
  loaded while the journey has Permadeath on, and a state made on such a
  journey never loads. The message says so.
- **Could not load it; play goes on.** The file is damaged,
  or the game found something wrong in it. Your game carries on as it was.
  Try another slot.
- **Pause the game to save a state.** The Save state shortcut and the Save
  states page save from the pause menu. The Quick save shortcut saves while
  you play.
- **A state cannot be saved here.** The game cannot be paused at this
  moment (a scene, a movie, the title screen, photo mode). Try again when you
  can play.
- **Not now: the game is loading or saving.** Wait a moment and try again
  (for example while a room changes, the memory card is working or a movie
  plays).
- **The state could not be saved.** The folder is full or cannot be written.
  Free some space and try again.
- **Save states are off on this build.** The game cannot use them on
  your device.

A setting never stops a state from loading. A state loads with the
settings you have now, whatever they were when you saved it (Hold type, Zoom
type, Camera reset, Look at Yorda, the rows on the Gameplay pages and the rest). The
journey's difficulty comes from the state, as always. The one setting a
state keeps is **Video mode**: a state saved in the other of 50 Hz and 60 Hz
plays in the one it was saved in until you restart the game, and your
setting is used again from then on. A state saved with **Developer mode** on
and loaded with it off closes the debug menu if it was open, and achievements
stay off until you restart the game (as after using the debug menu); some of
that menu's settings stay as the state had them until then.

If a state fails to load for any other reason, send a
[problem report](#send-a-problem-report): the log has lines that start with
`state:` that say what happened.

## A save says "This journey has ended."

The save belongs to a journey with Permadeath on that has had its game over.
The game refuses to load it, and the game over screen of such a journey has
no Continue. That is the rule, not a fault: Start a New Game to play again.
The memory card file is not changed. The game keeps the list of ended journeys
in `difficulty.toml` in your user folder, so a card copied to another device
without that file loads again, and a save refused by mistake loads again if the
file is moved out of the way (close the game first; every save then takes its
difficulty from `config.toml` again). The log lines that start
with `difficulty:` say which save was refused and why, and if the file could not
be read.
[Permadeath](OPTIONS.md#permadeath).

## A backup will not save or restore

Options > Extras > Back up your data and Restore from a backup say why in a
message:

- **The game is saving.** The memory card or a save state was being
  written. Wait a moment and try again.
- **There is nothing to back up yet.** The game has no memory card save, save
  state or settings file yet.
- **Could not write the data.** The place you chose is full, read-only or
  gone (a USB stick taken out). Free some space or choose another place. When
  restoring, the device itself is short of space.
- **This file is not a backup made by this game.** Choose the `.zip` that
  Back up your data saved. A zip you made yourself, or one that was unpacked
  and packed again, is not taken.
- **Made by a newer version.** Update the game, then restore it.
- **This backup is damaged** or **It holds files outside the game's
  folders.** The file changed after it was saved (a download that did not
  finish, or a program that edited it). Use another copy.
- **The backup could not be put in place** (a box when the game starts after a
  restore). Something kept a file or folder busy, for example a file manager
  or a cloud program that was syncing the game's folder. Your data is exactly
  as it was. Close that program and restore again. If the box also says that
  some of your data could not be put back, it names each such folder or file
  and the copy beside it that holds your own data, such as
  `memcard.old-1793530000` next to `memcard` in the game's user folder: close
  the game, delete the folder or file it named (if it is there) and rename the
  copy back to that name.

The log has lines that start with `backup:` that say what happened, and a
[problem report](#send-a-problem-report) carries them.

## The trigger does not push back

On a PlayStation 5 controller (DualSense), **Options > Controls > Trigger
stages** makes a trigger push back when its full pull has an action under
**Remap controls** (it shows there as **L2 (full)** or **R2 (full)**). If
you feel nothing:

- Check both: Trigger stages is On, and an action is on L2 (full) or R2
  (full).
- **On Linux**, the game can set the trigger only when it may talk to the
  controller directly. Steam's controller rules give it that (installed
  with Steam, or as a package often called `steam-devices`). Without them
  the trigger still works as two buttons, with no resistance.
- **With the game added to Steam and Steam Input on**, the game sees
  Steam's stand-in controller, which cannot take it. Turning Steam Input
  off for the game, in its controller settings in Steam, lets the game
  see the controller itself.
- **On a phone or tablet** it is never there.
- Only Sony's own PlayStation 5 controller gets it. Other controllers that
  work like one, and PlayStation 4 controllers, do not.

If the game closed by itself while a trigger pushed back, the resistance
stays on the trigger until you turn the controller off and on, or unplug
it and plug it in again.

The log says what happened: a line starting with `input: trigger
resistance:` names the controller, whether it is wired or wireless, and
whether the controller took it. Send the log with a
[problem report](#send-a-problem-report) if a PlayStation 5 controller
says it was sent and you still feel nothing.

## Texture packs and model packs

If a texture or model from a pack does not show up, look in the log for
lines that start with `textures:` or `models:`. They say how many files
were found and why a file was not used.
[Texture packs](TEXTURE_PACKS.md#check-that-the-game-found-it),
[model packs](MODEL_PACKS.md#when-a-replacement-is-not-used).

## The controller's light does not change

**Options > Controls > Light bar** shows only while a controller with a
light the game can colour is connected, such as a PlayStation 4 or
PlayStation 5 controller. If the row is missing, or the light keeps its own
colour:

- **On Linux**, the game can colour the light only when it may talk to the
  controller directly. Steam's controller rules give it that (installed with
  Steam, or as a package often called `steam-devices`). Without them the
  controller still plays, but the row stays hidden.
- **On Android**, the light works only when the phone tells the game the
  controller has a light it can colour. Many phones do not, and then the row
  stays hidden.
- **With the game added to Steam and Steam Input on**, the game sees Steam's
  stand-in controller, which has no light, so the row stays hidden.
- **A wireless controller** may tell the game about its light a few seconds
  after it connects; the row shows from then. The game asks again only while
  Light bar is on, so if you turned it off on such a controller and the row
  is gone, change `light_bar = false` to `light_bar = true` under `[input]`
  in `config.toml` (in the folder with your saves:
  [where that is](PORTABLE_MODE.md#where-your-saves-are)) while the game is
  closed.

The log says which controller the game drives: a line with `light bar` and
the controller's name, or a line saying no light was found on it. Send the
log with a [problem report](#send-a-problem-report) if the row is missing
on a controller that has a light.

## Linux

The Linux version needs Debian 12, Ubuntu 22.04 or a newer system. On an
older one it does not start, and a terminal shows a line that names `GLIBC`.
Keep `ico_pc` and `libSDL3.so.0` in the same folder.

If the AppImage does nothing when you double-click it, first check that it
may run as a program (right-click, **Properties**; see
[Install](../README.md#linux-and-steam-deck)). If it still does not start,
run it from a terminal with `--appimage-extract-and-run` after the file's
name: some systems lack a part the AppImage normally uses, and this way
works without it. Keep the AppImage in a folder you can write to, because
`ico-pc.ini` and the `logs` folder go next to it.

The window that asks for your disc image comes from your desktop's own
file window, or from the small program `zenity`. If no window shows up,
put the image beside `ico_pc` (or beside the AppImage), named `Ico_PAL`
(European disc), `Ico_JPN` (Japanese), `Ico_KOR` (Korean), `Ico_USA` (North
American), `Ico_CN` (Asian), `Ico_AUG6` (August 2001 preview) or `Ico_JUN26`
(June 2001 magazine demo) and ending in `.iso`, `.chd`, `.bin` or `.cue`,
instead.

**Wayland and X11.** The game runs on both of Linux's window systems. On a
PC it uses X11 when your desktop offers it (a Wayland desktop does, through
its built-in X11 support, XWayland) and Wayland when there is no X11. On
arm64 devices it uses whichever the system prefers. You can choose
yourself: start the game with `SDL_VIDEODRIVER=wayland` or
`SDL_VIDEODRIVER=x11` in front of its name in a terminal, for example
`SDL_VIDEODRIVER=wayland ./ico-pc-linux-x86_64.AppImage` with your file's
name. Some desktops set this for every program already. A setting that
lists both, such as `SDL_VIDEODRIVER=wayland,x11`, gives the game the first
one that opens, so Wayland there; put `x11` first, or start the game with
`SDL_VIDEODRIVER=x11` in front, to have X11. If the window
system you (or your desktop) asked for cannot be opened, the game tries the
other one and says so in the log, on a line that starts with
`window: video:`. If neither opens, see
["No display could be opened"](#error-messages) below.

**A handheld without a desktop.** On a handheld whose system has no desktop
and no windows (the game draws straight to the screen), the game opens over
the whole screen at the screen's own size, whatever Window mode is set to.
Options > Display > Window mode shows Fullscreen there and cannot be changed,
and your settings file is left as it is. A `window_mode = "fullscreen"`
line under `[video]` in `config.toml` is not needed there and does no harm
(a player reported this on a handheld with a 640 by 480 screen, where Vulkan
cannot draw into a window of any other size). The log says what the game did
on a line that starts with `window: the video driver`.

**A slow picture on a small handheld.** On the handheld that player reported
(an RK3326 chip with Mali-G31 graphics, 1 GB of memory) the game keeps its
speed and its sound, and the picture came at 8 to 10 pictures a second with the
default effects: the graphics chip was busy 150 to 230 thousandths of a second
with each picture, over a third of it the Effects page's motion blur, screen
softening and fog (the first two cost the same in every room). Turning the
effects off in Options gave that player a steady 10 pictures a second. If you play on one, please send the log
(`logs/ico-pc.log`): its lines starting with `window: perf ranked` say where
the time goes.

While the game runs, it asks your desktop not to lock the screen or put the
computer to sleep. If the computer still goes to sleep while you play with a
controller, send the log with your report (it says which display system the
game uses).

## Chromebook

The game runs in ChromeOS's Linux development environment, from the
`-linux.tar.gz` download. Setting it up, the Linux version it needs, the
graphics (and what to do when the processor draws every picture),
controllers, the game's name and icon on the shelf, and what to send us
are in [Playing on a Chromebook](CHROMEOS.md).

## Steam Deck

1. In Desktop Mode, put the AppImage in a folder of its own in your home
   folder and let it run as a program
   ([how](../README.md#linux-and-steam-deck)), or unpack the
   `-linux.tar.gz` download into a folder there.
2. Start it (the AppImage, or `ico_pc`) once in Desktop Mode, so it can ask
   for your disc image and set itself up. Or put the image beside it named
   `Ico_PAL.iso` (European disc), `Ico_JPN.iso` (Japanese disc),
   `Ico_KOR.iso` (Korean disc), `Ico_USA.iso` (North American disc),
   `Ico_CN.iso` (Asian disc), `Ico_AUG6.iso` (August 2001 preview) or
   `Ico_JUN26.iso` (June 2001 magazine demo) and skip
   the question.
3. Close Steam, start the game, and choose Options > Extras > Add to Steam on the
   title screen
   ([what it does](OPTIONS.md#extras)). Or add it by hand: in Steam, choose
   **Add a Non-Steam Game**, browse to the AppImage (or `ico_pc`), and add
   it. It needs no launch options.
4. Play it in Game Mode with the normal controller layout. The Deck's
   buttons work with no setup.

In Game Mode, the Deck shows the game on the whole screen, whatever the
Window mode row in Options says.

With Vertical sync off, the picture only tears if the Deck's "Allow
Tearing" setting is on (in the Deck's Quick Access menu, under
Performance).

**The frame rate falls from 60 to 30 at the Waterfall.** With **Frame
rate** set above Original, the Deck can drop to 30 pictures a second at
the Waterfall's bridge. The game now tries to keep more of them there: when
pictures take a little longer to make, the frame rate goes down a little
instead of falling to half, and a check the game makes before drawing each
picture is timed while you play and skipped in rooms where it costs more
time than it saves. If it still drops, play there for a minute, close the
game the usual way and send `ico-pc.log` from `logs` with a
[problem report](#send-a-problem-report).

**An error report when the game closes.** If closing the game from Steam
ended with an error report, see [above](#when-something-goes-wrong): when
the game's own files are taken away while it closes, after your saves were
written, no report is made.

## Android

**The game stutters on a phone with an Arm Mali graphics chip** (the boat
in the opening, for one). On Android phones and tablets with an Arm Mali
graphics chip the game hands the chip one picture at a time, the next one
only once it has finished the one before, where the phone's graphics
driver can tell the game when a picture is finished. A Mali whose driver
cannot tell, and other phones, keep handing the chip the next picture
early. On a Mali-G52, a faster way of drawing the scenery
that was in use when the game closed by itself soon after it started
there is off. What made the game close is not known yet. If the game still stutters or closes,
send the newest `report-` zip from `logs` (or `ico-pc.log`) with a
[problem report](#send-a-problem-report), and if it closed by itself,
[the phone's own bug report](#adding-the-phones-own-bug-report) too.

If the fog looks wrong on your phone, for example if it covers the whole
picture, attach the log to your report: the log says which way the game
drew the fog and what it found.

If see-through things look wrong, for example white boxes around leaves,
a washed-out title screen or menus you cannot read, attach the log to your
report. The game checks at start that it draws see-through things right
on your phone and uses a simpler way when it does not; the log says what
it found.

**The game stutters on the phone's own graphics driver.** On some Adreno
phones and tablets (a Xiaomi Pad 6S Pro, for one) the phone's own graphics
driver makes the game stutter, with long stops every few seconds, while a
newer driver from the community does not. Try a Turnip driver package:
**Options > Graphics driver**, **Add a driver**, then set **Driver** to it
and restart ([the steps](ANDROID.md#using-a-different-graphics-driver)).
The log line `window: a present blocked 360 ms in the driver's present
call` means one picture waited that long inside the phone's graphics driver
before it could be shown: the game was not slow, the driver or the screen
held the picture. The line `window: present calls: ...` in every 10
second block counts those waits by size, and `window: display refresh: ...`
says what rate the screen ran at; if the rate changes just before such a
wait, the screen changing its refresh rate is the cause. On a Qualcomm
graphics chip the lines `window: kernel GPU driver ...` say how fast the
graphics chip ran and how busy it was in each 10 second block and just
before and after each such wait, and the lines `window: thermal: ...` say how
warm the phone was and whether the screen was being recorded. With
**Vsync** off, phones with a Qualcomm graphics driver send pictures to the
screen one after another from the start, as the chip maker advises, instead
of switching to that only after a few held-back pictures; this is not
expected to remove the stutter. Every other graphics chip does not switch
at all, phones with a Mali or PowerVR chip and the graphics cards of
computers included: with **Vsync** off they keep showing pictures the usual
way, as that switch only helped with Qualcomm's own driver. With **Frame
rate** set to a number the game asks the phone to hold one rate
([the details](ANDROID.md#a-fixed-refresh-rate-for-a-frame-rate-you-set)).
On a tablet, a high **Resolution** with Vsync off and Frame rate
Uncapped asks the most of the driver: set **Vsync** On, or **Frame rate**
60, and lower the **Resolution** a step. If it still stutters, play for a
minute and send the newest `report-` zip from `logs` (and `ico-pc.log`)
with a [problem report](#send-a-problem-report).
