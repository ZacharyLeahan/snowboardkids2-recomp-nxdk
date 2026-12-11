/* Included in the RSP frontend after vertex projection. Clip-space endpoints
 * can be behind the eye. Preserve them until the clipper creates a visible
 * intersection, then project the same point of the previous model edge. */
#include <stdlib.h>
#include <string.h>

enum { pose_slots = 16384, pose_probes = 6 };
struct clip_pose { int p[4]; };
struct vertex_occurrence {
    unsigned address, epoch;
    struct clip_pose pose;
    int screen[3];
};
struct clipped_edge_pose { struct clip_pose pose, previous; unsigned epoch; };

static struct vertex_occurrence (*vertex_history)[pose_slots];
static struct clipped_edge_pose *edge_history;

bool init_clipped_vertex_history(void) {
    vertex_history=calloc(2,sizeof(*vertex_history));
    edge_history=calloc(pose_slots,sizeof(*edge_history));
    if (vertex_history && edge_history) return true;
    free(vertex_history);
    free(edge_history);
    vertex_history=NULL;
    edge_history=NULL;
    return false;
}

static unsigned clip_slot(struct clip_pose v) {
    return (((unsigned)v.p[0]*2654435761u) ^ ((unsigned)v.p[1]*2246822519u) ^
            ((unsigned)v.p[3]*3266489917u))>>18;
}

static struct clip_pose vertex_pose(const GSPVertex *v) {
    return (struct clip_pose){{v->cx,v->cy,v->cz,v->cw}};
}

static void save_previous_pose(const GSPState *s, const GSPVertex *v, struct clip_pose previous,
                               const int *screen, unsigned epoch) {
    struct clip_pose current=vertex_pose(v);
    edge_history[clip_slot(current)]=(struct clipped_edge_pose){current,previous,epoch};
    if (v->cw<=0 || previous.p[3]<=0) return;
    int projected[3];
    if (!screen) {
        float inv_w=1.f/previous.p[3];
        float x=s->viewport.vtrans_x+previous.p[0]*inv_w*s->viewport.vscale_x;
        float y=s->viewport.vtrans_y-previous.p[1]*inv_w*s->viewport.vscale_y;
        float z=s->viewport.vtrans_z+previous.p[2]*inv_w*s->viewport.vscale_z;
        if (__builtin_fabsf(x)>2.e9f || __builtin_fabsf(y)>2.e9f || __builtin_fabsf(z)>2.e9f) return;
        projected[0]=(int)x; projected[1]=(int)y; projected[2]=(int)z;
        screen=projected;
    }
    gpu_set_pose(v->scr_x,v->scr_y,v->scr_z,v->cw,screen[0],screen[1],screen[2],previous.p[3]);
}

static void match_model_vertex(const GSPState *s, unsigned address, const GSPVertex *v) {
    unsigned epoch=gpu_pose_epoch();
    unsigned base=((address>>4)*2654435761u)>>18;
    struct clip_pose current=vertex_pose(v);
    const struct vertex_occurrence *found=NULL;
    float best=1.e30f;
    /* Repeated meshes share an address. Prefer the nearest prior occurrence
     * in clip space, and allow distinct instances in the same bucket. */
    for (unsigned n=0; n<pose_probes; ++n) {
        unsigned index=(base+n)&(pose_slots-1);
        const struct vertex_occurrence *prev=&vertex_history[(epoch-1)&1][index];
        if (prev->epoch!=epoch-1) break;
        if (prev->address!=address) continue;
        float distance=0.f;
        for (unsigned k=0; k<4; ++k) {
            float diff=(float)current.p[k]-(float)prev->pose.p[k];
            distance+=diff*diff;
        }
        if (distance<best) { found=prev; best=distance; }
    }
    if (found) save_previous_pose(s,v,found->pose,found->screen,epoch);
    for (unsigned n=0; n<pose_probes; ++n) {
        unsigned index=(base+n)&(pose_slots-1);
        struct vertex_occurrence *cell=&vertex_history[epoch&1][index];
        if (cell->epoch!=epoch) {
            *cell=(struct vertex_occurrence){address,epoch,current,{v->scr_x,v->scr_y,v->scr_z}};
            break;
        }
        if (cell->address==address && !memcmp(&cell->pose,&current,sizeof(current))) break;
    }
}

static void match_clipped_vertex(const GSPState *s,const int on[4],const int off[4],
                                 const GSPVertex *v,int fraction) {
    unsigned epoch=gpu_pose_epoch();
    if (!epoch) return;
    struct clip_pose a,b,previous;
    memcpy(a.p,on,sizeof(a)); memcpy(b.p,off,sizeof(b));
    const struct clipped_edge_pose *start=&edge_history[clip_slot(a)], *end=&edge_history[clip_slot(b)];
    if (start->epoch!=epoch || end->epoch!=epoch ||
        memcmp(&start->pose,&a,sizeof(a)) || memcmp(&end->pose,&b,sizeof(b))) return;
    float t=fraction/32767.f;
    for (unsigned k=0; k<4; ++k) {
        double value=(1.0-t)*start->previous.p[k]+(double)t*end->previous.p[k];
        previous.p[k]=(int)value;
    }
    save_previous_pose(s,v,previous,NULL,epoch);
}
