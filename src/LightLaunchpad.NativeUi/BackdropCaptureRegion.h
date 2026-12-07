#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <optional>

namespace llp::material::glass
{
struct CaptureRegion
{
    std::uint32_t textureWidth = 0, textureHeight = 0;
    // Reserved for physical ROI copying. The source rectangle encloses fractional
    // pixels; the destination offset comes from continuous source clipping.
    int sourceLeft = 0, sourceTop = 0, copyWidth = 0, copyHeight = 0;
    int destinationLeft = 0, destinationTop = 0;
    // Upright panel-local pixels, not source texture coordinates or rounded ROI
    // coordinates. Bucket padding is not additional available background.
    std::array<float, 4> sampleBounds = {};
};

inline std::optional<CaptureRegion> ComputeCaptureRegion(float panelWidthPx,
    float panelHeightPx, float dpiScale, float panelOriginXPx, float panelOriginYPx,
    std::uint32_t sourceWidthPx, std::uint32_t sourceHeightPx)
{
    if (!std::isfinite(panelWidthPx) || !std::isfinite(panelHeightPx)
        || !std::isfinite(dpiScale) || !std::isfinite(panelOriginXPx) || !std::isfinite(panelOriginYPx)
        || panelWidthPx <= 0 || panelHeightPx <= 0 || dpiScale <= 0
        || sourceWidthPx == 0 || sourceHeightPx == 0
        || sourceWidthPx > static_cast<std::uint32_t>(std::numeric_limits<int>::max())
        || sourceHeightPx > static_cast<std::uint32_t>(std::numeric_limits<int>::max())) return std::nullopt;

    // Keep intermediate calculations wider than the public float/int boundary.
    // The resulting virtual texture must fit the native D3D11 texture limit.
    constexpr double maxTextureSize = 16384;
    const double width = panelWidthPx, height = panelHeightPx, scale = dpiScale;
    const double originX = panelOriginXPx, originY = panelOriginYPx;
    const double padDip = std::max(14.0, std::clamp(0.35 * std::min(width, height) / scale + 8.0, 12.0, 80.0));
    const double pad = padDip * scale;
    const double paddedWidth = width + 2 * pad, paddedHeight = height + 2 * pad;
    if (!std::isfinite(paddedWidth) || !std::isfinite(paddedHeight)
        || paddedWidth > maxTextureSize || paddedHeight > maxTextureSize) return std::nullopt;

    const double textureWidth = std::ceil(std::ceil(paddedWidth) / 64) * 64;
    const double textureHeight = std::ceil(std::ceil(paddedHeight) / 64) * 64;
    const double virtualLeft = originX - pad, virtualTop = originY - pad;
    const double copyLeft = std::max(0.0, virtualLeft), copyTop = std::max(0.0, virtualTop);
    const double copyRight = std::min<double>(sourceWidthPx, originX + width + pad);
    const double copyBottom = std::min<double>(sourceHeightPx, originY + height + pad);
    if (copyLeft >= copyRight || copyTop >= copyBottom) return std::nullopt;

    const double sourceLeft = std::floor(copyLeft), sourceTop = std::floor(copyTop);
    const double copyWidth = std::ceil(copyRight) - sourceLeft;
    const double copyHeight = std::ceil(copyBottom) - sourceTop;
    const double destinationLeft = std::floor(copyLeft - virtualLeft);
    const double destinationTop = std::floor(copyTop - virtualTop);
    // Fractional enclosure can require one pixel more than an exact 64-pixel
    // bucket. Reject that unsafe copy; do not silently change the virtual domain.
    if (destinationLeft < 0 || destinationTop < 0
        || destinationLeft + copyWidth > textureWidth || destinationTop + copyHeight > textureHeight)
        return std::nullopt;

    const std::array<float, 4> bounds = {
        static_cast<float>(std::max(-pad, -originX) + textureWidth * 0.001),
        static_cast<float>(std::max(-pad, -originY) + textureHeight * 0.001),
        static_cast<float>(std::min(width + pad, sourceWidthPx - originX) - textureWidth * 0.001),
        static_cast<float>(std::min(height + pad, sourceHeightPx - originY) - textureHeight * 0.001)
    };
    // An extremely narrow source intersection has no valid inset domain. A
    // different inset would alter the reference contract, so report no region.
    if (bounds[0] >= bounds[2] || bounds[1] >= bounds[3]) return std::nullopt;

    return CaptureRegion{static_cast<std::uint32_t>(textureWidth), static_cast<std::uint32_t>(textureHeight),
        static_cast<int>(sourceLeft), static_cast<int>(sourceTop), static_cast<int>(copyWidth), static_cast<int>(copyHeight),
        static_cast<int>(destinationLeft), static_cast<int>(destinationTop), bounds};
}
}
