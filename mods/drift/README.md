# Drift Boost for Snowboard Kids 2: Recompiled

**Playtest build (1.4.0).** The drift doesn't feel quite right yet, but it's a start.

![A rider carves around Sunny Mountain’s lakeside bend, throws sparks, and boosts out of the turn.](sunny-mountain.gif)

[Download Drift Boost for Windows (.zip)](https://raw.githubusercontent.com/ZacharyLeahan/snowboardkids2-recomp-nxdk/main/mods/drift/snowboardkids2_drift.zip) · [Watch the corner with sound (.mp4)](https://raw.githubusercontent.com/ZacharyLeahan/snowboardkids2-recomp-nxdk/main/mods/drift/lakeside-drift.mp4)

In the Windows launcher, open **Mods → Install Mods**, select `snowboardkids2_drift.zip`, and enable **Drift Boost**.

Steer left, then press **LB**, or steer right, then press **RB**. On a keyboard use **E** for the left bumper and **R** for the right bumper. Press while the board is moving on the ground. It hops into the slide. Holding a bumper before you turn does not start one.

Hold the matching bumper to keep the board carving. Steer harder into the corner to tighten the line and build charge faster. Center the stick for a medium arc or steer outward to widen it while keeping your charge. You can start the next drift during a turbo. Release the bumper to spend the highest tier you earned.

| Sparks | Turbo | Boost duration at 30 updates/s |
| --- | --- | --- |
| Blue | Mini-Turbo | 0.63 seconds |
| Orange | Super Mini-Turbo | 1.67 seconds |
| Pink | Ultra Mini-Turbo | 2.63 seconds |

Pink takes about 2.4 seconds of strong inward steering after landing, or about six seconds on a wide line. It stays charged until you release or break the drift. The board-edge scrape and the release puff follow the slide.

The two charge rates and countersteering follow [Pianist15’s guide to soft-drifting](https://www.speedrun.com/mk8dx/guides/bsdh3). The hop, spark progression, and release boost are inspired by [Nintendo’s Mario Kart 8 Deluxe guide](https://www.nintendo.com/jp/ichikara/aabpa/index_en.html). The split bumper controls and boost tuning are specific to Snowboard Kids 2.

## Build

From a Windows checkout with the decompilation submodule initialized, run `package.ps1` with Python 3, a MIPS-capable Clang, ELF LLD, a Windows C compiler with SDL2 development files, and RecompModTool on PATH. The script accepts `-Clang`, `-Linker`, `-HostCC`, and `-ModTool` overrides and writes `build/snowboardkids2_drift.zip`.

To run the steering and boost regression tests from this folder, compile `tests/drive_test.c` with a host C compiler and run the resulting executable. The tests exercise both sides and every release frame through a full charge.
