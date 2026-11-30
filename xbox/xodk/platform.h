#pragma once
#define SDL_ENABLE_OLD_NAMES
#include <SDL3/SDL.h>
#include <xodk/console/storage.h>
#include <xodk/debug/screen.h>
#include <xodk/graphics/gpu.h>
#include <xodk/graphics/video.h>
#include <xodk/title/title.h>

#define XVideoSetMode xodk_video_set_mode
#define REFRESH_DEFAULT XODK_VIDEO_DEFAULT_REFRESH_HZ
#define XVideoGetFB xodk_video_get_framebuffer
#define XVideoFlushFB xodk_video_flush_framebuffer
#define XVideoWaitForVBlank xodk_video_wait_for_vertical_blank
#define pb_wait_for_vbl xodk_gpu_wait_for_vertical_blank
#define debugPrint xodk_debug_screen_print
#define nxIsDriveMounted xodk_console_is_drive_mounted
#define nxMountDrive xodk_console_mount_drive
#define XLaunchXBE(path) xodk_title_launch_dashboard(XODK_TITLE_DASHBOARD_PAGE_MAIN)
