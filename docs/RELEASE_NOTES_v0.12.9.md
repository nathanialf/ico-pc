# ICO PC v0.12.9

## New

- The Save state shortcut (F5 at first) now works while you play: the game pauses for a moment, saves to slot 1 and goes on by itself. Before, it only told you to pause first.
- Loaded a state by mistake? Press the Load state shortcut (F9 at first) again while the game is still paused after the load, and you are back where you were, even if you had not saved. Once you go on playing, one press loads slot 1 again as always.
- When the Save state shortcut replaces the state in slot 1, the older one is kept. Choose Bring back on slot 1 of the Save states page to get it back.
- A controller's face button given to Save state now saves during play.
- On a Chromebook that draws with its graphics chip through OpenGL, the pause menu says which way the 3D scenes are drawn and whether the game has timed it.

## Fixed

- After a state was loaded during play, a state saved in that same pause could get a picture with the pause menu in it.
- Android save states made with v0.12.8 resume where they were saved. Until version 1.0 a state from another version may still go back to its last checkpoint.
- On some Chromebooks, with OpenGL ES, the game could settle on a slow way of sending textures to the graphics chip while it was starting, and stay slow until it was closed. It now keeps checking while you play and changes over when the other way is quicker.
- In the model viewer, animated models such as Yorda, the guards and the shadows ran slower than still ones, most of all on Chromebooks: the frame number on screen made the game send new text to the graphics chip on every step. Numbers that change all the time, here and in the frame rate counter, play time and progress notes, no longer do that once each digit has been shown.
- On a Chromebook that draws with its graphics chip through OpenGL, the 3D scenes could stay at about 7 pictures a second: the game mistook a small step in the graphics chip's clock for a hang and stopped comparing its two ways of drawing. It now starts with the way that was quick there and changes only when it has measured the other as quicker.
- On a Chromebook, the game's icon was too pale to see on ChromeOS's white circle, and stayed so after the last update. It is now black. If you added the game to the applications menu, it makes a new entry with the new icon. You may see ICO twice until you close the game, and a shelf pin has to be set again.
- Moving water, glows and other shimmering surfaces sent their pictures to the graphics card again and again, even while out of view. Each picture is now sent once and kept, unless memory is short, and nothing is sent while the surface is out of view, in play, in photo mode and in the model viewer.
- On a Chromebook, and on other computers with few processor cores, the game could stay at exactly 30 pictures a second for up to 16 seconds at a time although there was time for more. A few late moments no longer make it stop drawing the extra pictures.
- On Chromebooks, and on Linux when the game runs through Wayland, Vertical sync could switch itself off while the game was starting with OpenGL or OpenGL ES. Menus and light scenes then ran far above your screen's refresh rate for nothing. It now stays on.
- On a Chromebook that draws with its graphics chip, leaving full screen with the full screen key gave a window as large as the screen, and Windowed kept that size from then on. The window now gets its normal size. A window you snap to one side keeps the size ChromeOS gives it.
- The check that skips invisible smoke, dust and spray does less work. The picture is the same.
- Crackling sound on computers with few processor cores: the game now switches to larger pieces of sound sooner when sound keeps being lost, and no longer forgets to do it. On those computers sounds come slightly later.
- Pressing F12, or saving a picture for a bug report, no longer stops the game for seconds while the files are written.
- Opening the pause menu no longer makes the game wait for the picture kept for a save state.
- Extras > Models: some motion names showed a question mark in place of a bracket or a number.

## Correction to the v0.12.8 notes

- The v0.12.8 notes said the game measures while you play which of two ways of drawing the 3D scenes is quicker on a Chromebook's graphics chip. That only happens with OpenGL; with OpenGL ES the game keeps the direct way, and the log says so at the start.
