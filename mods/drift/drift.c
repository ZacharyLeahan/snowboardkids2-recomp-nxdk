#include "gamestate.h"

#define HOOK(name) __attribute__((retain, section(".recomp_hook." #name)))
#define AFTER(name) __attribute__((retain, section(".recomp_hook_return." #name)))
#include "flecks.h"
#include "drift_audio.h"
extern GameState *getCurrentAllocation(void);


__attribute__((noinline, weak, used, section(".recomp_import..")))
int drift_bumpers(void) { return 0; }

#include "drive.h"

AFTER(handleRaceStateUpdate) void drawDrift(void) {
    GameState *race = getCurrentAllocation();
    if (!race->players) return;
    if (race->gamePaused || race->players[0].flyingAttackState) {
        resetDrift();
        bumpers = drift_bumpers();
        pressed = 0;
    }
    Player *rider = &race->players[0];
    if (ticks) {
        int tier = chargeTier();
        emitFleck(rider, direction, tier, 0);
        if (tier && (race->raceFrameCounter & 1)) emitFleck(rider, direction, tier, 0);
    } else if (burstTicks && burstTicks >= burstDuration(burstTier) - 5) {
        emitFleck(rider, 0, 4, 1);
    }
    drawFlecks(race->gamePaused);
}
