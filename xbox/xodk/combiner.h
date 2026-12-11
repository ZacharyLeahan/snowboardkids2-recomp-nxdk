/* Configure XODK's tracked GL state so texture changes preserve the RDP combiner. */
static GLenum combiner_source(unsigned input) {
    switch (input & 15) {
        case 1: return GL_CONSTANT_COLOR0_NV;
        case 2: return GL_CONSTANT_COLOR1_NV;
        case 4: return GL_PRIMARY_COLOR_NV;
        case 8: return GL_TEXTURE0;
        case 12: return GL_SPARE0_NV;
        case 13: return GL_SPARE1_NV;
        default: return GL_ZERO;
    }
}

static void combiner_stage(unsigned stage, GLenum portion, unsigned inputs, GLenum result) {
    const GLenum mappings[] = {GL_UNSIGNED_IDENTITY_NV, GL_UNSIGNED_INVERT_NV,
        GL_EXPAND_NORMAL_NV, GL_EXPAND_NEGATE_NV, GL_HALF_BIAS_NORMAL_NV,
        GL_HALF_BIAS_NEGATE_NV, GL_SIGNED_IDENTITY_NV, GL_SIGNED_NEGATE_NV};
    for (unsigned i = 0; i < 4; ++i) {
        unsigned v = (inputs >> (24 - 8*i)) & 255;
        glCombinerInputNV(GL_COMBINER0_NV + stage, portion, GL_VARIABLE_A_NV + i,
            combiner_source(v), mappings[v >> 5], portion == GL_ALPHA || (v & 16) ? GL_ALPHA : GL_RGB);
    }
    glCombinerOutputNV(GL_COMBINER0_NV + stage, portion, GL_DISCARD_NV, GL_DISCARD_NV, result,
                       GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
}

static void nv_set_combiner(void) {
    struct rdp_state *r = &state[0];
    uint32_t key[] = {r->combine_raw0, r->combine_raw1, r->other_modes.cycle_type,
                      nv_argb(r->prim_color), nv_argb(r->env_color)};
    static uint32_t previous[5];
    static bool configured;
    if (configured && !memcmp(key, previous, sizeof(key))) return;
    if (!configured) {
        glEnable(GL_REGISTER_COMBINERS_NV);
        for (unsigned i = 2; i < 7; ++i)
            glFinalCombinerInputNV(GL_VARIABLE_A_NV+i,(i==2 || i==6) ? GL_SPARE0_NV : GL_ZERO,
                                   GL_UNSIGNED_IDENTITY_NV,i==6 ? GL_ALPHA : GL_RGB);
    }
    if (!configured || memcmp(key, previous, 3*sizeof(*key))) {
        unsigned stages = 0;
        if (key[2] >= CYCLE_TYPE_COPY) {
            unsigned src = key[2] == CYCLE_TYPE_COPY ? 8 : 4;
            combiner_stage(0, GL_RGB, nv_inputs(src,0x20,0,0), GL_SPARE0_NV);
            combiner_stage(0, GL_ALPHA, nv_inputs(src|16,0x30,0,0), GL_SPARE0_NV);
            stages = 1;
        } else {
            for (unsigned i = key[2] == CYCLE_TYPE_2 ? 0 : 1; i < 2; ++i) {
                struct operands { unsigned a, b, c, d; } input[2];
                bool direct = true, passthrough = true;
                for (unsigned alpha = 0; alpha < 2; ++alpha) {
                    unsigned a = nv_input(r,alpha?r->combiner_alphasub_a[i]:r->combiner_rgbsub_a_r[i]);
                    unsigned b = nv_input(r,alpha?r->combiner_alphasub_b[i]:r->combiner_rgbsub_b_r[i]);
                    unsigned c = nv_input(r,alpha?r->combiner_alphamul[i]:r->combiner_rgbmul_r[i]);
                    unsigned d = nv_input(r,alpha?r->combiner_alphaadd[i]:r->combiner_rgbadd_r[i]);
                    /* An unused product leaves only the addend. */
                    if (a == b || !c) a = b = c = 0;
                    input[alpha] = (struct operands){a, b, c, d};
                    direct &= b == 0;
                    passthrough &= c == 0 && d == (alpha ? 28u : 12u);
                }
                /* A second cycle which just copies combined RGB and alpha
                 * already has its result in SPARE0. */
                if (stages && passthrough) continue;
                for (unsigned alpha = 0; alpha < 2; ++alpha) {
                    unsigned one = alpha ? 0x30 : 0x20;
                    GLenum portion = alpha ? GL_ALPHA : GL_RGB;
                    unsigned a = input[alpha].a, b = input[alpha].b;
                    unsigned c = input[alpha].c, d = input[alpha].d;
                    if (direct) {
                        /* The NV2A computes A*C + D*1 in a single stage. */
                        combiner_stage(stages, portion, nv_inputs(a, c, d, one), GL_SPARE0_NV);
                    } else {
                        unsigned neg_b = (b & 0x20) ? 0x40 : ((b & 31) | 0xe0);
                        combiner_stage(stages, portion, nv_inputs(a, one, neg_b, one), GL_SPARE1_NV);
                        combiner_stage(stages+1, portion, nv_inputs(0xcd | (alpha ? 16 : 0), c, d, one), GL_SPARE0_NV);
                    }
                }
                stages += direct ? 1 : 2;
            }
        }
        glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, stages);
    }
    for (unsigned i = 0; i < 2; ++i) {
        if (configured && previous[3+i] == key[3+i]) continue;
        struct color c = i ? r->env_color : r->prim_color;
        GLfloat value[] = {c.r/255.f,c.g/255.f,c.b/255.f,c.a/255.f};
        glCombinerParameterfvNV(GL_CONSTANT_COLOR0_NV+i, value);
    }
    memcpy(previous, key, sizeof(key));
    configured = true;
}
