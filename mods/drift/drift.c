#include "gamestate.h"

#define HOOK(name) __attribute__((retain, section(".recomp_hook." #name)))
#define AFTER(name) __attribute__((retain, section(".recomp_hook_return." #name)))
extern void spawnGlintEffect(Player *player);
extern GameState *getCurrentAllocation(void);
extern void enqueueTextRender(s16 x, s16 y, s16 palette, u8 *text, s32 viewport, s32 layer);

enum { DRIFT_BUTTON = 0x20, FIRST_CHARGE = 8, SECOND_CHARGE = 23, THIRD_CHARGE = 42 };
static int ticks, direction, burstTicks, burstTier;
static Player *adjusted;
static s32 savedGrip;

static int chargeTier(void) {
    if (ticks >= THIRD_CHARGE) return 3;
    if (ticks >= SECOND_CHARGE) return 2;
    return ticks >= FIRST_CHARGE;
}

HOOK(cleanupGameSession) void resetDrift(void) {
    ticks = direction = burstTicks = burstTier = 0;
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
            if (ticks < THIRD_CHARGE) ticks++;
            /* Reduce sideways friction while the board carves across its travel direction. */
            p->lateralDeadzone = savedGrip / 3;
            int target = -p->inputStickX * 65;
            p->steeringAngle += (target - p->steeringAngle) / 9;
        }
    } else {
        int tier = chargeTier();
        if (tier) {
            spawnGlintEffect(p);
            burstTier = tier;
            burstTicks = 7 + 4 * tier;
            p->velocity.x += p->velocity.x * (tier + 1) / 20;
            p->velocity.z += p->velocity.z * (tier + 1) / 20;
        }
        direction = ticks = 0;
    }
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
    if (race->gamePaused || !race->players || race->players[0].flyingAttackState) {
        resetDrift();
        return;
    }
    if (!ticks && !burstTicks) return;
    static u8 *const charge[] = {(u8 *)"CARVING", (u8 *)"DRIFT 1", (u8 *)"DRIFT 2", (u8 *)"DRIFT 3"};
    static u8 *const boost[] = {(u8 *)"", (u8 *)"BOOST 1", (u8 *)"BOOST 2", (u8 *)"BOOST 3"};
    static const s16 palettes[] = {0, 1, 2, 3};
    int tier = burstTicks ? burstTier : chargeTier();
    enqueueTextRender(-28, 70, palettes[tier], burstTicks ? boost[tier] : charge[tier], 12, 6);
}
