# ICO PC v0.12.8

Happy holidays!

## New

- In Developer mode, Options > Developer > Keep stage settings between areas keeps the values you change in the debug menu's Stage Setting tools (light, shadows, fog, film noise and the other settings) when the next area loads. Off by default.
- On a Chromebook, Options > Graphics tells you when the graphics chip is drawing the game.

## Fixed

- Android save states made with v0.12.7 resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- On Options > Remap controls, the arrow that shows there are more rows sits closer to the list.
- On some computers a room's wind or running water could be missing after a slow room change, with only the birds left. These sounds now stay.
- On phones using OpenGL ES, and on PCs using OpenGL or Direct3D with vsync on, the game could stay at 30 pictures a second for a whole session after a short hitch at start-up. It now goes back to full speed by itself, usually within a few seconds.
- On computers whose pictures take long to draw (the processor drawing them, or a Chromebook's graphics chip), the game no longer runs at half speed at frame rates of 60 and above, and no longer slows down and then runs too fast to catch up, which also put the sound of cutscenes seconds behind. It can still lose a moment right after the picture suddenly gets heavier, such as on entering a new area. Not yet tried on a Chromebook.
- The climbing test room (Extras > Unused content) no longer closes the game shortly after you enter it on computers.
- On Chromebooks that draw with their graphics chip, the title screen and the opening ran at a few pictures a second with the Original preset, and new areas took seconds to appear. The game now hands its textures to the chip in a quicker way there. Not yet tried on a Chromebook.
- Changing the preset loads only the textures that need it. On a slow connection to the graphics chip it could take over ten seconds and end the game.
- Shadows no longer go missing for a moment when the picture's shape changes.
- On a Chromebook that draws with its graphics chip, the game no longer closes with "The graphics card stopped responding" while ChromeOS is still preparing the game's graphics, or after a change of the preset or the aspect ratio. The first start may take a few minutes. Not yet tried on a Chromebook.
- On a Chromebook that draws with its graphics chip, the faster way of drawing the 3D scenes now works. It was always switched off there. Not yet tried on a Chromebook.
- On a Chromebook, when the processor draws the game, its window has its title bar again, so you can drag it; the picture in that window can look a little softer than before. When the graphics chip draws the game, the window still has no title bar for now. Not yet tried on a Chromebook.
- Switching the Graphics API to OpenGL or OpenGL ES no longer flashes the whole window in one colour.
- On a Chromebook, choosing OpenGL while playing now tells you that the graphics chip is only used after you start the game again.
- On Linux, switching the Graphics API several times no longer uses more and more memory on computers that draw with the processor.
- On a Chromebook's shelf and in Linux menus, the game's icon is a light letter on a dark circle. It was barely visible on white. If you already added the game to the applications menu, the icon changes by itself the next time you start the game.
- On computers using OpenGL or Direct3D 11, the game could get stuck at 30 pictures a second after a slow area until you opened the pause menu. It now speeds back up by itself.
- Saving a state no longer freezes the game for a few seconds on slower computers.
- You can leave the credits you watch from Extras: press Start (Escape on a keyboard, Back on a phone) and you are back on the Extras page. Credits watched to the end also return there.
- On the North American disc and the August 2001 preview, finishing the game now counts: You Were There and Master of the Castle can be earned, and Extras > Credits unlocks. If you already reached the ending there, You Were There and the credits unlock by themselves the next time you start that disc. This is the game's own list; your RetroAchievements account does not change. Master of the Castle needs the ending again, because the game did not keep how long you had played.
- In long cutscenes on slow computers, voices and music no longer fall further and further behind the picture.
- On Linux and Android computers where the sound keeps breaking up because the system serves it late, the game now gives the sound device more time. This adds a small delay to the sound only on those computers.
- Quick button presses on a controller or the touch buttons are no longer missed when the game runs slowly.
- The first start at Original resolution is shorter: the game prepares only what that resolution uses. The rest is prepared the first time you raise the resolution, behind a progress screen; on a slow handheld that can take around half a minute, once.
- Emptying the logs folder no longer makes the next start slower.
- On Linux devices with little memory the game sizes its largest graphics buffer to what is free.
- Changing the resolution, the preset or the window size no longer freezes the game silently while it checks the new picture; where that takes time it now happens behind the progress screen, and going back to a resolution you already used is quicker.
- With Resolution set to Window, the picture stays on screen while you resize the window, and is sharp again a moment after you stop. Before, the game could stand still for many seconds. On Windows the game still pauses while you hold the window's edge.
- After a change of the preset or the aspect ratio, one picture in the old shape no longer flashes up.
- On phones using Vulkan, the progress screen now appears when changing the preset or the resolution takes long. It used to stay hidden.
- On Options > Graphics, stepping through several values of Resolution and the rows like it changes the picture once, when you stop. A value you already used since the game started applies at once. Before, every press changed the picture.
- On a Chromebook that draws with its graphics chip, the game now measures while you play which of two ways of drawing the 3D scenes is quicker there, and keeps the quicker one. Not yet tried on a Chromebook.
- On slower devices, busy rooms hold the game up less while each picture is being prepared, so more pictures reach the screen at Frame rate Original.
- On handhelds without a desktop, copying the game data on the first run now shows its progress. It was a blank screen.
- If the game's program file on the storage was damaged, the game now says so while it copies the game data again.
