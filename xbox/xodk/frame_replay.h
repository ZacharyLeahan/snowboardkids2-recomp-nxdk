/* The first pass draws the midpoint as RDP commands arrive. Keep the original
 * vertex arrays and draw state until the matching VI swap presents both. */
enum { MAX_REPLAY_VERTICES = 32768, MAX_REPLAY_COMMANDS = 4096, MAX_RETIRED_TEXTURES = 1024 };
struct replay_command {
    uint32_t key[10];
    unsigned first, count;
    int clear_rect[4];
};
static struct replay_command commands[MAX_REPLAY_COMMANDS];
static struct nv_stream_vertex full_vertices[MAX_REPLAY_VERTICES];
static GLuint retired[MAX_RETIRED_TEXTURES];
static unsigned command_count, full_count, retired_count;
static bool overflow;
static uint32_t active_key[10];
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

static void draw_triangles(const uint32_t *key, unsigned first, unsigned count) {
    /* On Sunny Mountain, shared sky edges can leave background pixels visible
     * at 2x. Underpaint the edges, then fill with the original shaded colors. */
    if (key[0] == 0 && key[1] == 0 && key[2] == 0xfc6268c4u && key[3] == 0xffd3ffffu) {
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glDrawArrays(GL_TRIANGLES, first, count);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }
    glDrawArrays(GL_TRIANGLES, first, count);
}

#include "frame_reprojection.h"

static void draw_midpoint_batch(unsigned first, unsigned count) {
    unsigned first_saved=full_count;
    record_draw(first,count);
    if (race_display.active) {
        if (!overflow) for (unsigned i=0; i<count; ++i) for (unsigned k=0; k<4; ++k)
            race_display.delta[first_saved+i][k]=nv_mid_xy[first+i][k]-nv_stream[first+i].position[k];
        return;
    }
    glVertexPointer(4, GL_FLOAT, 0, nv_mid_xy);
    draw_triangles(active_key, first, count);
}

static void record_depth_clear(int x, int y, int w, int h) {
    if (command_count == MAX_REPLAY_COMMANDS) { overflow = true; return; }
    struct replay_command *draw = &commands[command_count++];
    draw->count = 0;
    memcpy(draw->clear_rect,(int[]){x,y,w,h},sizeof(draw->clear_rect));
}

static void retire_texture(GLuint id) {
    if (retired_count < MAX_RETIRED_TEXTURES) retired[retired_count++] = id;
    else {
        overflow=true;
        if (race_display.active) discard_race_pictures();
        glDeleteTextures(1,&id);
    }
}

static struct color unpack_color(uint32_t c) {
    return (struct color){.r=(c>>16)&255,.g=(c>>8)&255,.b=c&255,.a=c>>24};
}

enum { NV_LINEAR_FILTER = 1u << 4, NV_DEPTH_DECAL = 1u << 5 };

/* Texture uploads and depth clears invalidate this cache before the next draw. */
static void apply_draw_state(const uint32_t *key, const uint32_t *last) {
    unsigned flags = key[0];
    uint32_t fog = key[9];
    if (fog && (!last || fog != last[9])) {
        GLfloat color[] = {((fog >> 16) & 255)/255.f, ((fog >> 8) & 255)/255.f, (fog & 255)/255.f, 1.f};
        glFogfv(GL_FOG_COLOR, color);
    }
    if (!last || !!fog != !!last[9]) {
        /* The final combiner computes A*B + (1-A)*C + D in RGB. */
        glFinalCombinerInputNV(GL_VARIABLE_A_NV, fog ? GL_PRIMARY_COLOR_NV : GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
        glFinalCombinerInputNV(GL_VARIABLE_B_NV, fog ? GL_FOG : GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    }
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
    if (changed & NV_DEPTH_DECAL) nv_flag(GL_POLYGON_OFFSET_FILL, flags & NV_DEPTH_DECAL);
    if (!last || key[7] != last[7] || key[8] != last[8]) {
        int x = key[7] >> 16, y = key[8] >> 16;
        int right = key[7] & 65535, bottom = key[8] & 65535;
        glScissor(x/2, 480-bottom/2, (right-x)/2, (bottom-y)/2);
    }
}

static void replay_draws(const struct replay_command *draws, unsigned count) {
    const uint32_t *previous = NULL;
    struct rdp_state *r = &state[0];
    const uint32_t combine[] = {r->combine_raw0,r->combine_raw1};
    unsigned cycle = r->other_modes.cycle_type;
    struct color prim = r->prim_color, env = r->env_color;
    for (unsigned i=0; i<count; ++i) {
        const struct replay_command *draw = &draws[i];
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
        draw_triangles(key, draw->first, draw->count);
    }
    rdp_set_combine(0,combine);
    r->other_modes.cycle_type=cycle; r->prim_color=prim; r->env_color=env;
    glTexCoordPointer(2,GL_FLOAT,sizeof(*nv_stream),nv_stream->uv);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(*nv_stream),nv_stream->rgba);
}
static void replay_frame(void) {
    glVertexPointer(4,GL_FLOAT,sizeof(*full_vertices),full_vertices->position);
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(*full_vertices),full_vertices->rgba);
    glTexCoordPointer(2,GL_FLOAT,sizeof(*full_vertices),full_vertices->uv);
    replay_draws(commands,command_count);
}
static bool original_ready;

static void draw_original_after_midpoint(void) {
    if (race_display.active || !midpoint_vertices || overflow || original_ready) return;
    xodk_gl_swap_buffers();
    ++display_presents;
    ++interpolated_presents;
    matched_vertices += midpoint_vertices;
    replay_frame();
    original_ready = true;
}

static void present_interpolated(void) {
    if (race_display.active) {
        publish_race_picture();
    } else {
        draw_original_after_midpoint();
        xodk_gl_swap_buffers();
        ++display_presents;
    }
    select_race_target();
    original_ready = false;
    if (overflow) ++replay_overflows;
    if (!race_display.active && retired_count) {
        glDeleteTextures(retired_count,retired);
        retired_count=0;
    }
    full_count=command_count=midpoint_vertices=0;
    overflow = false;
    ++motion_epoch;
}
