## New

- Button pictures for more controllers, drawn by MesaBlack: GameCube, a single Joy-Con held sideways, Ouya, Dreamcast, the first Xbox, PSP/Vita and the Wii Remote with a Nunchuk (Options > Controls > Button pictures); Auto picks them for a GameCube controller and a single Joy-Con, and the Wii Classic Controller now shows Zl and Zr as on the controller.
- The depth fog now lets the graphics chip skip the parts of the picture where the scenery is in front of the fog instead of working them out and throwing them away, with the same picture. It checks itself when the game starts and turns this off if anything looks wrong, and it stays off for a start that follows one that lost its graphics.

## Fixed

- Android save states made with v0.12.3 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- OpenGL and OpenGL ES: the glow around lamps and lights is now drawn by the same lighter shader Vulkan uses, with the same picture (on the Pixel 4 XL the old one was among the slowest draws of the lamp-lit opening).
- OpenGL ES: an attempted fix for scenes held at exactly 30 frames a second on phones whose graphics chip had time for more (the Pixel 4 XL's first room): the in-between pictures are no longer held back by a timing estimate that had run far ahead of the clock.
- OpenGL ES: an attempted fix for phones showing fewer frames a second than their graphics chip has time for (the Pixel 4 XL's first room showed about 37): the wait while a finished picture is handed to the screen no longer holds back the pictures after it, since the timing already allows for that wait.
- OpenGL and OpenGL ES: the shadows are now drawn by the same lighter shaders Vulkan uses, with the same picture; each checks itself when the game starts and steps aside if anything looks wrong (on the Pixel 4 XL the lamp-lit opening went from about 22 to about 28 frames a second, the first room from about 34 to about 38).
- OpenGL ES: an attempted fix for a brief stall about once a second in fogged rooms on phones whose driver cannot read the depth directly (on the Pixel 4 XL each took 24 to 95 milliseconds of the game's drawing): the check behind it is now done by the graphics chip without waiting for it.
