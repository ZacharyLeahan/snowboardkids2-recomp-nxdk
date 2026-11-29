#include <stdio.h>
#include <windows.h>

/* Enable on an HDD installation by placing profile.on beside the XBE. */
static FILE *logfile;
static LARGE_INTEGER frequency;
static DWORD start;
static unsigned presented;
static LONG render_ticks, present_ticks;

void profile_init(void) {
    FILE *marker = fopen("D:\\profile.on", "rb");
    if (!marker) return;
    fclose(marker);
    logfile = fopen("D:\\profile.csv", "w");
    if (!logfile) return;
    QueryPerformanceFrequency(&frequency);
    fputs("end_ms,elapsed_ms,presents,graphics_ms,present_ms\n", logfile);
    start = GetTickCount();
}
long long profile_begin(void) {
    LARGE_INTEGER now;
    if (!logfile) return 0;
    QueryPerformanceCounter(&now);
    return now.QuadPart;
}
void profile_end(long long begin, int present) {
    if (!begin) return;
    LARGE_INTEGER now;
    QueryPerformanceCounter(&now);
    InterlockedExchangeAdd(present ? &present_ticks : &render_ticks, (LONG)(now.QuadPart - begin));
    if (!present) return;
    ++presented;
    DWORD end = GetTickCount();
    if (end - start < 2000) return;
    double ms = 1000.0 / frequency.QuadPart;
    fprintf(logfile, "%lu,%lu,%u,%.2f,%.2f\n", end, end-start, presented,
            InterlockedExchange(&render_ticks, 0)*ms, InterlockedExchange(&present_ticks, 0)*ms);
    fflush(logfile);
    start = end;
    presented = 0;
}
