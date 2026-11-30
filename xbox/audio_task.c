#include "hle_internal.h"
#include "profile.h"
#include "ucodes.h"
#include <string.h>
#include <stdio.h>
#include <stdarg.h>
extern void unavailable(const char*);
void audio_task(uint8_t* memory, uint32_t* task) {
    static struct hle_t hle;
    static uint32_t audio_dmem[1024];
    hle.dram = memory;
    hle.dmem = (uint8_t*) audio_dmem;
    memcpy(audio_dmem + 0xfc0 / 4, task, 64);
    long long begin = profile_begin();
    alist_process_audio(&hle);
    profile_audio(begin);
}
void rsp_break(struct hle_t* hle, unsigned status) {
}
void HleWarnMessage(void* user, const char* fmt, ...) {
    char s[180];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(s, sizeof(s), fmt, ap);
    va_end(ap);
    unavailable(s);
}
