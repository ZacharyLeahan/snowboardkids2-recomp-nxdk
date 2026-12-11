#include "translate.h"
#include <stdbool.h>
#include <string.h>

/* Native ABI: void leaf(uint32_t guest_registers[32]). EDX keeps the register
 * file pointer and EAX holds the result of the current MIPS operation. */
typedef struct { uint8_t *next; } Emitter;

static void byte(Emitter *e, uint8_t b) { *e->next++ = b; }
static void immediate(Emitter *e, uint32_t value) {
    memcpy(e->next, &value, sizeof(value));
    e->next += sizeof(value);
}

static void load(Emitter *e, unsigned reg) {
    if (!reg) { byte(e, 0x31); byte(e, 0xc0); } /* xor eax,eax */
    else { byte(e, 0x8b); byte(e, 0x42); byte(e, reg * 4); }
}

static bool instruction(Emitter *e, uint32_t word) {
    unsigned op = word >> 26, rs = word >> 21 & 31, rt = word >> 16 & 31;
    unsigned rd = word >> 11 & 31, shift = word >> 6 & 31, fn = word & 63;
    unsigned dest = rt;
    if (!word) return true;
    if (op == 15 && rs == 0) { /* lui */
        byte(e, 0xb8); immediate(e, word << 16);
    } else if (op == 9) { /* addiu */
        load(e, rs); byte(e, 0x05); immediate(e, (uint32_t)(int32_t)(int16_t)word);
    } else if (op == 0 && (fn == 0 || fn == 3) && rs == 0) {
        dest = rd;
        load(e, rt); byte(e, 0xc1); byte(e, fn == 0 ? 0xe0 : 0xf8); byte(e, shift);
    } else if (op == 0 && (fn == 33 || fn == 35) && shift == 0) {
        dest = rd;
        load(e, rs);
        if (rt) { byte(e, fn == 33 ? 0x03 : 0x2b); byte(e, 0x42); byte(e, rt * 4); }
    } else return false;
    if (dest) { byte(e, 0x89); byte(e, 0x42); byte(e, dest * 4); }
    return true;
}

size_t translate_leaf(const uint32_t *words, size_t count, uint8_t *code, size_t capacity) {
    if (count < 2 || words[count - 2] != 0x03e00008u || capacity < 5 ||
        count > (capacity - 5) / 12) return 0;
    Emitter e = {code};
    byte(&e, 0x8b); byte(&e, 0x54); byte(&e, 0x24); byte(&e, 4); /* mov edx,[esp+4] */
    for (size_t i = 0; i < count; ++i) {
        if (i != count - 2 && !instruction(&e, words[i])) return 0;
    }
    byte(&e, 0xc3);
    return (size_t)(e.next - code);
}
