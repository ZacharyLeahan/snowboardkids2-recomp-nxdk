#pragma once
#include <stdbool.h>
#include "rdp_emit_bridge.h"
void gpu_save_triangle(int32_t *cmd, const BridgeVertex vertices[3]);

#ifdef XODK
void gpu_track_vertex(unsigned address, int x, int y, int z, int w);
unsigned gpu_pose_epoch(void);
void gpu_set_pose(int x,int y,int z,int w,int old_x,int old_y,int old_z,int old_w);
extern bool gpu_wide_vertex_target;
void gpu_viewport_target(unsigned width, unsigned address);
#endif
int gpu_direct_enabled(void);
int gpu_direct_target(void);
extern int gpu_direct_batch;
void gpu_direct_triangle(const BridgeVertex *a, const BridgeVertex *b, const BridgeVertex *c,
                         unsigned tile, int textured, int depth, int shaded);
