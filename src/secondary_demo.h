#pragma once
#include "host.h"
bool secondary_demo_init(fw_game_t *);
void secondary_demo_tick(fw_game_t *, bool);
void secondary_demo_input(fw_game_t *, const fw_game_event_t *);
void secondary_demo_scene(const fw_scene_context_t *, fw_scene_draw_t *);
void secondary_demo_overlay(fw_game_t *, const fw_view_t *, const fw_scene_draw_t *, fw_frame_overlay_t *);
void secondary_demo_presented(fw_game_t *, fw_frame_info_t);
void secondary_demo_shutdown(fw_game_t *);
