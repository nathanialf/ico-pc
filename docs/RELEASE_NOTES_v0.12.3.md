## New

- The pause menu has an Achievements row.
- Save state, Load state, the Save states page and the Achievements page can be given a key or a controller button in Options > Controls > Remap controls. F5, F9 and F6 still do what they did; the Achievements page starts with none.
- With Options > Controls > Trigger stages On, a button you put on a trigger's full pull shows MesaBlack's pressed-L or pressed-R picture in the game's button prompts and in photo mode.

## Fixed

- Android save states made with v0.12.2 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- On OpenGL, the game now keeps its prepared shaders between runs itself, so a slow first start is not repeated on computers whose graphics driver does not keep them.
- On OpenGL ES, phones with Qualcomm, Arm or Imagination graphics now use the drawing settings made for phone graphics, as they do on Vulkan.
- On OpenGL ES, the loading screen names OpenGL ES.
- On OpenGL ES, the first start no longer prepares two groups of shaders at the same time, which made it slower on a Pixel 4 XL.
- In English, Photo mode, Save states and Achievements on the pause menu now have the same light outline as Options, Back and End Game, instead of a heavier dark one.
