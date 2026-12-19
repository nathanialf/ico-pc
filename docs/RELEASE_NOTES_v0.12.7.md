# ICO PC v0.12.7

## New

- Button pictures for the Stadia, Amazon Luna and Amazon Fire game controllers, and a PlayStation 4 / 5 set that shows the touchpad on Select. Auto picks the Stadia, Luna and PlayStation 4 / 5 pictures by itself; choose Amazon Fire in Options > Controls > Button pictures. The pictures are by MesaBlack.
- On a PlayStation 4 or 5 controller, pressing the touchpad is now Select too, as well as Share or Create. If you changed Select's controller button before, your choice is kept, and you can give the touchpad any action on the Remap controls page.
- When the game is drawn by the processor instead of a graphics chip, and so is very slow, it now says so when it starts, names the cause it found and what to do. On a Chromebook that is a Chrome setting to switch on, or one line to type in the Terminal followed by "Shut down Linux". Options > Graphics > Graphics API shows "(processor)" too. This has not been tried on a Chromebook yet.
- On Linux, Automatic now looks for a graphics chip on OpenGL and OpenGL ES before settling for a Vulkan that draws with the processor.
- The debug menu (Developer mode) lists each disc's own rows in that disc's order, then, after a line, the rows from the other discs that work on it: Tsuresari Time Zero on the June 2001 demo, UnLock Quit in Stage Setting on the North American disc and the 2001 previews, and the demo's camera zoom switch in Debug Mode on every other disc.
- On the June 2001 demo, Options > Developer > Debug menu is there too, and the demo's debug pages are its own: its area list, sound lists, credits test, collision test and build date.
- The debug menu, Stage Setting and its Fog Tool are described row by row in the options guide.
- A short sound from the save screen plays when the start-up bar is full: at the end of the start-up screen and at the end of a change of graphics. Turning the start-up music off silences it too.
- The start-up music has a volume: small bars beside the speaker on the start-up screen. Press Left or Right, or tap, click or drag on the bars. Options > Audio > Start-up music volume changes it too, and the game remembers it. It starts at the volume the music always had and goes up to full volume.

## Fixed

- Android save states made with v0.12.6 resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- Changing the Graphics API on a slow device no longer closes the game while its start-up checks are still running.
- While the graphics are changing (a new Graphics API or graphics card on a computer), the game's sound pauses and the start-up music plays, instead of the menu's background sound carrying on.
- On computers that draw without a graphics chip (some Chromebooks), the game starts a few seconds sooner from the second start on: four more start-up checks keep their result between starts.
- On the North American disc and the 2001 previews the debug menu showed a Hint Start row those discs never had in place of Tsuresari Time Zero, Stage Setting's Other Settings showed three rows that did nothing in place of Motion Blur and the two softening levels, and Debug Mode listed hair switches those versions do not have instead of their own last switches.
- The Debug Mode file holds the disc's own switches as its version wrote them. A file that does not match the disc sets nothing.
- On the North American disc and the 2001 previews, photo mode's Film effect goes from Off to Deja vu: looks 1 to 4 showed nothing there.
- With button pictures on Auto, a PlayStation 4 or 5 controller no longer shows the touchpad for Select when Select was set to another button.
- On Android, coming back to the game while it is changing its graphics no longer starts the game's sound before the change is done.
- The debug menu's ADPCM TEST no longer stops the game on a stream the disc does not have; such streams say NOT ON THIS DISC.
- The debug menu's Stage Select shows the areas' names on the European, Japanese, Korean, Asian and North American discs, and areas the disc does not have say NOT ON THIS DISC instead of loading nothing.
- The debug menu's Free Camera and Camera Editor work with one controller, the keyboard or the touch screen; the Camera Editor can be left with Triangle.
- On the North American disc and the 2001 previews, the pause menu's Exit and End game no longer nearly touch.
- The June 2001 demo's menus show their pictures again: the pause menu's rows and the bands at the top and bottom were grey boxes.
- The debug menu's SE TEST no longer crashes on the title screen or while an area loads, and Way Test's group list no longer crashes.
- The title screen waits while the debug menu is open, so the opening movie no longer starts under it.
- The debug menu's Camera Editor lists the area's cameras; before, the list was empty and leaving it could break the area's camera.
- The debug menu's Target Object, Chara Info, Pad2 Control, Motion Viewer and Collision Test no longer read things that are gone after an area changes.
- On Windows, v0.12.6 could close without a message or a crash report a few seconds after starting, or later in play. This version has a fix for the likely cause, not yet confirmed on an affected computer; if it still closes, the log now says where it came from.
- When the game closes with an error, the last lines of its log now say in short what went wrong, which graphics card and settings were in use, and the name of the report file, so a launcher's report, which shows only the end of the log, includes them.
- Debug menu: tools no longer crash when used while an area loads. They wait until the area is there, and a tool that was open goes back to the menu's list.
- Debug menu: Motion Viewer no longer crashes when you pick a kind of character the area does not have.
- Debug menu: the Camera Editor works after Free Camera was used. Before, its cursor did not move and it could not be left.
- Debug menu: leaving the Camera Editor brings back the game's camera, and the debug text goes if it was off before. Select now also leaves the editor.
- A second controller unplugged and plugged back in during play is read again.
- On a Linux handheld whose system has no desktop, the game starts by itself over the whole screen at the screen's own size. Before, the first start failed there until the settings file was edited by hand (reported on a handheld with a 640 by 480 screen; not yet tried on one with this version).
- When OpenGL ES cannot be used because the graphics driver lacks the depth range addition, the message says so and points to Vulkan.
- On a computer that draws without a graphics chip (some Chromebooks), movies no longer play in slow motion with broken sound: the movie keeps its speed and sound and shows as many of its pictures as the computer can draw. Not yet tried on a Chromebook.
- Small handhelds with a Mali graphics chip whose driver made the game take its slowest drawing path (reported on an RK3326 handheld with Mali-G31 at 8 to 10 pictures a second) now draw the way phones do. How much faster that is there has not been measured yet.
