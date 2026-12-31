#include <assert.h>
#define LC_ENTRY rules
#include "game.c"
static void check_intro_cast(void) {
    Race story = {0};
    LcPregameContext c = {.count = 2, .round_info = {.count = 2, .capabilities = LC_CHARACTER_ALL}};
    intro_begin(&story, &c, LC_PREP_CINEMATIC);
    LcPresentationTime t = {.phase = LC_PREP_CINEMATIC, .elapsed = 0, .previous = -.01f, .duration = 10};
    LcScene s = {0};
    LcPresentationOverlay overlay = {0};
    intro_draw(&story, &c, &t, &s, &overlay);
    assert(s.actor[4].scale > 0 && !s.actor[5].scale);
    assert(c.count == 2 && c.round_info.count == 2);
}
static void test_items(Race *c, LcRound *r) {
    Intent in = local_intent(c->runner, lc_input(r));
    if (c->runner->useItem) {
        assert(!in.fall && !in.shove);
    }
    items(c, r);
}

static void move(Race *c, LcRound *r, unsigned i, Intent input) {
    LcRoster team = {0};
    team.input[i] = input;
    advance_race(c, r, &team, 1u << i);
}

static void check_sand(void) {
    Race c = {0};
    LcRound r = {.capabilities = LC_CHARACTER_ALL, .count = 1, .dt = 1.f / 60, .seed = 12};
    initialize(&c, &r);
    for (unsigned i = 0; i < 30; ++i) {
        move(&c, &r, 0, (Intent){.d = 1});
        r.time = ++r.tick * r.dt;
    }
    assert(c.sand.sequence >= 2);
    assert(c.sand.contacts[0].x * c.sand.contacts[1].x < 0);
    unsigned steps = c.sand.sequence;
    for (unsigned i = 0; i < 15; ++i) {
        move(&c, &r, 0, (Intent){.jump = !i, .d = 1});
        r.time = ++r.tick * r.dt;
    }
    assert(c.runner->body.y > 0 && c.sand.sequence == steps);

    // A continuous scrape ends at the bounce. Returning along the same
    // line must not erase the incoming groove or join unrelated objects.
    c.wallCount = 0;
    c.objects[0] = (Object){.at = {29.35f, 11}, .dir = {1, 0}, .kind = SHELL};
    for (unsigned i = 0; i < 6; ++i) {
        test_items(&c, &r);
        r.time = ++r.tick * r.dt;
    }
    assert(c.objects[0].bounces == 1 && c.tracks.sequence == 2);
    const LcSandTrack *in = c.tracks.ring, *out = in + 1;
    assert(in->kind == LC_TRACK_SLIDE && in->bx == out->ax && out->bx < in->bx);

    // An exact reversal can have zero net travel and still leave a trail.
    LcSandTracks turn = {0};
    unsigned cursor = 0;
    LcXZ a = {0, -10}, b = {.25f, -10};
    lc_sand_track(&c.sand, &turn, &cursor, 10, LC_TRACK_SLIDE, a, b);
    lc_sand_track(&c.sand, &turn, &cursor, 11, LC_TRACK_SLIDE, b, a);
    assert(turn.sequence == 2 && turn.ring[0].bx == 25 && turn.ring[1].bx == 0);

    c.bomb = (Point){2, 44};
    c.launch = 0;
    for (unsigned i = 0; i <= 95; ++i) {
        float t = i * r.dt;
        bomb_contact(&c, i, t, r.dt, false);
        if (t < touchdown) {
            assert(c.tracks.sequence == 2);
        }
    }
    assert(c.tracks.sequence == 3 && c.tracks.ring[2].kind == LC_TRACK_SKID);
    assert(c.tracks.ring[2].bx == 200 && c.tracks.ring[2].bz == 1400);
    bomb_contact(&c, 240, 4, r.dt, true);
    assert(c.sand.sequence == steps);
    assert(c.blast.tick == 240 && c.blast.radius == blastRadius);
    assert(c.blast.at.x == 2 && c.blast.at.z == -44);
    r.tick = 240;
    r.time = 4;

    LcScene s = {0};
    draw(&c, &r, &s);
    assert(s.sandCover.thickness > 0 && s.sandCover.thickness < .025f);
    assert(s.sand.tick == r.tick && s.sandTracks.sequence == c.tracks.sequence);
    unsigned rocks = 0;
    for (unsigned i = 0; i < s.props; i++) {
        if (!strcmp(s.prop[i].name, "stone")) {
            assert(s.prop[i].at.y > s.sandCover.thickness);
            ++rocks;
        }
    }
    for (unsigned i = 0; i < s.copies; i++) {
        if (!strcmp(s.prop[s.copy[i].source].name, "stone")) {
            assert(s.copy[i].at.y > s.sandCover.thickness);
            ++rocks;
        }
    }
    assert(rocks == ROCKS);
    assert(s.sandHistory.recovery == 40 && s.sand.sequence == steps && !s.sandHistory.count);
    for (int t = 0; t < 3; t++) {
        s = (LcScene){0};
        r.tick = 240 + (t == 1);
        draw(&c, &r, &s);
        unsigned blasts = 0;
        for (unsigned i = 0; i < s.burstCount; i++) {
            blasts += s.bursts[i].kind == LC_BLAST;
        }
        assert(blasts == (r.tick == 240));
    }
}

static void fall_bounds(void) {
    Race c = {0};
    LcRound r = {.count = 1, .dt = 1.f / 60};
    LcCharacter *p = &c.runner[0].body;
    *p = lc_character_spawn((LcVec){30, 0, 1}, LC_CHARACTER_ALL);
    assert(lc_character_trip(p, 0));
    move(&c, &r, 0, (Intent){0});
    assert(p->down && p->x == 29.6f && p->distance == 0);

    // Even the last solve before getting up can put the runner inside cover.
    c.wallCount = 1;
    c.walls[0] = (Wall){.at = {0, 14}, .height = 2, .width = 5};
    p->x = 0;
    p->distance = 14.2f;
    r.time = p->down;
    move(&c, &r, 0, (Intent){.jump = true});
    assert(!p->down && p->rise > r.time && fabsf(p->distance - 14.8f) < .001f && c.runner[0].outside);
}

// Reference poses from the original chase camera, including the scripted intro.
static void check_camera(void) {
    Race c = {0};
    LcRound r = {.capabilities = LC_CHARACTER_ALL, .count = 2, .dt = 1.f / 60, .seed = 12};
    initialize(&c, &r);
    LcCharacter *p = &c.runner->body;
    p->x = 1.25f;
    p->distance = 30;
    c.wallCount = 0;
    const struct {
        float time, aimX, aimY;
        LcVec eye;
        float yaw, pitch, fov;
    } shots[] = {
        {-10, .43f, -.21f, {-4, 3.6f, -104}, .35f, -.04f, .87f},
        {-.5f, .43f, -.21f, {.361837f, 7.301699f, -56.245735f}, -.015f, -.43208f, .9586f},
        {0, .43f, -.21f, {-1.276327f, 5.003397f, -24.491472f}, .43f, -.524159f, LC_PI / 3},
        {1, 0, 0, {1.25f, 3.663119f, -23.342604f}, 0, -LC_PI * .1f, LC_PI / 3},
        {1, 0, -1.5f, {1.25f, 8.077847f, -27.605856f}, 0, -1.22173f, LC_PI / 3},
        {1, 0, 1.5f, {1.25f, 2.110087f, -23.026638f}, 0, -.087266f, LC_PI / 3},
    };
    for (unsigned i = 0; i < sizeof shots / sizeof shots[0]; i++) {
        r.time = shots[i].time;
        r.aimX = shots[i].aimX;
        r.aimY = shots[i].aimY;
        LcScene s = {0};
        if (r.time < 0) {
            float story = r.time + 10;
            r.time = 0;
            courtyard_draw(&c, &r, &s, story);
        } else {
            draw(&c, &r, &s);
        }
        assert(fabsf(s.eye.x - shots[i].eye.x) < .00002f && fabsf(s.eye.y - shots[i].eye.y) < .00002f &&
               fabsf(s.eye.z - shots[i].eye.z) < .00002f);
        assert(fabsf(s.yaw - shots[i].yaw) < .000002f && fabsf(s.pitch - shots[i].pitch) < .000002f &&
               fabsf(s.fov - shots[i].fov) < .000002f);
    }
    r.aimY = 0;
    c.wallCount = 1;
    c.walls[0] = (Wall){.at = {1, 29.65f}, .width = 5, .height = 2.2f};
    LcScene s = {0};
    draw(&c, &r, &s);
    assert(fabsf(s.pitch + atan2f(.94f, .6f)) < .000002f);
    // A jump can clear the cover. Sideways views and broken cover should not move the camera.
    p->y = .92f;
    s = (LcScene){0};
    draw(&c, &r, &s);
    assert(fabsf(s.eye.y - 4.583119f) < .00002f);
    p->y = 0;
    r.aimX = LC_PI / 2;
    s = (LcScene){0};
    draw(&c, &r, &s);
    assert(fabsf(s.eye.x + 5.407396f) < .00002f && s.pitch == -LC_PI * .1f);
    c.walls[0].broken = 1;
    r.aimX = 0;
    s = (LcScene){0};
    draw(&c, &r, &s);
    assert(s.pitch == -LC_PI * .1f);
    r.aimX = LC_PI;
    p->distance = FINISH;
    s = (LcScene){0};
    draw(&c, &r, &s);
    assert(s.eye.z == -115.5f);
}

static void check_effects(void) {
    for (int shot = 0; shot <= 1; shot++) {
        Race c = {0};
        LcRound r = {.capabilities = LC_CHARACTER_ALL,
                     .dt = 1.f / 60,
                     .time = 1,
                     .tick = 60,
                     .seed = 55,
                     .count = 2,
                     .winner = -1};
        initialize(&c, &r);
        c.wallCount = 0;
        c.until = 4;
        c.signal = shot ? RED : GREEN;
        c.runner[0].body.x = 0;
        c.runner[0].body.distance = 12;
        c.runner[0].outside = true;
        r.held = shot ? BOOST : 0;
        c.prizes[0].at = (Point){0, 12};
        for (int frame = 0; frame < 5; ++frame) {
            step(&c, &r);
            r.time = ++r.tick * r.dt;
            for (int repeat = 0; repeat < 2; repeat++) {
                LcScene s = {0};
                draw(&c, &r, &s);
                int sparks = 0;
                for (unsigned i = 0; i < s.burstCount; ++i) {
                    sparks +=
                        s.bursts[i].kind == LC_SPARK && s.bursts[i].color == (shot ? 0xd91927u : 0xffcc31u);
                }
                assert(sparks == (frame == 0));
                unsigned bright = 0;
                for (unsigned k = 0; k < s.boxes; ++k) {
                    bright += s.radiance[k] != 0;
                }
                if (shot) {
                    assert(bright == 2 && s.lights >= 3 && s.lights <= 8 && s.bloomStrength > 0);
                } else {
                    assert(!bright && !s.lights);
                }
            }
        }
    }
}

static void check_audio(void) {
    Race c = {0};
    LcRound r = {.capabilities = LC_CHARACTER_ALL, .count = 6, .winner = -1, .dt = 1.f / 60};
    initialize(&c, &r);
    step(&c, &r);
    LcScene frame = {0};
    draw(&c, &r, &frame);
    assert(frame.audio.count == 2 && !strcmp(frame.audio.cues[0].id, "start"));
    assert(!strncmp(frame.audio.cues[1].id, "green", 5) && frame.audio.cues[1].delay > 1.35f);
    unsigned events = 0;
    for (int i = 0; i < 600; i++) {
        LcPresentationTime t = {.phase = LC_PREP_CINEMATIC,
                                .elapsed = i * r.dt,
                                .previous = (i - 1) * r.dt,
                                .dt = r.dt,
                                .duration = 10};
        frame = (LcScene){0};
        LcPregameContext context = {0};
        memcpy(&context.round_info, &r, sizeof context.round_info);
        LcPresentationOverlay overlay = {0};
        intro_draw(&c, &context, &t, &frame, &overlay);
        unsigned blasts = 0;
        for (unsigned j = 0; j < frame.burstCount; j++) {
            blasts += frame.bursts[j].kind == LC_BLAST;
        }
        assert(blasts == (i == 538));
        if (i >= 538) {
            assert(!frame.warning.radius && frame.sandHistory.blast[0].tick == 538);
            assert(frame.sandHistory.blast[0].radius == blastRadius && frame.sand.tick == (unsigned)i);
        }
        if (i == 54) {
            assert(frame.lights >= 3 && frame.bloomStrength > 0);
        }
        if (i == 450) {
            assert(frame.warning.radius == blastRadius && frame.warning.at.z == -99);
            assert(fabsf(frame.warning.remaining - .48667f) < .001f);
        }
        if (i == 590) {
            assert(!frame.warning.radius);
        }
        if (!i) {
            assert(frame.audio.count == 5 && !strcmp(frame.audio.cues[0].id, "intro"));
            assert(!strcmp(frame.audio.cues[2].id, "laser") && frame.audio.cues[2].delay == .35f);
        } else if (frame.audio.count) {
            const char *expected[] = {"taunt", "flip", "blast"};
            assert(events < 3 && !strcmp(frame.audio.cues[0].id, expected[events]));
            events++;
        }
    }
    assert(events == 3);
    r.tick = 60;
    r.time = 1;
    r.sound[0] = 0;
    c.signal = TURN;
    c.until = 1;
    c.audio.out.count = 0;
    signal_step(&c, &r);
    LcCues *out = &c.audio.out;
    assert(c.signal == CHARGE && out->count == 1);
    r.time = c.until;
    signal_step(&c, &r);
    assert(c.signal == RED && !strcmp(r.sound, "charge,armed"));
    assert(!strncmp(out->cues[0].id, "red", 3) && out->cues[0].kind == LC_ANNOUNCEMENT);
    // Five simultaneous hits produce one burst. The streak replaces the reaction.
    r.sound[0] = 0;
    out->count = 0;
    for (int i = 0; i < 5; ++i) {
        caught(&c, &r, i, true);
    }
    assert(!strcmp(r.sound, "laser,impact") && !c.audio.reaction);
    assert(out->count == 1 && !strcmp(out->cues[0].id, "streak") && out->cues[0].delay > .89f);
    for (int red = 0; red < 2; ++red) {
        unsigned previous = 0, seen = 0;
        for (int i = 0; i < 30; ++i) {
            out->count = 0;
            announce_light(&c.audio, red, 0);
            unsigned take = red ? c.audio.lastRed : c.audio.lastGreen;
            assert(take >= 1 && take <= 3 && take != previous);
            seen |= 1u << (take - 1);
            previous = take;
        }
        assert(seen == 7);
    }
    LcCues cues = {0};
    assert(!lc_cue(&cues, "", LC_EFFECT, 0) && !lc_cue(&cues, "bad", LC_EFFECT, NAN));
    for (int i = 0; i < LC_CUES; ++i) {
        assert(lc_cue(&cues, "impact", LC_EFFECT, 0));
    }
    assert(!lc_cue(&cues, "extra", LC_VOICE, 0));
}

static void check_rewards(void) {
    Race c = {0};
    LcRound r = {.capabilities = LC_CHARACTER_ALL, .time = 1, .tick = 60, .dt = 1.f / 60, .count = 2};
    initialize(&c, &r);
    Runner *p = c.runner;
    p->body.x = c.prizes[0].at.x;
    p->body.distance = c.prizes[0].at.d;
    p[1].body.distance = p->body.distance + 3;
    p[1].body.x = p->body.x;
    unsigned seed = r.seed;
    test_items(&c, &r);
    assert(p->held && c.prizes[0].until == 11 && !strcmp(r.sound, "pickup") && seed == r.seed);
    c.wallCount = 0;
    p->held = SHELL;
    r.pressed = RECALL;
    test_items(&c, &r);
    assert(p->held == SHELL && p->releaseAt > r.time && c.objects[0].kind == EMPTY);
    assert(!c.tracks.sequence);
    r.aimX = LC_PI * .5f; // Turning after the windup cannot steer the released shell.
    r.time += .16f;
    test_items(&c, &r);
    assert(!p->held && c.objects[0].kind == SHELL && fabsf(c.objects[0].dir.d - 1) < .001f);
    for (int i = 0; i < 12; i++) {
        r.time += r.dt;
        test_items(&c, &r);
    }
    assert(!c.objects[0].kind && p[1].body.down && !p->held);
    assert(c.tracks.sequence && c.tracks.ring[0].kind == LC_TRACK_SLIDE);
    r.pressed = 0;
    r.time = 11;
    test_items(&c, &r);
    assert(p->held && c.prizes[0].until == 21);
    p->held = PEEL;
    p[1].body.down = 0;
    p[1].body.distance = p->body.distance - .65f;
    r.pressed = RECALL;
    test_items(&c, &r);
    r.time += .16f;
    test_items(&c, &r);
    assert(p[1].body.down && !p->body.down);
    for (int i = 0; i < 1000; i++) {
        assert(reward(&c, 0, 2) != BLUE);
    }
    for (int k = WOOFER; k <= BLUE; k++) {
        unsigned strokes = c.tracks.sequence, marks = c.sand.sequence;
        p[1].body.down = 0;
        p[1].body.distance = p->body.distance + 7;
        p->held = (enum Reward)k;
        for (int j = 0; j < 100; j++) {
            r.time += r.dt;
            test_items(&c, &r);
        }
        assert(!p->held && p[1].body.down && !p->body.down);
        assert(c.tracks.sequence == strokes);
        assert(c.sand.sequence == marks + (k == BLUE));
    }
}

static void check_aim(void) {
    Race c = {.itemSeed = 1};
    LcRound r = {.capabilities = LC_CHARACTER_ALL,
                 .time = 2,
                 .count = 3,
                 .tick = 120,
                 .dt = 1.f / 60,
                 .aimX = LC_PI * .5f,
                 .pressed = THROW};
    Runner *p = c.runner;
    *p =
        (Runner){.body.abilities = LC_CHARACTER_ALL, .held = SHELL, .body.distance = 16, .body.yaw = LC_PI};
    p[1] = (Runner){.body.abilities = LC_CHARACTER_ALL, .body.distance = 16, .body.x = 4};
    p[2] = (Runner){.body.abilities = LC_CHARACTER_ALL, .body.distance = 20, .body.x = -5, .respawn = 4};
    LcScene preview = {0};
    draw_held_item(&c, &r, &preview);
    assert(!preview.boxes && preview.props == 1 && !strcmp(preview.prop[0].name, "shell"));
    assert(leader_target(&c, &r, 0) == 1);
    p->body.abilities &= ~LC_THROW;
    test_items(&c, &r);
    assert(!p->releaseAt && p->held == SHELL);
    p->body.abilities |= LC_THROW;
    test_items(&c, &r);
    assert(p->releaseAt > r.time && p->aim.x > .99f);
    r.aimX = -LC_PI / 2;
    r.pressed = 0;
    for (int k = 0; k < 30; k++) {
        r.time += r.dt;
        test_items(&c, &r);
    }
    assert(p[1].body.down && !p->held && !p->body.down);
    p[1].body.distance = 3;
    p->held = BLUE;
    r.pressed = THROW;
    test_items(&c, &r);
    assert(leader_target(&c, &r, 0) < 0 && !p->releaseAt && p->held == BLUE);
    preview = (LcScene){0};
    draw(&c, &r, &preview);
    assert(preview.itemUnavailable && !strcmp(preview.itemLabel, "Waiting for target"));
    p[1].body.down = 0;
    p[1].body.distance = 24;
    preview = (LcScene){0};
    draw(&c, &r, &preview);
    assert(!preview.itemUnavailable && preview.itemAction == (THROW | RECALL));
}

static void check_injuries(void) {
    Race c = {.signal = RED, .until = 12};
    Runner *p = c.runner;
    LcRound r = {
        .capabilities = LC_CHARACTER_ALL, .time = 1, .count = 1, .tick = 60, .dt = 1.f / 60, .winner = -1};
    *p = (Runner){.body.abilities = LC_CHARACTER_ALL,
                  .body.distance = 14,
                  .body.speed = 5,
                  .body.yaw = LC_PI,
                  .held = SHELL};
    // A narrow gap exposes just the left arm. Cover can then hide every remaining part.
    c.wallCount = 1;
    c.walls[0] = (Wall){.at = {-1, 15}, .height = 2.2f, .width = 2.5f};
    assert(exposed(&c, p) == (1u << LC_LEFT_ARM));
    assert(shoot(&c, &r, 0));
    assert(p->body.down && !p->respawn && !p->faults && p->held == SHELL);
    assert(p->body.missing == (1u << LC_LEFT_ARM) && drain(p) == 2.5f);
    assert(!shoot(&c, &r, 0));
    LcScene view = {0};
    draw(&c, &r, &view);
    assert(view.hidden[0] == p->body.missing && view.separation[0].regions == p->body.missing &&
           *view.vitalityLabel);
    assert(view.separation[0].velocity[LC_LEFT_ARM].y > 0);
    r.time = 2;
    p->body.down = 0;
    assert(!exposed(&c, p) && !shoot(&c, &r, 0));
    c.walls[0].at.x = 1;
    assert(shoot(&c, &r, 0) && lc_no_arms(&p->body) && !p->held && drain(p) == 5);
    c.wallCount = 0;
    c.signal = GREEN;
    r.time = 4;
    p->body.down = 0;
    move(&c, &r, 0, (Intent){.shove = true});
    assert(!p->body.impact);
    c.shotSeed = 0;
    assert(shoot(&c, &r, 0) && lc_crawling(&p->body) && drain(p) == 7.5f);
    r.time = 6;
    move(&c, &r, 0, (Intent){.jump = true});
    view = (LcScene){0};
    draw(&c, &r, &view);
    assert(view.recovering & 1);
    assert(view.nameplateFadeDistance == FINISH / 2 && !view.actorPitch[0] &&
           !strcmp(view.actor[0].clip, "crawl"));
    r.time = p->body.rise;
    float start = p->body.distance;
    move(&c, &r, 0, (Intent){.d = 1, .jump = true, .sprint = true});
    assert(fabsf(p->body.distance - start - 2.5f * r.dt) < .0001f && !p->body.y && !p->body.sprint);
    p->body.missing |= 1u << LC_RIGHT_LEG;
    start = p->body.distance;
    move(&c, &r, 0, (Intent){.d = 1});
    assert(lc_immobilized(&p->body) && start == p->body.distance);
    p->bloodLoss = 99.99f;
    move(&c, &r, 0, (Intent){0});
    assert(p->respawn && p->faults == 1);
    r.time = p->respawn;
    for (int j = 0; j < ROCKS; j++) {
        c.rock[j] = (Point){22, 22};
    }
    move(&c, &r, 0, (Intent){0});
    assert(!p->body.missing && !p->bloodLoss && !p->respawn && p->faults == 1);
    // Central, nonfatal torso hit drains five units per second and has no separated branch.
    *p = (Runner){.body.abilities = LC_CHARACTER_ALL, .body.distance = 20, .body.yaw = LC_PI};
    c.shotSeed = 1600;
    assert(shoot(&c, &r, 0) && p->torsoHits == 1 && drain(p) == 5 && !p->body.missing);
    // Cover and bomb distance determine injury per part.
    *p = (Runner){.body.abilities = LC_CHARACTER_ALL, .body.distance = 20, .body.yaw = LC_PI};
    c.bomb = (Point){8.4f, 20};
    blast_hit(&c, &r, 0);
    assert(p->body.missing == (1u << LC_LEFT_ARM) && !p->respawn);
    *p = (Runner){.body.abilities = LC_CHARACTER_ALL, .body.distance = 20, .body.yaw = LC_PI};
    c.wallCount = 1;
    c.walls[0] = (Wall){.at = {0, 22}, .width = 5, .height = 2.2f};
    c.bomb = (Point){0, 23};
    blast_hit(&c, &r, 0);
    assert(!p->body.down && !p->respawn && !p->body.missing);
}

static void check_stains(void) {
    Race c = {0};
    LcRound r = {.capabilities = LC_CHARACTER_ALL, .dt = 1.f / 60, .time = 1, .tick = 60, .count = 1};
    c.runner->body = lc_character_spawn((LcVec){0, 0, -20}, LC_CHARACTER_ALL);
    separate(c.runner, LC_RIGHT_ARM, (LcVec){0, 1.2f, -20}, (LcVec){0, 3, -70});
    LcScene scene = {0};
    draw(&c, &r, &scene);
    assert(scene.groundProp && scene.bloodyCuts && scene.separation[0].regions == (1u << LC_RIGHT_ARM));
    assert(scene.markTick == r.tick && !scene.marks.sequence && !scene.fragments);
    LcMarks marks = {0};
    LcVec limb = {1, 0, -20};
    for (unsigned i = 1; i <= 6; ++i) {
        assert(lc_mark(&marks, i, LC_BLOOD_DROPS, limb, .1f, 0));
    }
    assert(!lc_mark(&marks, 0, LC_BLOOD_POOL, limb, .5f, 0));
    for (unsigned i = 0; i < LC_MARKS; i++) {
        assert(lc_mark(&marks, i + 720, LC_BLOOD_DROPS, limb, .1f, 0));
    }
    assert(marks.sequence == LC_MARKS + 6 && marks.ring[5].tick == 719 + LC_MARKS);
}

int main(void) {
    check_intro_cast();
    check_sand();
    fall_bounds();
    check_camera();
    check_effects();
    check_stains();
    check_aim();
    check_injuries();
    check_rewards();
    check_audio();
    for (unsigned seed = 1; seed <= 128; seed++) {
        LcRound r = {.capabilities = LC_CHARACTER_ALL, .count = 2, .seed = seed};
        Race c = {0};
        initialize(&c, &r);
        assert(c.wallCount <= WALLS && c.wallCount >= 8);
        assert(c.walls[0].at.d == 54.65f);
        unsigned boards = 0;
        for (unsigned i = 0; i < c.wallCount; i++) {
            boards += c.walls[i].material == BOARD;
        }
        assert(boards >= 1 && boards <= 2);
    }
    Race race = {0};
    LcRound r = {.capabilities = LC_CHARACTER_ALL, .count = 2, .winner = -1, .dt = 1.f / 60};
    initialize(&race, &r);
    step(&race, &r);
    r.tick++;
    Runner *p = race.runner;
    p->body.distance = 14;
    race.signal = RED;
    race.shotSeed = 1112; // Force a headshot at long range.
    r.held = LEFT;
    step(&race, &r);
    assert(p->respawn > 0 && p->faults == 1 && p->body.missing == (1u << LC_HEAD));
    r.held = 0;
    r.time = .8f;
    step(&race, &r);
    assert(!p->respawn && p->body.distance == 0);
    race.signal = GREEN;
    r.held = BOOST | RIGHT;
    step(&race, &r);
    assert(fabsf(hypotf(p->body.x - p->startX, p->body.distance) - p->body.speed * r.dt) < .00001f);
    race.rock[0] = (Point){p->body.x, p->body.distance};
    r.held = 0;
    step(&race, &r);
    assert(p->body.down);
    r.time = 1.5f;
    r.pressed = ACTION;
    step(&race, &r);
    assert(!p->body.down && p->body.rise > r.time);
    r.time = p->body.rise + r.dt;
    race.until = 8;
    step(&race, &r);
    assert(p->body.y > 0);
    r.pressed = 0;
    r.held = AIM_UP;
    p->body.distance = 109.99f;
    step(&race, &r);
    assert(r.winner == 0 && !r.badges);
    LcCues *out = &race.audio.out;
    assert(out->count == 3 && !strcmp(out->cues[0].id, "finale"));
    assert(!strcmp(out->cues[1].id, "blast") && out->cues[1].delay == 1);
    assert(!strcmp(out->cues[2].id, "impact") && out->cues[2].delay == 1);
    r.winner = -1;
    r.time = 90;
    p->body.distance = 12;
    race.runner[1].body.distance = 22;
    step(&race, &r);
    assert(r.winner == 1);
    assert(out->count == 2 && !strcmp(out->cues[0].id, "defeat"));
    assert(!strcmp(out->cues[1].id, "laugh") && out->cues[1].delay == 1.3f);
    LcScene s = {0};
    draw(&race, &r, &s);
    assert(s.props > 26 && s.props < 128 && !strcmp(s.prop[GUARD_PARTS].name, "courtyard"));
    LcScene flip = {0};
    Race facing = {.signal = RETURN, .flip = true};
    draw_guard(&facing, &flip, 2, .5f);
    assert(flip.props == GUARD_PARTS);
    for (unsigned i = 0; i < flip.props; i++) {
        assert(flip.prop[i].at.y > 2 && !strncmp(flip.prop[i].name, "guard", 5));
        float norm = 0;
        for (unsigned j = 0; j < 4; j++) {
            norm += flip.propRotation[i][j] * flip.propRotation[i][j];
        }
        assert(fabsf(norm - 1) < .0001f);
    }
    // A tackle continues without input and trips an upright opponent.
    Race dash = {.until = 5};
    LcRound test = {.capabilities = LC_CHARACTER_ALL,
                    .count = 2,
                    .dt = 1.f / 60,
                    .time = 1,
                    .tick = 60,
                    .winner = -1,
                    .pressed = SPRINT};
    // Populate the course so the zeroed rock array cannot trip a runner at spawn.
    initialize(&dash, &test);
    dash.runner[0].body.x = dash.runner[1].body.x = 0;
    dash.runner[0].body.yaw = LC_PI;
    dash.runner[1].body.distance = .95f;
    dash.runner[1].react = 5;
    step(&dash, &test);
    test.pressed = 0;
    test.time += test.dt;
    step(&dash, &test);
    assert(dash.runner[0].body.distance > .3f && dash.runner[1].body.down);
    LcScene wind = {0};
    draw(&dash, &test, &wind);
    assert(wind.windTrails == 1 && wind.windTick == test.tick && !strcmp(wind.actor[0].clip, "tackle"));
    // The tackle expires independently of input and cannot restart for 15 s.
    assert(dash.runner[0].body.ready == 17.5f);
    test.pressed = SPRINT;
    test.time = 3;
    move(&dash, &test, 0, lc_character_input(&test));
    assert(dash.runner[0].body.sprint < test.time);
    wind = (LcScene){0};
    draw(&dash, &test, &wind);
    assert(!wind.windTrails);
    trip(&dash, &dash.runner[1], &test);
    assert(dash.runner[1].body.down > test.time);

    Race cover = {0};
    test = (LcRound){
        .capabilities = LC_CHARACTER_ALL, .count = 2, .dt = 1.f / 60, .time = 1, .tick = 60, .winner = -1};
    initialize(&cover, &test);
    cover.wallCount = 1;
    cover.walls[0] = (Wall){.at = {0, 13}, .width = 6, .height = 2.2f};
    cover.signal = RED;
    cover.runner[0].body.x = 0;
    cover.runner[0].body.distance = 11;
    move(&cover, &test, 0, (Intent){.d = 1});
    assert(!cover.runner[0].respawn && cover.runner[0].body.distance > 11);
    cover.shotSeed = 1112;
    cover.walls[0].broken = 1;
    move(&cover, &test, 0, (Intent){.d = 1});
    assert(cover.runner[0].respawn && cover.runner[0].laser);
    // A bomb throw only starts the fuse as the guard finishes turning away.
    Race attack = {.sand.width = 128, .signal = RETURN, .attack = THROW_BOMB, .thrown = true, .until = 1};
    signal_step(&attack, &test);
    assert(!attack.thrown && attack.fuse == 4 && attack.signal == GREEN);
    attack.until = 5;
    attack.bomb = (Point){0, 15};
    attack.runner[0] = (Runner){.body.abilities = LC_CHARACTER_ALL, .body.distance = 15, .body.y = .92f};
    LcScene danger = {0};
    assert(!lc_ground_warning(&danger, (LcVec){0}, 1, 1, 0xffffff));
    draw(&attack, &test, &danger);
    assert(danger.warning.radius == blastRadius && danger.warning.at.z == -15 &&
           danger.warning.remaining == 1);
    assert(!lc_ground_warning(&danger, (LcVec){0}, NAN, 1, 0xffffff));
    test.time = 4;
    test.sound[0] = 0;
    step(&attack, &test);
    assert(!attack.fuse && attack.blast.tick == test.tick + 1 && attack.runner[0].respawn &&
           !attack.runner[0].laser);
    assert(strstr(test.sound, "blast,impact") && !strstr(test.sound, "laser"));
    LcScene view = {0};
    ++test.tick;
    draw(&attack, &test, &view);
    assert(!view.warning.radius && view.sandHistory.blast[0].radius == danger.warning.radius);
    assert(view.sandHistory.blast[0].at.z == danger.warning.at.z);
    assert(view.falling & 1);
    assert(view.hidden[0] == 15 && view.separation[0].regions == 15);
    assert(view.burstCount > 0);
    test.time = 4.24f;
    step(&attack, &test);
    assert(!attack.audio.out.count);
    test.time = 4.25f;
    step(&attack, &test);
    assert(attack.audio.out.count == 1 && !strcmp(attack.audio.out.cues[0].id, "reaction"));
    // A passing wave trips a grounded runner once and clears a jumping one.
    Race waves = {.waves = 1, .impact = 1};
    test.time = 2;
    float d = guardDistance - wave_radius(&waves, 0, test.time);
    waves.runner[0].body = waves.runner[1].body = lc_character_spawn((LcVec){0, 0, -d}, LC_CHARACTER_ALL);
    waves.runner[1].body.y = .8f;
    move(&waves, &test, 0, (Intent){0});
    move(&waves, &test, 1, (Intent){0});
    assert(waves.runner[0].body.down && !waves.runner[1].body.down);
    waves.wallCount = 1;
    waves.walls[0] = (Wall){.at = {0, d + 10}, .width = 4, .height = 2.2f};
    assert(wave_blocked(&waves, 0, 0, d));
    assert(!wave_blocked(&waves, 0, 10, d));
    waves.walls[0].broken = 1.95f; // destroy after wave hit
    assert(wave_blocked(&waves, 0, 0, d));
    waves.walls[0].broken = 1.05f;
    assert(!wave_blocked(&waves, 0, 0, d));
    return 0;
}
