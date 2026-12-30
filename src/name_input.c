#include "host.h"

bool name_input(fw_game_t *game, const char *name) {
    App *a = game->state;
    if (name && !fw_text_edit_set(&a->text, name)) {
        return false;
    }
    return fw_game_text_input(game, name ? &a->text : NULL);
}
