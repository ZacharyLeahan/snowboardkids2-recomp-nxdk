/* Included after the pinned RDP tile and texture decoders. */
#ifdef XODK
#include <xodk/graphics/gl.h>
#define GL_GLEXT_PROTOTYPES 1
#else
#include <pbkit/pbkit.h>
#include <pbgl.h>
#endif
#include <GL/gl.h>
#include <GL/glext.h>
#include "gpu_vertices.h"
#include "profile.h"
#ifdef XODK
#include "xodk/motion.h"
#endif
#include "gpu_stream.h"
#include "gpu_combiner.h"

#ifndef XODK
#include <pbkit/outer.h>
#endif

static bool nv_active, nv_drawn, nv_dirty = true;
#ifdef XODK
#include "xodk/widescreen.h"
bool nv_widescreen;
bool gpu_wide_vertex_target;
#endif
static unsigned nv_draw_address;
static uint32_t nv_hash;
static unsigned nv_clock;
static uint8_t nv_pixels[256 * 256 * 4];
struct nv_texture {
    bool linear;
    uint32_t hash;
    struct tile tile;
    unsigned use_palette, kind, width, height, used, frame, bytes;
    GLuint id;
};
enum { NV_TEXTURE_BUDGET = 3 * 1024 * 1024 };
static struct nv_texture nv_cache[96];
static struct nv_texture *nv_recent[8];
static unsigned nv_texture_bytes;

/* RDP edge X fields are signed 28-bit values. Their unused high nibbles
 * carry a side-table index through the HLE command FIFO. The scalar RDP
 * still receives every original coefficient for offscreen targets. */
struct nv_triangle {
    uint32_t header[8];
    struct nv_vertex { float x,y,z,w,s,t;
#ifdef XODK
        float mid_dx, mid_dy, mid_dz, mid_dw;
#endif
        uint8_t color[4]; } vertex[3];
};
static struct nv_triangle nv_triangles[1024];
static unsigned nv_next;
static unsigned nv_frames, nv_primitives;

static void nv_convert_vertex(struct nv_vertex *out, const BridgeVertex *v) {
#ifdef XODK
    midpoint_offset(v, &out->mid_dx, &out->mid_dy, &out->mid_dz,&out->mid_dw);
#endif
    out->x = v->scr_x / 65536.f;
    out->y = v->scr_y / 65536.f;
    out->z = v->scr_z / 65536.f;
    out->w = v->cw > 0 ? v->cw / 65536.f : 1.f;
    out->s = v->sv / 32.f;
    out->t = v->tv / 32.f;
    out->color[0] = v->r >> 16;
    out->color[1] = v->g >> 16;
    out->color[2] = v->b >> 16;
    out->color[3] = v->a >> 16;
}

void gpu_save_triangle(int32_t *cmd, const BridgeVertex vertices[3]) {
    if (!nv_active) return;
    unsigned tag = (++nv_next % 1024) + 1;
    struct nv_triangle *rec = &nv_triangles[tag-1];
    for (unsigned i = 0; i < 3; ++i) {
        unsigned k = 2 + i*2;
        cmd[k] = ((uint32_t)cmd[k] & 0xfffffff) | (((tag >> (4*i)) & 15u)<<28);
        const BridgeVertex *v = &vertices[i];
        struct nv_vertex *out = &rec->vertex[i];
        nv_convert_vertex(out,v);
    }
    memcpy(rec->header,cmd,sizeof(rec->header));
}

/* pbkit describes each target as a moving DMA base with a zero offset.
 * Name the same surfaces in its full-VRAM DMA context so the render target
 * also has an explicit address for xbased. Tile 1 is pbkit's depth surface. */
#ifndef XODK
static void nv_target(void) {
    uint32_t color = (uintptr_t)pb_back_buffer() & 0x03ffffff;
    uint32_t depth = VIDEOREG(NV_PFB_TILE + 16) & 0x03ffc000;
    uint32_t *p = pb_begin();
    p = pb_push1(p, NV097_SET_CONTEXT_DMA_COLOR, 3);
    p = pb_push1(p, NV097_SET_SURFACE_COLOR_OFFSET, color);
    if (depth) {
        p = pb_push1(p, NV097_SET_CONTEXT_DMA_ZETA, 3);
        p = pb_push1(p, NV097_SET_SURFACE_ZETA_OFFSET, depth);
    }
    pb_end(p);
}
#endif
#ifdef XODK
static void init_reprojection(void);
#endif
int gpu_start(void) {
#ifdef XODK
    xodk_gl_context_attributes attrs = xodk_gl_default_context_attributes();
    xodk_gl_context *context = xodk_gl_create_context(&attrs, NULL);
    if (!context || !xodk_gl_make_current(context)) return 0;
    xodk_gl_set_swap_interval(0);
    FILE *wide = fopen("D:\\widescreen.on", "rb");
    nv_widescreen = wide != NULL;
    if (wide) fclose(wide);
#else
    if (pbgl_init(1)) return 0;
#endif
    glViewport(0, 0, 640, 480);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, 320, 240, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glDepthFunc(GL_LEQUAL);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glAlphaFunc(GL_GREATER, 0);
#ifdef XODK
    /* Projected shadows use RDP decal mode. Give them a slope-scaled
     * tolerance against the track at the doubled framebuffer size. */
    glPolygonOffset(-2.f, -1.f);
#endif
#ifndef XODK
    pbgl_set_swap_interval(0);
    pb_show_front_screen();
#endif
    if (!nv_stream_init()) return 0;
#ifndef XODK
    nv_target();
#endif
#ifdef XODK
    init_reprojection();
#endif
    nv_active = true;
    return 1;
}

#ifdef XODK
static void nv_flag(GLenum cap,int enabled);
#include "xodk/frame_replay.h"
void gpu_complete_display_task(unsigned address) {
    if (nv_drawn && nv_draw_address == address) {
        nv_flush();
        if (race_display.active) publish_race_picture();
        else draw_original_after_midpoint();
    }
}
#endif
void gpu_present(unsigned address) {
    if (nv_drawn && nv_draw_address == address) {
        nv_flush();
        long long begin = profile_begin();
#ifdef XODK
        present_interpolated();
#else
        pbgl_swap_buffers();
        nv_target();
#endif
        nv_first = nv_count = 0; /* pbGL waits for GPU idle on swap. */
        nv_state_valid = false;
        ++nv_frames;
        profile_end(begin, 1);
        nv_drawn = false;
    }
}
static void gpu_tmem_changed(void) { nv_dirty = true; }

static bool nv_display_buffer(unsigned width, unsigned address) {
    /* The USA game rotates three contiguous 320x240 render targets. */
    return width == 320 && (address == 0x38f800 || address == 0x3b5000 || address == 0x3da800);
}
static bool nv_display(const struct rdp_state *rdp) {
    return nv_display_buffer(rdp->fb_width, rdp->fb_address);
}
#ifdef XODK
void gpu_viewport_target(unsigned width, unsigned address) {
    gpu_wide_vertex_target = nv_widescreen && nv_display_buffer(width, address);
}
#endif
static unsigned nv_dimension(unsigned extent, int mask, bool clamp) {
    unsigned wanted = clamp ? extent : 1u << mask;
    unsigned n = 1;
    while (n < wanted && n < 256) n *= 2;
    return n;
}
/* The RDP clamps to the tile extent before wrapping the TMEM address.
 * A 128-texel tree strip can contain four repetitions of a 32-texel tile. */
static unsigned nv_source_texel(unsigned v, unsigned limit, unsigned mask, bool mirror, bool clamp) {
    if (clamp && v > limit) v = limit;
    if (mask) {
        unsigned period = 1u << mask;
        if (mirror && (v & period)) v = ~v;
        v &= period-1;
    }
    return v;
}
enum nv_filter { NV_POINT, NV_BILINEAR, NV_CUTOUT };
static struct nv_texture *nv_texture(unsigned tile_id, enum nv_filter filter_mode) {
    struct rdp_state *rdp = &state[0];
    struct tile *tile = &rdp->tile[tile_id];
    if (nv_dirty) {
        long long begin = profile_begin();
        uint32_t hash = 2166136261u;
        for (unsigned i = 0; i < sizeof(rdp->tmem); i += 4) {
            uint32_t word;
            __builtin_memcpy(&word, rdp->tmem + i, sizeof(word));
            hash = (hash ^ word) * 16777619u;
        }
        nv_hash = hash;
        nv_dirty = false;
        profile_texture(begin, 0);
    }
    unsigned use_palette = rdp->other_modes.en_tlut, kind = rdp->other_modes.tlut_type | ((unsigned)filter_mode << 1);
    struct nv_texture *recent = nv_recent[tile_id];
    if (recent && recent->id && recent->hash == nv_hash && recent->use_palette == use_palette &&
        recent->kind == kind && !__builtin_memcmp(&recent->tile, tile, sizeof(*tile))) {
        recent->used = ++nv_clock;
        recent->frame = nv_frames;
        return recent;
    }
    struct nv_texture *entry = nv_cache;
    for (unsigned i = 0; i < sizeof(nv_cache)/sizeof(*nv_cache); ++i) {
        struct nv_texture *item = &nv_cache[i];
        if (item->id && item->hash == nv_hash && item->use_palette == use_palette && item->kind == kind &&
            !__builtin_memcmp(&item->tile, tile, sizeof(*tile))) {
            item->used = ++nv_clock;
            item->frame = nv_frames;
            nv_recent[tile_id] = item;
            return item;
        }
        if (item->used < entry->used) entry = item;
    }
    long long begin = profile_begin();
    nv_flush();
    nv_state_valid = false;
    unsigned width = nv_dimension(tile->f.clampdiffs+1,tile->mask_s,tile->f.clampens);
    unsigned height = nv_dimension(tile->f.clampdifft+1,tile->mask_t,tile->f.clampent);
    unsigned bytes = (width * height * 4 + 4095) & ~4095u;
#ifndef XODK
    bool waited = false;
#endif
    while (entry->id || nv_texture_bytes + bytes > NV_TEXTURE_BUDGET) {
        if (!entry->id) {
            for (unsigned i = 0; i < sizeof(nv_cache)/sizeof(*nv_cache); ++i) {
                struct nv_texture *item = &nv_cache[i];
                if (item->id && (!entry->id || item->used < entry->used)) entry = item;
            }
        }
#ifdef XODK
        if (race_display.active || entry->frame == nv_frames) retire_texture(entry->id);
        else glDeleteTextures(1,&entry->id);
#else
        /* pbGL already waited for preceding frames when it swapped targets. */
        if (!waited && entry->frame == nv_frames) {
            glFinish();
            waited = true;
        }
        glDeleteTextures(1, &entry->id);
#endif
        nv_texture_bytes -= entry->bytes;
        entry->id = entry->used = 0;
    }
    entry->hash = nv_hash;
    entry->tile = *tile;
    entry->use_palette = use_palette;
    entry->kind = kind;
    entry->width = width;
    entry->height = height;
    entry->bytes = bytes;
    nv_texture_bytes += bytes;
    entry->frame = nv_frames;
    entry->used = ++nv_clock;
    for (unsigned y = 0; y < entry->height; ++y) {
        unsigned t = nv_source_texel(y,tile->f.clampdifft,tile->mask_t,tile->mt,tile->f.clampent);
        for (unsigned x = 0; x < entry->width; ++x) {
            unsigned s = nv_source_texel(x,tile->f.clampdiffs,tile->mask_s,tile->ms,tile->f.clampens);
            struct color c, c1, c2, c3;
            if (use_palette) fetch_texel_entlut_quadro_nearest(0,&c,&c1,&c2,&c3,s,t,tile_id,0,0);
            else fetch_texel(0,&c,s,t,tile_id);
            uint8_t *pixel = nv_pixels + 4*(y*entry->width+x);
            pixel[0] = c.r; pixel[1] = c.g; pixel[2] = c.b; pixel[3] = c.a;
        }
    }
    glGenTextures(1, &entry->id);
    entry->linear = filter_mode != NV_POINT;
    if (filter_mode == NV_CUTOUT) {
        /* Use the authored texel boundaries when the CI4 palette cuts the
         * lettering out of transparent black. Other sprites retain filtering. */
        for (unsigned i = 0; i < width * height; ++i) {
            const uint8_t *p = nv_pixels + 4*i;
            if (p[3]) continue;
            if (p[0] || p[1] || p[2]) {
                entry->linear = true;
                break;
            }
            entry->linear = false;
        }
    }
    glBindTexture(GL_TEXTURE_2D, entry->id);
    GLint filter = entry->linear ? GL_LINEAR : GL_NEAREST;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, tile->f.clampens ? GL_CLAMP_TO_EDGE : tile->ms ? GL_MIRRORED_REPEAT : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, tile->f.clampent ? GL_CLAMP_TO_EDGE : tile->mt ? GL_MIRRORED_REPEAT : GL_REPEAT);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, entry->width, entry->height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nv_pixels);
    nv_recent[tile_id] = entry;
    profile_texture(begin, width * height);
    return entry;
}
static void nv_flag(GLenum cap, int enabled) {
    if (enabled) glEnable(cap); else glDisable(cap);
}
#ifdef XODK
/* The NV2A samples TEXEL0 from the first tile. Copy-cycle sprites bypass
 * the RDP filter even if the previous drawing mode left its bits set. */
static bool nv_linear_texel0(void) {
    const struct other_modes *m = &state[0].other_modes;
    return m->cycle_type < CYCLE_TYPE_COPY && m->sample_type && m->bi_lerp0;
}
/* Both a decal and a texel modulated by opaque white pass TEXEL0 through.
 * Coverage selects the letter or the existing framebuffer at each texel. */
static bool nv_cutout_sprite(const struct rdp_state *rdp, unsigned tile) {
    const struct other_modes *m = &rdp->other_modes;
    bool decal = rdp->combine.sub_a_rgb1 == 6 && rdp->combine.mul_rgb1 == 1 &&
                 rdp->combine.sub_a_a1 == 6 && rdp->combine.mul_a1 == 1;
    bool white_modulation = nv_argb(rdp->prim_color) == 0xffffffffu &&
                            rdp->combine.sub_a_rgb1 == 1 && rdp->combine.mul_rgb1 == 3 &&
                            rdp->combine.sub_a_a1 == 1 && rdp->combine.mul_a1 == 3;
    return m->cycle_type == CYCLE_TYPE_1 && m->en_tlut && !m->tlut_type &&
           rdp->tile[tile].format == FORMAT_CI && rdp->tile[tile].size == PIXEL_SIZE_4BIT &&
           m->antialias_en && m->cvg_times_alpha && m->alpha_cvg_select && m->image_read_en &&
           !m->force_blend && !m->blend_m1a_0 && !m->blend_m1b_0 && m->blend_m2a_0 == 1 && !m->blend_m2b_0 &&
           rdp->combine.sub_b_rgb1 == 15 && rdp->combine.add_rgb1 == 7 &&
           rdp->combine.sub_b_a1 == 7 && rdp->combine.add_a1 == 7 &&
           (decal || white_modulation);
}
#endif
static struct nv_texture *nv_state(unsigned tile, bool texture, bool depth, bool rectangle) {
    struct rdp_state *rdp = &state[0];
#ifdef XODK
    static unsigned primitives_since_refresh;
    if (race_display.active && (++primitives_since_refresh & 15)==0) gpu_refresh_race_picture();
#endif
    nv_drawn = true;
    nv_draw_address = rdp->fb_address;
    enum nv_filter filter_mode = NV_POINT;
#ifdef XODK
    if (texture && nv_linear_texel0())
        filter_mode = rectangle && nv_cutout_sprite(rdp, tile) ? NV_CUTOUT : NV_BILINEAR;
#endif
    struct nv_texture *tex = texture ? nv_texture(tile, filter_mode) : NULL;
    unsigned flags = (depth && rdp->other_modes.z_compare_en) |
        ((depth && rdp->other_modes.z_update_en) << 1) | (rdp->other_modes.force_blend << 2) |
        ((rdp->other_modes.alpha_compare_en || rdp->other_modes.cvg_times_alpha) << 3);
#ifdef XODK
    if (tex && tex->linear) flags |= NV_LINEAR_FILTER;
    if ((flags & 1) && rdp->other_modes.z_mode == ZMODE_DECAL) flags |= NV_DEPTH_DECAL;
#endif
    uint32_t key[] = {flags,tex ? tex->id : 0,rdp->combine_raw0,rdp->combine_raw1,
        rdp->other_modes.cycle_type,nv_argb(rdp->prim_color),nv_argb(rdp->env_color),
        ((unsigned)rdp->clip.xh<<16)|rdp->clip.xl,((unsigned)rdp->clip.yh<<16)|rdp->clip.yl,
#ifdef XODK
        /* G_RM_FOG_SHADE_A blends fog RGB with the pixel using shade alpha
         * in the first blender cycle. Preserve that state for frame replay. */
        rdp->other_modes.cycle_type == CYCLE_TYPE_2 &&
         rdp->other_modes.blend_m1a_0 == 3 && rdp->other_modes.blend_m1b_0 == 2 &&
         rdp->other_modes.blend_m2a_0 == 0 && rdp->other_modes.blend_m2b_0 == 0
             ? 0xff000000u | nv_argb(rdp->fog_color) : 0
#endif
    };
    static uint32_t previous[sizeof(key)/sizeof(*key)];
    if (nv_state_valid && !__builtin_memcmp(previous,key,sizeof(key))) return tex;
    nv_flush();
#ifdef XODK
    if (race_display.active) {
        memcpy(active_key,key,sizeof(active_key));
        memcpy(previous,key,sizeof(previous));
        nv_state_valid=true;
        return tex;
    }
    if (!nv_state_valid) glEnable(GL_SCISSOR_TEST);
    apply_draw_state(key, nv_state_valid ? previous : NULL);
    memcpy(active_key,key,sizeof(active_key));
#else
    if (tex) glBindTexture(GL_TEXTURE_2D,tex->id);
    /* GL writes depth only while the depth test is enabled. */
    nv_flag(GL_DEPTH_TEST, flags & 3);
    glDepthFunc((flags & 1) ? GL_LEQUAL : GL_ALWAYS);
    glDepthMask((flags & 2) != 0);
    nv_flag(GL_BLEND, rdp->other_modes.force_blend);
    nv_flag(GL_ALPHA_TEST, rdp->other_modes.alpha_compare_en || rdp->other_modes.cvg_times_alpha);
    nv_flag(GL_TEXTURE_2D, texture);
    glEnable(GL_SCISSOR_TEST);
    glScissor(rdp->clip.xh/2, 480-rdp->clip.yl/2, (rdp->clip.xl-rdp->clip.xh)/2,
              (rdp->clip.yl-rdp->clip.yh)/2);
#endif
    __builtin_memcpy(previous,key,sizeof(key));
    nv_state_valid = true;
    nv_set_combiner();
    return tex;
}
static float nv_coord(float v, int shift, int base, unsigned dim) {
    float factor = shift <= 10 ? 1.f/(1u << shift) : (float)(1u << (16-shift));
    float texel = v * factor - base * .25f;
#ifdef XODK
    /* Integer RDP coordinates address texel centers during filtering. */
    if (active_key[0] & NV_LINEAR_FILTER) texel += .5f;
#endif
    return texel / dim;
}
/* The primitive depth register supplies a 15-bit constant in the high word. */
static float nv_primitive_depth(const struct rdp_state *rdp) {
    return 1.f - (rdp->primitive_z >> 16) * (2.f / 32767.f);
}
static bool gpu_rect(unsigned wid, const uint32_t *cmd, unsigned op) {
    struct rdp_state *rdp = &state[wid];
    if (!nv_active) return false;
    float x0 = ((cmd[1] >> 12) & 4095)*.25f, y0 = (cmd[1]&4095)*.25f;
    float x1 = ((cmd[0] >> 12) & 4095)*.25f, y1 = (cmd[0]&4095)*.25f;
    if (rdp->other_modes.cycle_type >= CYCLE_TYPE_COPY) { x1 += 1; y1 += 1; }
    if (op == 0x36 && rdp->fb_address == rdp->zb_address && rdp->fb_width == 320) {
        nv_flush();
        nv_state_valid = false;
        glEnable(GL_SCISSOR_TEST);
#ifdef XODK
        record_depth_clear(x0*2,480-y1*2,(x1-x0)*2,(y1-y0)*2);
        if (race_display.active) return true;
#endif
        glScissor(x0*2,480-y1*2,(x1-x0)*2,(y1-y0)*2);
        glDepthMask(GL_TRUE);
        glClearDepth(1);
        glClear(GL_DEPTH_BUFFER_BIT);
        return true;
    }
    if (!nv_display(rdp)) return false;
    unsigned tile = (cmd[1] >> 24) & 7;
    bool primitive_depth = rdp->other_modes.z_source_sel && rdp->other_modes.cycle_type < CYCLE_TYPE_COPY;
    struct nv_texture *tex = nv_state(tile, op != 0x36, primitive_depth, true);
    float z = primitive_depth ? nv_primitive_depth(rdp) : 0.f;
    if (tex) nv_rgba(255,255,255,255);
    else if (rdp->other_modes.cycle_type == CYCLE_TYPE_FILL) {
        unsigned c = rdp->fill_color;
        nv_rgba(((c>>11)&31)*255/31,((c>>6)&31)*255/31,((c>>1)&31)*255/31,255);
    } else nv_rgba(rdp->prim_color.r,rdp->prim_color.g,rdp->prim_color.b,rdp->prim_color.a);
#ifdef XODK
    /* A full-screen fade must reach both edges. A fade that fills only a
     * menu panel follows the same horizontal transform as the panel art. */
    bool viewport_overlay = rdp->clip.xh <= 8*4 && rdp->clip.xl >= 312*4 &&
                            x0 <= rdp->clip.xh * .25f && y0 <= rdp->clip.yh * .25f &&
                            x1 >= rdp->clip.xl * .25f && y1 >= rdp->clip.yl * .25f;
#endif
    nv_begin(GL_QUADS);
    for (unsigned i = 0; i < 4; ++i) {
        float x = i == 1 || i == 2 ? x1 : x0, y = i >= 2 ? y1 : y0;
        if (tex) {
            float ds = (int16_t)(cmd[3]>>16)/1024.f, dt = (int16_t)cmd[3]/1024.f;
            if (rdp->other_modes.cycle_type == CYCLE_TYPE_COPY) ds *= .25f;
            float u = (int16_t)(cmd[2]>>16)/32.f + ds*(op == 0x25 ? y-y0 : x-x0);
            float v = (int16_t)cmd[2]/32.f + dt*(op == 0x25 ? x-x0 : y-y0);
            nv_uv(nv_coord(u,tex->tile.shift_s,tex->tile.sl,tex->width),
                         nv_coord(v,tex->tile.shift_t,tex->tile.tl,tex->height));
        }
#ifdef XODK
        /* Keep screen-space artwork centered at its authored aspect.
         * Full-width clears still cover the entire color target. */
        if (nv_widescreen && !viewport_overlay && (tex || x0 > 8 || x1 < 312)) {
            unsigned anchor = (cmd[1] >> 27) & 7;
            /* Windows places the single-player corner HUD eight authored
             * pixels farther out. Horizontal offsets scale with the art. */
            x *= .75f;
            switch (anchor) {
            case HUD_TOP_LEFT:     x -= 6; y -= 8; break;
            case HUD_BOTTOM_LEFT:  x -= 6; y += 8; break;
            case HUD_BOTTOM_RIGHT: x += 86; y += 8; break;
            case HUD_RIGHT_EDGE:   x += 86; break;
            default:               x += 40; break;
            }
        }
#endif
        nv_vertex(x,y,z,1);
    }
    return true;
}

static void nv_draw_triangle(const struct nv_vertex vertices[3], unsigned op, const struct nv_texture *tex) {
    struct rdp_state *rdp = &state[0];
    nv_begin(GL_TRIANGLES);
    for (unsigned i = 0; i < 3; ++i) {
        const struct nv_vertex *v = &vertices[i];
        float q = rdp->other_modes.persp_tex_en ? v->w : 1.f;
        if (op & 4) __builtin_memcpy(nv_current.rgba,v->color,4); else nv_rgba(255,255,255,255);
        if (tex) nv_uv(nv_coord(v->s,tex->tile.shift_s,tex->tile.sl,tex->width),
                              nv_coord(v->t,tex->tile.shift_t,tex->tile.tl,tex->height));
        float z = rdp->other_modes.z_source_sel ? nv_primitive_depth(rdp) : 1.f - v->z/511.5f;
        if (z < -1.f) z = -1.f;
        if (z > 1.f) z = 1.f;
        nv_vertex(v->x*q,v->y*q,z*q,q);
#ifdef XODK
        nv_mid_xy[nv_count-1][0] += v->mid_dx*q;
        nv_mid_xy[nv_count-1][1] += v->mid_dy*q;
        /* Keep the board and the adjacent snow on the same interpolated
         * depth plane as their screen positions. */
        if (v->mid_dz && !rdp->other_modes.z_source_sel) {
            float mid_z = 1.f - (v->z + v->mid_dz)/511.5f;
            if (mid_z < -1.f) mid_z = -1.f;
            if (mid_z > 1.f) mid_z = 1.f;
            nv_mid_xy[nv_count-1][2] = mid_z*q;
        }
        if (race_display.active && v->mid_dw && rdp->other_modes.persp_tex_en) {
            float old_w=q+2.f*v->mid_dw;
            float *mid=nv_mid_xy[nv_count-1];
            mid[0]+=v->mid_dw*(v->x+2.f*v->mid_dx);
            mid[1]+=v->mid_dw*(v->y+2.f*v->mid_dy);
            float old_z=2.f*mid[2]/q-z;
            mid[2]=.5f*(old_z*old_w+z*q);
            mid[3]+=v->mid_dw;
        }
        if (v->mid_dx || v->mid_dy || v->mid_dz) ++midpoint_vertices;
#endif
    }
}

int gpu_direct_enabled(void) { return nv_active; }
int gpu_direct_target(void) { return nv_display(&state[0]); }
int gpu_direct_batch;
void gpu_direct_triangle(const BridgeVertex *a, const BridgeVertex *b, const BridgeVertex *c,
                         unsigned tile, int textured, int depth, int shaded) {
    struct nv_vertex vertices[3];
    nv_convert_vertex(&vertices[0], a);
    nv_convert_vertex(&vertices[1], b);
    nv_convert_vertex(&vertices[2], c);
    unsigned op = 8 | (!!shaded << 2) | (!!textured << 1) | !!depth;
    nv_draw_triangle(vertices, op, nv_state(tile & 7, textured, depth || state[0].other_modes.z_source_sel, false));
    ++nv_primitives;
}

static bool gpu_triangle(unsigned wid, const int32_t *cmd, const float attr[8],
                         const float dx[8], const float de[8]) {
    struct rdp_state *rdp = &state[wid];
    unsigned op = ((uint32_t)cmd[0] >> 24) & 63;
    if (!nv_active || !nv_display(rdp) || op < 8 || op > 15) return false;
    unsigned tile = (cmd[0] >> 16) & 7;
    struct nv_texture *tex = nv_state(tile, op & 2, (op & 1) || rdp->other_modes.z_source_sel, false);
    ++nv_primitives;
    unsigned tag = ((uint32_t)cmd[2] >> 28) | (((uint32_t)cmd[4] >> 28) << 4)
                 | (((uint32_t)cmd[6] >> 28) << 8);
    if (tag && tag <= 1024 && !memcmp(cmd,nv_triangles[tag-1].header,8*sizeof(*cmd))) {
        const struct nv_triangle *tri = &nv_triangles[tag-1];
        nv_draw_triangle(tri->vertex,op,tex);
        return true;
    }
    float top = SIGN(cmd[1],14)*.25f, mid = SIGN(cmd[1]>>16,14)*.25f;
    float bottom = SIGN(cmd[0],14)*.25f;
    float major = SIGN(cmd[4],28)/65536.f, mslope = SIGN(cmd[5],30)/65536.f;
    float base_y = (SIGN(cmd[1],14) & ~3)*.25f;
    for (unsigned half = 0; half < 2; ++half) {
        float y0 = half ? mid : top, y1 = half ? bottom : mid;
        if (y1 <= y0) continue;
        float minor = SIGN(cmd[half ? 2 : 6],28)/65536.f;
        float slope = SIGN(cmd[half ? 3 : 7],30)/65536.f;
        nv_begin(GL_QUADS);
        for (unsigned i = 0; i < 4; ++i) {
            float y = i < 2 ? y0 : y1;
            float major_x = major + (y-base_y)*mslope;
            float x = i == 0 || i == 3 ? major_x : minor+(y-(half ? mid : base_y))*slope;
            float v[8];
            for (unsigned k = 0; k < 8; ++k)
                v[k] = (attr[k] + (y-base_y)*de[k] + (x-major_x)*dx[k])/65536.f;
            if (op & 4) nv_rgba(nv_clamp(v[0]),nv_clamp(v[1]),nv_clamp(v[2]),nv_clamp(v[3]));
            else nv_rgba(255,255,255,255);
            float q = 1.f;
            if (tex) {
                float divisor = 1.f;
                if (rdp->other_modes.persp_tex_en && v[6] > .01f) {
                    divisor = v[6]/32768.f;
                    q = 1.f/divisor;
                }
                nv_uv(nv_coord(v[4]/(32.f*divisor),tex->tile.shift_s,tex->tile.sl,tex->width),
                             nv_coord(v[5]/(32.f*divisor),tex->tile.shift_t,tex->tile.tl,tex->height));
            }
            float z = rdp->other_modes.z_source_sel ? nv_primitive_depth(rdp) : 1.f-v[7]/16384.f;
            nv_vertex(x*q,y*q,z*q,q);
        }
    }
    return true;
}
