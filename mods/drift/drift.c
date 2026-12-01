#include "gamestate.h"

#define HOOK(name) __attribute__((retain, section(".recomp_hook." #name)))
#define AFTER(name) __attribute__((retain, section(".recomp_hook_return." #name)))
#include "flecks.h"
#include "drift_audio.h"
extern GameState *getCurrentAllocation(void);


enum { DRIFT_BUTTON = 0x20, FIRST_CHARGE = 8, SECOND_CHARGE = 23, PERFECT_START = 66, PERFECT_END = 71 };
static int ticks, direction, burstTicks, burstTier;
static Player *adjusted;
static s32 savedGrip;

static int chargeTier(void) {
    if (ticks >= PERFECT_START && ticks < PERFECT_END) return 3;
    if (ticks >= SECOND_CHARGE) return 2;
    return ticks >= FIRST_CHARGE;
}

static void resetDrift(void) {
    stopDriftAudio();
    ticks = direction = burstTicks = burstTier = 0;
}

HOOK(cleanupGameSession) void endDriftSession(void) {
    resetDrift();
    for (int i = 0; i < FLECK_COUNT; i++) flecks[i].life = 0;
}

static int eligible(Player *p) {
    return p->behaviorMode == 1 && p->behaviorPhase <= 2 &&
           !(p->animationFlags & (0x10000 | 0x20000 | 0x80000)) &&
           !p->hitReactionState && p->lapProgressRemaining > 0;
}

HOOK(updateRacePlayer) void checkRider(Player *p) {
    if (!p->playerIndex && (p->isCpuControlled || !eligible(p))) resetDrift();
}

HOOK(dispatchDefaultBehaviorPhase) void driveDrift(Player *p) {
    if (p->playerIndex || p->isCpuControlled || !eligible(p)) return;
    int moving = (ABS(p->velocity.x)) + (ABS(p->velocity.z)) > 0x18000;
    int steer = (p->inputStickX >= 2) - (p->inputStickX <= -2);
    if (!moving) {
        resetDrift();
        return;
    }

    savedGrip = p->lateralDeadzone;
    adjusted = p;
    if (p->inputButtonsHeld & DRIFT_BUTTON) {
        if (!steer || direction != steer || burstTicks) ticks = 0;
        direction = steer;
        if (steer && !burstTicks) {
            if (ticks < PERFECT_END) ticks++;
            /* Reduce sideways friction while the board carves across its travel direction. */
            p->lateralDeadzone = savedGrip / 3;
            int target = -p->inputStickX * 65;
            p->steeringAngle += (target - p->steeringAngle) / 9;
        }
    } else {
        int tier = chargeTier();
        if (tier) {
            for (int i = 0; i < tier + 1; i++) emitFleck(p, 0, 4, 1);
            boostSequence++;
            burstTier = tier;
            burstTicks = 7 + 4 * tier;
            p->velocity.x += p->velocity.x * (tier + 1) / 20;
            p->velocity.z += p->velocity.z * (tier + 1) / 20;
        }
        direction = ticks = 0;
    }
    scrapeTarget = ticks ? 338 + 32 * chargeTier() : 0;
    if (burstTicks) burstTicks--;
}

AFTER(dispatchDefaultBehaviorPhase) void restoreBoardStats(void) {
    if (adjusted) {
        adjusted->lateralDeadzone = savedGrip;
        adjusted = 0;
    }
}

AFTER(handleRaceStateUpdate) void drawDrift(void) {
    GameState *race = getCurrentAllocation();
    if (!race->players) return;
    if (race->gamePaused || race->players[0].flyingAttackState) resetDrift();
    Player *rider = &race->players[0];
    if (ticks) {
        int tier = chargeTier();
        emitFleck(rider, direction, tier, 0);
        if (tier && (race->raceFrameCounter & 1)) emitFleck(rider, direction, tier, 0);
        /* A brightening shower telegraphs the brief green release window. */
        if (ticks >= PERFECT_START - 12 && ticks < PERFECT_END)
            emitFleck(rider, direction, ticks < PERFECT_START ? 0 : tier, 0);
    } else if (burstTicks && burstTicks >= 3 + 4 * burstTier) {
        emitFleck(rider, 0, 4, 1);
    }
    drawFlecks(race->gamePaused);
}
