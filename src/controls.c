#include "host.h"

// First eleven rows are the existing profile and SDK 1 bit order.
const fw_binding_t controls[KEY_COUNT] = {
    {.name = "action", .label = "Action", .key = FW_KEY_SPACE},
    {.name = "left", .label = "Left", .key = FW_KEY_A},
    {.name = "right", .label = "Right", .key = FW_KEY_D},
    {.name = "boost", .label = "Boost", .key = FW_KEY_W},
    {.name = "guard", .label = "Shield", .key = FW_KEY_S},
    {.name = "throw", .label = "Throw", .key = FW_KEY_F},
    {.name = "recall", .label = "Recall", .key = FW_KEY_R},
    {.name = "aim_left", .label = "Aim left", .key = FW_KEY_LEFT},
    {.name = "aim_right", .label = "Aim right", .key = FW_KEY_RIGHT},
    {.name = "aim_up", .label = "Aim up", .key = FW_KEY_UP},
    {.name = "aim_down", .label = "Aim down", .key = FW_KEY_DOWN},
    [KEY_BOOST_EXTRA] = {.name = "sprint", .label = "Sprint", .key = SDL_SCANCODE_LSHIFT},
    [KEY_GUARD_EXTRA] = {.name = "block",
                         .label = "Block",
                         .key = FW_KEY_C,
                         .alternate = SDL_SCANCODE_LCTRL},
    [KEY_PRIMARY] = {.name = "primary", .label = "Primary", .key = FW_MOUSE_LEFT},
    [KEY_RECALL] = {.name = "secondary", .label = "Secondary", .key = FW_MOUSE_RIGHT},
    [KEY_GUARD_MOUSE] = {.name = "middle", .label = "Middle", .key = FW_MOUSE_MIDDLE},
    [KEY_BACK] = {.name = "back", .label = "Back", .key = FW_KEY_ESCAPE},
};

// Apply a complete profile as one draft, so a swap never conflicts with the old key.
// Explicit profile choices take precedence over the optional driving shortcuts.
bool apply_keys(App *a, const int *keys) {
    fw_action_map_t *map = a->bindings;
    fw_bindings_begin_edit(map);
    for (int i = 0; i <= KEY_GUARD_EXTRA; i++) {
        if (!fw_bindings_set(map, i, FW_BIND_PRIMARY, 0)) {
            goto invalid;
        }
    }
    if (!fw_bindings_set(map, KEY_GUARD_EXTRA, FW_BIND_ALTERNATE, 0)) {
        goto invalid;
    }
    for (int i = 0; i < LC_KEYS; i++) {
        if (keys[i] <= 0 || keys[i] >= SDL_SCANCODE_COUNT || keys[i] == FW_KEY_RETURN ||
            !fw_bindings_set(map, i, FW_BIND_PRIMARY, keys[i])) {
            goto invalid;
        }
    }
    for (int i = KEY_BOOST_EXTRA; i <= KEY_GUARD_EXTRA; i++) {
        fw_game_key_t extra[] = {controls[i].key, controls[i].alternate};
        for (int slot = 0; slot < 2; slot++) {
            bool taken = false;
            for (int j = 0; j < LC_KEYS; j++) {
                taken |= keys[j] == extra[slot];
            }
            if (!taken && extra[slot] && !fw_bindings_set(map, i, slot, extra[slot])) {
                goto invalid;
            }
        }
    }
    if (fw_bindings_apply(map)) {
        return true;
    }
invalid:
    fw_bindings_cancel(map);
    return false;
}
// Manifests can embed binding names in their instructions. Keep unknown
// fields literal so old and newly installed packages remain readable.
static const char *binding_hint(const App *a, int key) {
    const char *hint = fw_bindings_hint(a->bindings, key);
    return hint && *hint ? hint : controls[key].label;
}

bool control_prompt(const App *a, const char *src, char *out, size_t capacity) {
    if (!capacity) {
        return false;
    }
    bool resolved = false;
    size_t used = 0;
    while (*src && used + 1 < capacity) {
        const char *end = *src == '{' ? strchr(src + 1, '}') : NULL;
        int k = 0;
        if (end) {
            size_t n = (size_t)(end - src - 1);
            for (; k < KEY_COUNT; k++) {
                const char *name = controls[k].name;
                if (name && strlen(name) == n && !strncmp(src + 1, name, n)) {
                    break;
                }
            }
        }
        if (!end || k == KEY_COUNT) {
            out[used++] = *src++;
            continue;
        }
        const char *key = binding_hint(a, k);
        size_t len = strlen(key);
        if (len >= capacity - used) {
            break;
        }
        memcpy(out + used, key, len);
        used += len;
        src = end + 1;
        resolved = true;
    }
    out[used] = 0;
    return resolved;
}

static unsigned logical(int action, InputMap map) {
    if (action >= 0 && action < LC_KEYS) {
        return 1u << action;
    }
    switch (action) {
    case KEY_PRIMARY:
        return map.primary;
    case KEY_RECALL:
        return map.secondary;
    case KEY_BOOST_EXTRA:
        return map.shift;
    case KEY_GUARD_EXTRA:
        return map.block;
    case KEY_GUARD_MOUSE:
        return map.middle;
    default:
        return 0;
    }
}
const char *action_hint(App *a, unsigned actions) {
    Item *game = current(a);
    InputMap map = game ? game->input : (InputMap){0};
    for (int k = 0; k < KEY_BACK; ++k) {
        const fw_binding_t *binding = fw_bindings_get(a->bindings, k, false);
        if ((actions & logical(k, map)) && binding && (binding->key || binding->alternate)) {
            return binding_hint(a, k);
        }
    }
    return "";
}
void gameplay_input(fw_game_t *g, const fw_game_event_t *e) {
    App *a = g->state;
    Item *game = current(a);
    if (!game || !game->game) {
        return;
    }
    InputMap map = game->input;
    LcRound *r = &a->round;
    if (map.look == LOOK_DRAG && e->button == 3 &&
        (e->type == FW_GAME_POINTER_DOWN || e->type == FW_GAME_POINTER_UP)) {
        a->orbitDrag = e->type == FW_GAME_POINTER_DOWN;
        return;
    }
    if (e->type == FW_GAME_POINTER_MOVE) {
        if (map.look == LOOK_FREE || map.look == LOOK_DELTA || (map.look == LOOK_DRAG && a->orbitDrag)) {
            r->aimX += e->dx * .005f;
            r->aimY -= e->dy * .005f;
            if (map.look != LOOK_DELTA) {
                r->aimY = lc_clamp(r->aimY, -1.48f, 1.48f);
            }
        }
        return;
    }
    unsigned bit = logical(e->action, map);
    const LcScene *s = &a->scene;
    if (e->action == KEY_PRIMARY && e->type == FW_GAME_POINTER_DOWN && s->clickRadius > 0 &&
        !a->round.practice) {
        fw_view_t view = fw_game_play_view(g, fw_game_alpha(g));
        fw_pick_ray_t ray = fw_view_screen_ray(&view, e->x, e->y);
        if (fabsf(ray.direction.y) < .0001f) {
            return;
        }
        float t = (s->clickCenter.y - ray.origin.y) / ray.direction.y;
        fw_vec3_t p = fw_add(ray.origin, fw_scale(ray.direction, t));
        if (t < 0 || t > ray.range ||
            hypotf(p.x - s->clickCenter.x, p.z - s->clickCenter.z) > s->clickRadius) {
            return;
        }
    }
    if (game->skinHits && e->type == FW_GAME_POINTER_DOWN && e->action == KEY_PRIMARY &&
        (!in_playground(a) || !a->lab.laser)) {
        fw_view_t view = fw_game_play_view(g, fw_game_alpha(g));
        character_pick(a, fw_view_screen_ray(&view, e->x, e->y), false);
    }
    if (!bit) {
        return;
    }
    if (fw_game_event_pressed(e)) {
        r->pressed |= bit & ~r->held;
        r->held |= bit;
    } else if ((e->type == FW_GAME_KEY_UP || e->type == FW_GAME_POINTER_UP) && (r->held & bit)) {
        // A second physical action can still be holding the same game button.
        for (int i = 0; i < KEY_BACK; i++) {
            if (logical(i, map) == bit && fw_game_action_down(g, i)) {
                return;
            }
        }
        r->released |= bit;
        r->held &= ~bit;
    }
}
