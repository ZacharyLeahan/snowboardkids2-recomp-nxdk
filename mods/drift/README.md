# Drift Boost for Snowboard Kids 2: Recompiled

![A rider carves around Sunny Mountain’s lakeside bend, throws sparks, and boosts out of the turn.](sunny-mountain.gif)

[Download Drift Boost for Windows (.zip)](https://raw.githubusercontent.com/ZacharyLeahan/snowboardkids2-recomp-nxdk/main/mods/drift/snowboardkids2_drift.zip) · [Watch the corner with sound (.mp4)](https://raw.githubusercontent.com/ZacharyLeahan/snowboardkids2-recomp-nxdk/main/mods/drift/lakeside-drift.mp4)

In the Windows launcher, open **Mods → Install Mods**, select `snowboardkids2_drift.zip`, and enable **Drift Boost**.

Steer into a corner and hold **LB** (keyboard **E** by default). The board slides more freely across the turn. Stay on the ground and keep steering in the same direction to charge the drift. Release LB to spend the charge. Straightening out or reversing the turn while still holding LB drops the old charge.

Listen for the board-edge scrape and watch the sparks as the charge builds. Release LB for a short ignition sound and a puff of fire behind the board. The boost carries you in the direction you are already sliding.

| Sparks | When to release | Speed added |
| --- | --- | --- |
| Red | After about a quarter second in the turn | 10% |
| Gold | After about three quarters of a second | 15% |
| Green | On the brief green flash after the gold sparks start throwing white flecks | 20% |

Green starts 2.2 seconds into one continuous carve and lasts five race updates (about one sixth of a second). Release early or let the flash pass and you get the current tier. Once the flash passes, the sparks settle back to gold until you start another carve.

Drift Boost controls the first local rider and follows the launcher's **N64 L** binding.

## Build

From a Windows checkout with the decompilation submodule initialized, run `package.ps1` with Python 3, a MIPS-capable Clang, ELF LLD, and RecompModTool on PATH. The script accepts `-Clang`, `-Linker`, and `-ModTool` overrides and writes `build/snowboardkids2_drift.zip`.
