# The picture gate: changes a person cannot see

A change that makes a picture cheaper but not byte for byte the same is allowed only when a person
cannot see it. Two judges, in order:

1. **The measure.** The changed picture against the unchanged one by FLIP (`tools/png_flip.py`),
   at the phone's viewing condition, under a ceiling calibrated from changes already accepted.
2. **The blind test.** On the phone, while the game plays, the change is flipped on and off at
   random moments and the owner says each time he sees the picture change. A change becomes a
   default only after he does not spot it.

A change that fails the measure goes no further; one that passes it is off by default until the
blind test.

## The viewing condition

FLIP weighs a difference by how large it is on the eye, so it takes the screen's pixels a degree
of visual angle (`ppd = distance / (2.54 / ppi) x pi / 180`, distance in cm):

| Screen | Pixels an inch | Distance | Pixels a degree |
| --- | --- | --- | --- |
| Pixel 4 XL (the gate's) | 537 | 30 cm | 110.70 |
| a 24 inch 1920x1080 desktop screen (for reference) | 91.8 | 60 cm | 37.84 |

`python3 -I tools/png_flip.py --ppi 537 --distance-cm 30` prints the first. A desktop screen at
arm's length shows each pixel nearly three times as large on the eye, so a difference under the
phone's ceiling can be visible there; the gate's condition is the phone's because that is the
device the changes are for.

## The measure

`tools/png_flip.py A.png B.png` writes one line: the mean, the weighted median (the value below
which half of the summed error lies), the 99th percentile, the maximum, and the pixels over
`--over` (0.1 by default, a reporting threshold, not the gate). `--crop X,Y,W,H` measures a
rectangle, `--step N` every Nth pixel across and down, `--map OUT.png` writes the error as grey.

FLIP is the difference evaluator of Andersson, Nilsson, Akenine-Moller, Oskarsson, Astrom and
Fairchild, "FLIP: A Difference Evaluator for Alternating Images" (Proceedings of the ACM on
Computer Graphics and Interactive Techniques 3(2), 2020). The tool is its LDR form written in the
repository's own code from the paper; its constants were checked against NVIDIA's reference
(NVlabs/flip on GitHub, `src/pytorch/flip_loss.py`, BSD-3-Clause), from which nothing is copied:

- colour: both pictures into YCxCz (the linearised CIELAB), each channel filtered by its contrast
  sensitivity function at the viewing condition (Gaussians: Y b 0.0047, Cx b 0.0053, Cz the sum
  of 34.1 at b 0.04 and 13.5 at b 0.025; radius 3 standard deviations of the widest), back to linear
  RGB clamped to [0, 1], into CIELAB, Hunt-adjusted (a and b times L / 100); the HyAB distance to
  the power 0.7, mapped into [0, 1] with 0.95 at 0.4 of the largest distance (that of linear green
  and linear blue, 41.2761 after the power);
- features: the luminance's edges and points (a Gaussian's first and second derivatives at 0.082
  degrees, each kernel's positive and negative weights normalised to 1 and -1); the larger
  difference of the two pictures' strengths, over the square root of 2, to the power 0.5;
- FLIP = colour ^ (1 - features), 0 to 1 a pixel. The picture's edges repeat its outer pixels.

Two engines give the same values: the standard library alone, and numpy where it imports (the
same arithmetic in double precision on arrays; the two agree within 1e-9 a pixel, the self-check
compares them where numpy is present). Measured on the build host (one core, a made-up 3042x1440
pair, the two engines' statistics the same to four places): numpy 25 s for every pixel; the
standard library 32 s at `--step 4`, 70 s at `--step 2` and 171 s for every pixel. CI has no
numpy.

The self-check (`png_flip_selftest`, and `png_flip_sabotage` which must fail) builds its pictures
in memory: identical pictures give 0; uniform pictures give the colour term alone (nothing to
filter, no edge or point), worked by hand from the formulas in the script's comments (black
against white 0.96738, grey 128 against grey 132 0.07867); a step against a uniform picture gives
at the step a feature term equal to the one worked from the kernel's weights, and FLIP the colour
term to the power 1 minus it. Sabotaged, the feature term loses its division by the square root
of 2 and the step case fails.

## The calibration

The ceiling is the largest FLIP among changes the owner already accepted in play; the floor the
smallest among changes he rejected. A candidate passes the measure when its value (each statistic)
is at most the ceiling's on the same frames; a ceiling at or above the floor means the statistic
does not separate accepted from rejected and the blind test alone decides.

Each row's pair is the same frame drawn with the change's switch off and on, at the phone's
setting (`rd_replay_tool DUMP OUT.png --enhanced --resolution 3040x1440 --full-height --present
3040x1440`, with the switch in the environment), measured with `tools/png_flip.py A.png B.png
--json`. The frames for the gate are the bench's kept kinds (lamps, boat, hall, stage 40, the
first room), dumped on the phone; none of those is measured here.

The rows below were measured on the build host (lavapipe, Vulkan) from the repository's own inputs:
the committed fixtures (`port/render/test/fixtures`: the game's commands with generated geometry and
pattern textures, no game art) and, for the shared side quads, a synthetic scene
(`port/render/test/rd_blind_test.c`'s `flip` mode). Each picture is 3040x1440 at the setting
above, measured whole at every pixel (`--ppd 110.70`, the numpy engine), "over 0.1" the share of
the 4,377,600 pixels above 0.1. A row's numbers hold for its frames alone: they are not the
phone's pictures, and they carry no verdict.

| Change | Accepted or rejected | The pair | Frame | Mean | Weighted median | Max | Over 0.1 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| The glow held between ticks, at its worst blend weight (the last between-tick present of a pan) | accepted (DIVERGENCES.md, the glow between ticks) | `ICO_RD_GLOW_REDRAW=1` against `=0`, `--interp 1.0 PREV --presents 2`, present 1 | `fx-adreno` after `fx-adreno-prev` (the lamps plan), and `fx-gate` after `fx-gate-prev` | 0 | 0 | 0 | 0 |
| The shadow composites' one-level form | accepted | its switch's two arms | none | not measured: the switch is not named yet (the plan's "one-level composites") | | | |
| The reduction read by nearest at one texel a pixel | accepted | `ICO_RD_REDUCE_NEAREST=0` against `=1` (the reduction at one texel a pixel, read by nearest in one run and linear in the other: the runs' lines say so) | `fx-gate` | 0 | 0 | 0 | 0 |
| The fog at half size, depth-aware upsample | rejected | `ICO_RD_TRY_ROW=5` against none, `--repeat 2` (the row draws from the replay before's fog words) | none | not measured: the row draws only where the fog is drawn inside SCENE's pass, whose start-up self-test fails on the host (`fx-phone-4657` with `ICO_RD_FOG_EARLY=1`: "self-test failed at texel 0 of 256"); without it the two runs are the same bytes | | | |
| Lists 4-6's sheets at half size | rejected | `ICO_RD_SHEET_HALF=1` against `=0`, `--repeat 2`, `rd_sheet_half_ab.cmake`'s fakes (`ICO_VK_FAKE_LIMITS=moltenvk ICO_VK_FAKE_NO_DST=1 ICO_RD_DATE_PATH=snapshot`) | `fx-lamps-opening` (30 sheets reduced) | 0.00016 | 0.0350 | 0.1369 | 0.0076 % |
| | | | `fx-phone-2381` (44) | 0.00052 | 0.0980 | 0.4772 | 0.168 % |
| | | | `fx-mali-slow541` (6) | 0.000021 | 0.0932 | 0.2268 | 0.0071 % |
| | | | `fx-tile-2809` (36) | 0.00070 | 0.1047 | 0.4876 | 0.243 % |
| | | | `fx-title-0550` (82) | 0.00487 | 0.0883 | 0.9917 | 0.843 % |

The two accepted rows measured are 0 because the host draws them the same bytes, not because
the changes are invisible on the phone: the fixtures' glow does not differ between held and
redrawn (pattern textures), and lavapipe's linear filter at a texel's centre takes no weight from
the neighbour (the Pixel's Adreno 640 took 1/256, which is why the nearest read exists). No
ceiling comes from the host; a ceiling needs the phone's own frames.

The candidates, measured the same way against the picture as it is:

| Candidate | The pair | Frame | Mean | Weighted median | Max | Over 0.1 |
| --- | --- | --- | --- | --- | --- | --- |
| Every shared pair of the shadow volumes' side quads left out (`pairsall`) | `ICO_RD_VOLUME_PAIRS=all`'s form against the exact form (arms B and A of the row) | the synthetic shadow scene (a grey SCENE, the shared side quads' self-test meshes counted with SCENE's depth, the game's three levels and composites; 884 against 228 triangles left out, 127,588 texels differ) | 0.00084 | 0.0465 | 0.1428 | 0.049 % |
| The shadow levels held between ticks, the camera moving (`tweenholdany`) | `ICO_RD_TWEEN_SHADOW=hold-any` against none, `--interp 1.0 PREV --presents 2`, present 1 (present 0 the same bytes) | `fx-gate` after `fx-gate-prev` (the camera moves) | 0.00040 | 0.1112 | 0.6464 | 0.108 % |

The fixtures' shadow volumes are generated, with no shared side quad, so every shared pair leaves
nothing out on them; the synthetic scene is the only repository input that shows that change. The
game's frames showed it as up to 6 levels on 9 of 26 frames
([RENDER_PERF_3.md](RENDER_PERF_3.md#the-candidate-only-units-pictures-against-a-release)).

## The blind test

A release candidate's remote command (`blind-ab NAME [SECONDS]`, [ANDROID_REMOTE.md](ANDROID_REMOTE.md#the-commands))
flips the switch NAME between its two pictures while the game plays: arm A the picture as it is,
arm B the candidate, the first arm and each gap (4 to 8 s, whole milliseconds) drawn from a seeded
generator whose seed is logged. Nothing on the screen says which arm is live. The owner taps the
top quarter of the screen (or presses F8 on a keyboard) each time he sees the picture change; the
tap also reaches the game's touch handling, so a spot clear of the touch controls is best. It ends
by itself after SECONDS (10 to 3600, 600 by default) or at `blind-ab stop`.

The switches are the rows of `port/platform/blind_rows.h`, one line each (a name, the two arms'
words, the function that sets the arm): a switch that changes the picture at any present without
making a target again (`glowhold`, `tweenhold`, `pairsall`, `tweenholdany`, `v124pic`). The first
is `glowhold`: the glow's chain redrawn at every present (arm A,
Glow between frames: Smooth, the Enhanced preset's) against the tick's glow held (arm B,
`port/render/rd_glow_hold.c`). While a test runs its arm wins over the Options row and the
`ICO_RD_GLOW_REDRAW` switch; at its end the player's settings hold again. A flip takes effect at
the renderer's next present; a held glow starts at the next tick's first present.

The other rows flip what their environment switch flips, the same code at the same place:

| Row | Arm A (the picture as it is) | Arm B (the candidate) | As the switch |
| --- | --- | --- | --- |
| `tweenhold` | the shadow window drawn at every picture | a tick's later pictures composite the shadow levels its first picture drew, where the camera did not move | `ICO_RD_TWEEN_SHADOW=hold` |
| `tweenholdany` | the same | the same, the camera moving or not | `ICO_RD_TWEEN_SHADOW=hold-any` |
| `pairsall` | the shadow volumes' shared side quads left out where exact (the default) | every shared pair left out | `ICO_RD_VOLUME_PAIRS=all` |
| `v124pic` | both arms A | both arms B, flipped at the same picture | both switches |

These rows set one word (`port/render/rd_blind.c`); the renderer takes it at a tick's first
picture, never at a picture between ticks, so every picture of a tick is drawn under one arm and a
hold never mixes arms (its levels are the tick's first picture's). A flip lands within one tick
(33 ms at the game's 30 ticks a second) of the logged flip, and the renderer logs the frame it took
it at (`rd: blind: frame F: the arms taken at this replay (...): the shadow volumes' shared side
quads ...; the shadow levels between ticks ...`). Nothing else is made again at a flip: the side
quads are cut at each strip's replay (the empty-prism measure and the closure are taken from the
strip before the cut), the hold's record is taken at each tick's first picture, and the paused
scene's hold keys on the word (a flip during a pause draws the scene again). Arm B of `pairsall`
stands behind that form's start-up self-test and its bound; refused, arm B draws as arm A (the line
says so). A release candidate runs both forms' self-tests at its start, whatever the switches say.

`tools/phone_run.py run blind-ab --blind NAME --label L [--seconds 240]` sends the command to the
running game (no restart), records the status into `L/scenes.csv` for the given seconds (240 s
gives about 40 flips), sends `blind-ab stop` and pulls the log. The log's lines:

```
window: remote: blind: begins: row glowhold (arm A: ..., arm B: ...), seed 1234, arm A first, ...
window: remote: blind: flip 7 at present 12345: arm B (Main tick 6789, 41.234 s in)
window: remote: blind: seen at present 12400 (Main tick 6800, 42.500 s in, 1.266 s after flip 7): a hit
window: remote: blind: summary: row glowhold, 240.0 s, 40 flips, 12 taps, 9 hits, 3 false alarms, 0 repeats; hit rate 0.750, chance 0.250; seed 1234; ended by the stop command
```

An input is a **hit** when it is the first within 1.5 s after a flip, a **repeat** when another
falls in the same flip's window (not counted), a **false alarm** otherwise. The time is the
window's pump's after the input (a picture's time at most).

### The verdict

`tools/phone_report.py blind L` counts the run again from its lines, compares the game's summary,
and prints the verdict.

**Chance.** Inputs made at moments unrelated to the picture land in a flip's window with the
probability `p0` = the windows' share of the test's time: `p0 = (flips x 1.5 s) / T`, the last
window cut at the test's end (the gaps are longer than a window, so windows never overlap).

**The rule.** With `n` inputs counted and `h` hits, the probability of `h` or more hits by
chance alone is the binomial tail `P = sum over k from h to n of C(n, k) p0^k (1 - p0)^(n - k)`.

- **spotted**: `P` < 0.05 (the hits are above chance at 5 %);
- **too short**: otherwise, with fewer than 40 flips;
- **not spotted**: otherwise.

A test with no input at all is not spotted (when 40 flips long). A candidate becomes a default only
on a "not spotted" test by the owner on the phone, and his word.
