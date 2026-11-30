#include "n64video.h"
#include "profile.h"
#include "rdp_emit_backend.h"
#include "rdp_emit_hle.h"
#include "vdac.h"
#include <string.h>
#ifdef XODK
#include "xodk/platform.h"
#else
#include <hal/video.h>
#include <pbkit/pbkit.h>
#endif
#include <windows.h>
#include <stdio.h>
#include <stdarg.h>


extern int gpu_start(void);
extern void gpu_present(unsigned address);
static int gpu_enabled;
static CRITICAL_SECTION gpu_lock;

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
    FILE *marker = fopen("D:\\nv2a.on", "rb");
    if (!XVideoSetMode(640, 480, marker ? 32 : 15, REFRESH_DEFAULT))
        unavailable("video mode");
    if (marker) {
        fclose(marker);
        InitializeCriticalSection(&gpu_lock);
        gpu_enabled = gpu_start();
        if (!gpu_enabled) unavailable("NV2A initialization");
    }
    rdp_emit_set_backend(&backend);
}
void graphics_task(uint32_t* task, unsigned available) {
    if (gpu_enabled) EnterCriticalSection(&gpu_lock);
    memcpy(&dmem[0xfc0 / 4], task, 64);
    rdp_emit_hle_process_dlist();
#ifdef XODK
    /* The display manager waits for the requested retrace after this task.
     * Use that window for the midpoint and keep the original for the VI swap.
     * GraphicsTask extends OSTask with the framebuffer at 0x48 and flags at 0x4e. */
    if (gpu_enabled && available >= 0x50 && (task[0x4c / 4] & 1)) {
        extern void gpu_complete_display_task(unsigned address);
        gpu_complete_display_task(task[0x48 / 4] & 0x1fffffff);
    }
#endif
    if (gpu_enabled) LeaveCriticalSection(&gpu_lock);
}
void graphics_wait_vblank(void) {
    if (gpu_enabled) pb_wait_for_vbl();
    else XVideoWaitForVBlank();
}
void graphics_present(unsigned address) {
    address &= 0x1fffffff;
    if (gpu_enabled) {
        EnterCriticalSection(&gpu_lock);
        gpu_present(address);
        LeaveCriticalSection(&gpu_lock);
        return;
    }
    if (address + 320 * 240 * 2 > ram_size())
        return;
    long long begin = profile_begin();
    const uint8_t *src = ram + address;
    uint8_t *dst = XVideoGetFB();
    const uint64_t opaque = UINT64_C(0x8000800080008000);
    for (unsigned y = 0; y < 240; ++y) {
        for (unsigned x = 0; x < 1280; x += 16) {
            /* Drop coverage and double four pixels in each of two output rows.
             * Word-swapped N64 RAM holds adjacent pixels in reverse order. */
            __asm__ volatile(
                "movq (%0), %%mm0\n\t"
                "psrlw $1, %%mm0\n\t"
                "por %2, %%mm0\n\t"
                "pshufw $0x05, %%mm0, %%mm1\n\t"
                "pshufw $0xaf, %%mm0, %%mm0\n\t"
                "movntq %%mm1, (%1)\n\t"
                "movntq %%mm0, 8(%1)\n\t"
                "movntq %%mm1, 1280(%1)\n\t"
                "movntq %%mm0, 1288(%1)"
                :: "r"(src), "r"(dst + x), "m"(opaque) : "mm0", "mm1", "memory");
            src += 8;
        }
        dst += 2560;
    }
    __asm__ volatile("emms" ::: "memory");
    XVideoFlushFB();
    profile_end(begin, 1);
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
