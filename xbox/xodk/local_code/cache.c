#include "translate.h"
#include "recomp.h"
#include "launcher/cartridge.h"

#define SAVE "E:\\UDATA\\534B3202"
#define BIN SAVE "\\gamecode.bin"
#define TMP SAVE "\\gamecode.tmp"
enum { VERSION = 1, SITES = 2, MAX_CODE = 128 };
/* Trusted fingerprint of this translator's output for the verified cartridge.
 * Includes lengths, entry boundaries and padding. No translated bytes linked. */
static const unsigned char payload_sha1[20] = {
    0xce,0x1d,0xd5,0x80,0x37,0xbb,0x60,0xbb,0x48,0x47,
    0x6f,0x5e,0x22,0xd1,0xb4,0xe8,0x02,0x25,0xa8,0xc4
};
typedef struct {
    uint32_t lengths[SITES];
    unsigned char code[SITES][MAX_CODE];
} Payload;
typedef struct {
    char magic[4];
    uint32_t version;
    unsigned char rom[20];
    Payload payload;
} Cache;
_Static_assert(sizeof(Cache) == 292, "cache disk layout");
static const struct { long offset; unsigned words; } sites[SITES] = {
    {0x56910,9}, {0x1dfb28,10}
};
static int verify_payload(Payload *p) {
    unsigned long context[29];
    unsigned char digest[20];
    XcSHAInit((unsigned char*)context);
    XcSHAUpdate((unsigned char*)context, (unsigned char*)p, sizeof(*p));
    XcSHAFinal((unsigned char*)context, digest);
    return !memcmp(digest, payload_sha1, sizeof(digest));
}
static const char *load(const char *path, Cache *cache) {
    FILE *f = fopen(path, "rb");
    if (!f) return "No cache";
    int whole = fread(cache, 1, sizeof(*cache), f) == sizeof(*cache)
                && fgetc(f) == EOF && !ferror(f);
    fclose(f);
    if (!whole || memcmp(cache->magic, "RTCC", 4)) return "Invalid cache format";
    if (cache->version != VERSION) return "Translator version changed";
    if (memcmp(cache->rom, rom_sha1, 20)) return "Cache ROM mismatch";
    return verify_payload(&cache->payload) ? NULL : "Code hash mismatch";
}
static int prepare(FILE *rom, Cache *c) {
    memset(c, 0, sizeof(*c));
    memcpy(c->magic, "RTCC", 4);
    c->version = VERSION;
    memcpy(c->rom, rom_sha1, 20);
    for (unsigned i = 0; i < SITES; ++i) {
        uint32_t words[16];
        if (sites[i].words > 16 || fseek(rom, sites[i].offset, SEEK_SET) ||
            fread(words, sizeof(*words), sites[i].words, rom) != sites[i].words) return 0;
        for (unsigned j = 0; j < sites[i].words; ++j) words[j] = __builtin_bswap32(words[j]);
        c->payload.lengths[i] = translate_leaf(words, sites[i].words, c->payload.code[i], MAX_CODE);
        if (!c->payload.lengths[i]) return 0;
    }
    return verify_payload(&c->payload);
}

static int persist(Cache *c) {
    FILE *f = fopen(TMP, "wb");
    if (!f) return 0;
    int written = fwrite(c, 1, sizeof(*c), f) == sizeof(*c) && fflush(f) == 0;
    if (fclose(f) || !written || load(TMP, c)) return 0;
    if (!MoveFileExA(TMP, BIN, MOVEFILE_REPLACE_EXISTING)) return 0;
    return load(BIN, c) == NULL;
}

typedef void (*Leaf)(uint32_t*);
static Leaf leaves[SITES];

/* The caller has verified the entire cartridge before opening the cache. */
bool prepare_local_code(FILE *rom, void (*log)(const char *)) {
    Cache cache;
    if (load(BIN, &cache)) {
        if (!prepare(rom, &cache)) return false;
        CreateDirectoryA("E:\\UDATA", NULL);
        CreateDirectoryA(SAVE, NULL);
        Cache disk = cache;
        log(persist(&disk) ? "Local code prepared and saved\r\n" : "Local code prepared in memory\r\n");
    } else {
        log("Verified local code reused\r\n");
    }
    if (fseek(rom, 0, SEEK_SET)) return false;
    void *page = NULL;
    SIZE_T size = 4096;
    if (NtAllocateVirtualMemory(&page, 0, &size, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE) < 0) return false;
    memcpy(page, cache.payload.code, sizeof(cache.payload.code));
    ULONG old;
    if (NtProtectVirtualMemory(&page, &size, PAGE_EXECUTE_READ, &old) < 0) {
        size = 0;
        NtFreeVirtualMemory(&page, &size, MEM_RELEASE);
        return false;
    }
    for (unsigned i = 0; i < SITES; ++i)
        leaves[i] = (Leaf)((unsigned char *)page + i*MAX_CODE);
    return true;
}

void xbox_local_level(uint8_t *ram, recomp_context *ctx) {
    (void)ram;
    uint32_t regs[32];
    regs[4] = ctx->r4;
    leaves[0](regs);
    ctx->r2 = (int32_t)regs[2];
    ctx->r3 = (int32_t)regs[3];
}
void xbox_local_slot(uint8_t *ram, recomp_context *ctx) {
    (void)ram;
    uint32_t regs[32];
    regs[4] = ctx->r4;
    regs[5] = ctx->r5;
    leaves[1](regs);
    ctx->r2 = (int32_t)regs[2];
    ctx->r5 = (int32_t)regs[5];
}
