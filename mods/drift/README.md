# Drift Boost for Snowboard Kids 2: Recompiled

In the Windows launcher, open **Mods → Install Mods**, select `snowboardkids2_drift.zip`, and enable **Drift Boost**.

Steer into a corner and hold **LB** (keyboard **E** by default). The board slides more freely across the turn. Stay on the ground and keep steering in the same direction to charge the drift. Release LB to spend the charge. Straightening out or reversing the turn while still holding LB drops the old charge.

| Indicator | Time in one turn | Horizontal speed added on release |
| --- | --- | --- |
| Red · DRIFT 1 | 8 race updates (about 0.27 s) | 10% |
| Gold · DRIFT 2 | 23 race updates (about 0.77 s) | 15% |
| Green · DRIFT 3 | 42 race updates (about 1.4 s) | 20% |

The boost follows the board's existing direction of travel. A glint and a numbered BOOST indicator mark the release. Drift Boost controls the first local rider and follows the launcher's **N64 L** binding.

## Build

From a Windows checkout with the decompilation submodule initialized, run `package.ps1` with a MIPS-capable Clang, ELF LLD, and RecompModTool on PATH. The script accepts `-Clang`, `-Linker`, and `-ModTool` overrides and writes `build/snowboardkids2_drift.zip`.
