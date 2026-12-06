## New

- Invert camera left/right and Invert camera up/down in Options > Controls turn the camera the other way, whether you move it with a controller, the touch screen, the mouse or the keys. They replace Invert mouse up/down: if you had that on, Invert camera up/down starts On and now also turns the controller's stick, the touch screen's look pad and the camera keys the other way; you can turn it off in Options > Controls. Photo mode has its own up and down setting and does not follow these rows.
- Options > Gameplay > Cutscenes > Keep zoom between shots: in cutscenes, a zoom you hold with R2 stays when the scene cuts to the next shot instead of going back out. Off by default. On the European, Japanese, Korean and Asian discs.
- On Linux and Android, a crash report now names the part of the graphics driver the crash happened in.

## Fixed

- When a device cannot keep up with the chosen Frame rate, the number of pictures a second now goes down gradually instead of dropping straight to 30 (25 with a European disc). This works where the device reports how long its pictures take, and not in every case with Vertical sync on.
- The pause menu no longer draws the paused scene again for every picture, so pausing takes less work, most of all on phones.
- Faster on phones and tablets in cutscenes and in play: the game leaves out more drawing work that does not change the picture.
- An attempted fix for OpenGL on slow graphics drivers, such as older Intel graphics on Linux: the game no longer gives up while the driver is still preparing OpenGL, and no longer crashes when you close it after OpenGL did not start.
- An attempted fix for slow 3D graphics with Vulkan on some computers, among them older Intel graphics, where a check at start-up turned off the faster way of drawing.
- Options > Controls > Keyboard for player 2 can now be switched in the menu.
- Android save states made with v0.12.0 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.

## Known issues

- On some phones the opening cutscenes still run below the chosen Frame rate.
- In the boat scene at the start of the game, the fog can be a tiny shade darker in places (at most 2 shades out of 255).
