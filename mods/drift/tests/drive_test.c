#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
typedef int16_t s16;
typedef int32_t s32;
typedef int8_t s8;
typedef struct {
    int x, y, z;
} Vec;
typedef struct {
    int playerIndex, behaviorMode, behaviorPhase, animationFlags, hitReactionState,
        lapProgressRemaining, isCpuControlled, inputStickX, inputButtonsHeld, inputButtonsPressed,
        lateralDeadzone, steeringAngle, maxSpeedCap, gravity;
    Vec velocity;
} Player;
#define ABS abs
#define HOOK(x)
#define AFTER(x)
#define FLECK_COUNT 1
struct {
    int life;
} flecks[1];
static int scrapeTarget, boostSequence, mask;
int drift_bumpers(void) { return mask; }
void stopDriftAudio(void) {}
void emitFleck(Player *p, int a, int b, int c) {}
#include "../drive.h"

static Player p;

static int step(int x, int buttons) {
    p.inputStickX = x;
    p.inputButtonsHeld = 0x24;
    p.inputButtonsPressed = 0x24;
    mask = buttons;
    checkRider(&p);
    driveDrift(&p);
    int arc = p.inputStickX;
    if (direction) {
        int stock = direction < 0 ? 0x20 : 4;
        assert(!(p.inputButtonsHeld & stock) && !(p.inputButtonsPressed & stock));
    }
    restoreBoardStats();
    assert(p.inputStickX == x && p.inputButtonsHeld == 0x24 && p.inputButtonsPressed == 0x24);
    assert(p.lateralDeadzone == 1234 && p.maxSpeedCap == 0x100000);
    return arc;
}
static void fresh(void) {
    p = (Player){.behaviorMode = 1,
                 .lapProgressRemaining = 100,
                 .gravity = 100,
                 .maxSpeedCap = 0x100000,
                 .lateralDeadzone = 1234,
                 .velocity = {0, 0, 0x40000}};
    endDriftSession();
    step(0, 0);
}
int main(void) {
    for (int side = -1; side <= 1; side += 2) {
        int bumper = side < 0 ? 1 : 2;
        fresh();
        step(side * 7, 3 - bumper);
        assert(!direction);
        step(side * 7, 0);
        step(0, bumper);
        step(side * 7, bumper);
        assert(!direction);
        fresh();
        step(side * 7, 3);
        assert(!direction);
        fresh();
        p.velocity.z = 0;
        step(side * 7, bumper);
        assert(!direction);
        fresh();
        p.animationFlags = 0x10000;
        step(side * 7, bumper);
        assert(!direction);
        for (int n = 0; n <= 75; n++) {
            fresh();
            step(side * 7, bumper);
            assert(direction == side && p.velocity.y == 300);
            p.animationFlags = 0x10001;
            step(side * 7, bumper);
            assert(!ticks && direction == side);
            p.animationFlags = 0;
            for (int i = 0; i < n; i++)
                assert(step(side * 7, bumper) == side * 7);
            int tier = n >= 72 ? 3 : n >= 35 ? 2 : n >= 13 ? 1 : 0;
            assert(chargeTier() == tier);
            unsigned prev = boostSequence;
            step(-side * 7, 0);
            assert(boostSequence == prev + (tier != 0));
            assert(!direction && (tier == 0 || burstTier == tier));
            int length = tier == 3 ? 79 : tier == 2 ? 50 : tier == 1 ? 19 : 0;
            assert(burstTicks == (length ? length - 1 : 0));
            for (int i = 1; i < length; i++)
                step(0, 0);
            assert(!burstTicks && boostSequence == prev + (tier != 0));
        }
        /* A softer inward line still earns the fast charge rate. */
        fresh();
        step(side * 5, bumper);
        assert(step(side * 5, bumper) == side * 6 && ticks == 5);
        assert(step(side * 4, bumper) == side * 6 && ticks == 7);
        fresh();
        step(side * 7, bumper);
        assert(step(side * 7, bumper) == side * 7 && ticks == 5);
        assert(step(0, bumper) == side * 4 && ticks == 7);
        for (int i = 0; i < 29; i++)
            assert(step(-side * 7, bumper) == side);
        assert(ticks == 65);
        step(-side * 7, 0);
        assert(burstTier == 1);
        step(-side * 7, 3 - bumper);
        assert(direction == -side && burstTicks);
        p.hitReactionState = 1;
        step(-side * 7, 3 - bumper);
        assert(!direction && !burstTicks);
    }
    puts("Both sides passed entry, arc, charge boundaries, countersteer release, boost durations, "
         "chaining and interruption.");
}
