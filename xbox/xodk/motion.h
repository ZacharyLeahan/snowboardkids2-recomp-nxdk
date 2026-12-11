/* Match RSP vertices across consecutive game frames. The same mesh may be
 * submitted more than once, so ambiguous addresses do not supply motion. */
enum { MOTION_SLOTS = 16384 };
struct projected_vertex { int x, y, z, w; };
struct motion_history {
    unsigned address, epoch;
    struct projected_vertex pos;
    bool ambiguous;
};
struct motion_offset { struct projected_vertex pos; int dx, dy; float dz, dw; unsigned epoch; };
static struct motion_history history[2][MOTION_SLOTS];
static struct motion_offset offsets[MOTION_SLOTS];
static unsigned motion_epoch = 1, midpoint_vertices;

static unsigned screen_slot(struct projected_vertex v) {
    return (((unsigned)(v.x >> 12)*2654435761u ^ (unsigned)(v.y >> 12)*2246822519u ^
             (unsigned)v.w*3266489917u) >> 18);
}

void gpu_track_vertex(unsigned address, int x, int y, int z, int w) {
    if (w <= 0) return;
    struct projected_vertex pos = {x,y,z,w};
    unsigned slot = ((address >> 4)*2654435761u) >> 18;
    struct motion_history *now = &history[motion_epoch & 1][slot];
    struct motion_history *last = &history[(motion_epoch & 1)^1][slot];
    if (now->epoch == motion_epoch && (now->address != address || memcmp(&pos,&now->pos,sizeof(pos))))
        now->ambiguous = true;
    else if (now->epoch != motion_epoch)
        *now = (struct motion_history){address,motion_epoch,pos,false};
    struct motion_offset *offset = &offsets[screen_slot(pos)];
    *offset = (struct motion_offset){.pos=pos,.epoch=motion_epoch};
    if (motion_epoch == 1 || last->epoch != motion_epoch-1 || last->address != address ||
        last->ambiguous || now->ambiguous) return;
    int64_t dx = (int64_t)last->pos.x-x, dy = (int64_t)last->pos.y-y;
    if (llabs(dx) > (24<<16) || llabs(dy) > (24<<16) ||
        llabs((int64_t)last->pos.w-w) > w/3) return;
    offset->dx = dx; offset->dy = dy;
    offset->dz = ((int64_t)last->pos.z - z) / 131072.f;
}

static void midpoint_offset(const BridgeVertex *v, float *dx, float *dy, float *dz, float *dw) {
    struct projected_vertex pos = {v->scr_x,v->scr_y,v->scr_z,v->cw};
    const struct motion_offset *offset = &offsets[screen_slot(pos)];
    *dx = *dy = *dz = *dw = 0;
    if (offset->epoch == motion_epoch && !memcmp(&pos,&offset->pos,sizeof(pos))) {
        *dx = offset->dx / 131072.f;
        *dy = offset->dy / 131072.f;
        *dz = offset->dz;
        *dw = offset->dw;
    }
}

void gpu_set_pose(int x,int y,int z,int w,int old_x,int old_y,int old_z,int old_w) {
    int64_t dx=(int64_t)old_x-x, dy=(int64_t)old_y-y;
    if (llabs(dx)>(128<<16) || llabs(dy)>(128<<16) ||
        old_w<w/3 || old_w>(int64_t)w*3) return;
    struct projected_vertex pos={x,y,z,w};
    offsets[screen_slot(pos)]=(struct motion_offset){
        .pos=pos,.dx=(int)dx,.dy=(int)dy,.dz=((int64_t)old_z-z)/131072.f,
        .dw=((int64_t)old_w-w)/131072.f,.epoch=motion_epoch
    };
}
