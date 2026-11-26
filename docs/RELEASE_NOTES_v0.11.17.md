## New

- Two players on one keyboard: with Players set to 2, turn on Options > Controls > Keyboard for player 2 and give Yorda her own keys under Remap controls (its new Player row switches between Ico's controls and Yorda's keys). While the row is on, a key given to Yorda does not move Ico. It starts off, and Yorda has no keys until you give her some.
- L3 and R3 on the touch screen: an L3 button beside the stick appears while Look at Yorda is on Hold or Toggle, and an R3 button above Square while Camera reset is on, so both work on a phone without a controller. A quick tap is enough. With both options off the touch buttons look as before, and Edit layout can move the two buttons like the others.
- LS and RS pictures for the stick presses with the Xbox and Nintendo button pictures, on the touch screen's L3 and R3 buttons and in photo mode. The Wii Classic Controller has no stick buttons, so L3 and R3 stay words there, as with the PlayStation pictures. The pictures are by MesaBlack.
- Problem reports and the log now keep a diary of what happened in the game: each room entered, each time a Shadow carried Yorda off (how long, how far, how much it turned and how it ended), each fight, fall and save, and the game settings in force with where each came from. Nothing about how the game plays changes.

## Fixed

- An attempted fix for the drop in frame rate at the Waterfall's bridge on the Steam Deck: a check that cost more time than it saved on this kind of device is now measured while you play and left out where it does not pay.
- An attempted fix for the Steam Deck (and other Linux systems running the AppImage): closing the game no longer ends with an error report when the game's own files are taken away while it closes, after your saves were written.
- An attempted fix for the Steam Deck (and other Linux systems running the AppImage): closing the game no longer ends with an error report when the game's own files are taken away while it closes, after everything was saved.
- On some Android phones with a Mali-G52 graphics chip, v0.11.16 could close by itself about ten seconds into its first start, and again on later starts. The graphics driver stopped during the game's start-up checks while a speed-up new in v0.11.16 was on. That speed-up is off on these phones again, as it was up to v0.11.15. The game's note of which speed-ups to leave off after such a start was also forgotten at the next start; it is kept now, and a check that only ran after the driver had already stopped no longer counts against its speed-up.
