#pragma once
#include "rdp_emit_bridge.h"
void gpu_save_triangle(int32_t *cmd, const BridgeVertex vertices[3]);

#ifdef XODK
void gpu_track_vertex(unsigned address, int x, int y, int z, int w);
#endif
int gpu_direct_enabled(void);
int gpu_direct_target(void);
extern int gpu_direct_batch;
void gpu_direct_triangle(const BridgeVertex *a, const BridgeVertex *b, const BridgeVertex *c,
                         unsigned tile, int textured, int depth, int shaded);
