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
