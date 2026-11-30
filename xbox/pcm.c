#include "pcm.h"
#include <hal/audio.h>
#include <windows.h>
#include <xboxkrnl/xboxkrnl.h>
#include <string.h>

enum { SLOTS = 32, FRAMES = 256, LEAD = 6, FIFO = 8192, DAC_RATE = 48000 };
static uint32_t *dma;
static uint32_t fifo[FIFO];
static unsigned read_pos, write_pos, rate, phase;
static int16_t previous[2];
static bool have_previous;
static CRITICAL_SECTION lock;
/* Only the descriptor worker updates these counters. Snapshot related values
 * under the FIFO lock after the worker has published its first observation. */
static struct pcm_stats stats;
static volatile LONG stats_ready;

struct pcm_stats pcm_get_stats(void) {
    struct pcm_stats result = {0};
    if (InterlockedCompareExchange(&stats_ready, 0, 0)) {
        EnterCriticalSection(&lock);
        result = stats;
        LeaveCriticalSection(&lock);
    }
    return result;
}

static void fill(unsigned slot) {
    unsigned available = write_pos - read_pos;
    uint32_t *dest = dma + slot * FRAMES;
    unsigned n = available < FRAMES ? available : FRAMES;
    stats.copied_frames += n;
    stats.padded_frames += FRAMES - n;
    for (unsigned i = 0; i < n; ++i)
        dest[i] = fifo[read_pos++ % FIFO];
    memset(dest + n, 0, (FRAMES - n) * sizeof(*dest));
    __asm__ volatile("sfence" ::: "memory");
}

/* Each engine has its own current and last-valid descriptor index. Keep the
 * active and prefetched slots intact while replenishing the stereo ring. */
static DWORD WINAPI pump(void *unused) {
    volatile uint8_t *analog = (volatile uint8_t *)0xfec00110;
    volatile uint8_t *digital = (volatile uint8_t *)0xfec00170;
    unsigned head = 0, digital_head = 0;
    InterlockedExchange(&stats_ready, 1);
    for (;;) {
        unsigned ac = analog[4] & 31, dc = digital[4] & 31;
        analog[5] = (ac + 31) & 31;
        digital[5] = (dc + 31) & 31;
        unsigned advance = (ac - head) & 31;
        if (advance || digital_head != dc) {
            EnterCriticalSection(&lock);
            stats.analog_slots += advance;
            stats.digital_slots += (dc - digital_head) & 31;
            digital_head = dc;
            while (head != ac) {
                if (((head - ac) & 31) > LEAD && ((head - dc) & 31) > LEAD)
                    memset(dma + head * FRAMES, 0, FRAMES * sizeof(*dma));
                head = (head + 1) & 31;
            }
            unsigned first = advance < LEAD ? LEAD - advance : 2;
            for (unsigned i = first; i < LEAD; ++i) {
                unsigned slot = (ac + i) & 31;
                if (i > 1 && ((slot - dc) & 31) > 1)
                    fill(slot);
            }
            LeaveCriticalSection(&lock);
        }
        Sleep(2);
    }
}

bool pcm_set_rate(unsigned hz) {
    if (!hz || hz > DAC_RATE) return false;
    if (!dma) {
        dma = MmAllocateContiguousMemoryEx(SLOTS * FRAMES * sizeof(*dma),
            0, 0xffffffff, 4096, PAGE_READWRITE | PAGE_WRITECOMBINE);
        if (!dma) return false;
        InitializeCriticalSection(&lock);
        memset(dma, 0, SLOTS * FRAMES * sizeof(*dma));
        __asm__ volatile("sfence" ::: "memory");
        XAudioInit(16, 2, NULL, NULL);
        for (unsigned i = 0; i < SLOTS; ++i)
            XAudioProvideSamples((unsigned char *)(dma + i * FRAMES), FRAMES * sizeof(*dma), 0);
        XAudioPlay();
        HANDLE worker = CreateThread(NULL, 0, pump, NULL, 0, NULL);
        if (!worker) return false;
        SetThreadPriority(worker, THREAD_PRIORITY_ABOVE_NORMAL);
        CloseHandle(worker);
    }
    EnterCriticalSection(&lock);
    rate = hz;
    read_pos = write_pos;
    phase = 0;
    have_previous = false;
    LeaveCriticalSection(&lock);
    return true;
}

unsigned pcm_queued_bytes(void) {
    if (!dma) return 0;
    EnterCriticalSection(&lock);
    unsigned bytes = (write_pos - read_pos) * rate / DAC_RATE * 4;
    LeaveCriticalSection(&lock);
    return bytes;
}

bool pcm_submit(const uint32_t *words, unsigned frames) {
    if (!rate || frames > FIFO) return false;
    EnterCriticalSection(&lock);
    if ((uint64_t)frames * DAC_RATE > (uint64_t)(FIFO - (write_pos - read_pos)) * rate) {
        LeaveCriticalSection(&lock);
        return false;
    }
    /* Keep interpolation phase across DMA boundaries. Guest words hold left
     * in the high half, while the AC97 descriptor wants left in the low half. */
    for (unsigned i = 0; i < frames; ++i) {
        int16_t left = words[i] >> 16, right = words[i];
        if (!have_previous) {
            previous[0] = left;
            previous[1] = right;
            have_previous = true;
        }
        while (phase < DAC_RATE) {
            int l = previous[0] + (int)((int64_t)(left - previous[0]) * phase / DAC_RATE);
            int r = previous[1] + (int)((int64_t)(right - previous[1]) * phase / DAC_RATE);
            fifo[write_pos++ % FIFO] = (uint16_t)l | ((uint32_t)(uint16_t)r << 16);
            phase += rate;
        }
        phase -= DAC_RATE;
        previous[0] = left;
        previous[1] = right;
    }
    LeaveCriticalSection(&lock);
    return true;
}
