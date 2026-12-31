#include "host.h"

static struct {
    bool enabled, host, automatic, test, render;
    char game[48], address[256], directory[256], room[25], name[48];
    char cert[1024], key[1024], roots[1024];
    unsigned port, directory_port, capacity;
} launch;

static bool copy_arg(char *out, size_t size, const char *value) {
    if (!value || !*value || strlen(value) >= size) {
        return false;
    }
    memcpy(out, value, strlen(value) + 1);
    return true;
}
static bool path_arg(char *out, size_t size, const char *value) {
    if (!value || !*value) {
        return false;
    }
    if (value[0] == '/' || value[0] == '\\' || (strlen(value) > 1 && value[1] == ':')) {
        return copy_arg(out, size, value);
    }
    char *cwd = SDL_GetCurrentDirectory();
    if (!cwd) {
        return false;
    }
    int n = snprintf(out, size, "%s%s", cwd, value);
    SDL_free(cwd);
    return n > 0 && (size_t)n < size;
}
static bool number(const char *s, unsigned *out, unsigned max) {
    char *end = NULL;
    unsigned long value = strtoul(s, &end, 10);
    if (!*s || !end || *end || !value || value > max) {
        return false;
    }
    *out = (unsigned)value;
    return true;
}
int online_arguments(int argc, char **argv) {
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--online") || !strcmp(argv[i], "--host") || !strcmp(argv[i], "--join")) {
            launch.enabled = true;
        }
    }
    if (!launch.enabled) {
        return 0;
    }
    strcpy(launch.address, "127.0.0.1");
    launch.port = 42000;
    launch.directory_port = 42001;
    launch.capacity = LC_PLAYERS;
    for (int i = 1; i < argc; ++i) {
        const char *key = argv[i];
        if (!strcmp(key, "--online")) {
            continue;
        }
        if (!strcmp(key, "--net-test") || !strcmp(key, "--net-test-render")) {
            launch.test = true;
            launch.render = !strcmp(key, "--net-test-render");
            continue;
        }
        if (++i >= argc) {
            goto invalid;
        }
        const char *value = argv[i];
        bool ok = false;
        if (!strcmp(key, "--host") || !strcmp(key, "--join")) {
            launch.automatic = true;
            launch.host = !strcmp(key, "--host");
            ok = copy_arg(launch.game, sizeof launch.game, value);
        } else if (!strcmp(key, "--address")) {
            ok = copy_arg(launch.address, sizeof launch.address, value);
        } else if (!strcmp(key, "--port")) {
            ok = number(value, &launch.port, 65535);
        } else if (!strcmp(key, "--directory")) {
            ok = copy_arg(launch.directory, sizeof launch.directory, value);
        } else if (!strcmp(key, "--directory-port")) {
            ok = number(value, &launch.directory_port, 65535);
        } else if (!strcmp(key, "--players")) {
            ok = number(value, &launch.capacity, LC_PLAYERS) && launch.capacity >= 2;
        } else if (!strcmp(key, "--room")) {
            ok = copy_arg(launch.room, sizeof launch.room, value);
        } else if (!strcmp(key, "--name")) {
            ok = copy_arg(launch.name, sizeof launch.name, value);
        } else if (!strcmp(key, "--cert")) {
            ok = path_arg(launch.cert, sizeof launch.cert, value);
        } else if (!strcmp(key, "--key")) {
            ok = path_arg(launch.key, sizeof launch.key, value);
        } else if (!strcmp(key, "--roots")) {
            ok = path_arg(launch.roots, sizeof launch.roots, value);
        }
        if (!ok) {
            goto invalid;
        }
    }
    if (launch.test && !launch.automatic) {
        goto invalid;
    }
    return 1;
invalid:
    fprintf(stderr,
            "Online usage: licornus --online [--host GAME | --join GAME] "
            "[--address HOST --port PORT --cert FILE --key FILE --roots FILE] "
            "[--directory HOST --directory-port PORT --room CODE] [--players 2..20] [--name NAME]\n");
    return -1;
}
bool online_mode(void) { return launch.enabled; }
bool online_headless(void) { return launch.test && !launch.render; }
bool online_scripted(void) { return launch.test; }
const char *online_destination(void) { return *launch.room ? launch.room : launch.address; }
bool online_open_app(fw_game_t *g, int index, bool host) {
    App *a = g->state;
    if (!a->onlineMode || index < 0 || index >= a->total) {
        return false;
    }
    leave(g);
    if (!activate(a, index)) {
        return false;
    }
    Item *item = current(a);
    if (!item->game->network.playable || launch.capacity > (unsigned)item->max) {
        report(a, NULL, "This game is not ready for %u online players", launch.capacity);
        return false;
    }
    const char *effects[MAX_MIXED_EFFECTS];
    for (int k = 0; k < item->effectCount; ++k) {
        effects[k] = item->effects[k].name;
    }
    fw_net_config_t transport = {.endpoint = {launch.address, (uint16_t)launch.port, NULL},
                                 .cert = *launch.cert ? launch.cert : NULL,
                                 .key = *launch.key ? launch.key : NULL,
                                 .roots = *launch.roots ? launch.roots : NULL};
    if (*launch.directory) {
        transport.directory = (fw_net_endpoint_t){launch.directory, (uint16_t)launch.directory_port, NULL};
        transport.route = FW_NET_ROUTE_AUTO;
    }
    const char *name = *launch.name ? launch.name : a->profile.name;
    if (!fw_name_set(&transport.local_name, name, strlen(name))) {
        report(a, NULL, "Choose a valid online player name in Customize");
        return false;
    }
    LcOnlineConfig config = {.game = item->game,
                             .version = item->version,
                             .effects = effects,
                             .effect_count = (unsigned)item->effectCount,
                             .minimum = (unsigned)item->min,
                             .capacity = launch.capacity,
                             .host = host,
                             .transport = transport,
                             .room = *launch.room ? launch.room : NULL,
                             .seed = launch.test ? 31 : a->seed};
    a->online = lc_online_open(&config);
    if (!a->online) {
        report(a, NULL, "Cannot open online session. Check the address and TLS/directory configuration.");
        a->screen = HOME;
        return false;
    }
    a->party = false;
    a->bots = launch.capacity - 1;
    memset(a->wins, 0, sizeof a->wins);
    for (unsigned j = 0; j < launch.capacity; ++j) {
        a->colors[j] = 0x45a0d0u + j * 0x060103u;
    }
    a->state = (void *)lc_online_state(a->online);
    a->round = *lc_online_round(a->online);
    a->prep.context = *lc_online_context(a->online);
    a->prep.flow = (PrepFlow){.phase = LC_PREP_CLOSED};
    a->prep.countdownCue = -1;
    start_audio(a, item);
    a->screen = ONLINE_ROOM;
    a->scene = (LcScene){0};
    lc_camera(&a->scene, 0, 1, 3, 0, 0, .72f);
    fw_game_set_rewind_enabled(g, false);
    return true;
}
bool online_init(fw_game_t *g) {
    App *a = g->state;
    if (!launch.enabled || !launch.automatic) {
        return true;
    }
    for (int k = 0; k < a->total; ++k) {
        if (!strcmp(a->items[k].id, launch.game)) {
            bool ok = online_open_app(g, k, launch.host);
            if (!ok && launch.test) {
                fw_game_exit(g, 1);
            }
            return !launch.test || ok;
        }
    }
    report(a, NULL, "Online game '%s' is not installed", launch.game);
    return !launch.test;
}
void online_action(fw_game_t *g, bool start_requested) {
    App *a = g->state;
    if (!a->online) {
        return;
    }
    const LcOnlineStatus *s = lc_online_status(a->online);
    if (s->phase == LC_ON_RESULTS) {
        lc_online_rematch(a->online);
        return;
    }
    if (s->phase != LC_ON_LOBBY) {
        return;
    }
    if (a->prep.context.resources != LC_LOAD_READY) {
        report(a, NULL, "Waiting for local game resources");
        return;
    }
    if (start_requested && s->host) {
        lc_online_ready(a->online, true);
        lc_online_start(a->online);
    } else {
        const fw_player_t *self = fw_player_local(lc_online_players(a->online));
        if (self) {
            lc_online_ready(a->online, !(s->ready & (1u << self->slot)));
        }
    }
}
static void scripted_online(fw_game_t *g) {
    App *a = g->state;
    const LcOnlineStatus *s = lc_online_status(a->online);
    static uint32_t reported;
    static int result_at;
    static int phase = -1, link = -1;
    if (!launch.test) {
        return;
    }
    if (a->headless) {
        SDL_Delay(getenv("LC_NET_REALTIME") ? 17 : 3);
    }
    if (phase != (int)s->phase) {
        printf("ONLINE_PHASE run=%u phase=%d\n", s->run, s->phase);
        fflush(stdout);
        phase = s->phase;
    }
    fw_net_stats_t stats = fw_net_session_telemetry(lc_online_transport(a->online));
    if (link != (int)stats.state) {
        const fw_player_t *self = fw_player_local(lc_online_players(a->online));
        printf("ONLINE_LINK state=%d id=%u\n", stats.state, self ? self->id : 0);
        fflush(stdout);
        link = stats.state;
    }
    if (s->phase == LC_ON_FAILED || a->clock > 24000) {
        fprintf(stderr, "FAIL online app: %s phase=%d run=%u\n", s->reason, s->phase, s->run);
        fw_game_exit(g, 1);
        return;
    }
    if (s->phase == LC_ON_LOBBY && a->clock % 10 == 0) {
        lc_online_ready(a->online, true);
        if (s->host && s->population >= 2) {
            lc_online_start(a->online);
        }
    }
    if (s->phase == LC_ON_COUNTDOWN && a->clock % 30 == 0) {
        lc_online_skip(a->online);
    }
    if (a->screen == LIVE && !s->host) {
        fw_game_event_t e = {.type = a->clock % 8 == 0 ? FW_GAME_KEY_DOWN : FW_GAME_KEY_UP,
                             .key = FW_KEY_SPACE};
        input(g, &e);
    }
    if (s->phase == LC_ON_RESULTS && a->round.winner != -1) {
        if (reported != s->run) {
            reported = s->run;
            result_at = a->clock;
        }
        if (a->clock - result_at == 120) {
            LcOnlineMetrics m = lc_online_metrics(a->online);
            printf("ONLINE_RESULT run=%u winner=%d tick=%u badges=%u local=%u count=%u max=%zu control=%zu "
                   "wins=%d hud=%s\n",
                   s->run, a->round.winner, a->round.tick, a->round.badges, a->round.localPlayer,
                   a->round.count, m.replication.largest_packet, m.largest_control,
                   a->round.winner >= 0 ? a->wins[a->round.winner] : 0, a->scene.hud);
            fflush(stdout);
        }
        if (a->clock - result_at > (s->host ? 240 : 180)) {
            if (s->run >= 2) {
                puts("PASS online application: readiness, countdown, remote inputs, results and rematch");
                fw_game_exit(g, 0);
            } else if (s->host) {
                lc_online_rematch(a->online);
            }
        }
    }
}
static unsigned captured;
static unsigned capture_stage(const App *a) {
    return a->screen == ONLINE_ROOM && lc_online_status(a->online)->population >= 2 ? 1
           : a->screen == COUNTDOWN                                                 ? 2
           : a->screen == LIVE && a->round.tick > 120                               ? 4
           : a->screen == RESULT                                                    ? 8
                                                                                    : 0;
}
bool online_capture_pending(const App *a) {
    return launch.test && a->online && getenv("LC_CAPTURE_DIR") && (capture_stage(a) & ~captured) != 0;
}
void online_presented(fw_game_t *g, fw_frame_info_t info) {
    App *a = g->state;
    const char *directory = getenv("LC_CAPTURE_DIR");
    if (!launch.test || !directory || !info.width || !info.height) {
        return;
    }
    unsigned bit = capture_stage(a);
    if (!bit || (captured & bit)) {
        return;
    }
    size_t bytes = (size_t)info.width * info.height * 4;
    uint8_t *rgba = malloc(bytes);
    if (rgba && fw_renderer_read_capture(g->renderer, info.width, info.height, rgba, bytes)) {
        char path[1024];
        snprintf(path, sizeof path, "%s/online-%u-%u-%u.rgba", directory, bit, info.width, info.height);
        FILE *f = fopen(path, "wb");
        if (f) {
            fwrite(rgba, 1, bytes, f);
            fclose(f);
            captured |= bit;
        }
    }
    free(rgba);
}
void online_update_app(fw_game_t *g) {
    App *a = g->state;
    scripted_online(g);
    preparation_surface(g);
    tick_cues(a);
    audio_tick(a);
    LcInput local = lc_input(&a->round);
    bool loaded = a->prep.context.resources == LC_LOAD_READY &&
                  (lc_online_status(a->online)->phase == LC_ON_LOBBY || a->onlinePrepared);
    lc_online_tick(a->online, local, loaded);
    controls_consume(a);
    const LcOnlineStatus *s = lc_online_status(a->online);
    a->round = *lc_online_round(a->online);
    a->round.held = local.held;
    a->round.aimX = local.yaw;
    a->round.aimY = local.pitch;
    a->round.audio = a->audioFrame;
    a->state = (void *)lc_online_state(a->online);
    LcLoadState resources = a->prep.context.resources;
    LcSurface surface = a->prep.context.surface;
    a->prep.context = *lc_online_context(a->online);
    a->prep.context.resources = resources;
    a->prep.context.surface = surface;
    a->prep.context.reduced_motion = a->profile.reducedMotion;
    a->prep.context.audio_assets = a->audioAssets;
    a->prep.context.audio_asset_count = current(a)->effectCount;
    a->prep.context.round_info.audio = a->audioFrame;
    memcpy(a->colors, a->round.color, sizeof a->colors);
    if (s->run != a->onlineRun) {
        preparation_close(g);
        a->onlineRun = s->run;
        a->onlinePrepared = prepare(g, s->count);
        a->prep.countdownCue = -1;
        clear_cues(a);
        controls_clear(a);
        resolve_bindings(a, &a->prep.context, &a->gameBindings);
    }
    a->bots = a->round.count ? (int)a->round.count - 1 : 0;
    for (unsigned k = 0; k < s->count; ++k) {
        a->wins[k] = (int)s->wins[k];
    }
    Page page = s->phase == LC_ON_COUNTDOWN && s->synchronized       ? COUNTDOWN
                : s->phase == LC_ON_PLAYING && s->synchronized       ? LIVE
                : s->phase == LC_ON_RESULTS && a->round.winner != -1 ? RESULT
                                                                     : ONLINE_ROOM;
    if (a->onlineMenu) {
        a->interrupted = page;
    } else {
        a->screen = page;
    }
    if (s->synchronized && s->run && a->onlinePrepared) {
        if (s->phase == LC_ON_COUNTDOWN || a->prep.presentationActive) {
            preparation_online(a, &s->presentation);
        } else {
            draw_round(a);
        }
        round_sounds(a);
        if (s->phase == LC_ON_RESULTS && a->round.winner != -1 && a->onlineRewarded != s->run) {
            reward_round(a);
            a->onlineRewarded = s->run;
            if (a->round.winner == (int)a->round.localPlayer) {
                play_feedback(a, a->win);
            }
        }
    }
    if (s->phase == LC_ON_FAILED && *s->reason) {
        if (strcmp(a->notice, s->reason)) {
            report(a, NULL, "%s", s->reason);
        }
    }
    controls_refresh(a);
    falls_tick(a);
    particle_frame(g);
    fw_game_set_rewind_enabled(g, false);
}
