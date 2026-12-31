#include <licornus/game.h>

typedef struct {
    LcCharacter players[LC_PLAYERS];
} Playground;

static LcIntent bot(const LcRound *r, unsigned i, const LcCharacter *p) {
    float heading = i * 2.4f + r->time * .85f;
    return (LcIntent){.x = cosf(heading), .d = sinf(heading), .jump = p->down != 0};
}

static void initialize(void *data, LcRound *r, const LcPregameContext *context) {
    const LcSettings *settings = &context->settings;
    (void)settings;
    Playground *game = data;
    for (unsigned i = 0; i < r->count; ++i) {
        LcCharacter *p = game->players + i;
        LcVec spawn = {0};
        if (i) {
            spawn = (LcVec){(int)(i % 3) * 3.f - 3.f, 0, -4.f - 3.f * ((i - 1) / 3)};
        }
        *p = lc_character_spawn(spawn, r->capabilities & ~LC_THROW);
        if (i) {
            p->speed = 1.45f;
        }
    }
}

static void step(void *data, LcRound *r) {
    Playground *game = data;
    LcRoster team = {0};
    for (unsigned i = 0; i < r->count; ++i) {
        LcCharacter *p = team.body[i] = &game->players[i];
        if (!i) {
            p->motor.facing = r->firstPerson ? LC_FACE_LOOK : LC_FACE_TRAVEL;
        }
        team.input[i] = lc_player_bot(r, i) ? bot(r, i, p) : lc_player_intent(lc_player_input(r, i));
    }
    lc_characters_step(&team, r);
    for (unsigned i = 0; i < r->count; ++i) {
        LcCharacter *p = team.body[i];
        p->x = lc_clamp(p->x, -24, 24);
        p->distance = lc_clamp(p->distance, -24, 24);
    }
}

static void draw(const void *data, const LcRound *r, LcScene *s) {
    const Playground *game = data;
    lc_floor(s, 50);
    for (unsigned i = 0; i < r->count; ++i) {
        lc_character_draw(&game->players[i], i, r, s);
    }
    lc_character_ability(game->players, r, s);
    LcCameraProfile view = lc_camera_profile(r->firstPerson ? LC_FIRST_PERSON : LC_CHASE);
    lc_character_view_profile(s, game->players, 0, r, &view);
}

LC_GAME(.initialize = initialize, .practice = {.mode = LC_GAME_PRACTICE},
        .cinematic = {.policy = LC_NO_CINEMATIC}, .id = "playground", .state_size = sizeof(Playground),
        .step = step, .draw = draw, .badge = "", .description = "")
