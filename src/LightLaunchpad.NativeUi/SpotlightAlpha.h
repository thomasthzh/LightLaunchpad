#pragma once

#include "SceneGeometry.h"
#include <cstdint>

namespace llp::spotlight
{
struct AlphaParameters
{
    int cornerRadiusPx = 1;
    geometry::Rect contentClip;
    geometry::Rect auxiliary;
    int featherSizePx = 44;
    std::uint8_t glassAlpha = 200;
};

// Apply the rounded, premultiplied BGRA boundary and content feather in place.
// Both buffers contain width * height pixels; they may be the same buffer.
void ApplyAlpha(const std::uint32_t* basePixels, std::uint32_t* fullPixels,
    int width, int height, const AlphaParameters& parameters);

// Fill width * height pixels with RGB=0/alpha=1 inside the Host's integer
// rounded hit shape and alpha=0 outside. No allocation; null/nonpositive
// dimensions are unchanged. Radius clamps to [1, max(1, min(width,height)/2)].
void FillCompositionHitMask(std::uint32_t* pixels, int width, int height, int radius);
}
