enum { LEFT_BUMPER = 1, RIGHT_BUMPER = 2 };
static int bumpers, pressed, hopGrace;
static s16 savedButtons, savedPressed;

enum { FIRST_CHARGE = 65, SECOND_CHARGE = 175, ULTRA_CHARGE = 360 };
static int ticks, direction, burstTicks, burstTier;
static Player *adjusted;
static s32 savedGrip, savedCap;
static s8 savedStick;

static int burstDuration(int tier) { return tier == 3 ? 79 : tier == 2 ? 50 : 19; }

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
    savedPressed = p->inputButtonsPressed;
    int required = steer < 0 ? LEFT_BUMPER : RIGHT_BUMPER;
    int began = !direction && steer && bumpers == required &&
                (pressed & required) && !(p->animationFlags & (1 | 0x10000));
    if (began) {
        direction = steer;
        pressed = 0;
        hopGrace = 10;
        p->velocity.y += 3 * p->gravity;
    }
    /* Keep the entry edge engaged. Countersteer widens the arc. */
    int activeButton = direction < 0 ? LEFT_BUMPER : RIGHT_BUMPER;
    if (direction && (bumpers & activeButton)) {
        /* The default bindings also send N64 L and C-down on the bumpers. */
        int stockButton = direction > 0 ? 4 : 0x20;
        p->inputButtonsHeld &= ~stockButton;
        p->inputButtonsPressed &= ~stockButton;
        if (!began && !(p->animationFlags & (1 | 0x10000))) {
            hopGrace = 0;
            int inward = direction * savedStick;
            ticks += inward >= 5 ? 5 : 2;
            if (ticks > ULTRA_CHARGE) ticks = ULTRA_CHARGE;
            /* Native steering uses seven steps each side. Full outward keeps
             * one step of carve, centered keeps four, full inward keeps seven. */
            int arc = 4 + inward / 2;
            p->inputStickX = direction * (arc < 1 ? 1 : arc > 7 ? 7 : arc);
            /* Reduce sideways friction while the board carves across its travel direction. */
            p->lateralDeadzone = savedGrip / 3;
            int target = -p->inputStickX * 65;
            p->steeringAngle += (target - p->steeringAngle) / 9;
        }
    } else {
        int tier = direction ? chargeTier() : 0;
        if (tier) {
            for (int i = 0; i < tier + 1; i++) emitFleck(p, 0, 4, 1);
            boostSequence++;
            burstTier = tier;
            burstTicks = burstDuration(tier);
            p->velocity.x += p->velocity.x / 8;
            p->velocity.z += p->velocity.z / 8;
        }
        direction = ticks = hopGrace = 0;
    }
    scrapeTarget = ticks ? 338 + 32 * chargeTier() : 0;
    if (burstTicks) {
        /* Give the release impulse headroom and maintain thrust while the turbo lasts. */
        p->maxSpeedCap += savedCap / 8;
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
        adjusted->inputButtonsPressed = savedPressed;
        adjusted->lateralDeadzone = savedGrip;
        adjusted = 0;
    }
}
