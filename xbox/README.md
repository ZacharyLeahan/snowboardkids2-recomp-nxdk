# Snowboard Kids 2 for original Xbox

The Xbox executable runs the USA game's MIPS code as statically recompiled Pentium III code. It caches the local ROM in memory when space permits, falls back to disk for cartridge DMA, and runs F3DEX2 and S2DEX display lists using the RDP frontend and an NV2A backend for the main color buffers. The ABI1 command processor mixes game audio. The XODK build streams the game’s stereo PCM at its native sample rate through an Xbox APU voice. The nxdk build feeds the AC97 descriptor ring. The renderer currently targets the game's 320 × 240 framebuffer and doubles it for 640 × 480 output.

## ROM-free launcher and local gameplay build

The distributable launcher builds from the launcher sources and XODK alone. It locates the player's big-endian USA cartridge, verifies its SHA-1 and remembers its path. The private gameplay executable still contains statically translated game code. Players currently need to build that executable on their computer from their own cartridge. The gameplay build translates two routines from the verified ROM on Xbox. It stores them in `E:\UDATA\534B3202\gamecode.bin`, verifies the payload before reuse, and regenerates a damaged cache. The remaining routines come from the private computer-side build. Extending it to the complete game is tracked in [issue #8](https://github.com/ZacharyLeahan/snowboardkids2-recomp-nxdk/issues/8).

1. With the XODK setup described below, run `make -f xbox/launcher/Makefile launcher-zip`. The shareable output is `build-xbox/launcher/sk2-launcher.zip`, containing one file, `default.xbe`. This target can run before ROM preparation.
2. For private use, follow the XODK build instructions through `xbox/prepare.py`, including `--mod-recompiler`. Run `make -f xbox/xodk/Makefile -j8 local-game`. Put the resulting `build-xbox/xodk-game/game.xbe` beside the extracted launcher on your Xbox. Keep this locally generated binary private.
3. Open the launcher. Press **A** to search or **X** to browse to your ROM. Press **Start** to verify it and open the game's mod selector. Use the D-pad and **A** to choose mods, then **Start** to play. Each launch checks the ROM again. An unavailable ROM or missing local game binary produces an on-screen message.
4. Launching through this path selects the NV2A renderer and enables geometry interpolation on the tested Sunny Mountain race. See the motion measurements below for the scope of the 60 Hz comparison.

## Run

For XODK, mount `build-xbox/xodk-game/Snowboard_Kids_2.iso` in a 64 MiB xemu machine. The game directory is `build-xbox/xodk-game/xbox/` and includes the executable, the user's ROM, and the `nv2a.on` marker. XODK OpenGL handles on-screen geometry, and the scalar RDP handles offscreen targets. Keep the disc and staged game data private.

For the nxdk build, the corresponding paths are `build-xbox/snowboardkids2.iso` and `build-xbox/bin/`. Its GPU backend uses pbGL. Either build can select software rendering by omitting `nv2a.on` from the game directory.

| Xbox input | N64 input |
| --- | --- |
| Left stick | Control stick |
| A / X | A / B |
| Start / D-pad | Start / D-pad |
| Left / right trigger | Z / R |
| White (left shoulder) | L |
| Right stick | C buttons |
| Y / B | C-up / C-down |

Cartridge saves use a 512-byte EEPROM file at `E:\UDATA\534B3202\game.eep`. Controller Pak and rumble peripherals are currently reported as absent.

## Desktop launcher export

Use **Select ROM** to import your USA ROM. Once the launcher validates it, **Start game** launches the desktop version and **Export to original Xbox** opens the export destination picker. Both options are available immediately if you already imported a valid ROM.

Choose the parent folder for the export. Copy the resulting `Snowboard Kids 2` folder, including `default.xbe`, `snowboardkids2.z64` and `nv2a.on`, to your original Xbox. Launch `default.xbe` from the dashboard. A second export to the same destination asks you to choose another folder.

In **Mods**, enable the bundled packages you want before exporting. Xbox supports Quick Start, Nepo Kids, Mod Template, Randomizer (all 1.0.0), Time Trial (1.0.6), and Spectator (1.3.0) in builds that bundle it. Choose either Randomizer or Time Trial for Story Mode. Both replace its course selection, and the launcher checks for this conflict. Randomizer uses a separate `randomizer.eep` in the title save directory. To play Time Trial, enter Speed Cross at the Snow Town clock tower. Copy the exported `mods.txt` alongside the executable. Omit it for the stock game.

To choose mods on the original Xbox, place an empty `modmenu.on` beside the mod-enabled XODK executable. Each launch starts with the choices in `mods.txt`. Use the D-pad to select a mod, A to toggle it, and Start to play with those choices for this session. For Spectator, pause a race, select **Spectator**, and press A. D-pad Up opens the whole-course view. Start returns to the pause menu.

To build this edition of the desktop launcher, build the XODK target below first, then configure and build the desktop project as usual. CMake detects `build-xbox/xodk-game/xbox/default.xbe` at configuration time. To use an XBE from another build directory, pass `-DSK2_XBOX_XBE="/absolute/path/to/default.xbe"` to the desktop CMake configure command. The launcher embeds only the XBE. Each player supplies their own ROM locally, and players do not need XODK installed.

## Picture quality in xemu

The XODK renderer draws the edges of the opaque sky triangles before filling them. This covers the dotted lines that appeared along shared edges in Sunny Mountain at 2× resolution, including in interpolated frames. Two 30-second race captures per build sampled the upper 320 rows at 21 frames/s. Of 1,260 samples per build, 18 showed a confirmed dotted sky line with the original draw and none did with the edge pass. The one flagged image in the updated build showed a fence. In 256 paired sky-mesh replays the edge pass also removed the known 93-pixel line and introduced no detected lines. The story menu, save prompt and opening dialogue matched the control pixel for pixel.

A single-pass experiment aligned the blue triangles to a 1/16-pixel grid. It fixed the captured pose and showed no new dotted lines in 255 paired sky-mesh comparisons. Across two 30-second captures of the full race scene per build, the same change increased the number of sampled frames with visible dotted lines from 34 of 1,260 to 112 of 1,260. The experiment was dropped.

The XODK build defaults to 4:3. For a wider race view, add an empty file named `widescreen.on` next to `default.xbe` before creating the disc, and select 16:9 in xemu. The camera shows more scenery on either side. Single-player race indicators move to the edges and menus retain their original proportions.

The Xbox GPU blends distance fog using the fog amount supplied at each vertex. Projected shadows use a slope-scaled depth tolerance. Interpolated frames also interpolate vertex depth to keep the snowboard visible on moving slopes.

For flat-shaded F3DEX2 triangles, the Xbox uses the first vertex's RGB at all three corners and keeps each corner's alpha. This restores the orange roof during the Sunny Mountain flyover. In matching views, a patch near the roof peak had median RGB (255, 130, 39) on Windows and Xbox, up from (121, 72, 39) on the earlier Xbox build.

The Xbox renderer point-samples the course-title lettering when the game uses its one-cycle, 4-bit indexed coverage mode with transparent black texels. This keeps the lettering sharp and lets the sign show through at its edges. In two 2× widescreen xemu captures, every RGB pixel in the 605 × 45 “Sunny Mountain” lettering crop matched the native Windows capture at the same coordinates. The dialogue uses this coverage mode with white modulation. After applying the same sampling rule there, the 440 × 75 “Enter Damien” text crop matched Windows pixel for pixel.

The XODK renderer reads the game's texture-filter setting for each draw. Snow, mountains and clouds use the NV2A's linear filter when the game requests smoothing. Point-sampled art and copy-cycle sprites keep their original sampling. The intermediate and original frames use the same filter.

For sharper polygon edges in xemu, set the internal resolution scale to 2x. This keeps the port's 4:3 framing and renders at 1280 x 960 internally. In one 20-second Sunny Mountain opening with sound, xemu 0.8.139 using OpenGL at 2x displayed 1,133 frames (56.65 FPS) and ran 600 simulation updates. The Windows renderer can also expand the field of view on a widescreen display.

## Build

For XODK use the v0.1.13 SDK release, LLVM 21, Git, Python 3.11 or newer, CMake, Ninja and a host C++ compiler. On Linux set `XODK_DIR` to the unpacked SDK folder containing `xodk.mk`. The matching SDK source supplies the internal kernel and synchronization declarations used by the runtime. [XODK v0.1.13](https://github.com/kooscode/xodk/releases/tag/v0.1.13) From the repository root run the following commands with the path to your own big-endian USA ROM. The preparation script verifies its SHA-1 before generating any game code.

```sh
git submodule update --init snowboardkids2-recomp-syms lib/N64ModernRuntime
git -C lib/N64ModernRuntime submodule update --init --recursive N64Recomp
cmake -S lib/N64ModernRuntime/N64Recomp -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-host --target N64RecompCLI OfflineModRecomp -j8
git clone --depth 1 --branch v0.1.13 --sparse https://github.com/kooscode/xodk.git build-xbox/xodk-source
git -C build-xbox/xodk-source sparse-checkout set src/runtime
python xbox/prepare_rdp.py --sdk xodk
python xbox/prepare.py "/path/to/Snowboard Kids 2 (USA).z64" build-host/N64Recomp --mod-recompiler build-host/OfflineModRecomp
make -f xbox/xodk/Makefile -j8 iso
```

On Windows the recompiler executable is `build-host/N64Recomp.exe`. The SDK ships Linux packaging tools. This port was also built with MSYS2 and portable LLVM 21.1.8, using a native build of XODK’s v0.1.13 `tools/cxbe` and a native `extract-xiso`. For the nxdk control build, activate nxdk, run `python xbox/prepare_rdp.py --sdk nxdk`, then run `make -C xbox -j8`. The Xbox build uses the pinned game symbols, the recompiler from the pinned N64ModernRuntime, and a pinned [ParaLLEl N64](https://github.com/libretro/parallel-n64/tree/e45e68bcccfd43acf0d4676243712c58b1d4dbe2) graphics/audio implementation. Unsupported guest services print their name and stop the calling thread to aid debugging.

## XODK emulator comparison

With the sky edge fix enabled, four 20-second, sound-on Sunny Mountain starts on xemu 0.8.139 (Vulkan, 2×, 16:9) measured 60.00, 59.85, 59.80 and 60.00 Xbox scanouts/s. Four controls using the original sky draw measured 60.00, 59.95, 59.75 and 59.96 scanouts/s. These runs support the visual fix at essentially the same performance. The two most recent fixed-build runs began on race frame zero, with one human and four racers. The first five seconds averaged 59.4 and 60.0 scanouts/s, with 30.01 and 29.99 simulation updates/s over the entire window.

Windows Graphics Capture sampled the moving center of the xemu window on a 144 Hz desktop during those last two fixed-build runs. The picture changed about 60 times/s. The 95th-percentile gap was 20.9 ms in both, and the longest gaps were 41.7 and 34.8 ms. The native Windows reference reached 143.7 visible changes/s on the same desktop at its display-rate setting. The native capture used a separate race start with Quick Start and Time Trial enabled. The recorded Xbox stereo had no silent 10 ms blocks, guest padding or capture discontinuities. In two additional fixed-build race recordings, Xbox process audio averaged about 30 dB lower in RMS level than the Windows reference. The cause of that difference is unverified.

A stock 4:3 race with the same executable measured 59.96 scanouts/s, 29.99 simulation updates/s and a 34.8 ms worst visible gap. With Quick Start and Time Trial enabled, separate runs reached 60.00 scanouts/s in 16:9 and 59.60 in 4:3. Runtime flags confirmed both mod selections, with zero guest padding and zero recorded audio discontinuities in each run.

A clean build of the stock game reached **59.95 and 59.70 scanouts/s** in two successive 20-second Sunny Mountain runs. The first five seconds averaged 59.8 and 58.8. Other runs of the same executable ranged down to 53.90 FPS. Its executable code and game data matched the packaged stock build byte for byte. A release-build comparison that doubled the maximum audio buffer length reduced callbacks from about 1,730 to 880 per race window. It gained 4.45 FPS in one pair and lost 1.01 FPS in the reverse pair. All eight runs testing buffer length and reserve had zero guest audio padding.

Two independent window captures checked how often the picture actually changed in the stock widescreen race. In the first 20 playable seconds, the middle of the xemu window showed **57.86 and 58.02 distinct frames/s**. The Xbox scanout counter measured 57.91 and 58.05 in the same windows. The visible rate in the opening five seconds was 53.8 and 53.4 FPS. Both captures on the 144 Hz Windows desktop had a 95th-percentile interval of 20.87 ms between image changes, a 99th percentile of 34.79 ms and a longest gap of 48.70 ms. The capture sampled pixels inside the race view and used Windows Graphics Capture timestamps. The same executable averaged 58.85 and 58.35 scanouts/s in the two surrounding runs with window capture off. All four runs had sound on and zero guest audio padding.

With all five bundled mods disabled, the packaged executable displayed **55.85 and 58.11 FPS in 16:9** over the first 20 seconds of Sunny Mountain in xemu (Vulkan, 2×). The first five seconds averaged 49.0 and 55.2 FPS. The following fifteen averaged 58.13 and 59.13. Both stereo captures had zero discontinuities and a longest all-zero interval of 0.75 ms on either channel. A separate stock 4:3 race displayed 57.25 FPS. The stock runs recorded approximately 30 simulation updates/s and zero guest audio padding. Live game state in both aspect ratios confirmed four racers, including one human. The same executable with Quick Start and Time Trial enabled displayed 58.60 and 58.30 FPS in 16:9 across the matched comparisons.

The port also ran on [XODK v0.1.3](https://github.com/kooscode/xodk/releases/tag/v0.1.3). Four 20-second Sunny Mountain races on the same xemu Vulkan setup (2×, widescreen, sound on) compared SDK versions in alternating pair order. With Quick Start and Time Trial enabled in both builds, v0.1.1 displayed 57.11 and 54.71 FPS. Version 0.1.3 displayed 57.96 and 57.10 FPS, averaging 1.62 FPS more across these runs. In the opening five seconds the newer SDK gained 3.0 FPS in one pair and lost 1.8 in the other. The two v0.1.3 runs generated 28.98 and 28.53 fresh game frames per second, with 49–50 ms worst display intervals. All four simulations ran at 30.03–30.08 updates/s, with zero guest audio padding and zero loopback capture discontinuities. The sample does not establish a repeatable SDK improvement at the grid.

With the regular game executable, a separate comparison on the same host averaged 57.15 displayed FPS with Vulkan (58.25 and 56.05) and 53.34 with OpenGL (53.26 and 53.41). Both Vulkan runs started at the first playable frame and had zero guest audio padding. These figures describe emulator performance.

On an RTX 4050 Laptop GPU, xemu's Vulkan renderer delivered the smoother Sunny Mountain start at 2× in widescreen. Two 20-second runs per backend used the same sky-coverage test executable, with sound enabled, starting on the first playable race frame. Vulkan averaged **57.53 displayed FPS** (28.76 fresh game frames/s) and OpenGL averaged **54.98** (27.51 fresh frames/s). On Vulkan, 94–97% of flips arrived one refresh after the preceding flip. Its longest gap was 50 ms, and its lowest one-second count was 48 in both runs. Simulation stayed near 30 updates/s with zero guest audio padding on both backends.

Separate profiling runs on both backends counted about 860 primitives per fresh frame in the first five playable seconds and about 640 over the following fourteen measured seconds. The more crowded opening also took longer to render each fresh frame. These emulator results apply to this host and build.

In two matched pairs of 20-second Sunny Mountain openings at 2× in widescreen xemu with sound, the fixed-point matrix optimization raised the mean from 51.44 to 55.28 displayed FPS. Fresh game frames rose from 25.73 to 27.71 per second. Simulation held at 29.98–30.00 updates per second in the optimized runs, and the longest interval between displayed frames was 50 ms in both. A second comparison with source-frame timing instrumentation measured 52.58 FPS before the change and 52.91 after it. The size of the gain varied across runs. A separate test compared 3.2 million matrix output elements against the pinned implementation. Every element matched. The opening grid still falls short of steady 60 FPS.

The Xbox renderer skips fixed-point multiplications by zero in common camera and model matrices. In a separate four-run comparison this raised the mean from 51.58 to 53.98 displayed FPS. The two optimized runs had worst frame gaps of 50 and 46 ms, versus 60 and 62 ms before the change. The packaged build displayed 53.85 FPS in 16:9 and 53.80 FPS in 4:3 over the first 20 seconds from the race HUD. Both ran at approximately 30 simulation updates per second and produced stereo audio with zero capture discontinuities or silent 10 ms blocks on either channel.

With the native APU voice, two matched 20-second Sunny Mountain openings at 2× in widescreen xemu averaged 51.15 and 49.55 displayed FPS. The previous SDL path averaged 49.25 and 48.11 FPS. Simulation ran at 29.90 and 29.95 updates per second on the APU runs. Their longest guest display intervals were 65 and 49 ms. Across a separate minute of game audio with the same refill policy, the APU inserted zero padding frames. The stereo capture reported no discontinuities and neither channel had a silent 10 ms block.

Two diagnostic races replaced the music with a separate continuous tone on each channel. After capture startup, both APU recordings retained both tones throughout. The SDL recordings had three and four brief amplitude drops per channel. One APU recording showed a brief shift in the tones’ phase.

Before interpolation, in 64 MiB xemu 0.8.139, XODK v0.1.1 and the nxdk depth-correction build each presented 600 complete frames in 20.00 seconds on Sunny Mountain lap one (30.00 FPS). Both runs used the NV2A renderer, live controller input and enabled sound. Samples cover different stretches of the opening lap. A Windows speaker-loopback recording had active stereo output in every full second of each sample. Another XODK lap-one sample measured 30.03 FPS. Streaks remained visible on the distant scenery. These measurements cover emulator performance only.

The main game queue receives one message every two video retraces. XODK keeps the original input, physics and audio timing and draws a midpoint between consecutive projected vertex positions. Vertices with an ambiguous match or a large jump use their current position. When the final graphics task completes, the renderer can show the midpoint and draw the original frame before its scheduled VI swap.

The port computes the intermediate geometry. XODK can queue a finished frame and let the CPU prepare the next one while the queue has room. The pbGL version used by the nxdk build waits for the GPU to become idle on each swap. Underneath pbGL, nxdk's `pb_finished()` can queue a display flip. An interpolated nxdk build using that path has yet to be benchmarked.

On build `3fb1452`, Sunny Mountain showed 1,105 frames in the opening 20.015 seconds (55.21 FPS) and 3,583 over the following 60.00 seconds (59.72 FPS). The XODK vblank handler increments its frames-shown counter when the display flips to a queued buffer. The guest race-update counter advanced 601 and 1,801 times respectively. Neither window overflowed the replay buffers. Windows speaker loopback captured 59.75 seconds of 48 kHz stereo during the longer window, with active signal in every second. These are live race samples from xemu 0.8.139 with 64 MiB and OXOS 0.4.14. The opening grid still drops below 60 FPS.

On an original Xbox, a private benchmark of the playable port ran the same Sunny Mountain opening using either statically compiled game logic or two locally prepared routines. The course lookup ran 600 times per trial. The cutscene lookup was idle. Across two runs per mode, the renderer finished 20.76 fresh frames/s with static code and 20.85 with the local BIN. This counter advances once per original frame and excludes the interpolated midpoint.

A separate run with the BIN, sound enabled, and neutral input read the GPU driver's displayed-buffer counter. Across race updates 5–605, the Xbox showed 836 buffers in 20.314 seconds (41.15 displayed FPS, 20.53 fresh frames/s). Across updates 605–2405 it showed 3,455 in 60.069 seconds (57.52 displayed FPS, 28.77 fresh frames/s). The rider eventually reached the course boundary. A diagnostic that bypassed audio synthesis reached 57.51 and 60.01 displayed FPS in the same windows. Sampling every sixteenth audio command list during a sound-enabled grid run attributed 47.6% of measured command cycles to envelope mixing, 26.6% to resampling, and 14.2% to ADPCM decoding. A locked 60 displayed FPS with sound on the physical starting grid remains open.

Simplifying the envelope mixer's vector comparisons and aligned loads/stores raised the sound-enabled opening from 41.15 and 41.18 displayed FPS in two stock runs to 43.14, 43.27 and 43.43 in three optimized runs. The following minute measured 58.14 displayed FPS in one optimized run. The Xbox capture contained active audio. A host comparison over 4,096 synthetic envelope commands produced identical audio memory, saved envelope state, accumulators and comparison flags.

On the same physical Xbox with XODK v0.1.13, the envelope-optimized game displayed 39.70 and 39.76 FPS across updates 5 through 605 of Sunny Mountain with the local BIN, four racers, neutral input and sound enabled. A third run sampled individual refreshes. The display changed on 788 observed refreshes and repeated the previous buffer on 409. Eight refreshes could not be resolved individually. These figures count flips to finished buffers and include interpolated frames. The separate nxdk/pbGL target built against XboxDev/nxdk commit `848bc0e9`. The race measurements above used XODK.

The XODK audio resampler now uses 32-bit fixed-point products for its four-tap filter. In 4,096 synthetic commands the sample memory and saved state matched the original byte for byte. Applied alone on v0.1.13, it raised the opening to 40.02 and 40.22 displayed FPS. Across the final eight complete profiling intervals in each run, audio mixing took 13.8 and 13.6 ms per fresh frame before the change and 11.0 and 10.7 ms after it. A 13.96-second hardware capture from the first optimized run contained active stereo sound.

An experimental renderer produced two intermediate geometry poses between fresh frames during the race. It displayed 45.75 FPS at the grid, generating 15.27 fresh frames/s, and 58.43 displayed FPS during the following minute (19.47 fresh). A version that periodically retried the normal two-pose path reached 44.27 displayed and 16.51 fresh at the grid, then 58.15 displayed and 28.25 fresh in the following minute. The guest simulation advanced at 29.84 to 30.01 updates/s. The playable build retains one intermediate pose to preserve the higher fresh-frame rate.

Timing the regular two-pose renderer over a separate 20.002-second opening counted 403 fresh frames and 806 displayed buffers. Per fresh frame, processing the guest display lists and issuing their first draws took 27.43 ms, swapping the midpoint took 0.04 ms, replaying the original geometry took 3.34 ms, and the final swap took 5.75 ms. These are elapsed times on the console. The GPU command buffer recorded zero waits for space during this window.

### Experimental race motion diagnostics

On XODK, an empty `smooth60.on` beside the XBE enables geometry interpolation for the tested single-player, four-racer Sunny Mountain race in the USA version. Each graphics task carries its game tick. The GPU interpolates matching vertices from buffered race geometry for each display refresh. HUD draws retain their screen positions. The presentation clock trails the source by five refreshes (about 83 ms at 60 Hz). Controller-to-display latency has not been measured.

Add `motiondebug.on` alongside `smooth60.on` to draw fixed yellow crosshairs on the course, ticks around the right-hand progress bar and rulers beside the footer. The Xbox draws them after the race geometry. Remove the debug marker for ordinary play.

Two independently captured Windows and hardware Xbox runs used the same course and inputs. In the 960-frame steering comparison both recordings had one group of tracked course features reverse direction, zero hold-then-step events and zero measured movement of the rank suffix and coin text. In a separate 540-frame straight run the lower-course tracker flagged one hold on Xbox and zero on Windows. The preceding blended Xbox preview had 15 such flags. These tests measure visible motion in the sampled sections. The simulation retains its original tick rate.

The tree-line streak came from a 128-texel strip with a 32-texel wrap period. The NV2A texture upload now repeats the source within the clamp extent, preserving the trees across the full strip.

Two Sunny Mountain command traces recorded 5,376 and 2,926 textured draws. In each sampled two-cycle material, the second cycle passed through the first cycle's result. Neither trace showed a second texture contributing to the output.

A separate dotted line in the blue sky appeared in three of 318 sampled Xbox flyover frames at 2× and zero of 60 Windows frames. Drawing the opaque sky at two small offsets before its normal draw covered the exposed background in all 318 corresponding Xbox test captures. This remains experimental. Over the first 20 seconds after the race became playable, the extra passes reduced mean displayed FPS from 55.95 to 52.31 in two matched pairs with sound. All four runs started within one simulation tick of the same point.

At 2× internal resolution in 16:9, simplifying the NV2A texture equations raised the mean opening-grid rate from 43.60 to 46.28 displayed FPS. In a separate comparison, combining the audio mixer's four partial gain products into one signed fixed-point multiply raised the mean from 45.18 to 50.76 FPS. Each comparison used two 20-second Sunny Mountain starts per build in reversed order, with OpenGL and sound enabled. Another emulator was active on the host. These results describe the gain within each comparison.

With the faster mixer, the race ran at 29.7–29.8 updates per second. The longest displayed-frame intervals were 63 and 50 ms on the guest clock. Process-only stereo captures contained no silent 10 ms blocks or reported capture discontinuities. A separate 4,096-command comparison against the pinned mixer produced byte-identical audio memory and saved envelope state, including saturated gains, overlapping buffers and wraparound at the end of audio memory.

A follow-up combined the dry and wet sample calculations. With the same run order and settings, this raised the mean from 49.41 to 53.46 displayed FPS. The two runs reached 55.85 and 51.06 FPS, with worst intervals of 48 and 51 ms and 29.83–29.95 simulation updates per second. Both stereo captures had zero reported discontinuities and no silent 10 ms blocks. Comparing the full audio memory, saved envelope, vector accumulator and condition flags after each of 4,096 commands produced identical bytes to the pinned mixer.

Two instrumented 20-second runs traced dropped frames at the Sunny Mountain starting grid with widescreen, 2× resolution and sound. The game began rendering 596 and 598 frames. While the preceding graphics work was still in flight, the game replaced 132 and 103 pending frames before submitting them. Every submitted final task matched its display buffer. Counting display flips, including interpolated midpoints, gave 46.30 and 49.36 FPS. The longest intervals on the guest clock were 67 and 65 ms, and both runs maintained about 29.9 simulation updates per second.

An experimental build submitted pending work immediately. It eliminated replacements in both runs, but simulation fell to 26.03 and 24.30 updates per second, with 51.61 and 48.15 displayed FPS. The playable build retains the original scheduling.

xbased 1.2.15 ran the nxdk control. It stopped in XODK startup on the unimplemented kernel import `RtlVsnprintf`. Use xemu for the XODK build.

## Validation

A 64 MiB xemu run booted through the Atlus and Racdym screens, accepted menu input, created a new Story session, loaded character selection, and entered the first three-lap race. During lap one the rider collected coins and the guest player-one steering value changed from +31 to 0 after release. A separate xbased run displayed the Atlus boot screen. Persistent save reload, multiplayer and a full race finish still need testing.

The NV2A renderer presents when the game requests the completed color buffer. In xbased, Sunny Mountain lap one showed the rider, course and HUD together. There were 601 game-requested swaps in 20.031 seconds (30.0 FPS). The 95th-percentile interval was 33.6 ms and the longest was 34.3 ms. Windows uses RT64 for high-refresh interpolation. The nxdk renderer displays the frames generated by the game.

On a physical Xbox, GPU build `fdce050` reached lap one of Sunny Mountain. It submitted 592 graphics-task presentations in 20.197 seconds (29.3 per second). That build could show the world and HUD in separate presentations, so the complete-frame rate remains unknown. Across those ten two-second windows the 95th-percentile interval ranged from 71 to 85 ms, with a longest interval of 100 ms. The course showed stretched geometry and textures. A 48 kHz stereo HDMI capture during lap one contained 11.885 seconds of audio. Both channels were exactly zero for 6.2% of the recording, with a longest continuous gap of 25 ms. The run ended with a logged controller return to the dashboard.

Hold both triggers, Back, and Start together on controller one for one second to return to the dashboard. For diagnostics on a hard-drive installation, place an empty `profile.on` beside the executable. Each launch appends startup milestones and any controller-triggered return to `boot.log`. Each launch also starts a fresh `profile.csv` with presentations, cumulative graphics and present times, and presentation intervals in milliseconds. The per-window 95th percentile saturates at 250 ms. The maximum is uncapped.

On physical hardware, build `9fd62f2` showed the rider and HUD together at the Sunny Mountain starting line and again 36 seconds later on lap one. Stretched polygons obscured parts of the course. A 30-second HDMI capture overlapping those images contained 29.78 seconds of 48 kHz stereo PCM, all zero. The console subsequently lost HDMI signal without a dashboard chord, and dashboard FTP was unreachable. The cause of the interruption is undetermined.

The recovered profile from that run records 384 complete presentations in the final 20.294 seconds (18.9 FPS). Across those ten windows, the 95th-percentile intervals were 58–73 ms and the longest interval was 75 ms. AC97 initialization returned successfully. The boot log contains no dashboard-return entry for this launch.

For the affected nxdk audio HAL revision, the Xbox build applies the [nxdk AC97 warm-start patch](https://github.com/XboxDev/nxdk/pull/806) to a local build copy. The audio columns in `profile.csv` count analog and digital descriptor advances, stereo frames copied from the FIFO and stereo frames padded with zero. Subtract consecutive rows to inspect a window. Verify audible output separately with an HDMI capture.

On the physical Xbox, diagnostic build `532e9d2` presented 290 complete frames in the final 20.292 seconds of Sunny Mountain lap one (14.3 FPS). Both AC97 engines advanced 3,805 descriptors. The audio worker copied 948,522 stereo frames and padded 25,558 frames with silence. A 32.675-second HDMI excerpt from lap one had active audio in every second. Both channels were zero for 2.78% of the excerpt, with ten gaps of at least 10 ms and a longest gap of 14.5 ms. The test ended via the controller dashboard shortcut. This is one launch with active sound.

On the same console, `ff66e81` presented 474 complete frames in the final 20.180 seconds of Sunny Mountain lap one (23.5 FPS). The longest frame took 80 ms. Graphics tasks accounted for 7.426 seconds, including 240 ms hashing textures and 304 ms handling texture cache misses. The AC97 worker added zero frames of silence in the timing window. A separate 23.92-second HDMI sample during the race had a longest all-zero stretch of 3.27 ms.

An Xbox-only trial reduced the guest presentation lead from three retraces to one. It presented 394 frames in 20.220 seconds (19.5 FPS), so the port retains the original timing. These samples cover the same course with live controls and do not use a deterministic replay. Both runs ended with logged dashboard shortcuts.

The interrupted direct-push experiment saved 55.435 seconds of profiling. Its last two windows contained 82 presentations in 4.051 seconds and both AC97 cursors advanced. The HDMI recording was silent. That short sample does not establish sustained race performance with sound.

In a later lap-one comparison, the restored `ff66e81` build presented 391 frames in 20.294 seconds (19.27 FPS). An experimental word-copy implementation presented 395 frames in 20.246 seconds (19.51 FPS). Both runs used the same timed controller sequence and produced active HDMI audio during the 32-second capture. The longest all-zero stretches were 4.23 and 3.73 ms respectively. Live race variation exceeds the observed difference between these samples.
