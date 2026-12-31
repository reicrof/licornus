#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <licornus/game.h>

enum {
    MAX_CLIPS = 48,
    MAX_IMAGES = 24,
    MAX_EFFECTS = 96,
    MAX_MIXED_EFFECTS = MAX_EFFECTS + 32,
    MAX_REQUIRED_PARTS = 64,
    MAX_LIBRARIES = 8,
    MAX_FACES = 29
};
enum { TOOL_VIEW = 1, TOOL_FALL = 2, TOOL_LASER = 4, TOOL_LEGACY = 8 };
typedef enum { LOOK_LEGACY, LOOK_OFF, LOOK_FREE, LOOK_DELTA, LOOK_DRAG, LOOK_CAPTURED } Look;
typedef struct {
    Look look;
    unsigned primary, secondary, middle, shift, block;
} InputMap;
typedef struct {
    char collection[32], title[64], version[32], instructions[220], controls[160];
    LcTutorial tutorial;
    LcCinematicPolicy cinematic;
    int min, max;
    unsigned capabilities, studioTools;
    InputMap input;
    bool preview, sprint, skinHits, studio, ion, sandEvents;
    unsigned assets, required;
    char ids[512][48];
    unsigned partCount;
    char parts[MAX_REQUIRED_PARTS][64];
} Manifest;

typedef enum { CHARACTER, CLIP, PROP, SOUND, FACE, EFFECT_SHEET, IMAGE, GARMENT, KINDS } AssetKind;
typedef struct {
    AssetKind kind;
    bool local, required;
    char name[32], file[96];
} Asset;
Asset resolve_asset(const char *id, const char *folder, const char *collection, bool required);
void asset_path(char *path, size_t capacity, const Asset *, const char *folder);

// A NULL platform accepts source metadata. Installed packages require an exact platform.
bool valid_audio(const char *path);
bool valid_effect_sheet(const char *path, const char *name);
bool manifest_id(const char *);
bool manifest_read(Manifest *, const char *path, const char *folder, const char *platform, char *error,
                   size_t capacity);
