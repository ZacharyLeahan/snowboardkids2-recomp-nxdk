#include "gamestate.h"

#define HOOK(name) __attribute__((retain, section(".recomp_hook." #name)))
#define AFTER(name) __attribute__((retain, section(".recomp_hook_return." #name)))
#include "flecks.h"
#include "drift_audio.h"
extern GameState *getCurrentAllocation(void);


__attribute__((noinline, weak, used, section(".recomp_import..")))
int drift_bumpers(void) { return 0; }

enum { LEFT_BUMPER = 1, RIGHT_BUMPER = 2 };
static int bumpers, pressed, hopGrace;
static s16 savedButtons;

enum { FIRST_CHARGE = 65, SECOND_CHARGE = 175, ULTRA_CHARGE = 360 };
static int ticks, direction, burstTicks, burstTier;
static Player *adjusted;
static s32 savedGrip, savedCap;
static s8 savedStick;

static int burstDuration(int tier) { return 6 + tier * 8; }

static int chargeTier(void) {
    if (ticks >= ULTRA_CHARGE) return 3;
    if (ticks >= SECOND_CHARGE) return 2;
    return ticks >= FIRST_CHARGE;
}

static void resetDrift(void) {
    stopDriftAudio();
    ticks = direction = burstTicks = burstTier = hopGrace = 0;
}

HOOK(cleanupGameSession) void endDriftSession(void) {
    resetDrift();
    for (int i = 0; i < FLECK_COUNT; i++) flecks[i].life = 0;
}

static int eligible(Player *p) {
    return p->behaviorMode == 1 && p->behaviorPhase <= 2 &&
           !(p->animationFlags & (0x20000 | 0x80000)) &&
           (!(p->animationFlags & 0x10000) || hopGrace) &&
           !p->hitReactionState && p->lapProgressRemaining > 0;
}

HOOK(updateRacePlayer) void checkRider(Player *p) {
    if (p->playerIndex) return;
    int sample = drift_bumpers();
    pressed = sample & ~bumpers;
    bumpers = sample;
    if (hopGrace) hopGrace--;
    if (p->isCpuControlled || !eligible(p)) resetDrift();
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
    savedStick = p->inputStickX;
    savedCap = p->maxSpeedCap;
    adjusted = p;
    savedButtons = p->inputButtonsHeld;
    int required = steer < 0 ? LEFT_BUMPER : RIGHT_BUMPER;
    int began = !direction && steer && !burstTicks && bumpers == required &&
                (pressed & required) && !(p->animationFlags & (1 | 0x10000));
    if (began) {
        direction = steer;
        pressed = 0;
        hopGrace = 10;
        p->velocity.y += 3 * p->gravity;
    }
    /* Lock the slide to its entry side. Relaxing the stick opens the arc;
     * steering into the opposite turn cancels it. */
    int activeButton = direction < 0 ? LEFT_BUMPER : RIGHT_BUMPER;
    int sameArc = direction && (!steer || steer == direction);
    if (sameArc && bumpers == activeButton) {
        /* The frontend also maps RB to C-down, an airborne trick command. */
        if (direction > 0) p->inputButtonsHeld &= ~4;
        if (!began && !(p->animationFlags & (1 | 0x10000))) {
            hopGrace = 0;
            int inward = direction * savedStick;
            ticks += inward >= 5 ? 5 : 2;
            if (ticks > ULTRA_CHARGE) ticks = ULTRA_CHARGE;
            p->inputStickX = direction * (2 + (inward > 0 ? inward : 0));
            /* Reduce sideways friction while the board carves across its travel direction. */
            p->lateralDeadzone = savedGrip / 3;
            int target = -p->inputStickX * 65;
            p->steeringAngle += (target - p->steeringAngle) / 9;
        }
    } else {
        int tier = sameArc && !bumpers ? chargeTier() : 0;
        if (tier) {
            for (int i = 0; i < tier + 1; i++) emitFleck(p, 0, 4, 1);
            boostSequence++;
            burstTier = tier;
            burstTicks = burstDuration(tier);
            p->velocity.x += p->velocity.x * (tier + 1) / 20;
            p->velocity.z += p->velocity.z * (tier + 1) / 20;
        }
        direction = ticks = hopGrace = 0;
    }
    scrapeTarget = ticks ? 338 + 32 * chargeTier() : 0;
    if (burstTicks) {
        /* Give the release impulse headroom and maintain thrust while the turbo lasts. */
        p->maxSpeedCap += savedCap * (burstTier + 1) / 20;
        p->velocity.x += p->velocity.x / 100;
        p->velocity.z += p->velocity.z / 100;
        burstTicks--;
    }
}

AFTER(dispatchDefaultBehaviorPhase) void restoreBoardStats(void) {
    if (adjusted) {
        adjusted->maxSpeedCap = savedCap;
        adjusted->inputStickX = savedStick;
        adjusted->inputButtonsHeld = savedButtons;
        adjusted->lateralDeadzone = savedGrip;
        adjusted = 0;
    }
}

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
