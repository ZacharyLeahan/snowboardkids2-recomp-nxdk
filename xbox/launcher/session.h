#pragma once
#include <xodk/title/title.h>

#define SK2_LAUNCH_MAGIC "SK2ROM1"
typedef struct {
    char magic[8];
    char rom_path[260];
    char reserved[XODK_TITLE_LAUNCH_DATA_BYTES - 268];
} Sk2Launch;
_Static_assert(sizeof(Sk2Launch) == XODK_TITLE_LAUNCH_DATA_BYTES, "Xbox launch data size");
extern bool xbox_from_launcher;
