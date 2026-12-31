#include "asset_file.h"
#include "host.h"
#include "studio.h"
#include "face.h"
#ifdef _WIN32
#include <direct.h>
#define chdir _chdir
#else
#include <unistd.h>
#endif
void load_digits(fw_game_t *g) {
    App *a = g->state;
    size_t bytes = 0;
    void *digits = lc_read("assets/menu/countdown.r8", &bytes);
    a->countdownArt = digits && bytes == 192 * 576 &&
                      fw_renderer_update_ui_artwork(g->renderer, 192, 0, 192, 576, digits, bytes);
    free(digits);
}
static bool open_studio;
static bool init(fw_game_t *g) {
    if (!fw_asset_pack_wait()) {
        fprintf(stderr, "%s\n", SDL_GetError());
        return false;
    }
    App *a = g->state;
    const char *mode = g->launch;
    a->headless = !g->renderer;
    a->onlineMode = online_mode();
    a->testing = mode != NULL;
    a->scripted = mode && !strcmp(mode, "--smoke");
    a->seed = a->testing ? 31 : SDL_GetTicks() ^ (unsigned)SDL_GetPerformanceCounter();
    a->bots = 3;
    a->target = 3;
    a->mode = 1;
    a->preview = -1;
    a->rebind = -1;
    a->champion = -1;
    if (!a->onlineMode && (!a->testing || !getenv("LC_NO_TRACK"))) {
        a->track = fw_game_track_create(g, (fw_track_desc_t){sizeof(ReplayFrame), TRACK_TICKS});
        if (g->renderer && a->track) {
            a->fallTrack = fw_game_track_create(g, (fw_track_desc_t){sizeof(FallFrame), TRACK_TICKS});
        }
    }
    if (!history_init(g)) {
        return false;
    }
    decals_load(&a->decals);
    if (g->renderer) {
        load_digits(g);
        particle_init(g);
        a->logos = fw_renderer_load_sprite_atlas(g->renderer, "assets/characters/logos.png", 4, 3);
        if (!a->logos) {
            fprintf(stderr, "Logo sheet unavailable. %s\n", SDL_GetError());
        }
    }
    a->bindings = g->input;
    load(a);
    load_preferences(a);
    if (!apply_keys(a, a->profile.keys)) {
        for (int k = 0; k < LC_KEYS; k++) {
            a->profile.keys[k] = controls[k].key;
        }
        report(a, NULL, "Invalid saved keys. Using defaults.");
    }
    a->measuring = a->scripted && getenv("LC_MEASURE");
    uint64_t begin = SDL_GetTicksNS();
    scan(g);
    if (a->measuring) {
        printf("catalog %d %.3f\n", a->total, (SDL_GetTicksNS() - begin) * 1e-6);
    }
    if (mode && !strcmp(mode, "--snapshot-check")) {
        bool ok = lic_network_check(g);
        fw_game_exit(g, ok ? 0 : 1);
        return ok;
    }
    if (open_studio) {
        studio_open(g);
    }
    if (g->renderer) {
        const fw_sprite_atlas_t *sheet =
            fw_renderer_load_sprite_atlas(g->renderer, "assets/menu/themes.png", 1, 1);
        a->menuAtlas = sheet;
        a->menuArt = sheet && fw_renderer_set_ui_atlas(g->renderer, sheet);
        unsigned buses[] = {1, 10};
        a->audio = fw_audio_open(buses, 2);
        if (a->audio) {
            a->music = fw_audio_load(a->audio, "assets/audio/menu.ogg");
            a->start = fw_audio_load(a->audio, "assets/audio/start.wav");
            a->win = fw_audio_load(a->audio, "assets/audio/win.ogg");
            a->tap = fw_audio_load(a->audio, "assets/audio/tap.wav");
            a->uiClick[0] = fw_audio_load(a->audio, "assets/menu/click.wav");
            a->uiHover[0] = fw_audio_load(a->audio, "assets/menu/hover.wav");
            a->uiClick[1] = fw_audio_load(a->audio, "assets/menu/gold_click.wav");
            a->uiHover[1] = fw_audio_load(a->audio, "assets/menu/gold_hover.wav");
            audio_change(a);
            if (a->music) {
                a->song = fw_audio_play(a->audio, 0, a->music, .24f, true);
            }
        }
    }
    return online_init(g);
}
static void shutdown_app(fw_game_t *g) {
    App *a = g->state;
    leave(g);
    history_shutdown(g);
    clear_fits(g);
    if (a->handCursor) {
        SDL_ShowCursor();
    }
    close_catalog(a);
    face_shutdown();
    if (a->audio) {
        fw_audio_close(a->audio);
    }
    fw_text_edit_clear(&a->text);
}
// PBR is chosen once. The current frame owns any optional post-processing.
static const fw_hdr_t hdr = {.pbr = true, .exposure_ev = -.55f};
static fw_camera_t camera(const fw_game_t *g, float alpha) {
    (void)alpha;
    App *a = g->state;
    preparation_surface(g);
    preparation_draw(a);
    const LcScene *s = &a->scene;
    if (g->renderer &&
        (a->bloomStrength != s->bloomStrength || a->bloomThreshold != s->bloomThreshold)) {
        fw_hdr_t current = hdr;
        current.bloom_strength = a->bloomStrength = s->bloomStrength;
        current.bloom_threshold = a->bloomThreshold = s->bloomThreshold;
        if (!fw_renderer_set_hdr(g->renderer, current)) {
            fprintf(stderr, "Could not change bloom. %s\n", SDL_GetError());
        }
    }
    return (fw_camera_t){.eye = {s->eye.x, s->eye.y, s->eye.z},
                         .yaw = s->yaw,
                         .pitch = s->pitch,
                         .vertical_fov = s->fov,
                         .ortho_height = s->orthoHeight,
                         .far_clip = 350};
}
int main(int argc, char **argv) {
    int parsed = online_arguments(argc, argv);
    if (parsed < 0) return 2;
    const char *mode = argc > 1 ? argv[1] : NULL;
    if (online_mode()) mode = NULL;
    if (mode && !strcmp(mode, "--studio")) {
        open_studio = true;
        mode = NULL;
    }
    if (!SDL_GetBasePath() || chdir(SDL_GetBasePath()) != 0) {
        return 2;
    }
    if ((SDL_GetPathInfo("assets.zip", NULL) || !SDL_GetPathInfo("assets/characters/humanoid.glb", NULL)) &&
        !fw_asset_pack_start("licornus")) {
        fprintf(stderr, "%s\n", SDL_GetError());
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
                          .checkpoint_saving = history_save,
                          .checkpoint_restored = history_restore,
                          .sample_track = record,
                          .network_sample = lic_network_sample};
    // Fieldwork selects the material pipeline once, before loading any rigs or props.
    const char *reviewWidth = mode && !strcmp(mode, "--smoke") ? getenv("LC_REVIEW_WIDTH") : NULL;
    int width = reviewWidth ? (int)lc_clamp(atoi(reviewWidth), 640, 3840) : 1280;
    fw_game_config_t config = {.hdr = &hdr,
                               .title = "Licornus",
                               .input = {.actions = controls, .count = KEY_COUNT},
                               .width = width,
                               .height = width * 9 / 16,
                               .threaded_physics = true,
                               .live_session = online_mode(),
                               .rewind_bytes = online_mode() ? 0 : FW_GAME_REWIND_DEFAULT_BYTES,
                               .threaded_rewind = true,
                               .instance_capacity = LC_RADIAL_LIMIT + 2048,
                               .resizable = true,
                               .player_names = true,
                               .ui_artwork = {.width = 384, .height = COVER_SLOTS * 108},
                               .fixed_frame = mode != NULL || online_scripted(),
                               .offscreen = mode || online_scripted() || getenv("FW_TEST_OFFSCREEN")};
    bool headless = online_headless() || (mode && strcmp(mode, "--smoke"));
    int result = headless ? fw_game_run_headless(&config, &m, mode) : fw_game_run(&config, &m, mode);
    fw_asset_pack_stop();
    return result;
}
