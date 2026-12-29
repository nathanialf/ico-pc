# ICO PC v0.12.9

## New

- Quick save, a new shortcut (F7 at first): it saves to slot 1 while you play. The picture stands still for a moment and the game goes on by itself, without the pause menu. F5 still saves in the pause menu, and during play its message now names Quick save.
- The Save states page marks slot 1 with Quick save, the slot that Quick save writes and Load state loads.
- Loaded a state by mistake? Press the Load state shortcut (F9 at first) again while the game is still paused after the load, and you are back where you were, even if you had not saved. A short message after the load says so. Once you go on playing, one press loads slot 1 again as always.
- When Quick save replaces the state in slot 1, the older one is kept. Choose Bring back on slot 1 of the Save states page to get it back.
- Quick save has its own row under Shortcuts in Options > Controls > Remap controls, for another key, a mouse button or any controller button. If you had already given F7 to something else, that stays and Quick save starts without a key.
- Game speed, a new row in Options > Gameplay: play at 2x, 3x or 4x. The new Fast forward shortcut (F8 at first, any other key or button under Options > Controls > Remap controls) switches between normal speed and the speed you chose last. Cutscenes, spoken lines a scene waits for, the seconds before a game over, films and menus keep their normal speed, music from the disc plays as always, and a small 2x, 3x or 4x at the top of the screen shows while the game runs faster. On a slower device the picture may get less smooth while the game runs faster, and a device that is too slow for the speed you chose runs the game about as fast as it can.
- On a Chromebook that draws with its graphics chip through OpenGL, the pause menu says which way the 3D scenes are drawn and whether the game has timed it.

## Fixed

- After a state was loaded during play, a state saved in that same pause could get a picture with the pause menu in it.
- Android save states made with v0.12.8 resume where they were saved. Until version 1.0 a state from another version may still go back to its last checkpoint.
- On some Chromebooks, with OpenGL ES, the game could settle on a slow way of sending textures to the graphics chip while it was starting, and stay slow until it was closed. It now keeps checking while you play and changes over when the other way is quicker.
- In the model viewer, animated models such as Yorda and the guards ran slower than still ones, most of all on Chromebooks. One reason was the frame number on screen, which made the game send new text to the graphics chip on every step. Numbers that change all the time, here and in the frame rate counter, play time and progress notes, no longer do that once each digit has been shown.
- On a Chromebook that draws with its graphics chip through OpenGL, the 3D scenes could stay at about 7 pictures a second: the game mistook a small step in the graphics chip's clock for a hang and stopped comparing its two ways of drawing. It now starts with the way that was quick there and changes only when it has measured the other as quicker.
- On a Chromebook, the game's icon was too pale to see on ChromeOS's white circle, and stayed so after the last update. It is now black. If you added the game to the applications menu, it makes a new entry with the new icon. You may see ICO twice until you close the game, and a shelf pin has to be set again.
- Moving water, glows and other shimmering surfaces sent their pictures to the graphics card again and again, even while out of view. Each picture is now sent once and kept, unless memory is short, and nothing is sent while the surface is out of view, in play, in photo mode and in the model viewer.
- On a Chromebook, and on other computers with few processor cores, the game could stay at exactly 30 pictures a second for 16 seconds or more at a time although there was time for more. A few late moments no longer make it stop drawing the extra pictures. If a short burst of them still does, it usually tries again within a few seconds.
- With Frame rate set to your screen's own rate, for example 60 on a 60 Hz screen, and Vertical sync on, places a little too heavy for that rate could drop to exactly 30 pictures a second although there was time for 40 or 50. The game now shows about as many as your device can draw there.
- On Chromebooks, and on Linux when the game runs through Wayland, Vertical sync could switch itself off while the game was starting with OpenGL or OpenGL ES. Menus and light scenes then ran far above your screen's refresh rate for nothing. It now stays on: Uncapped keeps to about your screen's rate, and heavy places are no longer slowed by waiting for the screen.
- On a Chromebook that draws with its graphics chip, leaving full screen with the full screen key gave a window as large as the screen, and Windowed kept that size from then on. The window now gets its normal size. A window you snap to one side keeps the size ChromeOS gives it.
- Rooms with a lot of smoke, dust or mist take less work to draw: the check that skips their invisible parts repeated the same work for every puff in every picture. The picture is the same. The game now also measures, room by room, whether that check helps on your device, and leaves it out where it does not.
- Crackling sound on computers with few processor cores: the game now switches to larger pieces of sound sooner when sound keeps being lost, and no longer forgets to do it. On those computers sounds come slightly later.
- With Options > Effects > Fog off, the Enhanced preset above 1x left rows of small bright dots where two pieces of a room meet. They are now closed the way they are with Fog on. With MSAA a few can still show, as with Fog on. The Original preset is unchanged.
- On arm64 Linux, loading a save state made before the game was last closed could end the game. It now loads, and so do states saved with earlier versions, some of them from their last checkpoint.
- On computers where each graphics call is slow, such as some Chromebooks, the game could stop for 0.1 to 0.5 seconds now and then while playing, when it made room for a busier scene. It now makes only the room it needs and no longer stops to do it. Other short stops on such computers remain.
- A spoken line or the start of a piece of music could skip its beginning and repeat a fragment, most often in places where the game runs slowly or on computers with few processor cores or a slow sound device. Yorda's refusal sound was the clearest case.
- In the Original preset, some stone walls no longer turn into large hard blocks when you zoom in with R2.
- In the Original preset, distant walls and floors use the smaller versions of their textures stored on the disc. In some rooms they look a little darker or lighter than before, as the game's artists made them.
- At the original resolution, some rooms no longer spend graphics time on a glow effect that adds nothing to the picture. The full-screen effects also do less work. The picture is the same.
- Large rooms no longer make the graphics chip work on parts of the walls and floor that are outside the picture. The picture is the same.
- In the model viewer, Yorda and other models without a dark aura take less work to draw, and on most phones the viewer's text and the aura do too.
- While you play, the game no longer waits for a picture to be drawn before it changes something for the next one. Where drawing a picture takes longer than a step of the game, the next picture is left out instead of holding the game up.
- Pressing F12, or saving a picture for a bug report, no longer stops the game for seconds while the files are written.
- Opening the pause menu no longer makes the game wait for the picture kept for a save state.
- With Options > Developer > Free movement on, L3 did not turn to Yorda and nothing said why. Free movement uses L3 itself, and its note now says that Look at Yorda waits until you turn it off.
- Extras > Models: some motion names showed a question mark in place of a bracket or a number.

## Correction to the v0.12.8 notes

- The v0.12.8 notes said the game measures while you play which of two ways of drawing the 3D scenes is quicker on a Chromebook's graphics chip. That only happens with OpenGL; with OpenGL ES the game keeps the direct way, and the log says so at the start.
