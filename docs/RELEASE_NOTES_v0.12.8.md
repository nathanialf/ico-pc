# ICO PC v0.12.8

## Fixed

- Android save states made with v0.12.7 resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- On Options > Remap controls, the arrow that shows there are more rows sits closer to the list.
- On some computers a room's wind or running water could be missing after a slow room change, with only the birds left. The sounds now always stay.
- On phones using OpenGL ES, and on PCs using OpenGL or Direct3D with vsync on, the game could stay at 30 pictures a second for a whole session after a short hitch at start-up. It now goes back to full speed within a few seconds.
- The climbing test room (Extras > Unused content) no longer closes the game shortly after you enter it on computers.
