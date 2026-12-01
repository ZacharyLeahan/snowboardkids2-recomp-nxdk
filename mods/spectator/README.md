# Spectator for Snowboard Kids 2: Recompiled

![Spectator camera flying past the paused racers on Sunny Mountain, pulling back above the trail, then turning uphill to return to the pack.](sunny-mountain.gif)

[Download Spectator for Windows (.zip)](https://raw.githubusercontent.com/ZacharyLeahan/snowboardkids2-recomp-nxdk/main/mods/spectator/snowboardkids2_spectator.zip)

In the Windows launcher, open **Mods → Install Mods**, select `snowboardkids2_spectator.zip`, then enable **Spectator**. Install the ZIP directly so the launcher also installs its Windows controller helper.

During a race, press Start, move down from **Continue** to **Spectator**, and confirm with A or Start. Start or B restores your original camera and takes you back to the pause menu. Choose Continue to resume.

| Action | Default Xbox controller | Default keyboard |
| --- | --- | --- |
| Fly forward, back, or sideways | Left stick | W, S, A, D |
| Pan or tilt | Right stick | Arrow keys |
| Climb or descend | A or D-pad Down | Space or Q |
| Fly backward or forward along the line of sight | Left trigger or right trigger | — |
| Sprint | Hold the left stick button (L3) | Hold R |
| Visit the next rider | Left bumper | E |
| Toggle the whole-course overview | D-pad Up | I |
| Return to the pause menu | Menu or X | Enter or Left Shift |

RT moves the camera toward what you are looking at. LT backs it away along the same path. Squeeze lightly for slow travel or hold L3 to sprint. Trigger flight from the overhead view starts at the overview camera position.

Cruising eases up to speed and tops out at 29% of the 1.1.0 cruising speed. Releasing the movement or climb control stops that motion immediately. Small resting offsets on either stick are ignored. Pushing the stick to the edge still cruises. Hold L3 to sprint and release it to slow down. Forward flight follows your viewing angle. The player-one race rumble motor stays quiet during Spectator.

The camera maintains 48 world units of clearance over the road, following the nearest edge when off-course. Climb more than 3,600 units above the track to see the whole course from overhead, or tap D-pad Up at any height. Toggle again to return to your free-flight view, descend to fly lower, or tap the left bumper to visit a racer. Spectator extends the projection to at least 28,000 world units according to the course bounds and clears distance fog. Separately culled scenery and effects can still disappear at a distance.

## Building on Windows

Run `package.ps1` with MIPS-capable Clang, ELF LLD, a Windows C compiler with SDL2 development files, and the game's N64Recomp `RecompModTool` on PATH. Use `-Clang`, `-Linker`, `-HostCC`, and `-ModTool` for explicit paths. The script writes `build/snowboardkids2_spectator.zip`.
