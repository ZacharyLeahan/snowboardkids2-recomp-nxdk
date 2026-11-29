# Snowboard Kids 2 for original Xbox

The Xbox executable runs the USA game's MIPS code as statically recompiled Pentium III code. It caches the local ROM in memory when space permits, falls back to disk for cartridge DMA, and runs F3DEX2 and S2DEX display lists through the single-worker angrylion software renderer. The ABI1 command processor mixes game audio. The Xbox playback backend resamples stereo to 48 kHz and feeds the AC97 descriptor ring. The renderer currently targets the game's 320 × 240 framebuffer and doubles it for 640 × 480 output.

## Run

Copy the contents of `build-xbox/bin` into one game directory on a homebrew-enabled original Xbox. Launch `default.xbe` from the dashboard. The executable expects `snowboardkids2.z64` beside it. For xemu, mount the locally built `build-xbox/snowboardkids2.iso` and use a 64 MiB machine. The staged directory and disc contain private game data.

Place an empty `nv2a.on` beside the executable to enable the experimental GPU renderer. It draws the main color buffers with the NV2A through [pbGL](https://github.com/fgsfdsfgs/pbgl/tree/017ab17c4530bf3e2ad446a50de9b18ea6011548). Offscreen RDP targets use the software renderer. Remove the marker to select software rendering on the next launch.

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

## Build

Use a shell with Git, Python 3, CMake, Ninja, a host C++ compiler and the activated nxdk toolchain. On Windows use an MSYS2 MinGW64 shell. Set `NXDK_DIR` to your SDK checkout. From the repository root run the following commands with the path to your own big-endian USA ROM. The preparation script verifies its SHA-1 before generating any game code.

```sh
git submodule update --init snowboardkids2-recomp-syms lib/N64ModernRuntime
git -C lib/N64ModernRuntime submodule update --init --recursive N64Recomp
cmake -S lib/N64ModernRuntime/N64Recomp -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-host --target N64RecompCLI -j8
python xbox/prepare_rdp.py
python xbox/prepare.py "/path/to/Snowboard Kids 2 (USA).z64" build-host/N64Recomp.exe
make -C xbox -j8
```

Use `build-host/N64Recomp` on Linux. The Xbox build uses the pinned game symbols, the recompiler from the pinned N64ModernRuntime, and a pinned [ParaLLEl N64](https://github.com/libretro/parallel-n64/tree/e45e68bcccfd43acf0d4676243712c58b1d4dbe2) graphics/audio implementation. Unsupported guest services print their name and stop the calling thread to aid debugging.

## Validation

A 64 MiB xemu run booted through the Atlus and Racdym screens, accepted menu input, created a new Story session, loaded character selection, and entered the first three-lap race. During lap one the rider collected coins and the guest player-one steering value changed from +31 to 0 after release. A separate xbased run displayed the Atlus boot screen. Persistent save reload, multiplayer and a full race finish still need testing.

On a physical Xbox, GPU build `fdce050` reached lap one of Sunny Mountain. It submitted 592 frames in 20.197 seconds (29.3 FPS). Across those ten two-second windows the 95th-percentile interval ranged from 71 to 85 ms, with a longest interval of 100 ms. The course showed stretched geometry and textures. A 48 kHz stereo HDMI capture during lap one contained 11.885 seconds of audio. Both channels were exactly zero for 6.2% of the recording, with a longest continuous gap of 25 ms. The run ended with a logged controller return to the dashboard.

Hold both triggers, Back, and Start together on controller one for one second to return to the dashboard. For diagnostics on a hard-drive installation, place an empty `profile.on` beside the executable. Each launch appends startup milestones and any controller-triggered return to `boot.log`. Each launch also starts a fresh `profile.csv` with presentations, cumulative graphics and present times, and presentation intervals in milliseconds. The per-window 95th percentile saturates at 250 ms. The maximum is uncapped.
