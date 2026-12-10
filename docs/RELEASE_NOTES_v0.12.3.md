## New

- The pause menu has an Achievements row.
- Save state, Load state, the Save states page and the Achievements page can be given a key or a controller button in Options > Controls > Remap controls. F5, F9 and F6 still do what they did; the Achievements page starts with none. Save state saves from the pause menu, as F5 always has, so give it a key or a button other than a face button or the d-pad, which keep their menu job there.
- With Options > Controls > Trigger stages On, a button you put on a trigger's full pull shows MesaBlack's pressed-L or pressed-R picture in the game's button prompts and in photo mode.
- OpenGL ES: on Android and Linux, Options > Graphics > Graphics API can now be set to OpenGL ES, another way to draw the game for a phone or device whose Vulkan driver gives trouble. It needs OpenGL ES 3.2, or OpenGL ES 3.1 with the additions the game needs, and the choice only shows on a device that has them; the game never picks it by itself. On Android, changing it restarts the game, which then asks whether to keep it. The first start with it takes a while to prepare the graphics, and later starts reuse them. It has been tried on one phone, a Pixel 4 XL, where it runs slower than Vulkan, and not yet on phones with Mali or PowerVR graphics or on a Linux device.

## Fixed

- Android save states made with v0.12.2 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- On OpenGL, the game now keeps its prepared shaders between runs itself, so a slow first start is not repeated on computers whose graphics driver does not keep them.
- In English, Photo mode and Save states on the pause menu now have the same light outline as Options, Back and End Game, instead of a heavier dark one.
