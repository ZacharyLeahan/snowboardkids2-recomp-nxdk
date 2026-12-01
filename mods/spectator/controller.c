/* The standard recomp controller mapping has no N64 button for stick-click. */
#include <SDL2/SDL.h>
#include "recomp.h"

__declspec(dllexport) unsigned recomp_api_version = 1;

__declspec(dllexport) void spectator_sprint_held(uint8_t *rdram, recomp_context *ctx) {
    (void)rdram;
    int held = SDL_GetKeyboardState(NULL)[SDL_SCANCODE_R];
    SDL_LockJoysticks();
    for (int i = 0, count = SDL_NumJoysticks(); !held && i < count; i++) {
        SDL_GameController *controller = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        held = controller && SDL_GameControllerGetButton(controller, SDL_CONTROLLER_BUTTON_LEFTSTICK);
    }
    SDL_UnlockJoysticks();
    ctx->r2 = held;
}

/* Return independent trigger pressures. */
__declspec(dllexport) void spectator_triggers(uint8_t *rdram, recomp_context *ctx) {
    (void)rdram;
    unsigned left = 0, right = 0;
    SDL_LockJoysticks();
    for (int i = 0, count = SDL_NumJoysticks(); i < count; i++) {
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!pad) continue;
        int lt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERLEFT);
        int rt = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
        if (lt > (int)left) left = lt;
        if (rt > (int)right) right = rt;
    }
    SDL_UnlockJoysticks();
    ctx->r2 = (left >> 7) | ((right >> 7) << 8);
}
