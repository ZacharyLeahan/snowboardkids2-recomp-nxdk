/* Compile each RDP (A - B) * C + D cycle into two NV2A register stages.
 * Spare1 retains the signed difference, spare0 feeds the following cycle. */
#ifndef XODK
extern GLboolean pbgl_state_flush(void);
#endif
static unsigned nv_input(struct rdp_state *rdp, const int32_t *input) {
    if (input == &one_color) return 0x20;
    if (input == &rdp->combined_color.r) return 12;
    if (input == &rdp->combined_color.a) return 12|16;
    if (input == &rdp->prim_color.r) return 1;
    if (input == &rdp->prim_color.a) return 1|16;
    if (input == &rdp->env_color.r) return 2;
    if (input == &rdp->env_color.a) return 2|16;
    if (input == &rdp->shade_color.r) return 4;
    if (input == &rdp->shade_color.a) return 4|16;
    if (input == &rdp->texel0_color.r || input == &rdp->texel1_color.r) return 8;
    if (input == &rdp->texel0_color.a || input == &rdp->texel1_color.a) return 8|16;
    return 0;
}
static unsigned nv_inputs(unsigned a, unsigned b, unsigned c, unsigned d) {
    return (a<<24)|(b<<16)|(c<<8)|d;
}
static unsigned nv_argb(struct color c) {
    return ((unsigned)c.a<<24)|((unsigned)c.r<<16)|((unsigned)c.g<<8)|(unsigned)c.b;
}
#ifdef XODK
#include "xodk/combiner.h"
#else
static void nv_set_combiner(void) {
    struct rdp_state *r = &state[0];
    static uint32_t prev[5];
    uint32_t key[] = {r->combine_raw0,r->combine_raw1,r->other_modes.cycle_type,
                      nv_argb(r->prim_color),nv_argb(r->env_color)};
    if (pbgl_state_flush() || memcmp(prev,key,sizeof(key))) {
        memcpy(prev,key,sizeof(key));
        uint32_t *p = pb_begin();
        unsigned stages = 0;
        if (key[2] >= CYCLE_TYPE_COPY) {
            unsigned src = key[2] == CYCLE_TYPE_COPY ? 8 : 4;
            p = pb_push1(p,NV097_SET_COMBINER_COLOR_ICW,nv_inputs(src,0x20,0,0));
            p = pb_push1(p,NV097_SET_COMBINER_ALPHA_ICW,nv_inputs(src|16,0x30,0,0));
            p = pb_push1(p,NV097_SET_COMBINER_COLOR_OCW,12<<8);
            p = pb_push1(p,NV097_SET_COMBINER_ALPHA_OCW,12<<8);
            stages = 1;
        } else {
            for (unsigned i = key[2] == CYCLE_TYPE_2 ? 0 : 1; i < 2; ++i) {
                for (unsigned a = 0; a < 2; ++a) {
                    unsigned A = nv_input(r,a?r->combiner_alphasub_a[i]:r->combiner_rgbsub_a_r[i]);
                    unsigned B = nv_input(r,a?r->combiner_alphasub_b[i]:r->combiner_rgbsub_b_r[i]);
                    unsigned C = nv_input(r,a?r->combiner_alphamul[i]:r->combiner_rgbmul_r[i]);
                    unsigned D = nv_input(r,a?r->combiner_alphaadd[i]:r->combiner_rgbadd_r[i]);
                    unsigned one = a ? 0x30 : 0x20;
                    unsigned input = (a?NV097_SET_COMBINER_ALPHA_ICW:NV097_SET_COMBINER_COLOR_ICW)+4*stages;
                    unsigned output = (a?NV097_SET_COMBINER_ALPHA_OCW:NV097_SET_COMBINER_COLOR_OCW)+4*stages;
                    /* Invert the multiplier sign by negating B. A constant one
                     * is encoded as inverted zero and needs its own -1 mapping. */
                    unsigned neg_b = (B & 0x20) ? 0x40 : ((B & 31)|0xe0);
                    p = pb_push1(p,input,nv_inputs(A,one,neg_b,one));
                    p = pb_push1(p,output,13<<8);
                    p = pb_push1(p,input+4,nv_inputs(0xcd|(a?16:0),C,D,one));
                    p = pb_push1(p,output+4,12<<8);
                }
                stages += 2;
            }
        }
        p = pb_push1(p,NV097_SET_COMBINER_FACTOR0,key[3]);
        p = pb_push1(p,NV097_SET_COMBINER_FACTOR1,key[4]);
        p = pb_push1(p,NV097_SET_COMBINER_CONTROL,stages);
        p = pb_push1(p,NV097_SET_COMBINER_SPECULAR_FOG_CW0,12);
        p = pb_push1(p,NV097_SET_COMBINER_SPECULAR_FOG_CW1,0x1c00);
        pb_end(p);
    }
}
#endif
