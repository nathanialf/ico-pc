# ICO PC v0.12.7

## New

- Button pictures for the Stadia, Amazon Luna and Amazon Fire game controllers, and a PlayStation 4 / 5 set that shows the touchpad on Select. Auto picks the Stadia, Luna and PlayStation 4 / 5 pictures by itself; choose Amazon Fire in Options > Controls > Button pictures. The pictures are by MesaBlack.
- On a PlayStation 4 or 5 controller, pressing the touchpad is now Select too, as well as Share or Create. If you changed Select's controller button before, your choice is kept, and you can give the touchpad any action on the Remap controls page.
- When the game is drawn by the processor instead of a graphics chip, and so is very slow, it now says so when it starts, names the cause it found and what to do. On a Chromebook that is a Chrome setting to switch on, or one line to type in the Terminal followed by "Shut down Linux". Options > Graphics > Graphics API shows "(processor)" too.
- On Linux, Automatic now looks for a graphics chip on OpenGL and OpenGL ES before settling for a Vulkan that draws with the processor.

## Fixed

- Android save states made with v0.12.6 resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- Changing the Graphics API on a slow device no longer closes the game while its start-up checks are still running.
- While the graphics change (a new Graphics API or graphics card on a computer), the game's sound pauses and the start-up sound plays, instead of the menu's background sound carrying on.
- On computers that draw without a graphics chip (some Chromebooks), the game starts a few seconds sooner from the second start on: four more start-up checks keep their result between starts.
