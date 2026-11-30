# Snowboard Kids 2 for original Xbox

The Xbox executable runs the USA game's MIPS code as statically recompiled Pentium III code. It caches the local ROM in memory when space permits, falls back to disk for cartridge DMA, and runs F3DEX2 and S2DEX display lists using the RDP frontend and an NV2A backend for the main color buffers. The ABI1 command processor mixes game audio. The XODK build sends the mixed stereo samples to SDL3. The nxdk build feeds the AC97 descriptor ring. The renderer currently targets the game's 320 × 240 framebuffer and doubles it for 640 × 480 output.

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

Use **Select ROM** to import your USA ROM. Once the launcher validates it, **Start game** launches the desktop version and **Create original Xbox game** opens the export destination picker. Both options are available immediately if you already imported a valid ROM.

Choose the parent folder for the export. Copy the resulting `Snowboard Kids 2` folder, including `default.xbe`, `snowboardkids2.z64` and `nv2a.on`, to your original Xbox. Launch `default.xbe` from the dashboard. A second export to the same destination asks you to choose another folder.

In **Mods**, enable the bundled packages you want before exporting. Xbox supports Quick Start, Nepo Kids, Mod Template, Randomizer (all 1.0.0), and Time Trial (1.0.6). Choose either Randomizer or Time Trial for Story Mode. Both replace its course selection, and the launcher checks for this conflict. Randomizer uses a separate `randomizer.eep` in the title save directory. To play Time Trial, enter Speed Cross at the Snow Town clock tower. Copy the exported `mods.txt` alongside the executable. Omit it for the stock game.

To build this edition of the desktop launcher, build the XODK target below first, then configure and build the desktop project as usual. CMake detects `build-xbox/xodk-game/xbox/default.xbe` at configuration time. To use an XBE from another build directory, pass `-DSK2_XBOX_XBE="/absolute/path/to/default.xbe"` to the desktop CMake configure command. The launcher embeds only the XBE. Each player supplies their own ROM locally, and players do not need XODK installed.

## Build

For XODK use the v0.1.1 SDK release, LLVM 21, Git, Python 3.11 or newer, CMake, Ninja and a host C++ compiler. On Linux set `XODK_DIR` to the unpacked SDK folder containing `xodk.mk`. The matching SDK source supplies the internal kernel and synchronization declarations used by the runtime. [XODK v0.1.1](https://github.com/kooscode/xodk/releases/tag/v0.1.1) From the repository root run the following commands with the path to your own big-endian USA ROM. The preparation script verifies its SHA-1 before generating any game code.

```sh
git submodule update --init snowboardkids2-recomp-syms lib/N64ModernRuntime
git -C lib/N64ModernRuntime submodule update --init --recursive N64Recomp
cmake -S lib/N64ModernRuntime/N64Recomp -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-host --target N64RecompCLI OfflineModRecomp -j8
git clone --depth 1 --branch v0.1.1 --sparse https://github.com/kooscode/xodk.git build-xbox/xodk-source
git -C build-xbox/xodk-source sparse-checkout set src/runtime
python xbox/prepare_rdp.py --sdk xodk
python xbox/prepare.py "/path/to/Snowboard Kids 2 (USA).z64" build-host/N64Recomp --mod-recompiler build-host/OfflineModRecomp
make -f xbox/xodk/Makefile -j8 iso
```

On Windows the recompiler executable is `build-host/N64Recomp.exe`. The SDK ships Linux packaging tools. This port was also built with MSYS2 and portable LLVM 21.1.8, using a native build of XODK�s v0.1.1 `tools/cxbe` and a native `extract-xiso`. For the nxdk control build, activate nxdk, run `python xbox/prepare_rdp.py --sdk nxdk`, then run `make -C xbox -j8`. The Xbox build uses the pinned game symbols, the recompiler from the pinned N64ModernRuntime, and a pinned [ParaLLEl N64](https://github.com/libretro/parallel-n64/tree/e45e68bcccfd43acf0d4676243712c58b1d4dbe2) graphics/audio implementation. Unsupported guest services print their name and stop the calling thread to aid debugging.

## XODK emulator comparison

Before interpolation, in 64 MiB xemu 0.8.139, XODK v0.1.1 and the nxdk depth-correction build each presented 600 complete frames in 20.00 seconds on Sunny Mountain lap one (30.00 FPS). Both runs used the NV2A renderer, live controller input and enabled sound. Samples cover different stretches of the opening lap. A Windows speaker-loopback recording had active stereo output in every full second of each sample. Another XODK lap-one sample measured 30.03 FPS. Streaks remained visible on the distant scenery. These measurements cover emulator performance only.

The main game queue receives one message every two video retraces. XODK keeps the original input, physics and audio timing and draws a midpoint between consecutive projected vertex positions. Vertices with an ambiguous match or a large jump use their current position. When the final graphics task completes, the renderer can show the midpoint and draw the original frame before its scheduled VI swap.

The port computes the intermediate geometry. XODK can queue a finished frame and let the CPU prepare the next one while the queue has room. The pbGL version used by the nxdk build waits for the GPU to become idle on each swap. Underneath pbGL, nxdk's `pb_finished()` can queue a display flip. An interpolated nxdk build using that path has yet to be benchmarked.

On build `3fb1452`, Sunny Mountain showed 1,105 frames in the opening 20.015 seconds (55.21 FPS) and 3,583 over the following 60.00 seconds (59.72 FPS). The XODK vblank handler increments its frames-shown counter when the display flips to a queued buffer. The guest race-update counter advanced 601 and 1,801 times respectively. Neither window overflowed the replay buffers. Windows speaker loopback captured 59.75 seconds of 48 kHz stereo during the longer window, with active signal in every second. These are live race samples from xemu 0.8.139 with 64 MiB and OXOS 0.4.14. The opening grid still drops below 60 FPS.

The tree-line streak came from a 128-texel strip with a 32-texel wrap period. The NV2A texture upload now repeats the source within the clamp extent, preserving the trees across the full strip.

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
