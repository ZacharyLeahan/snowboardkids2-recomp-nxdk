#include <windows.h>
#include <xodk/console/storage.h>
#include <xodk/debug/screen.h>
#include <xodk/graphics/video.h>
#include <xodk/title/title.h>
#include <stdio.h>
#include <string.h>
#include <xodk/input/usb.h>
#include <xodk/input/xid.h>

#include "cartridge.h"
#include "session.h"
#define SAVE "E:\\UDATA\\534B3202"

static char rom_path[260], directory[260];
static const char *status_line = "";
static void screen(void) {
    xodk_debug_screen_clear();
    xodk_debug_screen_reset_cursor();
    xodk_debug_screen_print("\n  SNOWBOARD KIDS 2\n  Original Xbox launcher\n\n");
}
static void menu(void) {
    screen();
    xodk_debug_screen_print("  ROM  %s\n\n", *rom_path ? rom_path : "Choose your USA .z64");
    xodk_debug_screen_print("  A      Automatically find ROM\n  X      Browse folders\n\n");
    xodk_debug_screen_print("  START  Play / choose race mods\n  BACK   Return to dashboard\n\n  %s\n",
                            status_line);
}
static void write_setting(const char *path, const char *value) {
    FILE *f = fopen(SAVE "\\launcher-rom.tmp", "wb");
    if (!f)
        return;
    int ok = fputs(value, f) >= 0;
    if (!fclose(f) && ok)
        MoveFileExA(SAVE "\\launcher-rom.tmp", path, MOVEFILE_REPLACE_EXISTING);
}
static int select_rom(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return 0;
    int ok = verify_rom(f);
    fclose(f);
    if (ok) {
        snprintf(rom_path, sizeof(rom_path), "%s", path);
        write_setting(SAVE "\\launcher-rom.txt", rom_path);
    }
    return ok;
}
static int join(char *out, const char *dir, const char *name) {
    int n = snprintf(out, 260, "%s%s%s", dir, dir[strlen(dir) - 1] == '\\' ? "" : "\\", name);
    return n > 0 && n < 260;
}
static bool scan(const xodk_console_directory_entry *e, void *ctx) {
    char path[260];
    if (e->name[0] == '.' || !join(path, ctx, e->name))
        return true;
    if (e->is_directory)
        xodk_console_list_directory(path, scan, path);
    else if (e->size == ROM_BYTES)
        select_rom(path);
    return !rom_path[0];
}
static void find(void) {
    const char *roots[] = {"Games\\Snowboard Kids 2", "Emulators", "Emus", "Roms", "N64",
                           "Games\\Emulators"};
    if (select_rom("D:\\snowboardkids2.z64")) {
        status_line = "Found your local ROM.";
        return;
    }
    char old[260];
    strcpy(old, rom_path);
    rom_path[0] = 0;
    for (const char *p = "FGE"; *p && !*rom_path; ++p) {
        if (!xodk_console_is_drive_mounted(*p))
            continue;
        for (unsigned i = 0; i < sizeof(roots) / sizeof(*roots) && !*rom_path; ++i) {
            char root[96];
            snprintf(root, sizeof(root), "%c:\\%s", *p, roots[i]);
            xodk_debug_screen_print("  Searching %s\n", root);
            xodk_console_list_directory(root, scan, root);
        }
    }
    if (*rom_path)
        status_line = "Found and remembered your verified ROM.";
    else {
        strcpy(rom_path, old);
        status_line = "No match. Browse to the USA .z64.";
    }
}
enum { PAGE = 9 };
typedef struct {
    char name[64];
    int folder;
} Item;
static Item list[PAGE];
static int page, count, total, cursor, browsing;
static bool add(const xodk_console_directory_entry *e, void *ctx) {
    (void)ctx;
    if (e->name[0] == '.' || (!e->is_directory && e->size != ROM_BYTES))
        return true;
    int idx = total++ - page * PAGE;
    if (idx >= 0 && idx < PAGE) {
        snprintf(list[idx].name, sizeof(list[idx].name), "%s", e->name);
        list[idx].folder = e->is_directory;
        count++;
    }
    return true;
}
static void browse(void) {
    screen();
    count = total = 0;
    if (*directory)
        xodk_console_list_directory(directory, add, NULL);
    else
        for (const char *p = "EFG"; *p; ++p)
            if (xodk_console_is_drive_mounted(*p)) {
                snprintf(list[count].name, sizeof(list[count].name), "%c:\\", *p);
                list[count++].folder = 1;
                total++;
            }
    xodk_debug_screen_print("  %s\n\n", *directory ? directory : "Xbox drives");
    for (int i = 0; i < count; i++)
        xodk_debug_screen_print("  %s %s%s\n", cursor == i ? ">" : " ", list[i].name,
                                list[i].folder ? " /" : "");
    xodk_debug_screen_print("\n  D-pad: move / page   A: select   B: up   BACK: cancel\n");
}
static unsigned input(void) {
    unsigned held = 0;
    xodk_usb_poll_hubs();
    for (xodk_xid_device *d = xodk_xid_first_device(); d; d = xodk_xid_next_device(d)) {
        xodk_xid_gamepad_report r = {0};
        if (xodk_xid_get_class(d) == XODK_XID_CLASS_GAME_CONTROLLER &&
            xodk_xid_peek_report(d, &r, sizeof(r)) >= sizeof(r))
            held |= r.buttons | (r.a > 30 ? 256 : 0) | (r.b > 30 ? 512 : 0) | (r.x > 30 ? 1024 : 0) |
                    (r.y > 30 ? 2048 : 0);
    }
    return held;
}
static void browse_action(unsigned key) {
    if (key & 32) {
        browsing = 0;
        menu();
        return;
    }
    if (key & 512) {
        char *sep = strrchr(directory, '\\');
        if (!sep || !sep[1])
            directory[0] = 0;
        else if (sep == directory + 2)
            sep[1] = 0;
        else
            *sep = 0;
        cursor = page = 0;
    } else if (key & 256 && count) {
        char child[260];
        if (!*directory)
            strcpy(child, list[cursor].name);
        else if (!join(child, directory, list[cursor].name))
            return;
        if (list[cursor].folder) {
            strcpy(directory, child);
            cursor = page = 0;
        } else {
            status_line = select_rom(child) ? "Selected and remembered." : "Unsupported ROM.";
            browsing = 0;
            menu();
            return;
        }
    } else if (key & 1 && cursor > 0)
        cursor--;
    else if (key & 2 && cursor + 1 < count)
        cursor++;
    else if (key & 4 && page > 0) {
        page--;
        cursor = 0;
    } else if (key & 8 && (page + 1) * PAGE < total) {
        page++;
        cursor = 0;
    }
    browse();
}
static void start_game(void) {
    FILE *rom = *rom_path ? fopen(rom_path, "rb") : NULL;
    int valid = rom && verify_rom(rom);
    if (rom)
        fclose(rom);
    if (!valid) {
        status_line = "Choose a verified Snowboard Kids 2 USA ROM first.";
        return;
    }
    FILE *game = fopen("D:\\game.xbe", "rb");
    if (!game) {
        status_line = "Install your locally compiled game.xbe beside this launcher.";
        return;
    }
    fclose(game);
    Sk2Launch data = {.magic = SK2_LAUNCH_MAGIC};
    strcpy(data.rom_path, rom_path);
    xodk_title_launch("game.xbe", &data);
    status_line = "Could not start game.xbe.";
}
int main(void) {
    char drives[8];
    xodk_video_set_mode(640, 480, 32, XODK_VIDEO_DEFAULT_REFRESH_HZ);
    xodk_console_mount_hard_disk_drives(drives, sizeof(drives));
    CreateDirectoryA("E:\\UDATA", NULL);
    CreateDirectoryA(SAVE, NULL);
    FILE *f = fopen(SAVE "\\launcher-rom.txt", "rb");
    if (f) {
        if (!fgets(rom_path, sizeof(rom_path), f))
            rom_path[0] = 0;
        fclose(f);
        rom_path[strcspn(rom_path, "\r\n")] = 0;
    }
    xodk_usb_start();
    xodk_xid_register_driver();

    menu();
    unsigned prev = 0;
    for (;;) {
        unsigned held = input(), key = held & ~prev;
        prev = held;
        if (key) {
            if (browsing)
                browse_action(key);
            else if (key & 32)
                break;
            else if (key & 256) {
                screen();
                find();
                menu();
            } else if (key & 1024) {
                directory[0] = 0;
                page = cursor = 0;
                browsing = 1;
                browse();
            } else if (key & 16) {
                start_game();
                menu();
            }
        }
        Sleep(16);
    }

    xodk_title_launch_dashboard(XODK_TITLE_DASHBOARD_PAGE_MAIN);
    return 0;
}
