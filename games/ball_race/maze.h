// One sector is a tree of three columns. Its rotations give every player
// the same corners, dead ends and path length without duplicating the graph.
enum { COLUMNS = 3, MAX_CELLS = 45, EXIT = 2 };
static const float depth = 2.8f, thickness = .4f, ball_radius = .55f;
typedef struct {
    int rows, sectors, start;
    float inner, outer, angle;
    uint64_t links[MAX_CELLS];
    int next[MAX_CELLS];
    float distance[MAX_CELLS];
} Maze;

typedef struct {
    LcXZ a, b;
} Wall;
typedef struct {
    Maze maze;
    unsigned count;
    Wall wall[560];
    LcXZ spawn, goal;
} Course;

static float radius(const Maze *m, int id) { return m->inner + (id / COLUMNS + .5f) * depth; }
static LcXZ polar(float angle, float distance) {
    return (LcXZ){sinf(angle) * distance, -cosf(angle) * distance};
}
static LcXZ center(const Maze *m, int id) { return polar((id % COLUMNS) * m->angle, radius(m, id)); }
static bool open_edge(const Maze *m, int a, int b) { return (m->links[a] >> b) & 1u; }
static void link_cells(Maze *m, int a, int b) {
    m->links[a] |= UINT64_C(1) << b;
    m->links[b] |= UINT64_C(1) << a;
}
static void carve(Maze *m, int at, unsigned *seed) {
    unsigned order[4];
    lc_shuffle(seed, order, 4);
    for (int k = 0; k < 4; k++) {
        int step = (int[]){1, -1, COLUMNS, -COLUMNS}[order[k]], n = at + step;
        if (n < 0 || n >= m->rows * COLUMNS || (abs(step) == 1 && n / COLUMNS != at / COLUMNS) ||
            m->links[n]) {
            continue;
        }
        link_cells(m, at, n);
        carve(m, n, seed);
    }
}
static void solve(Maze *m, int at, int from, float cost) {
    m->next[at] = from;
    m->distance[at] = cost;
    for (int n = 0; n < m->rows * COLUMNS; ++n) {
        if (n != from && open_edge(m, at, n)) {
            solve(m, n, at, cost + (n / COLUMNS == at / COLUMNS ? radius(m, n) * m->angle : depth));
        }
    }
}
static float rate_maze(Maze *m, unsigned seed) {
    for (int attempt = 0;; ++attempt) {
        memset(m->links, 0, sizeof m->links);
        if (attempt == 128) {
            int prev = -1;
            for (int r = m->rows - 1; r >= 0; --r) {
                for (int x = 0; x < 2; x++) {
                    int id = r * COLUMNS + (x ^ (r & 1));
                    if (prev >= 0) {
                        link_cells(m, prev, id);
                    }
                    prev = id;
                }
                link_cells(m, r * COLUMNS + 1, r * COLUMNS + 2);
            }
        } else {
            carve(m, m->start, &seed);
        }
        int ends = 0;
        for (int i = 0; i < m->rows * COLUMNS; ++i) {
            uint64_t bits = m->links[i];
            if (i != EXIT && i != m->start && !(bits & (bits - 1))) {
                ++ends;
            }
        }
        if (ends < 3) {
            continue;
        }
        solve(m, EXIT, -1, radius(m, EXIT));
        int prev = 0, bends = 0, steps = 1;
        for (int i = m->start; i != EXIT; i = m->next[i]) {
            int delta = m->next[i] - i;
            bends += prev && prev != delta;
            prev = delta;
            ++steps;
        }
        if (steps >= 2 * m->rows) {
            return m->distance[m->start] / 3.5f + .35f * bends;
        }
    }
}
static void wall(Course *c, LcXZ a, LcXZ b) {
    if (c->count < sizeof c->wall / sizeof c->wall[0]) {
        c->wall[c->count++] = (Wall){a, b};
    }
}
static void arc(Course *c, float angle, float r) {
    float width = c->maze.angle;
    int segments = (int)ceilf(r * width / .7f);
    LcXZ last = polar(angle, r);
    for (int i = 1; i <= segments; ++i) {
        LcXZ p = polar(angle + i * width / segments, r);
        wall(c, last, p);
        last = p;
    }
}
static void labyrinth(Course *c, unsigned players, unsigned seed) {
    int sectors = players * ((6 + players - 1) / players);
    float best = 1e6f;
    for (int rows = 7; rows <= 15; rows += 2) {
        for (int i = 0; i < 16; ++i) {
            float width = 2 * LC_PI / (sectors * COLUMNS);
            Maze m = {.rows = rows,
                      .sectors = sectors,
                      .start = (rows - 1) * COLUMNS,
                      .angle = width,
                      .inner = 2.2f / width};
            m.outer = m.inner + rows * depth;
            float error = fabsf(rate_maze(&m, seed * 7919u + i * 104729u + rows) - 42);
            if (error < best) {
                c->maze = m;
                best = error;
            }
        }
    }
    const Maze *m = &c->maze;
    c->spawn = center(m, m->start);
    for (int id = 0; id < m->rows * COLUMNS; ++id) {
        float angle = (id % COLUMNS - .5f) * m->angle, r = m->inner + depth * (id / COLUMNS);
        if (id % COLUMNS == 0 || !open_edge(m, id, id - 1)) {
            wall(c, polar(angle, r), polar(angle, r + depth));
        }
        if (id < COLUMNS ? id != EXIT : !open_edge(m, id, id - COLUMNS)) {
            arc(c, angle, r);
        }
        if (id >= m->start) {
            arc(c, angle, m->outer);
        }
    }
}
static void practice(Course *c) {
    c->spawn = (LcXZ){-4.5f, 3};
    c->goal = (LcXZ){4.5f, -3};
    for (int side = -1; side <= 1; side += 2) {
        wall(c, (LcXZ){-6, 4.5f * side}, (LcXZ){6, 4.5f * side});
        wall(c, (LcXZ){6 * side, -4.5f}, (LcXZ){6 * side, 4.5f});
    }
    // Four by three practice maze. The spur through 6 and 10 is a dead end.
    const int next[] = {4, 2, 3, 7, 8, 1, 10, 11, 9, 5, -1, -1};
    for (int i = 0; i < 12; i++) {
        int x = i % 4, z = i / 4;
        if (x < 3 && next[i] != i + 1 && next[i + 1] != i && i != 5) {
            wall(c, (LcXZ){(x - 1) * 3, (1.5f - z) * 3}, (LcXZ){(x - 1) * 3, (.5f - z) * 3});
        }
        if (z < 2 && next[i] != i + 4 && next[i + 4] != i) {
            wall(c, (LcXZ){(x - 1.5f) * 3, (.5f - z) * 3}, (LcXZ){(x - .5f) * 3, (.5f - z) * 3});
        }
    }
}
static int cell_at(const Maze *m, float r, float angle) {
    int row = (int)lc_clamp(floorf((r - m->inner) / depth), 0, m->rows - 1);
    int col = (int)floorf(angle / m->angle + .5f);
    return row * COLUMNS + ((col % COLUMNS) + COLUMNS) % COLUMNS;
}
static float remaining(const Maze *m, LcXZ p) {
    float r = lc_length(p);
    if (r < m->inner) {
        return r;
    }
    float a = atan2f(p.x, -p.z);
    int cell = cell_at(m, r, a), n = m->next[cell];
    float delta = n >= 0 && n / COLUMNS == cell / COLUMNS
                      ? (a - roundf(a / m->angle) * m->angle) * radius(m, cell)
                      : r - radius(m, cell);
    return m->distance[cell] + (n > cell ? -delta : delta);
}
