# Options

[Back to the front page](../README.md)

## Open the Options menu

There are two ways in, and both open the same menu:

- On the title screen, choose **Options**.
- During play, press Start and choose **Options**.

Up and Down move between rows. Left and Right change a value. On the
slider rows, holding Left or Right keeps changing the value: Brightness,
Gamma, Picture brightness, Contrast, Saturation, CRT strength, Sharpness
(upscaling), Motion blur strength, Volume, Music volume, Effects volume,
Voice volume, Time to rescue Yorda, Mouse sensitivity and Mouse camera speed. Cross opens
a page or confirms. Triangle goes back, and so does Circle (see **Circle
goes back** under [Controls](#controls)). On the Japanese, Korean and Asian
discs it is the other way round, as on those PS2 releases: Circle opens a
page or confirms, and Cross goes back. Triangle still goes back in Options too
([more](CONTROLS.md#the-japanese-korean-and-asian-discs)).

A page with more rows than fit on the screen shows ten at a time and
scrolls as you move: Down on the last row you can see brings in the next
one, and Up on the first brings back the one above. Back always stays at
the bottom. A small grey arrow at the right edge, ▲ at the top or ▼ at the
bottom, shows there are more rows that way. Clicking or tapping an arrow
moves the cursor up or down a row, the same as the Up and Down buttons, and
the mouse wheel moves one row a notch.

In a released download, the version of the game is shown in small grey
letters in the top-right corner of the Options menu's first page. Say
which version you have when you report a problem.

Every change happens at once, and the game remembers it the next time you
play. A few rows only show up in one of the two places. This page says
which.

Some rows are the PS2's own settings, the ones the original Options screen
had. They only show up when you open Options from the pause menu, and they
are kept in your save, as on the PS2:

- Brightness (on the Picture page; Square puts back the normal value, 7)
- Button configuration and Vibration (on the Controls page)
- Film effect and Players (on the Gameplay page, once you have finished
  the game; Film effect is not on the North American disc, the August 2001
  preview or the June 2001 demo, whose game has no film looks)

Hold type, on the Controls page, is the one PS2 setting that shows from the
title screen as well, and on every disc. It is kept in the settings file, not
in your save, so it stays as you set it whatever save you load.

## Display

The window, the picture's size and shape, and the speed.

- **Preset** is a shortcut for four rows: Resolution, Aspect ratio,
  Texture filtering and Full-height picture. **Original** sets them back to
  the PS2 picture. **Enhanced** makes the picture as sharp as your
  window, fits it to the window's shape, smooths the textures and shows
  the full-height picture. Once you change one of those four rows yourself,
  it says **Custom**. Two of those four rows, Full-height picture and
  Texture filtering, are on the Picture page. The shortcut also sets Full
  pixel (Picture page): Enhanced turns it on, Original turns it off. It
  also sets Glow between frames (Effects page): Enhanced makes it Smooth,
  Original makes it Original, and changing that row yourself makes the
  Preset say **Custom**.
- **Resolution** is how sharp the picture is: 1x is the PS2's, up to 16x,
  or the size of your window. The reflections in water and the picture
  seen through the Queen's barrier are drawn as sharp as the rest. Very
  high values need a lot of graphics memory; when your graphics card cannot hold the picture, the game lowers
  it on its own and the row shows both, for example **16x (8x)**. **Auto**
  starts at the size of your window and steps down (3x, then 2x, then 1x)
  when your computer or phone cannot draw the pictures in time. It never
  steps back up while the game runs; the row then reads, for example,
  **Auto (2x)**. The Enhanced preset uses the window's size on every device; Auto is a choice you make here, never the preset's. It
  stays at 1x while the CRT filter is on: the filter draws the PS2's own
  picture dots with dark lines between them, and over a sharper picture it
  would look like a fine mesh.
  [Why](FAQ.md#why-does-the-crt-filter-switch-the-picture-back-to-the-original-resolution).
  The menus' lettering follows it too: from 2x up to 4x it is drawn that
  much finer, so it stays crisp, in the same style. Above 1x, the game's
  glow and blur effects keep the PS2's size and are spread over the finer
  picture the way the console spreads them, and its shadow and fog effects
  are drawn to suit the finer picture, so none of them shows a grid; at 1x
  they are the PS2's exactly. Above 1x the game also fills in the hairline
  gaps where pieces of the world meet, which the finer picture would
  otherwise show as rows of dots in the colour of the room's mist along
  the edges of walls and floors; at 1x they are as small as on the PS2.
  On phones, tablets, Macs and other machines with a phone-style graphics
  chip the gaps are not filled in yet, until we have measured what it
  costs there.
  For the cleanest edges where pieces of the world meet, pick a whole
  number (2x, 3x, 4x and so on): at the size of your window, which is
  usually not a whole number, the edges are placed a little less exactly.
- **Aspect ratio** is the picture's shape: 4:3 (the PS2's), 16:10, 16:9,
  21:9, 32:9 or 48:9. **Auto** follows the shape of your window or screen,
  up to 60:9.
  The game draws the extra width itself (nothing is stretched), so on a wider
  picture you see more of the world to the sides, and it looks the way the
  original did. Menus, subtitles and movies stay in a 4:3 box in the middle.
- **Window mode** is **Fullscreen**, **Borderless** or **Windowed**.
  Fullscreen takes the whole screen. Borderless is a window without a
  frame that fills the screen; other programs can draw over it or scale
  it, so pick it for Lossless Scaling and overlays. Windowed is a normal
  window. None of them changes your screen's resolution. Alt+Enter
  switches between Windowed and the other mode you used last. In Game
  Mode, the Steam Deck shows every game on the whole screen, whatever this
  row says. On a handheld whose system has no desktop the game always takes
  the whole screen, and this row shows Fullscreen and cannot be changed.
  This row is not on phones and tablets.
- **Vertical sync** stops the picture from tearing. With it off, the
  picture can tear if your screen allows it. With it on, **Video mode** at
  60 Hz (the normal choice) and **Frame rate** at 60 on a 60 Hz screen or
  120 on a 120 Hz screen, the game takes its steps in time with the screen,
  so every picture is shown for the same length of time. The exception is
  OpenGL where the game runs through Wayland, as on Chromebooks: the game
  then keeps the screen's rate by its own clock, so now and then a picture
  can be shown twice and the next one left out. With Video mode at
  50 Hz, none of the Frame rate row's limits do this. On Windows the game
  measures how fast the screen really refreshes and follows that, rather
  than the number Windows reports. With
  Direct3D 12 (see [Choosing the renderer](#choosing-the-renderer))
  and Vertical sync on, the game waits until the screen is ready for a new
  picture before it draws one, so the picture you see is as fresh as it
  can be.
- **Frame rate** is Original (as on the PS2), Uncapped, or a fixed limit of
  60, 120, 144 or 240 frames a second. On a computer it starts at Uncapped.
  With Vertical sync on, Uncapped follows your screen: one new picture each
  time the screen shows one. If your screen says it refreshes fewer than
  sixty times a second, Vulkan usually still draws sixty a second (it
  depends on your graphics driver), and so does OpenGL where the game runs
  through Wayland, as on Chromebooks; Direct3D 12 always draws one picture for
  each refresh. With Vertical sync off, Uncapped draws as fast as your
  computer can (a picture between the game's own frames is left out only
  when it would make the game itself run late). A limit equal to your screen's refresh rate (60 on a 60 Hz
  screen, 120 on a 120 Hz screen) follows the screen, so motion stays
  smooth (with OpenGL through Wayland it keeps the screen's rate without
  following the screen itself, see Vertical sync above). On a 144 Hz or 240 Hz screen the 144 or 240 limit counts as equal
  to it, even when the system reports 143 or 239. On phones and tablets it
  starts at 60. On phones whose screen changes its refresh rate by itself,
  a number asks the screen to hold that rate, and Uncapped now asks the
  screen for its highest rate (Android 12 and later; the phone can say no).
  Original asks for nothing and lets the phone choose
  ([Android](ANDROID.md#a-fixed-refresh-rate-for-a-frame-rate-you-set)).
  If motion ever looks uneven, check that this limit matches
  your screen's refresh rate (see your system's display settings). If a
  faint trailing image stays while you move, try another limit, or on
  Windows the Direct3D 12 renderer ([Choosing the renderer](#choosing-the-renderer)).
  Original: the disc's own rate; when the graphics card cannot draw a
  picture in time, pictures are dropped and the game keeps its pace.
- **Frame rate counter** is Off or On, and starts Off. On shows how many
  pictures the game is putting on the screen each second, as a small
  number such as "60 fps" in the top-left corner of the screen (inside a phone's rounded corner or notch). It is
  drawn over the picture at your screen's own sharpness, so the CRT filter
  does not touch it. With the touch controls showing, the number moves to
  the first place along the top edge that none of your visible controls
  covers (with the normal layout, between the D-pad and Select), so
  nothing covers it; controls you set to Hidden or Off do not count, and
  when the controls fade away the number goes back to the corner. It updates once a second and shows nothing until the
  first second has passed. Time the game spends away from the screen (the
  app in the background, a picture saved for a bug report, the screen
  turned) is not counted: the number keeps its last value until a whole
  second of play has passed again. A short freeze during play does lower
  it, as it should.
- **Video mode** is PAL 50 Hz or 60 Hz. The normal choice is 60 Hz. This
  row is only on the title screen's Options, and only with the European
  disc: the other six discs always run at 60 Hz, as they did on the
  PS2.

## Picture

This page is in the Options menu, right under Display.

How the picture is drawn and finished: smoothing, the picture's size and sharpness, brightness and colours, the CRT filter and the packs.

- **Anti-aliasing** smooths jagged edges. The choices go in this order:
  **Off**, **MSAA 2x**, **MSAA 4x**, **MSAA 8x**, **2x supersampling** and
  **4x supersampling**. Off draws the picture as it is. MSAA smooths the
  edges of shapes and is lighter to run; a choice your graphics card cannot
  do is skipped when you step through the row. Supersampling draws the
  picture at a larger size and shrinks it back, which smooths everything
  (including the insides of textures) but needs more from your graphics
  card. MSAA smooths the world as it is drawn before the shadows and the
  mist; the mist, the glow and everything drawn after them are not smoothed
  by it (supersampling smooths those too). A gap thinner than half a pixel
  between two pieces of the world does not show as a line of mist with
  MSAA; a wider gap does, as in the original.
  While the Preset is **Original**, this row stays at **Off** and cannot be
  changed. Pick **Enhanced**, or change one of the Preset's rows, to use
  it. The row shows your saved choice. When the game is not using it,
  because your graphics card cannot do it, or cannot do it with the fog
  effect, it says **(off: not available)** after the name and the picture
  is drawn without it.
- **Downsampling** is **Off** or **To original size**. To original size
  draws the picture at the **Resolution** on the Display page, then shrinks it to the
  game's own size before showing it, so each screen pixel is an average of
  the larger picture. The picture then looks like the game's own, smoothed
  by the extra detail. It needs a Resolution of 2x or more (higher draws
  more); nothing changes with the CRT filter, at **Window**, or when the
  Resolution is 1x. It works with either Preset and with Anti-aliasing:
  supersampling is then counted against the game's own size.
- **Upscaling** is **Off**, **FSR 1.0** or **FSR 3.1**. FSR 1.0 (AMD's open upscaler)
  makes the picture sharper when it is drawn smaller than your screen, as
  at Resolution 1x or after Downsampling: edges are traced and kept crisp
  instead of being stretched soft. It works on every computer and phone.
  Nothing changes with the CRT filter, at **Window**, or when the picture
  is already as large as your screen. Off shows the picture as the
  original game did.
  **FSR 3.1** is AMD's newer upscaler, which draws the picture smaller than
  your screen and builds it back up from several pictures in a row. It
  is offered on Windows and Linux computers that run the game with the
  Vulkan renderer, on a graphics card with Vulkan 1.2 or newer (not with
  the Direct3D or OpenGL renderers, on Macs or on phones); when the row is
  saved as FSR 3.1 on a computer that cannot run it, it says
  **(off: not available)** after the name (the log says why),
  the picture is drawn as with Off, and your choice stays in the settings
  file. FSR 3.1 is off with the CRT filter and while **Downsampling** is
  on (one or the other), and at the Original Preset (1x) only Native AA
  applies. While it runs, Anti-aliasing is off, and says
  **(off: FSR 3.1)** after the name. The game's own text, save tiles,
  subtitles, fades, film grain and cinematic bars are drawn over the
  finished picture at your screen's size, not through the upscaler, so
  they stay sharp, and an area change fades to black cleanly. Because it
  builds each picture from the ones before, sparks and smoke can leave a
  faint trail while they move. If the log says "the vertex pre-pass is off", every moving thing trails, not only those (a
  developer setting or a graphics card problem turned that pass off). It
  uses some of the graphics card's memory (tens of megabytes, more at
  large window sizes).
- **Upscaling quality** (shown while Upscaling is FSR 3.1) is how much
  smaller than your screen the picture is drawn: **Native AA** (the picture
  is drawn at your screen's size and only smoothed, the default), **Quality**
  (1.5 times smaller), **Balanced** (1.7 times) or **Performance** (2 times
  smaller). The game never draws below its own 1x size, so on a small
  window the picture can be drawn at a little more than the ratio says.
- **Sharpness** (shown while Upscaling is FSR 1.0 or FSR 3.1) is how much
  FSR sharpens, from 0 to 100 in steps of 10; 80 is the default. Lower it
  if edges look too hard. With FSR 1.0, when the picture is stretched more
  than twice its size, it is sharpened a little less on its own.
- **Full-height picture** shows every line of the picture. The PS2 showed
  half of them, which looks a little softer.
- **Texture filtering** is how smooth the textures look up close: Original
  (as on the PS2), Trilinear (smooth) or Anisotropic (smooth, and sharper
  on surfaces seen at an angle).
- **Full pixel (exact screen pixels)** makes the picture out of your
  screen's own pixels: each pixel of the game's picture is one pixel on your
  screen, so nothing is rounded, cropped or stretched, and the strip the PS2
  hid under its thin black border is shown too. The two outermost columns
  of dots at each side, which the PS2 never showed and the game does not
  always draw, show the picture next to them instead of what the game left
  there. With this row off on a wide screen those columns are hidden or
  under the black border, and the picture next to them is copied into them
  the same way before the game makes its glow from the picture, so the
  glow does not spread what the game left there. On a 4:3 screen with this
  row off they stay as the PS2 had them. The picture is exactly as
  wide as the window shows it, at every size and shape of window. It needs
  Resolution set to the size of your window (the Enhanced Preset picks it).
  With Original, a fixed Resolution (1x to 16x), the CRT filter or
  supersampling, this row only opens up the thin black border. Picking the
  Enhanced Preset turns it on, and you can turn it on or off here at any
  time. Off shows the same picture, the same size and just as sharp, with
  the PS2's thin black border laid over its edges as the PS2 did: a few
  dots at the sides and a little more at the top and bottom. Nothing is
  shrunk or moved; the border only covers the edge. With Video mode at
  50 Hz the border at the top and bottom is a little taller. With Aspect
  ratio at 4:3, or at a shape the game's picture fills exactly (such as
  48:9), Off is the PS2's own picture and border, exactly as before.
- **Brightness** sets how bright the picture is. Holding Left or Right
  keeps changing it. Square puts back the normal value, 7.
- **CRT filter** makes the picture look like an old tube television. Off
  turns it off; the other choices are the styles Scanlines, Consumer TV,
  Trinitron, PVM and Shadow mask. **CRT strength** is how strong it is. It
  always draws at the PS2's original resolution, on purpose (the dark
  lines would look like a fine mesh on a sharper picture). Texture packs
  still show through it. To adjust a style's details, see
  [the lines you can change in a file](#settings-you-can-only-change-in-a-file).
- **Gamma**, **Picture brightness**, **Contrast** and **Saturation** change
  the colours of the game's picture, from 1 to 100. 50 is the picture as the
  game draws it, and it is what each row starts at. They work the way the
  same four settings do in PCSX2: Gamma makes the middle tones lighter or
  darker, Picture brightness lightens or darkens everything, Contrast
  pulls the light and dark tones apart or together, and Saturation changes
  how strong the colours are (1 is almost black and white). Left or Right
  changes a row by 1, and holding it keeps changing the row; L1 or R1
  changes it by 10. Square puts the row back to 50. They apply with
  every Preset and with the CRT filter, which gets the same colours. With
  the Enhanced preset, the menu text and subtitles, which are drawn sharp
  on top of the picture, keep their own colours. The films are not
  changed. Picture brightness is not the game's own **Brightness** row
  above.
- **Texture pack** turns an installed texture pack On or Off. It says
  **None installed** when there is none. [About texture packs](TEXTURE_PACKS.md).
- **Model pack** turns an installed model pack On or Off. It says **None
  installed** when there is none. This row is only on the title screen's
  Options. [About model packs](MODEL_PACKS.md).

Changes you make here show in photo mode at once.

## Effects

This page is in the Options menu, right under Picture.

The game's own picture effects.

The game's own effects are each On or Off (Motion blur is Off, Original
or Smooth, and Glow between frames is Original or Smooth). All On, with
Motion blur and Glow between frames at Original, is the picture the PS2
gives you, and that is how the game starts, with Motion blur strength at
100 %. The Preset does not change these rows, except Glow between frames.

- **Glow:** the soft glow around bright light, and the flare of the sun.
  It is drawn at the PlayStation 2's size at every Resolution and spread
  over the picture the way the console spreads it: as soft as on the PS2,
  and light on the graphics card. Off, nothing shines past its own edges,
  but a bright sky or window stays as bright as it is meant to be. The
  sun's disc is part of the glow, so with Glow off no sun is drawn.
- **Glow between frames:** matters when Frame rate is above Original, with
  Glow on; otherwise the row is greyed out. The game makes its glow once
  for each of its own frames. **Original** keeps that glow for the frames
  shown between them, which costs the graphics card nothing. **Smooth**
  makes the glow again for every frame shown, so it follows a fast camera
  turn; it costs more of the graphics card's time. The Enhanced Preset
  sets it to Smooth.
- **Depth of field:** the blur on things far away.
- **Screen softening:** a slight blur over the whole picture that smooths
  jagged edges.
- **Motion blur:** the trail that moving things leave behind. Off, Original
  or Smooth. Original is the PS2's trail: it moves on once for each of the
  game's own frames, so when the game shows more frames than it makes (any
  Frame rate above Original) the trail stands still for a moment while the
  picture in front of it moves. Smooth moves the trail on with every frame
  you see, so it follows the picture smoothly; the trail is as long as
  Original's. Smooth costs a little more of the graphics card's time and
  memory, which you may notice on a phone. At Frame rate Original the two
  look nearly the same. Original is how the game starts.
- **Motion blur strength:** shown while Motion blur is Original or Smooth,
  from 10 % to 100 % in steps of 10. Lower values make the trail fade
  faster, so a moving camera leaves a shorter, fainter trail; 100 % is the
  PS2's own trail, and how the game starts. It changes only how long the
  trail lasts, not how far it spreads, and works the same with Original and
  Smooth.
- **Fog:** the haze that hides the distance.
- **Cinematic bars:** the black bars at the top and bottom of the picture
  during cutscenes. With them Off you see the whole picture, and the
  subtitles are not dimmed.

Changes you make here show in photo mode at once.

## Graphics

This page is in the Options menu, under Effects. It only shows when your copy of the game can
draw in more than one way, or your computer has more than one graphics card the game can use; if
there is nothing to pick, the page is not shown. It also shows, with the row **Why is the game
slow?**, whenever the processor is drawing the game instead of a graphics chip.

- **Graphics API** picks what the game draws with: Automatic, Vulkan, OpenGL, OpenGL ES,
  Direct3D 12 or Direct3D 11, the ones your download has. OpenGL ES (Android and Linux) is
  listed only on a device that can run it. Automatic picks it only on Linux, and only when
  neither Vulkan nor OpenGL starts. Without Apply the
  choice is used from the next start. What each one is, what Automatic does and how to undo a
  choice that does not start: [Choosing the renderer](#choosing-the-renderer). The row only shows
  when your download can draw in more than one way; on a phone that means when OpenGL ES can run
  there, so on many phones the Graphics page is not shown at all.
- **Graphics card** picks which graphics card draws the game: Automatic, or the name of one of
  your cards. It only shows when the computer has two or more cards the game can use, as many
  laptops do (a fast card and a power-saving one built into the processor). Automatic always
  picks the same card: the fast one when there is one. Without Apply the choice is used from the
  next start. More, and why the Windows graphics setting for each app does not change it:
  [Choosing the graphics card](#choosing-the-graphics-card).
- **Why is the game slow?** is only there while the processor draws every picture because no
  graphics chip is in use (the Graphics API row then shows **(processor)** too). The game says so
  in a box when it starts, with the cause it found and what to do; this row shows that box again,
  for about 20 seconds, as often as you like. Choose it with Cross, Enter, a click or a tap. On a
  Chromebook the box holds every step to take, and says whether this start tried the graphics
  chip; why those steps are needed is explained in
  [Playing on a Chromebook](CHROMEOS.md#graphics). When the graphics chip does draw on a
  Chromebook, the line under Graphics API says so.
- **Apply** shows under them when a choice is not what the game draws with now. Automatic
  counts as what it picked this time: for Graphics API, Vulkan, or the one the game moved on to
  when Vulkan did not start, and for Graphics card, the card Automatic picks; Apply is not
  offered for Automatic then. It switches at once, without leaving
  the game or losing your place, and the window stays on the same screen. The picture stops for
  a moment, and longer the first time a choice is used while the graphics are prepared. The glow
  and the motion blur trail start again, as after the game comes back from the background.
- **On Android**, switching between Vulkan and OpenGL ES restarts the game instead: Android lets
  the game make its window only once. From the title the game simply starts again on the new
  choice and opens this page. During play (from the pause menu's Options) it first saves the
  moment you are at, then starts again, loads that moment and opens this page; that save is its
  own and does not use one of your four save state slots. Where the moment cannot be saved (during
  a movie, while the disc is busy, or with Permadeath) a message says to change it from the title
  screen instead. Switching during play has not yet been tried on a phone.
- After Apply the page asks **Keep these settings? Reverting in 10 s**, counting down, with
  **Keep** and **Revert**. Keep saves the choice. Revert, the Back button, or waiting until the
  count reaches 0 switch back to what the game drew with before and put the row back as it was;
  nothing is saved. If you cannot see the picture after Apply, wait 10 seconds. When the switch
  itself took more than 10 seconds (a slow computer can take minutes preparing OpenGL the first
  time), the page instead asks **Keep these settings? Press any button to start the 10 s
  countdown**: nothing switches back until you press a button, so a long wait is not lost while
  you are away; if you cannot see the picture, press any button and wait 10 seconds. Until you choose
  Keep the choice is not saved by anything else either: closing the game during the count keeps
  the old one for the next start, and if the graphics stop working during the count, the game
  does not start itself again on the new choice; your next start uses the old one.
- If the choice does not start, the game goes back at once to what it drew with (the same
  renderer on the same graphics card) and a message says so. The row goes back as it was, as with Revert, so the next start uses one that works;
  you can pick another one and try again.
- In the rare case that neither the choice nor the one before it starts again, a message says
  so and the game closes without saving; the next start uses the one before.

Apply is not offered while a movie plays, in photo mode, in the model viewer or while you
change the touch controls' layout. Direct3D 11 has not been tried on any computer yet (see
[Choosing the renderer](#choosing-the-renderer)); trying it with Apply is the safe way, since the
game comes back by itself if it does not work and nothing is saved until you choose Keep.

## Graphics driver

This page is in the Options menu, under Effects. It only exists on Android
phones and tablets with an Adreno graphics chip (most Qualcomm Snapdragon
phones); on other phones it is not shown. It lets you try a different
graphics driver instead of the one that came with the phone.
[How to get one and add it](ANDROID.md#using-a-different-graphics-driver).

- **Driver** picks the driver for the next start. **Built-in** is the
  phone's own driver, so choose it to go back to that one. Every driver you
  added is listed after it. If the driver you chose does not start, the
  game tells you, goes back to **Built-in**, and the note at the bottom of
  this page says so.
- **Add a driver** opens the file picker so you can choose a driver's zip
  file. The game says when the driver is in, or why it could not be: the
  file is not a driver package, there is not enough space, the file picker
  could not be opened, no app on the phone can choose a file, or the chosen
  file could not be read.
- **Add from the drivers folder** adds a zip you copied into the `drivers`
  folder in the game's folder, for when the file picker does not work. It
  only shows while the folder holds a zip; Left and Right choose between
  zips, and the game deletes the zip once the driver is in.
- **Remove this driver** deletes the driver you have chosen. It only shows
  while one of your own drivers is chosen.

A change takes effect the next time you start the game.

## Audio

- **Volume, Music volume and Effects volume** set how loud everything is.
- **Voice volume** sets how loud Ico's and Yorda's voices are: Ico's calls
  to Yorda, the breathing, cries and effort sounds of both, and Yorda's voice
  when she points the way (the North American disc and the 2001 previews have
  no such voice).
  - These sounds followed Effects volume before this row existed. If your
    settings come from a version of the game without Voice volume, Voice
    volume follows your Effects volume until you change Voice volume
    itself; a new install starts it at 100 %.
  - The speech in cutscenes is part of the scene's music on the disc, so it
    changes with Music volume and cannot have its own setting. The pre-made
    movies keep their voices and music together in one sound, which only the
    main Volume changes.
  - Other characters' cries, such as the Queen's, change with Effects volume.
  - A save state loaded in a version of the game without Voice volume plays
    these sounds at that version's Effects volume.
- **Sound output** is Auto, Stereo or Mono. Auto is the normal choice: it
  follows the sound setting of your memory card, as the PS2 did, and the row
  shows which one is in use, for example **Auto (Stereo)**. Stereo and Mono
  override the card for the game, but they do not change what Auto shows or
  what the game saves to the memory card: that stays the card's own setting,
  which you change on the game's own Options screen.
- **Output device** picks the speakers or headphones to use. The default is
  your system's choice.
- **Music while the game prepares** plays the game's "heal" track
  on the start-up screen, the one with the title letters and the bar,
  while the game gets ready to start. It is On at
  first. You can also turn it off or on from that screen: tap or click
  the speaker at the top right, or press a button on a controller or the
  M key. The music plays once the game knows your disc, so not on the very
  first start before the disc image is copied, and it fades out just before
  the game starts. It also plays while the game changes its graphics (after
  you pick a new Graphics API or graphics card on a computer); the game's own
  sound pauses for that moment and comes back after. A change that takes
  less than a second stays silent.
  When the bar is full, the low gong you hear on the save screen plays
  once, at the end of the start-up screen and at the end of a change of
  graphics. Turning the music off silences the gong too.
  The music and its gong are as loud as the game: they follow **Volume**
  and **Music volume** at the top of this page, as the rest of the game's
  music does, and have no volume of their own. To make them quieter or
  louder, change those two.

## Controls

- **Remap controls** lets you change which button or key does what. It
  has a Keyboard column (which includes the mouse buttons) and a Gamepad
  column. Extra buttons that some controllers have (such as a share,
  capture or microphone button, or the click at the bottom of a GameCube
  controller's triggers) can be given an action too, and show as
  **Extra 1** to **Extra 6**. Cross changes the one you are on, Square clears it, and the
  **Reset to defaults** row puts everything back. Giving a button to
  another action swaps the two. In the menus the gamepad's face buttons and
  d-pad always go by position. On the discs that have hints (not the North
  American disc or the two 2001 previews) the last action is **Ask Yorda for a
  hint**. It has no button or key until you give it one. Press it while a
  hint is waiting in a room and Yorda gives it at once, instead of after her
  usual wait. It does nothing in a room with no hint waiting, or with No hints
  on. With **Keyboard for player 2** on (below), the page starts with a
  **Player** row: press Left or Right on it to switch between Ico's controls
  and Yorda's keys.
  Under the heading **Shortcuts**, before the hint row, are six actions of
  their own: **Save state** (F5 at first: saves to slot 1 in the pause menu),
  **Quick save** (F7: saves to slot 1 during play too), **Load state**
  (F9: loads slot 1; pressed again right after a load it takes you back), **Save states page** (F6: opens
  the [Save states](#save-states) page), **Achievements page** (no key at
  first: opens the [Achievements](#achievements) page) and **Fast forward** (F8:
  switches [Game speed](#gameplay) on and off). Give one any key, a
  mouse button or a controller button; none of them is on a controller at
  first. Save state works in the pause menu only and Fast forward in play only; the others work in both; [Save
  states](#the-save-state-quick-save-and-load-state-shortcuts) has what the first
  three do. A face button or a d-pad direction given to a
  shortcut works during play only, because in the menus it keeps its usual
  job. So give a face button Quick save, not Save state, which saves only in the
  pause menu. Load state on a face button loads during play, but it cannot take
  you back after a load, which is done on the pause menu: for that give Load
  state a key, a shoulder button, a stick click or another button. Nothing happens while this page waits for a press. Giving a shortcut's key to
  another action leaves the shortcut without one instead of swapping. Only
  the first player's controller uses them. **Reset to defaults** puts F5, F7,
  F9, F6 and F8 back.
- **Button configuration** opens the game's own screen for choosing which
  button does what. It applies on top of Remap controls. Pause menu only.
- **Vibration** is On or Off, as the game's own setting. Pause menu only.
- **Light bar** is On or Off. It shows only while a controller with a light
  the game can colour is connected, such as a PlayStation 4 or PlayStation 5
  controller, on the title screen and in the pause menu. On, the light
  follows the game: a soft white while Yorda is with Ico, bright white while
  he holds her hand, a dim amber while she is away from him, a slow red pulse
  while she is carried off, a red flash when Ico is hit, a white swell when
  you save on a couch, a flickering blue-white while the idols open a door,
  and it fades out at a game over. Off, the game stops changing the light: it
  keeps the last colour the game gave it until the controller is connected
  again, when a PlayStation 5 controller shows its usual player colour. If
  the row is missing with such a controller, see
  [the controller's light](TROUBLESHOOTING.md#the-controllers-light-does-not-change).
- **Button pictures** chooses whose button pictures the game shows: in the
  menus, in the game's own prompts (such as saving), on the Button
  configuration screen, in photo mode and on the touch screen buttons.
  **Auto** shows the buttons of the controller you used last: an Xbox
  controller (or a Steam Controller) gets Xbox pictures, a Nintendo Switch
  Pro Controller or a pair of Joy-Cons gets Nintendo pictures, a GameCube
  controller gets GameCube pictures, a single Joy-Con held sideways gets
  Sideways Joy-Con pictures, a PlayStation 4 or 5 controller gets
  PlayStation 4 / 5 pictures, a Stadia controller gets Stadia pictures, an
  Amazon Luna controller gets Amazon Luna pictures, an NVIDIA SHIELD
  controller gets NVIDIA SHIELD pictures, and any other
  controller, the keyboard, the mouse and the touch screen get the
  PlayStation ones. The row shows which
  Auto picked, for example **Auto (Xbox)**. You can also pick one yourself:
  **PlayStation**, **Xbox**, **Nintendo** (Switch, Wii U), **Wii Classic
  Controller**, **GameCube**, **Sideways Joy-Con**, **Ouya**,
  **Dreamcast**, **First Xbox** (the first Xbox's controller, with its
  Black and White buttons), **PSP/Vita**, **Wii Remote + Nunchuk**,
  **Wii Classic Controller Pro**, **Nintendo 64**, **Xbox One / Series**,
  **Stadia**, **Amazon Luna**, **Amazon Fire** (the Fire TV game
  controller), **PlayStation 4 / 5** or **NVIDIA SHIELD**.
  The Wii Classic Controller, Ouya, Dreamcast, First Xbox, PSP/Vita, Wii
  Remote + Nunchuk, Wii Classic Controller Pro, Nintendo 64, Xbox One /
  Series and Amazon Fire pictures are only used when you pick them (Auto
  shows the Xbox pictures for every Xbox controller). Buttons are
  shown by where they sit on the controller, so the bottom face button is
  always the one the game calls Cross:

  | Set | Cross | Circle | Square | Triangle | L1 | R1 | L2 | R2 | L3 | R3 | Select |
  | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
  | Xbox | A | B | X | Y | LB | RB | LT | RT | LS | RS | Back |
  | Xbox One / Series | A | B | X | Y | LB | RB | LT | RT | LS | RS | View |
  | Nintendo | B | A | Y | X | L | R | ZL | ZR | LS | RS | Minus |
  | Wii Classic Controller | b | a | y | x | pressed L | pressed R | Zl | Zr | | | Minus |
  | Wii Classic Controller Pro | b | a | y | x | L | R | Zl | Zr | | | Minus |
  | GameCube | A | X | B | Y | | Z | L | R | | | |
  | Sideways Joy-Con | bottom | right | left | top | SL | SR | | | stick | | |
  | Ouya | O | A | U | Y | LB | RB | LT | RT | LS | RS | |
  | Dreamcast | A | B | X | Y | C | Z | L | R | | | D |
  | First Xbox | A | B | X | Y | White | Black | LT | RT | LS | RS | Back |
  | PSP/Vita | | | | | L | R | | | | | |
  | Wii Remote + Nunchuk | A | B | 1 | 2 | C | | Z | | | | Minus |
  | Nintendo 64 | A | C-Down | B | C-Left | Z | R | C-Up | C-Right | | | L |
  | Stadia | A | B | X | Y | | | | | | | Options |
  | Amazon Luna | A | B | X | Y | LB | RB | LT | RT | LS | RS | action |
  | Amazon Fire | A | B | X | Y | | | | | | | Back |
  | PlayStation 4 / 5 | | | | | | | | | | | touchpad |
  | NVIDIA SHIELD | A | B | X | Y | LB | RB | LT | RT | LS | RS | Back |

  An empty place shows the PlayStation picture there (or the word, for L3,
  R3 and Select): the controller has no such button, or no picture for it
  has been made yet. The Wii Classic Controller's L and R are triggers
  that press their button only at the end of the pull, as the GameCube
  controller's do, so that set shows them pressed; the Classic Controller
  Pro's L and R are plain buttons. The game cannot tell the two apart, so
  pick the one you have. The GameCube controller made for the Switch 2 has a ZL
  button, which works as L1 and shows the PlayStation L1 picture for now.
  A single Joy-Con's SL and SR work as L1 and R1 where the system lets
  them; where they do not (on Android, for example), Auto shows the
  PlayStation pictures in those two places instead of SL and SR. The
  stick presses L3 and R3 show as LS and RS with the
  Xbox, Xbox One / Series, Nintendo, Ouya, First Xbox, Amazon Luna and NVIDIA SHIELD sets, on the
  touch screen's L3 and R3 buttons and in photo mode; the PlayStation set
  and the sets of controllers without stick buttons show the words L3 and
  R3. Select shows the Back button with the Xbox, First Xbox and NVIDIA
  SHIELD sets (each its own controller's), View with Xbox One /
  Series, Minus with the Nintendo, Wii Classic Controller (and Pro) and
  Wii Remote + Nunchuk sets, L with Nintendo 64, D with Dreamcast, Options
  with Stadia, the action button with Amazon Luna, Back with Amazon Fire
  and the touchpad with PlayStation 4 / 5, on the touch screen's Select
  button and in photo mode; the other sets show the word Select. On a
  PlayStation 4 or 5 controller, pressing the touchpad is Select, as is
  the Share or Create button; if you changed Select's controller button
  before, your choice stays and the touchpad can be given it on the Remap
  controls page; until then Auto shows the PlayStation pictures for that
  controller, without the touchpad. Not covered: button
  names written in sentences and the Remap controls page stay as they
  are, and Start and the sticks are still words. With
  **Trigger stages** On, a button you put on a trigger's full pull shows a
  pressed L or pressed R picture instead, whichever set you pick here
  (see Trigger stages below). It shows from the title screen and the pause
  menu, on every disc. The pictures are by MesaBlack.
- **Trigger stages** is Off or On. It starts Off. It is only there while
  a controller with analog triggers is connected (most PlayStation and
  Xbox controllers; not a Switch Pro Controller, whose triggers are plain
  buttons). With it On, each trigger counts twice. A light pull is L2 (or
  R2) everywhere: in play, in the menus and in photo mode. Pulling it all
  the way down is a second button of its own. It does nothing until you
  give it an action under **Remap controls**, where it shows as **L2
  (full)** or **R2 (full)** and the light pull as **L2 (half)** or **R2
  (half)**. To give an action the full pull, choose the action, then pull
  the trigger all the way down and let it go; a lighter pull gives it the
  half pull. When the first controller button listed for one of the
  game's buttons under **Remap controls** is a full pull, that button
  shows a pressed L or pressed R picture (the letter with a burst at its
  foot) in the game's button prompts and in photo mode, with any
  controller and any **Button pictures** choice, while you play with a
  controller; after a key, a mouse click or a touch it shows its usual
  picture until you press something on the controller again. The Remap
  controls page keeps its words and the touch screen buttons their usual
  pictures. Any other change you make there still shows the PlayStation
  button the action is on. These two pictures are by MesaBlack too. With
  it Off, the triggers work as before, at about half their pull. If you
  unplug the controller the row goes away, and your choice stays. It
  shows from the title screen and the pause menu, on every disc.
  On a PlayStation 5 controller (DualSense), a trigger whose full pull has
  an action also pushes back: from about a fifth of the way down it gets
  stiffer, and it gives way just before the full pull. Nothing else turns
  it on or off: it is there while Trigger stages is On and the full pull
  has an action, and goes when either changes. The game takes it away when
  you quit; if the game closes by itself, the resistance stays on the
  trigger until you turn the controller off. It is not there on a phone
  or tablet, nor with Steam's own controller settings in the way
  ([why](TROUBLESHOOTING.md#the-trigger-does-not-push-back)).
- **Hold type** is **Disc's own**, **A (hold)**, where Yorda's hand stays
  held while you keep R1 down, or **B (toggle)**, where you press R1 once to
  take her hand and again to let go. **Disc's own** is how the disc you play
  does it, and the row shows which that is: A on the European, Japanese,
  Korean and Asian discs, B on the North American disc, the August 2001
  preview and the June 2001 demo (their game has no Hold type of its own and
  always works as B). Choosing A or B uses that way on every disc. It shows
  from the title screen and the pause menu, on every disc, and is kept in
  the settings file for every save.
- **Zoom type** is **Hold**, where the camera zooms in while you keep R2
  held (the game's own way, on every disc), or **Toggle**, where you press
  R2 once to zoom in and again to zoom out. With Toggle the camera also
  zooms back out by itself when a cutscene takes over or the game zooms the
  camera itself, and when you go into another room. It follows the game's
  **Button configuration**, shows from the title screen and the pause menu,
  on every disc, and is kept in the settings file for every save.
- **Camera reset** is **Off** (the game as it shipped) or **On**. With it
  on, pressing R3 (clicking the right stick in) brings the camera straight
  back to Ico after you have turned it with the right stick, instead of
  letting it drift back slowly. A zoom you turned on with Zoom type
  **Toggle** ends too, and while you keep pushing the right stick the camera
  stays on Ico until you let go. You can give R3 to another key or button
  under **Remap controls**; on a touch screen an R3 button appears above
  Square while it is on. It shows from the title screen and the pause
  menu, on every disc, and is kept in the settings file. Save states load
  whichever way it is set.
- **Look at Yorda** is **Off** (the game as it shipped), **Hold** or
  **Toggle**. It lets L3 (clicking the left stick in, or V on the keyboard)
  turn Ico's head and the camera to Yorda without calling her: she does not
  come. With **Hold** the look lasts while you keep L3 held; with
  **Toggle** one press starts it and the next ends it, and it also ends
  when a cutscene takes over, in another room, when you take her hand,
  when Camera reset brings the camera back or when you load a save state
  (pausing and the menus leave it on). The camera turns even when she is
  already on the screen, and, when she is in another part of the castle,
  toward her wherever R1 would. Where the game keeps the camera still for a
  call, only Ico's head turns. You can give L3 to another key or button
  under **Remap controls**; on a touch screen an L3 button appears beside
  the stick while it is on Hold or Toggle. It shows from the title screen
  and the pause menu, on every disc, and is kept in the settings file. Save
  states load whichever way it is set.
  [More about Look at Yorda](CONTROLS.md#play-with-a-gamepad-a-keyboard-or-a-mouse).
- **Analogue stick fix** is the same switch as the one on the Gameplay
  page, shown here too so you find it with the other controls. Turn it on
  in either place and it is on in both.
- **Invert camera left/right** and **Invert camera up/down** turn the
  camera the other way, whatever you move it with: the controller's right
  stick, the look pad on a touch screen, the mouse and the camera keys.
  They start Off. They change only the camera in play and in cutscenes you
  can look around in, and turning a model in the model viewer: the menus,
  the touch screen's buttons, photo mode (it has its own setting) and a
  second controller are not changed. With Mirror mode on, left/right still
  turns the camera the other way on the screen. They show on every disc and
  on phones, from the title screen and the pause menu. If your settings
  have the old Invert mouse up/down turned on, Invert camera up/down starts On,
  and it now also turns the controller's stick, the look pad on the touch
  screen and the camera keys the other way, not only the mouse; turn it off
  here if you do not want that. Photo mode keeps its own up and down
  setting and does not follow Invert camera up/down, and the old Invert
  mouse up/down is not carried over to it
  ([Settings you can only change in a file](#settings-you-can-only-change-in-a-file)).
  [More about the camera](CONTROLS.md#play-with-a-gamepad-a-keyboard-or-a-mouse).
- **Mouse camera** lets the mouse move the camera while you play, with
  the pointer hidden. It is on unless you turn it off.
  [More about the mouse camera](CONTROLS.md#look-around-with-the-mouse).
- **Mouse sensitivity** is how fast the mouse turns the camera, in play and
  in photo mode.
- **Mouse camera speed** is how quickly the camera reaches where you point
  it. 1.0x is the speed the camera has with a gamepad; Instant moves it
  almost at once.
- **Mouse camera range:** Normal keeps each area's own limit on how far the
  camera turns. Full lets you look all the way around.
- **Camera swings back:** On means that when you keep the mouse still, the
  camera swings back behind Ico. Off keeps the camera where you left it
  until you move the mouse again.

The five mouse rows do not show on phones and tablets.

- **Circle goes back** lets Circle leave the game's own menus, like
  Triangle. It starts On. In the Options menu, Circle always goes back.
  This row is not there with the Japanese, Korean or Asian disc, where
  Circle confirms.
- **Keyboard for player 2** is Off or On. It starts Off. Turn it on when two
  of you play on one keyboard with **Players** set to 2 (on the Gameplay
  page, once you have finished the game): Yorda then has her own keys. Pick
  them under **Remap controls**: go to the **Player** row at the top, press
  Right to show **Yorda**, then press Cross on an action and press the key
  you want. Yorda has no keys until you give her some. Her list has only the
  actions the game listens to for her: the left stick's four directions,
  **Walk** (hold it with a direction to walk instead of run, like Left Shift
  for Ico; holding her Circle also makes her walk), Cross, Circle, Triangle,
  Square and R1. While this row is On, a key you give Yorda does not move
  Ico, so you can, for example, give Yorda W A S D and give Ico's stick the
  arrow keys. With it Off, her keys do nothing and Ico's keys work as
  before. A second controller still works for Yorda at the same time, and
  the mouse stays Ico's. Shows from the title screen and the pause menu, on
  every disc.
- **Touch screen** opens a page for the on-screen buttons. It only shows
  up on a device with a touch screen.
  [About touch controls](CONTROLS.md#touch-controls-phones-and-tablets).
  - **Touch controls:** Auto, Always, Always with Start only in scenes, or
    Off. The third keeps the buttons on screen like Always, but while a
    scene or a movie plays only the Start button stays (the others fade
    out and come back after), so the scene can be skipped. A phone offers
    only Auto and the two Always choices: with Off and no gamepad, nothing
    could turn the buttons back on.
  - **Touch size** and **Touch opacity** set how big and how see-through
    the buttons are. Their size is a real size, so they feel about the
    same on every screen (smaller only when the screen cannot hold them).
  - **Edit layout** opens the editor, where you move, resize, hide and
    switch off buttons. It is dimmed while Touch controls is Off.
    [Arranging the buttons yourself](CONTROLS.md#arranging-the-buttons-yourself).
  - **Snap to grid** and **Grid size** (2 mm, 4 mm or 8 mm) set where a
    button you let go of lands in the editor.
  - **Reset layout** puts the buttons of the way you hold or fold the
    phone now back to the game's own places. **Reset all layouts** does
    it for every way.

## Gameplay

Every row here plays as the original until you change it, on a phone too.
The Gameplay page has its own rows, then two pages of their own, each
opened from its row just above Back: [Chains](#chains) and
[Cutscenes](#cutscenes). All of it is there from
the title screen or the pause menu, on every disc.

The rows that make the game easier or harder (how the Shadows fight, how
long you have to rescue Yorda, the rules about being knocked down, and more)
are not here. They belong to a journey and are chosen when it begins,
on the New Game screen: see [Difficulty](#difficulty). From the pause menu,
the **Difficulty** row at the bottom of this page shows what your journey
was started with, and changes nothing.

The line under a row says what it does, and whether it switches
achievements off. Of the rows in Options, only **Ignore cutscene cameras**
(and the Debug menu, under [Developer mode](#developer-mode)) do so. They
switch achievements off for as long as they are on, like Developer mode, so
you cannot earn an achievement by accident while playing a changed game.
Turn them off again and achievements come back. None of the difficulty rows
switches achievements off.

- **Analogue stick fix** lets Ico run in any direction you push the stick,
  not only the eight the original game knows. It is also on the Controls
  page, and it is the same switch.
  [Why this is needed](FAQ.md#ico-walks-instead-of-running).
- **East Reflector door fix** lets Ico lead Yorda by the hand through a doorway that
  the original game sends you both back out of, such as the one at the top
  of the ladder in the East Reflector. For a few seconds after you come
  through a door holding her hand, that door does not take you back.
  [Why this is needed](FAQ.md#ico-and-yorda-come-straight-back-out-of-a-doorway).
- **Second memory card** puts a second memory card in the second slot, as
  on a PS2 with two cards: ten more saves. The game's own save and load
  screens then ask which card to use. It takes effect at once, the next
  time a save or load screen opens. Off, the game has one card, as the
  original. Turning it off does not delete the second card's saves: they
  come back when you turn it on again. The second card is the folder
  `memcard2` beside `memcard` in your user folder
  ([where that is](PORTABLE_MODE.md#a-second-memory-card)).
- **Game speed:** 1x, 2x, 3x or 4x, and 1x at first. The game runs that many
  times faster while you play, handy for long walks. It starts when you are
  back in the game, and a small **2x**, **3x** or **4x** at the top of the
  screen shows while it does. Cutscenes, films, loading, menus and photo mode keep
  their normal speed, and so do moments in play where somebody speaks and the
  game waits for it, and the seconds before a game over. Your speed comes back
  by itself after them. Music and voices
  from the disc play at their normal speed; footsteps, blows and other sounds
  the game makes as it goes come sooner. Everything the game counts runs
  faster too, such as the time you have to pull Yorda out of a hole, so
  that is shorter in real time. Achievements stay on. If your device
  cannot run the game that fast and draw every picture as well, the speed goes
  first and the picture may be refreshed less often while the game runs
  faster. A device that is still too slow for the speed you chose runs the game
  about as fast as it can. The **Fast forward** shortcut (F8 at first,
  [Controls](#controls)) switches between 1x and the speed above 1x you last left this row at;
  with a touch screen alone, use this row.
- **Light sword colour:** Original or Red. The light sword of a finished game
  leaves a pale trail when it swings; the game also has a red twin of it that
  is never handed out. Red gives you that one: the same sword, as strong and
  as long, with a red trail. Only the colour changes. It takes effect from
  the next room. The row is on the European, Japanese, Korean and Asian
  discs; the North American disc and the 2001 previews have no light sword.
  Achievements stay on.
- **Stick:** Original or Insect net. Insect net turns every stick into an
  insect net the makers left in the game unused, drawn as fine grey lines.
  Ico picks it up and carries it like the stick, but he cannot swing it, it
  cannot be set alight at a torch, and it never hurts a Shadow. Where the
  game asks for a burning stick, turn the row back to Original: the sticks
  return from the next room. On every disc. Achievements stay on.

Two more rows are the game's own, and only show up in the pause menu's
Options once you have finished the game:

- **Film effect** is Off or 1 to 4, the game's own film look (a colour tint and grain) over the
  picture. Photo mode has its own Film effect, which works without finishing the game and adds
  one more look, Deja vu (see [Controls](CONTROLS.md#take-a-photo)).
- **Players** is 1 or 2. With 2, a second controller controls Yorda: the
  left stick walks her, and holding R1 on it makes Ico look her way. Ico
  still takes her hand with his own R1. A new game starts with 1. To play
  Yorda on the same keyboard as Ico instead, turn on **Controls > Keyboard
  for player 2** and give her keys under **Remap controls**.

The North American disc, the August 2001 preview and the June 2001 demo
have no Film effect row: those versions of the game have no film looks.
Photo mode's Film effect still works on them. Players is there on every
disc. Those three discs' own game has no second player, so on them it is
the European game's two-player mode carried over, and a few things the
European game added for it are missing there: Yorda does not jump up to
Ico's hand at the highest ledges (he pulls her up the usual way), and the
second controller does not rumble. Your choice is kept with each save, as on the
other discs.

### Chains

Options > Gameplay > Chains:

- **Natural chains** changes how two chains look as they come down for Ico:
  the one at the Stone Pillar and one underground. In the original game the
  links look squashed until the chain is all the way down. With this on, the
  links stay the right size and more of the chain shows as it comes down. It
  only changes the picture, not the game.
- **Chain swing speed** sets how fast a chain swings back and forth when Ico
  hangs on it and swings it, from **1** to **10**. A higher number is a
  quicker swing: 1 is the slowest and 10 the fastest. It starts at
  **4 (original)**, the game's own. The speed is set when Ico takes hold, so a
  change reaches the next chain he grabs. It does not switch achievements off.
- **Chain swing slowdown** sets how quickly a swing dies down while Ico is not
  swinging the chain, from **1** to **10**. A higher number stops it sooner: 1
  lets it swing on the longest and 10 stops it quickest. It starts at
  **4 (original)**, the game's own. It does not switch achievements off.

The rows about rescuing Yorda (**Time to rescue Yorda**, **Yorda trips**,
**Shadows never take Yorda**) are part of a journey's [Difficulty](#difficulty).

### Cutscenes

Options > Gameplay > Cutscenes:

- **Skip the opening** starts the game at the title screen, without the
  Sony sign ("Sony Computer Entertainment Europe Presents" on the European
  disc) and the opening scene.
  The memory card check still runs, and its warning still shows if the card
  is missing or full. It takes effect the next time you start the game.
  Without it, Start still skips the opening scene once the sign has gone.
- **No cutscene look-around:** the right stick does not move the camera
  during cutscenes. Achievements stay on. The North American disc, the August
  2001 preview and the June 2001 demo have no look-around in cutscenes, so
  there it changes nothing, and the line under it says so.
- **Keep zoom between shots:** in a cutscene, the camera stays zoomed in when
  the scene cuts to the next shot, as long as you are holding R2 (or turned
  the zoom on with Zoom type **Toggle** during the cutscene). Off, as the game shipped, the zoom
  goes back out at every new shot and comes in again while you hold R2.
  It is only on the European, Japanese, Korean and Asian discs: on the North
  American disc and the 2001 previews the camera cannot be moved in cutscenes
  and the zoom is never sent back out at a cut, so the row is not there. It
  does nothing while **No cutscene look-around** is on. Achievements stay on.
- **Ignore cutscene cameras:** the game's cutscene cameras are not used.
  Cutscenes can look wrong, and the game may show places it never meant you to
  see. Switches achievements off.

The Light sword colour, Stick, chain and cutscene rows, and the Debug menu
under [Developer mode](#developer-mode), are kept in `config.toml`, under the
heading `[variants]` (Skip the opening and Keep zoom between shots under
`[gameplay]`). A journey's difficulty rows are not: they are kept with
the save ([Difficulty](#difficulty)).

## Difficulty

A journey's difficulty is chosen once, on the [New Game screen](#starting-a-new-game),
and stays with that save. There are three modes, and **Customize** under
them to change every rule on its own. The pause menu cannot change it: a
journey is played as it began, so a Permadeath journey cannot be softened
halfway and a knock-down count means the same all the way through. From the
pause menu, **Options > Gameplay > Difficulty** shows the rules the journey
was started with, greyed, Mirror mode and New Game+ among them, and the pause screen's journey lines show the mode,
the knock-down count (as `2 / 3`, when there is a limit) and the word
Permadeath when it is on.

None of the difficulty rows switches achievements off. Achievements count on
every mode.

### Easy, Normal and Hard

**Normal** is the game as it shipped. Easy and Hard change these rows and leave
all the others as in Normal:

| Row | Easy | Normal | Hard |
| --- | --- | --- | --- |
| Shadow speed | Slower | Original | Faster |
| Shadow toughness | Not tougher later | Original | Third journey on the European, Japanese, Korean and Asian discs; American on the North American disc and the August 2001 preview; Original on the June 2001 demo |
| Shadow aggression | Wary, patient | Their own | Bold, quick |
| Shadows never take Yorda | On | Off | Off |
| Shadows never dodge | On | Off | Off |
| Shadows attack together | Off | Off | On |
| Automatic guard, Turn to face shadows, Shadows wait while Ico is down | On | On | Off |
| Queen barrier | your disc's number | your disc's number | 7 |
| Time to rescue Yorda | 25 s | Original (15 s) | 8 s |
| Knock-down limit | Off | Off | 3, in each room |

One hit per swing, Peaceful shadows, No Shadows, Yorda trips, No hints and
Permadeath stay Off in all three. When you change a row of Customize's three
pages, the mode shown is the one whose rows match exactly, or **Custom** when none does.
The Easy and Hard values are a judgement, not a measured balance.

### Customize

Customize has three pages, then the **Mirror mode** and **New Game+** rows
(for every difficulty; [Starting a New Game](#starting-a-new-game) says
what they do). Each row's line says what it does.

**Shadows**

- **Shadow speed** sets how fast shadows walk, run and fly: **Slower** (three
  quarters of the original speed), **Original**, **Faster** (a quarter faster)
  or **Fastest** (half as fast again). Only their walking, running and flying
  change: their attacks, grabs, flinches and fading away play at the original
  speed. It does not change how often they attack, how long they wait before
  they do, or how long a shadow takes to pull Yorda into a pit (Time to rescue
  Yorda sets that).
- **Shadow toughness:** **Original** keeps your disc's Shadows. **American**
  makes every Shadow as tough as on the North American disc, and no tougher on
  later playthroughs. **Not tougher later** keeps your disc's Shadows but they
  do not get tougher on later playthroughs. On the June
  2001 magazine demo there is no **American** choice: the demo's Shadows are
  not the North American disc's, so the row has Original and Not tougher
  later only (an `american` found in an old `config.toml` counts as Original there).
  **Third journey** makes every Shadow as tough as the game's own table makes
  them on a third playthrough, which is twice as tough as on the first
  journey. The game has that number but you can never reach it: finishing the
  game once is as far as the count goes, and a second journey is only half as
  much again (one and a half times). The row has this
  choice only on the European, Japanese, Korean and Asian discs, because
  only their game makes Shadows tougher on a later journey; on the North
  American disc, the August 2001 preview and the June 2001 demo it is not
  offered.
- **Shadow aggression:** how the Shadows fight. **Their own** leaves each
  Shadow as the game made it. The other four make them all **Bold** or
  **Wary**, and **patient** or **quick**.
- **Peaceful shadows:** the Shadows come out of their pits as usual, but they
  stand where they appear and never go after Ico or Yorda: they do not walk
  up to you, attack, or carry Yorda off. It is the game's own switch that
  turns the Shadows' thinking off, used here for the Shadows only; Yorda
  keeps hers. It is different from **Shadows never take Yorda**, where the
  Shadows still come for you and fight but do not carry her
  off: with Peaceful shadows they do not come at all. The story's own
  scenes were checked by reading the game's code, not by playing them all
  with the row On: if a scene ever stalls waiting for a Shadow, please report
  it. The row cannot be changed on a journey that has begun.
- **Shadows never take Yorda** stops the Shadows from carrying Yorda off, and
  the timer that sends one for her while Ico is in another room. A few scripted
  scenes still show the capture.
- **Shadows attack together** lets several shadows attack Ico at the same
  time. In the original game they take turns: while one shadow is attacking,
  the others hold back and wait. With this on, none of them waits for the
  others. How they come at you, how long they wait before they strike and how
  they go after Yorda stay as in the original, and still only one shadow at a
  time can carry Yorda away (several can already go after her at once).
- **No Shadows:** no Shadow ever appears, anywhere in the game, and the story
  goes on as if you had won each fight, the cage room and the final hall
  included. **Some story moments are lost or play differently without them.**
  No preset turns it on. On the June 2001 demo the spiders still come out.

**Combat**

- **Automatic guard:** in the game Ico blocks a Shadow's attack by himself
  when it comes from the front. Off: Ico does not block a Shadow's attack
  from the front; it lands as an attack from behind does.
- **Turn to face shadows:** in the game Ico's swing turns him toward the
  nearest Shadow in front of him. Off: Ico swings straight ahead. The swing
  itself is the weapon's own, so a Shadow beside him can still be caught by
  it.
- **Shadows wait while Ico is down:** in the game the Shadows hold back while
  Ico is knocked down and getting up, and while he lies there the game also
  makes him untouchable, so a swing that reaches him passes through. Off: they
  do not hold back, and their swings land while he is on the ground and
  getting up.
- **One hit per swing:** a swing of Ico's weapon can hurt a Shadow only once.
- **Shadows never dodge:** Shadows never step aside from Ico's swings.
- **Queen barrier:** how many hits it takes to break the Queen's barrier,
  5 or 7. Your disc's own number is shown until you choose.

**Rules**

- **Time to rescue Yorda** sets how many seconds a shadow takes to pull Yorda
  into a pit, from the moment it starts to sink into the ground with her until
  she is gone (in most scenes; see below): from 4 to 30 seconds, one second a
  press. It starts at
  **15 s (Original)**, the game's own time (15.4 seconds). The whole pull-in
  speeds up or slows down evenly, so a short time leaves less time to reach
  her at every point of it, and a long one more. Ico taking her hand still
  pulls her back out. In some scenes, where the game shows the pit with a
  camera of its own, the pull-in is quicker: the original takes her after 5
  of its 15 seconds there, and the time you set scales that in the same
  proportion (at 8 s she is taken after about 2.6 seconds there; at 30 s
  after about 9.7). Shadows never take Yorda stops it
  altogether.
- **Yorda trips** makes Yorda trip and fall the way she does in the original
  game after the main gate opens: when Ico has run pulling her by the hand
  for three seconds, she falls, and again after every three more seconds of
  it. She gets up again when Ico moves on. The June 2001 demo does not have
  her fall, so on that disc it does nothing.
- **No hints:** Yorda gives no hints about where to go, as on the North
  American disc. The North American disc, the August
  2001 preview and the June 2001 demo have no hints, so there it changes
  nothing, and the line under it says so.
- **Knock-down limit** is Off or 1 to 9 ([below](#the-knock-down-limit)).
- **Knock-downs count** is **Each room** or **Whole journey**. It does nothing,
  and is greyed, while the limit is Off.
- **Permadeath** ([below](#permadeath)).

### The knock-down limit

With a limit on, the game is over once Ico has been knocked down that many
times. Hard sets 3, counted in each room; Customize can set 1 to 9 and count
the whole journey instead.

- **What counts** is a hit that knocks Ico down onto the ground. That includes
  the explosions of boxes and bombs. It does not count when Ico stumbles at a
  ledge and falls (that is a fall, not a hit), when Yorda or a Shadow is
  knocked down, or for the Queen's attack in the final fight, which never
  knocks him down.
- **One count per fall.** A fall lasts until Ico is back on his feet, so being
  hit again while he lies there, or as he lands, is the same fall. A hit that
  knocks him down again while he is getting up is a new one.
- **Each room** starts the count again every time you enter a room, and when
  you continue from a save. **Whole journey** keeps one count, saved with each
  save (loading an earlier save brings back the count it had then), and starts
  it again after the game over it causes.
- The count is on the pause screen (such as "Hard 1 / 3"); no message
  appears during play when Ico is knocked down.
- At the limit Ico lies on the ground for two seconds, and cannot be hit
  meanwhile, and then the game is over as for any other game over: Continue,
  or Quit (with Permadeath, only Quit).

### Permadeath

**Permadeath** makes any game over the end of that journey. The game over
screen has no Continue, only Quit. The save of that journey does not load: on
the title screen's Continue list, choosing it plays the refusal sound and says
"This journey has ended." The journey ends from the moment a game over cannot
be avoided, for example once a Shadow has carried Yorda off, or when the knock-down
limit is reached, so pausing and choosing End Game at that moment does not
escape it.

Permadeath is an honour system. Your memory card file is not changed or
deleted. The game remembers which journeys have ended in a file of its own,
`difficulty.toml`, in your user folder beside `config.toml`
([where that is](PORTABLE_MODE.md#where-your-saves-are)). If you copy the memory
card to another device without that file, or delete the file, the saves load
again. Save states are off on a Permadeath journey: none can be saved or
loaded (see [Save states](#save-states)).

### Saves you already have

A save that has no difficulty of its own yet (one made before saves kept
their difficulty) takes it the first time you load it, from the rows your
`config.toml` holds for the Shadows, the Combat rules, the time to rescue
Yorda, Yorda trips and No hints: **Normal** if none differs from the game's
own, **Custom** otherwise. From then on the save keeps those rows, whatever you
do to the file later. The game does not rewrite `config.toml`. A save state of
that kind takes the rows it was made with.

Each save keeps its difficulty in `difficulty.toml`. To bring a save to another
device, copy that file with the memory card folder (Options > Extras > **Back
up your data** already does).

## Language

- **Language** is the game's own language. With the European disc it is
  English, French, German, Italian or Spanish. The game starts in your
  system's language when it has it. If you change it during play, the menus
  change at once and the game's own text and subtitles change at the next
  area. The other discs have one language each, and the row shows it: the
  Japanese disc's signs, menus and subtitles are in Japanese (日本語) and the
  Korean disc's in Korean (한국어), as on the PS2; the North American disc,
  the August 2001 preview and the June 2001 magazine demo are in English, and
  the Asian disc's menus and subtitles are in Chinese (繁體中文).

  After the disc's own languages come three translations by players of the
  game, on every disc. One choice counts for all of them: a translation you
  pick with one disc is used with your other discs too (with the European
  disc while its own language is English, which picking a translation there
  sets).

  - **Русский (bob-ttz)**: Russian, translated by bob-ttz. The rows added
    after the translation came in and not translated yet (the newest ones,
    such as Button pictures, Zoom type, Camera reset, Look at Yorda and
    Keyboard for player 2 on the Controls page) are in English.
  - **Русский (cobra838)**: a second Russian translation, by cobra838. The
    rows he has not translated yet (the newest ones, such as the backups,
    the second memory card and the New Game screen's Difficulty rows) are in
    English.
  - **Português (Brasil) (ichagas7)**: Brazilian Portuguese, translated by
    Igor Chagas (ichagas7), with corrections by cobra838. The rows not
    translated yet (the newest ones, such as the backups and the New Game
    screen's Difficulty rows, and a few left
    empty, such as the names of the disc versions) and a few notes that are
    too long for their space are in English.

  A translation is not on any disc: the port shows its words with its own
  lettering, in the same look as the menus. The game's menus (the title, the
  memory card screens, the pause menu), the menus this port adds and the
  subtitles change at once. Underneath, the game is the disc's own (the
  English version on the European disc), so your saves stay that disc's
  saves and work with every language, and on a PS2. A few long notes on the
  Options pages are in English until they are translated again. More
  languages translated by players can join this list;
  [Translating the game](TRANSLATING.md) says how.

  Yorda's words are shown translated on a second playthrough, as the game
  shows her own script the first time. On the North American disc, the
  August 2001 preview and the June 2001 demo the game never shows her words
  in English and never keeps a note that you finished it, so there her
  translated words show in a journey started with **New Game+** turned On,
  also when you save it and continue later
  ([Starting a New Game](#starting-a-new-game)); in any other game she speaks
  her own script, as on the disc.

  Some things stay as the disc has them, because they are pictures rather
  than words, on every disc: the publisher's sign and the copyright line at
  the start, the words that come with the title and ending logos, and the
  staff roll. Also:

  - The European disc: the language and TV headings.
  - The North American disc, the August 2001 preview and the June 2001
    demo: "Please wait", SLOT 1 and SLOT 2 on the memory card screens, "This
    file will be loaded. Is this okay?", and the names of the places in a
    save's preview that the European disc does not name. On the June 2001
    demo also the memory card messages that ask for 400KB of free space.
  - The Japanese, Korean and Asian discs, in the disc's own writing: SLOT 1
    and SLOT 2 in their boxes, the question before a save is loaded, the
    question before leaving without saving a finished game (Japanese and
    Asian discs), and the names of the places in a save's preview that the
    European disc does not name. On the Asian disc also the name of the Film
    effect row in Options.
- **Menu language** is the language of the menus this port adds (Options,
  the extras, photo mode's help, the messages): English, French, German,
  Italian, Spanish, Japanese (日本語), Korean (한국어), Chinese (繁體中文,
  Traditional Chinese), Russian (Русский (bob-ttz) or Русский (cobra838)) or
  Brazilian Portuguese (Português (Brasil) (ichagas7)).
  It starts on Auto: the translation when Language is one of the
  translations by players, on any disc; otherwise Japanese with the Japanese
  disc, Korean with the Korean disc, Chinese with the Asian disc, the game's
  language with the European disc, and English with the North American disc,
  the August 2001 preview and the June 2001 magazine demo. It does not
  change the game's own text, which is always the disc's, except while
  Language is one of the translations by players: then the game's own menu
  words (New Game, Continue, the saves' places) follow the Menu language
  too.
- **Disc** shows only when more than one disc is set up. It is the disc the
  game plays: Europe (SCES-50760), Japan (SCPS-11003), Korea (SCPS-56001), USA
  (SCUS-97113), Preview 2001-08 (the August 2001 preview), Demo 2001-06
  (SCUS-97158, the June 2001 magazine demo) or Asia (SCPS-55001). A change
  takes effect the next time you start the game. It is the same setting as
  `disc` in the `[game]` part of `config.toml`.

## Achievements

The game's achievements are the 32 that
[RetroAchievements](https://retroachievements.org), a free website that
keeps achievements for older games, has for ICO. The list shows them in
RetroAchievements' order, with what each one asks and how many points it is
worth on the line under the list. The game keeps track of them by itself on
every disc, with no account and no internet. You cannot earn achievements
while Developer mode is on. The [difficulty](#difficulty) you play on does
not matter: no difficulty row switches achievements off.

**Where to find it.** The page is **Options > Achievements**, and the
pause menu has an **Achievements** row of its own, the last one before
**Back** (under **Photo mode** and **Save states** when they show). Going
back from the page you opened from the pause menu returns you to the
pause menu, on that row; going back from the page you opened in Options
returns you to Options. The **Achievements page** row under
[Remap controls](#controls) has no key at first: give it a key or a
controller button and pressing it during play pauses the game and opens
the page, in the pause menu opens the page, and on the page takes you back
to the game.

**Two marks on every row.** The column **Game** shows whether you have
earned the achievement in this game, and the column **Account** whether
your RetroAchievements account has it: a filled circle for earned, an empty
circle for not yet. The **Account** column shows a dash where it has
nothing to show: while you are not signed in, on a disc RetroAchievements
has no set for, and for an achievement RetroAchievements does not track
here (its line says so). The top of the page counts both, for example
"Game 12 / 32   Account 10 / 32".

- **A one-time reset.** Achievements saved from the game's earlier list
  of 30 are cleared once, the first time the game starts with the 32, and
  the 32 start locked. Your other records, such as how many times you
  finished the game, are kept.
- **Achievements already on your account** are marked earned in the game
  too, without a pop-up, the first time the game loads RetroAchievements'
  set after you sign in. Their line says they came from your account.
  Signing out, or signing in with another account, never clears any.
- Earning an achievement in the game does not add it to your account.
  Your account only gets achievements you earn while you are signed in.
- If you reached the ending on the North American disc or the August 2001
  preview and it was not counted, **You Were There** is marked earned in
  the game and **Credits** opens on the Extras page the next time you start
  that disc. **Master of the
  Castle** is not: the game did not keep how long you had played, so it
  needs the ending again. Your account does not change.
- Three achievements cannot be earned on the North American disc, the
  August 2001 preview or the June 2001 demo (**Shortcut, Got It**,
  **Powered by Love** and **Watermelon Sharing**): those versions of the
  game do not have what they ask for. Their line says so.
- The names and descriptions are in English in every language. While you
  are signed in and the set is loaded, they are RetroAchievements' own, as
  they are; a character the game has no letter for shows as "?". The list
  shows text only, without the achievements' pictures.

**Achievement pop-ups**, the first row of the list, is on until you turn
it off. Off stops the pop-up when you earn an achievement. You still earn
them, and the list shows them. The same switch is also on the Extras
page, and it is the same setting in both places.

### RetroAchievements

Signing in with your RetroAchievements account means the achievements you
earn as you play are earned on your account too.

- **Casual mode only.** There is no hardcore mode and no leaderboards.
- **The European disc only.** RetroAchievements has a set for the European
  disc. On another disc the game still keeps its own marks, and the
  account's column shows a dash.
- Where RetroAchievements is not available yet, the account row says
  **RetroAchievements: not available** and its page has one line saying
  so.

**The account row** is the second row of the list, under Achievement
pop-ups:

- signed out, it says **RetroAchievements: Sign in**: choose it to open
  the sign-in page;
- signed in, it shows your user name and, once the game has loaded the
  set, how many of its achievements your account has (for example
  "10 / 32"). Choose it for the page with **Sign out**.

Back from the sign-in page returns to the list, on the account row.

**Sign in.** Choose **User name** and type it, press Enter, type your
password and press Enter again: that signs you in. (Choosing **Password**
and then **Sign in** works too.) While you sign in the page says so; going
back does not stop it. Once you are in, the page shows your user name and
how many of the set's achievements you have unlocked. If the sign-in fails,
the page shows why and you can try again. You only sign in once: the game
signs you in again by itself the next time you play.

**Typing.** Choosing a field, with a button, a click or a tap, types with
your device's own keyboard:

- On a phone or tablet, the phone's keyboard opens every time, whatever
  you chose the field with. Paste with the keyboard's own paste. Its Done
  or Enter key goes on, as Enter does.
- On a computer, type on the keyboard. Enter goes on, Tab goes to the other
  field, Escape stops typing, and Ctrl+V (Cmd+V on a Mac) pastes. Where the
  system has an on-screen keyboard and no keyboard is plugged in (Steam's,
  for example), it opens.
- **Done**, at the bottom while you type, stops typing, and so does
  Triangle.

Only on a computer with no keyboard at all, a grid of letters, digits and
signs opens under the fields instead: move on it, press Cross to type a
character, Square to delete the last one, and Triangle when you are done.

A user name takes letters, digits and signs without spaces; a password
takes those and spaces, and from a keyboard any other character as well.
The password field asks the keyboard for a password: no suggestions, and
nothing it learns. The password shows as dots and is never saved.

**Sign out.** Choose **Sign out** and press again to confirm. The game
forgets your account and sends nothing more.

**What is sent, and when.** Nothing goes over the internet until you sign
in. After that, the game talks to RetroAchievements only, and sends:

- your user name, and your password once when you sign in (after that, a
  key RetroAchievements gives in its place);
- which game you play, worked out from the disc (it names the release, not
  your copy);
- each RetroAchievements achievement you unlock, and every two minutes a
  line about where you are in the game, as RetroAchievements' set describes
  it;
- the game's version and your system's name (for example "Windows 11").

Like any website, RetroAchievements sees your internet address. Nothing
else is sent: no saves, no logs, nothing about your computer. When you sign
out, all of it stops.

**Where your account is kept.** Your user name and the key are kept in
`retroachievements-account.txt`, in the same folder as your settings
([where that is](PORTABLE_MODE.md#where-your-saves-are)). Your password is
never kept. A bug report never includes this file, and neither does a
backup, so on another computer or phone you sign in again. Signing out
deletes it.

## Extras

On the title screen's Options this page has Music, Models, Credits,
Character Customization, Unused content, Add to Steam (on Windows and Linux),
Add to the applications menu (on Linux), Export textures, Back up your data, Restore from a backup and Achievement
pop-ups. In the pause menu's Options it has only Character Customization
and Achievement pop-ups. The rows that change how the game plays are under
[Gameplay](#gameplay).
[Save states](#save-states) are on the pause menu and the Continue screen.

- **Music:** listen to the game's music and sound effects.
- **Models:** the model viewer. Look closely at the characters and some
  objects, and play their animations. [The viewer's controls](CONTROLS.md#look-at-the-models).
- **Credits:** watch the ending credits again. It unlocks once you have
  finished the game. Start leaves them at any time (Escape on a computer and
  Back on a phone do the same), and you come back to this page, as you do
  when they end. The credits you reach by finishing the game cannot be
  skipped, as on the PS2. The June 2001 magazine demo has no ending credits on
  its disc, so the row is not there with that disc.
- **Character Customization:** change the colours of Ico and Yorda.
  [Details below](#character-customization).
- **Unused content** (on the title screen's Extras page only): things the
  makers left on the disc that the game never shows.
  [Details below](#unused-content).
- **Achievement pop-ups** is the switch that is also the first row of the
  [Achievements](#achievements) list. Turn it on or off in either place.
- **Add to Steam** (on the title screen's Extras page only; it finds Steam
  on Windows and Linux, including the Steam Deck): adds the
  game to your Steam library as a non-Steam game, so you can start it from
  Steam. Close Steam first: the game will not change Steam's list while
  Steam is open, and says so if Steam is running. On a Steam Deck, use
  Desktop Mode, where you can quit Steam from its icon in the taskbar
  (right-click it, then Exit Steam). If Steam has several accounts, the game goes to the one
  used last. It uses the game's icon (the I from the title) once
  the game has made it, and adds no other pictures, so Steam shows its
  plain tile for the rest. If the game is already in your library, the
  row says so, and if that entry has no icon or only the game's own file as
  its icon, it gets the game's icon (an icon you chose yourself stays). When
  it changes Steam's list, it first keeps a copy of Steam's old
  list, `shortcuts.vdf.bak`, beside Steam's own list. If you move the game
  to another folder, add it again from there. The row is only on Windows
  and Linux, the Steam Deck included.
- **Add to the applications menu** (on the title screen's Extras page only;
  on Linux only): puts the game in your desktop's applications menu, with
  its icon, so you can start it from there. It writes two files in your
  user folder, never anywhere else and never before you press the row
  (once you have, the game keeps the icon up to date when it starts):
  `com.defnf.icopc.desktop` in `~/.local/share/applications` and the icon
  in `~/.local/share/icons/hicolor/256x256/apps` (if you have set
  `XDG_DATA_HOME`, that folder replaces `~/.local/share`). On a Chromebook
  the two files are called `com.defnf.icopc.icon2`: by its published source
  code ChromeOS keeps the first icon it read for an entry's name, so an
  entry from a different version is written again under that name, and the old
  one goes when you close the game (this has not been tried on a
  Chromebook). The menu entry
  starts the program you are running now: the AppImage file when you run
  one, so if you move or rename the game, press the row again from there
  (when the old program file is gone and the new one has the same name, the
  entry follows by itself at the next start).
  The icon is the I from the title on a dark circle (on a Chromebook a
  black I, because ChromeOS puts a white circle behind it), once the game has
  made it; until then the entry is written without it, and the game adds
  it by itself at the next title screen. An entry or icon you changed
  yourself is left as it is. To remove the entry, delete those two files.
  Some desktops show a new entry only after you log in again. On Wayland
  desktops the entry is also what gives the game's window its icon.
  [Details](port/APP_ICON.md#the-applications-menu). On Windows and the Mac
  the row is not there; on Android the app keeps its plain icon.
- **Export textures** (on the title screen's Extras page only; it needs no
  Developer mode): saves every picture on your disc as a PNG file, under
  the name PCSX2 gives it, in the game's `textures` folder (`textures/`,
  then your disc's number, then `dumps`; about 160 MB for the European
  disc). It is for people who make [texture packs](TEXTURE_PACKS.md#make-a-texture-pack).
  While it runs the row reads **Stop exporting** and the line under it shows
  how many of the disc's pictures it has looked at (fewer files are saved,
  since many pictures share a name). A message says how many were saved when it
  ends or is stopped, even if you have left the menu by then, or says that
  the folder could not be written. A picture already in the folder is kept,
  so you can run it again. The file `manifest.txt` in the same folder lists
  every picture, what was saved and what an export cannot make (what the
  game draws while it runs, such as fog and glow; those need **Dump
  textures**). A [spreadsheet per disc](https://github.com/nathanialf/ico-pc/blob/main/docs/textures/README.md)
  lists every file a pack can hold and which pictures share one name.
- **Back up your data** (on the title screen's Extras page only; Windows,
  Linux, the Steam Deck, Mac and Android): saves your memory card, your save
  states, your settings and your achievements in one `.zip` file. The system's
  "save as" window opens so you can choose where it goes (on Android, the
  phone's file screen, so the file can go to Downloads, a memory card or a
  cloud folder, even though the game's own folder is hidden on Android 13 and
  later). The suggested name is `ico-pc-backup-` and the date. The line under
  the row counts the files as they are saved, and a message says how many were
  saved and where. The game's files copied from your disc, the logs, the
  texture and model packs and `ico-pc.ini` are not in it: a backup holds your
  progress and your choices, not the game. Use it to keep a copy, to move to
  another computer or phone, or to go back to an earlier point.
- **Restore from a backup** (on the title screen's Extras page only): puts a
  backup back. The first press says what it replaces (the memory card, the
  save states, the settings and the achievements here) and that the game
  restarts; press again to choose the file. The game reads it and says which
  version made it, when, and for which discs (and whether it was made while
  another disc was played: it is restored all the same, since every disc
  shares the memory card). Press a third time to restore it; moving off the
  row, or waiting a minute, keeps your data as it is. The game then restarts
  by itself on a computer, or closes on a phone (start it again), and puts the
  backup in place as it starts. What the backup does not hold stays as it is.
  If anything goes wrong while it is put in place, your data stays exactly as
  it was and a message says so. A backup from another computer or phone works
  the same; a backup made by a newer version works in an older one for the
  memory card and the settings, but its save states only load in the version
  that can resume them ([save states and versions](#save-states)).

### Character Customization

This page recolours Ico's skin, poncho, tunic and shorts, and Yorda's skin
and dress. Ico's poncho has four colour groups, so it has four rows: navy,
pink, light and dark. Every row starts at Original, the game's own colour.

On the title screen, the character is shown beside the rows, and only that
character's rows are on the page: Ico's seven, or Yorda's two. Ico comes
first; the screen takes a few seconds to load each character. Every colour
you pick shows on the model at once. In the pause menu, the page has the
rows of both characters.

- **Left and Right:** pick a colour for the row. Clothes have 24 named
  colours, from Red to Black. Skin has twelve tones, from Tone 1 (the
  lightest) to Tone 12 (the darkest), and then the same 24 named colours.
- **Square:** puts the row back to Original.
- **Switch to Yorda / Switch to Ico** (title screen only), or **L1 / R1**:
  shows the other character and its rows.
- **Right stick, L2 / R2** (title screen only): turn the model, zoom out
  and in.
- **Randomize:** gives every row a random colour. The four poncho groups
  always get four different colours. On the title screen it changes only
  the character shown; in the pause menu it changes both.
- **Reset to original:** puts every row back to Original. On the title
  screen it changes only the character shown; in the pause menu both.
- **Triangle or Back:** on the title screen, takes you back to the title
  screen and opens Options on Extras again. In the pause menu, back to
  Extras.

In the pause menu, the game behind the menu changes colour as you choose.

Each row has a small square on its right showing the colour you picked. In
the game, Ico looks a little darker than the square and Yorda a little
paler, because the game lights them.

A texture pack that has its own pictures of Ico and Yorda replaces these
colours. While a texture pack is on, the page reminds you of this.

Your choices are saved when you leave the page.

### Unused content

This page, on the title screen's Options only, opens things the makers left
on the disc that the game itself never shows. Each disc has its own: the
European disc has all four rows; the Japanese, Korean, Asian and North
American discs and the August 2001 preview have all but the attract movie,
which only the European disc carries; the June 2001 magazine demo has none
of them, so its Extras page has no Unused content row.

- **Test room: arena:** a room the makers built to try fights with the
  Shadows: an arena with Shadows, a sword and two statues. Ico is there
  alone.
- **Test room: climbing:** a room the makers built to try climbing and
  boxes, with Yorda, torches, wooden boxes and a chain. Its camera was made
  for the trolley room, so when Ico runs the view jumps between camera
  spots and his path curves; walk, or steer with the camera, to go straight.
- **Attract movie (576 lines)** (when the disc has it): a second copy of the
  film the title screen plays when you leave it alone, made for European
  televisions. The game never plays it.
- **Early show title art** (when the disc has it): pictures from the title
  screen of an early show version of the game, left on the disc and never
  shown. They open in the model viewer's list, where you pick one: the
  version mark, Press Start and the copyright line. The European disc has
  only the copyright line. Back in the list returns to this page.

The test rooms have no exit. To leave one, press Start and choose End Game:
the game goes back to the title screen and opens Options on this page
again. If Ico falls or is caught, either choice on the game over screen also
takes you back to the title screen. Nothing is saved in a test room, it does
not change your game, and achievements do not count there. You cannot save
or load a state in a test room.

## Save states

A save state keeps the game exactly as it is, anywhere, in one of four slots
for each disc. Each slot shows a picture, the area, the play time and the
date. The picture is the game as it was the moment you paused, without the
menu, in its own shape (a wide picture keeps its width). A state saved after
loading another one, before you go back to the game, gets the loaded state's
picture. One that could not get a picture shows the screen as it was when
you saved.

- **During play:** press Start and choose **Save states**, under Photo mode.
  Back on that page returns to the pause menu.
  On a keyboard, **F6** does both: it pauses the game and opens the page.
  In the pause menu F6 opens the page, and on the page F6 takes you back to
  the game. F6 does nothing on the title screen or in photo mode. F6 is the
  **Save states page** row under [Remap controls](#controls): change it
  there, or give it a controller button (on a phone too).
- **On the title screen:** choose **Continue**. Under the list of your memory
  card saves the screen shows **Square Save states**: press Square (or click
  it, or tap it). Continue is there once the memory card has a save of the
  game. Back on that page returns to the list of saves.

Slot 1 has **Quick save** written on it, full or empty: it is the slot
that the Quick save and Save state shortcuts write and Load state loads.

Choose a slot and press Left or Right to pick **Save**, **Load** or
**Delete**, then press the confirm button. Saving over a slot that is in
use, and deleting, ask you to press again within two seconds. Slot 1 can
also offer **Bring back** (see
[the shortcuts](#the-save-state-quick-save-and-load-state-shortcuts)). There is
nothing to save on the title screen, so there the page does not offer Save. A slot that cannot be loaded (it was saved on another
disc, for example) is greyed, and the line under the cards says why. A
setting never stops a state from loading: it loads with the settings you
have now, whatever they were when it was saved. The one it keeps is **Video
mode**: a state saved in the other of 50 Hz and 60 Hz plays in its own until
you restart the game. A state keeps the journey's [Difficulty](#difficulty) with it:
loading one brings back the difficulty and the knock-down count it was
saved with. On a journey with Permadeath on, save states are off: none can be
saved or loaded, and a state made on such a journey never loads. After a load the game is back on the pause menu, on **Save states**.
On Windows and Android a
state carries over to a later version of the game when the part of the game
it was saved in has not changed and the game can be sure it resumes it
exactly. On Linux, the Steam Deck and Mac count on a state resuming where it
was saved only in the version that saved it.

Until version 1.0 a save state is not guaranteed to resume where it was saved
in another version of the game. It often does; it cannot when the newer
version changed a part of the game the state was in the middle of. From 1.0
on, states are meant to keep resuming exactly in later versions.

A state that the game cannot resume where it was saved (one made by another
version of the game, or on another kind of device) still loads: the game
continues from the last checkpoint the state holds, the place a game over
would have taken you back to (the last save point, idol door or story
checkpoint you passed before saving the state), the way Continue loads a
memory card save. The line under the cards says so for such a slot, and a
message says so after the load. The difficulty comes from the state; the
play time and the settings a memory card save keeps (the screen effect and
Players) come from the state when the game can find them in it, and stay as
they are otherwise. Nothing is written to your memory card. Such a load
works from the pause menu and the title screen: F9 during play asks you to
pause first. A state from another disc or a Permadeath journey is refused,
and a state saved in a new game before its first checkpoint, or one whose
checkpoint the game cannot find, has nothing to continue from; the message
then says so. A state made before states kept
their difficulty takes the gameplay rows it was made with as its difficulty.
Your
achievements keep counting as before and are not taken back by a load, nor
by going back after one. The states are kept in the `states` folder of your
[user folder](PORTABLE_MODE.md#where-your-saves-are), apart from your memory
card saves.

### The Save state, Quick save and Load state shortcuts

All three use slot 1. On a keyboard they are F5, F7 and F9 at first; each is
a row of [Remap controls](#controls), where they can have another key or a
controller button (on a phone too, with a controller).

**Save state** saves in the pause menu, at once. During play it saves nothing:
a message tells you to pause first, or to use Quick save.

**Quick save** works in play and in the pause menu, and never asks first. In
play the picture stands still for a moment while the state is saved, and the
game goes on by itself. The pause menu does not show, and what you hold down
goes on in play without touching it. If the disc or the memory card is busy
just then, the game stands still a little longer, up to about a second, and a
message says so if it still could not save. Where the game cannot be paused (during a
scene or a movie, on the title screen, in photo mode) nothing is saved and a
message says so. On a journey with Permadeath on nothing is saved either.

If F7 already does something else in your settings, it goes on doing that,
and Quick save has no key until you give it one.

When Quick save finds a state in slot 1, that older state is kept aside. To
get it back, open the **Save states** page, choose slot 1 and press Left or Right
until it says **Bring back**. The two states change places, so choosing it
again undoes that too. One older state is kept: the next Quick save replaces
it. Save state and the Save states page write over slot 1 without keeping the
older state. If the older state cannot be kept (its file cannot be moved),
the new one is saved all the same and there is no Bring back. Deleting slot 1
deletes both. The kept state is not one of the four slots, and a
[backup](#extras) leaves it out.

**Load state** loads slot 1 at once, with no question, so trying a hard part
again is always one press. If you pressed it by mistake, **press it again
while the game is still paused after the load**: you are back where you were,
even if you had not saved. There is no hurry, as it works for as long as you
stay in that pause; a short message after the load says so.
Once you play on, the message is gone and Load state loads slot 1 again, and the moment
from before the load is gone. It is also gone when you close the game or load
a state from the Save states page. That page does not show it: only Load
state brings it back. On a device that is short of memory the load works as
always but cannot be taken back; the message then leaves that part out. If
the state continued from its last checkpoint instead, the game comes back in
play once the area has loaded, a message says when you can press Load state
again, and you have ten seconds from then.

Loading from the Save states page works as before and cannot be taken back:
the page shows each state's picture, area and date before you choose.

## Photo mode

Photo mode is a row in the pause menu during play. The game stays paused
while you move a camera around and save pictures, and the picture is
drawn from the camera with every effect the game has. The glowing trails
behind the shadow creatures' eyes stay with the eyes as the camera moves.
[The photo mode controls](CONTROLS.md#take-a-photo).

## Save a picture for a bug report

**Save a picture for a bug report** is the row just above Developer
on the Options menu's first page. It is always there, and you do not need
Developer mode for it. It saves what is on the screen 3 seconds after you
press it, so leave the menu right away. It goes into the `dumps` folder, whose
full path the line under the row shows, as
two `.png` pictures (the frame the game drew, and one ending in
`-present.png` as your screen showed it) and a `.zip` file that also holds
the log, with a list of what the area contained up to that moment and what
was left out of its pictures; attach the `.zip` to your report. It is the same as F12 on a
computer, and it is how a phone or a handheld makes one. On a computer it also writes the game's
copy of the game from about when you entered the room, with the buttons pressed since then, into
the save states folder
([which files, and when to attach them](TROUBLESHOOTING.md#save-a-picture-of-a-problem)).

## Developer mode

**Developer** is a row on the Options menu's first page, just above Back. Developer mode is its first row (Options > Developer > Developer mode).

Developer mode brings back the menu the game's makers used while they built
it: while it is on, Select opens it. Leave it off for normal play. While it
is on, you cannot earn achievements, and they stay off for the rest of that
game even after you turn it off, until you go back to the title screen. A
game you save in that time keeps them off when you load it again, until
you start a New Game.

With Developer mode on, five more rows show up under it on the same page:
two for people who make packs, the game's own debug menu, a switch that keeps
the values you change there, and a way to move Ico about freely:

- **Dump textures** saves every texture as a picture file when the game
  loads it. [More](TEXTURE_PACKS.md#make-a-texture-pack).
- **Dump models** saves every model piece as a 3D model file when the game
  draws it. [More](MODEL_PACKS.md#make-a-model-pack).
- **Debug menu** opens
  the game's own debug menu, made for the people who built the game. Options
  closes and the menu opens over the game, or over the title screen if you
  came from there; it works as the Select button opens it in Developer mode.
  Switches achievements off. A save state made with Developer mode on and
  loaded with it off also switches them off until you restart the game, and
  some of the menu's settings stay as the state had them until then. What
  is in the menu: [The debug menu](#the-debug-menu).
- **Keep stage settings between areas** is Off or On. Off, every area starts
  with its own light, shadows, fog and picture settings, as the game was made.
  On, the values you change in the debug menu's
  [Stage Setting](#keep-your-values-in-the-next-areas) stay when the next area
  loads. It works on every disc, and only while Developer mode is On.
- **Free movement** is Off or On. On, pressing L2 (Z on the keyboard) hands
  Ico to the sticks, as the people who built the game moved him about to test
  it: the left stick moves him over the ground, the right stick moves him up
  and down, L3 (V on the keyboard) sets him on the floor under him, and
  letting go of L2 after that gives him back. While it is On, L3 belongs to
  it, so [Look at Yorda](CONTROLS.md#play-with-a-gamepad-a-keyboard-or-a-mouse)
  waits until you turn it Off. Switches achievements off while it is On. While it is On, **Invert camera up/down** is set aside, so
  pushing the right stick up always moves him up. It works on every disc,
  and only while Developer mode is On.

### The debug menu

Turn on Developer mode, then choose **Options > Developer > Debug menu**, or
press **Select** while you play (on a touch screen, the Select button at the
top in the middle). The menu shows **DEBUG MENU**, the disc's build date and
the makers' list of fixed bugs. **Up** and **Down** move the cursor (the
highlighted row is red, which can be hard to read on a bright or red
picture), **Circle** opens a row, and **Cross** goes back one step
(press it again, or Select, to close the menu). These buttons are the same on
every disc. The game keeps running under the menu and keeps reading the
controller, so the D-pad and Cross also move and act for Ico while you use
it. On the title screen the title waits while the menu is open: the opening
movie does not start under it, as when you are in Options. Files the tools
write go in the `dev` folder of your
[user folder](PORTABLE_MODE.md#where-your-saves-are).

Every disc lists its own rows first, in the order its PS2 build had them.
Where another disc's build had a row this disc's did not, and that row works
on this disc, it comes after a line that reads `------ other discs ------`;
the cursor steps over the line.

- European, Japanese, Korean and Asian discs: 27 rows, all their own.
- North American disc and August 2001 preview: 26 rows, all their own. Hint
  Start is not there: those discs have no hints.
- June 2001 demo: its own 25 rows, the line, then Tsuresari Time Zero from
  the other discs.

The rows, from the game's code. Every row has been tried on the port on the
European and North American discs; on the June 2001 demo the lists, Stage
Select and Debug Mode have been tried. Rows that use the second controller
are noted below.

- **Debug Mode**: a page of the makers' switches (the frame step, the debug
  text, collision and character displays, enemy behaviour and more). Left
  and Right change the highlighted one. Each disc lists its own switches in
  its own order: 76 on the European, Japanese, Korean and Asian discs, 69 on
  the North American disc, 67 on the August 2001 preview and 62 on the June
  2001 demo. After them, on every disc but the June demo, the
  `------ other discs ------` line and DebugZoom, the demo's camera zoom
  row, which works on every disc. DebugZoom shows how far the camera is
  zoomed: 100 % at rest, climbing toward 300 % while you hold R2 to zoom in.
  Left and Right nudge it, but the camera moves it straight back, so it does
  not stay where you set it (the June 2001 demo's own row does the same).
  The other discs' other
  switches are not added: the disc has no code that reads them. Triangle
  saves the disc's own switches to the file `thisIsYourDebugOption` in the
  dev folder, laid out as the disc's own build wrote it (DebugZoom is not
  saved). With `debug_option` set in the `[dev]` part of the settings file,
  the game reads that file at start-up; a file that does not hold exactly
  this disc's list, such as one from another disc, sets nothing.
- **Free Camera**: the makers' free camera, which stays where it is until
  you move it. Right stick turns it (with R2 held, up and down raise and
  lower it), left stick moves it, the D-pad's four directions set its speed
  (1 to 4), and Select ends it. The makers moved it with a second
  controller; with no second controller connected (and Keyboard for player
  2 off), your controller, keyboard or touch screen does it and Ico stands
  still until you press Select. On a touch screen the sticks work as in
  play: put a finger down on the stick's side of the screen and slide it;
  a finger that does not move does not push the stick. With a second
  controller, that one moves the camera, as on the makers' kit. In places where the game moves the camera
  along its own path, **Ignore cutscene cameras** (Debug Mode's
  IgnoreDemoCamera) has to be on for the free camera to take over; the June
  2001 demo's build has no such switch.
- **Stage Select**: a list of the disc's areas; Circle takes you to the one
  you pick. Some rows name areas the disc does not hold (the 2001 show's
  sample areas and some unused areas); those show NOT ON THIS DISC and
  Circle does nothing there.
- **Target Object**: a list of the things in the area, to pick one for the
  other tools.
- **Stage Setting**: the tools for each area's light, shadows, fog and
  picture (below).
- **Way Test**: the editor for the paths characters follow (make, pick,
  delete and insert points, play a path, quick save and load, save as text).
- **Camera Editor**: the makers' editor for each area's fixed cameras. It
  opens on the list of the area's camera groups. Up and Down choose a group,
  Circle edits it (Up and Down choose a value, Left and Right change it),
  Square goes to the group's camera points (Circle edits one; the sticks
  move the camera and what it looks at, R2 held for up and down), Triangle
  goes back a step and, from the group list, leaves the editor; Select
  leaves it from any page. Leaving puts the game's own camera back, and the
  debug lines on the screen go if they were off before. Your changes
  are used by the area's camera when you leave, until the next area loads.
  R3 saves the edited cameras to the dev folder. Like Free Camera it takes
  your controller when no second controller is connected (Ico stands
  still); with a second controller, that one runs it.
- **Motion Viewer**: plays the characters' animations. Circle on a kind of
  character the area does not have does nothing.
- **Effect Tool**: the makers' tool for the effects.
- **TextureList**: a list of the textures in memory.
- **Snap Shot**: saves a picture of the screen in the dev folder's
  `screenshots` folder, at the size Debug Mode's SnapSize sets (None saves
  nothing).
- **Memory Card**: the makers' memory card menu (load, save and more). It
  works on the game's memory card, so a wrong choice can overwrite a save.
- **STAFF ROLL TEST**: starts the closing credits.
- **ADPCM TEST**: a list of the disc's voice and music streams; Circle plays
  one and goes back to the menu. Every disc's list names streams it does
  not hold (entries 2 to 5, the 2001 show's, and 72 entries on the June
  2001 demo); those show NOT ON THIS DISC and Circle does nothing there.
- **SE TEST**: a list of the game's sound effects; Circle plays one at Ico
  (where Ico is not there, such as the title screen, it plays without a
  place), and leaving the list stops them.
- **REVERB TEST**: Up and Down set the sound's echo, 0 to 100 %.
- **Game Over** and **Ending Demo**: in the discs' builds these do nothing
  you can see: the game closes the menu and opens its list again at once.
- **BackStage Test**: runs what happens away from Ico as if a very long time
  had passed; the menu stays up.
- **LoadINFO**: how much of each kind of file the game has loaded, for all
  areas and for this one; Triangle marks the current amounts.
- **Chara Info**: a list of the characters in the area; the one you pick
  shows its state.
- **Pad2 Control**: picks a character for the second controller to move
  (it needs a second controller, or Keyboard for player 2).
- **DispBox** and **DispBall**: a box or a ball drawn at Ico, whose place and
  size the rows change.
- **Collision Test**: a line from Ico and what it hits; the sticks move it.
  With no Ico in the area, the line starts at the middle of the area
  instead.
- **Hint Start** (European, Japanese, Korean and Asian discs): the hint
  Yorda is waiting to give starts now.
- **Tsuresari Time Zero**: when Ico has left Yorda behind, the wait before
  the Shadows come for her ends at once.

While an area is loading (after Stage Select, a door, a film or a loaded
game), the tools wait: the menu shows AREA LOADING and the tool's name in
grey, and the tool does nothing until the new area is there, then opens. A
tool that was already open when the area began to load goes back to the
menu's list once the new area is there; choose it again to use it on the
new area. Debug Mode and LoadINFO keep working while an area loads.

**Stage Setting** holds the tools the people who built the game had for setting
up each area's light, shadows and fog. Every disc lists its own rows first:

- European, Japanese, Korean and Asian discs: 11 rows, all their own: Light
  Tool, Shadow Tool, Fog Tool, Film Noise 1 to 4, Other Settings, Load
  Settings, Save Settings and UnLock Quit.
- North American disc, August 2001 preview and June 2001 demo: their own 6
  (Light Tool, Shadow Tool, Fog Tool, Other Settings, Load Settings and Save
  Settings), the line, then UnLock Quit from the other discs. Film Noise 1 to
  4 are not there: they set up the Film effect you get after finishing the
  game, which those discs do not have.

To open it, press Down to Stage Setting and press Circle; Fog Tool is the
third row, open it with Circle too. In every tool, Up and Down choose a row,
Right and Left change its value (hold to keep changing it), and Cross goes
back one step. The picture changes as you change a value, and your changes
last until the next area loads, unless you
[keep them](#keep-your-values-in-the-next-areas).

- **Light Tool** and **Shadow Tool**: the area's lights and shadows. Light
  Tool is left with Select, as its header says, not Cross.
- **Fog Tool**: Fog On/Off; Fog Color R, G and B, the fog's colour; Fog
  Color A, how thick the fog is at its thickest; Fog Offset A, a light veil
  of the fog's colour over the whole picture; Fog Near and Fog Far, where the
  fog starts and where it is at its thickest; and Fog Strength, how strong
  the fog is overall. The fog shows only while Options > Effects > Fog is on.
- **Film Noise 1 to 4**: the four looks of the Film effect: tint, grain,
  motion blur and softening.
- **Other Settings**: the area's tint, zoom, texture filtering, picture
  effects, depth of field, motion blur and softening (21 rows on the
  European, Japanese, Korean and Asian discs, which add the hand camera's
  limits, the cutscene zoom and the film grain's size; 17 on the 2001
  discs).
- **Save Settings** keeps the area's settings in a file in the dev folder
  (`dev/object/stagesetting/`, one file for each area), and **Load
  Settings** puts them back; the game itself never reads that file. On the
  European, Japanese, Korean and Asian discs it also adds a line to
  `change.txt` there saying when the area was saved; the other discs' builds
  do not keep that file.
- **UnLock Quit**: loads the area's saved settings and marks the area as
  free for anyone to edit (the makers shared their settings files): it
  writes a `.lock` file for the area there.

#### Keep your values in the next areas

Turn on **Options > Developer > Keep stage settings between areas** before
you change anything. From then on, every value you change in Light Tool,
Shadow Tool, Fog Tool, Film Noise 1 to 4 and Other Settings, or bring in with
Load Settings, is used in every area you go to.

- Only the values you changed are kept. Everything else stays each area's
  own, so if you change only the fog's colour, each area keeps its own fog
  distance.
- To let go of all your values, turn the row Off. This always works: the area
  you are in keeps its look, and the next one loads as the game made it.
  Turning Developer mode off does the same.
- To let go of one value, set it back to the number this area has of its own.
  In the areas after the one you changed it in, the tool shows your value, not
  the area's; the area's own number is in the log file (`logs/ico-pc.log`), on the
  line for that value after `the area's own`. Triangle in Other Settings and
  Film Noise sets the makers' standard number, which is often not the area's.
  In an area you reached by loading a save state, a value you had already kept
  cannot be let go this way: do it in the next area, or turn the row Off.
- A number that is the same as this area's own cannot be kept from here. Set
  it in an area where it is different.
- Load Settings, UnLock Quit and LOCK OTHER EDITING all read the area's saved
  settings file, so every value in it that differs from the area's own is kept
  too.
- The title screen and the model viewer (Extras) keep their own look. Your
  values are back in the next area.
- Some areas change their own picture while you play (a blur in a cutscene,
  for example). Those changes still happen, and your value is back in the
  next area.
- New Game keeps your values. Closing the game forgets them; the row itself
  stays as you set it.
- Loading a save state shows the area as it was when you saved the state.
  Values you kept since you started the game come back in the next area; a
  save state does not hold any.
- A bug report does not hold them either. If you send one while you use this,
  write down the values you changed, or turn the row Off and make the problem
  happen again first.

## The pause menu's journey panel

The pause menu shows your journey on the right, beside the menu: the play
time, the area and the difficulty, then deaths, how often Yorda was taken,
saves and enemies defeated. The **Difficulty** line shows the mode the
journey was started with, the knock-down count when there is a limit (as
`2 / 3`: knock-downs so far, and the limit) and the word Permadeath when it
is on; Options > Gameplay > Difficulty shows the rules in full
([Difficulty](#difficulty)), Mirror mode and New Game+ among them. The
**Area** line shows where the game has a name for the area you are in.

A save that has no count of saves and enemies keeps those two lines
hidden until you start a New Game.

## Starting a New Game

**Difficulty**, **Mirror mode** and **New Game+** are not in Options. When you
start a New Game, the screen after the Vibration question has three rows:
**Difficulty**, **Customize** and **Start**. Up and Down move between them,
Left and Right pick the difficulty, Cross on Customize opens it, and the
Start row (or the Start button on any row) begins the game. Triangle goes
back to the Vibration question. Mirror mode and New Game+ are rows of
Customize, whatever the difficulty.

- **Difficulty** is Easy, Normal (the game as it shipped, and what the screen
  starts on) or Hard. It shows **Custom** once Customize has made a mix that
  matches none of the three. The line under the row says what the mode does.
  What each mode changes, every row of Customize, the knock-down limit and
  Permadeath are under [Difficulty](#difficulty). The choice stays with that
  save and cannot be changed once the journey has begun.
- **Customize** opens the Shadows, Combat and Rules pages and the Mirror mode
  and New Game+ rows. Nothing on them is kept until you start the game, and
  Back returns to this screen. Going back to Easy, Normal or Hard replaces
  the rows of the three pages; going back to Custom brings your own rows
  back. Changing the difficulty never changes Mirror mode or New Game+, and
  changing those two never changes the difficulty.
- **Mirror mode** (under Customize) plays the whole game flipped left to
  right. The sticks and the D-pad both walk the way you press, and in the
  menus, on the save and memory card screens and on the screens after the
  ending, left and right on the stick and the D-pad move the way you press.
  It starts Off.
- **New Game+** (under Customize) plays a second journey. On the European,
  Japanese, Korean and Asian discs it is the one the PS2 gives you after you
  finish the game: Yorda's words are translated, and the ending and some
  items change. It starts On when you begin from a finished game's save, and
  Off otherwise. You can change it either way. When you begin from a
  finished game's save, Difficulty starts with that save's rules. The North
  American disc, the August 2001 preview and the June 2001 demo have no
  second journey on the PS2 and never keep a note that you finished the
  game, so there New Game+ always starts Off and this row is the only way
  to play one. A New Game+ journey stays one when you save it and continue
  later, even after closing the game, and a first journey's save continues
  as a first journey. Since those discs never show Yorda's words in
  English, only a translation by players shows them, in a New Game+
  journey ([Language](#language)).

Two things follow from that choice. If you turn New Game+ On before you
have finished the game, the ending does not offer to save a finished game.
If you turn it Off
after finishing, Film effect and Players are not in Options for that
journey. All of these choices stay with that save.

## Settings you can only change in a file

A few settings are not in the menu. The game keeps all its settings in a
text file named `config.toml`, in the same folder as your saves
([where that is](PORTABLE_MODE.md#where-your-saves-are)). To change one:

1. Close the game.
2. Open `config.toml` in a text editor, such as Notepad.
3. Find the line, change the value after the `=`, and save the file.

Most lines have a short note above them saying what they do. Lines that
start with `#` are notes, or settings switched off. To switch one on, delete
the `#` at the start of its line.

If your `config.toml` has no such line, add it under the heading shown
below in square brackets. If the file has no such heading either, add the
heading on its own line first.

Under `[photo]`, for photo mode:

| Line | What it does |
| --- | --- |
| `stick_speed = 1.0` | How fast the camera moves, turns, tilts and zooms. `0.5` is half as fast, `2.0` twice as fast. |
| `invert_y = false` | `true` swaps up and down when you look around, with the stick or the mouse. Photo mode does not follow Invert camera up/down in the Options, and the old Invert mouse up/down is not carried over to this line: if you had it on, set this to `true` to keep photo mode's mouse the way it was. |
| `hide_ui = false` | `true` opens photo mode with its help panel hidden. Square in photo mode changes this for you. |
| `film_effect = 0` | The Film effect photo mode opens with: `0` is off, `1` to `4` are the game's four looks, `5` is Deja vu (the grainy veil and the film scratches of Ico's vision). The D-pad Right button in photo mode changes this for you. |
| `png_dir = "screenshots"` | The folder your pictures go in, inside the folder with your saves. |

Under `[video]`:

| Line | What it does |
| --- | --- |
| `window_mode = "windowed"` | The Window mode row: `"windowed"`, `"borderless"` or `"fullscreen"`. If the file has no `window_mode` line, the game reads its `fullscreen =` line instead: `true` is Fullscreen, `false` is Windowed. |
| `effect_glow = true` and the five other `effect_` lines | The six switches of the Effects page. |
| `effect_glow_mode = "original"` | How the glow is made for the frames shown between the game's own: `"original"` or `"smooth"`. It only matters above Frame rate Original, with `effect_glow = true`. The Enhanced Preset writes `"smooth"`. A file without this line gets `"smooth"` when its Display rows are the Enhanced Preset's, and `"original"` otherwise. |
| `effect_motion_blur_mode = "original"` | How Motion blur moves while it is on: `"original"` or `"smooth"`. `effect_motion_blur = false` is Off whatever this says. |
| `effect_motion_blur_strength = 100` | The Motion blur strength row: `10` to `100` in steps of 10. Lower values make the trail fade faster; `100` is the PS2's. A number between the steps is rounded to the nearest step. |
| `effect_water_sharp` | Not used: the reflections in water, and the picture seen through the Queen's barrier, are always drawn as sharp as the rest of the picture, so there is no Water reflections row. A file that has this line keeps it, and the game ignores it. |
| `crt = false`, `crt_mode = "consumer"`, `crt_strength = 1.0` | The CRT filter and CRT strength rows. `crt_mode` is `"scanlines"`, `"consumer"`, `"trinitron"`, `"pvm"` or `"shadow"`. `crt_strength` goes from `0.0` to `1.0`. |
| `crt_scanlines`, `crt_mask`, `crt_halation`, `crt_bloom` | Fine tuning of the CRT filter, each from `0.0` to `1.0`: how strong the dark lines are, how strong the fine pattern of dots or stripes is, how much glow surrounds bright spots and how much bright areas spread softly. A line that is missing, or a negative number, keeps the chosen style's own value. |
| `crt_curvature` | How much the screen bulges, from `0.0` to `0.25`. Missing keeps the style's own value. |
| `backend = ""` | The Graphics API row of the Graphics page: empty is Automatic, or `"vulkan"`, `"opengl"`, `"opengles"`, `"d3d12"` or `"d3d11"` where your download has it. Used from the next start. [Choosing the renderer](#choosing-the-renderer). |
| `adapter = ""` | The Graphics card row of the Graphics page: empty is Automatic, or a graphics card's name exactly as the row shows it. Used from the next start. [Choosing the graphics card](#choosing-the-graphics-card). |
| `gpu_driver = ""` | Android only. The Driver row of the Graphics driver page: empty is the phone's own driver. The game also writes a `gpu_driver_failed` line when a driver did not start. [About Android](ANDROID.md#using-a-different-graphics-driver). |
| `show_fps = false` | The Frame rate counter row on the Display page. `true` shows the frames per second in the top-left corner of the screen. |
| `downsample = "off"` | The Downsampling row on the Picture page: `"off"` or `"box"` (To original size). |
| `upscaling = "off"` | The Upscaling row on the Picture page: `"off"`, `"fsr1"` (FSR 1.0) or `"fsr3"` (FSR 3.1, where your graphics card can run it; otherwise it is drawn as Off and the word is kept). |
| `upscaling_quality = "native"` | The Upscaling quality row, for FSR 3.1: `"native"` (Native AA), `"quality"`, `"balanced"` or `"performance"`. |
| `upscaling_sharpness = 80` | The Sharpness row under Upscaling: 0 to 100. |
| `model_pack = true` | The Model pack row on the Picture page. `false` shows the game's own models. |
| `dump_models = false` | The Dump models row on the Developer page. Only works with Developer mode on. |
| `effects_depth = true` | Lets an effects program such as ReShade see how far away things are. [About ReShade](RESHADE.md). |
| `texture_pack_budget_mb`, `texture_pack_precache`, `texture_pack_cache_mb` | How much memory a texture pack may use. [About texture packs](TEXTURE_PACKS.md#if-the-pack-uses-a-lot-of-memory). |

Under `[input]`, for the camera, vibration and the button pictures:

| Line | What it does |
| --- | --- |
| `mouse_camera = true`, `mouse_sensitivity = 1.0` | The Mouse camera and Mouse sensitivity rows of the Controls page. |
| `camera_invert_x = false`, `camera_invert_y = false` | The Invert camera left/right and Invert camera up/down rows of the Controls page: `true` turns the camera the other way, for the controller, the touch screen, the mouse and the keys. |
| `mouse_invert_y` | The old Invert mouse up/down row. The game still reads it as `camera_invert_y` when that line is missing, and never changes it. Once you change Invert camera up/down, the game writes `camera_invert_y`, which counts from then on. |
| `mouse_camera_speed = 1.0` | The Mouse camera speed row, from 0.5 to 10. 10 is Instant. |
| `mouse_full_range = false` | The Mouse camera range row. `true` is Full. |
| `mouse_return = true` | The Camera swings back row. |
| `mouse_hold = 0.75` | How many seconds the mouse must stay still before the camera swings back behind Ico. |
| `rumble = true` | `false` stops all vibration: a gamepad's rumble and, on a phone, the phone's own. |
| `light_bar = true` | The Light bar row of the Controls page: `false` and the game never changes a controller's light. |
| `button_pictures = "auto"` | The Button pictures row: `"auto"`, `"playstation"`, `"xbox"`, `"nintendo"`, `"wii_classic"`, `"gamecube"`, `"joycon"` (Sideways Joy-Con), `"ouya"`, `"dreamcast"`, `"first_xbox"`, `"psp_vita"`, `"wii_remote"` (Wii Remote + Nunchuk), `"wii_classic_pro"` (Wii Classic Controller Pro), `"n64"` (Nintendo 64), `"xbox_one"` (Xbox One / Series), `"stadia"`, `"luna"` (Amazon Luna), `"fire"` (Amazon Fire), `"ps4"` (PlayStation 4 / 5) or `"shield"` (NVIDIA SHIELD). Any other word counts as `"auto"`. |
| `trigger_stages = false` | The Trigger stages row. `true` turns it on, also while the row is hidden because no controller with analog triggers is connected. |

Under `[game]`:

| Line | What it does |
| --- | --- |
| `achievements = true` | The Achievement pop-ups row. |
| `circle_back = true` | The Circle goes back row. |

Under `[characters]`, for the Character Customization page. A line that is missing means
Original:

| Line | What it does |
| --- | --- |
| `ico_skin`, `yorda_skin` | `"original"`, a skin tone, `"tone1"` (lightest) to `"tone12"` (darkest), or one of the colour names in the next line. |
| `ico_poncho_navy`, `ico_poncho_pink`, `ico_poncho_light`, `ico_poncho_dark`, `ico_tunic`, `ico_shorts`, `yorda_dress` | `"original"` or a colour name: `"red"`, `"crimson"`, `"rose"`, `"pink"`, `"magenta"`, `"plum"`, `"violet"`, `"indigo"`, `"navy"`, `"blue"`, `"sky"`, `"teal"`, `"cyan"`, `"green"`, `"moss"`, `"olive"`, `"gold"`, `"orange"`, `"rust"`, `"brown"`, `"sand"`, `"white"`, `"grey"` or `"black"`. |

A value the game does not know counts as Original.

On Android, under `[paths]`:

| Line | What it does |
| --- | --- |
| `keep_image = false` | `true` keeps the copy of your disc image that the first start makes. On Android, a line `keep_image=1` in `ico-pc.ini` works as well. [About Android](ANDROID.md#the-first-start). |

## Choosing the renderer

The game draws with Vulkan unless you tell it otherwise. The easy way to choose is the
**Graphics API** row on the [Graphics page](#graphics) of the Options menu (Options > Graphics,
under Effects); the page only shows when your download can draw in more than one way. The
settings file does the same. The names are:

| Name | What it is | Downloads that have it |
| --- | --- | --- |
| `vulkan` | Vulkan, the normal choice | All |
| `opengl` | OpenGL 4.3 or later, or OpenGL 4.2 with the additions the game needs (the log names any that are missing), for a graphics card or driver with no Vulkan. Checked on a software renderer, and started on one older Intel graphics chip, where getting ready took minutes; please tell us how it goes. | Windows and Linux |
| `d3d12` | Direct3D 12 | Windows |
| `d3d11` | Direct3D 11. Not tried on any computer yet: it may not start, or may draw wrongly. Please tell us how it goes. | Windows |
| `opengles` | OpenGL ES 3.2, or OpenGL ES 3.1 with the additions the game needs, for a phone or device whose Vulkan driver gives trouble. Automatic takes it only on Linux, as its last try when neither Vulkan nor OpenGL starts; on Android it is never chosen for you. Listed in the row only on a device that can run it. On the one phone it has been tried on (a Pixel 4 XL) it runs slower than Vulkan; not yet tried on phones with Mali or PowerVR graphics or on a Linux device. Please tell us how it goes. | Linux and Android |

**Automatic** (the empty choice) starts with Vulkan. If Vulkan does not start at all (no Vulkan
driver, or a graphics card the game cannot use with it), it goes on with Direct3D 12 on Windows,
then with OpenGL, whichever your download has. On Linux, if OpenGL does not start either, it
goes on with OpenGL ES, so a system that offers only OpenGL ES still gets a picture; the Graphics
API row then shows OpenGL ES as what is in use, and the log says why each one before it did not
start. It never picks Direct3D 11, and never OpenGL ES on Android. On Windows, after a
crash of the graphics driver, the game may also start itself again with Direct3D 12.

**OpenGL ES** is a choice you make yourself on Android, and on Linux unless Automatic had to take it. Shortly after each start the
game checks, off screen, whether the device's OpenGL ES can run it, and lists OpenGL ES in the
Graphics API row only when it can; the answer is remembered until the graphics driver changes.
The log says what it found in a line that starts with `window: OpenGL ES on this device:`, and
when it cannot run, which of the game's needs are missing. The first start with OpenGL ES takes a
while to prepare the game's graphics; the game keeps what it
prepared, so later starts are quicker. If OpenGL ES does not start, the game goes back to Vulkan
with a message, and the setting stays as you chose it.

To choose in the file, open `ico-pc.ini` in the `x64` folder, beside `ico_pc_x64.exe`, with
Notepad and add a line with the name you want,
for example:

```
backend=opengl
```

On any computer, the same works as `backend = "opengl"` under `[video]` in `config.toml`
([where that file is](#settings-you-can-only-change-in-a-file)).

Start the game; a line near the top of `logs/ico-pc.log` that starts with `window:` then names
it (`OpenGL`, `OpenGL ES`, `D3D12` or `D3D11` instead of `Vulkan`), and a line `window: Graphics API ...`
says whether you chose it or the game did. A switch with Apply adds a line
`window: Graphics API ... applied from the menu`, and one that says whether you kept it. If a
choice does not start, pick Automatic in the row, or delete the `backend` line, to go back to
Vulkan. If the name you wrote is not in your
download, the game says so in the same file and uses Vulkan.

## Choosing the graphics card

Many laptops, and some desktop computers, have two graphics cards: a fast one, and a slower one
built into the processor that saves power. The game picks one by itself and always the same one:
the fast card when there is one. The first lines of `logs/ico-pc.log` name every card the game
found and the one it uses (a line with `devices:`).

To pick another card, use the **Graphics card** row on the [Graphics page](#graphics) of the
Options menu. It shows Automatic or the name of the card you picked; Apply switches at once, or
the choice is used from the next start. The row only shows when there are two or more cards the
game can use.

On Windows, the graphics setting for each app (Settings > System > Display > Graphics, or the
NVIDIA and AMD control panels) does not change the card the game uses: the game chooses for
itself, so the Graphics card row is the way to choose. A card that draws in software only (such
as the Microsoft Basic Render Driver) is never offered; the game only uses it when nothing else
works.

In the file, the same choice is `adapter = "..."` under `[video]` in `config.toml`
([where that file is](#settings-you-can-only-change-in-a-file)), with the card's name exactly as
the row shows it, or `adapter=...` in `ico-pc.ini`. An empty name is Automatic. If the name is
not one of your cards (after a new graphics card, or when the name belongs to another Graphics
API), the game says so in the log and uses Automatic. With OpenGL the system picks the card, so
the row is not shown while the game draws with OpenGL.
