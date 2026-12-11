/* Keep completed geometry in GPU buffers. Each draw uses the original
 * material and moves its vertices to the sampled time on the NV2A. */
#include <xodk/graphics/gpu.h>
#include "launcher/session.h"

enum { race_picture_count = 4, units_per_blank = 256, race_delay = 5 * units_per_blank };

struct race_picture {
    GLuint buffers[2];
    unsigned time, draws, retired_count;
    struct replay_command commands[MAX_REPLAY_COMMANDS];
    GLuint retired[MAX_RETIRED_TEXTURES];
};

static struct {
    struct race_picture *pictures;
    float (*delta)[4];
    GLuint program;
    unsigned latest, count, last_tick, last_blank;
    const uint32_t *pending_scanout;
    bool active, published, guides;
} race_display;

extern bool graphics_in_player_race(void);
extern unsigned graphics_pose_tick(void);
extern bool init_clipped_vertex_history(void);
static void replay_draws(const struct replay_command *draws, unsigned count);

unsigned gpu_pose_epoch(void) {
    return race_display.active ? motion_epoch : 0;
}

static void init_reprojection(void) {
    FILE *marker = fopen("D:\\smooth60.on","rb");
    if (!marker && !xbox_from_launcher) return;
    if (marker) fclose(marker);
    static const char source[] =
        "!!ARBvp1.0\n"
        "PARAM mvp[4] = { state.matrix.mvp };\n"
        "TEMP p;\n"
        "MAD p, vertex.attrib[6], program.env[0].x, vertex.position;\n"
        "DP4 result.position.x, mvp[0], p;\n"
        "DP4 result.position.y, mvp[1], p;\n"
        "DP4 result.position.z, mvp[2], p;\n"
        "DP4 result.position.w, mvp[3], p;\n"
        "MOV result.color, vertex.color;\n"
        "MOV result.texcoord[0], vertex.texcoord[0];\nEND";
    glGenProgramsARB(1,&race_display.program);
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB,race_display.program);
    glProgramStringARB(GL_VERTEX_PROGRAM_ARB,GL_PROGRAM_FORMAT_ASCII_ARB,sizeof(source)-1,source);
    GLint error = -1;
    glGetIntegerv(GL_PROGRAM_ERROR_POSITION_ARB,&error);
    if (error<0) {
        race_display.pictures=calloc(race_picture_count,sizeof(struct race_picture));
        race_display.delta=malloc(MAX_REPLAY_VERTICES*sizeof(*race_display.delta));
        if (race_display.pictures && race_display.delta && init_clipped_vertex_history()) {
            marker=fopen("D:\\motiondebug.on","rb");
            if (marker) { race_display.guides=true; fclose(marker); }
            return;
        }
    }
    free(race_display.pictures);
    free(race_display.delta);
    race_display.pictures=NULL;
    race_display.delta=NULL;
    glDeleteProgramsARB(1,&race_display.program);
    race_display.program=0;
}

static void discard_race_pictures(void) {
    for (unsigned i=0; i<race_picture_count; ++i) {
        struct race_picture *pic=&race_display.pictures[i];
        if (pic->retired_count) glDeleteTextures(pic->retired_count,pic->retired);
        pic->retired_count=0;
    }
    race_display.count=0;
    race_display.pending_scanout=NULL;
}
static void draw_motion_guides(void) {
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_REGISTER_COMBINERS_NV);
    glColor4ub(255,210,36,255);
    glBegin(GL_LINES);
    float bar_center=nv_widescreen ? 299.f : 284.f;
    /* Bracket the lower HUD and give the moving ground its own reference. */
    for (unsigned x=8; x<=312; x+=16) {
        glVertex2f(x,222); glVertex2f(x,225);
    }
    for (unsigned y=176; y<=220; y+=4) {
        glVertex2f(15,y); glVertex2f(18,y);
        glVertex2f(237,y); glVertex2f(240,y);
    }
    for (unsigned y=60; y<=180; y+=30) {
        glVertex2f(bar_center-8,y); glVertex2f(bar_center-2,y);
        glVertex2f(bar_center+2,y); glVertex2f(bar_center+8,y);
    }
    for (unsigned y=60; y<=180; y+=40) for (unsigned x=40; x<=240; x+=50) {
        glVertex2f(x-2,y); glVertex2f(x+2,y);
        glVertex2f(x,y-2); glVertex2f(x,y+2);
    }
    glEnd();
    glColor4ub(255,255,255,255);
    glEnable(GL_REGISTER_COMBINERS_NV);
}

static unsigned previous_picture(unsigned slot) {
    return (slot+race_picture_count-1)%race_picture_count;
}

void gpu_refresh_race_picture(void) {
    if (!race_display.active || !race_display.count) return;
    unsigned blank=xodk_gpu_get_vertical_blank_count();
    unsigned gap=blank-race_display.last_blank;
    if (!gap || (gap<6 && race_display.pending_scanout &&
        xodk_gpu_get_front_buffer()!=race_display.pending_scanout)) return;
    race_display.last_blank=blank;
    nv_flush();

    unsigned target=blank*units_per_blank-race_delay;
    unsigned slot=race_display.latest;
    float phase=0.f;
    for (unsigned i=1; i<race_display.count; ++i) {
        unsigned newer=race_display.pictures[slot].time;
        if ((int32_t)(target-newer)>=0) break;
        unsigned prior=previous_picture(slot);
        unsigned older=race_display.pictures[prior].time;
        if ((int32_t)(target-older)>0 && newer!=older) {
            phase=2.f*(newer-target)/(newer-older);
            break;
        }
        slot=prior;
    }
    struct race_picture *pic=&race_display.pictures[slot];
    glBindProgramARB(GL_VERTEX_PROGRAM_ARB,race_display.program);
    glProgramEnvParameter4fARB(GL_VERTEX_PROGRAM_ARB,0,phase,0,0,0);
    glEnable(GL_VERTEX_PROGRAM_ARB);
    glBindBuffer(GL_ARRAY_BUFFER,pic->buffers[0]);
    glVertexPointer(4,GL_FLOAT,sizeof(*nv_stream),(void*)offsetof(struct nv_stream_vertex,position));
    glColorPointer(4,GL_UNSIGNED_BYTE,sizeof(*nv_stream),(void*)offsetof(struct nv_stream_vertex,rgba));
    glTexCoordPointer(2,GL_FLOAT,sizeof(*nv_stream),(void*)offsetof(struct nv_stream_vertex,uv));
    glBindBuffer(GL_ARRAY_BUFFER,pic->buffers[1]);
    glVertexAttribPointerARB(6,4,GL_FLOAT,GL_FALSE,0,0);
    glEnableVertexAttribArrayARB(6);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    glEnable(GL_SCISSOR_TEST);
    replay_draws(pic->commands,pic->draws);
    glDisableVertexAttribArrayARB(6);
    glDisable(GL_VERTEX_PROGRAM_ARB);
    if (race_display.guides) draw_motion_guides();
    race_display.pending_scanout=xodk_gpu_get_back_buffer();
    xodk_gl_swap_buffers();
    ++display_presents;
    nv_state_valid=false;
}

static void publish_race_picture(void) {
    if (race_display.published || overflow) return;
    unsigned slot=(race_display.latest+1)%race_picture_count;
    struct race_picture *pic=&race_display.pictures[slot];
    if (!pic->buffers[0]) glGenBuffers(2,pic->buffers);
    glBindBuffer(GL_ARRAY_BUFFER,pic->buffers[0]);
    glBufferData(GL_ARRAY_BUFFER,full_count*sizeof(*full_vertices),full_vertices,GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER,pic->buffers[1]);
    glBufferData(GL_ARRAY_BUFFER,full_count*sizeof(*race_display.delta),race_display.delta,GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER,0);
    memcpy(pic->commands,commands,command_count*sizeof(*commands));
    pic->draws=command_count;

    /* An evicted texture can still belong to a buffered picture. Its name
     * may be released once that whole generation leaves the display queue. */
    if (pic->retired_count) glDeleteTextures(pic->retired_count,pic->retired);
    memcpy(pic->retired,retired,retired_count*sizeof(*retired));
    pic->retired_count=retired_count;
    retired_count=0;

    unsigned observed=xodk_gpu_get_vertical_blank_count()*units_per_blank;
    unsigned tick=graphics_pose_tick();
    unsigned elapsed=(tick-race_display.last_tick)&65535;
    pic->time=observed;
    if (race_display.count && elapsed<=8) {
        unsigned ideal=race_display.pictures[race_display.latest].time+elapsed*(2*units_per_blank);
        int32_t residual=(int32_t)(observed-ideal);
        if (residual>=-8*units_per_blank && residual<=8*units_per_blank)
            pic->time=ideal+residual/8;
    }
    race_display.last_tick=tick;
    race_display.latest=slot;
    if (race_display.count<race_picture_count) ++race_display.count;
    race_display.published=true;
    gpu_refresh_race_picture();
}

static void select_race_target(void) {
    bool active=race_display.program && graphics_in_player_race();
    if (race_display.active && !active) discard_race_pictures();
    race_display.active=active;
    race_display.published=false;
}
