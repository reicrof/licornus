#pragma once
#include <licornus/game.h>

#define CHARACTER_RISE_SECONDS 2.1f
#define CHARACTER_RETURN_SECONDS (LC_RECOVERY_SECONDS - CHARACTER_RISE_SECONDS)

// The shared stumble carries the fall. Recovery uses its own authored clips.
static inline LcPose stumble_pose(float amount) {
    amount = lc_clamp(amount, 0, 1);
    // Keep the prone pose just inside the one-second clip so it cannot wrap.
    return (LcPose){.clip = "stumble", .phase = .999f * amount};
}
