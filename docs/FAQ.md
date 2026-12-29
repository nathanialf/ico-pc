# Questions and answers

[Back to the front page](../README.md)

## Ico walks instead of running

**Ico walks when I push the stick all the way, or keeps switching between
walking and running. Why can't he run?**

That is how the original game works. It only counts a push as "all the way"
in eight directions: up, down, left, right and the four diagonals. Push
anywhere in between and Ico never reaches running speed.

The game keeps that behaviour unless you change it. To run in any
direction, open **Options > Gameplay** and turn on **Analogue stick fix**.

## Do I have to hold R1 the whole time?

**Yorda's hand only stays held while I keep R1 down. Can I just press it
once?**

Yes. Open **Options > Controls > Hold type** and choose **B (toggle)**.
Then one press of R1 takes her hand and another press lets go. **A (hold)**
is the other choice, where her hand stays held only while R1 is down.

The row starts on **Disc's own**, which shows the disc's own way: A on the
European, Japanese, Korean and Asian discs, B on the North American disc,
the August 2001 preview and the June 2001 demo. Choose A there to keep R1
held on those discs too. The row shows from the title screen as well as the
pause menu, on every disc, and it is kept in your settings, so it stays as
you set it for every save.

## Do I have to hold R2 to zoom?

**The camera only zooms in while I keep R2 down. Can I press it once
instead?**

Yes. Open **Options > Controls > Zoom type** and choose **Toggle**. Then one
press of R2 zooms the camera in and another press zooms it out. The camera
also zooms back out by itself when a cutscene takes over or the game zooms
the camera itself, and when you go into another room. In cutscenes on the
European, Japanese, Korean and Asian discs, the zoom also goes back out
each time the scene cuts to a new shot, unless you turn on **Options >
Gameplay > Cutscenes > Keep zoom between shots**. **Hold** is the
game's own way. The row shows from the title screen and the pause menu, on
every disc, and it is kept in your settings. A save state made with the
other Zoom type loads with the one you have now.

## The camera is slow to come back to Ico

**After I look around with the right stick, the camera takes a while to
swing back. Can it come back at once?**

Yes. Open **Options > Controls > Camera reset** and turn it **On**. Then a
press of R3 (click the right stick in, or keyboard B) puts the camera right
back on Ico. If you are still pushing the stick, the camera waits on Ico
until you let go, so it does not swing straight back out. You can move R3 to
another button under **Remap controls**. On a touch screen an R3 button
appears above Square while Camera reset is on. Save states load whichever
way it is set.

## Can I see where Yorda is without calling her?

**Pressing R1 to find Yorda makes her come to me. Can I just look at her?**

Yes. Open **Options > Controls > Look at Yorda** and choose **Hold** or
**Toggle**. Then L3 (click the left stick in, or keyboard V) turns Ico's
head and the camera to her, as a call does, but she stays where she is.
With **Hold** the camera looks while you keep L3 held; with **Toggle** one
press starts the look and the next ends it. When she is in another part of
the castle, the camera turns toward her wherever R1 would. You can move L3 to another button
under **Remap controls**. On a touch screen an L3 button appears beside
the stick while it is on Hold or Toggle. The row shows
from the title screen and the pause menu, on every disc. Save states load
whichever way it is set.

## Can two people play?

**Can a second player control Yorda, on a second controller or on the same
keyboard?**

Yes, once you have finished the game: set **Players** to **2** on the
Gameplay page of the pause menu's Options. A second controller then controls
Yorda. To share one keyboard instead, turn on **Options > Controls >
Keyboard for player 2** and give Yorda her own keys under **Remap
controls** (switch its **Player** row to **Yorda**). She has no keys until
you give her some, and a key you give her stops moving Ico.
[The steps](CONTROLS.md#two-players-on-one-keyboard).

## The on-screen buttons are in my way

**Can I move them, make them smaller or hide some?**

Yes. Open **Options > Controls > Touch screen > Edit layout**. Drag a button
to move it, pinch it to resize it (up to three times its size), and use the
Opacity keys to make it more see-through. Past the lowest step a button
becomes **Hidden** (you do not see it, but it still works) and then **Off**
(gone). Any button can be hidden or switched off, the D-pad and Start too.
If the D-pad, Cross or Circle is off, tap the menu lines directly; the Back
gesture or button opens the pause menu during play, and **Options >
Controls > Touch screen > Reset layout** puts everything back. Each way you
hold or fold the phone has its own arrangement. [How it works](CONTROLS.md#arranging-the-buttons-yourself).

## What is the climbing test room?

An early cut of the trolley room (the one where Ico rides the cart), kept
on the disc as a place the makers built to try climbing and boxes. Every
one of its files carries the trolley room's name, it uses that room's
camera data, and its one entrance is the trolley room's main entrance. It
is not the finished room, though: it has about one floor in seven in
common with the shipped one, its structure is built from far fewer and
rougher pieces with its own set of textures, it stops at the floor where
the shipped room goes on below, and it has none of the shadows, doors or
switches. Fifteen lit torches stand along its walkways; the finished room
has none. The disc holds no date or version for it, so
how early it is cannot be told. Its main model was emptied at some point
while its floor data stayed attached to it, which is why the room had no
floor until the port gave it one.

## Ico runs in circles in the climbing test room

The second room under Options > Extras > Unused content (Test room:
climbing) was left on the disc without a floor; the port gives it one.
Its camera, though, was made for a different room (the one with the
trolley): in the room's lower part five camera spots sit close together on
different sides of the ramp, and the game moves the camera between them
by how near Ico is to each. Because the controls follow the camera, when
Ico runs the view jumps from one spot to the next and his path curves
with it. At walking speed the view settles and he keeps his line. It is
how the room was built, not a fault in the port; the arena test room and
every real room of the game are not affected.

## Ico and Yorda come straight back out of a doorway

**When I take Yorda's hand through the door at the top of the ladder in the
East Reflector, the screen goes black and we both walk straight back out.
Alone it works. Why?**

That is a bug in the original game, and it happens on a real PS2 too. When
Ico leads Yorda through that door, the game sends you both straight back
out as soon as you arrive.

To go through, open **Options > Gameplay** and turn on **East Reflector door fix**. For a
few seconds after you come through a door holding her hand, that door does
not take you back. It is off unless you turn it on.

## The game closed and opened again by itself

**The window disappeared, then came back. Why?**

Some graphics drivers crash while the game gets its graphics ready. On
Windows, Linux and Mac the game notices and starts itself again, up to four
times, each time trying a gentler way: first without the graphics it saved
last time, then with simpler blending (when the crash was in the way the
game draws see-through effects), then (on Windows) with Direct3D 12, then
getting the graphics ready as you play instead of all at once. You need do nothing, and your
settings are left as they are. If it still cannot start, Windows shows a
message that the graphics driver crashed; on Linux and Mac the game closes
and the log says why. On an Android phone a message says the graphics
driver crashed and the game closes; on an iPhone the game closes.

The game also starts itself again when the graphics card stops responding
while you play (often a card running faster than its maker set it). It
starts again with simpler blending, which can make a few see-through
effects look very slightly different; if the card stops again, on
Windows it then tries the other graphics driver type (Direct3D 12 or
Vulkan). It starts at the title screen, as a fresh start: anything you had
not saved is lost, as when you quit. Your settings are left as they are,
and the next time you start the game it is back to normal. If the card
still stops, a message says so and the game closes; see
[the graphics card stopped responding](TROUBLESHOOTING.md). On a phone the
message shows at once.

## The screen stays black but I hear the game

**The window or screen stays black, but the music and sounds play. What is
wrong?**

The game is running and only the picture is missing. That points to the
graphics driver. Update it from the maker's site (NVIDIA, AMD or Intel),
then start the game again. If the picture is still black, send a report as
described in [When something goes wrong](TROUBLESHOOTING.md#send-a-problem-report)
and attach the log and say which disc you play (the European, Japanese, Korean, North American or Asian disc, the August 2001 preview or the June 2001 magazine demo).

## The game starts without sound, or the sound starts late

**The game started, but for the first seconds there was no sound. Or the
sound only started after a while.**

Some sound devices take a long time to get ready (one report had a
controller with a headphone socket plugged in by USB). The game does not
wait for them: if the sound device is not ready within 2 seconds, the game
starts anyway, runs silently, and the sound joins as soon as the device is
ready.
Nothing is lost but the sound of those first seconds.

To see how long your device took, look in `ico-pc.log` for the line
`audio: the device opened after` (the time is in milliseconds). If the
sound never starts, the log says `audio: still waiting for the device`
every 10 seconds; unplug the controller or headset, or choose another
output in the Windows sound settings, and start the game again. If that
does not help, send a report as described in
[When something goes wrong](TROUBLESHOOTING.md#send-a-problem-report).

## How do I use a texture pack?

A texture pack is a set of sharper pictures that fans made to replace the
game's own. The game comes with a `textures` folder for one.

1. Copy the pack's folder for your disc into the `textures` folder beside the
   program: `SCES-50760` (the European disc), `SCPS-11003` (Japanese),
   `SCPS-56001` (Korean), `SCUS-97113` (the North American disc and the August
   2001 preview), `SCUS-97158` (the June 2001 magazine demo) or `SCPS-55001`
   (Asian). On Windows that is inside the `x64` folder.
   On a Mac or an iPhone the download has no such folder: [the full
   guide](TEXTURE_PACKS.md) shows where to make one.
2. Start the game.
3. Open **Options > Picture** and check that **Texture pack** says **On**.

Packs made for PCSX2, a program that plays PS2 games on a PC, work as they are. You do not need to
rename or convert anything. [The full guide](TEXTURE_PACKS.md) has more.

## Can I turn off the blur, the glow or the fog?

Yes. Open **Options > Effects**. There are six switches: Glow, Depth of
field, Screen softening, Motion blur, Fog and Cinematic bars (the black
bars of cutscenes). All of them On (Motion blur at Original) is the picture
the PS2 gives. Motion blur also has Smooth, which moves the trail on with
every frame you see instead of once for each of the game's frames.
[What each one does](OPTIONS.md#effects).

## How do I see how many frames a second I get?

Open **Options > Display** and turn **Frame rate counter** On. A small
number such as "60 fps" appears in the top-left corner of the screen,
updated once a second. With the touch controls showing, it moves along the top
edge to the first place no visible control covers (between the D-pad and
Select unless you moved them). After you come back to the game, save a picture
for a bug report or turn the screen, it keeps its last number until a whole
second of play has passed. Turn it Off the same way.
[What the row does](OPTIONS.md#display).

## The counter shows 30 at Frame rate 60

The game makes 30 new pictures a second of its own (25 with a European
disc) and fills the gaps with pictures in between, so 60 a second needs the
graphics card to draw a picture every screen refresh. When it cannot, the
game itself keeps its normal speed and only the pictures in between are
left out.

Where the game can time the graphics card, it shows as many of the pictures
in between as the card has time for, so the counter shows a number between
30 and 60 that follows how heavy the scene is: about 40 when a picture
takes 25 ms. A card too slow even for the game's own 30 shows fewer, and
pictures are left out instead of the game slowing down.

In the other cases the game shows only its own 30 while the card is too
slow, and goes back to 60 within a couple of seconds once it keeps up. A
card that is always too slow stays at 30 and tries 60 again from time to
time (every few seconds at first, then at most every 16 seconds); each try
can show as one small stutter. These cases are: a device that does not
report how long its pictures take; **Vertical sync** on with **Frame rate**
equal to your screen's refresh rate (60 on a 60 Hz screen); and
**Vertical sync** on with Direct3D 12, Direct3D 11 or OpenGL (OpenGL not
where the game runs through Wayland, as on Chromebooks), or with a screen
that only takes a new picture at each refresh.

What to lower, in this order (Options):

- **Anti-aliasing**: 2x supersampling draws four times the pixels and 4x
  draws sixteen times, which is by far the heaviest choice. Try MSAA or Off.
- **Resolution**.

OpenGL on an older graphics card takes longer for each picture than Vulkan.
If you chose OpenGL in **Options > Graphics > Graphics API**, try Vulkan or Direct3D 12
first.

If the counter stays at 30 with these low, send `ico-pc.log` (the
[first section](TROUBLESHOOTING.md#the-log-file) of the troubleshooting page
says where it is) after a minute of play. Every 10 seconds the log writes a
line that starts with `window:` and says "presented fps"; that line, with the
lines around it, shows how long the card takes for a picture.

## Why is there a thin black border around the picture?

The PS2 itself drew a thin black border around the picture, a few dots wide
at the sides and a little more at the top and bottom, and the game keeps
it. To hide it, turn on **Full pixel (exact screen pixels)** in
**Options > Picture** (it is on by default with the Enhanced Preset).
It shows the strip of picture the PS2 hid under the border, so the picture
fills the box. Nothing is cut off or enlarged, and the picture stays as
sharp as it is without the option. With Video mode at 50 Hz (European
disc only) the strip at the top and bottom is a little taller.
[What it does](OPTIONS.md#effects).

## Why does the CRT filter switch the picture back to the original resolution?

The CRT filter draws the PS2's own picture dots with dark lines between
them, like a tube television. Drawn over a sharper picture, every tiny dot
would get its own dark lines, and the whole screen would look like a fine
mesh, a bit like looking through a screen door. So the filter keeps the
original resolution on purpose. Texture packs still show through it.

## What are FSR 1.0 and FSR 3.1? Why is there no DLSS or XeSS?

Both are on the Picture page, in the **Upscaling** row, and both are off by default, so the picture
is the one the original game gave. They help when the game draws the picture smaller than your
screen and has to stretch it.

**FSR 1.0** (AMD's upscaler) looks at the picture it is about to stretch and keeps edges crisp
instead of blurring them. It works at **Resolution 1x** and after **Downsampling**, on every
computer and phone, whatever the graphics card.

**FSR 3.1** (AMD's newer upscaler) builds each picture from the pictures before it. **Native AA**
only smooths edges at your screen's size. **Quality**, **Balanced** and **Performance** draw the
picture 1.5, 1.7 or 2 times smaller than your screen first and rebuild it, which costs the graphics
card less. It is offered on Windows and Linux computers that run the game with Vulkan; on a Mac, a
phone, or the Direct3D and OpenGL renderers the row stays at Off. The game's text, fades and
film grain are drawn over the finished picture and stay sharp; sparks and smoke can leave a faint
trail.
[Details](OPTIONS.md#picture).

DLSS (NVIDIA) and XeSS (Intel) are not offered because this port ships only open-source code. Both
come as libraries under their makers' own licences, not as source the project can include and build,
so they are left out on purpose, not for lack of work. FSR 1.0 and FSR 3.1 are published by AMD
under the MIT licence.

## How are the movies shown without comb lines?

The movies on the disc are stored the way a TV shows them: each frame is
two half-pictures, one made of the even lines and one of the odd lines,
taken a moment apart. Shown together, anything that moves between the two
gets jagged comb lines along its edges. The game shows the two halves one
after the other and fills in the missing lines of each, so moving edges
stay smooth and still parts keep their full detail.

## How do I start the game from Steam?

On Windows, Linux and the Steam Deck: close Steam, start the game, and choose
Options > Extras > Add to Steam on the title screen.
The game then shows in your Steam library, and on a Steam Deck in Game
Mode. If Steam is open, the game tells you to close it first.
[Details](OPTIONS.md#extras) and [Steam Deck tips](TROUBLESHOOTING.md#steam-deck).

## Where does the game's icon come from? Why is the file's icon plain?

The icon is the I of the title lettering. The game makes it from your own
disc the first time the title screen shows (the title holds still for about
half a second),
and keeps it in the game's `icon` folder, so nothing of it is in the
download. Windows and Linux (X11) show it on the game's window and
taskbar, [Add to Steam](OPTIONS.md#extras) uses it, and on a Mac it is the Dock
icon while the game runs. On Linux, Options > Extras > Add to the
applications menu puts the game in your desktop's menu with the icon (on
a Wayland desktop that entry is also what gives the window its icon). On
Windows the program file (`ico_pc_x64.exe`, its shortcuts and a pinned
taskbar button) takes the icon too, from the next start after the title
screen has made it: a small helper in the `tools` folder puts it into the
file as the game closes. If the game is in a folder you cannot write to
(such as Program Files), or the helper has been deleted, the file keeps
the plain icon; `logs\icon-stamp.log` says what happened. Windows may show
the old icon for a while until Explorer refreshes it. The Mac app in Finder
keeps a plain icon, because the icon does not exist until your disc has
made it. It is made again after an update, and
waits while the CRT filter or a Picture colour setting (Gamma, Brightness,
Contrast or Saturation) is changed, or while Upscaling is on: it is made at
the title screen once they are back to normal. On Android the home-screen icon stays plain; the recent-apps card shows the I. A
Wayland session shows no window icon until the menu entry exists.

## My browser or Windows says the download is dangerous

The game is a small new program that is not signed by a company, and
browsers and Windows warn about any program they have not seen many people
download. The warning is about the file having no history yet, not about
anything found inside it.

In Chrome, open the downloads list, choose the three dots next to the file
and pick **Keep** (or **Keep dangerous file**), then **Keep anyway**. In
Edge, open the three dots next to the download, then pick **Keep**, **Show
more**, **Keep anyway**. If Windows shows "Windows protected your
PC" when you start the game, choose **More info**, then **Run anyway**.

You can check the files yourself: upload the zip to [VirusTotal](https://www.virustotal.com/) and
read what its scanners say. The whole program is open source, so you can also read what it does or
build it yourself
([how to build it](https://github.com/nathanialf/ico-pc/blob/main/docs/BUILDING.md)).

## Where are my saves?

In a folder the game makes in your user folder, not beside the program.
[Where that is on each system](PORTABLE_MODE.md#where-your-saves-are).

If you would rather keep everything beside the program, for example on a
USB stick, use [portable mode](PORTABLE_MODE.md#keep-everything-in-one-folder).

## The sound cuts out or the game pauses briefly during loads

Look at the start of `ico-pc.log`: if the lines for the game data or the user
folder say "on a network drive" or "on a removable drive", that is the cause,
since each load waits for the drive. Run the game from a drive inside the
computer. In portable mode the saves sit beside the game, so they move with
it. [More](TROUBLESHOOTING.md#the-sound-cuts-out-or-the-game-pauses-briefly-during-loads).

## Can I save anywhere?

Yes, with a save state. Press Start, choose **Save states** (under Photo
mode), pick one of the four slots and choose **Save**. On a computer, F7
(**Quick save**) saves to slot 1 during play, without opening the menu; the
page marks that slot **Quick save**. The state keeps the game exactly as it
is, and you can load it from the pause menu or from the title screen
(choose **Continue**, then press **Square** for **Save states**; F9 loads
slot 1, and pressed again before you go on playing it takes you back to
where you were). F7, F9, F5 (Save state, in the pause menu) and F6 (the Save
states page) can have other keys, or a controller button, under **Options > Controls > Remap controls**. It does not replace
the game's own save points: those still write to the memory card. Until
version 1.0, a save state is not guaranteed to resume where you saved it in
another version of the game: it often does, and when it cannot it continues
from its last checkpoint, so keep a save point too before you update. From
1.0 on, states are meant to keep resuming exactly in later versions. On a journey with Permadeath on, save states are off.
[The details](OPTIONS.md#save-states).

## Can I change the difficulty in the middle of a game?

**I picked Hard and want Normal again. Where is the row?**

No. The difficulty is chosen on the New Game screen, and the save keeps it
for the whole journey. From the pause menu, **Options > Gameplay >
Difficulty** shows the rules the journey runs with, greyed, and nothing there
can be changed. That is so a Permadeath journey cannot be softened halfway,
and so the knock-down count means the same all the way through. To play the
same game on other rules, start a New Game and choose them there; your first
save is not touched. The rows for the Shadows, the Combat rules, Time to
rescue Yorda and the rest are under **Customize** on the New Game screen,
not in Options. [The details](OPTIONS.md#difficulty).

## My Permadeath save will not load

**I get "This journey has ended." when I choose my save, or the game over
screen has no Continue.**

That is Permadeath doing its job: a journey with it on ends at the first game
over, and the save of that journey is refused from then on. The game
remembers which journeys have ended in `difficulty.toml`, in your user folder
([where that is](PORTABLE_MODE.md#where-your-saves-are)); the memory card
file itself is untouched. Start a New Game to play again. If a save is
refused that did not have Permadeath on, or you moved your saves to another
device and want them to load, see
[moving to another computer or phone](#moving-to-another-computer-or-phone).
[The details](OPTIONS.md#permadeath).

## Can I bring my PS2 save over?

Yes, if you have it as a memory card file, the kind PS2 emulators and
save backup tools make. [How to bring it over](PORTABLE_MODE.md#bring-a-ps2-save-over).

## Which devices does it run on?

- Windows and Linux PCs, and the Steam Deck.
- 64-bit ARM Linux handhelds and boards.
- Android phones and tablets.
- Apple-silicon Macs ([how to install](../README.md#mac)).
- iPhones, through LiveContainer ([how to install](../README.md#iphone)).

The maintainer has no Apple device, so the Mac and iPhone versions are
not tested here; problem reports are welcome. The
[supported platforms table](../README.md#supported-platforms) says what to
download for each and how well it is tested.

## Does it work on my phone?

On most 64-bit Android phones and tablets from 2017 or newer, with
Android 8 or later and graphics that support Vulkan 1.0 or later. Older
phones can be slow, and on one with Vulkan 1.0 graphics the first start can
take several minutes. [The Android guide](ANDROID.md) has the details.

On an iPhone with iOS 15 or newer, it runs inside LiveContainer.
[How to install it](../README.md#iphone).

## Does it work on my ARM Linux handheld?

It needs Debian 12, Ubuntu 22.04 or a newer system; on an older one it does
not start at all, because the system's libraries are too old for it.

With a graphics driver that offers Vulkan 1.1 or later it starts by itself.
The game tries Vulkan, then OpenGL, then OpenGL ES, and goes on with the first
that starts; you do not need to choose anything. On a handheld whose system
has no desktop the game takes the whole screen at the screen's own size by
itself. OpenGL ES needs version 3.2, or 3.1 with the additions the game needs;
if something is missing, the game stops with a message that says, for each way
of drawing it tried, why it did not start, and the lines starting with
`rhi_gl:` in `logs/ico-pc.log` name what is missing. The first start takes a
while to prepare the graphics.

What a player measured: a handheld built on the RK3326 chip with Mali-G31
graphics, 1 GB of memory and a 640 by 480 screen (an R36S clone) plays on
Vulkan. Its driver's OpenGL ES 3.2 lacks one addition the game cannot do
without, so OpenGL ES does not start there. It is slow: the game keeps its
speed and its sound, and the picture came at 8 to 10 pictures a second with
the default effects, the graphics chip busy 150 to 230 thousandths
of a second with each picture. That system's own libraries were older than
the game needs, and the player ran it with newer ones beside the game, which
we have not tried ourselves. If you play on such a device, please tell us how
it goes, with the log.

## Which graphics drivers does it need on a computer?

Vulkan 1.1 (or Vulkan 1.0 with one addition the log names if it is missing),
Direct3D 12 on Windows, or OpenGL 4.3. A driver with OpenGL 4.2 can also start
the game with OpenGL when it has the additions the game needs; the log names
any that are missing. No such driver has been tried with the game yet.

## Can I use ReShade?

Yes, on Windows. On Linux, vkBasalt does a similar job.
[How to set it up](RESHADE.md).

## Moving to a new version

Your saves, settings and the game's files (copied from your disc image at the
first start) live in one place, and a new download does not know about the
old one's place unless it is the same.

- **The plain download** (`-win.zip`, `-linux.tar.gz`, the AppImage) keeps
  everything in your user folder, not beside the program. A newer version
  finds it by itself: just extract the new one anywhere and start it.
  [Where that is](PORTABLE_MODE.md#where-your-saves-are).
- **The portable download** (`-win-portable.zip` and the like) keeps
  everything in a folder named `userdata` beside the program (on Windows,
  inside the `x64` folder). A newer version in a new folder starts empty and
  asks for your disc image again. To bring everything over, copy the old
  `userdata` folder into the new program's folder (next to
  `ico_pc_x64.exe` on Windows), or extract the new version over the old
  folder.
- If you switched from one kind of download to the other, copy the `userdata`
  folder to your user folder, or the user folder's files into a `userdata`
  folder beside the program, whichever way you are going.

Your saves and your save states are in that folder (`memcard` and
`states`), so they come with it. If the game asks for your disc image again,
see [the game asks for the disc image
again](TROUBLESHOOTING.md#the-game-asks-for-the-disc-image-again).

## Moving to another computer or phone

On the title screen, choose Options > Extras > **Back up your data** and save
the file somewhere you can reach from the other device (a USB stick, a cloud
folder, or on a phone the Downloads folder). It holds your memory card, your
save states, your settings and your achievements. On the other device, set the
game up with your disc image as usual, then choose Options > Extras >
**Restore from a backup** and pick that file. The game restarts (on a phone it
closes: start it again) with your data in place. This also works between a
computer and a phone, and on Android 13 and later, where the game's own folder
cannot be opened from a file manager.
[The details](OPTIONS.md#extras).

If you move your saves by copying folders instead, copy `difficulty.toml` from
your user folder along with `memcard`. It holds the difficulty each save was
started on, and which Permadeath journeys have ended. Without it every save
loads with the rules in the other device's `config.toml` (Normal when you
never changed them), and a Permadeath journey that had ended loads again.

Your save states come with the backup. A state that the game on the other
device cannot resume where it was saved continues from its last checkpoint.

## Going back to the version you had before

If a new version does not suit you, you can go back to the older one. Before
you update, make a backup (Options > Extras > **Back up your data**). After
you go back, restore it (**Restore from a backup**): your memory card,
settings and achievements are as they were when you made the backup. A
backup made by a newer version also restores in an older one: the memory card
and the settings work, but a save state the newer version made may not load
in the older one.
Save at one of the game's own save points before you switch, so your progress
is on the memory card.

## Do I need the disc image every time?

No. The first start copies the game's files out of the disc image. After
that the game never opens the image again, so you can move it or delete
it.

If it asks for the image again after you moved to a new version, the new
folder cannot see the old one's game data:
[moving to a new version](#moving-to-a-new-version).

## Which disc image works?

One of the seven: the European release of ICO, numbered SCES-50760, the
Japanese release (SCPS-11003), the Korean release (SCPS-56001), the North
American release (SCUS-97113), the Asian release (SCPS-55001), the August 2001
preview disc, or the June 2001 magazine demo (SCUS-97158). The image is a
`.iso`, `.chd` or `.bin` file (a `.cue` file that points to the `.bin` works
too). The Japanese, North American and preview discs are CDs, so their images
are usually a `.bin` with a `.cue`. Other editions do not work. If the image
is not one of the seven, the game says so in a message when you start it, and
the log says so too.
[What is different between the seven](../README.md#the-seven-discs).

The magazine demo needs the **whole** disc image: the magazine's disc holds
other games and demos besides ICO, and the program finds ICO's part inside the
image. A copy of just ICO's files will not do. The first start keeps only
ICO's part (about 280 MB) and the image can go afterwards.

## Can I play more than one disc?

Yes. Each disc gets its own copy of the game's files and its own saves, so
setting up another disc does not touch the others. Each disc also has its
own folders for texture and model packs, except that the North American disc
and the August 2001 preview share theirs, since a pack made for one fits the
other.

To add another disc, give the game its image the same way as the first
time: on Windows and Linux, put it beside the program named `Ico_PAL.iso`
(European), `Ico_JPN.iso` (Japanese), `Ico_KOR.iso` (Korean), `Ico_USA.iso`
(North American), `Ico_CN.iso` (Asian), `Ico_AUG6.iso` (August 2001 preview) or
`Ico_JUN26.iso` (June 2001 magazine demo), or put its full path on the `iso=`
line of `ico-pc.ini`; on an iPhone, copy it into ICO's Documents folder
with that name. The first disc's image can stay where it is: when more
than one image is there, the game starts a disc that is not set up yet and
copies its files out once, as at the first start. After that, with the
discs set up, the game starts the disc you played last.

On an Android phone the file picker only opens while no disc is set up,
so it does not ask for another disc. Do one of these:

- With a USB cable or the Files app, copy the image into the game's
  folder (`Android/data/com.defnf.icopc/files`), named as in the list above
  (`Ico_JPN.iso` for the Japanese disc and so on), and start the game.
- Set `disc` in the `[game]` part of `config.toml` in that folder to your
  disc's word (listed below). The next start opens the file picker for that disc.

To keep one disc whichever images are around, set `disc` in the `[game]`
part of `config.toml` to `"pal"` (European), `"jpn"` (Japanese), `"kor"`
(Korean), `"ntsc"` (North American), `"cn"` (Asian), `"aug6"` (August 2001
preview) or `"jun26"` (June 2001 magazine demo); `"auto"` lets the game choose.
With more than one disc set up, the **Disc** row in Options does the same
([more](OPTIONS.md#language)).

## How do I take a photo?

Press Start during play and choose **Photo mode**. The game pauses, and you
move the camera around and see the scene as the game would draw it from
there, with all its effects. Press Cross to save a picture.
[The photo mode controls](CONTROLS.md#take-a-photo).

## How do I close the game?

Choose **Quit to desktop** on the title screen (**Quit game** on a phone
or tablet). While you play, open the pause menu (Start, or Escape on a
computer), choose **End Game** to reach the title screen, and quit from
there. On a computer you can also close the window.

## The game wrote an extra file called slow-something.zip

When a scene runs slowly, the game may write extra files in the `logs` folder: `slow-` and the date
and time, ending in `.zip`, at most three each time you start it, each one taken from a heavier moment
than the one before. A file holds one picture from the slow scene and a copy of the log. The game
keeps the newest three. If you are reporting that the game runs slowly, please attach them with the
log. They are safe to delete. To stop the game writing them, set `slow_scene_dump_ms = 0` under
`[dev]` in `config.toml`.

## What are vu-zero-mark.txt, ahead-mark.txt and nodiscard-mark.txt?

They are small notes the game keeps in the `logs` folder about three ways it saves work for the
graphics card or phone:

- `vu-zero-mark.txt`: leaving out pieces of scenery too small to cover a single pixel;
- `ahead-mark.txt`: on some Android phones, handing the next picture to the graphics chip while
  the one before is still finishing;
- `nodiscard-mark.txt`: on some phones, drawing some of the scenery in a simpler way that can let
  the graphics chip skip the hidden parts sooner.

The other files in `logs` whose names end in `-mark.txt` are notes of the same kind about a few
more such ways.

`vu-zero-mark.txt`, `nodiscard-mark.txt` and the other notes only record how the last run went
with that way: at the next start the game reads the note, writes what it said in the log and
checks that way again as it starts, whatever the note says. `ahead-mark.txt` is the one that
decides: if the game closes with a crash or a graphics problem while it hands pictures ahead, that
way stays off on your phone until you install a newer version of the game. Phones and tablets
with an Arm Mali graphics chip never hand pictures ahead, so they write no such note. After a
start that lost its graphics, the next start runs once without these ways, then the one after uses
them again. Closing the game the usual way never turns any of them off. Leave the files where they
are: the log's first lines say what each note said, and the game puts the notes in a problem
report by itself.

## Does the game send anything over the internet?

Not unless you sign in to RetroAchievements under
[Options > Achievements](OPTIONS.md#retroachievements), on the list's account
row. The game keeps its own achievements without an account. Then it talks to RetroAchievements only, and only
while you are signed in. The Options guide lists what it sends. Your password is never saved, and a bug report never
includes your RetroAchievements account.

## Something went wrong. What now?

Look at [When something goes wrong](TROUBLESHOOTING.md). It explains the
error messages and how to send a useful report. In the report, say which
disc you play (the European, Japanese, Korean, North American or Asian disc, the August 2001 preview or the June 2001 magazine demo), and attach the newest file
in the `logs` folder that starts with `report-` (or `ico-pc.log`).
