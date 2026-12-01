/* Geometry is read from the current course after the race loader parses it. */
typedef struct {
    float x, z;
} MapPoint;
static Position overviewEye;
static float floorHeight, spectatorFar;
static int showOverview, overviewAvailable, aboveOverviewHeight;
static int floorValid, lastX, lastZ;

static float cross(MapPoint a, MapPoint b, MapPoint p) {
    return (b.x - a.x) * (p.z - a.z) - (b.z - a.z) * (p.x - a.x);
}
static MapPoint xz(Vertex v) {
    return (MapPoint) { v.x, v.z };
}
static void extendProjection(Viewport* camera) {
    /* Replace only the depth coefficients of the N64 16.16 perspective matrix.
     * The original horizontal/vertical projection and Windows aspect correction survive. */
    const float near = 20.0f, far = spectatorFar;
    s32 zz = (s32) (65536.0f * (near + far) / (near - far));
    s32 wz = (s32) (65536.0f * 2.0f * near * far / (near - far));
    camera->projection.integral[10] = zz >> 16;
    camera->projection.fraction[10] = zz;
    camera->projection.integral[14] = wz >> 16;
    camera->projection.fraction[14] = wz;
    camera->norm = (u16) (131072.0f / (near + far));
}
static void prepareCourse(Track* t) {
    float highX = -32769, highZ = -32769, highY = -32769, lowY = 32768;
    float lowX = 32768, lowZ = 32768;
    spectatorFar = 28000.0f;
    floorValid = showOverview = aboveOverviewHeight = overviewAvailable = 0;
    if (!t->count || !t->sectors)
        return;
    for (int i = 0; i < t->count; i++) {
        Sector* s = &t->sectors[i];
        for (int j = 0; j < s->count; j++)
            for (int k = 0; k < 3; k++) {
                Vertex v = t->vertices[t->faces[s->first + j].v[k]];
                if (v.x < lowX)
                    lowX = v.x;
                if (v.x > highX)
                    highX = v.x;
                if (v.z < lowZ)
                    lowZ = v.z;
                if (v.z > highZ)
                    highZ = v.z;
                if (v.y < lowY)
                    lowY = v.y;
                if (v.y > highY)
                    highY = v.y;
            }
    }
    if (highX < lowX)
        return;
    overviewAvailable = 1;
    /* Fit the course under a 70-degree vertical field of view, with HUD margins. */
    float fitZ = (highZ - lowZ) * 0.98f, fitX = (highX - lowX) * 0.80f;
    float height = highY + (fitZ > fitX ? fitZ : fitX) + 200.0f;
    overviewEye.x = (s32) ((lowX + highX) * 32768.0f);
    overviewEye.z = (s32) (((lowZ + highZ) * 0.5f - (highZ - lowZ) * 0.12f) * 65536.0f);
    if (height - lowY + 2048.0f > spectatorFar)
        spectatorFar = height - lowY + 2048.0f;
    overviewEye.y = (s32) ((height > 32760 ? 32760 : height) * 65536.0f);
}
static void useCourseOverview(Viewport* camera) {
    Position target = overviewEye;
    target.y -= 0x400000;
    computeLookAtMatrix(&overviewEye, &target, &camera->view);
}
static void constrainEye(Track* t, Position* pos) {
    if (!t->count || !t->sectors)
        return;
    if (!floorValid || pos->x != lastX || pos->z != lastZ) {
        MapPoint p = { pos->x / 65536.0f, pos->z / 65536.0f };
        float nearest = 1e20f, height = -32768.0f;
        for (int i = 0; i < t->count; i++) {
            Sector* s = &t->sectors[i];
            for (int j = 0; j < s->count; j++) {
                Face* f = &t->faces[s->first + j];
                Vertex* v = t->vertices;
                Vertex a = v[f->v[0]], b = v[f->v[1]], c = v[f->v[2]];
                float area = cross(xz(a), xz(b), xz(c));
                if (area == 0)
                    continue;
                float u = cross(xz(b), xz(c), p) / area, w = cross(xz(c), xz(a), p) / area;
                if (u >= 0 && w >= 0 && u + w <= 1) {
                    float y = c.y + u * (a.y - c.y) + w * (b.y - c.y);
                    if (nearest > 0 || y > height)
                        height = y;
                    nearest = 0;
                } else if (nearest > 0) {
                    /* At an open edge continue the floor at the nearest point
                     * on the road, so descending off-course cannot expose its underside. */
                    for (int k = 0; k < 3; k++) {
                        Vertex start = v[f->v[k]], end = v[f->v[(k + 1) % 3]];
                        float dx = end.x - start.x, dz = end.z - start.z, len = dx * dx + dz * dz;
                        float ex = p.x - start.x, ez = p.z - start.z;
                        float q = len ? (ex * dx + ez * dz) / len : 0;
                        q = q < 0 ? 0 : q > 1 ? 1 : q;
                        ex -= q * dx;
                        ez -= q * dz;
                        float d = ex * ex + ez * ez, y = start.y + q * (end.y - start.y);
                        if (d < nearest || (d == nearest && y > height)) {
                            nearest = d;
                            height = y;
                        }
                    }
                }
            }
        }
        if (nearest == 1e20f)
            return;
        lastX = pos->x;
        lastZ = pos->z;
        floorHeight = height;
        floorValid = 1;
    }
    float floor = floorHeight + 48.0f;
    if (floor > 32760)
        floor = 32760;
    if (pos->y / 65536.0f < floor)
        pos->y = (s32) (floor * 65536.0f);
}
