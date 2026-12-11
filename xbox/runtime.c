#include "profile.h"
#include "pcm.h"
#ifdef XODK
#include "xodk/platform.h"
#include "launcher/session.h"
#include "launcher/cartridge.h"
bool xbox_from_launcher;
extern bool prepare_local_code(FILE *rom, void (*log)(const char *));
#else
#include <hal/xbox.h>
#include <nxdk/mount.h>
#include <SDL.h>
#undef main
#include <hal/video.h>
#include <hal/debug.h>
#endif
#include <windows.h>
#ifdef XODK
#include "runtime/kernel/kernel.h"
#else
#include <xboxkrnl/xboxkrnl.h>
#endif
#include <stdio.h>
#include <string.h>
#include "recomp_overlays.inl"

#define HLE(name) void name##_recomp(uint8_t* rdram, recomp_context* ctx)
#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
enum { GAME_RAM_SIZE = 8 * 1024 * 1024 };
#if __has_include("xbox_mods.h")
#include "xbox_mods.h"
#else
#define XBOX_MOD_RAM_SIZE 0
#endif
#if defined(XODK) && defined(XBOX_SPECTATOR_MOD)
static void choose_mods(void);
#endif
static uint8_t memory[GAME_RAM_SIZE + XBOX_MOD_RAM_SIZE];
enum { ROM_SIZE = 16 * 1024 * 1024 };
static FILE* cartridge;
static uint8_t *cached_rom;
static bool active[COUNT(section_table)];
static int32_t addresses[COUNT(section_table)];
int32_t* section_addresses = addresses;
static CRITICAL_SECTION lock;
static volatile LONG failed;
typedef struct QueueWaiter {
    struct QueueWaiter *next;
    uint32_t queue;
    bool sending;
    KEVENT event;
} QueueWaiter;
static QueueWaiter *waiters;

char boot_trace[2048];
static unsigned trace_offset;
static FILE *boot_log;
static CRITICAL_SECTION trace_lock;
static void trace(const char* s) {
    EnterCriticalSection(&trace_lock);
    if (boot_log) {
        fputs(s, boot_log);
        fflush(boot_log);
    }
    unsigned size = strlen(s);
    if (size < sizeof(boot_trace) - trace_offset) {
        memcpy(boot_trace + trace_offset, s, size);
        trace_offset += size;
    }
    LeaveCriticalSection(&trace_lock);
    while (*s) {
        for (int i = 0; i < 1024; ++i) {
            unsigned char status;
            __asm__ volatile("inb %1,%0" : "=a"(status) : "Nd"((unsigned short) 0x3fd));
            if (status & 32) {
                __asm__ volatile("outb %0,%1" ::"a"(*s), "Nd"((unsigned short) 0x3f8));
                break;
            }
        }
        ++s;
    }
}
void unavailable(const char* name) {
    if (!InterlockedExchange(&failed, 1)) {
        trace("SK2 stopped: ");
        trace(name);
        trace("\r\n");
        debugPrint("Stopped at %s\n", name);
        DbgPrint("SK2 stopped at %s\n", name);
    }
    for (;;)
        Sleep(1000);
}

recomp_func_t* get_function(int32_t vram) {
#if XBOX_MOD_RAM_SIZE
    if ((uint32_t)vram >= 0x80800000u && (uint32_t)vram < 0x80800000u + XBOX_MOD_RAM_SIZE) {
        recomp_func_t* callback = xbox_mod_function((uint32_t)vram);
        if (callback) return callback;
    }
#endif
    for (unsigned i = 0; i < COUNT(section_table); ++i) {
        const SectionTableEntry* s = &section_table[i];
        uint32_t offset = (uint32_t) vram - s->ram_addr;
        if (!active[i] || offset >= s->size)
            continue;
        unsigned lo = 0, hi = s->num_funcs;
        while (lo < hi) {
            unsigned mid = lo + (hi-lo)/2;
            if (s->funcs[mid].offset < offset) lo = mid+1;
            else hi = mid;
        }
        if (lo < s->num_funcs && s->funcs[lo].offset == offset)
            return s->funcs[lo].func;
    }
    char message[48];
    snprintf(message, sizeof(message), "guest function %08x", (unsigned) vram);
    unavailable(message);
    return NULL;
}

void switch_error(const char* f, uint32_t v, uint32_t j) {
    unavailable(f);
}
void do_break(uint32_t v) {
    unavailable("MIPS break");
}
void pause_self(uint8_t* ram) {
    unavailable("guest pause");
}
void recomp_syscall_handler(uint8_t* ram, recomp_context* ctx, int32_t v) {
    unavailable("MIPS syscall");
}
gpr cop0_status_read(recomp_context* ctx) {
    return ctx->status_reg;
}
void cop0_status_write(recomp_context* ctx, gpr value) {
    ctx->status_reg = value;
    ctx->mips3_float_mode = (value >> 26) & 1;
    ctx->f_odd = ctx->mips3_float_mode ? &ctx->f1.u32l : &ctx->f0.u32h;
}

/* Keep cartridge sample fetches off the hard disk when memory permits. */
static void cache_cartridge(void) {
    cached_rom = malloc(ROM_SIZE);
    if (!cached_rom) return;
    if (fread(cached_rom, 1, ROM_SIZE, cartridge) != ROM_SIZE)
        unavailable("cartridge read");
    for (unsigned i = 0; i < ROM_SIZE; i += 4) {
        uint32_t word;
        memcpy(&word, cached_rom + i, 4);
        word = __builtin_bswap32(word);
        memcpy(cached_rom + i, &word, 4);
    }
    fclose(cartridge);
    cartridge = NULL;
}

static void read_cartridge(uint32_t rom, uint32_t dest, unsigned size) {
    if (cached_rom) {
        if (((rom | dest | size) & 3) == 0) {
            memcpy(memory + dest, cached_rom + rom, size);
        } else {
            for (unsigned i = 0; i < size; ++i)
                memory[(dest+i)^3] = cached_rom[(rom+i)^3];
        }
        return;
    }
    if (fseek(cartridge, rom, SEEK_SET))
        unavailable("cartridge seek");
    uint8_t block[1024];
    for (uint32_t n = 0; n < size;) {
        unsigned count = size - n < sizeof(block) ? size - n : sizeof(block);
        if (fread(block, 1, count, cartridge) != count)
            unavailable("cartridge read");
        for (unsigned j = 0; j < count; ++j)
            memory[(dest + n + j) ^ 3] = block[j];
        n += count;
    }
}
static void dma(uint32_t rom, uint32_t ram, uint32_t size) {
    uint32_t dest = ram & 0x1fffffff;
    if (dest > GAME_RAM_SIZE || size > GAME_RAM_SIZE - dest || rom > 0x1000000 || size > 0x1000000 - rom)
        unavailable("invalid cartridge DMA");
    EnterCriticalSection(&lock);
    read_cartridge(rom, dest, size);
    for (unsigned i = 2; i < COUNT(section_table); ++i) {
        SectionTableEntry* s = &section_table[i];
        uint32_t offset = rom - s->rom_addr;
        if (offset < s->size && dest == (s->ram_addr & 0x1fffffff) + offset) {
            for (unsigned k = 2; k < COUNT(section_table); ++k) {
                SectionTableEntry* other = &section_table[k];
                if (other->ram_addr < s->ram_addr + s->size && s->ram_addr < other->ram_addr + other->size)
                    active[k] = false;
            }
            active[i] = true;
        }
    }
    LeaveCriticalSection(&lock);
}

typedef struct {
    uint32_t object, pc;
    recomp_context regs;
} GuestThread;
static GuestThread threads[20];
static DWORD WINAPI run_thread(void* ptr) {
    GuestThread* t = ptr;
    cop0_status_write(&t->regs, 0);
    char message[48];
    snprintf(message, sizeof(message), "SK2 thread %08x\r\n", t->pc);
    trace(message);
    DbgPrint("SK2 thread %08x\n", t->pc);
    get_function(t->pc)(memory, &t->regs);
    return 0;
}

HLE(osInitialize) {
    MEM_W(0, 0xffffffff80000300ULL) = 1;
    MEM_W(0, 0xffffffff80000318ULL) = GAME_RAM_SIZE;
}
HLE(osCreateThread) {
    for (unsigned i = 0; i < COUNT(threads); ++i) {
        GuestThread* t = &threads[i];
        if (t->object)
            continue;
        t->object = ctx->r4;
        t->pc = ctx->r6;
        t->regs.r4 = ctx->r7;
        t->regs.r29 = ADD32(MEM_W(16, ctx->r29), -16);
        return;
    }
    unavailable("thread capacity");
}
HLE(osStartThread) {
    for (unsigned i = 0; i < COUNT(threads); ++i) {
        if (threads[i].object != (uint32_t) ctx->r4)
            continue;
        HANDLE h = CreateThread(NULL, 0, run_thread, &threads[i], 0, NULL);
        if (!h)
            unavailable("CreateThread");
        CloseHandle(h);
        return;
    }
    unavailable("unknown OSThread");
}
HLE(osSetThreadPri) {
    if (!ctx->r4 && !ctx->r5) {
        /* This boot thread drops to idle priority and spins forever on N64. */
        KEVENT idle;
        KeInitializeEvent(&idle, SynchronizationEvent, FALSE);
        KeWaitForSingleObject(&idle, Executive, KernelMode, FALSE, NULL);
    }
}

void graphics_init(uint8_t*);
void graphics_present(unsigned);
void graphics_wait_vblank(void);
void graphics_task(uint32_t*, unsigned);
void audio_task(uint8_t*, uint32_t*);
int main(void) {
    InitializeCriticalSection(&trace_lock);
    FILE *marker = fopen("D:\\profile.on", "rb");
    if (marker) {
        fclose(marker);
        boot_log = fopen("D:\\boot.log", "ab");
    }
    trace("SK2 entry\r\n");
    SDL_Init(SDL_INIT_GAMECONTROLLER);

    InitializeCriticalSection(&lock);
    const char *rom_path = "D:\\snowboardkids2.z64";
#ifdef XODK
    const uint8_t *launch_bytes = NULL;
    if (xodk_title_get_launch_data(&launch_bytes) == XODK_TITLE_LAUNCH_KIND_BY_TITLE && launch_bytes) {
        const Sk2Launch *launch = (const Sk2Launch *)launch_bytes;
        if (!memcmp(launch->magic, SK2_LAUNCH_MAGIC, sizeof(launch->magic))) {
            if (!memchr(launch->rom_path, 0, sizeof(launch->rom_path))) unavailable("invalid ROM path");
            static char selected_rom[sizeof(launch->rom_path)];
            strcpy(selected_rom, launch->rom_path);
            char drives[8];
            xodk_console_mount_hard_disk_drives(drives, sizeof(drives));
            rom_path = selected_rom;
            xbox_from_launcher = true;
        }
    }
#endif
    cartridge = fopen(rom_path, "rb");
    if (!cartridge) unavailable("opening player ROM");
#ifdef XODK
    if (!verify_rom(cartridge)) unavailable("verifying USA cartridge");
    if (!prepare_local_code(cartridge, trace)) unavailable("preparing local code");
#endif
    for (unsigned i = 0; i < COUNT(section_table); ++i)
        addresses[i] = section_table[i].ram_addr;
    active[0] = active[1] = true;
    recomp_context boot = { 0 };
    cop0_status_write(&boot, 0);
    profile_init();
#if XBOX_MOD_RAM_SIZE
    xbox_load_mods(memory);
#endif
#if defined(XODK) && defined(XBOX_SPECTATOR_MOD)
    choose_mods();
#endif
    trace("graphics init\r\n");
    graphics_init(memory);
    MM_STATISTICS stats = { .Length = sizeof(stats) };
    /* Reserve room for the texture cache, kernel stacks and AC97 buffers.
     * The ROM can stream from disk on memory-constrained machines. */
    if (MmQueryStatistics(&stats) >= 0 && stats.AvailablePages >= (ROM_SIZE >> 12) + 2048) {
        trace("cartridge cache start\r\n");
        cache_cartridge();
    }
    trace(cached_rom ? "cartridge cached\r\n" : "cartridge streaming\r\n");
    dma(0x1000, 0x80000400, 0x100000);
    trace("game entry\r\n");
    recomp_entrypoint(memory, &boot);
    for (;;)
        Sleep(1000);
}

static uint32_t event_queue[16], event_message[16];
static uint32_t vi_queue, vi_message, vi_interval = 1;
static uint32_t interrupt_mask;
static uint32_t framebuffer;

HLE(osCreateMesgQueue) {
    EnterCriticalSection(&lock);
    MEM_W(8, ctx->r4) = MEM_W(12, ctx->r4) = 0;
    MEM_W(16, ctx->r4) = ctx->r6;
    MEM_W(20, ctx->r4) = ctx->r5;
    LeaveCriticalSection(&lock);
}

static int message_op(uint8_t* rdram, gpr queue, gpr msg, bool block, int direction) {
    EnterCriticalSection(&lock);
    int capacity = MEM_W(16, queue);
    if (capacity < 1)
        unavailable("uninitialized message queue");
    while (direction ? MEM_W(8, queue) >= capacity : MEM_W(8, queue) == 0) {
        if (!block) {
            LeaveCriticalSection(&lock);
            return -1;
        }
        QueueWaiter w = { .queue = queue, .sending = direction != 0 };
        KeInitializeEvent(&w.event, SynchronizationEvent, FALSE);
        QueueWaiter **tail = &waiters;
        while (*tail)
            tail = &(*tail)->next;
        *tail = &w;
        LeaveCriticalSection(&lock);
        KeWaitForSingleObject(&w.event, Executive, KernelMode, FALSE, NULL);
        EnterCriticalSection(&lock);
    }
    int first = MEM_W(12, queue);
    gpr buffer = (gpr) MEM_W(20, queue);
    if (direction == 0) {
        if (msg)
            MEM_W(0, msg) = MEM_W(first * 4, buffer);
        MEM_W(12, queue) = (first + 1) % capacity;
        --MEM_W(8, queue);
    } else {
        int index = (first + MEM_W(8, queue)) % capacity;
        if (direction < 0)
            index = MEM_W(12, queue) = (first + capacity - 1) % capacity;
        MEM_W(index * 4, buffer) = msg;
        ++MEM_W(8, queue);
    }
    /* Only the opposite operation on this queue can now make progress. */
    for (QueueWaiter **link = &waiters; *link; link = &(*link)->next) {
        QueueWaiter *w = *link;
        if (w->queue == (uint32_t)queue && w->sending == (direction == 0)) {
            *link = w->next;
            KeSetEvent(&w->event, 0, FALSE);
            break;
        }
    }
    LeaveCriticalSection(&lock);
    return 0;
}
/* AudioInfo stores the completion queue and message immediately after OSTask.
 * The software mixer owns separate scratch memory from the graphics interpreter.
 * Complete its command list here so audio never waits behind triangle drawing. */
void submitAudioTask(uint8_t *rdram, recomp_context *ctx) {
    uint32_t address = (uint32_t)ctx->r4 & 0x1fffffff;
    if (address > GAME_RAM_SIZE - 72 || MEM_W(0, ctx->r4) != 2)
        unavailable("invalid audio task");
    audio_task(rdram, (uint32_t *)(rdram + address));
    message_op(rdram, MEM_W(64, ctx->r4), MEM_W(68, ctx->r4), true, 1);
}
HLE(osRecvMesg) {
    ctx->r2 = message_op(rdram, ctx->r4, ctx->r5, ctx->r6, 0);
}
HLE(osSendMesg) {
    ctx->r2 = message_op(rdram, ctx->r4, ctx->r5, ctx->r6, 1);
}
HLE(osJamMesg) {
    ctx->r2 = message_op(rdram, ctx->r4, ctx->r5, ctx->r6, -1);
}
HLE(osSetEventMesg) {
    if (ctx->r4 >= COUNT(event_queue))
        unavailable("unknown OS event");
    event_queue[ctx->r4] = ctx->r5;
    event_message[ctx->r4] = ctx->r6;
}
HLE(osViSetEvent) {
    vi_message = ctx->r5;
    vi_interval = ctx->r6 ? ctx->r6 : 1;
    vi_queue = ctx->r4;
}
static void post_event(unsigned index) {
    if (event_queue[index])
        message_op(memory, event_queue[index], event_message[index], false, 1);
}
static DWORD WINAPI retrace(void* unused) {
    unsigned tick = 0;
    for (;;) {
        graphics_wait_vblank();
        if (vi_queue && ++tick >= vi_interval) {
            message_op(memory, vi_queue, vi_message, false, 1);
            tick = 0;
        }
    }
}
HLE(osCreateViManager) {
    HANDLE h = CreateThread(NULL, 0, retrace, NULL, 0, NULL);
    if (!h)
        unavailable("VI thread");
    CloseHandle(h);
}
HLE(osViSetMode) {
}
HLE(osViBlack) {
}
HLE(osViSetSpecialFeatures) {
}
HLE(osViSwapBuffer) {
    framebuffer = ctx->r4;
    graphics_present(framebuffer);
}
HLE(osViGetNextFramebuffer) {
    ctx->r2 = (gpr) (int32_t) framebuffer;
}
HLE(osViGetCurrentFramebuffer) {
    ctx->r2 = (gpr) (int32_t) framebuffer;
}
HLE(osSetIntMask) {
    ctx->r2 = interrupt_mask;
    interrupt_mask = ctx->r4;
}
HLE(osWritebackDCacheAll) {
}
HLE(osVirtualToPhysical) {
    ctx->r2 = ctx->r4 & 0x1fffffff;
}
HLE(osCreatePiManager) {
}
HLE(osPiStartDma) {
    if (ctx->r6)
        unavailable("write to cartridge");
    dma(ctx->r7, MEM_W(16, ctx->r29), MEM_W(20, ctx->r29));
    message_op(rdram, MEM_W(24, ctx->r29), ctx->r4, false, 1);
    ctx->r2 = 0;
}
HLE(osEPiStartDma) {
    if (ctx->r6)
        unavailable("write to cartridge");
    dma(MEM_W(12, ctx->r5), MEM_W(8, ctx->r5), MEM_W(16, ctx->r5));
    message_op(rdram, MEM_W(4, ctx->r5), ctx->r5, false, 1);
    ctx->r2 = 0;
}
HLE(osGetCount) {
    ctx->r2 = (gpr) (int32_t) ((uint64_t) GetTickCount() * 46875);
}
HLE(osGetTime) {
    uint64_t ticks = (uint64_t) GetTickCount() * 46875;
    ctx->r2 = (gpr) (int32_t) (ticks >> 32);
    ctx->r3 = (gpr) (int32_t) ticks;
}

static SDL_GameController* pads[4];
static void poll_pads(void) {
    static bool exit_pending;
    static DWORD exit_start;
    SDL_PumpEvents();
    SDL_GameControllerUpdate();
    if (pads[0] && SDL_GameControllerGetAttached(pads[0]) &&
        SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_BACK) &&
        SDL_GameControllerGetButton(pads[0], SDL_CONTROLLER_BUTTON_START) &&
        SDL_GameControllerGetAxis(pads[0], SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 24000 &&
        SDL_GameControllerGetAxis(pads[0], SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 24000) {
        DWORD now = GetTickCount();
        if (!exit_pending) {
            exit_start = now;
            exit_pending = true;
        } else if (now - exit_start >= 1000) {
            trace("controller dashboard return\r\n");
            XLaunchXBE(NULL);
        }
    } else {
        exit_pending = false;
    }
    for (unsigned i = 0; i < COUNT(pads); ++i) {
        if (pads[i] && !SDL_GameControllerGetAttached(pads[i])) {
            SDL_GameControllerClose(pads[i]);
            pads[i] = NULL;
        }
    }
#ifdef XODK
    int count = 0;
    SDL_JoystickID *ids = SDL_GetGamepads(&count);
    for (int i = 0; i < count; ++i) {
        if (SDL_GetGamepadFromID(ids[i])) continue;
        SDL_Gamepad *pad = SDL_OpenGamepad(ids[i]);
        if (!pad) continue;
        int port = SDL_GetGamepadPlayerIndex(pad);
        if (port < 0 || port >= (int)COUNT(pads) || pads[port]) {
            for (port = 0; port < (int)COUNT(pads) && pads[port]; ++port) {}
        }
        if (port < (int)COUNT(pads)) pads[port] = pad;
        else SDL_CloseGamepad(pad);
    }
    SDL_free(ids);
#else
    for (int dev = 0; dev < SDL_NumJoysticks(); ++dev) {
        SDL_JoystickID id = SDL_JoystickGetDeviceInstanceID(dev);
        if (!SDL_IsGameController(dev) || SDL_GameControllerFromInstanceID(id))
            continue;
        int port = SDL_JoystickGetDevicePlayerIndex(dev) - 1;
        if (port >= 0 && port < (int)COUNT(pads) && !pads[port])
            pads[port] = SDL_GameControllerOpen(dev);
    }
#endif
}
#ifdef XBOX_SPECTATOR_MOD
#include "spectator_input.h"
#endif
HLE(osContInit) {
    poll_pads();
    unsigned mask = 0;
    for (unsigned i = 0; i < COUNT(pads); ++i) {
        if (pads[i])
            mask |= 1u << i;
        MEM_H(i * 4, ctx->r6) = pads[i] ? 0x0005 : 0;
        MEM_B(i * 4 + 2, ctx->r6) = 0;
        MEM_B(i * 4 + 3, ctx->r6) = pads[i] ? 0 : 8;
    }
    MEM_B(0, ctx->r5) = mask;
    ctx->r2 = 0;
}
HLE(osContStartReadData) {
    poll_pads();
    post_event(5);
    ctx->r2 = 0;
}
HLE(osContGetReadData) {
    static const struct {
        SDL_GameControllerButton button;
        unsigned bit;
    } map[] = { { SDL_CONTROLLER_BUTTON_A, 0x8000 },
                { SDL_CONTROLLER_BUTTON_X, 0x4000 },
                { SDL_CONTROLLER_BUTTON_START, 0x1000 },
                { SDL_CONTROLLER_BUTTON_DPAD_UP, 0x800 },
                { SDL_CONTROLLER_BUTTON_DPAD_DOWN, 0x400 },
                { SDL_CONTROLLER_BUTTON_DPAD_LEFT, 0x200 },
                { SDL_CONTROLLER_BUTTON_DPAD_RIGHT, 0x100 },
                { SDL_CONTROLLER_BUTTON_Y, 8 },
                { SDL_CONTROLLER_BUTTON_B, 4 },
                { SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 0x20 } };
    for (unsigned i = 0; i < COUNT(pads); ++i) {
        int buttons = 0, x = 0, y = 0;
        if (pads[i]) {
            for (unsigned j = 0; j < COUNT(map); ++j)
                if (SDL_GameControllerGetButton(pads[i], map[j].button))
                    buttons |= map[j].bit;
            if (SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 8192)
                buttons |= 0x2000;
            if (SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 8192)
                buttons |= 0x10;
            x = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_RIGHTX);
            y = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_RIGHTY);
            buttons |= (x < -14000 ? 2 : x > 14000 ? 1 : 0) | (y < -14000 ? 8 : y > 14000 ? 4 : 0);
            x = SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTX) / 400;
            y = -SDL_GameControllerGetAxis(pads[i], SDL_CONTROLLER_AXIS_LEFTY) / 400;
        }
        MEM_H(i * 6, ctx->r4) = buttons;
        MEM_B(i * 6 + 2, ctx->r4) = x;
        MEM_B(i * 6 + 3, ctx->r4) = y;
        MEM_B(i * 6 + 4, ctx->r4) = pads[i] ? 0 : 8;
    }
}

static uint32_t sp_task;
HLE(osSpTaskLoad) {
    sp_task = ctx->r4 & 0x1fffffff;
}
HLE(osSpTaskStartGo) {
    if (sp_task > GAME_RAM_SIZE - 64)
        unavailable("invalid SP task");
    uint32_t* task = (uint32_t*) (memory + sp_task);
    if (task[0] == 1) {
        long long begin = profile_begin();
        graphics_task(task, GAME_RAM_SIZE - sp_task);
        profile_end(begin, 0);
        post_event(4);
        post_event(9);
    } else {
        if (task[0] != 2)
            unavailable("unknown RSP task");
        audio_task(memory, task);
        post_event(4);
    }
}
HLE(osSpTaskYield) {
}
HLE(osSpTaskYielded) {
    ctx->r2 = 0;
}

HLE(osCartRomInit) {
    /* The game only passes this handle to osEPiStartDma. Use reserved boot RAM. */
    ctx->r2 = (gpr) (int32_t) 0x80000200;
    MEM_W(12, ctx->r2) = 0xb0000000;
}
HLE(__osRestoreInt) {
    ctx->status_reg |= ctx->r4 & 1;
}
static unsigned last_ai_bytes, audio_reserve;

HLE(osAiSetFrequency) {
    trace("PCM init\r\n");
    if (!pcm_set_rate(ctx->r4))
        unavailable("initializing AC97 playback");
    trace("PCM ready\r\n");
    last_ai_bytes = 0;
    audio_reserve = (unsigned)ctx->r4 / 60 * 4;
    ctx->r2 = ctx->r4;
}
HLE(osAiGetLength) {
    unsigned queued = pcm_queued_bytes();
    queued = queued > audio_reserve ? queued - audio_reserve : 0;
    /* AI_LEN reports the active DMA. The output FIFO can hold several DMA buffers. */
    unsigned remaining = queued > last_ai_bytes ? queued - last_ai_bytes : queued;
    ctx->r2 = remaining > last_ai_bytes ? last_ai_bytes : remaining;
}
HLE(osAiSetNextBuffer) {
    uint32_t address = ctx->r4 & 0x1fffffff, size = ctx->r5;
    if (address > GAME_RAM_SIZE || size > GAME_RAM_SIZE - address || (size & 3)) {
        static bool reported;
        if (!reported) {
            char msg[72];
            snprintf(msg, sizeof(msg), "AI rejected addr=%08x size=%08x\r\n", address, size);
            trace(msg);
            reported = true;
        }
        ctx->r2 = -1;
        return;
    }
    if (size > 0x3fff8 || (address & 3)) {
        ctx->r2 = -1;
        return;
    }
    unsigned queued = pcm_queued_bytes();
    if (last_ai_bytes && queued > audio_reserve + last_ai_bytes) {
        ctx->r2 = -1;
        return;
    }
    if (!pcm_submit((const uint32_t *)(memory + address), size / 4)) {
        ctx->r2 = -1;
        return;
    }
    last_ai_bytes = size;
    ctx->r2 = 0;
}

#define SAVE_DIR "E:\\UDATA\\534B3202"
typedef struct { const char *file, *backup, *temp; } SavePaths;
static const SavePaths normal_save = {SAVE_DIR "\\game.eep", SAVE_DIR "\\game.bak", SAVE_DIR "\\game.tmp"};
static const SavePaths* save_paths = &normal_save;
static uint8_t eeprom[512];
static bool save_loaded;
#if XBOX_MOD_RAM_SIZE
void xbox_randomizer_save(uint8_t* rdram, recomp_context* ctx) {
    static const char name[] = "randomizer";
    static const SavePaths random_save = {SAVE_DIR "\\randomizer.eep", SAVE_DIR "\\randomizer.bak", SAVE_DIR "\\randomizer.tmp"};
    for (unsigned i = 0; i < sizeof(name); ++i)
        if (MEM_BU(i, ctx->r4) != name[i]) unavailable("unknown Randomizer save");
    if (save_paths != &random_save) {
        save_paths = &random_save;
        memset(eeprom, 0, sizeof(eeprom));
        save_loaded = false;
    }
}
#endif
static void load_save(void) {
    if (save_loaded)
        return;
    if (!nxIsDriveMounted('E'))
        nxMountDrive('E', "\\Device\\Harddisk0\\Partition1");
    CreateDirectoryA("E:\\UDATA", NULL);
    CreateDirectoryA(SAVE_DIR, NULL);
    FILE* f = fopen(save_paths->file, "rb");
    if (!f)
        f = fopen(save_paths->backup, "rb");
    if (f) {
        if (fread(eeprom, 1, sizeof(eeprom), f) != sizeof(eeprom))
            unavailable("short EEPROM save");
        fclose(f);
    }
    save_loaded = true;
}
static void eeprom_transfer(uint8_t* rdram, recomp_context* ctx, bool write, unsigned len) {
    load_save();
    unsigned pos = (uint8_t) ctx->r5 * 8;
    if (pos > sizeof(eeprom) || len > sizeof(eeprom) - pos) {
        ctx->r2 = -1;
        return;
    }
    uint8_t next[sizeof(eeprom)];
    memcpy(next, eeprom, sizeof(next));
    for (unsigned i = 0; i < len; ++i) {
        if (write)
            next[pos + i] = MEM_BU(i, ctx->r6);
        else
            MEM_B(i, ctx->r6) = eeprom[pos + i];
    }
    ctx->r2 = 0;
    if (write) {
        FILE* f = fopen(save_paths->temp, "wb");
        if (!f) {
            ctx->r2 = -1;
            return;
        }
        bool ok = fwrite(next, 1, sizeof(next), f) == sizeof(next);
        if (fclose(f) || !ok) {
            ctx->r2 = -1;
            return;
        }
        if (GetFileAttributesA(save_paths->file) != INVALID_FILE_ATTRIBUTES) {
            DeleteFileA(save_paths->backup);
            if (!MoveFileA(save_paths->file, save_paths->backup)) {
                ctx->r2 = -1;
                return;
            }
        }
        if (!MoveFileA(save_paths->temp, save_paths->file)) {
            ctx->r2 = -1;
        } else
            memcpy(eeprom, next, sizeof(next));
    }
}
HLE(osEepromProbe) {
    ctx->r2 = 1;
}
HLE(osEepromRead) {
    eeprom_transfer(rdram, ctx, false, 8);
}
HLE(osEepromWrite) {
    eeprom_transfer(rdram, ctx, true, 8);
}
HLE(osEepromLongRead) {
    eeprom_transfer(rdram, ctx, false, ctx->r7);
}
HLE(osEepromLongWrite) {
    eeprom_transfer(rdram, ctx, true, ctx->r7);
}
HLE(osMotorInit) {
    ctx->r2 = 1;
}
HLE(osPfsInitPak) {
    ctx->r2 = 1;
}
