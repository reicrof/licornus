// Bind one native game binary to two host implementations. No engine required.
#include <licornus/game.h>
#include <assert.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

static unsigned calls;
static void updated(LcRoster *team, LcRound *r) {
    calls++;
    lc_runtime_v1.lc_characters_step(team, r);
    team->body[0]->x = 27.f;
}

int main(int argc, char **argv) {
    assert(argc == 2);
#ifdef _WIN32
    HMODULE module = LoadLibraryA(argv[1]);
    LcEntry entry = (LcEntry)GetProcAddress(module, "licornus_game");
#else
    void *module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    LcEntry entry = (LcEntry)dlsym(module, "licornus_game");
#endif
    assert(module && entry);
    LcRuntime rt = lc_runtime_v1;
    LcHost h = {LC_API, sizeof h, NULL, sizeof(LcScene), sizeof(LcRound), &rt};
    assert(!entry(NULL));
    h.size--;
    assert(!entry(&h));
    h.size++;
    h.sceneSize--;
    assert(!entry(&h));
    h.sceneSize++;
    h.roundSize--;
    assert(!entry(&h));
    h.roundSize++;
    h.runtime = NULL;
    assert(!entry(&h));
    h.runtime = &rt;
    rt.size--;
    assert(!entry(&h));
    rt.size++;
    rt.version++;
    assert(!entry(&h));
    rt.version--;
    rt.lc_characters_touch = NULL;
    assert(!entry(&h));
    rt = lc_runtime_v1;
    rt.lc_character_view_profile = NULL;
    assert(!entry(&h));
    rt = lc_runtime_v1;
    rt.lc_characters_step = NULL;
    assert(!entry(&h));
    rt = lc_runtime_v1;
    rt.lc_character_recover = NULL;
    assert(!entry(&h));
    rt = lc_runtime_v1;
    for (unsigned pass = 0; pass < 2; pass++) {
        if (pass) {
            rt.lc_characters_step = updated;
            rt.size += 8;
        }
        const LcGame *game = entry(&h);
        assert(game);
        void *state = calloc(1, game->state_size);
        LcRound round = {
            .count = 2, .dt = 1.f / 60, .capabilities = LC_CHARACTER_ALL, .held = BOOST, .pressed = SPRINT};
        LcScene scene = {0};
        if (game->initialize) {
            game->initialize(state, &round, &(LcPregameContext){0});
        }
        game->step(state, &round);
        game->draw(state, &round, &scene);
        assert(calls == pass && scene.actor[0].at.x == (pass ? 27.f : 0.f));
        assert(!strcmp(scene.actor[0].clip, "tackle") && scene.actor[0].at.z < 0);
        free(state);
    }
#ifdef _WIN32
    FreeLibrary(module);
#else
    dlclose(module);
#endif
}
