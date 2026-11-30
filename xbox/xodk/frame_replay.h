/* The first pass draws the midpoint as RDP commands arrive. Keep the original
 * vertex arrays and draw state until the matching VI swap presents both. */
enum { MAX_REPLAY_VERTICES = 32768, MAX_REPLAY_COMMANDS = 4096, MAX_RETIRED_TEXTURES = 1024 };
struct replay_command {
    uint32_t key[9];
    unsigned first, count;
    int clear_rect[4];
};
static struct replay_command commands[MAX_REPLAY_COMMANDS];
static struct nv_stream_vertex full_vertices[MAX_REPLAY_VERTICES];
static GLuint retired[MAX_RETIRED_TEXTURES];
static unsigned command_count, full_count, retired_count;
static bool overflow;
static uint32_t active_key[9];
static unsigned display_presents, interpolated_presents, replay_overflows, matched_vertices;

static void record_draw(unsigned first, unsigned count) {
    if (command_count == MAX_REPLAY_COMMANDS || count > MAX_REPLAY_VERTICES-full_count) {
        overflow = true;
        return;
    }
    struct replay_command *draw = &commands[command_count++];
    memcpy(draw->key,active_key,sizeof(active_key));
    draw->first = full_count; draw->count = count;
    memcpy(full_vertices+full_count,nv_stream+first,count*sizeof(*nv_stream));
    full_count += count;
}

static void record_depth_clear(int x, int y, int w, int h) {
    if (command_count == MAX_REPLAY_COMMANDS) { overflow = true; return; }
    struct replay_command *draw = &commands[command_count++];
    draw->count = 0;
    memcpy(draw->clear_rect,(int[]){x,y,w,h},sizeof(draw->clear_rect));
}

static void retire_texture(GLuint id) {
    if (retired_count < MAX_RETIRED_TEXTURES) retired[retired_count++] = id;
    else { overflow = true; glDeleteTextures(1,&id); }
}

static struct color unpack_color(uint32_t c) {
    return (struct color){.r=(c>>16)&255,.g=(c>>8)&255,.b=c&255,.a=c>>24};
}

/* Texture uploads and depth clears invalidate this cache before the next draw. */
static void apply_draw_state(const uint32_t *key, const uint32_t *last) {
    unsigned flags = key[0];
    unsigned changed = last ? flags ^ last[0] : ~0u;
    if (!last || key[1] != last[1]) {
        nv_flag(GL_TEXTURE_2D, key[1] != 0);
        if (key[1]) glBindTexture(GL_TEXTURE_2D, key[1]);
    }
    if (changed & 3) nv_flag(GL_DEPTH_TEST, flags & 3);
    if (changed & 1) glDepthFunc(flags & 1 ? GL_LEQUAL : GL_ALWAYS);
    if (changed & 2) glDepthMask((flags & 2) != 0);
    if (changed & 4) nv_flag(GL_BLEND, flags & 4);
    if (changed & 8) nv_flag(GL_ALPHA_TEST, flags & 8);
    if (!last || key[7] != last[7] || key[8] != last[8]) {
        int x = key[7] >> 16, y = key[8] >> 16;
        int right = key[7] & 65535, bottom = key[8] & 65535;
        glScissor(x/2, 480-bottom/2, (right-x)/2, (bottom-y)/2);
    }
}

static void replay_frame(void) {
    const uint32_t *previous = NULL;
    struct rdp_state *r = &state[0];
    const uint32_t combine[] = {r->combine_raw0,r->combine_raw1};
    unsigned cycle = r->other_modes.cycle_type;
    struct color prim = r->prim_color, env = r->env_color;
    glVertexPointer(4,GL_FLOAT,sizeof(*full_vertices),full_vertices->position);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(*full_vertices),full_vertices->rgba);
    glTexCoordPointer(2,GL_FLOAT,sizeof(*full_vertices),full_vertices->uv);
    for (unsigned i=0; i<command_count; ++i) {
        const struct replay_command *draw = &commands[i];
        if (!draw->count) {
            previous = NULL;
            const int *rect = draw->clear_rect;
            glScissor(rect[0],rect[1],rect[2],rect[3]);
            glDepthMask(GL_TRUE);
            glClearDepth(1);
            glClear(GL_DEPTH_BUFFER_BIT);
            continue;
        }
        const uint32_t *key = draw->key;
        apply_draw_state(key, previous);
        previous = key;
        if (r->combine_raw0!=key[2] || r->combine_raw1!=key[3]) rdp_set_combine(0,key+2);
        r->other_modes.cycle_type=key[4]; r->prim_color=unpack_color(key[5]); r->env_color=unpack_color(key[6]);
        nv_set_combiner();
        glDrawArrays(GL_TRIANGLES,draw->first,draw->count);
    }
    rdp_set_combine(0,combine);
    r->other_modes.cycle_type=cycle; r->prim_color=prim; r->env_color=env;
    glTexCoordPointer(2,GL_FLOAT,sizeof(*nv_stream),nv_stream->uv);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(*nv_stream),nv_stream->rgba);
}
static bool original_ready;

static void draw_original_after_midpoint(void) {
    if (!midpoint_vertices || overflow || original_ready) return;
    xodk_gl_swap_buffers();
    ++display_presents;
    ++interpolated_presents;
    matched_vertices += midpoint_vertices;
    replay_frame();
    original_ready = true;
}

static void present_interpolated(void) {
    draw_original_after_midpoint();
    xodk_gl_swap_buffers();
    ++display_presents;
    original_ready = false;
    if (overflow) ++replay_overflows;
    if (retired_count) glDeleteTextures(retired_count,retired);
    full_count = command_count = midpoint_vertices = retired_count = 0;
    overflow = false;
    ++motion_epoch;
}
