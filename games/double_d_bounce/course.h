enum { SPRINGS = 24 };
typedef struct {
    int id;
    float x, y, width, depth, offset, speed, hx, hy;
    unsigned shade;
    bool heart;
    LcXZ flex, swing;
} Spring;

static uint32_t mix(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}
static float unit(uint32_t bits) { return (float)(bits & 1023) / 1023; }
static Spring generate(unsigned seed, int id) {
    int pair = (int)floorf(id * .5f);
    unsigned h = mix(seed + (unsigned)pair * 747796405u), heart = mix(seed ^ (unsigned)id * 2891336453u);
    float width = 2.3f + 1.3f * unit(h);
    return (Spring){.id = id,
                    .x = pair * 9.4f + (id - pair * 2) * (width + .65f),
                    .y = -2 + 1.6f * unit(h >> 10),
                    .width = width,
                    .depth = .45f + 1.25f * unit(mix(h ^ 0x9e3779b9u)),
                    .shade = (h >> 20) % 9,
                    .heart = heart % 2,
                    .hx = (unit(heart >> 3) - .5f) * width * .85f,
                    .hy = 1.2f + 1.9f * unit(heart >> 13)};
}
static void refresh(Spring *springs, unsigned seed, float distance) {
    int first = 2 * ((int)floorf((distance - 19) / 9.4f) - 1);
    for (int id = first; id < first + SPRINGS; id++) {
        Spring *p = springs + (id % SPRINGS + SPRINGS) % SPRINGS;
        if (!p->width || p->id != id) {
            *p = generate(seed, id);
        }
    }
}
static void spring_step(Spring *p, float dt) {
    p->speed -= (95 * p->offset + 9 * p->speed) * dt;
    p->offset = lc_clamp(p->offset + p->speed * dt, -.65f, .3f);
    p->swing.x -= (210 * p->flex.x + 7 * p->swing.x) * dt;
    p->swing.z -= (340 * p->flex.z + 7 * p->swing.z) * dt;
    p->flex = lc_limit(lc_add(p->flex, lc_mul(p->swing, dt)), .36f);
}
static void compress(Spring *p, float dy, float dx) {
    float push = fminf(7, -dy * .48f);
    p->swing = lc_limit(lc_add(p->swing, (LcXZ){lc_clamp(2 * dx / p->width, -1, 1) * push, -push}), 9);
    p->speed = fmaxf(-7, p->speed + .3f * dy);
}
static float launch(const Spring *p, bool boost) {
    float size = .8f * (p->depth - .45f) / 1.25f + .2f * (fminf(3.6f, p->width) - 2.3f) / 1.3f;
    float speed = boost ? 14 * (1 + .35f * size) : 10.2f * (1 + .22f * size);
    return .2f + (speed - .2f) * .8660254f;
}
