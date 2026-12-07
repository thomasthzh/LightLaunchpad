#include "SpotlightAlpha.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace llp::spotlight
{
namespace
{
bool PixelDiffers(std::uint32_t left, std::uint32_t right)
{
    return std::abs(static_cast<int>(left & 0xFF) - static_cast<int>(right & 0xFF))
        + std::abs(static_cast<int>((left >> 8) & 0xFF) - static_cast<int>((right >> 8) & 0xFF))
        + std::abs(static_cast<int>((left >> 16) & 0xFF) - static_cast<int>((right >> 16) & 0xFF)) > 12;
}

std::uint32_t Premultiply(std::uint32_t pixel, std::uint8_t alpha)
{
    if (alpha == 0) return 0;
    if (alpha == 255) return (pixel & 0x00FFFFFF) | 0xFF000000;
    const std::uint32_t b = ((pixel & 0xFF) * alpha + 127) / 255;
    const std::uint32_t g = (((pixel >> 8) & 0xFF) * alpha + 127) / 255;
    const std::uint32_t r = (((pixel >> 16) & 0xFF) * alpha + 127) / 255;
    return (static_cast<std::uint32_t>(alpha) << 24) | (r << 16) | (g << 8) | b;
}

std::uint32_t Blend(std::uint32_t base, std::uint32_t content, double amount)
{
    std::uint32_t result = 0;
    for (int shift : { 0, 8, 16 })
    {
        const int start = static_cast<int>((base >> shift) & 0xFF);
        const int end = static_cast<int>((content >> shift) & 0xFF);
        const auto channel = static_cast<std::uint32_t>(std::clamp(
            static_cast<int>(std::round(start + (end - start) * amount)), 0, 255));
        result |= channel << shift;
    }
    return result;
}

double SmoothStep(double start, double end, double value)
{
    if (start == end) return value >= end ? 1.0 : 0.0;
    const double t = std::clamp((value - start) / (end - start), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

double RowContentCoverage(int y, const AlphaParameters& parameters)
{
    if (y < parameters.contentClip.top) return 1.0;
    const double py = static_cast<double>(y) + 0.5;
    const double top = SmoothStep(parameters.contentClip.top,
        parameters.contentClip.top + static_cast<double>(parameters.featherSizePx), py);
    const double bottom = 1.0 - SmoothStep(
        parameters.contentClip.bottom - static_cast<double>(parameters.featherSizePx),
        parameters.contentClip.bottom, py);
    return std::clamp(std::min(top, bottom), 0.0, 1.0);
}
}

void FillCompositionHitMask(std::uint32_t* pixels, int width, int height, int radius)
{
    if (!pixels || width <= 0 || height <= 0) return;
    const int r = std::clamp(radius, 1, std::max(1, std::min(width, height) / 2));
    const auto stride = static_cast<std::size_t>(width);
    std::fill_n(pixels, stride * static_cast<std::size_t>(height), 0x01000000u);
    const std::int64_t radiusSquared = static_cast<std::int64_t>(r) * r;
    // The central strips already match the Host. Only the four corner
    // squares need integer-circle tests; no per-window sqrt or allocation.
    for (int y = 0; y < r; ++y)
    {
        const std::int64_t dy = r - y;
        const auto top = static_cast<std::size_t>(y) * stride;
        const auto bottom = static_cast<std::size_t>(height - 1 - y) * stride;
        for (int x = 0; x < r; ++x)
        {
            const std::int64_t dx = r - x;
            if (dx * dx + dy * dy <= radiusSquared) continue;
            const auto left = static_cast<std::size_t>(x);
            const auto right = static_cast<std::size_t>(width - 1 - x);
            pixels[top + left] = 0;
            pixels[top + right] = 0;
            pixels[bottom + left] = 0;
            pixels[bottom + right] = 0;
        }
    }
}

void ApplyAlpha(const std::uint32_t* basePixels, std::uint32_t* fullPixels,
    int width, int height, const AlphaParameters& parameters)
{
    if (!basePixels || !fullPixels || width <= 0 || height <= 0) return;
    const double radius = std::max(1.0, std::min<double>(parameters.cornerRadiusPx,
        std::min(width, height) * 0.5));
    const double halfWidth = width * 0.5;
    const double halfHeight = height * 0.5;
    for (int y = 0; y < height; ++y)
    {
        const double qy = std::abs(y + 0.5 - halfHeight) - (halfHeight - radius);
        const bool cornerRow = qy > 0.0;
        const double rowCoverage = RowContentCoverage(y, parameters);
        const auto rowAlpha = static_cast<std::uint8_t>(std::round(parameters.glassAlpha
            + (255 - parameters.glassAlpha) * rowCoverage));
        const bool auxiliaryRow = y >= parameters.auxiliary.top && y < parameters.auxiliary.bottom;
        const std::size_t rowOffset = static_cast<std::size_t>(y) * static_cast<std::size_t>(width);
        for (int x = 0; x < width; ++x)
        {
            double coverage = 1.0;
            if (cornerRow)
            {
                const double qx = std::abs(x + 0.5 - halfWidth) - (halfWidth - radius);
                if (qx > 0.0)
                    coverage = std::clamp(0.5 - (std::sqrt(qx * qx + qy * qy) - radius), 0.0, 1.0);
            }
            const std::size_t index = rowOffset + static_cast<std::size_t>(x);
            if (coverage <= 0.0)
            {
                fullPixels[index] = 0;
                continue;
            }

            const bool contentPixel = PixelDiffers(basePixels[index], fullPixels[index]);
            const bool auxiliaryPixel = auxiliaryRow
                && x >= parameters.auxiliary.left && x < parameters.auxiliary.right;
            const double contentCoverage = contentPixel && !auxiliaryPixel ? rowCoverage : 1.0;
            if (contentPixel && contentCoverage < 1.0)
                fullPixels[index] = Blend(basePixels[index], fullPixels[index], contentCoverage);
            const auto targetAlpha = !contentPixel ? parameters.glassAlpha
                : (auxiliaryPixel ? static_cast<std::uint8_t>(255) : rowAlpha);
            const auto alpha = coverage >= 1.0 ? targetAlpha
                : static_cast<std::uint8_t>(std::clamp(
                    static_cast<int>(std::round(targetAlpha * coverage)), 0, 255));
            fullPixels[index] = Premultiply(fullPixels[index], alpha);
        }
    }
}
}
