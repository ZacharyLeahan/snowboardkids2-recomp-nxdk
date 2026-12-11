/* The mod uses the same guest ABI on both consoles and desktop. */
static int spectator_axis(SDL_GameControllerAxis axis) {
    return pads[0] ? SDL_GameControllerGetAxis(pads[0], axis) : 0;
}

void xbox_spectator_look(uint8_t *rdram, recomp_context *ctx) {
    float x = spectator_axis(SDL_CONTROLLER_AXIS_RIGHTX) / 32768.f;
    float y = spectator_axis(SDL_CONTROLLER_AXIS_RIGHTY) / 32768.f;
    memcpy(&MEM_W(0, ctx->r4), &x, sizeof(x));
    memcpy(&MEM_W(0, ctx->r5), &y, sizeof(y));
}

void xbox_spectator_sprint(uint8_t *rdram, recomp_context *ctx) {
    (void)rdram;
    ctx->r2 = pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_LEFTSTICK);
}

void xbox_spectator_triggers(uint8_t *rdram, recomp_context *ctx) {
    (void)rdram;
    int left = spectator_axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT);
    int right = spectator_axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT);
    ctx->r2 = (left > 0 ? left >> 7 : 0) | (right > 0 ? (right >> 7) << 8 : 0);
}

#ifdef XODK
static void choose_mods(void) {
    FILE *marker = fopen("D:\\modmenu.on", "rb");
    if (!marker && !xbox_from_launcher) return;
    if (marker) fclose(marker);
    if (!XVideoSetMode(640, 480, 32, REFRESH_DEFAULT)) unavailable("mod menu video mode");
    const struct { const char *name; bool *enabled; } mods[] = {
        {"Spectator", &snowboardkids2_spectator_enabled},
        {"Quick Start", &snowboardkids2_quickstart_enabled},
        {"Nepo Kids", &snowboardkids2_nepo_kids_enabled},
        {"Mod Example", &snowboardkids2_mod_template_enabled},
        {"Randomizer", &snowboardkids2_randomizer_enabled},
        {"Time Trial", &snowboardkids2_time_trial_enabled}
    };
    unsigned row = 0, previous = ~0u;
    bool redraw = true;
    for (;;) {
        if (redraw) {
            xodk_debug_screen_clear();
            xodk_debug_screen_reset_cursor();
            xodk_debug_screen_set_text_scale(2);
            xodk_debug_screen_set_text_color(0xffffff);
            debugPrint("Snowboard Kids 2\nRace mods\n\n");
            for (unsigned i = 0; i < COUNT(mods); ++i) {
                xodk_debug_screen_set_text_color(row == i ? 0xffda52 : 0xc8d4df);
                debugPrint("%c %-12s  %s\n", row == i ? '>' : ' ', mods[i].name,
                           *mods[i].enabled ? "ON" : "OFF");
            }
            xodk_debug_screen_set_text_scale(1);
            xodk_debug_screen_set_text_color(0xffffff);
            debugPrint("\nD-pad  Select      A  Toggle      Start  Play\n");
            redraw = false;
        }
        poll_pads();
        unsigned buttons = 0;
        if (pads[0]) {
            buttons = SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_A)
                | (SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_DOWN) << 1)
                | (SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_DPAD_UP) << 2)
                | (SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_START) << 3);
        }
        unsigned pressed = buttons & ~previous;
        previous = buttons;
        if (pressed & 8) {
            while (pads[0] && SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_START)) {
                Sleep(16);
                poll_pads();
            }
            break;
        }
        if (pressed & 2) row = (row + 1) % COUNT(mods);
        if (pressed & 4) row = (row + COUNT(mods) - 1) % COUNT(mods);
        if (pressed & 1) {
            bool *choice = mods[row].enabled;
            *choice = !*choice;
            if (*choice && choice == &snowboardkids2_randomizer_enabled)
                snowboardkids2_time_trial_enabled = false;
            if (*choice && choice == &snowboardkids2_time_trial_enabled)
                snowboardkids2_randomizer_enabled = false;
        }
        redraw = pressed != 0;
        Sleep(16);
    }
}
#endif
