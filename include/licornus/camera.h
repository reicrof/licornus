#pragma once
// Included by game.h. This compact view crosses the original runtime 1 ABI by value.
typedef enum { LC_CHASE, LC_FIRST_PERSON, LC_FIXED } LcLens;
typedef struct {
    LcLens model;
    float yaw, pitch, distance, height, fov;
} LcCamera;

// Independent camera capabilities. Start with lc_camera_profile(model) and customize a copy.
enum {
    LC_CAMERA_YAW = 1,
    LC_CAMERA_PITCH = 2,
    LC_CAMERA_FOLLOW_Y = 4,
    LC_CAMERA_FLOOR = 8,
    LC_CAMERA_HIDE_SELF = 16,
    LC_CAMERA_CRAWL = 32,
    LC_CAMERA_FALL_BACK = 64
};
typedef struct {
    unsigned features;
    float yaw, pitch, distance, height, fov; // Absolute rest angles in radians. Zero distance is eye level.
    float yawScale, pitchScale, minPitch, maxPitch;
    float shoulder, floorY, clearance, crawlHeight;
} LcCameraProfile;
