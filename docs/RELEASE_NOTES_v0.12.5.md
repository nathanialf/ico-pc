## New

- A button picture set for the Wii Classic Controller Pro, by MesaBlack, in Options > Controls > Button pictures: its L and R are plain buttons, so it shows the plain L and R. Pick it by hand; the game cannot tell it from the Wii Classic Controller.
- A simpler start-up screen: ICO in the middle and one thin bar along the bottom that fills once for the whole start (on a phone through opening the disc and starting the game too) and never goes back, with no other words while the graphics are prepared; changing the display or the graphics during play shows its title and a bar of its own.
- A simpler start-up screen: the game's title letters in the middle (drawn from your disc, so the first start after updating shows them; the plain word ICO until a new disc is set up) and one thin bar along the bottom that fills once for the whole start (on a phone through opening the disc and starting the game too) and never goes back, with no other words while the graphics are prepared; changing the display or the graphics during play shows its title and a bar of its own.

- Soft music from the game plays on the start-up screen while the game gets ready. The speaker at the top right turns it off or on (tap or click it, or press any button or the M key), as does Options > Audio > Music while the game prepares.
- The frame rate counter (Options > Display) now has the menus' dark outline around its numbers, so it stays readable over light parts of the picture.
- A tidier pause menu: the journey's lines (play time, area, difficulty, then deaths and the other counts) no longer sit in a dark box. They are written in the menu's own lettering beside the menu, the names dim and the values bright.

## Fixed

- With OpenGL or OpenGL ES, the first start after updating the game no longer prepares every shader again (about two minutes on a Pixel 4 XL): only the shaders the update changed are prepared, the rest are kept from before.
- The game runs a little faster on phones at the title and in shadowed scenes.
- The start is shorter and the start-up screen no longer freezes just before the game appears: some of the graphics checks made at start were made a second time there (about three seconds on a Pixel 4 XL's first start, one second on its later starts).
- The game starts faster after its first start on a device: the graphics checks it makes at start are kept and not made again until the game, the graphics driver or the graphics settings they depend on change.
- The Wii Classic Controller pictures now show its L and R as pressed triggers, since that controller's L and R buttons only press at the end of the pull (pictures by MesaBlack).
- The Dreamcast pictures now show its shoulder buttons as C, Z, L and R, and its D button on Select, on the touch screen and in photo mode (pictures by MesaBlack).
- The Ouya pictures now show its shoulder buttons, triggers and stick presses with the same pictures as the Xbox controller, which has the same layout (pictures by MesaBlack).
- The touch screen buttons keep the game's button pictures while a room or menu loads and show them from the moment the game starts, instead of the buttons' names. The names still show on the first start after installing or updating, until the title, and with a texture pack that replaces those pictures.
- Android save states made with v0.12.4 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- On a phone's first start, the words under ICO are shorter and drawn in white menu lettering, so they can be read at a glance beside the file picker; the list of discs the game plays stays in the message shown when no disc image is chosen.
