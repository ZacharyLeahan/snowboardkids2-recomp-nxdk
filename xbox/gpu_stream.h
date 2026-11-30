/* Submit adjacent primitives sharing RDP state as one NV2A vertex array. */
struct nv_stream_vertex {
    float position[4], uv[2];
    uint8_t rgba[4];
};
enum { NV_STREAM_SIZE = 8192 };
static struct nv_stream_vertex *nv_stream;
static struct nv_stream_vertex nv_current, nv_quad[4];
static unsigned nv_first, nv_count, nv_quad_count;
static GLenum nv_mode;
static bool nv_state_valid;

#ifdef XODK
static float nv_mid_xy[NV_STREAM_SIZE][4];
static void record_draw(unsigned first, unsigned count);
#endif

static int nv_stream_init(void) {
#ifdef XODK
    nv_stream = malloc(sizeof(*nv_stream) * NV_STREAM_SIZE);
#else
    nv_stream = pbgl_alloc(sizeof(*nv_stream) * NV_STREAM_SIZE);
#endif
    if (!nv_stream) return 0;
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnableClientState(GL_COLOR_ARRAY);
    glVertexPointer(4, GL_FLOAT, sizeof(*nv_stream), nv_stream->position);
    glTexCoordPointer(2, GL_FLOAT, sizeof(*nv_stream), nv_stream->uv);
    glColorPointer(4, GL_UNSIGNED_BYTE, sizeof(*nv_stream), nv_stream->rgba);
    return 1;
}
static void nv_flush(void) {
    if (nv_count == nv_first) return;
#ifndef XODK
    __asm__ volatile("sfence" ::: "memory");
    /* Adjacent CPU-written batches can share a GPU vertex-cache line. */
    uint32_t *p = pb_begin();
    p = pb_push1(p, NV097_BREAK_VERTEX_BUFFER_CACHE, 0);
    pb_end(p);
#endif
#ifdef XODK
    record_draw(nv_first,nv_count-nv_first);
    glVertexPointer(4, GL_FLOAT, 0, nv_mid_xy);
#endif
    glDrawArrays(GL_TRIANGLES,nv_first,nv_count-nv_first);
    nv_first = nv_count;
}
static void nv_begin(GLenum mode) {
    if (nv_count + 6 > NV_STREAM_SIZE) {
        nv_flush();
#ifndef XODK
        glFinish();
#endif
        nv_first = nv_count = 0;
    }
    nv_mode = mode;
    nv_quad_count = 0;
}
static void nv_rgba(unsigned r, unsigned g, unsigned b, unsigned a) {
    nv_current.rgba[0]=r; nv_current.rgba[1]=g; nv_current.rgba[2]=b; nv_current.rgba[3]=a;
}
static float nv_clamp(float n) { return n < 0 ? 0 : n > 255 ? 255 : n; }
static void nv_uv(float s, float t) { nv_current.uv[0]=s; nv_current.uv[1]=t; }
static void nv_vertex(float x, float y, float z, float w) {
    nv_current.position[0]=x; nv_current.position[1]=y;
    nv_current.position[2]=z; nv_current.position[3]=w;
#ifdef XODK
    unsigned first = nv_count;
#endif
    if (nv_mode == GL_TRIANGLES) {
        nv_stream[nv_count++] = nv_current;
    } else {
        nv_quad[nv_quad_count++] = nv_current;
        if (nv_quad_count == 4) {
            static const uint8_t indices[6] = {0,1,2,0,2,3};
            for (unsigned i = 0; i < 6; ++i)
                nv_stream[nv_count++] = nv_quad[indices[i]];
        }
    }
#ifdef XODK
    for (unsigned i = first; i < nv_count; ++i)
        memcpy(nv_mid_xy[i],nv_stream[i].position,sizeof(nv_mid_xy[i]));
#endif
}
