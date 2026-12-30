#include "../src/pregame.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    PrepSession session = {0};
    prep_session_begin(&session);
    uint64_t id = session.id;
    assert(!prep_consumed(&session, "story"));
    assert(!prep_consume(&session, NULL));
    assert(prep_consume(&session, "story") && prep_consume(&session, "story") && session.count == 1);
    assert(!prep_consumed(&session, "another"));
    prep_session_begin(&session);
    assert(session.id != id && !session.count && !prep_consumed(&session, "story"));
    PrepFlow f;
    LcPregameTiming t = {12, 4, -1, -1};
    prep_flow_begin(&f, 7, 8, t, true);
    LcParticipant p[6] = {0};
    for (unsigned k = 0; k < 6; ++k) {
        p[k] = (LcParticipant){.id = k + 1, .human = k < 4, .connected = true, .participant = k < 5};
    }
    prep_roster(&f, p, 6);
    assert(f.eligible_count == 4 && prep_required(&f) == 3);
    assert(!prep_vote(&f, 6, 8, 1) && !prep_vote(&f, 7, 7, 1) && !prep_vote(&f, 7, 8, 5));
    assert(prep_vote(&f, 7, 8, 1) && !prep_vote(&f, 7, 8, 1));
    assert(prep_vote(&f, 7, 8, 2) && !prep_majority(&f));
    prep_advance(&f, 2);
    prep_skip(&f);
    assert(f.phase == LC_PREP_CINEMATIC && !f.skipped);
    assert(prep_vote(&f, 7, 8, 3) && prep_majority(&f));
    prep_skip(&f);
    assert(f.phase == LC_PREP_BRIEFING && f.skipped && f.age == 2 && f.briefing_end == 6 && f.go_at == 9);
    assert(!prep_vote(&f, 7, 8, 4));
    prep_advance(&f, 4);
    assert(f.phase == LC_PREP_COUNTDOWN);
    prep_advance(&f, 3);
    assert(f.phase == LC_PREP_PLAYING);
    // A second appearance retains its required briefing, but omits all optional time.
    prep_flow_begin(&f, 7, 9, t, false);
    assert(f.phase == LC_PREP_BRIEFING && f.go_at == 7);
    // Departing humans reduce the denominator; spectators and bots never vote.
    prep_flow_begin(&f, 7, 10, t, true);
    prep_roster(&f, p, 6);
    assert(prep_vote(&f, 7, 10, 1) && prep_vote(&f, 7, 10, 2));
    p[3].connected = false;
    prep_roster(&f, p, 6);
    assert(prep_majority(&f));
    p[1].connected = false;
    prep_roster(&f, p, 6);
    assert(!prep_majority(&f) && f.vote_count == 1);
    p[2].participant = false;
    prep_roster(&f, p, 6);
    assert(prep_required(&f) == 1 && prep_majority(&f));
    p[0].connected = false;
    prep_roster(&f, p, 6);
    assert(!prep_majority(&f));
    // Dynamic roster slots can be reused without exhausting the ballot.
    for (unsigned k = 0; k < 30; ++k) {
        p[0] = (LcParticipant){.id = 100 + k, .human = true, .connected = true, .participant = true};
        prep_roster(&f, p, 1);
        assert(prep_vote(&f, 7, 10, p[0].id));
    }
    // Long roster introductions, overlapped countdown and a protected tail after GO.
    t = (LcPregameTiming){120, 8, 122, 2};
    prep_flow_begin(&f, 1, 1, t, true);
    prep_advance(&f, 120);
    assert(f.phase == LC_PREP_BRIEFING && f.countdown_start == 122 && f.go_at == 128);
    prep_advance(&f, 6);
    assert(f.phase == LC_PREP_BRIEFING);
    prep_advance(&f, 2);
    assert(f.phase == LC_PREP_PLAYING);
    assert(!prep_timing_valid((LcPregameTiming){NAN, 0, 0, 0}));
    assert(!prep_timing_valid((LcPregameTiming){601, 0, 0, 0}));
    assert(!prep_timing_valid((LcPregameTiming){0, 1, 2, 0}));
    assert(prep_timing_valid((LcPregameTiming){0, 600, -1, -1}));
    prep_flow_begin(&f, 1, 2, (LcPregameTiming){0, 0, -1, -1}, false);
    prep_advance(&f, -10);
    prep_advance(&f, NAN);
    assert(f.age == 0);
    LcPresentationTime sample = {.previous = -.01f, .elapsed = 0};
    assert(lc_presentation_crossed(&sample, 0));
    sample.previous = 0;
    assert(!lc_presentation_crossed(&sample, 0));
    LcTutorial guide = {0};
    for (unsigned k = 0; k < LC_GUIDE_BLOCKS; ++k) {
        assert(lc_guide_add(&guide, LC_GUIDE_TEXT_BLOCK, "sample"));
    }
    assert(!lc_guide_add(&guide, LC_GUIDE_TEXT_BLOCK, "overflow"));
    char error[128];
    LcGame game = {0};
    assert(prep_api_valid(&game, error, sizeof error));
    game.actor_capacity = LC_PLAYERS;
    assert(prep_api_valid(&game, error, sizeof error));
    game.actor_capacity = LC_PLAYERS + 1;
    assert(!prep_api_valid(&game, error, sizeof error));
    game.actor_capacity = 0;
    game.preparation.state_size = 1;
    assert(!prep_api_valid(&game, error, sizeof error));
    game.preparation.state_size = 33u * 1024 * 1024;
    assert(!prep_api_valid(&game, error, sizeof error));
    game.preparation.state_size = 0;
    game.practice.mode = LC_CUSTOM_PRACTICE;
    assert(!prep_api_valid(&game, error, sizeof error));
    // Clockwork Factory: optional footage overlaps the host countdown. Skip and
    // repeat use a fresh ordinary countdown; no cinematic content becomes required.
    prep_flow_begin(&f, 1, 3, (LcPregameTiming){10, 0, 7, 0}, true);
    assert(f.countdown_start == 7 && f.go_at == 10);
    prep_advance(&f, 8);
    assert(f.phase == LC_PREP_CINEMATIC);
    p[0] = (LcParticipant){.id = 1, .human = true, .participant = true, .connected = true};
    prep_roster(&f, p, 1);
    assert(prep_vote(&f, 1, 3, 1));
    prep_skip(&f);
    assert(f.phase == LC_PREP_COUNTDOWN && f.countdown_start == 8 && f.go_at == 11);
    prep_flow_begin(&f, 1, 4, (LcPregameTiming){10, 0, 7, 0}, false);
    assert(f.countdown_start == 0 && f.go_at == 3);
    assert(!prep_timing_valid((LcPregameTiming){10, 1, 12, 0}));
    assert(!prep_timing_valid((LcPregameTiming){10, 1, 8, 2}));
    assert(!prep_timing_valid((LcPregameTiming){10, 1, 8, NAN}));
    // The same protected briefing remains on the full, repeated and skipped paths.
    prep_flow_begin(&f, 1, 5, (LcPregameTiming){10, 4, 7, 1}, true);
    assert(f.go_at == 14);
    prep_roster(&f, p, 1);
    assert(prep_vote(&f, 1, 5, 1));
    prep_skip(&f);
    assert(f.phase == LC_PREP_BRIEFING && f.briefing_end == 4 && f.go_at == 4);
    LcBindings bindings = {0};
    lc_bind(&bindings, "send", 1, LC_KEY_SPACE, LC_KEY_ENTER);
    assert(prep_bindings_valid(&bindings));
    lc_bind(&bindings, "duplicate_key", 2, LC_KEY_ENTER, 0);
    assert(!prep_bindings_valid(&bindings));
    bindings.actions[1].keys[0] = 'Q';
    assert(prep_bindings_valid(&bindings));
    bindings.actions[1].bit = 3;
    assert(!prep_bindings_valid(&bindings));
    bindings.actions[1].bit = 2;
    bindings.actions[1].keys[0] = 999;
    assert(!prep_bindings_valid(&bindings));
    bindings = (LcBindings){0};
    lc_bind(&bindings, "sprint", 1, LC_KEY_SHIFT, 0);
    lc_bind(&bindings, "right", 2, LC_KEY_RIGHT_SHIFT, 0);
    assert(!prep_bindings_valid(&bindings));
    bindings.actions[0].keys[0] = LC_KEY_LEFT_SHIFT;
    assert(prep_bindings_valid(&bindings));
    bindings.actions[0].keys[0] = LC_KEY_TAB;
    bindings.actions[1].keys[0] = LC_KEY_F3;
    assert(prep_bindings_valid(&bindings));
    bindings.actions[0].keys[1] = '[';
    bindings.actions[1].keys[1] = ']';
    assert(prep_bindings_valid(&bindings));
    assert(prep_key_variant(LC_KEY_SHIFT, 0) == LC_KEY_LEFT_SHIFT);
    assert(prep_key_variant(LC_KEY_SHIFT, 1) == LC_KEY_RIGHT_SHIFT);
    LcPregameTiming sequential = lc_pregame_timing(10, 4);
    assert(sequential.countdown_at == -1 && sequential.repeat_countdown_at == -1);
    prep_flow_begin(&f, 1, 6, sequential, true);
    assert(f.countdown_start == 14 && f.go_at == 17);
    LcRound round = {.inputActive = true,
                     .pointer = {.x = .25f, .y = .75f, .dx = 5, .wheel = 2, .inside = true}};
    LcInput input = lc_input(&round);
    assert(input.active && input.pointer.inside && input.pointer.wheel == 2 && input.pointer.x == .25f);
    LcSettings settings = {0};
    assert(prep_settings_valid(&settings));
    settings.local.value[3] = INFINITY;
    assert(!prep_settings_valid(&settings));
    LcRect viewport;
    const float sizes[][2] = {{1280, 720}, {1024, 768}, {2560, 1080}};
    for (unsigned k = 0; k < 3; ++k) {
        LcSurface surface = prep_surface(sizes[k][0], sizes[k][1], true, &viewport);
        assert(fabsf(surface.aspect - sizes[k][0] / sizes[k][1]) < .0001f);
        assert(fabsf(surface.width / surface.height - surface.aspect) < .0001f);
        assert(fabsf(viewport.w / viewport.h - surface.aspect) < .0001f);
    }
    puts("Pregame session, timing, majority and API tests passed");
}
