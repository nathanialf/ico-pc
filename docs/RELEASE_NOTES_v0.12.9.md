# ICO PC v0.12.9

## Fixed

- Android save states made with v0.12.8 resume where they were saved. Until version 1.0 a state from another version may still go back to its last checkpoint.
- On some Chromebooks the game could settle on a slow way of sending textures to the graphics chip while it was starting, and stay slow until it was closed. It now keeps checking while you play and changes over when the other way is quicker.
