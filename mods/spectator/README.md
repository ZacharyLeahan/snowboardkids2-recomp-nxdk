# Spectator for Snowboard Kids 2: Recompiled

Install `snowboardkids2_spectator.nrm` from the Windows launcher's Mods screen, enable **Spectator**, and start the game. During a race, press Start, move down from **Continue** to **Spectator**, and confirm with A or Start.

The camera starts at your current race view. Fly through scenery to inspect the course, or visit the riders in turn. Start or B restores the original view and returns to the pause menu. Choose Continue to resume racing.

| Action | N64 binding | Default Windows keyboard |
| --- | --- | --- |
| Move forward, back, or sideways | Control stick | W, S, A, D |
| Turn or tilt the camera | C buttons | Arrow keys |
| Climb or descend | A or Z | Space or Q |
| Fly faster | Hold R while moving | Hold R |
| Move the camera behind the next racer | L | E |
| Return to the pause menu | Start or B | Enter or Left Shift |

The mod uses the game's player-one input bindings. On an Xbox controller the left stick flies forward, backward and sideways, and the right stick pans and tilts proportionally. Forward flight follows your viewing angle. Normal flight is four times as fast as in 1.0.0. The player-one race rumble motor is silenced during Spectator. Race objects retain the game's usual draw distance.

## Building on Windows

Run `package.ps1` with a MIPS-capable Clang, the ELF version of LLD, and the game's N64Recomp `RecompModTool` on PATH. Their paths can also be provided with `-Clang`, `-Linker`, and `-ModTool`. The script reads the versioned symbols in the root checkout and writes `build/snowboardkids2_spectator.nrm`.
