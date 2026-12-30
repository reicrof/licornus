#include "camera_placement.h"
#include "character_motion.h"

LcCharacter lc_character_spawn(LcVec at, unsigned abilities) {
    return (LcCharacter){.x = at.x,
                         .y = at.y,
                         .distance = -at.z,
                         .speed = 5,
                         .motor = {LC_FACE_TRAVEL, 9, 27, 10},
                         .yaw = LC_PI,
                         .shove = -2,
                         .abilities = abilities};
}
LcIntent lc_character_input(const LcRound *r) { return lc_player_intent(lc_input(r)); }
LcIntent lc_player_intent(LcInput input) {
    float x = !!(input.held & (RIGHT | AIM_RIGHT)) - !!(input.held & (LEFT | AIM_LEFT));
    float d = !!(input.held & (BOOST | AIM_UP)) - !!(input.held & (GUARD | AIM_DOWN));
    float sn = sinf(input.yaw), cs = cosf(input.yaw);
    return (LcIntent){.x = x * cs + d * sn,
                      .d = d * cs - x * sn,
                      .jump = input.pressed & ACTION,
                      .shove = input.pressed & THROW,
                      .sprint = input.pressed & SPRINT,
                      .fall = input.pressed & RECALL,
                      .look = input.yaw};
}
bool lc_no_arms(const LcCharacter *p) {
    unsigned arms = (1u << LC_LEFT_ARM) | (1u << LC_RIGHT_ARM);
    return (p->missing & arms) == arms;
}
bool lc_crawling(const LcCharacter *p) { return p->missing & ((1u << LC_LEFT_LEG) | (1u << LC_RIGHT_LEG)); }
bool lc_immobilized(const LcCharacter *p) {
    return lc_no_arms(p) && (p->missing & (1u << LC_LEFT_LEG)) && (p->missing & (1u << LC_RIGHT_LEG));
}
bool lc_character_can(const LcCharacter *p, unsigned ability) {
    if ((p->abilities & ability) != ability) {
        return false;
    }
    if ((ability & LC_MOVE) && lc_immobilized(p)) {
        return false;
    }
    if ((ability & (LC_JUMP | LC_TACKLE)) && lc_crawling(p)) {
        return false;
    }
    return !(ability & (LC_THROW | LC_SHOVE)) || !lc_no_arms(p);
}
bool lc_character_trip(LcCharacter *p, float now) {
    if (!(p->abilities & LC_RAGDOLL)) {
        return false;
    }
    if (p->sprint > now) {
        p->ready = now + LC_TACKLE_COOLDOWN;
    }
    p->down = now + LC_FALL_SECONDS;
    p->rise = p->jumpUntil = p->impact = p->sprint = p->vy = p->y = 0;
    p->moving = false;
    return true;
}

bool lc_character_recover(LcCharacter *p, float now) {
    if (!p || !isfinite(now) || !(p->abilities & LC_RAGDOLL) || !p->down || now < p->down) {
        return false;
    }
    p->down = 0;
    p->rise = now + LC_RECOVERY_SECONDS;
    return true;
}

// Deterministic region centres for game rules such as cover checks.
// Interactive laser selection uses the visible skin instead.
LcVec lc_body_point(const LcCharacter *p, unsigned part) {
    const float height[] = {1.09f, 1.09f, .39f, .39f, 1.61f, STANDING_HIP_HEIGHT};
    const float side[] = {-.39f, .39f, -.16f, .16f, 0, 0};
    if (part > LC_REGION_COUNT) {
        part = LC_REGION_COUNT;
    }
    bool prone = lc_crawling(p) || p->down;
    float forward = prone ? height[part] - .61f : 0;
    float y = prone ? .23f + .22f * height[part] : height[part];
    float lateral = side[part];
    if (!p->down && lc_crawling(p)) {
        // Mid-stride contact centres in the crawl clip, relative to the
        // grounded pelvis. Guard rays and explosions use the same points.
        const float crawlY[] = {.18f, .18f, .12f, .12f, .55f, .29f};
        const float crawlZ[] = {.35f, .35f, -.34f, -.34f, .43f, .20f};
        y = crawlY[part];
        forward = crawlZ[part];
        if (part <= LC_RIGHT_ARM) {
            lateral *= .8f;
        }
    }
    return (LcVec){p->x + lateral * cosf(p->yaw) + forward * sinf(p->yaw), p->y + y,
                   -p->distance - lateral * sinf(p->yaw) + forward * cosf(p->yaw)};
}
LcVec lc_cut_launch(LcRegion part, float yaw, LcVec kick, float spread) {
    float side = part == LC_HEAD ? 0 : ((part == LC_LEFT_ARM || part == LC_LEFT_LEG) ? -1 : 1);
    kick.x += side * spread * cosf(yaw);
    kick.z -= side * spread * sinf(yaw);
    return kick;
}
bool lc_character_cut(LcCharacter *p, LcRegion part, LcVec at, LcVec from) {
    if (!(p->abilities & LC_DISMEMBER) || (unsigned)part >= LC_REGION_COUNT ||
        (p->missing & (1u << part))) {
        return false;
    }
    p->missing |= 1u << part;
    float dx = at.x - from.x, dz = at.z - from.z, len = fmaxf(.1f, hypotf(dx, dz));
    float lift = part == LC_HEAD ? 3.4f : part <= LC_RIGHT_ARM ? 2.8f : 2.1f;
    p->launch[part] = lc_cut_launch(part, p->yaw, (LcVec){2 * dx / len, lift, 2 * dz / len}, 1.9f);
    return true;
}

// Borrow solved positions only inside the matching host callback. No game
// pointer survives a tick, a world relocation or a package unload.
typedef struct {
    bool stepping;
    const LcScene *scene;
    const FallMotion *motion;
} CharacterFrame;
static _Thread_local CharacterFrame frame;

void step_with_falls(const LcGame *game, void *state, LcRound *r, const FallMotion *motion) {
    CharacterFrame saved = frame;
    frame = (CharacterFrame){.stepping = true, .motion = motion};
    game->step(state, r);
    frame = saved;
}

void draw_with_falls(const LcGame *game, const void *state, const LcRound *r, LcScene *s,
                     const FallMotion *motion) {
    CharacterFrame saved = frame;
    frame = (CharacterFrame){.scene = s, .motion = motion};
    game->draw(state, r, s);
    if (s->volumes) {
        s->volumeTime = r->time;
    }
    frame = saved;
}

void step_practice_with_falls(const LcPractice *practice, void *state, const LcPregameContext *context,
                              const LcInput *input, float dt, const FallMotion *motion) {
    CharacterFrame saved = frame;
    frame = (CharacterFrame){.stepping = true, .motion = motion};
    practice->step(state, context, input, dt);
    frame = saved;
}

void draw_practice_with_falls(const LcPractice *practice, const void *state,
                              const LcPregameContext *context, LcScene *scene,
                              LcPresentationOverlay *overlay, const FallMotion *motion) {
    CharacterFrame saved = frame;
    frame = (CharacterFrame){.scene = scene, .motion = motion};
    practice->draw(state, context, scene, overlay);
    frame = saved;
}

void step_presentation_with_falls(const LcCinematic *cinematic, void *state,
                                  const LcPregameContext *context, const LcPresentationTime *time,
                                  const FallMotion *motion) {
    if (!cinematic->step) {
        return;
    }
    CharacterFrame saved = frame;
    frame = (CharacterFrame){.stepping = true, .motion = motion};
    cinematic->step(state, context, time);
    frame = saved;
}

void draw_presentation_with_falls(const LcCinematic *cinematic, const void *state,
                                  const LcPregameContext *context, const LcPresentationTime *time,
                                  LcScene *scene, LcPresentationOverlay *overlay,
                                  const FallMotion *motion) {
    CharacterFrame saved = frame;
    frame = (CharacterFrame){.scene = scene, .motion = motion};
    cinematic->draw(state, context, time, scene, overlay);
    frame = saved;
}

static const FallMotion *body_motion(const LcCharacter *p, unsigned i) {
    if (!frame.motion || i >= LC_PLAYERS) {
        return NULL;
    }
    const FallMotion *m = &frame.motion[i];
    // A game can teleport or respawn the slot before the next solve.
    float x = p->x - m->anchor.x, z = -p->distance - m->anchor.z;
    return x * x + z * z < 4.f ? m : NULL;
}

// Split intent and movement lets a game check hazards after input restrictions
// but before the actor advances. Use lc_characters_step for an open floor.
bool lc_character_control(LcCharacter *p, LcRound *r, unsigned i, LcIntent *in) {
    float now = r->time;
    if (p->down && frame.stepping) {
        // Consume the last solve before stand-up, including the tick on
        // which jump is pressed. The motor owns ground position from here.
        const FallMotion *m = body_motion(p, i);
        if (m && m->active) {
            p->x = m->hips.x;
            p->distance = -m->hips.z;
        }
    }
    if (in->jump) {
        lc_character_recover(p, now);
    }
    if (p->down || now < p->rise) {
        return false;
    }
    if (p->motor.facing == LC_FACE_LOOK) {
        p->yaw = LC_PI - in->look;
    }
    if (!lc_character_can(p, LC_MOVE)) {
        in->x = in->d = 0;
    }
    if (!lc_character_can(p, LC_SHOVE)) {
        in->shove = false;
        p->impact = 0;
    }
    if (!lc_character_can(p, LC_JUMP)) {
        in->jump = false;
        p->jumpUntil = 0;
    }
    if (!lc_character_can(p, LC_TACKLE | LC_MOVE)) {
        in->sprint = false;
        p->sprint = 0;
    }
    if (in->sprint && now >= p->ready && now >= p->sprint && !p->y && now - p->shove > .7f) {
        p->sprint = now + LC_TACKLE_SECONDS;
        p->ready = p->sprint + LC_TACKLE_COOLDOWN;
        if (!i) {
            lc_sound(r, "wind");
        }
    }
    if (now < p->sprint) {
        in->jump = in->shove = false;
        if (!in->x && !in->d) {
            in->x = sinf(p->yaw);
            in->d = -cosf(p->yaw);
        }
    }
    if (p->motor.facing == LC_FACE_TRAVEL && hypotf(in->x, in->d) > .001f) {
        p->yaw = atan2f(in->x, -in->d);
    }
    return true;
}

static unsigned reaction_targets(const LcRoster *team, const LcRound *r) {
    unsigned mask = 0;
    for (unsigned j = 0; j < r->count; ++j) {
        if (team->body[j] && (team->body[j]->abilities & LC_RAGDOLL)) {
            mask |= 1u << j;
        }
    }
    return mask;
}

static unsigned shove_target(const LcRoster *team, const LcRound *r, unsigned i, unsigned targets) {
    if (i >= r->count || !team->body[i] || !lc_character_can(team->body[i], LC_SHOVE)) {
        return r->count;
    }
    const LcCharacter *p = team->body[i];
    float best = 1.8f;
    unsigned victim = r->count;
    for (unsigned j = 0; j < r->count; j++) {
        const LcCharacter *other = team->body[j];
        if (i == j || !other || other->down || other->rise > r->time || other->y > 0 ||
            !(targets & (1u << j))) {
            continue;
        }
        float x = other->x - p->x, z = p->distance - other->distance, len = hypotf(x, z);
        if (len < best && len >= .001f && x * sinf(p->yaw) + z * cosf(p->yaw) >= .866f * len) {
            best = len;
            victim = j;
        }
    }
    return victim;
}

unsigned lc_shove_target(const LcRoster *team, const LcRound *r, unsigned i) {
    return shove_target(team, r, i, reaction_targets(team, r));
}

static LcIntent advance_body(LcCharacter *p, unsigned i, LcRound *r, LcIntent in) {
    float now = r->time;
    bool tackling = p->sprint > now;
    if (in.jump) {
        p->jumpUntil = now + .1f;
    }
    if (!tackling && p->jumpUntil > now && p->y <= 0) {
        p->vy = p->motor.jumpSpeed;
        p->jumpUntil = 0;
    }
    bool airborne = p->y > 0;
    p->y = fmaxf(0, p->y + (p->vy - .5f * p->motor.gravity * r->dt) * r->dt);
    p->vy -= p->motor.gravity * r->dt;
    if (!p->y) {
        if (airborne && !i) {
            lc_sound(r, "land");
        }
        p->vy = 0;
    }
    if (in.shove && now - p->shove >= 1.2f) {
        p->shove = now;
        p->impact = now + .2f;
    }
    float len = hypotf(in.x, in.d);
    p->moving = len > .001f;
    if (!p->moving) {
        return (LcIntent){0};
    }
    if (!i && now >= p->foot && !p->y) {
        lc_sound(r, ((const char *[]){"step1", "step2", "step3", "step4"})[(r->tick / 7) % 4]);
        p->foot = now + (tackling ? .17f : .30f);
    }
    float amount = (tackling ? p->motor.tackleSpeed : p->speed * (lc_crawling(p) ? .5f : 1)) * r->dt / len;
    return (LcIntent){.x = in.x * amount, .d = in.d * amount};
}

// Arena rules that allow players to overlap still share the motor.
void lc_character_step_solo(LcCharacter *p, unsigned i, LcRound *r, LcIntent input) {
    if (i < r->count && i < LC_PLAYERS && lc_character_control(p, r, i, &input)) {
        LcIntent step = advance_body(p, i, r, input);
        p->x += step.x;
        p->distance += step.d;
    }
}

// Predict all moves first, evaluate each pair once, then commit. No contact
// can cancel a simultaneous contact by mutating the next attacker's state.
static void move_bodies(LcRoster *team, LcRound *r, unsigned targets, LcTouches *hits) {
    *hits = (LcTouches){0};
    LcIntent delta[LC_PLAYERS] = {0}, push[LC_PLAYERS] = {0};
    memset(team->contact, 0, sizeof team->contact);
    for (unsigned i = 0; i < r->count; i++) {
        LcCharacter *p = team->body[i];
        if (p && (team->active & (1u << i))) {
            delta[i] = advance_body(p, i, r, team->input[i]);
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        LcCharacter *p = team->body[i];
        if (!p) {
            continue;
        }
        if ((team->active & (1u << i)) && p->impact && p->impact <= r->time) {
            p->impact = 0;
            unsigned j = shove_target(team, r, i, targets);
            if (j < r->count) {
                hits->shove[i] |= 1u << j;
                lc_sound(r, "hit");
            }
        }
        for (unsigned j = i + 1; j < r->count; j++) {
            LcCharacter *q = team->body[j];
            if (!q) {
                continue;
            }
            LcIntent a = delta[i], b = delta[j];
            bool ma = a.x || a.d, mb = b.x || b.d;
            if (!ma && !mb) {
                continue;
            }
            float x = p->x - q->x, d = p->distance - q->distance;
            float dx = x + a.x - b.x, dd = d + a.d - b.d, len = hypotf(dx, dd);
            if (len >= .9f) {
                continue;
            }
            bool ta = ma && p->sprint > r->time, tb = mb && q->sprint > r->time;
            if ((p->down && (tb || q->y > .32f)) || (q->down && (ta || p->y > .32f))) {
                continue;
            }
            bool closing = (a.x - b.x) * x + (a.d - b.d) * d < 0;
            bool hitA = closing && ta && a.x * x + a.d * d < 0 && !q->down && q->rise <= r->time &&
                        q->y <= .32f && (targets & (1u << j));
            bool hitB = closing && tb && b.x * x + b.d * d > 0 && !p->down && p->rise <= r->time &&
                        p->y <= .32f && (targets & (1u << i));
            if (hitA || hitB) {
                if (hitA) {
                    hits->tackle[i] |= 1u << j;
                }
                if (hitB) {
                    hits->tackle[j] |= 1u << i;
                }
                if (hitA && hitB && a.x * b.x + a.d * b.d < 0) {
                    hits->headOn[i] |= 1u << j;
                    hits->headOn[j] |= 1u << i;
                }
                if (!i) {
                    lc_sound(r, "hit");
                }
            } else if (len > .001f) {
                float scale = (.9f - len) / len * (ma && mb ? .5f : 1);
                if (ma) {
                    push[i].x += dx * scale;
                    push[i].d += dd * scale;
                }
                if (mb) {
                    push[j].x -= dx * scale;
                    push[j].d -= dd * scale;
                }
            }
        }
    }
    for (unsigned i = 0; i < r->count; i++) {
        LcCharacter *p = team->body[i];
        if (!p) {
            continue;
        }
        p->x += delta[i].x + push[i].x;
        p->distance += delta[i].d + push[i].d;
    }
}

void lc_characters_move(LcRoster *team, LcRound *r) {
    LcTouches hits;
    move_bodies(team, r, reaction_targets(team, r), &hits);
    unsigned knocked = 0;
    for (unsigned i = 0; i < r->count; ++i) {
        team->contact[i] = (LcContacts){.knocked = hits.shove[i] | hits.tackle[i],
                                        .shove = hits.shove[i] != 0,
                                        .headOn = hits.headOn[i] != 0};
        knocked |= team->contact[i].knocked;
    }
    for (unsigned i = 0; i < r->count; ++i) {
        if (knocked & (1u << i)) {
            lc_character_trip(team->body[i], r->time);
        }
    }
}

static void control_roster(LcRoster *team, LcRound *r) {
    team->active = 0;
    for (unsigned i = 0; i < r->count; i++) {
        LcCharacter *p = team->body[i];
        if (!p) {
            continue;
        }
        bool cut = r->laser.hit && i == r->laser.player &&
                   lc_character_cut(p, r->laser.region, r->laser.at, r->laser.from);
        if (cut) {
            lc_sound(r, "laser");
        }
        if ((cut || team->input[i].fall || (!i && r->fallRequested)) && lc_character_trip(p, r->time)) {
            lc_sound(r, "fall");
        }
        if (lc_character_control(p, r, i, &team->input[i])) {
            team->active |= 1u << i;
        }
    }
}
void lc_characters_step(LcRoster *team, LcRound *r) {
    control_roster(team, r);
    lc_characters_move(team, r);
}
void lc_characters_touch(LcRoster *team, LcRound *r, unsigned targets, LcTouches *hits) {
    control_roster(team, r);
    move_bodies(team, r, targets, hits);
}
void lc_character_pose(const LcCharacter *p, unsigned i, const LcRound *r, LcScene *s,
                       const LcPose *override) {
    float y = p->y, phase = r->time;
    const char *clip = p->moving ? "run" : "idle";
    if (p->moving && !p->y && r->tick % (p->sprint > r->time ? 6 : 16) == i % 6) {
        lc_burst(s, LC_DUST, p->x, .09f, -p->distance, 0xfad88c, r->tick + i);
    }
    if (p->sprint > r->time && r->time >= 0) {
        clip = "tackle";
        lc_wind_trail(s, i, r->tick);
    } else if (p->down) {
        float amount = lc_clamp(1 - (p->down - r->time) / LC_FALL_SECONDS, 0, 1);
        LcPose fall = stumble_pose(amount);
        clip = fall.clip;
        phase = fall.phase;
        y = fall.lift;
        lc_face(s, i, "hurt");
    } else if (r->time >= 0 && r->time - p->shove < .7f) {
        clip = "shove";
        phase = r->time - p->shove;
    }
    for (unsigned j = 0; j < LC_REGION_COUNT; j++) {
        if (p->missing & (1u << j)) {
            lc_detach(s, i, (LcRegion)j, p->launch[j]);
        }
    }
    if (lc_crawling(p) && !p->down && !(override && override->fall)) {
        // A prone pose owns the hips, gaze and hand contacts. A standing
        // shove or throw must not rotate the entire skinned character.
        lc_actor(s, i, p->x, 0, -p->distance, p->yaw, "crawl",
                 p->moving && p->rise <= r->time ? r->time - p->rise : 0);
        lc_face(s, i, "hurt");
    } else if (override && override->clip) {
        lc_actor(s, i, p->x, y + override->lift, -p->distance, override->yaw, override->clip,
                 override->phase);
    } else {
        lc_actor(s, i, p->x, y, -p->distance, p->yaw, clip, phase);
    }
    if (p->down || (override && override->fall)) {
        lc_fall(s, i, override ? override->impulse : (LcVec){0});
    } else if (r->time >= 0 && p->rise > r->time) {
        lc_recover(s, i, fmaxf(0, LC_RECOVERY_SECONDS - (p->rise - r->time)));
        lc_face(s, i, "hurt");
    }
}
void lc_character_draw(const LcCharacter *p, unsigned i, const LcRound *r, LcScene *s) {
    lc_character_pose(p, i, r, s, NULL);
}
// Both the game HUD and the Studio status strip read the same cooldown.
void lc_character_ability(const LcCharacter *p, const LcRound *r, LcScene *s) {
    if (p->down) {
        s->abilityState = r->time >= p->down ? LC_ABILITY_READY : LC_ABILITY_ACTIVE;
        lc_ability(s, ACTION, 1 - (p->down - r->time) / LC_FALL_SECONDS,
                   r->time >= p->down ? (lc_crawling(p) ? "Crawl" : "Stand up") : "Falling");
    } else if (p->rise > r->time) {
        s->abilityState = LC_ABILITY_ACTIVE;
        lc_ability(s, ACTION, 1 - (p->rise - r->time) / LC_RECOVERY_SECONDS, "Recovering");
    } else if (lc_character_can(p, LC_TACKLE | LC_MOVE)) {
        float remaining = p->ready - r->time;
        if (p->sprint > r->time) {
            s->abilityState = LC_ABILITY_ACTIVE;
            lc_ability(s, SPRINT, (p->sprint - r->time) / LC_TACKLE_SECONDS, "Tackle");
        } else if (remaining > 0) {
            s->abilityState = LC_ABILITY_COOLDOWN;
            char text[16];
            snprintf(text, sizeof text, "%.0f s", ceilf(remaining));
            lc_ability(s, SPRINT, 1 - remaining / LC_TACKLE_COOLDOWN, text);
        } else {
            s->abilityState = LC_ABILITY_READY;
            lc_ability(s, SPRINT, 1, "Ready");
        }
    }
}
void lc_orbit(LcScene *s, LcVec anchor, float yaw, float pitch, float dist, float fov) {
    lc_camera(s, anchor.x - dist * sinf(yaw) * cosf(pitch), anchor.y - dist * sinf(pitch),
              anchor.z + dist * cosf(yaw) * cosf(pitch), yaw, pitch, fov);
}
LcCameraProfile lc_camera_profile(LcLens model) {
    LcCameraProfile view = {.features = LC_CAMERA_FOLLOW_Y | LC_CAMERA_FLOOR,
                            .distance = 4.8f,
                            .height = 1.5f,
                            .fov = LC_PI / 3,
                            .yawScale = 1,
                            .pitchScale = 1,
                            .minPitch = -1.55f,
                            .maxPitch = LC_PI / 2,
                            .clearance = .12f,
                            .crawlHeight = .59f};
    if (model != LC_FIXED) {
        view.features |= LC_CAMERA_YAW | LC_CAMERA_PITCH;
    }
    if (model == LC_FIRST_PERSON) {
        view.features |= LC_CAMERA_HIDE_SELF | LC_CAMERA_CRAWL | LC_CAMERA_FALL_BACK;
        view.distance = 0;
        view.height = 1.61f;
        view.maxPitch = 1.48f;
    } else if (model == LC_CHASE) {
        view.pitch = -.25f;
    }
    return view;
}

static LcVec camera_pivot(const LcScene *s, const LcCharacter *p, unsigned i, float height, bool followY) {
    LcVec pivot = {p->x, height, -p->distance};
    const FallMotion *m = s == frame.scene ? body_motion(p, i) : NULL;
    if (m) {
        // Scripted falls can be visual only. A controlled character already
        // moved to these coordinates and may have applied game boundaries.
        if (m->active && !p->down && !p->rise) {
            pivot.x = m->hips.x;
            pivot.z = m->hips.z;
        }
        if (followY) {
            pivot.y += m->lift;
        }
    }
    return pivot;
}

void lc_character_view_profile(LcScene *s, const LcCharacter *p, unsigned i, const LcRound *r,
                               const LcCameraProfile *profile) {
    LcCameraProfile v = *profile;
    if ((v.features & LC_CAMERA_FALL_BACK) && (p->down || p->rise > r->time)) {
        // A fallen first-person actor should be visible. Keep the game's look controls and lens.
        const LcCameraProfile chase = lc_camera_profile(LC_CHASE);
        v.features &= ~(LC_CAMERA_HIDE_SELF | LC_CAMERA_CRAWL);
        v.distance = chase.distance;
        v.height = chase.height;
        v.pitch += chase.pitch;
    }
    if (v.features & LC_CAMERA_YAW) {
        v.yaw += r->aimX * v.yawScale;
    }
    if (v.features & LC_CAMERA_PITCH) {
        v.pitch += r->aimY * v.pitchScale;
    }
    if ((v.features & LC_CAMERA_HIDE_SELF) && i < LC_PLAYERS) {
        s->hiddenActors |= 1u << i;
    }
    if ((v.features & LC_CAMERA_CRAWL) && lc_crawling(p)) {
        v.height = v.crawlHeight;
    }
    if (v.features & LC_CAMERA_FOLLOW_Y) {
        v.height += p->y;
    }

    float distance = fmaxf(0, v.distance);
    float pitch = lc_clamp(v.pitch, v.minPitch, v.maxPitch);
    LcVec pivot = {p->x, v.height, -p->distance};
    if (distance > 0) {
        pivot = camera_pivot(s, p, i, v.height, v.features & LC_CAMERA_FOLLOW_Y);
    }
    place_camera(s, pivot, v.shoulder, distance, v.yaw, pitch, v.fov, v.features & LC_CAMERA_FLOOR,
                 v.floorY + v.clearance);
}

// The original runtime entry keeps its offset semantics and its by-value layout.
void lc_character_view(LcScene *s, const LcCharacter *p, unsigned i, const LcRound *r, LcCamera view) {
    bool eyes = view.model == LC_FIRST_PERSON && !p->down && p->rise <= r->time;
    LcCameraProfile v = lc_camera_profile(view.model == LC_FIRST_PERSON && !eyes ? LC_CHASE : view.model);
    v.yaw = view.yaw;
    v.pitch += view.pitch;
    if (!eyes && view.distance > 0) {
        v.distance = view.distance;
    }
    if (view.height > 0) {
        v.height = view.height;
    }
    if (view.fov > 0) {
        v.fov = view.fov;
    }
    lc_character_view_profile(s, p, i, r, &v);
}
void lc_camera_follow(LcScene *s, const LcCharacter *p, float yaw, float pitch, float dist) {
    lc_orbit(s, camera_pivot(s, p, 0, p->y + 1.5f, true), yaw, pitch, dist, LC_PI / 3);
}

// A stationary ground receiver with two-metre reference squares.
void lc_floor(LcScene *s, float size) {
    if (s->boxes || !isfinite(size) || size < 2 || size > 300) {
        return;
    }
    lc_box(s, 0, -.1f, 0, size, .2f, size, 0x53677b);
    s->floorMarks = s->bloodyCuts = true;
    lc_grid(s, size, 2, .026f, .002f, 0x657c91, 0xa7ccdd);
    if (size >= 8) {
        float edge = size * .5f - 1;
        for (int i = -1; i <= 1; i += 2) {
            lc_box(s, edge * i, .004f, 0, .12f, .002f, 2 * edge, 0xffbf56);
            lc_box(s, 0, .004f, edge * i, 2 * edge + .12f, .002f, .12f, 0xffbf56);
            for (int j = -1; j <= 1; j += 2) {
                lc_box(s, (edge - .35f) * i, .004f, (edge - 1.29f) * j, .09f, .002f, 2, 0xe8f4ff);
                lc_box(s, (edge - 1.34f) * i, .004f, (edge - .34f) * j, 1.89f, .002f, .09f, 0xe8f4ff);
            }
        }
        lc_volume(s, (LcVolume){LC_MIST, {0, 1, 0}, {size, 3, size}, 0x8cadcf, .009f, .0035f});
    }
}
void lc_grid(LcScene *s, float size, float spacing, float width, float height, unsigned color,
             unsigned axis) {
    if (!(size > 0 && spacing > 0 && size / spacing <= LC_BOXES)) {
        return;
    }
    int n = (int)(size * .5f / spacing);
    for (int i = -n; i <= n; i++) {
        lc_box(s, spacing * i, .001f, 0, width, height, size, i ? color : axis);
        lc_box(s, 0, .001f, spacing * i, size, height, width, i ? color : axis);
    }
}
void lc_band(LcScene *s, LcVec center, float radius, float width, float height, unsigned color,
             unsigned segments, unsigned accentEvery, unsigned accent) {
    if (segments < 3 || segments > 128 || !(radius > 0)) {
        return;
    }
    float step = 2 * LC_PI / segments;
    for (unsigned k = 0; k < segments; k++) {
        LcXZ a = lc_mul(lc_forward(k * step), radius), b = lc_mul(lc_forward((k + 1) * step), radius);
        lc_beam(s, center.x + a.x, center.z + a.z, center.x + b.x, center.z + b.z, center.y, width, height,
                accentEvery && !(k % accentEvery) ? accent : color);
    }
}
void lc_ring(LcScene *s, float x, float y, float z, float radius, float width, unsigned color,
             unsigned segments) {
    lc_band(s, (LcVec){x, y, z}, radius, width, .026f, color, segments, 0, 0);
}

// The inside-out shuffle consumes exactly one draw per element.
void lc_shuffle(unsigned *seed, unsigned *order, unsigned count) {
    for (unsigned i = 0; i < count; i++) {
        unsigned j = lc_draw(seed, i + 1);
        if (i != j) {
            order[i] = order[j];
        }
        order[j] = i;
    }
}
unsigned lc_take(unsigned *seed, unsigned *last, unsigned count) {
    if (!count) {
        return 0;
    }
    bool skip = count > 1 && *last && *last <= count;
    unsigned take = lc_draw(seed, count - skip);
    if (skip && take >= *last - 1) {
        take++;
    }
    *last = take + 1;
    return take;
}
bool lc_crossed(float age, float at, float dt) { return age + .00001f >= at && age + .00001f < at + dt; }
bool lc_cooldown(float *next, float now, float delay) {
    if (now < *next) {
        return false;
    }
    *next = now + delay;
    return true;
}

bool lc_animated_prop(LcScene *s, const char *name, const LcPartKey *keys, unsigned count, float phase,
                      LcVec origin, float yaw, float scale, unsigned color) {
    if (!keys || !count || !isfinite(phase)) {
        return false;
    }
    float sample = lc_clamp(phase, 0, 1) * (count - 1);
    unsigned i = (unsigned)sample;
    float t = sample - i;
    const LcPartKey *a = keys + i, *b = i + 1 < count ? a + 1 : a;
    float dot = 0, length = 0, q[4];
    for (unsigned j = 0; j < 4; ++j) {
        dot += a->rotation[j] * b->rotation[j];
    }
    for (unsigned j = 0; j < 4; ++j) {
        q[j] = a->rotation[j] * (1 - t) + b->rotation[j] * (dot < 0 ? -t : t);
        length += q[j] * q[j];
    }
    if (!(length > .00001f) || !isfinite(length)) {
        return false;
    }
    float x = a->at.x + t * (b->at.x - a->at.x), y = a->at.y + t * (b->at.y - a->at.y),
          z = a->at.z + t * (b->at.z - a->at.z);
    float sn = sinf(yaw), cs = cosf(yaw);
    if (!lc_prop(s, name, origin.x + scale * (cs * x + sn * z), origin.y + scale * y,
                 origin.z + scale * (cs * z - sn * x), yaw, scale, color)) {
        return false;
    }
    for (unsigned j = 0; j < 4; ++j) {
        s->propRotation[s->props - 1][j] = q[j] / sqrtf(length);
    }
    return true;
}

const LcRuntime lc_runtime_v1 = {
    .version = LC_RUNTIME_VERSION,
    .size = sizeof(LcRuntime),
#define LC_SERVICE(ret, name, params, args) .name = name,
#define LC_VOID LC_SERVICE
#include <licornus/runtime.def>
#undef LC_SERVICE
#undef LC_VOID
};
// PlayerStation/TrapdoorPit has a 1.2x footprint and two independent
// hinges along local Z. Rotate the long axis of each box onto the leaf.
static void pit_piece(LcScene *s, float angle, float cx, float cz, float x, float y, float z, float w,
                      float h, float d, float tilt, unsigned color) {
    float sn = sinf(angle), cs = cosf(angle);
    LcBox *b = lc_box(s, cx + z * sn + x * cs, y, cz + z * cs - x * sn, d, h, w, color);
    if (b) {
        b->yaw = angle + LC_PI * .5f;
        b->tilt = tilt;
    }
}
void lc_trapdoor(LcScene *s, float cx, float cz, float angle, float open) {
    cx += .18f * sinf(angle);
    cz += .18f * cosf(angle);
    float turn = lc_smooth(open) * 105 * LC_PI / 180;
    for (int side = -1; side <= 1; side += 2) {
        pit_piece(s, angle, cx, cz, side * .696f, -.055f, 0, .072f, .11f, .96f, 0, 0x545860);
        pit_piece(s, angle, cx, cz, 0, -.055f, side * .456f, 1.32f, .11f, .072f, 0, 0x545860);
        if (open > 0) {
            pit_piece(s, angle, cx, cz, side * .684f, -1.6f, 0, .048f, 3.1f, .864f, 0, 0x100805);
            pit_piece(s, angle, cx, cz, 0, -1.6f, side * .432f, 1.32f, 3.1f, .048f, 0, 0x100805);
        }
        float x = side * (.66f - .33f * cosf(turn)), y = -.33f * sinf(turn);
        float tilt = -side * turn;
        pit_piece(s, angle, cx, cz, x + side * .04f * sinf(turn), y - .04f * cosf(turn), 0, .66f, .08f,
                  .84f, tilt, 0x73401e);
        for (int j = -1; j <= 1; ++j) {
            pit_piece(s, angle, cx, cz, x, y, .228f * j, .552f, .006f, .03f, tilt, 0x999ca0);
        }
    }
}

void lc_confetti(LcScene *s, float x, float z, float time, unsigned color, bool sparks) {
    for (int i = 0; i < (sparks ? 22 : 108); i++) {
        float a = i * 2.4f, t = sparks ? time : fmodf(time + i * .023f, 2.2f);
        float dist = t * (.32f + .31f * (i % 7));
        float h = sparks ? -3.6f + t * (11 + i % 5) - 14 * t * t : 4.7f - t * t;
        LcBox *b = lc_box(s, x + dist * sinf(a), h, z + dist * cosf(a), .065f, .128f, .025f,
                          sparks  ? (i % 2 ? 0xff6c18 : 0xffcc35)
                          : i % 3 ? color
                                  : 0xffd953);
        if (b) {
            b->yaw = t * 5 + a;
            b->tilt = a + t * 8;
        }
    }
}
