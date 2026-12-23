# Developer documents

How the PC port works, for contributors: what stands in for each part of the PS2, where that code
lives and how it is tested. Start with [ARCHITECTURE.md](ARCHITECTURE.md); its last section,
[Terms](ARCHITECTURE.md#terms), is the glossary every other document links to. The table below
uses the glossary's words; each is defined there.

## Documents

In reading order.

| File | What it answers |
| --- | --- |
| [ARCHITECTURE.md](ARCHITECTURE.md) | What runs, what stands in for each PS2 component, and the Terms glossary. |
| [PLATFORM.md](PLATFORM.md) | Entry points, fibers and the scheduler, the host loop, the arena, the game data ranges, save states, folders, diagnostics and the Steam shortcut. |
| [SAVE_STATE_VERSIONS.md](SAVE_STATE_VERSIONS.md) | Save states across versions: the `syms` section, the word by word translation and the committed tables of the builds that carry none (a part of PLATFORM.md on its own page). |
| [RENDER_THREAD.md](RENDER_THREAD.md) | The render thread and the submit thread: the hand-over, the frame slots apart, the GPU's end first, the ahead order, one picture on the GPU at a time, their lines (moved out of PLATFORM.md). |
| [PLATFORM_DIAGNOSTICS.md](PLATFORM_DIAGNOSTICS.md) | The log, the heartbeat and watchdog, crash and bug reports, the loss ladder and the lines the window prints. |
| [CRASH_LOGS.md](CRASH_LOGS.md) | What a device loss or a crash names of what was being drawn: the start-up checks' frame copies, the optional paths' draw shapes, the app's own system log lines on Android, the phone's bug report. |
| [DIAGNOSE.md](DIAGNOSE.md) | The diagnostic program for Linux (`ico_pc_diagnose`): the probes in children with time limits, the report file, the summary's rules, its package and tests. |
| [REPORT_READING.md](REPORT_READING.md) | The first read of a player's report: `tools/report_read.py`, what it prints and the log lines it depends on. |
| [ANDROID_DRIVERS.md](ANDROID_DRIVERS.md) | Android graphics driver packages: the picker, the drivers folder, the driver page, the fallback to the phone's own driver. |
| [ANDROID_DIAGNOSTICS.md](ANDROID_DIAGNOSTICS.md) | Android's log diagnostics: the kernel GPU driver's sampler on its own thread, the thermal state and screen recording from the Java side. |
| [ANDROID_DIAGNOSTICS_TEST_BUILD.md](ANDROID_DIAGNOSTICS_TEST_BUILD.md) | Android's diagnostics, continued: issue 179's test build for one report (its stages, its gentle rules, its starts and answers). |
| [ANDROID_DIAGNOSTICS_LEDGERS.md](ANDROID_DIAGNOSTICS_LEDGERS.md) | Android's diagnostics, continued: the issue and attempt ledgers, the cost counters and the lines that rank the costs. |
| [ANDROID_REMOTE.md](ANDROID_REMOTE.md) | Android's release candidates, continued: the remote a build host drives a test phone through over adb (the command files, the status, the manifest, the system log's lines, the deterministic start, `tools/phone_run.py`). |
| [ANDROID_DIAGNOSTICS_BENCH.md](ANDROID_DIAGNOSTICS_BENCH.md) | Android's diagnostics, continued: the release candidates' bench, how its frames are chosen on a slow device and the rows that split list 3, list 0 and the glow. |
| [ANDROID_DIAGNOSTICS_FLICKER.md](ANDROID_DIAGNOSTICS_FLICKER.md) | Android's diagnostics, continued: the flicker watch (the tiles read on the GPU, the jump's rule, the keep), the lone pictures and the flicker hunt. |
| [PICTURE_GATE.md](PICTURE_GATE.md) | Which picture changes a person cannot see: the perceptual measure (`tools/png_flip.py`, FLIP) at the phone's viewing condition, its calibration from accepted and rejected changes, and the owner's blind test on the phone (`blind-ab`, its verdict). |
| [GAME_CODE.md](GAME_CODE.md) | How `ico2/` is compiled: the sources, options, host paths, layout asserts and audits. |
| [CONVENTIONS.md](CONVENTIONS.md) | The pre-commit hook, formatting, names, log lines, tests and scripts. |
| [DATA.md](DATA.md) | The disc layer: the VFS, disc images, `ico.o2r`, the extractor, libcdvd, SIF and the data tables. |
| [MATH.md](MATH.md) | The FP environment, the PS2 float models, the soft `double`, the libm copies and VU0 in C. |
| [GS.md](GS.md) | What the port adds under the game's GS layer: the register decoder and the hand-offs to rd. |
| [VU1_PROGRAMS.md](VU1_PROGRAMS.md) | The five VU1 microprograms, their shaders, their CPU oracles and the region rule. |
| [RENDER.md](RENDER.md) | rd: recording, state, the replay, the device profile, camera blending, performance records, dumps and the replay tool. |
| [RENDER_PERF.md](RENDER_PERF.md) | rd's performance record: the GPU timestamps, the 10 s lines built from it and the measurements kept from the phones. |
| [RENDER_PERF_2.md](RENDER_PERF_2.md) | rd's performance records, continued (the softening's decimation by pairs and quads to the alpha-test split by depth first). |
| [RENDER_PERF_3.md](RENDER_PERF_3.md) | rd's performance records, continued further (stage 40's lists 7-9 accounted, the aura's paste in floats, the render thread's CPU a picture accounted, the zero cut's sprite test from a footprint table). |
| [RENDER_PERF_4.md](RENDER_PERF_4.md) | rd's performance records, part 4 (the VU pre-pass's passes: what the record pieces of the passes-in-order table are, its rows priced on the rc bench). |
| [CULLING.md](CULLING.md) | What the renderer leaves out because nothing of it is seen: the measurements, the frustum and occlusion tests, their lines (moved out of RENDER_PERF.md). |
| [RENDER_POST.md](RENDER_POST.md) | rd's post passes: the fades fold, the motion blur, above 1x, shadows, the fog path and crack filling. |
| [RENDER_LAMPS.md](RENDER_LAMPS.md) | The lamps' glow for less: the lamps' pass on WORK2 and the glow's reduction under the lamps plan (a part of RENDER_POST.md on its own page). |
| [RENDER_WATER.md](RENDER_WATER.md) | rd's water and render-to-texture blocks (moved out of RENDER_POST.md). |
| [DISPLAY_ALLOWANCE.md](DISPLAY_ALLOWANCE.md) | The present allowance: how many pictures between the game's frames a step may make, its drop, the probe back, the pacing by the GPU's time (moved out of DISPLAY.md) |
| [DISPLAY_LAYER.md](DISPLAY_LAYER.md) | The display layer under a temporal upscaler: the game's 2D drawn over the upscaled picture at the display scale, keep frames held 1:1, the history resets by reason, the motion blur's pre-upscale copy, its lines and tests. |
| [PIPELINES.md](PIPELINES.md) | the pipeline key and blend paths, the start-up set, the fallback entries, the vertex and triangle pre-passes. |
| [ZERO_AREA_CULL.md](ZERO_AREA_CULL.md) | The zero-area cull of the triangle pre-pass, its timing in play, and the discard-free twins of the pixel shaders (moved out of PIPELINES.md). |
| [NATIVE_DRAW.md](NATIVE_DRAW.md) | The native draw of the world meshes from their own streams: the forms per kind and per code 36 command, what it does not reproduce, its gate, its start-up check and lines (moved out of PIPELINES.md). |
| [VU_SKIN_CHECK.md](VU_SKIN_CHECK.md) | The skinned draws' bone-block check: a skinned draw probed beside the picture every 100 ms against the CPU, its variants, the box check, the start-up probe, the decision table and its lines. |
| [MSAA.md](MSAA.md) | The MSAA resolve: where the multisampled part of a frame ends, the covered-majority rule, one resolve a picture, its lines and tests. |
| [WORK_BUFFERS.md](WORK_BUFFERS.md) | The post effects' work buffers: sizes per frame width, the glow chain's rects, its left edge on a wide frame, what stays across frames and the work clear. |
| [TEXTURES.md](TEXTURES.md) | Texture decodes off the game thread: the decode pool, the job a store makes, the settle, its bound, key, lines and tests. |
| [DISPLAY.md](DISPLAY.md) | The native frame, the video options and presets, pacing and the vsync lock, presentation, interpolation and the CRT filter. |
| [DISPLAY_STATS.md](DISPLAY_STATS.md) | The window's 10 s and event lines: the presents, the pacing, the step rule, the render and submit threads, the slow pictures (moved out of DISPLAY.md). |
| [RHI.md](RHI.md) | The render hardware interface and its Vulkan, Direct3D 12, Direct3D 11, OpenGL and MoltenVK backends. |
| [RHI_D3D11.md](RHI_D3D11.md) | The Direct3D 11 backend of the render hardware interface (moved out of RHI.md) |
| [RHI_GL_COMPILES.md](RHI_GL_COMPILES.md) | OpenGL's shader compiles: the compile thread, the limit that follows the compile's progress, the modules compiled after the start, an abandoned compile's end, and the backend's own start screen. |
| [BACKENDS.md](BACKENDS.md) | The four backends as the renderer sees them: its branches, limits and policies, the OpenGL and Direct3D 11 profile rows, the window and the fallback order. |
| [DEVICE_TABLE.md](DEVICE_TABLE.md) | The device table: the hardware rows that set renderer-internal choices, how a choice is resolved, the start-up lines, adding a row and the generated list of rows. |
| [SHADERS.md](SHADERS.md) | The HLSL sources, how they are compiled and embedded, the binding scheme and the shared constants. |
| [AUDIO.md](AUDIO.md) | The software SPU2, libsd, the sound driver as a host server, streams, mixing and the output. |
| [FMV.md](FMV.md) | The movie player: the PSS demuxer, the MPEG-2 decoder, pacing and the picture on screen. |
| [INPUT.md](INPUT.md) | Devices, bindings, the virtual pad and libpad, pad scripts and recordings, mouse and touch. |
| [SAVES.md](SAVES.md) | The memory cards as folders, where they live, each save's difficulty and the PS2 save importer. |
| [APP_ICON.md](APP_ICON.md) | The application icon: the files under the user folder, the stamp, the two-frame matte, the .ico writer and the tests. |
| [CONFIG.md](CONFIG.md) | Every key of `config.toml` and `ico-pc.ini`, which layer wins and when the files are written. |
| [UI.md](UI.md) | The port's menus: the layout extension, the Settings menu, strings, the font, popups, touch and mouse. |
| [BUTTON_PICTURES.md](BUTTON_PICTURES.md) | The button pictures: the sets, how their files are read and drawn, the setting and where they show (moved out of UI.md). |
| [GAME_FEATURES.md](GAME_FEATURES.md) | Gameplay options and their hooks, achievements, photo mode, the model viewer, gallery and credits. |
| [HARD_MODE.md](HARD_MODE.md) | The difficulty's levers and presets: every row by Customize page with its mechanism and discs, the knock-down limit, Permadeath and the presets as shipped. |
| [RA.md](RA.md) | RetroAchievements in casual mode: the vendored rcheevos, where casual-only is enforced, the memory and network seams, the User-Agent, the disc's hash, sign-in and progress. |
| [GAME_JOURNAL.md](GAME_JOURNAL.md) | The game journal: one log line a gameplay event (stages, captures and how each went, fights, falls, saves), the values in effect with each one's source, their forms, budgets, cost, the report's entry and what cannot be read from outside the game. |
| [REPLAY_CAPSULE.md](REPLAY_CAPSULE.md) | The replay capsule: a save state kept in memory from a stage change or a card save, the pad inputs since it (both ports) and a manifest, in every report; when it is taken, its cost, its files, how the owner replays one and what a replay reproduces. |
| [SCENE_LEDGER.md](SCENE_LEDGER.md) | The scene ledger: what each stage contained and what was left out of its pictures, by model and reason, its lines, the report's entry, its cost, the drop sites' gate and what it does not see yet. |
| [PACKS.md](PACKS.md) | Texture and model packs: names, loading, formats, log lines and dumping. |
| [TESTING.md](TESTING.md) | The test framework, the render gates, the suites per backend, the disc tests, switches, dumps, traces, audits and CI. |
| [TESTING_FIXTURES.md](TESTING_FIXTURES.md) | The committed test frames: what a fixture keeps and holds not, the patterns and rules, the generated geometry, declared properties, making one, the checks. |
| [TESTING_PROGRAMS.md](TESTING_PROGRAMS.md) | Every test program by area: what it checks and its ctest names. |
| [TESTING_PROGRAMS_2.md](TESTING_PROGRAMS_2.md) | Test programs, continued: cases added to programs listed there (another build's load counting its untranslated words by place). |
| [TESTING_PROGRAMS_RHI.md](TESTING_PROGRAMS_RHI.md) | The graphics layer's test programs (the port/rhi/test section in its own file). |
| [TESTING_PROGRAMS_RENDER.md](TESTING_PROGRAMS_RENDER.md) | The renderer's test programs (the port/render/test section in its own file). |
| [TESTING_PROGRAMS_RENDER_2.md](TESTING_PROGRAMS_RENDER_2.md) | The renderer's test programs, continued (the store plan, the lamps, the glow and shadow families). |
| [TESTING_PROGRAMS_RENDER_3.md](TESTING_PROGRAMS_RENDER_3.md) | The renderer's test programs, continued (the pacing tests, the untextured screen draws' entry, the second-source guard, the layers word, the start-up screen's present). |
| [DIVERGENCES.md](DIVERGENCES.md) | Every known way the port's behaviour or output differs from the PS2 game. |
| [UNUSED_CONTENT_AUDIT.md](UNUSED_CONTENT_AUDIT.md) | What each retail disc holds that the game never reaches, generated from the images: one section per disc. |

## Elsewhere

- [../BUILDING.md](../BUILDING.md): building, running the tests, CI and packaging.
- [../LEGAL.md](../LEGAL.md): what the repository may and may not contain, and the references its
  source was written from.
- [../THIRD_PARTY.md](../THIRD_PARTY.md): the third-party code and its licences.
- [../../README.md](../../README.md): the player's introduction and the guides.

## How these documents are written

They state only what the tree at HEAD does and pass the `docs_check` gate
(`python3 -I tools/check_docs.py`).

- A behaviour is cited by its file and symbol in the form `` `path` (`symbol`) ``, for example
  `` `port/platform/sched.c` (`ico_sched_run`) ``: the path in code, then the symbols, a section
  of the file or "header comment" in parentheses. Several citations in one place are separated by
  semicolons. Symbols, never line numbers.
- Each term is defined once in [ARCHITECTURE.md](ARCHITECTURE.md#terms) "Terms" and linked from
  its first use in a document's prose. A document's opening Files table (and this index) may use a
  term before that first link.
