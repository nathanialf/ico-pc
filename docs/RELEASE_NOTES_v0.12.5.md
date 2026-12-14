## New

- A new start-up screen: the game's title letters in the middle and one thin bar along the bottom that fills once for the whole start and never goes back, with no other words while the graphics are prepared. The letters are drawn from your disc; the plain word ICO shows until your disc has been set up, and with the June 2001 magazine demo, which has no title letters. Changing the display or the graphics during play shows its own title and bar.
- Soft music from the game (the music of its save screen) plays on the start-up screen while the game gets ready, once your disc has been set up. The speaker at the top right turns it off or on (tap or click it, or press any controller button or the M key), the game remembers your choice, and Options > Audio > Music while the game prepares changes it too.
- A button picture set for the Wii Classic Controller Pro, by MesaBlack, in Options > Controls > Button pictures: its L and R are plain buttons, so it shows the plain L and R. Pick it by hand; the game cannot tell it from the Wii Classic Controller.
- A new look for the pause menu's statistics: the journey's lines (play time, area, difficulty, then deaths and the other counts) no longer sit in a dark box. They are written in the menu's own lettering beside the menu, the names dim and the values bright.
- The frame rate counter (Options > Display) now has the menus' dark outline around its numbers, so it stays readable over light parts of the picture.

## Fixed

- With OpenGL or OpenGL ES, the first start after updating the game no longer prepares all of its graphics again: the game keeps what it prepared before and prepares only what the update changed. Measured on a Pixel 4 XL with OpenGL ES: the first start after an update took 126 seconds before and takes 12 now, and later starts take 6.
- The game starts faster after its first start on a device: the slower graphics checks it makes at start are remembered and not made again until the game, the graphics driver or the graphics settings they depend on change.
- The start-up screen no longer freezes just before the game appears: some of the graphics checks made at start were made a second time there (about three seconds on a Pixel 4 XL's first start, one second on its later starts).
- The game runs a little faster on phones in shadowed scenes such as the lamp-lit opening.
- OpenGL ES on a Pixel 4 XL (Adreno 640): the game now works around a fault in that phone's graphics driver, which had made the game's own start-up checks switch some faster drawing off there. With it worked around, that faster drawing runs again: the lamp-lit opening's picture takes 52.6 ms where it took 57.7, and the run from New Game to the first room averages 41 pictures a second where it averaged 39 (Enhanced preset, Motion blur and Screen softening off). Other Adreno phones have not been tried.
- On a phone's first start, the words on the start-up screen are shorter and drawn in white menu lettering, so they can be read at a glance beside the file picker; the list of discs the game plays stays in the message shown when no disc image is chosen.
- The touch screen buttons keep the game's button pictures while a room or menu loads and show them from the moment the game starts, instead of the buttons' names. The names still show on the first start after installing or updating, until the title, and with a texture pack that replaces those pictures.
- The Wii Classic Controller pictures now show its L and R as pressed triggers, since that controller's L and R buttons only press at the end of the pull (pictures by MesaBlack).
- The Dreamcast pictures now show its shoulder buttons as C, Z, L and R, and its D button on Select, on the touch screen and in photo mode (pictures by MesaBlack).
- The Ouya pictures now show its shoulder buttons, triggers and stick presses with the same pictures as the Xbox controller, which has the same layout (pictures by MesaBlack).
- Android save states made with v0.12.4 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
