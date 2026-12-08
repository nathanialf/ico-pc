## New

- Options > Controls > Trigger stages: with a controller whose triggers are analog, a light pull of L2 or R2 counts as the button (the camera zooms as soon as you start to pull R2), and pulling a trigger all the way down becomes a second button you can give any action under Remap controls, where it shows as L2 (full) or R2 (full). Off by default; the row shows only while such a controller is connected.
- Remap controls can now use a controller's extra buttons, such as a share, capture or microphone button or a GameCube controller's trigger clicks. They show as Extra 1 to Extra 6 and do nothing until you give them an action.
- A PlayStation 4 or PlayStation 5 controller's light now follows the game: soft white while Yorda is with Ico, bright white while he holds her hand, dim amber while she is away from him, a slow red pulse while she is carried off, a red flash when Ico is hit, a white swell when you save on a couch, a flickering blue-white while the idols open a door, and a fade to dark at a game over. Options > Controls > Light bar turns it off; the row shows while such a controller is connected. On Linux this needs Steam's controller rules, and on Android a phone that lets games colour the controller's light.
- On a PlayStation 5 controller, with Options > Controls > Trigger stages On, a trigger whose full pull has an action now pushes back from about a fifth of its pull and gives way just before the full pull. It is cleared when you quit, turn Trigger stages Off or take the action off the full pull. Not on phones or tablets; on Linux it needs Steam's controller rules. It has not yet been tried on a real controller.
- RetroAchievements works on Android, macOS and iOS as well as on Windows and Linux. On Android the game now has internet access, which Android gives at install without asking; it is used only for RetroAchievements, and only once you sign in.
- Options > RetroAchievements: sign in with your RetroAchievements account to earn its achievements for the European disc as you play (casual mode only). The fields type with your device's own keyboard (on a phone its keyboard opens, with its own paste); a computer with no keyboard gets an on-screen grid. Nothing is sent over the internet unless you sign in; the page says what is sent.

## Fixed

- Android save states made with v0.12.1 now resume where they were saved, as those of earlier versions do; until version 1.0 a state from another version may still go back to its last checkpoint.
- An attempted fix for the game freezing for a few seconds as you enter some rooms when the game's folder is on a network drive.
- After a renderer change under Options > Graphics that took longer than 10 seconds (OpenGL on some older Intel graphics took over three minutes), the game no longer goes back to the old renderer while you are not looking: the "Keep these settings?" countdown now waits for your first button press before it starts.
- A change to OpenGL under Options > Graphics no longer gives up and goes back to the old renderer while the graphics driver is still busy preparing a large shader for a minute.
- On OpenGL, a glow speed-up that a start-up check turned off now works.
- The log's line every 10 seconds no longer shows counts in the billions after a change of renderer.
- On OpenGL, the log now says whether the graphics driver keeps its prepared shaders between runs, to help find why some computers prepare them again on every start.
