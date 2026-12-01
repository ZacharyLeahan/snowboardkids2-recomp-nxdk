/* Snowboard Kids 2 USA guest ABI. The mod runs in the Windows recomp's mod runtime. */
typedef unsigned char u8;
typedef signed char s8;
typedef short s16;
typedef unsigned short u16;
typedef int s32;
typedef struct { s32 x, y, z; } Position;
typedef struct { s16 axes[3][3]; Position position; } View;
typedef struct { u16 integral[16], fraction[16]; } Matrix;
typedef struct { u8 prefix[0xd8]; u16 norm; u8 align[6]; Matrix projection; View view; u8 lighting[0x88]; s16 fogStart, fogEnd; } Viewport;
typedef struct { s16 x, y, z; } Vertex;
typedef struct { u16 v[3]; u8 flags, surface; } Face;
typedef struct { short links[4]; u16 lengths[2], first, count, rest[10]; } Sector;
typedef struct { u16 *data; Vertex *vertices; Face *faces; Sector *sectors; u16 count; } Track;
typedef struct { u8 prefix[0x434]; Position position; u8 tail[0xbe8 - 0x440]; } Rider;
typedef struct {
    void *shared, *overlay;
    Viewport *camera;
    void *root;
    Rider *riders;
    u8 beforeTrack[0x30 - 0x14];
    Track track;
    u8 beforeCount[0x5e - 0x44], racerCount, inputCount;
    u8 beforePause[0x76 - 0x60], paused, choice;
} Race;

#define HOOK(name) __attribute__((retain, section(".recomp_hook." #name)))
#define AFTER(name) __attribute__((retain, section(".recomp_hook_return." #name)))
extern Race *getCurrentAllocation(void);
extern s32 gButtonsPressed[4], gControllerInputs[4];
extern s8 gAnalogStickX[], gAnalogStickY[];
extern s32 approximateSin(s16 angle), approximateCos(s16 angle);
extern s16 atan2Fixed(s32 x, s32 z);
extern void computeLookAtMatrix(Position *, Position *, View *);
extern void enqueueTextRender(s16, s16, s16, const char *, int, int);
extern void playSoundEffect(int);
/* Registered by the Windows recomp. The right stick is available before the
 * frontend reduces its axes to four N64 C-button directions. */
__attribute__((noinline, weak, used, section(".recomp_import.*")))
void recomp_get_camera_inputs(float *x, float *y) { (void)x; (void)y; }

__attribute__((noinline, weak, used, section(".recomp_import..")))
int spectator_sprint_held(void) { return 0; }

__attribute__((noinline, weak, used, section(".recomp_import..")))
int spectator_triggers(void) { return 0; }

typedef struct {
    s16 intensity[4];
    unsigned status[4];
    u8 state[4], reserved[4], duration[4];
} MotorState;
extern MotorState gMotorState;

enum { START = 0x1000, A = 0x8000, B = 0x4000, Z = 0x2000, L = 0x20, R = 0x10 };
enum { CONTINUE, SPECTATOR, RETRY, EXIT };
static int selection, flying, rider, yaw, pitch;
static View original;
static Position eye;
static float glideX, glideY, lift;
static Matrix originalProjection;
static u16 originalNorm;
static s16 originalFogStart, originalFogEnd;
#include "course_view.h"
static s32 savedInput[4];
static int intercepted, waitForARelease, ownsPause;

static int limit(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}
HOOK(motorProcessState) void silenceSpectatorMotor(MotorState *motor) {
    if (flying) motor->intensity[0] = 0;
}

static void beginFlight(Race *race) {
    original = race->camera->view;
    originalProjection = race->camera->projection;
    originalNorm = race->camera->norm;
    originalFogStart=race->camera->fogStart;
    originalFogEnd=race->camera->fogEnd;
    race->camera->fogStart=1000;
    race->camera->fogEnd=1008;
    prepareCourse(&race->track);
    extendProjection(race->camera);
    glideX=glideY=lift=0;
    eye = original.position;
    constrainEye(&race->track, &eye);
    yaw = atan2Fixed(-original.axes[2][0], -original.axes[2][2]);
    /* The angle helper returns a wrapped 13-bit turn, including for downward pitch. */
    pitch = ((atan2Fixed(original.axes[2][1], -original.axes[1][1]) + 4096) & 8191) - 4096;
    waitForARelease = 1;
    rider = -1;
    flying = 1;
    /* Queue the normal stop command even if a race effect was already active. */
    gMotorState.intensity[0] = 0;
    gMotorState.state[0] = 2;
    gMotorState.duration[0] = 1;
}
/* Keep the acceleration ramp for deliberate movement. Inside the stick's
 * resting range, cancel the previous velocity on this very update. */
static float travelAxis(int sample, float previous) {
    int magnitude = sample < 0 ? -sample : sample;
    if (magnitude <= 16) return 0;
    float target = (magnitude - 16) * (80.0f / 64.0f);
    if (target > 80.0f) target = 80.0f;
    if (sample < 0) target = -target;
    return previous + (target - previous) * 0.20f;
}
static float lookAxis(float sample) {
    const float rest = 0.14f;
    if (sample > rest) return (sample - rest) / (1.0f - rest);
    if (sample < -rest) return (sample + rest) / (1.0f - rest);
    return 0.0f;
}
static void fly(Race *race, int edge) {
    int held = gButtonsPressed[0];
    int controls = spectator_triggers();
    int lt = controls & 255, rt = (controls >> 8) & 255;
    /* The default frontend also maps LT to N64 Z. */
    int descend = (held & 0x0400) || ((held & Z) && !lt);
    int travel = (rt > 12 ? rt - 12 : 0) - (lt > 12 ? lt - 12 : 0);
    if ((edge & 0x0800) && overviewAvailable) showOverview = !showOverview;
    if ((edge & L) || descend) showOverview = 0;
    if (showOverview && travel) {
        eye = overviewEye;
        pitch = -1920;
        aboveOverviewHeight = 1;
        showOverview = 0;
    }
    if (showOverview) {
        useCourseOverview(race->camera);
        return;
    }
    int speed = spectator_sprint_held() ? 384 : 56;
    glideX = travelAxis(gAnalogStickX[0], glideX);
    glideY = travelAxis(gAnalogStickY[0], glideY);
    int forward = (int)(glideY*speed), side = (int)(glideX*speed);
    /* Share the stick flight speed and cap simultaneous input at full travel. */
    forward = limit(forward + travel * 80 * speed / 243, -80 * speed, 80 * speed);
    float lookX, lookY;
    recomp_get_camera_inputs(&lookX, &lookY);
    lookX = lookAxis(lookX);
    lookY = lookAxis(lookY);
    if (lookX == 0.0f && lookY == 0.0f) {
        /* Keyboard arrows and digital C-button bindings. */
        lookX = ((held & 1) != 0) - ((held & 2) != 0);
        lookY = ((held & 4) != 0) - ((held & 8) != 0);
    }
    yaw = (yaw - (int)(lookX * (80.0f + (lookX<0?-lookX:lookX)*40.0f))) & 8191;
    pitch = limit(pitch - (int)(lookY * (60.0f + (lookY<0?-lookY:lookY)*36.0f)), -1920, 1920);
    int sn = approximateSin(yaw), cs = approximateCos(yaw);
    int sp = approximateSin(pitch), cp = approximateCos(pitch);
    /* 16.16 world positions. Keep motion inside representable coordinates. */
    int horizontal = forward * cp / 8192;
    int dx = (side * cs - horizontal * sn) / 16;
    int dz = (-horizontal * cs - side * sn) / 16;
    if (!(held & A)) waitForARelease = 0;
    int climb = ((held & A) != 0 && !waitForARelease) - descend;
    lift = climb ? lift + (climb - lift) * 0.20f : 0.0f;
    int dy = (int)(lift * speed * 16384.0f) + forward * sp / 16;
    if ((edge & L) && race->racerCount) {
        rider = (rider + 1) % race->racerCount;
        eye = race->riders[rider].position;
        eye.x += sn * 768;
        eye.z += cs * 768;
        eye.y += 0x400000;
        pitch = -760;
        sp = approximateSin(pitch);
        cp = approximateCos(pitch);
    }
    eye.x = limit(eye.x, -0x7c000000, 0x7c000000) + dx;
    eye.y = limit(eye.y, -0x7c000000, 0x7c000000) + dy;
    eye.z = limit(eye.z, -0x7c000000, 0x7c000000) + dz;
    constrainEye(&race->track, &eye);
    int high = floorValid && eye.y / 65536.0f - floorHeight > 3600.0f;
    if (high && !aboveOverviewHeight && overviewAvailable && !(edge & L)) {
        showOverview = aboveOverviewHeight = 1;
        useCourseOverview(race->camera);
        return;
    }
    aboveOverviewHeight = high;
    Position target = {eye.x - sn * cp / 16, eye.y + sp * 512, eye.z - cs * cp / 16};
    computeLookAtMatrix(&eye, &target, &race->camera->view);
}

/* Give the race its original input and three original action indices when a
 * native action is chosen. Other ticks use the regular paused update path. */
HOOK(handleRaceStateUpdate) void readPauseInput(void) {
    Race *race = getCurrentAllocation();
    if (!ownsPause || race->paused != 2) return;
    int edge = gControllerInputs[0];
    intercepted = 1;
    for (int i = 0; i < 4; i++) {
        savedInput[i] = gControllerInputs[i];
        gControllerInputs[i] = 0;
    }
    race->paused = 1;
    if (flying) {
        if (edge & (START | B)) {
            race->camera->view = original;
            race->camera->projection = originalProjection;
            race->camera->norm = originalNorm;
            race->camera->fogStart=originalFogStart;
            race->camera->fogEnd=originalFogEnd;
            flying = 0;
        } else {
            fly(race, edge);
        }
        return;
    }
    if (edge & (0x20400 | 0x10800)) {
        selection = (selection + ((edge & 0x20400) ? 1 : 3)) & 3;
        playSoundEffect(0x2b);
    }
    if (edge & (A | START)) {
        if (selection == SPECTATOR) beginFlight(race);
        else {
            race->choice = selection == CONTINUE ? 0 : selection - 1;
            gControllerInputs[0] = START;
        }
    }
}

AFTER(handleRaceStateUpdate) void drawPauseMenu(void) {
    Race *race = getCurrentAllocation();
    if (intercepted) {
        for (int i = 0; i < 4; i++) gControllerInputs[i] = savedInput[i];
        intercepted = 0;
    } else {
        selection = CONTINUE;
    }
    ownsPause = race->paused == 1;
    if (!ownsPause) return;
    /* A nonzero ordinary pause freezes the race. Only value 1 queues the
     * three-line native menu, which this mod replaces while it owns the pause. */
    race->paused = 2;
    if (flying) return;
    static const char *const labels[] = {"CONTINUE", "SPECTATOR", "RETRY", "QUIT"};
    for (int i = 0; i < 4; i++) {
        int y = -23 + i * 12;
        enqueueTextRender(-32, y, 0, labels[i], 12, 6);
        if (selection == i) enqueueTextRender(-44, y, 0, ">", 12, 6);
    }
}
HOOK(cleanupGameSession) void endSession(void) {
    ownsPause = flying = intercepted = selection = 0;
}
