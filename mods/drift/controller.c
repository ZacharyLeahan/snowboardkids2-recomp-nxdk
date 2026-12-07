#include <SDL2/SDL.h>
#include "recomp.h"

__declspec(dllexport) unsigned recomp_api_version = 1;

__declspec(dllexport) void drift_bumpers(uint8_t *ram, recomp_context *ctx) {
    (void)ram;
    const Uint8 *keys = SDL_GetKeyboardState(NULL);
    int mask = (keys[SDL_SCANCODE_E] ? 1 : 0) | (keys[SDL_SCANCODE_R] ? 2 : 0);
    SDL_LockJoysticks();
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!pad) continue;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) mask |= 1;
        if (SDL_GameControllerGetButton(pad, SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) mask |= 2;
    }
    SDL_UnlockJoysticks();
    ctx->r2 = mask;
}
