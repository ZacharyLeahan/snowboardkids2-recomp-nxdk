#pragma once
#include <stdio.h>
#include <string.h>
#include <windows.h>
#include "runtime/kernel/kernel.h"
enum { ROM_BYTES = 0x1000000 };
static const unsigned char rom_sha1[20] = {0x5c, 0xe8, 0x96, 0xfd, 0x64, 0x27, 0x69, 0x48, 0xbc, 0x2b,
                                           0x8c, 0xcc, 0xd8, 0xcd, 0x51, 0xc2, 0x5a, 0x9f, 0x32, 0xaa};
static int verify_rom(FILE *f) {
    static unsigned char bytes[32768];
    unsigned long context[29];
    unsigned char digest[20];
    if (fseek(f, 0, SEEK_END) || ftell(f) != ROM_BYTES || fseek(f, 0, SEEK_SET))
        return 0;
    XcSHAInit((unsigned char *)context);
    for (size_t pos = 0; pos < ROM_BYTES; pos += sizeof(bytes)) {
        if (fread(bytes, 1, sizeof(bytes), f) != sizeof(bytes))
            return 0;
        XcSHAUpdate((unsigned char *)context, bytes, sizeof(bytes));
    }
    XcSHAFinal((unsigned char *)context, digest);
    return !memcmp(digest, rom_sha1, sizeof(digest)) && !fseek(f, 0, SEEK_SET);
}
