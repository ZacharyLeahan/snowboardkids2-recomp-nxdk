#include "n64video.h"
#include "rdp_emit_backend.h"
#include "rdp_emit_hle.h"
#include "vdac.h"
#include <string.h>
#include <hal/video.h>
#include <stdio.h>
#include <stdarg.h>

extern void unavailable(const char*);
static uint8_t* ram;
static uint32_t dmem[1024], dp[DP_NUM_REG], vi[VI_NUM_REG], mi;
static uint32_t *dp_regs[DP_NUM_REG], *vi_regs[VI_NUM_REG];
static uint8_t* get_ram(void) {
    return ram;
}
static unsigned ram_size(void) {
    return 8u << 20;
}
static uint8_t* get_dmem(void) {
    return (uint8_t*) dmem;
}
static void interrupt(void) {
}
static void submit(const uint8_t* data, unsigned base, unsigned length) {
    dp[DP_START] = dp[DP_CURRENT] = base;
    dp[DP_END] = base + length;
    n64video_set_hle_cmd_buffer((const uint32_t*) data, base, length);
    n64video_process_list();
    n64video_set_hle_cmd_buffer(NULL, 0, 0);
}
void graphics_init(uint8_t* rdram) {
    static const RdpEmitBackend backend = { get_ram, ram_size, get_dmem, submit };
    ram = rdram;
    for (unsigned i = 0; i < DP_NUM_REG; ++i)
        dp_regs[i] = &dp[i];
    for (unsigned i = 0; i < VI_NUM_REG; ++i)
        vi_regs[i] = &vi[i];
    struct n64video_config cfg;
    n64video_config_init(&cfg);
    cfg.gfx.rdram = ram;
    cfg.gfx.rdram_size = ram_size();
    cfg.gfx.dmem = get_dmem();
    cfg.gfx.dp_reg = dp_regs;
    cfg.gfx.vi_reg = vi_regs;
    cfg.gfx.mi_intr_reg = &mi;
    cfg.gfx.mi_intr_cb = interrupt;
    cfg.parallel = false;
    cfg.upscale = 1;
    n64video_init(&cfg);
    rdp_emit_set_backend(&backend);
}
void graphics_task(uint32_t* task) {
    memcpy(&dmem[0xfc0 / 4], task, 64);
    rdp_emit_hle_process_dlist();
}
void graphics_present(unsigned address) {
    address &= 0x1fffffff;
    if (address + 320 * 240 * 2 > ram_size())
        return;
    const uint32_t *src = (const uint32_t *)(ram + address);
    uint32_t *dst = (uint32_t *)XVideoGetFB();
    for (unsigned y = 0; y < 240; ++y) {
        for (unsigned x = 0; x < 320; x += 2) {
            /* Guest words contain the left pixel in the high half.
             * Both formats have five bits per channel. Drop coverage. */
            uint32_t pair = *src++;
            uint32_t left = (pair >> 17) | 0x8000;
            uint32_t right = ((pair >> 1) & 0x7fff) | 0x8000;
            dst[x] = dst[320+x] = left * 0x10001u;
            dst[x+1] = dst[321+x] = right * 0x10001u;
        }
        dst += 640;
    }
    XVideoFlushFB();
}
void msg_error(const char* fmt, ...) {
    char s[200];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof(s), fmt, ap);
    va_end(ap);
    unavailable(s);
}
void msg_warning(const char* fmt, ...) {
}
void msg_debug(const char* fmt, ...) {
}
void parallel_alinit(uint32_t n) {
}
void parallel_run(void task(uint32_t)) {
    task(0);
}
uint32_t parallel_num_workers(void) {
    return 1;
}
void parallel_close(void) {
}
void vdac_init(struct n64video_config* cfg) {
}
void vdac_close(void) {
}
void vdac_sync(bool invalid) {
}
void vdac_write(struct frame_buffer* fb) {
}
struct rgba* vdac_acquire(uint32_t w, uint32_t h, uint32_t* pitch, bool read) {
    return NULL;
}
