## New

- A new start-up screen: the game's title letters and one thin bar that fills once for the whole start. The letters come from your disc; the plain word ICO shows until a disc has been set up.
- The "heal" track plays softly on the start-up screen. The speaker at the top right turns it off or on: tap or click it, press any controller button, or press M. The game remembers your choice, and Options > Audio > Music while the game prepares changes it too.
- Button pictures for the Wii Classic Controller Pro, by MesaBlack, in Options > Controls > Button pictures. Pick it by hand; the game cannot tell it from the Wii Classic Controller.
- A new look for the pause menu's statistics: no dark box, the menu's own lettering, names dim and values bright.
- The frame rate counter (Options > Display) has the menus' dark outline, so it stays readable over light parts of the picture.
- Chromebooks: the Linux version runs in ChromeOS's Linux environment (guide: docs/CHROMEOS.md). Not yet tried on a Chromebook, and its speed there has not been measured.
- Linux: the game runs on older systems: Debian 12, Ubuntu 22.04 or newer (before: Debian 13, Ubuntu 24.04). Not yet tried on those older systems.
- Linux: when neither Vulkan nor OpenGL can start, Automatic goes on with OpenGL ES by itself, so a system that offers only OpenGL ES (some ARM handhelds, some virtual machines) gets a picture without editing a settings file. The log says why each one before it did not start.
- Options > Graphics > Graphics API shows which one Automatic ended up with when it is not Vulkan, for example "Automatic (OpenGL)".

## Fixed

- OpenGL and OpenGL ES: the first start after updating the game no longer prepares all of its graphics again. Measured on a Pixel 4 XL with OpenGL ES: 126 seconds before, 12 now, and 6 for later starts.
- The game starts faster after its first start on a device: the graphics checks made at start are remembered until the game, the graphics driver or the settings they depend on change.
- The start-up screen no longer freezes just before the game appears, and its bar keeps moving through the whole start.
- OpenGL ES on a Pixel 4 XL: a fault in that phone's graphics driver is worked around, and the faster drawing it had switched off runs again. From New Game to the first room the game averages 41 pictures a second where it averaged 39 (Enhanced preset, Motion blur and Screen softening off). Other phones have not been tried.
- A little faster in shadowed scenes on phones: measured on a Pixel 4 XL with Vulkan, the lamp-lit opening's picture takes 50.8 ms where it took 53.5.
- The first start's words on a phone are shorter and in white menu lettering.
- The touch screen buttons keep the game's button pictures during loads and from the moment the game starts, instead of the buttons' names. The names still show on the first start after installing or updating, until the title, and with a texture pack that replaces those pictures.
- The Wii Classic Controller pictures show its L and R as pressed triggers (pictures by MesaBlack).
- The Dreamcast pictures show its shoulder buttons as C, Z, L and R, and its D button on Select (pictures by MesaBlack).
- The Ouya pictures show its shoulder buttons, triggers and stick presses as the Xbox controller's (pictures by MesaBlack).
- Android save states made with v0.12.4 resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- OpenGL: the game starts on graphics drivers that offer OpenGL 4.3 with fewer of its additions, as a Chromebook's Linux environment can, instead of refusing to start; and when a driver lacks something the game needs, the message names it.
- Linux: the game now starts on desktops that tell programs to use Wayland; before, it stopped with "Could not open the game window". It can run as a Wayland program there, and when the window system that was asked for cannot be opened it tries the other one. With nothing asked for, it uses X11 as before, or Wayland when there is no X11. If your system asks for Wayland first and X11 second, the game now takes Wayland where it took X11 before; the troubleshooting guide says how to keep X11.
