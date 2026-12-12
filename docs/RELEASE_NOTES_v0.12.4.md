## New

- Button pictures for more controllers, by MesaBlack: GameCube, a single Joy-Con held sideways, Ouya, Dreamcast, the first Xbox, PSP/Vita and the Wii Remote with a Nunchuk, in Options > Controls > Button pictures. Auto picks the GameCube pictures for a GameCube controller and the sideways Joy-Con pictures for a single Joy-Con; a button a set has no picture for shows the PlayStation one.
- The depth fog now skips the parts of the picture where the scenery stands in front of it, instead of working them out and throwing them away, with the same picture. It checks itself when the game starts and stays off if anything looks wrong or after a graphics problem.

## Fixed

- Faster with OpenGL ES: more pictures a second where the graphics chip has time for them, and no more brief pause about once a second in fogged rooms on some phones. Measured on one phone, a Pixel 4 XL at the Enhanced preset with Motion blur and Screen softening off, pictures a second before and after: the lamp-lit opening 20 to 29, the cutscenes 21-31 to 34-42, the first room 30 to 45 and the pause menu 30 to 57. Vulkan is still faster on that phone.
- OpenGL and OpenGL ES: the glow around lamps and lights and the shadows are drawn by the same lighter shaders Vulkan uses, with the same picture; each checks itself when the game starts and steps aside if anything looks wrong.
- The Wii Classic Controller pictures now show Zl and Zr as they are written on the controller.
- Android save states made with v0.12.3 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
