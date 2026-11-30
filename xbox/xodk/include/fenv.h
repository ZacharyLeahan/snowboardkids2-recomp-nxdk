/* XODK 0.1.1 picolibc exposes only round-to-nearest on i386.
 * Guest COP1 changes both the x87 and SSE rounding modes on Pentium III. */
#pragma once
#define FE_TONEAREST 0
#define FE_DOWNWARD 1
#define FE_UPWARD 2
#define FE_TOWARDZERO 3
static inline int fegetround(void) {
    unsigned short control;
    __asm__ volatile ("fnstcw %0" : "=m"(control));
    return (control >> 10) & 3;
}
static inline int fesetround(int mode) {
    unsigned short cw;
    unsigned mxcsr;
    if ((unsigned)mode > 3) return -1;
    __asm__ volatile ("fnstcw %0" : "=m"(cw));
    __asm__ volatile ("stmxcsr %0" : "=m"(mxcsr));
    cw = (cw & ~(3u << 10)) | (mode << 10);
    mxcsr = (mxcsr & ~(3u << 13)) | (mode << 13);
    __asm__ volatile ("fldcw %0" :: "m"(cw));
    __asm__ volatile ("ldmxcsr %0" :: "m"(mxcsr));
    return 0;
}
