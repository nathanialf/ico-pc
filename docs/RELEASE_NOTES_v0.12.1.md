## New

- Invert camera left/right and Invert camera up/down in Options > Controls: the camera turns the other way, whether you move it with a controller, the touch screen, the mouse or the keys. They replace Invert mouse up/down: if you had that on, Invert camera up/down starts On. The menus, photo mode (which keeps its own setting) and a second controller are not changed, and with Mirror mode on left/right still turns the camera the other way on the screen. Both start Off.
- Options > Gameplay > Cutscenes > Keep zoom between shots: in cutscenes, a zoom you hold with R2 (or turned on with Zoom type Toggle) stays when the scene cuts to the next shot, instead of going back out and coming in again. Off by default, as the game shipped. On the European, Japanese, Korean and Asian discs.

## Fixed

- An attempted fix for a drop to 30 pictures a second (25 with a European disc) at Frame rate 60 and Uncapped on phones, tablets and computers whose graphics need more than about 20 ms a picture: the game held back the extra pictures between its own frames whenever its timer woke a fraction of a millisecond late, which is nearly always. The number of pictures now falls gradually with the time a picture takes, as it was meant to: worked through on a computer, a phone's pictures of 26 ms give about 38 a second and of 22 ms about 45, where they gave 30. Not yet measured on a phone.
- Options > Controls > Keyboard for player 2 can now be switched in the menu: its row showed no On or Off and Left and Right did nothing.
