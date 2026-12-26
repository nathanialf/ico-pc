# Legacy tables for earlier Android save states

Android versions before v0.11.9 saved their save states with a format 2
symbols record. That record could not name the words that point into the
program's read-only data (texts) or the page addresses that threads keep in
registers. This version can still read such a state. It names those words
again at load time, using a table of the version that saved the state
(`port/platform/state_legacy.h`, issue 217).

Android versions from v0.11.9 on save format 3 records, which name those
words themselves, but their functions' code hashes are of the rules of their
day (rules 2 up to v0.11.15). Rules 2 counted the linker's erratum 843419
patch as code and lost some page registers, so a function the linker patched
in only one of two builds hashed apart and its states took their checkpoint
(every v0.11.15 state saved in a room with birds, in v0.11.16-rc8). A table of
such a version (`record 3`) holds its symbol file and its functions' code
hashes under rules 2 and the current rules: the load checks the record's
hashes against the first and compares the second with this build's.

The tables are made by `tools/state_legacy_table.py build` from the released
APK. Each format 2 table is a folder holding these files, each under the
repository's 256 KiB file cap:

- the version's own symbol file;
- its sections;
- its read-only text runs, each marked when it starts a literal (the byte
  before it is zero, or it is the first byte of `.rodata`). The table holds
  only the runs' bytes, so the loader cannot see the byte before a run. The
  manifest's `text_index 2` names this format and `lstarts` counts the
  marked runs. The game refuses a table without `text_index 2` and says it
  must be rebuilt;
- its functions' code hashes;
- every ADRP's verdict (`carry.z`): whether a paused thread can hold the page
  it makes, judged on the version's own instructions (an ADD's immediate,
  which the code hash masks, decides whether it copies the page). When the
  ADRPs a state names make two pages in this build, the load keeps only
  those.

A format 3 table (`record 3`, `hash_verify_rules 2` in its manifest) holds the
code hashes and the ADRPs' verdicts, about 170 KB (`build
--hashes-only`), and an earlier release's its namesakes file and `taken.z`
(below). The newest release's
also keeps its symbol file (about 240 KB more): the package gate names the
functions by it. When that symbol file has pool lines (the merged constant
pools, from v0.12.2 on), the newest release's table also keeps `ro.z`: each
named `.rodata` symbol's and each pool piece's address, size and contents hash,
which the package gate compares. A table built with the release's link map
(`build --map`) also has `strings <offset> <size>` lines in its manifest (the
release's merged strings, `<internal>:(.rodata.str1.1)`, from the image's
start), which the load uses for the literal rule below, `rohold.z`: the
read-only windows the release's states hold by construction (below), which
the package gate judges, and (from v0.12.7's rule on) `locals.z`: the
release's compiler-private read-only objects, which the load and the gate
use for the object rule below (its functions' jump tables among them; a table
whose `locals.z` was recorded before the jump-table rule can have them in a
`jumps.z` of its own, added by `jumps`), and `taken.z`: the functions whose address
the release's code or data takes, which the package gate judges by the load's
rule for a function pointer (below), and `frames.z`: the functions a paused
thread can sit in (below), and `homes.z`: the source of each of its functions
of a repeated name (below). `check` enforces all of this.

`index.txt` lists the tables. Each line gives the platform, the kind, the
folder and the commit text that the version's states carry.

| Table | Kind | Source APK | SHA-256 of the APK | States' commit |
| --- | --- | --- | --- | --- |
| `v0.11.7-android` | release | `ico-pc-v0.11.7-android.apk` | `334f04819472b1353de45e0b0cfd52f103252fe50226f4df793f2baed3c2939a` | `v0.11.6-183-g66d9d0dcba` |
| `v0.11.8-android` | release | `ico-pc-v0.11.8-android.apk` | `7b474d9be4e9fece3ebed6fbc199d00c652f0f7b279646c828c3c8704a572485` | `v0.11.7-68-gaeb00e6100` |
| `v0.11.8-rc4-android` | rc | `ico-pc-v0.11.8-rc4-android.apk` | `10e43ab4ff7f2d93ab3a050e508ea7ead33494bf48c7c5cc560ba9c0b16afa3a` | `v0.11.7-66-gaf8507442c` |
| `v0.11.9-android` | release, record 3 | `ico-pc-v0.11.9-android.apk` | `9c154b381b75cdd14bccf897183aaebf392b1ffb7d5f8374ae4f0a6e574f6bd0` | `v0.11.8-68-g96fd7c099a` |
| `v0.11.10-android` | release, record 3 | `ico-pc-v0.11.10-android.apk` | `e8c33123ef238ca24bb2d37b456af8c3bd9a34329e40daeb45504df6ad337fc9` | `v0.11.9-6-ge9bcc9d3ef` |
| `v0.11.11-android` | release, record 3 | `ico-pc-v0.11.11-android.apk` | `9d4c5fd0853166b785a700b4c63c8fd5dbede13f19a8b91766d5d9f06e6e05b1` | `v0.11.10-23-g4832c07665` |
| `v0.11.12-android` | release, record 3 | `ico-pc-v0.11.12-android.apk` | `bbed93af3b06a575bb7021d87ddc28c365d999e61f0a37918c814e0c7a5a5f9c` | `v0.11.11-29-ga42959af67` |
| `v0.11.13-android` | release, record 3 | `ico-pc-v0.11.13-android.apk` | `f7a4ebeb50e436c74ae69d97e99c272995ba7999d6f3f3c89eb1439aa118c821` | `v0.11.12-69-g0c585e991a` |
| `v0.11.14-android` | release, record 3 | `ico-pc-v0.11.14-android.apk` | `13b2b65d24aa0c019890262c8befa21ddf505743982b1f1041854567dae5634e` | `v0.11.13-42-g0aaa7ac704` |
| `v0.11.15-rc6-android` | rc, record 3 | `ico-pc-v0.11.15-rc6-android.apk` | `e700519208ecd4b09ba0fff39ba849821674f8bf472fd85f3c913142db249444` | `v0.11.14-58-g5ccc7f8365` |
| `v0.11.15-android` | release, record 3 | `ico-pc-v0.11.15-android.apk` | `2efb30eea372cbc52b2a6dde95d101ec3bf9f79507d6260878cd019b0836fc36` | `v0.11.14-94-g5396fcfcd2` |
| `v0.11.16-android` | release, record 3 | `ico-pc-v0.11.16-android.apk` | `38b849f2217e7bd5af858dc29b041ee71eb68233b97fb287f83875cced66fe93` | `v0.11.15-68-g7164bbdf4e` |
| `v0.12.0-android` | release, record 3 | `ico-pc-v0.12.0-android.apk` | `9ac93f7001bab69feb6b9c86c16867b26f6ab3c6ced9d9fc3dac854d3f122709` | `v0.11.16-843-gb25a043a05` |
| `v0.12.1-android` | release, record 3 | `ico-pc-v0.12.1-android.apk` | `7e6ad571ae84d06f3a953daac387c942f7272bb999633a9f3200b24fc75bfd6e` | `v0.12.0-504-g918e4ec717` |
| `v0.12.2-android` | release, record 3 | `ico-pc-v0.12.2-android.apk` | `b69bf5531aed9208ed5eea414514464c868800e1e1e8a71579096345672074ec` | `v0.12.1-150-g892ba242fc` |
| `v0.12.3-android` | release, record 3 | `ico-pc-v0.12.3-android.apk` | `7235eeff5eca03c6245e9367a86266a09a0ff431001cd566824786a95ace8b7b` | `v0.12.2-150-g78ab24a6c1` |
| `v0.12.4-android` | release, record 3 | `ico-pc-v0.12.4-android.apk` | `e59bba15fe837a9385e9a9438aa755211db2c40c496cda9b70aaaf3865a6d87e` | `v0.12.3-80-g9c8a8461a8` |
| `v0.12.5-android` | release, record 3 | `ico-pc-v0.12.5-android.apk` | `57b3331355872a0311655c27a76c4a119ef72097a1236ac70b31427910f57a56` | `v0.12.4-122-g0a361dc7f6` |
| `v0.12.6-android` | release, record 3 | `ico-pc-v0.12.6-android.apk` | `b0e0d446da8b21d3f35df2eeee2a69567817085d7c879ecfdb0efb4a0861b8ec` | `v0.12.5-64-g2601abb634` |
| `v0.12.7-android` | release, record 3 | `ico-pc-v0.12.7-android.apk` | `5002027b7307d10a4265fba4128e2d6f651d9e964b8fb52e91b11659ba54919a` | `v0.12.5-273-g9eb6a3864a` |
| `v0.12.8-android` | release, record 3 | `ico-pc-v0.12.8-android.apk` | `814b5b97f8e67c4eb717d639a130acfbb9d8f7947f1f6e5de2c14746980f3271` | `v0.12.7-262-gfb9a4ba28e` |

Every table holds code hashes of rules 3. The release APKs of v0.11.7 to
v0.11.13 came from the project's GitHub release pages (v0.11.7's and v0.11.8's
SHA-256 equal the ones their first tables recorded; rebuilt, their other files
came out byte for byte the same). `v0.11.15-rc6-android` is the release
candidate the owner's test states came from; like rc4's it ships in release
candidate APKs only.

The newest release's table keeps the release's symbol file for the package
gate and for the load's namesake rule (below), which reads the release's
functions from it. A symbol file over the repository's size cap for one file
is kept in two parts, `syms.gzip` and `syms.gzip.1` (v0.12.8's is 399,627
bytes): the bytes of the two together are the release's file, and both the
tools and the load (`state_legacy.c ico_legacy_load`, when the manifest lists
the file) read them as one. Until v0.12.7-rc4 the load read no symbol file
from a table of format 3 records, so the namesake rule could never read one
(`its symbol file names no ico_diag_init`) while the gate, reading the file
itself, passed: the phone's v0.12.6 state that holds `group_select`'s start
took its checkpoint.

An earlier release's table keeps no symbol file but its namesakes file,
`namesakes.gzip` (about 4 to 7 KB): the lines of the release's symbol file
the namesake rule reads, which the load reads in its place
(`ico_legacy_load`, `IcoLegacyTable.namesakes_only`): the section lines, the
`ico_diag_init` line (the anchor) and every symbol at an address where a
symbol of a name the file holds more than once lies, in the file's order.
Placed as the whole file is, it gives every repeated name's functions with the
same starts, numbers and count; `state_legacy_table.py namesakes` proves it
when it writes the file (`namesake_units` of both equal, the twin of
`state_syms.c build_units`), from the released APK whose SHA-256 the manifest
holds. Until v0.12.7-rc5 no earlier table had one, so every state of v0.11.9
to v0.12.5 took its checkpoint on rc5 (`its symbol file names no
ico_diag_init`, then `the function group_select changed`): `debugWayMenu`
holds `group_select`'s start in the game's data of every release, and v0.12.7
changed way_tool.c's. On v0.12.6 the same states resumed: both
`group_select`s had the same code in every release from v0.11.9 to v0.12.6.
A code hash alone cannot stand in for the names: `hashes.z` holds no names,
so it cannot say which row was which namesake.

An earlier release's table also keeps `taken.z`, the functions whose start its
states can hold, made from the released APK's own library without its link map
(`taken --apk`: the game column is `-`; v0.12.6's rows made so equal its
map-built ones). Only the package's check of every table reads it (below):
nothing on the device does (the judge is the package tool's, not linked into
the game). The files are in the APK's assets all the same, with the rest of
each table's folder: 19 of them, 541,523 bytes together with v0.12.8's, about
30 KB more with every release.
The rc table `v0.11.15-rc6-android` has neither: its APK is not kept.

## Which versions have a table

A version gets a table only when its game data layout hash equals this
version's (`0x7e3463baa76b43a8`): v0.11.7 and every later release qualify
(each release package from v0.11.9 to v0.12.8 passed the layout gate under
that hash).
Versions up to v0.11.6 have another layout, so their states are refused for
that reason whether or not a table exists.

`layout.txt` records that hash. `tools/package_android.sh` fails an Android package whose
layout hash differs (`tools/android_syms_lines.py layout`).

`layout-windows-x64.txt` lists the game's data sections of the Windows build whose hash
`layout.txt` records (`layout-windows-x64`): the range's start, the largest alignment, and each
object's section with its offset and size (`tools/android_syms_lines.py layout-rows` on that
build's link map). When `tools/package_win.sh` finds another hash, it compares the new map with
this list and names the cause in its log. Write the list again whenever that hash is recorded
again.

## Release candidates

A release candidate's table, such as rc4's, is packaged only into release
candidate APKs (labels ending in `-rcN`, `android/app/build.gradle`). A
release APK leaves it out.

## Checks

The `state_legacy_tables` test checks the files against their manifests
(sizes, SHA-256, counts, address order, the text index's format and its
literal-start count, the code hash rules). The `state_legacy` test loads every
table with the game's own loader. The `state_legacy_gate` test runs the
package gate over a fake pair of builds.

## Making a table

```
python3 -I tools/state_legacy_table.py build --apk <the release APK> \
    --commit <the commit text its states carry> --name <version>-android [--kind rc] \
    [--record 3 [--hashes-only]] [--map <the release's link map>]
```

`--map` takes the release package's `dist/stage/android/ico_pc.map` (staged
with the unstripped library it describes). A newest release table is built
with it. A rebuild without it keeps the manifest's `strings` lines.

`--record 3` for v0.11.9 and later. The commit text is the one the library
holds (`git describe` of the build's commit, as `v0.11.14-94-g5396fcfcd2`).

A table must be rebuilt whenever the code hash rules change
(`port/platform/code_hash.h` `ICO_CODE_HASH_RULES`, `tools/code_hash_a64.py`)
or the text index's format changes (`ICO_LEGACY_TEXT_INDEX` in
`port/platform/state_legacy.h`, `TEXT_INDEX` in the tool). One whose APK is
gone keeps its rules with a `hash_rules_kept <why>` line in its manifest
(`check` refuses an older rules' table without one).

After every Android release, add its `--record 3` table: the next release's
package gate compares with it, and its states compare through it when the
rules change again. The previous newest release's table then drops its symbol
file for its namesakes file (`build --hashes-only` again, which writes it) and
keeps its `taken.z` (`taken --apk` from its APK when the rebuild dropped it).
Its `frames.z` stays (`build` writes it).
Its `ro.z`, `rohold.z` and `homes.z` go too.

**The release before the newest keeps its `locals.z`** (and `jumps.z`, where
it has one): most states a new version meets are the last version's. Without
the file a load finds a word inside a compiler-private object by its window
alone, which a later library can hold in more than one place: against
v0.12.8's library that refuses 11 of v0.12.7's 2,187 held windows, and none
with the file (14 KB). `build --hashes-only` keeps the files the table has
while it is one of the two newest releases'. The table two releases back drops
them: run `build --hashes-only` for it as well, after the new table is added
(against v0.12.7's library, one of v0.12.6's 2,155 held windows is lost that
way: the `"D"` of `pac_MakePacket`'s switch table, below). `check` fails while
the first lacks the file or the second still has it.

Each table adds about 200 KB to the APK (namesakes.gzip about 5 to 7 KB, taken.z
about 30 KB).

Keep the package's `dist/stage/android/` (the unstripped library and its
link map) until the release's table is recorded. A lost map can be had back
by building the Android package again at the release's commit with the
release's tag hidden, so that `git describe` gives the commit text the
release's library holds: the rebuilt APK's `lib/arm64-v8a/libmain.so` must
have the released one's SHA-256 before its map is used. The table is still
built from the released APK, whose SHA-256 the table above records.

## The package gate on the game's code

`tools/package_android.sh` runs `tools/state_legacy_table.py gate` after the
layout gate. It hashes this build's game functions (the link map's `ico2/`
and `ico/` objects) that can hold a paused frame (they reach
`ico_fiber_yield` or make an indirect call) and compares them with the newest
release table's hashes. One that differs while its source file did not change
since that release (`git diff`) fails the package with its name and both
hashes: that release's states saved inside it would go to their checkpoint
for a change of the build, not of the game.

What to do: find what differs. A linker patch or an instruction the rules
misread is a gap in the hash rules; fix it in `port/platform/code_hash.c` and
`tools/code_hash_a64.py` together (their shared corpus,
`tools/test/code_hash_a64_corpus.txt`, and the `code_hash_corpus` test keep
them equal) and rebuild the tables. Only a game code change made on purpose
with no source change (a compiler or flag change) goes in `code_changes.txt`
as `changed <table> <function> <hash>`, as `layout.txt` records a layout
change made on purpose, knowing those states then take the checkpoint path.

A changed source file excuses a function that some states sit in, but not a
thread's own function (`iosThreadCreate`'s third argument, `scheduler` or
`Main`) or a wait the threads sleep in (`iosMsgRecv`, `iosThreadSleep`):
every state holds a frame of it, so any change of its code sends all
of the release's states to their checkpoint. The gate fails on one unless
`code_changes.txt` records it. Put the new work in a function that takes the
place of one it already called (`port/game/frame_go.c`).

## Before a merge: the objects alone

The merge checks build and test on Linux only and never run this gate, so a
change that breaks it is found at the next Android package. v0.12.7-rc4 failed
there on `port/fmv/movie.c`: the movie's new timing grew `mv` (held by
construction) and changed `movie_init` and `movie_proc` (a game thread can be
paused in both). A package author who touches `port/` or `ico2/` code that a
game thread runs can check the change before the merge from the Android
object files of the changed sources alone:

```
python3 -I tools/state_legacy_table.py objcheck <file.c.o>... \
    [--positions <the last Android package log>] [--against <table>] \
    [--git <work tree> | --old-tree <the release's sources>]
```

The objects come from the package's own build (`android/app/.cxx/*/*/arm64-v8a`
after `./gradlew externalNativeBuildRelease` in the worktree, or the CMake
Android preset's build dir): the same compiler and flags as the library, each
function in its own section. An object's calls, pages and page offsets are
unrelocated zeros, which the code hash masks to the same words as the linked
library's, so an unchanged function hashes as the release's. `objcheck`
prints every function of the objects whose code differs from the release
table's and every data object whose size differs. It fails on a function in
the gate's list of port functions a paused game thread can sit in (the
package log's line `the port functions judged (objcheck --positions takes
this line)`, given by `--positions`) and on a size change of data the
release's states hold by construction (its symbol file's `held` lines).
A game function that differs is the gate's to judge (its source changed, or
not).

It also fails on a function gone from the objects that a state of the release
can hold by its start: one the release's `taken.z` lists, that the release's
text of an object's source file defined (`git show` of the table's commit,
or `--old-tree`), and that none of the objects given defines now. The load
names a function by its name, so a rename is the gate's `it is gone here`.
v0.12.7-rc7 failed there: the loss bisect moved from `window_host.c` to
`window_loss.c`, and `window_host.c`'s static `pipeline_progress`, whose
address v0.12.6's code took (`rd_set_pipeline_progress`), became the global
`window_pipeline_progress` for the moved code to call. Until then `objcheck`
looked up only the functions the objects define, so a name they no longer
define was never judged and the check passed. The fix kept the function a
static under its name, with a forward under the new one. Give every object
the change touches, so that a function moved from one to another is found in
the other. A name that more files of the release define than its library
held functions of is listed as not judged (one definition was not built for
Android).

It does not replace the gate: the read-only windows, the blocks and a
function pointer's namesake rule need the linked library, and so does a
function gone whose head the text rule does not read (a head not starting
in a line's first column, or with a bracket before the name).

How to keep a pause function's code: add new state in a separate static, not
in a held struct, and new work inside the functions it already called (a
call's target is masked, so a call to a new function in place of an old one
with the same arguments keeps the caller's code: `movie.c`'s `show_frame`
for `rd_video_frame`, kept out of line). A header can change it too: the
audio lock once became a macro that passes the caller's name, two
instructions more in every caller, `movie_init` among them. Such callers take
it through `ICO_AUDIO_LOCK_FOR` (`port/audio/audio_lock.h`).

**The sources alone (ctest `state_legacy_sources`).** Every test run on Linux
judges what the text shows of the function pointer rule
(`tools/state_legacy_table.py sources`), against the newest release's sources
from git and its table's `taken.z`. It fails on a function gone from the
sources, on a name defined more or fewer times than in the release, and on a
repeated name with more than one definition changed. It also fails on a new
function of a name that a waiting thread's stack can hold a word inside
(`frames.z`, below): the load knows the function by its name and number, so a
second of the name costs such a state its exact resume though the function's
code is here. The package's `state_carry_check.py legacy` finds the same in
the linked library. Rename a new static;
keep an old function under its name, out of line (`rd_core.c`'s
`fogSceneRemade`). It is skipped where the clone lacks the release's commit.
It also fails on a function of an unchanged `ico2/` file that a paused thread
can sit in, when a name it uses is another in the port's headers the game
includes: a function made a macro or given another prototype, a macro's text
or an inline function's body. v0.12.9's second release candidate failed the
gate so: `rd_read_display` had become a macro passing the caller's file and
line, which the game's `debug_SnapShot` calls. The function was put back for
the game, and the port's callers got `rd_read_display_here`
(`port/render/rd_read_site.h`).
It compiles nothing, so a function whose code changed through a header's
types and constants or through the compiler is still `objcheck`'s and the
gate's to find.

**The checkout's path.** The read-only data held every source file's full
path in its texts (an assert's or a log line's `__FILE__`), so the layout,
and with it the windows the gate judges, moved with the folder the package
was built in: v0.12.7-rc4's chance copy of `20 00 ad` turned up at one
checkout's path and not at another's. The Android build maps the
checkout's top away (`-ffile-prefix-map`, the top `CMakeLists.txt`): two
builds of one commit in two folders give the same loaded bytes and the same
symbol file (only the debug sections and the build id differ), so the
gate's verdict holds wherever the release is built. v0.12.6's library
holds the full path of the worktree it was packaged in, in 2,281 texts; its
windows are recorded as its states hold them, so this changes nothing for
them.

## The gate's other classes

The same gate then fails the package where the load would refuse the newest
release's states, and no wider. Each failure names the line that records the
change in `code_changes.txt` if it was made on purpose, knowing those states
then take the checkpoint path:

| Class | What fails | The line that records it |
| --- | --- | --- |
| Port functions a paused game thread can sit in | a different hash (or a `not_position <name> <why>` line in `not_positions.txt` when no state saves inside it) | `changed <table> <function> <hash>` |
| Functions whose address the code or data takes (a state may hold their start: a function pointer) | a changed one the load cannot name (a repeated name whose namesakes do not all keep their code, `ICO_XB_NAMESAKE_RULE`), or one of a number gone | `changed <table> <function or function#N> <hash>` |
| Save state blocks | a block gone, resized, or new and not `ICO_STATE_FRESH` | `block <table> <name> gone`, `block <table> <name> new` or `block <table> <name> <size>` |
| The port's named data that the release's states hold by construction | a variable resized, or not found under its name with no `was` line for it | `resized <table> <key> <size>`, `gone <table> <key>` |
| Read-only data of a repeated name held by construction | its contents (pointers masked) | `rodata <table> <key> <hash>` |
| Read-only windows held by construction (`rohold.z`) | a text, a constant or a merged constant's piece the load would not find again | `window <table> <word offset>` |

A key is the symbol's name, or `<file>:<name>` for a name the symbol file
repeats.

**Why the named data is judged by what a state holds.** A save names a
variable in its record only when a live word of that state points into it
(`port/platform/state_xbuild.c`, `ico_xb_finish`). At the load, a named
variable that is missing, no longer the only one of its name, or of another
exact size refuses the state (`ico_xb_check`). So the refusal depends on each
state. The gate fails only on the variables a state holds by construction: an
address that the code of a paused frame makes (a unit on the yield chain, but
not one `not_positions.txt` proves is never paused at a save), an address the
game's own code makes, a pointer of the game's initialised data, and every
variable those point to in turn. A registered block's variable is never named
this way, because the save leaves a word into a block to the block. Every
other resized or missing variable is a note with a count: a state names one
only when other port code stored its address in the arena, the game's data or
a block.

The package writes these held keys into the symbol file as `held <key>` lines
(`state_legacy_table.py held`), and the next release's gate judges this
release's states by them. A table without them (before v0.12.2) is judged by
this build's held set. A variable gone there with no namesake here is listed
as not judged.

**Fixed instead of recorded:**

- A variable that grew at its end, every old byte in place, goes in
  `port/platform/state_grown.h`. The gate accepts the row, and the load keeps
  those states (the old bytes are where they were).
- A name that the release held once and this build repeats (a new file with
  a static of the same name) gets its file in this build's symbol file, so
  the release's record no longer finds it by name. The package writes a line
  `was <old key> <old address> <old size> <new key>` (`state_legacy_table.py
  was`), and the load finds the variable by it. The new key comes from the
  release's `local <address> <file>` line (`tools/android_syms_lines.py
  locals`, every static's file, from v0.12.2 on), which makes it exact. For
  an older release it is the one namesake of the same symbol type and size
  whose file defined the name in the release's tree. The reverse (a name
  repeated there and held once here) comes from this build's own `local`
  line. Where none of these settles it, there is no line, and the gate
  judges the variable as gone.

The gate sizes each block by the variable that the `sizeof` in its
`ico_state_register` call names, in the release's tree (`git show` of its
commit) and in this one. A call it cannot read that way (a name from an array,
a size a function returns, a span of a struct) needs a line in `blocks.txt`:
`block <name> <registering file> <variable's file> <variable> [fresh]`.

The read-only contents are counted only against a table with `ro.z`. The load
compares a unique name's contents not at all (its size only), and finds a
text or a merged constant again by its bytes, so a changed text or a
constant gone refuses only a state that holds a word into it. The gate counts
those as notes. Against an older table it says that no contents are compared.

A word inside a changed port function that only the saved plain data holds
(the arena, the game's data, the blocks, the model tables: no thread's frame)
does not refuse a state. The load keeps it as it is, so this gate does not
check those functions; `state_carry_check.py legacy` (below) checks that the
load does what this says, for a word inside every function of the release.

## Texts and the literal rule

A save names a word that points at a text by a window of the bytes around
it, grown on both sides until it is unique in the saving build's read-only
data (`port/platform/state_xbuild.c`, `grow_window`). A short text such as
`"0"` takes its neighbours into the window. The linker merges every literal
of the program into one section and orders them anew whenever a literal is
added or removed, so the window can be gone while the text itself still
exists: a v0.12.2 state saved in a message wait held the address of `"0"`
next to `"Xbox"`, and a new `"stop-color"` came between them.

The literal rule finds such a text again by its whole literal: the bytes
from the word to the first zero byte, at a literal start (the byte before it
zero) or as the tail of a longer literal (the linker may share one literal's
tail with another). It applies only when the saving build's table proves the
word lay in its merged strings (the manifest's `strings` lines, from the
image's start): there every literal is a whole C string, so any copy of it
holds the same text, and a pointer at one reads the same bytes as a pointer
at another. The load counts these in its "found again" line. A table without
`strings` lines leaves its texts to their windows alone, and the load says
so.

**The read-only windows held by construction.** `build --map` records the
windows the release's save would make for every read-only address a state
holds by construction: one the code of a paused frame or the game's own code
makes (an ADRP and its ADD, or an ADR), the targets of the relative lookup
tables those make, and the read-only addresses of the data they reach. An
address the code makes is left out when no state can hold it
(`dead_at_make`): from the making word on, straight-line (an unconditional
branch inside the function followed), it is never stored, kept in x19 to
x30, put in a SIMD register or left in x0 to x7, and lies only in x8 to x18
at the next call or return. Anything else is held: a conditional or
indirect branch, a branch out of the function, an instruction the tool does
not know, more than 64 words. The tool reads each instruction exactly
(CCMP, CCMN, RMIF and SETF write no register, PRFM loads none, an atomic
stores its Rs, EXTR reads Rm, BFM keeps the rest of Rd); a misread can only
hold a value, never release one.

The gate runs the load's own window rules on each against this build (the
object rule below when the table has `locals.z` and this tree's
`state_xbuild.h` defines `ICO_XB_LOCAL_RULE`, else the window once, the
identical twins, the merged constant's piece, the literal rule when this
tree's `state_xbuild.h` defines `ICO_XB_LITERAL_RULE`, and the bytes from
the word on found once) and fails on every one the load would refuse,
naming the text or the bytes, the function that makes it and the `window`
line that records it.

## Compiler-private objects and the object rule

The compiler puts switch tables (`.Lswitch.table.<function>`), relative
lookup tables (`.Lreltable.<function>`) and constant initialisers
(`.L__const.<function>.<variable>`) into read-only data with no symbol;
only the link map names them, as `.rodata..L*` input sections. A word into
one was named by its window, and a window grows into the neighbours when
the object's first bytes occur elsewhere, so padding or a new neighbour
loses it while the object is byte for byte the same. v0.12.7's package
first failed on exactly that: GsBase.c's two new relative tables (68
bytes, 4 past a multiple of 8) ahead of `Packet.c`'s 2-byte arrays put 4
bytes of alignment padding before v0.12.6's
`.Lswitch.table.pac_MakePacket.61` (24 bytes whose first bytes read as the
text `"D"`), and its window (2 bytes of `pacStripORightGood`, then `"D"`)
was gone.

A table built with `build --map` has `locals.z`: every such object of the
release (its offset from the image start, size, XXH3-64 of its bytes, its
ordinal among the objects of its key in address order and its key
`<file>:<section name without its counter>`, for example
`Packet.c:.rodata..Lswitch.table.pac_MakePacket`; one text line each, raw
deflate). The release's symbol file never named them, so the release's
states hold windows for them; the load (`state_xbuild.h`
`ICO_XB_LOCAL_RULE`) judges a window word inside one by the object alone:
the object of its key and ordinal in this build with its size and bytes,
else the one object of its key with its size and bytes. The word goes to
the same offset in it. The object gone or changed, or two of its key with
its bytes: refused, and the window is not tried. The window's bounds are
kept as the release's save recorded them (a state of that release holds
exactly those bytes); the rule decides by the object, never by the window.
From v0.12.7 the symbol file names these objects (`tools/android_syms_lines.py
relro`'s `r` lines), and a save names a word inside one, or inside a
`.data.rel.ro` one, as data by its ordinal and its contents even when its
name is held once; a later build that numbers it otherwise finds the one of
its key with those contents.

v0.12.6's table recorded 488 objects; 124 of its 2,155 windows lay inside one
(119 switch tables, four constant initialisers, one `.L.str`), and 123 of
those windows reach past the object.

**A function's jump tables.** The compiler puts a function's switch jump
tables (byte or halfword offsets from its code) in an input section of the
function's name, `.rodata.<function>`, again with no symbol (only the
`$d` mapping symbol). The rule takes these too (`ICO_XB_JUMP_RULE`): their
key is `<file>:.rodata.<function>`, the symbol file names them as `r` lines
from v0.12.7, and `local_rows` records them in `locals.z` from v0.12.7's
table on (494 objects and 67 jump tables there). v0.12.6's `locals.z` was
recorded without them, so while it was the newest its table had `jumps.z` (`state_legacy_table.py jumps`, from its staged library, its
symbol file checked to be the table's): 67 sections, which the load and the
gate merged with its `locals.z` in address order. 29 of its 2,155 windows
lay inside one, 14 of them reaching past it. v0.12.7-rc4 showed why the
window is no identity here: `FileManager.c`'s `.rodata.file_LoadFile`
holds two identical 52-byte tables, and the window of a word at the
second's start (`20 00 ad`: the first's last byte, the second's first two)
turned up once more in rc4, at the end of `comp_mark.c`'s `kHead` (`": "`)
followed by a relative table of `pace_policy.c` that began with `0xad`.
Found by its section, the word goes to the second table, whatever other
bytes say.

A window that reaches past its object is judged by the object it starts in
(the word's) alone, the bytes outside it not compared: the word is a
pointer into that object, and the code that made it reads only that
object (a jump table is read by its function's own indexed load, a switch
table by its index), so a neighbour's bytes cannot change what the state
reads through it. A neighbour that is itself held by a state has its own
row and is judged by it.

The rule's cases are one fixture, `port/platform/test/jump_rule_cases.txt`,
which both the load's test (`state_name`) and the gate's
(`state_legacy_gate`) read: a chance copy of the window elsewhere with the
section moved (found by the section), the same without the saving build's
jump tables (refused, the window twice), the section's bytes changed, no
line naming it while the window's bytes stay in place, the section
numbered second, two of its key with its bytes, neither at its ordinal.
The first and the numbered-second are found (the second as the one of its
key with the bytes), the others refused; without the jump tables the
release's own bytes still load by the window.

## Function pointers

A word at a function's start is a function pointer (a menu table's entry, a
thread's act function, a callback). Whatever the function's code became,
calling it from its start is what the game does in this build, so the load
translates the word by the function's name; only a word inside a changed
function (a return address: a thread would resume in the middle of other
instructions) refuses. The name must say which function it is. A name held
once in both builds does. Two statics of one name in two files (the Way
Test's `group_select` in `way_tool.c` and the camera editor's in
`camera-editor.c`) have only their number in address order, which no code
hash confirms once one changed: the load (`ICO_XB_NAMESAKE_RULE`,
`port/platform/state_xbuild.h`) then reads the saving version's table (its
symbols and hashes) and takes the changed one when that version held as many
of the name as this build, each with its row there, the changed one's own
code there unlike every namesake's there, every other one keeps its code at
its own number, and their code differs from each other's and from the
changed one's here (the one left is the changed one). A pointer in a static table is held by every state,
so without the rule one such change sends all of that version's states to
their checkpoint: v0.12.7-rc3 changed `group_select`, which `debugWayMenu`
holds in v0.12.6's game data, and the frames-only gate passed it.

The load's log lines: `state: the saving version's functions read from its
legacy table <name> in <ms> ms to tell a changed function of a name another
function shares from its namesakes: N told apart`, `state: N functions that
differ here, of a name another function shares, are held by their start alone
(a function pointer: it calls the new code from its start) and told apart
from their namesakes by those namesakes' unchanged code; the first, <name>
(number K)`; a refusal keeps `the function <name> changed` with `state: the
changed function <name>: the state holds its start (a function pointer) in
<where>`, and `state: a changed function of a name another function shares is
held by its start alone, and its namesakes cannot be read to tell it apart
(<why>): refused` when no table is packaged for the version.

The gate runs the same rule (`start_verdict`, on only when the new tree's
`state_xbuild.h` names `ICO_XB_NAMESAKE_RULE`) on every function a state of
the release can hold by its start: those whose address the release's own
code or data takes, as its table's `taken.z` records them (each start with
its class: `g`, a relocation writes it into the release's game data, which
every state saves; `d`, into other data; `c`, its code alone makes it, such
as a fiber's `thread_main`, `fiber_main` and `slot_dealloc`, which every
saved fiber's control page holds), with the ones this build's code or data
takes, by name. A table without `taken.z` adds every game function of a
repeated name. They are judged by the release's units, so a function the
release took that this build lacks is `missing`. The same code, its name held
once in both, or told apart by its namesakes: translated. Any other fails
(`FAIL <table>'s states holding the start of <name> (...) take their
checkpoint`) unless `code_changes.txt` records `changed <table> <function or
function#N> <hash>`, or `not_held.txt` proves that no state can hold it
(`not_held <function or function#N> <why>`: where its address goes, and why
that is never memory a state saves). Each that differs is listed with where
the release held its start. The count line: `gate against <table>: N
functions whose start its states can hold (...): ...`.

**The load's own code checks the gate.** The gate above restates the load's
rules in Python, and v0.12.7-rc4 showed the two can disagree. After the APK is
signed, `tools/package_android.sh` runs `tools/state_carry_check.py legacy`:
the tree's own `state_legacy.c`, `state_xbuild.c` and
`state_legacy_judge.c`, built with the host compiler into
`state_carry_probe`, read every table from the signed APK's
`assets/state_legacy` (the bytes the phone reads) exactly as the load does
(`ico_legacy_find`, `ico_legacy_load`, `ico_legacy_symtab`,
`ico_legacy_locals`), then judge, against this build's library mapped as its
loader maps it, every start `taken.z` lists (`ico_xb_unit_verdict`, the
function `ico_xb_check` calls for every unit of a record) and every
`rohold.z` window inside a `locals.z` or `jumps.z` object
(`ico_xb_local_find`, the object rule's lookup). It also makes states of the
release that hold a word inside each of its functions in their arena alone
(all of them for the newest release, the repeated names' for an earlier one),
with a copy in a waiting thread's dead stack, through the save's own record,
the load's own check and the restore's own scan and count of words without a
translation: a function changed, gone or at another number of its name must
not cost such a state its exact resume, and one that does (`inside refused`)
fails the package for any release. v0.12.8-rc4 passed the gate and refused
such a state over a word inside a copy of `snprintf`: 1149 of v0.12.7's 19807
functions would have done it. It makes the same states with the word in the
thread's live stack, for every function whose code is here or that no thread
can sit in (`frames.z`): one refused (`stack refused`) fails the package for
every release whose table has `frames.z` (v0.12.5 on) and is listed for an
earlier one. A newest table without `frames.z` fails too. For the newest release (its
states are the promised ones), a table the load cannot read fails the
package, and so does every refusal that `not_held.txt` does not prove or
`code_changes.txt` does not record (`changed` for a start, `window` for a
window). For an earlier release (until version 1.0 a state of another version
may take its checkpoint), a release table the load cannot read fails, and so
does a refused start of class `g` (its game data holds it: every state of that
release holds it) that `code_changes.txt` does not record for that table; its
other refusals (a start its other data or code held: a state that held it) are
listed (`listed: the load refuses a state of <table> that held the start of
<key> (...)`), as is everything of a release candidate's table. Its lines in
the package log, per table: `state_carry_check: legacy: <table>'s states (the
last release, its states promised | an earlier release | a release candidate's,
listed)`, `<table>: functions whose start its states can hold, by the load: N
same N unique N told N refused N from taken.z`, `... read-only windows its
states hold by construction, by the load's object rule: windows N inside N
found N refused N objects N`, `<table>: functions its states can hold a word
inside, saved, checked and restored by the load: in the saved data with a copy
in dead stack N, N refused; in a waiting thread's stack N whose code is here or
that no thread can sit in, N refused (N changed, moved or gone, their word a
leftover); N a thread can sit in whose code is not here (refused on a stack)`
and `... N refusals neither proven nor recorded`
(and, for an earlier one, `N listed`), with a `FAIL` line for each failure;
the last line `N tables judged, ...`. `state_name`'s `test_legacy_judge` runs
the same code on a synthetic table (two symbol parts, a changed namesake told
apart, both changed, a table without its symbol file or its second part, an
earlier release's namesakes file with a `taken.z` function it does not hold, a
held window found and refused).

`build --map` writes `taken.z` for a new table; `state_legacy_table.py taken
--name <table> --so --syms --map` adds it to an existing one from its
release's staged library (`dist/stage/android` of its package), checked to be
that release's by its symbol file. v0.12.6-android's was added so. `taken
--name <table> --apk <its APK>` adds an earlier release's from the released
APK (v0.11.7 to v0.12.5's were added so).

**The functions a paused thread can sit in.** `frames.z` holds one bit for
each row of `hashes.z`, in its order (byte i / 8, bit i % 8), deflated. Set: a
paused thread's frame can lie in the function, by the release library's own
code (`frame_words`): it is `ico_fiber_yield`, or calls or jumps through a
register, or branches to no function the symbol file names or to an import
that is not on a short list of plain ones (`PLAIN_IMPORT`), or it reaches one
of those by a call, a branch or by running on into the next function. It is
decided for each function by its address, not by its name. The load keeps a
word inside any other function as it is (`ICO_XB_STALE_RULE`,
`port/platform/state_xbuild.h`). `build --record 3` writes it; it is added to
an existing table, no other file of it changed but the manifest's line, by

```
python3 -I tools/state_legacy_table.py frames --name <table> \
    (--so <the release's libmain.so> --syms <its libmain.syms.gz> | --apk <its APK>)
```

`check` wants it in the newest release's table. v0.12.5's and v0.12.6's were
added from their released APKs (`--apk`). A table without it means what it
meant before: the load keeps no such word by it.

**The files of the repeated names.** The code hash leaves out what a function
calls. When a release drops a static and gains one of the same name and shape
in an earlier file, count, number and hash all stay as they were, and a thread
waiting in the first would go on in the other file's function; nothing in a
state shows it. So the newest release's table has `homes.z`: each function of a
name held more than once that a state can hold (a paused thread's frame, or
its start by `taken.z`), with the object its link map gives it. The gate
(`gate_homes`) fails for each one that the load would find here by its number
(as many of the name, the same hash; or its start, told apart from its
namesakes) and that this build's link map gives another source file:
`FAIL <name#N> is <object>'s here and <object>'s in <table>`. The same file
name in another target or folder counts as the same file when no other
function of that name comes from a file so called. Give the new static another
name; only for the same function in a renamed file add
`home <table> <name#N> <the object here>` to `code_changes.txt`. The count
line: `gate against <table>: N functions of a repeated name its states can hold
and the load finds by their number, N from another file (...)`. `build --map`
writes the file; v0.12.7's was added by

```
python3 -I tools/state_legacy_table.py homes --name <table> --so <the release's libmain.so> \
    --syms <its libmain.syms.gz> --map <its link map>
```

A name held once in both builds is taken by its name alone and not judged so.

The namesake rule takes part with the changed one's own code: its row must be in the
table and its code there must differ from every namesake's there. Two
namesakes of one masked code (statics that differ only in the globals or
callees they touch) cannot be told apart in the saving build, so a later
build that swapped them and changed one would otherwise receive the pointer
at the wrong function.
