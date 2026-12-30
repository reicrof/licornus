#version 450
#extension GL_GOOGLE_include_directive : require
#define FW_VOLUME_DENSITY
#include "fieldwork/fw_volume.glsl"

// A smooth emissive core with zero slope at the edge. The integral along
// the central ray stays close to that of a uniform ellipsoid.
float fwVolumeDensity(FwVolumePoint p) {
    float falloff = max(0., 1. - dot(p.local, p.local));
    return 1.65 * falloff * falloff;
}
