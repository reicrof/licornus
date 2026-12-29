#include "host.h"
#include "studio.h"
#include "face.h"
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif
static bool open_studio;
static bool init(fw_game_t *g) {
    App *a = g->state;
    const char *mode = g->launch;
    a->headless = !g->renderer;
    a->testing = mode != NULL;
    a->scripted = mode && !strcmp(mode, "--smoke");
    a->seed = a->testing ? 31 : SDL_GetTicks() ^ (unsigned)SDL_GetPerformanceCounter();
    a->bots = 3;
    a->target = 3;
    a->mode = 1;
    a->preview = -1;
    a->rebind = -1;
    a->champion = -1;
    if (!a->testing || !getenv("LC_NO_TRACK")) {
        a->track = fw_game_track_create(g, (fw_track_desc_t){sizeof(LcScene), 181});
    }
    load(a);
    scan(a);
    if (open_studio) {
        studio_open(g);
    }
    FILE *logos = fopen("assets/characters/logos.rgba", "rb");
    if (logos) {
        if (fread(a->logos, sizeof a->logos, 1, logos) != 1) {
            memset(a->logos, 0, sizeof a->logos);
        }
        fclose(logos);
    }
    if (g->renderer) {
        unsigned buses[] = {1, 10};
        a->audio = fw_audio_open(buses, 2);
        if (a->audio) {
            a->music = fw_audio_load(a->audio, "assets/audio/menu.ogg");
            a->start = fw_audio_load(a->audio, "assets/audio/start.wav");
            a->win = fw_audio_load(a->audio, "assets/audio/win.ogg");
            a->tap = fw_audio_load(a->audio, "assets/audio/tap.wav");
            audio_change(a);
            if (a->music) {
                a->song = fw_audio_play(a->audio, 0, a->music, .24f, true);
            }
        }
    }
    return true;
}
static void shutdown_app(fw_game_t *g) {
    App *a = g->state;
    leave(g);
    close_catalog(a);
    face_shutdown();
    if (a->audio) {
        fw_audio_close(a->audio);
    }
    fw_text_edit_clear(&a->text);
}
static fw_camera_t camera(const fw_game_t *g, float alpha) {
    (void)alpha;
    const App *a = g->state;
    const LcScene *s = &a->scene;
    return (fw_camera_t){.eye = {s->eye.x, s->eye.y, s->eye.z},
                         .yaw = s->yaw,
                         .pitch = s->pitch,
                         .vertical_fov = s->fov,
                         .far_clip = 350};
}
int main(int argc, char **argv) {
    const char *mode = argc > 1 ? argv[1] : NULL;
    if (mode && !strcmp(mode, "--studio")) {
        open_studio = true;
        mode = NULL;
    }
    if (!SDL_GetBasePath() || chdir(SDL_GetBasePath()) != 0) {
        return 2;
    }
    fw_game_module_t m = {.state_size = sizeof(App),
                          .init = init,
                          .event = input,
                          .fixed_update = update,
                          .build_scene = scene,
                          .camera = camera,
                          .overlay = overlay,
                          .shutdown = shutdown_app,
                          .presented = presented,
                          .sample_track = record};
    fw_game_config_t config = {.title = "Licornus",
                               .width = 1280,
                               .height = 720,
                               .threaded_physics = true,
                               .instance_capacity = 2048,
                               .resizable = true,
                               .player_names = true,
                               .ui_artwork = {.width = 192, .height = 6 * 108},
                               .fixed_frame = mode != NULL,
                               .offscreen = mode || getenv("FW_TEST_OFFSCREEN")};
    if (mode && strcmp(mode, "--smoke")) {
        return fw_game_run_headless(&config, &m, mode);
    }
    return fw_game_run(&config, &m, mode);
}
