#include "asset_file.h"
#include "manifest.h"
#include "animation.h"
#include <fieldwork/json_view.h>
#include <stdlib.h>
#include <SDL3/SDL.h>

bool valid_audio(const char *path) {
    SDL_AudioSpec spec;
    Uint8 *data = NULL;
    Uint32 bytes = 0;
    bool ok = SDL_LoadWAV(LC_FILE(path), &spec, &data, &bytes) && bytes > 0;
    SDL_free(data);
    return ok;
}

bool valid_effect_sheet(const char *path, const char *name) {
    int width = !strcmp(name, "warning")                               ? 1024
                : (!strcmp(name, "blood") || !strcmp(name, "impacts")) ? 512
                                                                       : 0;
    SDL_Surface *png = SDL_LoadPNG(LC_FILE(path));
    bool valid = png && png->w == width && png->h == 512;
    SDL_DestroySurface(png);
    return valid;
}

// The host and exported checker resolve the same implicit dependencies.
// Every character has a body and idle pose, even a stationary one.
static const struct {
    const char *feature;
    unsigned ability;
    const char *clip;
    const char *optional[5];
} profiles[] = {
    {"character.controller", LC_CHARACTER_ALL, NULL, {NULL}},
    {"character.move",
     LC_MOVE,
     "animations.run",
     {"sound.step1", "sound.step2", "sound.step3", "sound.step4"}},
    {"character.jump", LC_JUMP, NULL, {"sound.land"}},
    {"character.shove", LC_SHOVE, "animations.shove", {"sound.hit"}},
    {"character.tackle", LC_TACKLE, "animations.tackle", {"sound.hit", "sound.wind"}},
    {"character.ragdoll", LC_RAGDOLL, "animations.stumble", {"faces.hurt", "sound.fall"}},
    {"character.dismember",
     LC_DISMEMBER,
     "animations.crawl",
     {"effects.blood", "sound.laser", "faces.hurt"}},
    {"character.throw", LC_THROW, NULL, {NULL}},
};
_Static_assert(MAX_MIXED_EFFECTS - MAX_EFFECTS >=
                   sizeof profiles / sizeof profiles[0] *
                       (sizeof profiles[0].optional / sizeof profiles[0].optional[0] - 1),
               "reserve separate mixer slots for controller effects");
static int number(fw_json_view_t *v, int obj, const char *k) {
    int i = fw_json_field(v, obj, k);
    if (i < 0 || v->tokens[i].kind != FW_JSON_LITERAL) {
        return -1;
    }
    char *end;
    long n = strtol(v->text + v->tokens[i].begin, &end, 10);
    return end == v->text + v->tokens[i].end && n >= 0 && n < 2147483647 ? (int)n : -1;
}
static bool feature(const char *name) {
    return !strcmp(name, "skin.hits") || !strcmp(name, "sprint") || !strcmp(name, "humanoid.hands") ||
           !strcmp(name, "race_movement") || !strcmp(name, "trails") || !strcmp(name, "canvas.sprites") ||
           !strcmp(name, "canvas.center") || !strcmp(name, "canvas.plot") || !strcmp(name, "round.stats") ||
           !strcmp(name, "input.cursor") || !strcmp(name, "scene.fog") || !strcmp(name, "scene.sky") ||
           !strcmp(name, "scene.extras") || !strcmp(name, "props.copies") || !strcmp(name, "audio.loops") ||
           !strcmp(name, "audio.spatial") || !strcmp(name, "scene.bloom") ||
           !strcmp(name, "scene.lights") || !strcmp(name, "scene.emission") ||
           !strcmp(name, "animation.upperBody") || !strcmp(name, "scene.sand") ||
           !strcmp(name, "scene.sandTracks") || !strcmp(name, "scene.sandHistory") ||
           !strcmp(name, "scene.volumes") || !strcmp(name, "props.scenery") ||
           !strcmp(name, "props.gain") || !strcmp(name, "canvas.neon") || !strcmp(name, "canvas.tile") ||
           !strcmp(name, "canvas.marker") || !strcmp(name, "scene.groundWarning") ||
           !strcmp(name, "scene.particles") || !strcmp(name, "scene.sun") ||
           !strcmp(name, "canvas.sectors") || !strcmp(name, "animation.blend") ||
           !strcmp(name, "input.startHeld") || !strcmp(name, "scene.labelFade") ||
           !strcmp(name, "media.collections");
}
bool manifest_id(const char *id) {
    return id && id[0] >= 'a' && id[0] <= 'z' && strlen(id) <= 43 &&
           strspn(id, "abcdefghijklmnopqrstuvwxyz0123456789_") == strlen(id);
}

static AssetKind kind(const char *id) {
    const char *dot = strchr(id, '.');
    if (!dot || !dot[1] || strlen(dot + 1) > 31) {
        return KINDS;
    }
    const char *name = dot + 1;
    if (!strcmp(id, "effects.blood") || !strcmp(id, "effects.warning") || !strcmp(id, "effects.impacts")) {
        return EFFECT_SHEET;
    }
    if (!strncmp(id, "faces.", 6)) {
        return *name >= 'a' && *name <= 'z' &&
                       strspn(name, "abcdefghijklmnopqrstuvwxyz_0123456789-") == strlen(name)
                   ? FACE
                   : KINDS;
    }
    if (strspn(name, "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789") != strlen(name)) {
        return KINDS;
    }
    if (!strncmp(id, "wardrobe.", 9)) {
        return GARMENT;
    }
    if (!strncmp(id, "characters.", 11)) {
        return CHARACTER;
    }
    if (!strncmp(id, "local.", 6) || !strncmp(id, "animations.", 11)) {
        return CLIP;
    }
    if (!strncmp(id, "props.", 6) || !strncmp(id, "sharedProps.", 12)) {
        return PROP;
    }
    if (!strncmp(id, "images.", 7) || !strncmp(id, "bankImage.", 10)) {
        return IMAGE;
    }
    if (!strncmp(id, "sound.", 6) || !strncmp(id, "bankSound.", 10)) {
        return SOUND;
    }
    return KINDS;
}

static bool collection_asset(const char *id) {
    return !strncmp(id, "bankSound.", 10) || !strncmp(id, "bankImage.", 10);
}
static bool alias(AssetKind type, const char *id, const char *other) {
    return (type == CLIP || type == IMAGE || type == SOUND) && kind(other) == type &&
           !strcmp(strchr(other, '.'), strchr(id, '.'));
}

void asset_path(char *path, size_t capacity, const Asset *a, const char *folder) {
    snprintf(path, capacity, "%s/assets/%s", a->local ? folder : ".", a->file);
}

// Resolve locality once at discovery. A removed override must not silently turn into another sound.
Asset resolve_asset(const char *id, const char *folder, const char *collection, bool required) {
    Asset a = {.kind = kind(id), .required = required};
    if (a.kind == KINDS || (collection_asset(id) && (!collection || !*collection))) {
        a.kind = KINDS;
        return a;
    }
    strcpy(a.name, strchr(id, '.') + 1);
    static const char *const formats[KINDS] = {
        "characters/%s.glb",       "animations/%s.clip", "%s.glb",        "audio/%s.wav",
        "characters/faces/%s.png", "effects/%s.png",     "images/%s.png", "characters/%s.part"};
    snprintf(a.file, sizeof a.file, formats[a.kind], a.name);
    a.local = a.kind == IMAGE || (a.kind == CLIP && id[0] == 'l') || (a.kind == PROP && id[0] == 'p');
    if (collection_asset(id)) {
        a.local = false;
        snprintf(a.file, sizeof a.file, "collections/%s/%s/%s.%s", collection,
                 a.kind == IMAGE ? "images" : "audio", a.name, a.kind == IMAGE ? "png" : "wav");
    } else if (a.kind == SOUND) {
        a.local = true;
        char path[4096];
        asset_path(path, sizeof path, &a, folder);
        SDL_PathInfo info;
        a.local = SDL_GetPathInfo(LC_FILE(path), &info) && info.type == SDL_PATHTYPE_FILE;
    }
    return a;
}

// A repeated key must not let a JSON consumer select different metadata from
// the value approved by this checker. Compare decoded keys, including escapes.
static bool unique_fields(const fw_json_view_t *v, int object) {
    if (object < 0 || v->tokens[object].kind != FW_JSON_OBJECT) {
        return false;
    }
    for (int k = object + 1; k < v->tokens[object].next; k = v->tokens[k + 1].next) {
        char field[128];
        if (!fw_json_string(v, k, field, sizeof field) || fw_json_field(v, object, field) != k + 1) {
            return false;
        }
    }
    return true;
}
static bool parse(Manifest *m, fw_json_view_t *v, const char *folder, const char *target, char *error,
                  size_t capacity) {
    char key[48], distribution[16], platform[36];
#define INVALID(...)                                                                                       \
    do {                                                                                                   \
        snprintf(error, capacity, __VA_ARGS__);                                                            \
        return false;                                                                                      \
    } while (0)
#define GET(field, dst) (fw_json_string(v, fw_json_field(v, 0, field), dst, sizeof(dst)) && *(dst))
    if (!unique_fields(v, 0)) {
        INVALID("Invalid manifest fields in %s", folder);
    }
    if (!GET("id", key) || !manifest_id(key) || strcmp(key, folder)) {
        INVALID("Invalid manifest ID in %s", folder);
    }
    if (!GET("title", m->title) || !GET("instructions", m->instructions) || !GET("controls", m->controls) ||
        !GET("version", m->version)) {
        INVALID("Invalid manifest in %s: missing, empty or oversized text", folder);
    }
    if (!GET("distribution", distribution) ||
        (strcmp(distribution, "bundled") && strcmp(distribution, "package") &&
         strcmp(distribution, "studio"))) {
        INVALID("Invalid distribution");
    }
    m->studio = !strcmp(distribution, "studio");
    if (fw_json_field(v, 0, "mediaCollection") >= 0 &&
        (!GET("mediaCollection", m->collection) || !manifest_id(m->collection))) {
        INVALID("Invalid media collection");
    }
    if (fw_json_field(v, 0, "role") >= 0) {
        char role[16];
        if (!GET("role", role) || (strcmp(role, "studio") && strcmp(role, "game")) ||
            (m->studio && strcmp(role, "studio"))) {
            INVALID("Invalid role");
        }
        m->studio = !strcmp(role, "studio");
    }
    snprintf(m->tutorial.objective, sizeof m->tutorial.objective, "%s", m->instructions);
    int cinematic = fw_json_field(v, 0, "cinematic");
    if (cinematic >= 0) {
        char policy[32];
        if (!unique_fields(v, cinematic) ||
            !fw_json_string(v, fw_json_field(v, cinematic, "policy"), policy, sizeof policy)) {
            INVALID("Invalid cinematic policy");
        }
        if (!strcmp(policy, "first_per_session")) {
            m->cinematic = LC_FIRST_PER_SESSION;
        } else if (strcmp(policy, "none")) {
            INVALID("Cinematic policy must be none or first_per_session");
        }
    }
    int tutorial = fw_json_field(v, 0, "tutorial");
    if (tutorial >= 0) {
        if (!unique_fields(v, tutorial)) {
            INVALID("Invalid tutorial");
        }
        int objective = fw_json_field(v, tutorial, "objective");
        if (objective >= 0 &&
            !fw_json_string(v, objective, m->tutorial.objective, sizeof m->tutorial.objective)) {
            INVALID("Oversized tutorial objective");
        }
        int blocks = fw_json_field(v, tutorial, "blocks");
        if (blocks >= 0) {
            if (v->tokens[blocks].kind != FW_JSON_ARRAY) {
                INVALID("Tutorial blocks must be an array");
            }
            for (int j = blocks + 1; j < v->tokens[blocks].next; j = v->tokens[j].next) {
                char type[32];
                if (!unique_fields(v, j) ||
                    !fw_json_string(v, fw_json_field(v, j, "type"), type, sizeof type)) {
                    INVALID("Invalid tutorial block");
                }
                const char *kinds[] = {"text", "heading", "control", "image", "card"};
                unsigned k = 0;
                for (; k < sizeof kinds / sizeof *kinds && strcmp(type, kinds[k]); ++k) {
                }
                if (k == sizeof kinds / sizeof *kinds) {
                    INVALID("Unknown tutorial block %s", type);
                }
                LcGuideBlock *b = lc_guide_add(&m->tutorial, (LcGuideKind)k, "");
                if (!b) {
                    INVALID("Too many tutorial blocks");
                }
                const char *keys[] = {"text", "binding", "image", "detail"};
                char *dest[] = {b->text, b->binding, b->image, b->detail};
                size_t caps[] = {sizeof b->text, sizeof b->binding, sizeof b->image, sizeof b->detail};
                for (unsigned n = 0; n < 4; ++n) {
                    int field = fw_json_field(v, j, keys[n]);
                    if (field >= 0 && !fw_json_string(v, field, dest[n], caps[n])) {
                        INVALID("Oversized tutorial %s", keys[n]);
                    }
                }
                if (b->kind == LC_GUIDE_IMAGE && !*b->image) {
                    INVALID("Image block needs an image");
                }
                if (b->kind == LC_GUIDE_CONTROL && !*b->binding) {
                    INVALID("Control block needs bindings");
                }
                int gesture = fw_json_field(v, j, "gesture");
                if (gesture >= 0) {
                    char name[24];
                    const char *names[] = {"press", "hold", "release", "chord", "alternatives"};
                    if (!fw_json_string(v, gesture, name, sizeof name)) {
                        INVALID("Invalid control gesture");
                    }
                    unsigned n = 0;
                    for (; n < 5 && strcmp(name, names[n]); ++n) {
                    }
                    if (n == 5) {
                        INVALID("Invalid control gesture");
                    }
                    b->gesture = (LcGesture)n;
                }
            }
        }
    }
    unsigned capabilities = 0;
    int input = fw_json_field(v, 0, "input");
    if (input >= 0) {
        if (!unique_fields(v, input)) {
            INVALID("Invalid input map");
        }
        m->input.look = LOOK_OFF;
        const char *actions[] = {"none", "action", "throw", "recall", "boost", "guard", "sprint"};
        unsigned bits[] = {0, ACTION, THROW, RECALL, BOOST, GUARD, SPRINT};
        const char *keys[] = {"primary", "secondary", "middle", "shift", "block"};
        unsigned *buttons[] = {&m->input.primary, &m->input.secondary, &m->input.middle, &m->input.shift,
                               &m->input.block};
        for (int j = input + 1; j < v->tokens[input].next; j = v->tokens[j + 1].next) {
            char field[24], value[24];
            if (!fw_json_string(v, j, field, sizeof field) ||
                !fw_json_string(v, j + 1, value, sizeof value)) {
                INVALID("Invalid input binding");
            }
            if (!strcmp(field, "look")) {
                if (!strcmp(value, "free")) {
                    m->input.look = LOOK_FREE;
                } else if (!strcmp(value, "captured")) {
                    m->input.look = LOOK_CAPTURED;
                } else if (!strcmp(value, "delta")) {
                    m->input.look = LOOK_DELTA;
                } else if (!strcmp(value, "drag")) {
                    m->input.look = LOOK_DRAG;
                } else if (strcmp(value, "off")) {
                    INVALID("Unknown look mode %s", value);
                }
                continue;
            }
            unsigned k = 0, n = 0;
            while (k < sizeof keys / sizeof keys[0] && strcmp(keys[k], field)) {
                k++;
            }
            while (n < sizeof actions / sizeof actions[0] && strcmp(actions[n], value)) {
                n++;
            }
            if (k >= sizeof keys / sizeof keys[0] || n >= sizeof actions / sizeof actions[0]) {
                INVALID("Unknown input binding %s %s", field, value);
            }
            *buttons[k] = bits[n];
        }
        if (m->input.look == LOOK_DRAG && m->input.secondary) {
            INVALID("Right drag reserves secondary");
        }
    }
    int version = number(v, 0, "manifestVersion");
    if (version != 1) {
        INVALID("Expected manifest 1, found %d", version);
    }
    m->min = number(v, 0, "min");
    m->max = number(v, 0, "max");
    if (m->min < 1 || m->max < m->min || m->max > LC_PLAYERS) {
        INVALID("Invalid player limits");
    }
    int req = fw_json_field(v, 0, "requires");
    if (!unique_fields(v, req)) {
        INVALID("Invalid manifest requirements");
    }
    if (fw_json_field(v, req, "runtime") >= 0 && number(v, req, "runtime") != LC_RUNTIME_VERSION) {
        INVALID("Incompatible Licornus runtime");
    }
    static const struct {
        const char *key;
        unsigned bytes;
    } sizes[] = {{"runtimeBytes", sizeof(LcRuntime)},
                 {"roundBytes", sizeof(LcRound)},
                 {"sceneBytes", sizeof(LcScene)}};
    for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i) {
        if (fw_json_field(v, req, sizes[i].key) < 0) {
            continue;
        }
        int needed = number(v, req, sizes[i].key);
        if (needed <= 0) {
            INVALID("Invalid %s", sizes[i].key);
        }
        if ((unsigned)needed > sizes[i].bytes) {
            INVALID("%s needs %s %d, installed %u", folder, sizes[i].key, needed, sizes[i].bytes);
        }
    }
    int api = number(v, req, "licornusApi");
    if (api != LC_API) {
        INVALID("%s needs SDK %d, installed %d", m->version, api, LC_API);
    }
    if (target) {
        if (!GET("platform", platform)) {
            INVALID("Missing package platform");
        }
        if (strcmp(platform, target)) {
            INVALID("Requires %s, running %s", platform, target);
        }
    }
    int preview = fw_json_field(v, 0, "preview");
    if (preview >= 0) {
        const fw_json_token_t *t = &v->tokens[preview];
        if (t->kind != FW_JSON_LITERAL ||
            (strncmp(v->text + t->begin, "true", 4) && strncmp(v->text + t->begin, "false", 5))) {
            INVALID("Invalid preview flag");
        }
        m->preview = v->text[t->begin] == 't';
    }
    const unsigned limits[KINDS] = {512,       MAX_CLIPS, MAX_LIBRARIES, MAX_EFFECTS,
                                    MAX_FACES, 3,         MAX_IMAGES,    16};
    unsigned counts[KINDS] = {0};
    const char *fields[] = {"features", "assets", "optionalAssets"};
    for (int k = 0; k < 3; k++) {
        int list = fw_json_field(v, k == 2 ? 0 : req, fields[k]);
        if (list < 0 && k == 1 && capabilities) {
            continue;
        }
        if (list < 0 && k == 2) {
            break;
        }
        if (list < 0 || v->tokens[list].kind != FW_JSON_ARRAY) {
            INVALID("Invalid %s list", fields[k]);
        }
        for (int j = list + 1; j < v->tokens[list].next; j = v->tokens[j].next) {
            char id[48];
            if (!fw_json_string(v, j, id, sizeof id)) {
                INVALID("Invalid %s entry", fields[k]);
            }
            if (!k) {
                if (!strcmp(id, "sprint")) {
                    m->sprint = true;
                }
                if (!strcmp(id, "skin.hits")) {
                    m->skinHits = true;
                }
                bool known = feature(id);
                if (!strcmp(id, "scene.sandEvents")) {
                    m->sandEvents = known = true;
                }
                if (!strcmp(id, "uniform.ion")) {
                    m->ion = known = true;
                }
                for (unsigned t = 0; t < sizeof profiles / sizeof profiles[0]; t++) {
                    if (!strcmp(id, profiles[t].feature)) {
                        capabilities |= profiles[t].ability;
                        if (profiles[t].ability == LC_TACKLE) {
                            capabilities |= LC_MOVE;
                        }
                        known = true;
                    }
                }
                if (!known) {
                    INVALID("Missing SDK feature %s", id);
                }
                continue;
            }
            AssetKind type = kind(id);
            if (type == KINDS || (collection_asset(id) && !*m->collection)) {
                INVALID("Invalid asset ID %s", id);
            }
            if (m->assets >= sizeof m->ids / sizeof m->ids[0] || ++counts[type] > limits[type]) {
                INVALID("Too many assets at %s", id);
            }
            for (unsigned n = 0; n < m->assets; n++) {
                const char *other = m->ids[n];
                if (!strcmp(other, id) || alias(type, id, other)) {
                    INVALID("Duplicate asset or ambiguous clip, image or sound %s", id);
                }
            }
            strcpy(m->ids[m->assets++], id);
        }
        if (k == 1) {
            m->required = m->assets;
        }
    }
    unsigned image_count = 0;
    for (unsigned k = 0; k < m->assets; ++k) {
        image_count += kind(m->ids[k]) == IMAGE;
    }
    if (image_count > MAX_IMAGES) {
        INVALID("At most 24 pregame images per game");
    }
    for (unsigned k = 0; k < m->tutorial.count; ++k) {
        const char *image = m->tutorial.blocks[k].image;
        if (!*image) {
            continue;
        }
        bool found = false;
        for (unsigned n = 0; n < m->assets; ++n) {
            if (kind(m->ids[n]) == IMAGE && !strcmp(image, strchr(m->ids[n], '.') + 1)) {
                found = true;
            }
        }
        if (!found) {
            INVALID("Undeclared tutorial image %s", image);
        }
    }
    int parts = fw_json_field(v, req, "parts");
    if (parts >= 0) {
        if (v->tokens[parts].kind != FW_JSON_ARRAY) {
            INVALID("Invalid required parts");
        }
        for (int j = parts + 1; j < v->tokens[parts].next; j = v->tokens[j].next) {
            if (m->partCount == MAX_REQUIRED_PARTS) {
                INVALID("Too many required parts");
            }
            char *part = m->parts[m->partCount++];
            if (!fw_json_string(v, j, part, sizeof m->parts[0]) || !*part || strpbrk(part, "\t\r\n")) {
                INVALID("Invalid required part");
            }
        }
    }
    int tools = fw_json_field(v, 0, "studioTools");
    if (tools >= 0) {
        if (!m->studio || v->tokens[tools].kind != FW_JSON_ARRAY) {
            INVALID("Invalid studioTools");
        }
        for (int j = tools + 1; j < v->tokens[tools].next; j = v->tokens[j].next) {
            char id[32];
            if (!fw_json_string(v, j, id, sizeof id)) {
                INVALID("Invalid Studio tool");
            }
            if (!strcmp(id, "firstPerson")) {
                m->studioTools |= TOOL_VIEW;
            } else if (!strcmp(id, "fall") && (capabilities & LC_RAGDOLL)) {
                m->studioTools |= TOOL_FALL;
            } else if (!strcmp(id, "laser") && m->skinHits && (capabilities & LC_DISMEMBER)) {
                m->studioTools |= TOOL_LASER;
            } else {
                INVALID("Unsupported Studio tool %s", id);
            }
        }
    } else if (m->studio) {
        m->studioTools = TOOL_LEGACY | ((capabilities & LC_MOVE) ? TOOL_VIEW : 0) |
                         ((capabilities & LC_RAGDOLL) ? TOOL_FALL : 0) |
                         (m->skinHits && (capabilities & LC_DISMEMBER) ? TOOL_LASER : 0);
    }
    m->capabilities = capabilities;
    if (capabilities || m->ion) {
        // The explicit game budget was already checked. Reserve independent space for controller cues.
        m->sprint |= (capabilities & LC_TACKLE) != 0;
        const char *implied[9 + 6 * (sizeof profiles / sizeof profiles[0])] = {"characters.humanoid",
                                                                               "animations.idle"};
        unsigned total = 2;
        if (m->ion) {
            implied[total++] = "wardrobe.body7_0";
            implied[total++] = "wardrobe.body7_1";
            implied[total++] = "wardrobe.ion_guard";
        }
        for (unsigned t = 0; t < sizeof profiles / sizeof profiles[0]; t++) {
            if ((capabilities & profiles[t].ability) && profiles[t].clip) {
                implied[total++] = profiles[t].clip;
            }
        }
        unsigned required = total;
        if (capabilities & LC_RAGDOLL) {
            implied[total++] = "animations.recover_stomach";
            implied[total++] = "animations.recover_back";
            implied[total++] = "animations.recover_side_l";
            implied[total++] = "animations.recover_side_r";
        }
        for (unsigned t = 0; t < sizeof profiles / sizeof profiles[0]; t++) {
            if (capabilities & profiles[t].ability) {
                for (unsigned j = 0; profiles[t].optional[j]; j++) {
                    implied[total++] = profiles[t].optional[j];
                }
            }
        }
        for (unsigned k = 0; k < total; k++) {
            const char *id = implied[k];
            AssetKind type = kind(id);
            unsigned j = 0;
            while (j < m->assets && strcmp(m->ids[j], id)) {
                if (alias(type, id, m->ids[j])) {
                    if (type == SOUND) {
                        break; // An explicitly declared cue overrides the implicit one.
                    }
                    INVALID("Ambiguous controller clip %s", id);
                }
                j++;
            }
            if (j == m->assets) {
                if (j >= sizeof m->ids / sizeof m->ids[0] ||
                    ++counts[type] > (type == SOUND ? MAX_MIXED_EFFECTS : limits[type])) {
                    INVALID("Too many assets at %s", id);
                }
                strcpy(m->ids[m->assets++], id);
            }
            if (k < required && j >= m->required) {
                if (j != m->required) {
                    memcpy(m->ids[j], m->ids[m->required], sizeof m->ids[j]);
                }
                strcpy(m->ids[m->required++], id);
            }
        }
    }
    return true;
}

bool manifest_read(Manifest *m, const char *path, const char *folder, const char *target, char *error,
                   size_t capacity) {
    size_t n;
    char *data = lc_read(path, &n);
    fw_alloc_t *tmp = fw_alloc_create("manifest", 16 << 20, 0);
    fw_json_view_t v;
    *m = (Manifest){0};
    snprintf(error, capacity, "Invalid manifest in %s", folder);
    bool ok = data && n <= 32768 && tmp && fw_json_view(&v, data, n, tmp) && v.count > 0 &&
              v.tokens[0].kind == FW_JSON_OBJECT && parse(m, &v, folder, target, error, capacity);
    if (tmp) {
        fw_alloc_release(tmp);
    }
    free(data);
    return ok;
}
