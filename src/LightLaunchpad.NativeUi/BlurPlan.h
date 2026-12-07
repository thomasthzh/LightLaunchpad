#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace llp::material::glass
{
struct BlurPassPlan
{
    std::uint32_t sourceWidth = 0, sourceHeight = 0, targetWidth = 0, targetHeight = 0;
    float offset = 0;
    bool upsample = false, decodeInput = false;
};

struct BlurPlan
{
    std::array<BlurPassPlan, 11> passes = {};
    std::size_t count = 0;
};

// Full-monitor grids and float operations match GlassOptics.cpp BuildGraph.
// Kept independent of D2D so physical capture can bound the same finite taps.
inline std::optional<BlurPlan> ComputeBlurPlan(std::uint32_t width, std::uint32_t height,
    float radiusDip, float dpiScale)
{
    if (width == 0 || height == 0 || width > 32768 || height > 32768
        || !std::isfinite(radiusDip) || radiusDip < .5f || radiusDip > 96
        || !std::isfinite(dpiScale) || dpiScale <= 0 || dpiScale > 8) return std::nullopt;
    const float radius = radiusDip * dpiScale;
    const int levels = std::clamp(static_cast<int>(std::ceil(std::log2(std::max(radiusDip, 6.f) / 3.f))), 1, 6);
    const float grid = std::pow(2.f, static_cast<float>(levels));
    const float calibratedRadius = std::sqrt(std::max(radius * radius * .25f,
        radius * radius + grid * grid * (dpiScale * dpiScale / 2.25f - 1.f)));
    const float gain = calibratedRadius / (3 * grid);
    std::array<float, 7> widths = {}, heights = {};
    widths[0] = static_cast<float>(width); heights[0] = static_cast<float>(height);
    for (int level = 1; level <= levels; ++level)
    {
        widths[level] = std::ceil(widths[level - 1] * .5f);
        heights[level] = std::ceil(heights[level - 1] * .5f);
    }
    BlurPlan plan;
    const auto add = [&](int source, int target, float offset, bool upsample, bool decode) {
        plan.passes[plan.count++] = {static_cast<std::uint32_t>(widths[source]), static_cast<std::uint32_t>(heights[source]),
            static_cast<std::uint32_t>(widths[target]), static_cast<std::uint32_t>(heights[target]), offset, upsample, decode};
    };
    for (int level = 0; level < levels; ++level)
        add(level, level + 1, .75f * (1.5f + level) * gain, false, level == 0);
    for (int level = levels; level > 1; --level)
        add(level, level - 1, .65f * (1.2f + .8f * (levels - level)) * gain, true, false);
    return plan;
}
}
