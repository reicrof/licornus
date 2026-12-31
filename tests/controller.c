#include "../src/camera_placement.h"
#include <assert.h>
#include <stddef.h>
_Static_assert(offsetof(LcRound, music) == sizeof(LcRoundInfo), "live-only fields follow the API 6 prefix");
_Static_assert(sizeof(void *) != 8 ||
                   (sizeof(LcPregameContext) == 1592 && offsetof(LcPregameContext, settings) == 1288),
               "preserve API 6 preparation offsets");

static void fall_step(void *state, LcRound *r) {
    LcCharacter *players = state;
    for (unsigned i = 0; i < r->count; ++i) {
        LcIntent in = {.jump = r->pressed & ACTION};
        lc_character_control(&players[i], r, i, &in);
    }
}

static void landings(void) {
    LcGame game = {.step = fall_step};
    LcRound r = {.count = 2};
    LcCharacter players[2] = {lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL),
                              lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL)};
    FallMotion motion[LC_PLAYERS] = {{.active = true, .hips = {1, .4f, 2}},
                                     {.active = true, .hips = {-1, .5f, 1}}};
    assert(lc_character_trip(&players[1], 0));
    step_with_falls(&game, players, &r, motion);
    assert(!players[0].x && !players[0].distance); // A visual-only fall.
    assert(players[1].x == -1 && players[1].distance == -1 && players[1].down);

    motion[1].anchor = motion[1].hips;
    motion[1].hips = (LcVec){-2, .3f, .5f};
    r.time = LC_FALL_SECONDS;
    r.pressed = ACTION;
    step_with_falls(&game, players, &r, motion);
    assert(!players[1].down && players[1].rise && players[1].x == -2 && players[1].distance == -.5f);

    // The controller submits the destination; the host owns the physical handoff.
    LcScene scene = {0};
    lc_character_draw(&players[1], 1, &r, &scene);
    assert(scene.recovering == (1u << 1) && !scene.falling);
    assert(!strcmp(scene.actor[1].clip, "idle") && scene.actor[1].at.y == 0);
    assert(scene.recoveryTime[1] < .0001f);

    // A respawn or teleport supersedes the old pose, even on the same slot.
    assert(lc_character_trip(&players[1], r.time));
    players[1].x = 15;
    step_with_falls(&game, players, &r, motion);
    assert(players[1].x == 15);
    players[1].x = -1;
    step_with_falls(&game, players, &r, NULL);
    assert(players[1].x == -1);
}

static void practice_fall_step(void *state, const LcPregameContext *c, const LcInput *in, float dt) {
    /* A custom exercise owns its simulation snapshot instead of using host state. */
    LcRound round = lc_pregame_round(c);
    round.pressed = in->pressed;
    round.dt = dt;
    fall_step(state, &round);
}
static void practice_fall_draw(const void *state, const LcPregameContext *c, LcScene *scene,
                               LcPresentationOverlay *overlay) {
    (void)overlay;
    const LcCharacter *players = state;
    LcCameraProfile view = lc_camera_profile(LC_CHASE);
    view.pitch = 0;
    LcRound frame = lc_pregame_round(c);
    lc_character_view_profile(scene, &players[0], 0, &frame, &view);
}
static void practice_landings(void) {
    LcPractice practice = {.step = practice_fall_step, .draw = practice_fall_draw};
    LcPregameContext context = {.round_info = {.count = 2}};
    LcInput input = {.active = true};
    LcCharacter players[2] = {lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL),
                              lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL)};
    FallMotion motion[LC_PLAYERS] = {{.active = true, .hips = {1, .4f, 2}, .lift = -.5f},
                                     {.active = true, .hips = {-1, .5f, 1}}};
    assert(lc_character_trip(&players[1], 0));
    step_practice_with_falls(&practice, players, &context, &input, 1.f / 60, motion);
    assert(!players[0].x && players[1].x == -1 && players[1].distance == -1);
    motion[1].anchor = motion[1].hips;
    motion[1].hips = (LcVec){-2, .3f, .5f};
    input.pressed = ACTION;
    context.round_info.time = LC_FALL_SECONDS;
    step_practice_with_falls(&practice, players, &context, &input, 1.f / 60, motion);
    assert(!players[1].down && players[1].rise && players[1].x == -2 && players[1].distance == -.5f);

    LcScene scene = {0}, unscoped = {0};
    LcPresentationOverlay overlay = {0};
    practice_fall_draw(players, &context, &unscoped, &overlay);
    draw_practice_with_falls(&practice, players, &context, &scene, &overlay, motion);
    assert(scene.eye.x == 1 && scene.eye.z == unscoped.eye.z + 2 && scene.eye.y == unscoped.eye.y - .5f);
    practice_fall_draw(players, &context, &scene, &overlay);
    assert(!memcmp(&scene.eye, &unscoped.eye, sizeof scene.eye)); // Borrow ends with the callback.
    players[0].x = 20;
    draw_practice_with_falls(&practice, players, &context, &scene, &overlay, motion);
    assert(scene.eye.x == 20); // Teleport still supersedes a stale solve.
}

static void presentation_fall_step(void *state, const LcPregameContext *c, const LcPresentationTime *t) {
    LcRound r = lc_pregame_round(c);
    r.time = t->elapsed;
    r.pressed = ACTION;
    fall_step(state, &r);
}
static void presentation_fall_draw(const void *state, const LcPregameContext *c,
                                   const LcPresentationTime *t, LcScene *scene,
                                   LcPresentationOverlay *overlay) {
    (void)t;
    practice_fall_draw(state, c, scene, overlay);
}
static void presentation_landings(void) {
    LcCinematic cinematic = {.step = presentation_fall_step, .draw = presentation_fall_draw};
    LcPregameContext c = {.round_info = {.count = 2}};
    LcPresentationTime t = {.elapsed = LC_FALL_SECONDS};
    LcCharacter p[2] = {lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL),
                        lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL)};
    FallMotion motion[LC_PLAYERS] = {{.active = true, .hips = {1, .4f, 2}, .lift = -.5f},
                                     {.active = true, .hips = {-1, .5f, 1}}};
    assert(lc_character_trip(&p[1], 0));
    step_presentation_with_falls(&cinematic, p, &c, &t, motion);
    assert(!p[1].down && p[1].rise && p[1].x == -1 && p[1].distance == -1);
    assert(c.round_info.time == 0); // No mutation of the pending live snapshot.
    LcScene s = {0}, plain = {0};
    LcPresentationOverlay overlay = {0};
    presentation_fall_draw(p, &c, &t, &plain, &overlay);
    draw_presentation_with_falls(&cinematic, p, &c, &t, &s, &overlay, motion);
    assert(s.eye.x == 1 && s.eye.z == plain.eye.z + 2 && s.eye.y == plain.eye.y - .5f);
    presentation_fall_draw(p, &c, &t, &s, &overlay);
    assert(!memcmp(&s.eye, &plain.eye, sizeof s.eye)); // Borrow does not escape the callback.
    cinematic.step = NULL;
    step_presentation_with_falls(&cinematic, p, &c, &t, motion);
}

static void recoveries(void) {
    LcCharacter p = lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL);
    assert(!lc_character_recover(&p, 0));
    assert(lc_character_trip(&p, 1));
    assert(!lc_character_recover(&p, NAN) && !lc_character_recover(&p, 1.1f));
    p.abilities &= ~LC_RAGDOLL;
    assert(!lc_character_recover(&p, 2));
    p.abilities |= LC_RAGDOLL;
    assert(lc_character_recover(&p, 2) && !p.down && p.rise == 2 + LC_RECOVERY_SECONDS);
    assert(!lc_character_recover(&p, 2.1f));
    LcRound r = {.count = 1, .time = 2, .dt = 1.f / 60};
    LcIntent move = {.x = 1, .jump = true, .sprint = true};
    assert(!lc_character_control(&p, &r, 0, &move));
    LcScene s = {0};
    lc_character_draw(&p, 0, &r, &s);
    lc_character_ability(&p, &r, &s);
    assert(s.recovering == 1 && !s.falling && !strcmp(s.actor[0].clip, "idle"));
    assert(s.recoveryTime[0] < .0001f && s.abilityState == LC_ABILITY_ACTIVE);
    p.missing = 1u << LC_LEFT_LEG;
    s = (LcScene){0};
    lc_character_draw(&p, 0, &r, &s);
    assert(s.recovering == 1 && !s.actorPitch[0] && !s.actor[0].at.y);
    assert(!strcmp(s.actor[0].clip, "crawl") && !s.actor[0].time);
    p.missing = 1u << LC_RIGHT_LEG;
    assert(!lc_character_can(&p, LC_JUMP) && !lc_character_can(&p, LC_TACKLE));
    assert(lc_body_point(&p, LC_HEAD).y < .7f);
    r.time = p.rise;
    s = (LcScene){0};
    lc_character_draw(&p, 0, &r, &s);
    assert(!s.recovering && !s.falling && !strcmp(s.actor[0].clip, "crawl"));
    p.moving = true;
    r.time += .25f;
    lc_character_pose(&p, 0, &r, &s, &(LcPose){.clip = "shove"});
    assert(!strcmp(s.actor[0].clip, "crawl") && fabsf(s.actor[0].time - .25f) < .001f);
    assert(lc_character_trip(&p, r.time) && !p.rise);
    s = (LcScene){0};
    lc_character_draw(&p, 0, &r, &s);
    assert(s.falling == 1 && !s.recovering);
    s = (LcScene){0};
    lc_recover(&s, LC_PLAYERS, 0);
    lc_recover(&s, 0, NAN);
    lc_recover(&s, 0, -1);
    lc_recover(&s, 0, LC_RECOVERY_SECONDS);
    assert(!s.recovering);
}

static void contacts(unsigned swap) {
    LcRound r = {.count = 2, .time = 2, .dt = 1.f / 60};
    LcCharacter a = lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL);
    LcCharacter b = lc_character_spawn((LcVec){0, 0, -1}, LC_CHARACTER_ALL);
    LcRoster team = {0};
    unsigned i = swap, j = 1 - swap;
    team.body[i] = &a;
    team.body[j] = &b;
    team.input[i] = (LcIntent){.sprint = true, .d = 1};
    team.input[j] = (LcIntent){.sprint = true, .d = -1};
    lc_characters_step(&team, &r);
    assert(a.down && a.down == b.down && a.ready == b.ready);
    assert(team.contact[i].headOn && team.contact[j].headOn);
    assert(team.contact[i].knocked == (1u << j) && team.contact[j].knocked == (1u << i));
    a = lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL);
    b = lc_character_spawn((LcVec){0, 0, -.85f}, LC_CHARACTER_ALL);
    team.input[j].d = 1;
    lc_characters_step(&team, &r);
    assert(!a.down && !b.down && !team.contact[i].headOn);
    a = lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL);
    b = lc_character_spawn((LcVec){0, 0, -1}, LC_CHARACTER_ALL);
    b.yaw = 0;
    team.input[i] = team.input[j] = (LcIntent){.shove = true};
    lc_characters_step(&team, &r);
    r.time = a.impact;
    team.input[i] = team.input[j] = (LcIntent){0};
    lc_characters_step(&team, &r);
    assert(a.down && b.down && team.contact[i].shove && team.contact[j].shove);
}
static void targeting(void) {
    LcRound r = {.count = 3, .time = 2, .dt = 1.f / 60};
    LcCharacter a = lc_character_spawn((LcVec){0}, LC_CHARACTER_ALL);
    LcCharacter b = lc_character_spawn((LcVec){.4f, 0, -1}, LC_CHARACTER_ALL);
    LcCharacter c = lc_character_spawn((LcVec){0, 0, -1.7f}, LC_CHARACTER_ALL);
    LcRoster team = {.body = {&a, &b, &c}};
    assert(lc_shove_target(&team, &r, 0) == 1);
    b.y = .1f;
    assert(lc_shove_target(&team, &r, 0) == 2);
    b.y = 0;
    b.rise = 3;
    c.distance = 1.8f;
    assert(lc_shove_target(&team, &r, 0) == r.count);
    b.rise = 0;
    b.abilities = LC_MOVE;
    assert(lc_shove_target(&team, &r, 0) == r.count);
    team.body[1] = NULL;
    assert(lc_shove_target(&team, &r, 0) == r.count);
}
static void controls(void) {
    LcRound r = {.count = 1, .time = 2, .dt = 1.f / 60, .held = RIGHT, .pressed = ACTION | THROW | SPRINT};
    LcCharacter p = lc_character_spawn((LcVec){0}, LC_MOVE | LC_SHOVE);
    p.motor.facing = LC_FACE_LOOK;
    LcRoster t = {.body = {&p}, .input = {lc_character_input(&r)}};
    lc_characters_step(&t, &r);
    assert(p.x > 0 && !p.y && !p.sprint && p.yaw == LC_PI && p.impact);
    assert(!lc_character_can(&p, LC_THROW) && lc_character_can(&p, LC_SHOVE));
    p.abilities |= LC_THROW;
    assert(lc_character_can(&p, LC_THROW));
    p.missing = (1u << LC_LEFT_ARM) | (1u << LC_RIGHT_ARM);
    assert(!lc_character_can(&p, LC_THROW) && !lc_character_can(&p, LC_SHOVE));
    LcScene s = {0};
    lc_character_view(&s, &p, 0, &r, (LcCamera){.model = LC_FIRST_PERSON});
    assert(s.hiddenActors == 1 && s.eye.z == 0 && s.eye.x == p.x && s.eye.y > 1.5f);
    r.aimX = .7f;
    r.held = GUARD;
    r.pressed = 0;
    t.input[0] = lc_character_input(&r);
    lc_characters_step(&t, &r);
    assert(p.distance < 0 && fabsf(p.yaw - (LC_PI - .7f)) < .001f);
    t.input[0].look = -.4f;
    lc_characters_step(&t, &r);
    assert(fabsf(p.yaw - (LC_PI + .4f)) < .001f);
    p.motor.facing = LC_FACE_MANUAL;
    p.yaw = 2;
    lc_characters_step(&t, &r);
    assert(p.yaw == 2);
    s = (LcScene){0};
    lc_character_view(&s, &p, 0, &r,
                      (LcCamera){.model = LC_FIXED, .pitch = -1.5f, .distance = 10, .fov = .65f});
    assert(!s.hiddenActors && s.eye.y > 11 && !s.yaw && s.fov == .65f);
    p.abilities = LC_TACKLE;
    float x = p.x;
    t.input[0] = (LcIntent){.x = 1, .sprint = true};
    lc_characters_step(&t, &r);
    assert(p.x == x && !p.sprint);
    p.down = 3;
    r.aimY = 1.4f;
    lc_character_view(&s, &p, 0, &r, (LcCamera){.model = LC_FIRST_PERSON});
    assert(!s.hiddenActors && s.eye.y > .1f);
}
static LcScene camera_frame(const LcCharacter *p, const LcRound *r, const LcCameraProfile *v) {
    LcScene scene = {0};
    lc_character_view_profile(&scene, p, 1, r, v);
    return scene;
}

static void cameras(void) {
    LcCharacter p = lc_character_spawn((LcVec){2, .75f, -4}, LC_CHARACTER_ALL);
    LcRound r = {.time = 1, .count = 2, .aimX = .4f, .aimY = -.3f};
    // The compact runtime 1 entry and the new presets share their default placement.
    for (int lens = LC_CHASE; lens <= LC_FIXED; lens++) {
        LcCameraProfile v = lc_camera_profile(lens);
        LcScene old = {0}, current = camera_frame(&p, &r, &v);
        lc_character_view(&old, &p, 1, &r, (LcCamera){.model = lens});
        assert(!memcmp(&old.eye, &current.eye, sizeof old.eye));
        assert(old.yaw == current.yaw && old.pitch == current.pitch && old.fov == current.fov);
        assert(old.hiddenActors == current.hiddenActors);
    }
    LcCameraProfile chase = lc_camera_profile(LC_CHASE);
    chase.features &= ~(LC_CAMERA_FOLLOW_Y | LC_CAMERA_YAW);
    chase.pitchScale = -2;
    chase.pitch = 0;
    chase.minPitch = -.6f;
    chase.maxPitch = .2f;
    chase.height = 2;
    chase.shoulder = .5f;
    chase.distance = 3;
    chase.fov = .78f;
    LcScene s = camera_frame(&p, &r, &chase);
    assert(!s.yaw && s.pitch == .2f && s.fov == .78f && s.eye.x == 2.5f);
    assert(fabsf(s.eye.y - (2 - 3 * sinf(.2f))) < .00001f);
    assert(chase.pitch == 0 && r.aimY == -.3f && p.y == .75f);
    chase.features |= LC_CAMERA_YAW;
    chase.yawScale = .5f;
    chase.floorY = 1.5f;
    chase.clearance = .25f;
    s = camera_frame(&p, &r, &chase);
    assert(s.yaw == .2f && fabsf(s.eye.y - 1.75f) < .00001f);
    chase.features &= ~LC_CAMERA_FLOOR;
    s = camera_frame(&p, &r, &chase);
    assert(s.eye.y < 1.75f);
    LcCameraProfile eyes = lc_camera_profile(LC_FIRST_PERSON);
    eyes.features &= ~LC_CAMERA_PITCH;
    eyes.crawlHeight = .45f;
    p.missing = 1u << LC_LEFT_LEG;
    s = camera_frame(&p, &r, &eyes);
    assert(s.hiddenActors == 2 && !s.pitch && s.eye.y == p.y + .45f);
    p.down = 2;
    s = camera_frame(&p, &r, &eyes);
    assert(!s.hiddenActors && s.eye.z > -1);
    p.down = 0;
    p.rise = 2;
    s = camera_frame(&p, &r, &eyes);
    assert(!s.hiddenActors && s.eye.z > -1);
    eyes.features &= ~(LC_CAMERA_FALL_BACK | LC_CAMERA_CRAWL);
    s = camera_frame(&p, &r, &eyes);
    assert(s.hiddenActors == 2 && s.eye.y == p.y + 1.61f && s.eye.z == -4);
}

static void touches(unsigned i) {
    unsigned j = 1 - i;
    for (unsigned mask = 0; mask <= 3; ++mask) {
        LcCharacter a = lc_character_spawn((LcVec){0}, LC_MOVE | LC_TACKLE | LC_SHOVE);
        LcCharacter b = lc_character_spawn((LcVec){0, 0, -1}, a.abilities);
        LcRound r = {.count = 2, .time = 2, .dt = 1.f / 60};
        LcRoster team = {0};
        team.body[i] = &a;
        team.body[j] = &b;
        team.input[i] = (LcIntent){.sprint = true, .d = 1};
        team.input[j] = (LcIntent){.sprint = true, .d = -1};
        LcTouches hit;
        lc_characters_touch(&team, &r, mask, &hit);
        assert(hit.tackle[i] == (mask & (1u << j)) && hit.tackle[j] == (mask & (1u << i)));
        assert(hit.headOn[i] == (mask == 3 ? 1u << j : 0));
        assert(!a.down && !b.down && !team.contact[i].knocked);
        a = lc_character_spawn((LcVec){0}, a.abilities);
        b = lc_character_spawn((LcVec){0, 0, -1.3f}, a.abilities);
        team.input[i] = (LcIntent){.shove = true};
        team.input[j] = (LcIntent){0};
        lc_characters_touch(&team, &r, mask, &hit);
        r.time = a.impact;
        team.input[i] = (LcIntent){0};
        lc_characters_touch(&team, &r, mask, &hit);
        assert(hit.shove[i] == (mask & (1u << j)) && !a.down && !b.down);
        a.impact = r.time;
        b.y = 1;
        lc_characters_touch(&team, &r, 3, &hit);
        assert(!hit.shove[i] && !hit.tackle[i]);
    }
}
static void effects(void) {
    static LcScene scene;
    LcVolume mist = {LC_MIST, {0, 1, 0}, {4, 2, 3}, 0x536078, .05f, .01f};
    assert(!lc_volume(NULL, mist));
    LcVolume invalid = mist;
    invalid.at.z = NAN;
    assert(!lc_volume(&scene, invalid));
    invalid = mist;
    invalid.size.y = 0;
    assert(!lc_volume(&scene, invalid));
    invalid = mist;
    invalid.scatter = -1;
    assert(!lc_volume(&scene, invalid));
    lc_sunbeam(&scene, (LcVec){0, 3, 0}, 4, 2, .05f);
    assert(scene.volumes == 1 && scene.volume[0].kind == LC_SHAFT);
    unsigned capacity = sizeof scene.volume / sizeof *scene.volume;
    for (unsigned i = 1; i < capacity; i++) {
        assert(lc_volume(&scene, mist));
    }
    assert(!lc_volume(&scene, mist) && scene.volumes == capacity);
    for (unsigned i = 0; i < 2; i++) {
        lc_motes(&scene, (LcVec){0}, (LcVec){1, 1, 1}, 52, 0xaadeff, .03f, .25f);
    }
    assert(scene.burstCount == 2 && !memcmp(&scene.bursts[0].at, &scene.bursts[1].at, sizeof(LcVec)));
    assert(lc_mark(&scene.marks, 20, LC_TREAD, (LcVec){0}, .8f, .2f));
    assert(!lc_mark(&scene.marks, 10, LC_SCORCH, (LcVec){0}, .8f, .2f));
    assert(!lc_mark(&scene.marks, 20, LC_DART_WALL + 1, (LcVec){0}, .8f, .2f));
}

int main(void) {
    effects();
    LcRound results = {.count = 4};
    const float progress[LC_PLAYERS] = {9, 7, 9, 7};
    lc_rank_progress(&results, progress, -1);
    assert(results.place[0] == 1 && results.place[2] == 1 && results.place[1] == 3 &&
           results.place[3] == 3);
    lc_rank_progress(&results, progress, 2);
    assert(results.place[2] == 1 && results.place[0] == 2 && results.place[1] == 3 &&
           results.place[3] == 3);
    LcVec travel = {0, 0, -4}, start = {0, 0, 3}, normal = {0};
    assert(lc_cast_sphere(start, travel, 1) == .5f);
    assert(lc_cast_sphere(start, lc_vmul(travel, -1), 1) > 1);
    assert(lc_cast_cylinder((LcVec){0, 3, 0}, (LcVec){0, -4, 0}, .4f, 0, 1) == .5f);
    assert(lc_cast_cylinder((LcVec){0, 3, 0}, travel, .4f, 0, 1) > 1);
    assert(lc_cast_box(start, travel, (LcVec){1, 1, 1}, &normal) == .5f && normal.z == 1);
    assert(lc_cast_box((LcVec){2, 0, 3}, travel, (LcVec){1, 1, 1}, NULL) > 1);
    assert(lc_vreflect(travel, normal).z == 4 && lc_aim(0, 0).z == -1);
    assert(lc_ion_launch(0) == 18 && lc_ion_launch(lc_ion_charge(0, 5)) == 63);
    assert(lc_ion_battery(1, true, 6) == 0 && lc_ion_battery(0, false, 10) == 1);
    LcBindings moveKeys = {0};
    lc_bind_movement(&moveKeys);
    assert(moveKeys.count == 4 && moveKeys.actions[0].bit == LEFT && moveKeys.actions[0].keys[0] == 'A');
    assert(moveKeys.actions[2].bit == BOOST && moveKeys.actions[2].keys[1] == LC_KEY_UP);
    assert(lc_limit((LcXZ){3, 4}, 10).x == 3);
    assert(lc_limit((LcXZ){3, 4}, 2.5f).z == 2);
    assert(lc_limit((LcXZ){3, 4}, -1).z == 0);
    LcRound result = {.count = 3, .winner = -1};
    lc_points(&result, 0, -2);
    lc_points(&result, 1, 0);
    lc_points(&result, 2, 0);
    assert(lc_leaders(&result, 1) == 1 && lc_leaders(&result, 7) == 6);
    lc_share_win(&result, lc_leaders(&result, 7));
    lc_win(&result, 0);
    assert(lc_winners(&result) == 6 && result.winner == 1);
    LcLabels labels = {0};
    assert(lc_reserve_label(&labels, 100, 12, 60, 20));
    assert(!lc_reserve_label(&labels, 101, 10, 80, 20));
    assert(lc_reserve_label(&labels, 101, 34, 20, 20));
    LcScene board = {0};
    assert(!lc_attach(&board, LC_PLAYERS, "Hand", "cup", (LcVec){0}, 0, 1, 0));
    assert(!lc_attach(&board, 0, "", "cup", (LcVec){0}, 0, 1, 0));
    assert(lc_attach(&board, 3, "RightHand", "cup", (LcVec){0, 1, 0}, 0, 1, 0));
    assert(board.mounted == 8 && board.props == 1 && board.mount[0].seat == 4);
    assert(!strcmp(board.mount[0].joint, "RightHand") && board.prop[0].at.y == 1);
    lc_look_at(&board, (LcVec){0}, (LcVec){1, 1, 0}, 1);
    assert(fabsf(board.yaw - LC_PI / 2) < .001f && fabsf(board.pitch - LC_PI / 4) < .001f);
    assert(!lc_segment(&board, (LcVec){0}, (LcVec){0}, .2f, 0));
    LcBox *beam = lc_segment(&board, (LcVec){0}, (LcVec){0, 3, 4}, 1, 0);
    assert(beam && beam->size.z == 5 && beam->tilt < 0);
    board = (LcScene){0};
    LcPointer cursor = {.x = .5f, .y = .5f, .inside = true};
    assert(lc_over(cursor, 640, 360, 1, 1) && !lc_over(cursor, 0, 0, 640, 360));
    lc_image(&board.canvas, "card", 0, 0, 100, 200, 255);
    lc_text(&board.canvas, 0, 0, 90, 16, 0xffffff, "%d", 42);
    assert(board.canvas.images && board.canvas.ink[1].offset == 5);
    assert(!strcmp(board.canvas.strings + board.canvas.ink[1].offset, "42"));
    for (int j = 0; j < 300; ++j) {
        lc_panel(&board.canvas, 0, 0, 10, 20, 0, 0xffffff, 127);
    }
    assert(board.canvas.count == 256 && board.canvas.used == 8);
    assert(!lc_radial_copies(&board, 0, 6));
    lc_box(&board, 2, 0, 0, 1, 1, 1, 0xffffff);
    assert(!lc_radial_copies(&board, 0, 33));
    assert(lc_radial_copies(&board, 0, 6));
    assert(!lc_radial_copies(&board, 0, 3));
    assert(board.radialLength == 1 && board.radialCopies == 6);
    lc_score_label(&board, 1, 14);
    assert(board.scoredLabels == 2 && board.labelScore[1] == 14);
    lc_player_label(&board, 1, (LcVec){3, 4, 5});
    assert(board.nameplates && board.labelOnly == 2 && board.actor[1].at.z == 5 && !board.actor[1].scale);

    LcRound r = {.pressed = ACTION | THROW | RECALL};
    LcInput local = lc_input(&r);
    assert(lc_take_press(&local, THROW | RECALL) && !lc_take_press(&local, THROW));
    LcIntent in = lc_player_intent(local);
    assert(in.jump && !in.shove && !in.fall && r.pressed == (ACTION | THROW | RECALL));
    for (int i = 0; i < 12; i++) {
        assert(lc_try_sound(&r, "press") == (i < 8));
    }
    assert(!strcmp(r.sound, "press,press,press,press,press,press,press,press"));
    assert(!lc_try_sound(&r, "bad,id"));
    LcScene hud = {0};
    lc_item(&hud, "Shell", THROW, false);
    lc_reticle(&hud, .35f, .23f);
    assert(hud.itemUnavailable && hud.itemAction == THROW && hud.customReticle && hud.reticleX == .35f);
    touches(0);
    touches(1);
    cameras();
    landings();
    practice_landings();
    presentation_landings();
    recoveries();
    contacts(0);
    contacts(1);
    targeting();
    controls();
    unsigned seed = 12, last = 0, slots[12], bits = 0;
    lc_shuffle(&seed, slots, 12);
    for (unsigned i = 0; i < 12; i++) {
        bits |= 1u << slots[i];
        unsigned old = last;
        assert(lc_take(&seed, &last, 3) + 1 != old);
    }
    assert(bits == 4095 && lc_crossed(.2f, .2f, .01f) && !lc_crossed(.21f, .2f, .01f));
    float at = 0;
    assert(lc_sweep((LcXZ){-1, 0}, (LcXZ){2, 0}, &at) == 0 && at == .5f);
    assert(lc_cooldown(&at, .5f, 1) && !lc_cooldown(&at, 1, 1));
}
