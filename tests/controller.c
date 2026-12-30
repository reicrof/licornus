#include <licornus/game.h>
#include <assert.h>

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
int main(void) {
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
