#include "widescreen.h"
#include "recomp.h"

bool xbox_full_view(int16_t left, int16_t top, int16_t right, int16_t bottom) {
    return (left == -160 && top == -120 && right == 159 && bottom == 119) ||
           (left == -152 && top == -112 && right == 151 && bottom == 111);
}

/* USA scheduler symbols and struct offsets from sk2-decomp. CallbackEntry
 * has three padding bytes before callbackLayer. The hint travels with the
 * queued callback until renderFrame emits its sprites. */
void xbox_queue_hud(uint8_t *rdram, uint32_t entry, bool by_slot) {
    if (!nv_widescreen) return;
    unsigned anchor = HUD_CENTER;
    uint32_t node = MEM_W(0, 0x8009A864u); /* gDMAOverlay */
    if (by_slot && node) {
        switch ((uint32_t)MEM_W(0x20, node)) {
        case 0x8004C928u: /* updatePlayerLapCounterSinglePlayer */
            anchor = HUD_TOP_LEFT;
            break;
        case 0x8004C254u: /* updatePlayerFinishPositionDisplay */
            anchor = HUD_BOTTOM_LEFT;
            break;
        case 0x8004CBF0u: /* updatePlayerGoldDisplaySinglePlayer */
            anchor = HUD_BOTTOM_RIGHT;
            break;
        case 0x8004CEC4u: /* updatePlayerRaceProgressIndicator */
            anchor = HUD_RIGHT_EDGE;
            break;
        }
        if (anchor) {
            uint32_t scheduler = MEM_W(0, 0x8009A860u);
            uint32_t game = scheduler ? MEM_W(0x28, scheduler) : 0;
            if (!game || MEM_BU(0x5f, game) != 1) anchor = HUD_CENTER;
        }
    }
    MEM_B(0x0c, entry) = anchor;
}

void xbox_anchor_hud(uint8_t *rdram, uint32_t entry, uint32_t first, uint32_t end) {
    if (!nv_widescreen) return;
    unsigned anchor = MEM_BU(0x0c, entry);
    if (!anchor || anchor > HUD_RIGHT_EDGE) return;
    /* Annotate just the rectangles emitted by this callback. The RDP tile
     * selector occupies bits 24..26. Bits 27..29 are unused by hardware. */
    for (uint32_t cmd = first; cmd < end; cmd += 8) {
        unsigned op = MEM_BU(0, cmd);
        if (op == 0xe4 || op == 0xe5)
            MEM_W(4, cmd) = (MEM_W(4, cmd) & 0xc7ffffff) | (anchor << 27);
    }
}
