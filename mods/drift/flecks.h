/* Small CI4 billboards, drawn by the same world-space renderer as the snow spray. */
enum { FLECK_COUNT = 24 };
typedef struct {
    Vec3i position, velocity;
    u8 life, duration, color, flame, mirrored, size;
} Fleck;
static Fleck flecks[FLECK_COUNT];
static unsigned nextFleck;
static unsigned fleckSeed = 91;

static unsigned scatter(void) {
    fleckSeed = fleckSeed * 1664525u + 1013904223u;
    return fleckSeed >> 16;
}

static void emitFleck(Player *p, int side, int color, int flame) {
    Fleck *f = &flecks[nextFleck++ % FLECK_COUNT];
    int spread = flame ? (int)(scatter() % 7) - 3 : side * (5 + (int)(scatter() % 5));
    int rightX = p->headingTransform.m[0][0], rightZ = p->headingTransform.m[0][2];
    f->position.x = p->worldPos.x + rightX * spread * 8 - p->velocity.x / 2;
    f->position.y = p->worldPos.y + (3 << 16);
    f->position.z = p->worldPos.z + rightZ * spread * 8 - p->velocity.z / 2;
    int kick = side * (6 + (int)(scatter() % 24));
    f->velocity.x = p->velocity.x / 2 + rightX * kick;
    f->velocity.y = p->velocity.y / 3 + 0xc000 + (int)(scatter() * 3);
    f->velocity.z = p->velocity.z / 2 + rightZ * kick;
    f->life = f->duration = 5 + scatter() % 5;
    f->flame = flame;
    f->color = color;
    f->mirrored = side < 0;
    f->size = 2 + scatter() % 3;
}

static const u8 shapes[2][32] = {
    {0,0,0,1, 0,0,0x01,0x20, 0,0,0x12,0x10, 0,0x01,0x32,0,
     0,0x13,0x21,0, 0x01,0x32,0x10,0, 0x12,0x21,0,0, 0x11,0,0,0},
    {0,0x10,0x01,0, 0,0x21,0x02,0, 0x01,0x22,0x12,0x10, 0x12,0x22,0x22,0x10,
     0x12,0x23,0x32,0x21, 0x12,0x33,0x33,0x21, 0x01,0x23,0x32,0x10, 0,0x12,0x21,0}
};
static const u16 colors[][16] = {
    {0,0x6bdf,0xbdf7,0xffff}, {0,0x02db,0x269f,0xcfff},
    {0,0xcac1,0xfdc1,0xffad}, {0,0x9017,0xf0bd,0xff3f},
    {0,0xc903,0xfd41,0xffeb}
};

typedef struct {
    u8 textures[2][32];
    u16 palettes[5][16];
} FleckArt;

static void drawFlecks(int paused) {
    FleckArt *art = 0;
    for (int i = 0; i < FLECK_COUNT; i++) {
        Fleck *f = &flecks[i];
        if (!f->life) continue;
        if (!art) {
            art = graphicsAlloc(sizeof(*art));
            if (!art) return;
            memcpy(art->textures, shapes, sizeof(shapes));
            memcpy(art->palettes, colors, sizeof(colors));
        }
        BillboardSprite *sprite = graphicsAlloc(sizeof(*sprite));
        Vtx *quad = graphicsAlloc(4 * sizeof(Vtx));
        if (!sprite || !quad) return;
        int radius = f->flame ? 3 + f->life : f->size + f->life / 4;
        for (int j = 0; j < 4; j++) {
            int right = j == 1 || j == 2, bottom = j >= 2;
            quad[j].v.ob[0] = right ? radius : -radius;
            quad[j].v.ob[1] = bottom ? -radius : radius;
            quad[j].v.ob[2] = quad[j].v.flag = 0;
            quad[j].v.tc[0] = (right != f->mirrored) ? 240 : -16;
            quad[j].v.tc[1] = bottom ? 240 : -16;
            for (int k = 0; k < 4; k++) quad[j].v.cn[k] = 255;
        }
        sprite->vertices = quad;
        sprite->position = f->position;
        sprite->textureData = art->textures[f->flame];
        sprite->paletteData = art->palettes[f->color];
        sprite->textureWidth = sprite->textureHeight = 8;
        sprite->alpha = 255 * f->life / f->duration;
        enqueueAlphaBillboardSprite(0, sprite);
        if (!paused) {
            f->position.x += f->velocity.x;
            f->position.y += f->velocity.y;
            f->position.z += f->velocity.z;
            f->velocity.y -= 0x3800;
            f->life--;
        }
    }
}
