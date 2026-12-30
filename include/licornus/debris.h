#pragma once
// Publish every frame while missing. Only the transition launches a body.
// Additional velocity is in world m/s. The host samples the actual joint.
static inline void lc_detach(LcScene *s, unsigned player, LcRegion region, LcVec velocity) {
    if (player >= LC_PLAYERS || (unsigned)region >= LC_REGION_COUNT || !isfinite(velocity.x) ||
        !isfinite(velocity.y) || !isfinite(velocity.z)) {
        return;
    }
    lc_hide_region(s, player, region);
    s->separation[player].regions |= 1u << region;
    s->separation[player].velocity[region] = velocity;
}
