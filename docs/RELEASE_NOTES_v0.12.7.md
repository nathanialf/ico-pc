# ICO PC v0.12.7

## New

- Button pictures for the Stadia, Amazon Luna and Amazon Fire game controllers, and a PlayStation 4 / 5 set that shows the touchpad on Select. Auto picks the Stadia, Luna and PlayStation 4 / 5 pictures by itself; choose Amazon Fire in Options > Controls > Button pictures. The pictures are by MesaBlack. Auto's pick has not been tried with these controllers yet.
- Button pictures for the NVIDIA SHIELD controller: the Xbox pictures with the SHIELD's own Back button on Select. Auto picks them by itself, or choose NVIDIA SHIELD in Options > Controls > Button pictures. The First Xbox pictures now show that controller's Back button on Select, where the word Select was before. The pictures are by MesaBlack. Auto's pick has not been tried with a SHIELD controller yet.
- On a PlayStation 4 or 5 controller, pressing the touchpad is now Select too, as well as Share or Create. If you changed Select's controller button before, your choice is kept, and you can give the touchpad any action on the Remap controls page.
- When the computer draws the game with its processor instead of a graphics chip, and so is very slow, the game now says so when it starts, names the cause it found and what to do. On a Chromebook, when ChromeOS has not given Linux the graphics chip, the message holds every step: a Chrome setting to switch on, then turning the Chromebook off and on again, and not the Restart button on Chrome's settings page, after which Linux apps may show no window. The game changes nothing on the computer itself and never asks for administrator rights. Options > Graphics > Graphics API shows "(processor)" too. Not yet tried on a Chromebook.
- On a Chromebook whose Linux has the graphics chip but does not let Linux apps open it the usual way, the game now reaches the chip by itself, with nothing for you to type or set. The first start after the Chromebook is turned on tests this first: a small black window named ICO opens and closes once, just before the game's own window. If the test passes the game draws with the chip; if not, it starts as before and asks for its log. Tried on our own copy of ChromeOS's Linux, where the game ran faster this way than with the processor; not yet tried on a Chromebook.
- Options > Graphics > Why is the game slow? shows that message again at any time. The row is there while the processor draws the game.
- On Linux, the Graphics API setting Automatic now looks for a graphics chip on OpenGL and OpenGL ES before settling for a Vulkan that draws with the processor. Not yet tried on a computer where it makes a difference.
- The debug menu (Developer mode) lists each disc's own rows in that disc's order, then, after a line, the rows from the other discs that work on it: Tsuresari Time Zero on the June 2001 demo, UnLock Quit in Stage Setting on the North American disc and the 2001 previews, and the demo's camera zoom switch in Debug Mode on every other disc.
- On the June 2001 demo, Options > Developer > Debug menu is there too, and the demo's debug pages are its own: its area list, sound lists, credits test, collision test and build date.
- The debug menu, Stage Setting and its Fog Tool are described row by row in the options guide.
- A short sound from the save screen plays when the start-up bar is full: at the end of the start-up screen and at the end of a change of graphics. Turning the start-up music off silences it too.
- After F12, the game shows where it saved the files, with the folder's full path. Save a picture for a bug report shows the path too.

## Fixed

- On the Save states page, the small line of help at the bottom is fully on the screen in every language. Before, its second line was cut off by the screen's bottom edge. The four slots stand a little closer together to make room.
- On the Asian disc, the notes at the bottom of the Options pages no longer run to a third line that was cut off by the screen's edge in Chinese, Japanese and Korean. On the Japanese, Korean and Asian discs the small text of the menus now has its letters as close together for its size as the large text has.
- A long message in the pop-up at the top right (for example that a renderer or a graphics card could not start, or that the renderer cannot be changed at this moment) now breaks into lines instead of running off the edge of the screen.
- On Android, the long note on the Graphics driver page after the phone's own driver stopped responding is no longer cut off at the bottom of the screen.
- On the June 2001 demo, the note under the Shadow toughness option is no longer cut off at the bottom of the screen in French and German.
- Remap controls, the Achievements list, Extras > Music and the model viewer's lists now show a small arrow at the side when there are more rows above or below, as the Options pages do. Before, nothing showed that Remap controls went on below its eighth row.
- The start-up screen's music plays as loud as the game: it follows Options > Audio > Volume and Music volume, and has no volume of its own. Before, it played at a quarter of that, too quiet for some.
- Android save states made with v0.12.6 resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- Changing the Graphics API on a slow device no longer closes the game while its start-up checks are still running.
- While the graphics are changing (a new Graphics API or graphics card on a computer), the game's sound pauses and the start-up music plays, instead of the menu's background sound carrying on. Not yet tried on a real computer.
- On a computer that draws with its processor (some Chromebooks), the game starts a few seconds sooner from the second start on: four more start-up checks keep their result between starts.
- On the North American disc and the 2001 previews the debug menu showed a Hint Start row those discs never had in place of Tsuresari Time Zero, Stage Setting's Other Settings showed three rows that did nothing in place of Motion Blur and the two softening levels, and Debug Mode listed hair switches those versions do not have instead of their own last switches.
- The Debug Mode file holds the disc's own switches as its version wrote them. A file that does not match the disc sets nothing.
- On the North American disc and the 2001 previews, photo mode's Film effect goes from Off to Deja vu: looks 1 to 4 showed nothing there.
- The debug menu's ADPCM TEST no longer stops the game on a stream the disc does not have; such streams say NOT ON THIS DISC.
- The debug menu's Stage Select shows the areas' names on the European, Japanese, Korean, Asian and North American discs, and areas the disc does not have say NOT ON THIS DISC instead of loading nothing.
- The debug menu's Free Camera and Camera Editor work with one controller, the keyboard or the touch screen. The Camera Editor is left with Triangle from its list or with Select from any page; leaving it brings back the game's camera, and the debug text goes if it was off before.
- On the North American disc and the 2001 previews, the pause menu's Exit and End game no longer nearly touch.
- The June 2001 demo's menus show their pictures: the pause menu's rows and the bands at the top and bottom were grey boxes.
- The debug menu's SE TEST no longer crashes on the title screen, and Way Test's group list no longer crashes.
- The title screen waits while the debug menu is open, so the opening movie no longer starts under it.
- The debug menu's Camera Editor lists the area's cameras; before, the list was empty and leaving it could break the area's camera.
- On Windows, v0.12.6 could close without a message a few seconds after starting, or later in play. Fixed.
- When the game closes with an error, the last lines of its log now say in short what went wrong, which graphics card and settings were in use, and the name of the report file, so a launcher's report, which shows only the end of the log, includes them.
- The debug menu's tools no longer crash while an area loads or after the area has changed. They wait until the area is there, and a tool that was open goes back to the menu's list.
- Debug menu: Motion Viewer no longer crashes when you pick a kind of character the area does not have.
- Debug menu: Motion Viewer no longer stops the game after you pick a character, a motion and one of its moves.
- A second controller unplugged and plugged back in during play is read again. Not yet tried with a real controller.
- On a Linux handheld whose system has no desktop, the game starts by itself over the whole screen at the screen's own size. Before, the first start failed there until the settings file was edited by hand (reported on a handheld with a 640 by 480 screen; not yet tried on one with this version).
- When OpenGL ES cannot be used because the graphics driver is missing a feature the game needs, the message says so and points to Vulkan.
- On Linux, OpenGL ES now starts on a system that has OpenGL but not the separate OpenGL ES library. Not yet tried on such a system.
- On a computer that draws with its processor (some Chromebooks), movies no longer play in slow motion with broken sound: the movie keeps its speed and sound and shows as many of its pictures as the computer can draw. Not yet tried on a Chromebook.
- On such a computer the first movie after the game starts no longer opens with a picture frozen for several seconds and its sound cutting out: the screen stays black before it instead (several seconds, longer on a slow computer), then picture and sound run together. Not yet tried on a Chromebook.
- Small handhelds with a Mali graphics chip whose driver made the game take its slowest drawing path (reported on an RK3326 handheld with Mali-G31 at 8 to 10 pictures a second) now draw the way phones do. This has not been tried on such a handheld yet, and how much faster it is there has not been measured.
- The game no longer crashes when you choose OpenGL in Options > Graphics, or at every start, on a computer that draws with its processor because no graphics driver is in use (a Chromebook's Linux environment, for example).
- On a Chromebook, the game could close by itself right after you start it, with no message. It now opens its window through ChromeOS's own window system first, and the older one only if that does not open. Not yet tried on a Chromebook.
- On Linux, if a start closes by itself while opening its window, the next start tests both ways of opening it and uses the one that works. If two starts in a row close while one Graphics API is starting, the next start uses another and says so on screen, and keeps to it until you choose one in Options > Graphics or install a new version.
- On Linux and Mac, when the game closes by itself, its log now says how, and the next start's log says where it stopped.
- On Linux, when the game cannot open its window because the system's windows have stopped answering, it now says so in the Terminal and in its log. Before, it waited half a minute and closed without saying anything.
- On a Chromebook, the game now checks ChromeOS's window service for Linux apps before it opens its window. If only Linux's side of that service has stopped, the game reaches ChromeOS in a way of its own and opens its window as usual. If ChromeOS's own side is not answering, which is known to happen after Chrome was restarted while Linux was running, the game says so within about ten seconds, and that it comes back when the Chromebook is turned off and on again. Not yet tried on a Chromebook.
- On a computer that draws with its processor (some Chromebooks), choosing OpenGL in Options > Graphics, or starting on it, no longer slows the game itself down to the few pictures a second the computer can draw: the game keeps its speed and shows as many pictures as it can, as on Vulkan. Not yet tried on a Chromebook.
- On a Chromebook, the game now says that the folder with the bug-report files is hidden, and which keys show it in the Files app. Not yet tried on a Chromebook.
- On Linux and on a Chromebook, when you chose the Graphics API yourself and the processor draws the game, the game now says so and tells you how to let it look for the graphics chip.
- With Glow off, the sky behind the windows of the East Reflector is bright again instead of flat dark grey, and so are other
  skies and windows the game lights the same way.
