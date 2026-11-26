## New

- Two players on one keyboard: with Players set to 2, turn on Options > Controls > Keyboard for player 2 and give Yorda her own keys under Remap controls (its new Player row switches between Ico's controls and Yorda's keys). While the row is on, a key given to Yorda does not move Ico. It starts off, and Yorda has no keys until you give her some.
- L3 and R3 on the touch screen: an L3 button beside the stick appears while Look at Yorda is on Hold or Toggle, and an R3 button above Square while Camera reset is on, so both work on a phone without a controller. A quick tap is enough. With both options off the touch buttons look as before, and Edit layout can move the two buttons like the others.
- LS and RS pictures for the stick presses with the Xbox and Nintendo button pictures, on the touch screen's L3 and R3 buttons and in photo mode. The Wii Classic Controller has no stick buttons, so L3 and R3 stay words there, as with the PlayStation pictures. The pictures are by MesaBlack.
- Problem reports and the log now keep a diary of what happened in the game: each room entered, each time a Shadow carried Yorda off (how long, how far, how much it turned and how it ended), each fight, fall and save, and the game settings in force with where each came from. Nothing about how the game plays changes.

- When the graphics stop or the game closes by itself, the files it saves for a problem report now say more about what was being drawn, also when it happened during the checks the game makes as it starts. On Android they also hold the phone's own messages about the game from those moments, and the message the game shows says how to add the phone's own bug report, the only place the graphics driver's own record of the problem is kept.

## Fixed

- An attempted fix for the drop in frame rate at the Waterfall's bridge on the Steam Deck: a check that cost more time than it saved on this kind of device is now measured while you play and left out where it does not pay.
- An attempted fix for the frame rate falling to about half (60 to 30 a second at the Waterfall on the Steam Deck) when each picture takes only a little longer than usual with Frame rate set above Original: the extra pictures between the game's own frames are now kept whenever they fit in the game's frame, so the frame rate goes down a little at a time instead of all at once, and the game keeps its own speed.
- An attempted fix for the Steam Deck (and other Linux systems running the AppImage): closing the game no longer ends with an error report when the game's own files are taken away while it closes, after your saves were written.
- On some Android phones with a Mali-G52 graphics chip, v0.11.16 could close by itself about ten seconds into its first start, and again on later starts. The graphics driver stopped during the game's start-up checks while a speed-up new in v0.11.16 was on. That speed-up is off on these phones again, as it was up to v0.11.15.
