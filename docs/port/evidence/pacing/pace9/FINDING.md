# The Pixel 4 XL's cutscenes: the GPU's time budget from the phone's own logs

Two phone runs at Enhanced, Frame rate 60, a 90 Hz mailbox, the frame slots one at a time
(release candidates 26 and 31 of the same work; 31 has the three pacing changes of
`fixbackoff`/`pace7`/`pace8` and the keep frames' plan). Each run's `ico-pc.log` is read by
`account.py LOG 43,scene 45,scene 40,scene 3,scene 3,play 3,pause` into one row a 10 s
block (`rc26.tsv`, `rc31.tsv`; the block's lines run from the block before's
`window: GPU between replays` line to its own); `scene.py` sums them a scene (`scenes.out`),
`blocks.py` splits each block's idle (`rc31_blocks.out`). The logs themselves are not kept
(device logs of 14 000 lines); every figure below is a sum of the log's own 10 s figures.

## The identity

The 10 s line's ledger gives `their own X s (N timed)`: the presented pictures' own GPU
spans. With every picture timed (N = presents in every judged block), the GPU was busy X s
of the 10 and idle 10 - X; the `GPU between replays` line's idle (count x mean) agrees within
0.1-0.3 s. The report's "allowed" column is 1000 / (X / presents), so shown / allowed = X / 10
exactly: the ratio IS the GPU's busy share. A cutscene at 0.87-0.94 of allowed is a GPU idle
6-13 % of the time; play at 0.98 idles 1-2 %.

## The budget, release candidate 31 (sums over the scene's blocks)

| scene | blocks | shown | keep frames | GPU busy s | GPU idle s | idle: step rule held | idle: rule not holding, a present's credit in hand | idle: the rest (allowance, late steps) |
|---|---|---|---|---|---|---|---|---|
| hall 43 | 4 | 1672 | 102 | 36.42 | 3.58 | 1.55 | 1.00 | 1.03 |
| hall 45 | 11 | 4645 | 70 | 99.96 | 10.04 | 3.73 | 1.92 | 4.39 |
| stage 40 | 6 | 2225 | 43 | 55.89 | 4.11 | 3.11 | 0.43 | 0.57 |
| first room letterboxed | 2 | 785 | 168 | 17.57 | 2.43 | 0.73 | 1.42 | 0.28 |
| first room in play | 3 | 1480 | 1 | 29.52 | 0.48 | 0.11 | 0.02 | 0.35 |
| paused | 4 | 1629 | 89 | 37.93 | 2.07 | 0.86 | 1.08 | 0.13 |

"Step rule held" is the ledger's `R s where the step rule held` (time in hand lost at the
balance's ceiling in steps whose further present the step rule held); "credit in hand" is the
rest of `L s lost at its ceiling` (the allowance would have let a present go and none went:
the render thread not idle by the step's deadline, or nothing asked); "the rest" is the idle
less the whole ceiling loss (the charges against the pictures' own times, the halvings, and
time a late step never credited).

The GPU's mean time a picture over the scene (busy / shown): hall 43 21.8 ms, hall 45 21.5,
stage 40 25.1, letterboxed 22.4 (its 617 full pictures 28 ms, its keep frames about 1 ms),
play 19.9, paused 23.3. 45 a second needs 22.2 ms; stage 40's and the letterboxed room's
full pictures take more GPU than that with the GPU never idle.

## Where the idle is

The idle is not spread over the cutscenes: six of the 23 cutscene blocks hold 12.2 s of the
20.2 s.

- Keep-frame blocks (a fade or a cut: 38 to 163 keep frames a block): hall 43 at line 5061
  (99 keep frames, 1.95 s idle), hall 45 at 5688 (55, 2.30 s), stage 40 at 7294 (38, 1.41 s),
  the letterboxed room at 8206 (163, 1.87 s); the paused room's first block (45, 1.09 s) is
  the same. About 10 to 15 ms of idle a keep frame: a keep frame costs the GPU about 1 ms,
  and the picture after it starts its reads only when the submit thread's present of the
  keep frame returns (at the GPU end of the picture before it) and its own frame slot's
  fence (that same picture's) is signalled, so the GPU waits for that picture's reads
  (the render thread's CPU, 11-13 ms). This is the wait PACE4 named structural (two frame
  slots, no timeline semaphore); here it is most of the "credit in hand" column.
- Render-thread-bound blocks: hall 45 at 6406 (the render thread's own CPU 17.8 ms a
  picture, the game thread waiting 1.91 s for pictures in their interpolation; 1.65 s idle)
  and at 7097 (own CPU 28.0 ms a picture, the game thread waiting 2.42 s for the
  interpolation and 1.74 s for the walk; 2.99 s idle). The render thread could not make
  pictures as fast as the GPU drew them: CPU time.
- The other 17 cutscene blocks idle 0.19-0.76 s each (play 0.12-0.23 s). In them the
  largest part is the step rule's holds, and those track the back-off: blocks with 0 steps
  planned at the whole period lose 0.02-0.08 s to the rule's holds (5502, 5975, 6267, 6683,
  6825), blocks with 78-265 such steps 0.16-0.90 s (stage 40: 265 -> 0.90, 191 -> 0.59,
  78 -> 0.39, 223 -> 0.59, 171 -> 0.16, 538 -> 0.48). The held presents' reads were set
  by the submit thread (stage 40 736 of 991 holds, hall 45 576 of 946): a further present
  would have waited for the submit thread's present of the picture before (which returns at
  that picture's GPU end), so its reads would have ended past the next closing step's
  slack, which the back-off sets to the whole period.

So during a cutscene block's GPU idle the pipeline waited on: the game thread's next
closing step (the step rule holding further presents, mostly while backed off) for about
half of the idle in the blocks without fades; the render thread (the picture after a keep
frame recording its reads only after the slot fence and the submit thread; or the render
thread's own CPU in the heavy blocks) for the rest. Play differs in having no back-off
(0 steps at the whole period in all three blocks; 0-6 missed steps a block, the cutscenes 0-337),
no keep frames, and a render thread at 10.2-10.6 ms of its own CPU a picture.

The live check of a release candidate (below) took 0.44 s, 0.75 s and 0.18 s of the
render thread in hall 43, hall 45 and stage 40 (11, 19 and 4 copies of 30-54 ms, each
inside a replay, after its slot fence and before its walk), and none in play.

## What the three changes moved (release candidate 26 against 31)

| scene | shown 26 -> 31 | GPU idle s (between replays) | halvings | refused | steps at the whole period | missed steps |
|---|---|---|---|---|---|---|
| hall 43 | 1640 -> 1672 | 3.71 -> 3.16 | 342 -> 245 | 86 -> 137 | 526 -> 288 | 93 -> 86 |
| hall 45 | 4654 -> 4645 | 8.17 -> 8.69 | 848 -> 437 | 388 -> 301 | 769 -> 1092 | 297 -> 471 |
| stage 40 | 2276 -> 2225 | 2.95 -> 3.50 | 216 -> 74 | 181 -> 264 | 1164 -> 1466 | 600 -> 565 |
| letterboxed | 770 -> 785 | 2.45 -> 2.23 | 123 -> 29 | 244 -> 131 | 202 -> 222 | 53 -> 41 |
| in play | 1462 -> 1480 | 0.43 -> 0.12 | 144 -> 145 | 58 -> 107 | 50 -> 0 | 8 -> 6 |
| paused | 1558 -> 1629 | 4.11 -> 2.00 | 288 -> 46 | 745 -> 111 | 52 -> 0 | 4 -> 2 |

The halvings (the idle wait's wake) and the paused room's refusals fell as the cells said;
the paused room's idle halved. The cutscenes' idle did not move: there the back-off and the
keep frames' wait take it, and the back-off did not fall (hall 45 and stage 40 rose), the
counted misses that start it being typical pictures, not outliers (5 to 25 outliers a block
at most in rc31 against 3 to 151 counted).
