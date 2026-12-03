## New

- Invert camera left/right and Invert camera up/down in Options > Controls: the controller's right stick turns the camera the other way. The menus, photo mode (which keeps its own Invert up/down), the keys, the mouse, the touch screen and a second controller are not changed, and with Mirror mode on left/right still turns the camera the other way on the screen. Both start Off.

## Fixed

- An attempted fix for a drop to 30 pictures a second (25 with a European disc) at Frame rate 60 and Uncapped on phones, tablets and computers whose graphics need more than about 20 ms a picture: the game held back the extra pictures between its own frames whenever its timer woke a fraction of a millisecond late, which is nearly always. The number of pictures now falls gradually with the time a picture takes, as it was meant to: worked through on a computer, a phone's pictures of 26 ms give about 38 a second and of 22 ms about 45, where they gave 30. Not yet measured on a phone.
- Options > Controls > Keyboard for player 2 can now be switched in the menu: its row showed no On or Off and Left and Right did nothing.
- An attempted fix so OpenGL starts on graphics drivers that take a long time to prepare it: the game used to give up after about 15 seconds on one part even while the driver was still working on it. It now waits as long as the driver is working and gives up only when it does no work at all for about 15 seconds, the "Preparing graphics for OpenGL" screen says which part the driver is on, for how long and whether it is working, and some of the 3D graphics are prepared after the game starts, so the start is shorter. Not yet tried on the graphics card it was reported on.
- An attempted fix for a crash when closing the game after a switch to OpenGL that did not start. If it still happens, the crash report now names the part of the graphics driver it was in.
