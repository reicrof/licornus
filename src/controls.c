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

static fw_game_key_t physical_key(unsigned key) {
    if (key >= 'A' && key <= 'Z') {
        return (fw_game_key_t)(SDL_SCANCODE_A + key - 'A');
    }
    if (key >= '1' && key <= '9') {
        return (fw_game_key_t)(SDL_SCANCODE_1 + key - '1');
    }
    if (key >= LC_KEY_F1 && key <= LC_KEY_F12) {
        return (fw_game_key_t)(SDL_SCANCODE_F1 + key - LC_KEY_F1);
    }
    switch (key) {
    case '[':
        return SDL_SCANCODE_LEFTBRACKET;
    case ']':
        return SDL_SCANCODE_RIGHTBRACKET;
    case LC_KEY_TAB:
        return FW_KEY_TAB;
    case '0':
        return SDL_SCANCODE_0;
    case LC_KEY_SPACE:
        return FW_KEY_SPACE;
    case LC_KEY_ENTER:
        return FW_KEY_RETURN;
    case LC_KEY_LEFT:
        return FW_KEY_LEFT;
    case LC_KEY_RIGHT:
        return FW_KEY_RIGHT;
    case LC_KEY_UP:
        return FW_KEY_UP;
    case LC_KEY_DOWN:
        return FW_KEY_DOWN;
    case LC_KEY_LEFT_SHIFT:
        return SDL_SCANCODE_LSHIFT;
    case LC_KEY_LEFT_CONTROL:
        return SDL_SCANCODE_LCTRL;
    case LC_KEY_LEFT_ALT:
        return SDL_SCANCODE_LALT;
    case LC_KEY_RIGHT_SHIFT:
        return SDL_SCANCODE_RSHIFT;
    case LC_KEY_RIGHT_CONTROL:
        return SDL_SCANCODE_RCTRL;
    case LC_KEY_RIGHT_ALT:
        return SDL_SCANCODE_RALT;
    case LC_KEY_MOUSE_LEFT:
        return FW_MOUSE_LEFT;
    case LC_KEY_MOUSE_RIGHT:
        return FW_MOUSE_RIGHT;
    case LC_KEY_MOUSE_MIDDLE:
        return FW_MOUSE_MIDDLE;
    default:
        return FW_KEY_NONE;
    }
}
static fw_game_key_t event_key(const fw_game_event_t *e) {
    if (e->type == FW_GAME_POINTER_DOWN || e->type == FW_GAME_POINTER_UP) {
        return e->button == 1   ? FW_MOUSE_LEFT
               : e->button == 3 ? FW_MOUSE_RIGHT
               : e->button == 2 ? FW_MOUSE_MIDDLE
                                : FW_KEY_NONE;
    }
    return e->type == FW_GAME_KEY_DOWN || e->type == FW_GAME_KEY_UP ? e->key : FW_KEY_NONE;
}
static void binding_text(const LcAction *action, char *out, size_t size) {
    if (!size) {
        return;
    }
    *out = 0;
    for (unsigned k = 0; k < LC_ACTION_KEYS; ++k) {
        if (!action->keys[k]) {
            continue;
        }
        unsigned portable = action->keys[k];
        fw_game_key_t key = physical_key(prep_key_variant(portable, 0));
        const char *name = portable == LC_KEY_SHIFT     ? "Shift"
                           : portable == LC_KEY_CONTROL ? "Ctrl"
                           : portable == LC_KEY_ALT     ? "Alt"
                           : key == FW_MOUSE_LEFT       ? "LMB"
                           : key == FW_MOUSE_RIGHT      ? "RMB"
                           : key == FW_MOUSE_MIDDLE     ? "MMB"
                                                        : SDL_GetScancodeName(key);
        size_t used = strlen(out);
        snprintf(out + used, size - used, "%s%s", used ? " / " : "", name);
    }
}
bool resolve_bindings(App *a, const LcPregameContext *context, LcBindings *out) {
    *out = (LcBindings){0};
    if (current(a)->game->bindings) {
        current(a)->game->bindings(context, out);
    }
    if (!prep_bindings_valid(out)) {
        report(a, NULL, "Game supplied invalid action bindings");
        return false;
    }
    if (current(a)->input.look == LOOK_DRAG) {
        for (unsigned k = 0; k < out->count; ++k) {
            for (unsigned j = 0; j < LC_ACTION_KEYS; ++j) {
                if (out->actions[k].keys[j] == LC_KEY_MOUSE_RIGHT) {
                    report(a, NULL, "Action '%s' uses RMB, reserved by drag-look", out->actions[k].id);
                    return false;
                }
            }
        }
    }
    return true;
}
bool controls_key(const App *a, unsigned key) {
    if (!a->gameBindings.count && a->bindings) {
        fw_game_key_t physical = physical_key(prep_key_variant(key, 0));
        for (unsigned k = 0; k < LC_KEYS; ++k) {
            const fw_binding_t *b = fw_bindings_get(a->bindings, k, false);
            if (b && physical && (b->key == physical || b->alternate == physical)) {
                return true;
            }
        }
    }
    for (unsigned k = 0; k < a->gameBindings.count; ++k) {
        for (unsigned j = 0; j < LC_ACTION_KEYS; ++j) {
            if (a->gameBindings.actions[k].keys[j] == key) {
                return true;
            }
        }
    }
    return false;
}
void controls_refresh(App *a) {
    bool practice = a->screen == HOW && !in_playground(a);
    bool ready = a->prep.practiceStarted && a->prep.loading.state == LC_LOAD_READY &&
                 a->prep.context.resources == LC_LOAD_READY && current(a) && current(a)->game &&
                 (current(a)->game->practice.mode != LC_CUSTOM_PRACTICE || a->prep.customPracticeActive);
    a->round.inputActive =
        !a->inputLost &&
        (a->screen == LIVE || (a->screen == HOW && ready && (a->prep.focused || in_playground(a))));
    float x = 0, y = 0, w = a->prep.sourceView.viewport.width, h = a->prep.sourceView.viewport.height;
    if (practice) {
        LcRect v = a->prep.viewport;
        x = a->xoff + v.x * a->scale;
        y = a->yoff + v.y * a->scale;
        w = v.w * a->scale;
        h = v.h * a->scale;
    }
    LcPointer *p = &a->round.pointer;
    p->inside = false;
    if (!a->pointerKnown || w <= 0 || h <= 0) {
        return;
    }
    p->x = (a->pointerX - x) / w;
    p->y = (a->pointerY - y) / h;
    p->inside = !a->inputLost && p->x >= 0 && p->x < 1 && p->y >= 0 && p->y < 1;
}
static unsigned logical(int action, InputMap map);
static void admit_binding(App *a, fw_game_key_t key, bool down, unsigned filter) {
    if (!key) {
        return;
    }
    unsigned count = a->gameBindings.count ? a->gameBindings.count : KEY_BACK;
    for (unsigned k = 0; k < count; ++k) {
        fw_game_key_t keys[2 * LC_ACTION_KEYS] = {0};
        if (a->gameBindings.count) {
            if (!(a->gameBindings.actions[k].bit & filter)) {
                continue;
            }
            for (unsigned j = 0; j < LC_ACTION_KEYS; ++j) {
                for (unsigned side = 0; side < 2; ++side) {
                    keys[2 * j + side] =
                        physical_key(prep_key_variant(a->gameBindings.actions[k].keys[j], side));
                }
            }
        } else {
            const fw_binding_t *binding = fw_bindings_get(a->bindings, k, false);
            if (binding) {
                keys[0] = binding->key;
                keys[1] = binding->alternate;
            }
        }
        for (unsigned j = 0; j < ARRAY(keys); ++j) {
            if (keys[j] == key) {
                if (down) {
                    a->admittedBindings[k] |= 1u << j;
                } else {
                    a->admittedBindings[k] &= ~(1u << j);
                }
            }
        }
    }
}
static unsigned admitted_actions(App *a) {
    unsigned held = 0;
    unsigned count = a->gameBindings.count ? a->gameBindings.count : KEY_BACK;
    InputMap map = current(a) ? current(a)->input : (InputMap){0};
    for (unsigned k = 0; k < count; ++k) {
        if (a->admittedBindings[k]) {
            held |= a->gameBindings.count ? a->gameBindings.actions[k].bit : logical(k, map);
        }
    }
    return held;
}
void controls_countdown(App *a, const fw_game_event_t *e) {
    if (a->gameBindings.count && a->gameBindings.startHeld && e->type == FW_GAME_KEY_DOWN &&
        a->prep.flow.phase == LC_PREP_COUNTDOWN && !e->repeat) {
        admit_binding(a, e->key, true, a->gameBindings.startHeld);
    }
}
void controls_begin_live(App *a) {
    controls_refresh(a);
    // Publish only holds that survived until Go. Never synthesize a press.
    if (a->round.inputActive) {
        a->round.held = admitted_actions(a) & a->gameBindings.startHeld;
    }
}
void controls_observe(App *a, const fw_game_event_t *e) {
    if (e->type == FW_GAME_FOCUS_LOST) {
        a->inputLost = true;
        controls_clear(a);
        return;
    }
    bool down = e->type == FW_GAME_KEY_DOWN || e->type == FW_GAME_POINTER_DOWN;
    if (down) {
        a->inputLost = false;
    }
    if (e->type == FW_GAME_POINTER_MOVE || e->type == FW_GAME_POINTER_DOWN ||
        e->type == FW_GAME_POINTER_UP || e->type == FW_GAME_POINTER_WHEEL) {
        a->pointerX = e->x;
        a->pointerY = e->y;
        a->pointerKnown = true;
    }
    controls_refresh(a);
    // Release admitted keys even if UI consumes the release. A captured DOWN
    // never enters this set; rewind and alternative keys use the same truth.
    if (e->type == FW_GAME_KEY_UP || e->type == FW_GAME_POINTER_UP) {
        admit_binding(a, event_key(e), false, ~0u);
        unsigned held = admitted_actions(a);
        a->round.released |= a->round.held & ~held;
        a->round.held &= held;
    }
}
void controls_consume(App *a) {
    a->round.pressed = a->round.released = 0;
    a->round.fallRequested = a->round.laser.hit = a->round.hit.valid = false;
    if (current(a) && current(a)->input.look == LOOK_DELTA) {
        a->round.aimX = a->round.aimY = 0;
    }
    a->round.pointer.dx = a->round.pointer.dy = a->round.pointer.wheel = 0;
}
void controls_clear(App *a) {
    controls_consume(a);
    a->round.held = 0;
    memset(a->admittedBindings, 0, sizeof a->admittedBindings);
    a->orbitDrag = false;
    controls_refresh(a);
}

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
            keys[i] == FW_KEY_BACKSPACE || !fw_bindings_set(map, i, FW_BIND_PRIMARY, keys[i])) {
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
        char custom[128];
        const char *resolvedKey = NULL;
        if (end) {
            size_t n = (size_t)(end - src - 1);
            for (unsigned j = 0; j < a->gameBindings.count; ++j) {
                const LcAction *action = &a->gameBindings.actions[j];
                if (strlen(action->id) == n && !strncmp(src + 1, action->id, n)) {
                    binding_text(action, custom, sizeof custom);
                    resolvedKey = custom;
                    break;
                }
            }
        }
        int k = KEY_COUNT;
        if (end && !a->gameBindings.count) {
            size_t n = (size_t)(end - src - 1);
            for (k = 0; k < KEY_COUNT; k++) {
                const char *name = controls[k].name;
                if (name && strlen(name) == n && !strncmp(src + 1, name, n)) {
                    break;
                }
            }
        }
        if (!end || (!resolvedKey && k == KEY_COUNT)) {
            out[used++] = *src++;
            continue;
        }
        const char *key = resolvedKey ? resolvedKey : binding_hint(a, k);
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
// Discard edges from the abandoned future. Retain only physically held keys
// admitted by gameplay, never holds captured in an old checkpoint or by UI.
void restore_controls(fw_game_t *g) {
    App *a = g->state;
    LcRound *r = &a->round;
    r->held = 0;
    controls_consume(a);
    controls_refresh(a);
    a->orbitDrag = false;
    if (!r->inputActive) {
        return;
    }
    r->held = admitted_actions(a);
}
const char *action_hint(App *a, unsigned actions) {
    for (unsigned k = 0; k < a->gameBindings.count; ++k) {
        if (a->gameBindings.actions[k].bit & actions) {
            binding_text(&a->gameBindings.actions[k], a->bindingHint, sizeof a->bindingHint);
            return a->bindingHint;
        }
    }
    if (a->gameBindings.count) {
        return "";
    }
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
    controls_refresh(a);
    if (e->type == FW_GAME_POINTER_WHEEL) {
        r->pointer.wheel += e->dy;
        return;
    }
    if (map.look == LOOK_DRAG && e->button == 3 &&
        (e->type == FW_GAME_POINTER_DOWN || e->type == FW_GAME_POINTER_UP)) {
        a->orbitDrag = e->type == FW_GAME_POINTER_DOWN;
        return;
    }
    if (e->type == FW_GAME_POINTER_MOVE) {
        r->pointer.dx += e->dx;
        r->pointer.dy += e->dy;
        if (map.look == LOOK_CAPTURED || map.look == LOOK_FREE || map.look == LOOK_DELTA ||
            (map.look == LOOK_DRAG && a->orbitDrag)) {
            r->aimX += e->dx * .005f;
            r->aimY -= e->dy * .005f;
            if (map.look != LOOK_DELTA) {
                r->aimY = lc_clamp(r->aimY, -1.48f, 1.48f);
            }
        }
        return;
    }
    const LcScene *s = &a->scene;
    if (e->button == 1 && e->type == FW_GAME_POINTER_DOWN && s->clickRadius > 0 && !a->round.practice) {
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
    if (game->skinHits && e->type == FW_GAME_POINTER_DOWN && e->button == 1 &&
        (!in_playground(a) || !a->lab.laser)) {
        fw_view_t view = fw_game_play_view(g, fw_game_alpha(g));
        character_pick(a, fw_view_screen_ray(&view, e->x, e->y), false);
    }
    if (fw_game_event_pressed(e)) {
        admit_binding(a, event_key(e), true, ~0u);
        unsigned held = admitted_actions(a);
        r->pressed |= held & ~r->held;
        r->held = held;
    }
    // Releases were processed before UI dispatch by controls_observe.
}
