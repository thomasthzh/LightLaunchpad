#pragma once

#include "BackdropCaptureRegion.h"
#include "BlurPlan.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

namespace llp::material::glass
{
struct PhysicalCaptureRequest
{
    std::uint32_t sourceWidth = 0, sourceHeight = 0;
    // Native source coordinates, contained by the original monitor. Fractional
    // origins remain continuous; upright crop dimensions must match the panel.
    std::array<float, 4> crop = {};
    int rotation = 0;
    float panelWidth = 0, panelHeight = 0, dpiScale = 1;
    // Caller-supplied stable whole-panel child ray envelope, not current focus.
    float childReachX = 0, childReachY = 0;
};

struct PhysicalCaptureRegion
{
    int left = 0, top = 0, right = 0, bottom = 0;
    bool valid = false;
};

namespace physical_detail
{
struct Span { int low, high; };

inline Span TexelSupport(double low, double high, std::uint32_t size)
{
    return {static_cast<int>(std::max(0.0, std::floor(low - .5))),
        static_cast<int>(std::min<double>(size, std::floor(high - .5) + 2))};
}

inline Span BlurInputSupport(Span output, std::uint32_t source, std::uint32_t target, double reach)
{
    // Independent interval bound for all taps + bilinear support, expressed in
    // the unchanged full-monitor grids. The extra texel also covers rounding.
    return {static_cast<int>(std::max(0.0, std::floor(output.low * static_cast<double>(source) / target - reach - 1))),
        static_cast<int>(std::min<double>(source, std::ceil(output.high * static_cast<double>(source) / target + reach + 1)))};
}

inline Span Union(Span first, Span second)
{
    return {std::min(first.low, second.low), std::max(first.high, second.high)};
}
}

// Returns an integer native ROI copied to local (0,0). A translated image view
// at (left,top) restores the original coordinates. crop/available/softSource and
// blur grids MUST still describe the original monitor, not this smaller bitmap.
// Includes default14-DIP blur, decode-first sharp taps and all five raw luma
// phases. Non-default optics require an appropriately conservative child reach.
inline PhysicalCaptureRegion ComputePhysicalCaptureRegion(const PhysicalCaptureRequest& request)
{
    using namespace physical_detail;
    if (request.sourceWidth == 0 || request.sourceHeight == 0 || request.sourceWidth > 16384 || request.sourceHeight > 16384
        || request.rotation < 0 || request.rotation > 3) return {};
    for (float value : {request.panelWidth, request.panelHeight, request.dpiScale, request.childReachX, request.childReachY})
        if (!std::isfinite(value)) return {};
    for (float value : request.crop) if (!std::isfinite(value)) return {};
    if (request.panelWidth <= 0 || request.panelHeight <= 0 || request.dpiScale <= 0 || request.dpiScale > 8
        || request.childReachX < 0 || request.childReachY < 0 || request.childReachX > 16384 || request.childReachY > 16384) return {};
    const auto& crop = request.crop;
    const float cropWidth = crop[2] - crop[0], cropHeight = crop[3] - crop[1];
    if (crop[0] < 0 || crop[1] < 0 || crop[2] > request.sourceWidth || crop[3] > request.sourceHeight
        || cropWidth <= 0 || cropHeight <= 0
        || request.panelWidth != (request.rotation % 2 ? cropHeight : cropWidth)
        || request.panelHeight != (request.rotation % 2 ? cropWidth : cropHeight)) return {};

    float originX = crop[0], originY = crop[1];
    auto uprightWidth = request.sourceWidth, uprightHeight = request.sourceHeight;
    if (request.rotation == 1) { originX = request.sourceHeight - crop[3]; originY = crop[0]; std::swap(uprightWidth, uprightHeight); }
    else if (request.rotation == 2) { originX = request.sourceWidth - crop[2]; originY = request.sourceHeight - crop[3]; }
    else if (request.rotation == 3) { originX = crop[1]; originY = request.sourceWidth - crop[2]; std::swap(uprightWidth, uprightHeight); }
    const auto capture = ComputeCaptureRegion(request.panelWidth, request.panelHeight, request.dpiScale,
        originX, originY, uprightWidth, uprightHeight);
    const auto blur = ComputeBlurPlan(request.sourceWidth, request.sourceHeight, 14, request.dpiScale);
    if (!capture || !blur) return {};

    const double x0 = std::min<double>(capture->sampleBounds[0], -request.childReachX);
    const double y0 = std::min<double>(capture->sampleBounds[1], -request.childReachY);
    const double x1 = std::max<double>(capture->sampleBounds[2], request.panelWidth + request.childReachX);
    const double y1 = std::max<double>(capture->sampleBounds[3], request.panelHeight + request.childReachY);
    double sourceLeft = crop[0] + x0, sourceTop = crop[1] + y0;
    double sourceRight = crop[0] + x1, sourceBottom = crop[1] + y1;
    if (request.rotation == 1)
    {
        sourceLeft = crop[0] + y0; sourceRight = crop[0] + y1;
        sourceTop = crop[3] - x1; sourceBottom = crop[3] - x0;
    }
    else if (request.rotation == 2)
    {
        sourceLeft = crop[2] - x1; sourceRight = crop[2] - x0;
        sourceTop = crop[3] - y1; sourceBottom = crop[3] - y0;
    }
    else if (request.rotation == 3)
    {
        sourceLeft = crop[2] - y1; sourceRight = crop[2] - y0;
        sourceTop = crop[1] + x0; sourceBottom = crop[1] + x1;
    }
    sourceLeft = std::clamp(sourceLeft, .5, request.sourceWidth - .5);
    sourceRight = std::clamp(sourceRight, .5, request.sourceWidth - .5);
    sourceTop = std::clamp(sourceTop, .5, request.sourceHeight - .5);
    sourceBottom = std::clamp(sourceBottom, .5, request.sourceHeight - .5);
    Span copiedX = TexelSupport(sourceLeft, sourceRight, request.sourceWidth);
    Span copiedY = TexelSupport(sourceTop, sourceBottom, request.sourceHeight);
    const auto& finalPass = blur->passes[blur->count - 1];
    const float softX = static_cast<float>(finalPass.targetWidth) / request.sourceWidth;
    const float softY = static_cast<float>(finalPass.targetHeight) / request.sourceHeight;
    Span blurX = TexelSupport(std::clamp(sourceLeft * softX, .5, finalPass.targetWidth - .5),
        std::clamp(sourceRight * softX, .5, finalPass.targetWidth - .5), finalPass.targetWidth);
    Span blurY = TexelSupport(std::clamp(sourceTop * softY, .5, finalPass.targetHeight - .5),
        std::clamp(sourceBottom * softY, .5, finalPass.targetHeight - .5), finalPass.targetHeight);
    for (std::size_t index = blur->count; index-- > 0;)
    {
        const auto& pass = blur->passes[index];
        const double reach = pass.offset * (pass.upsample ? 2.0 : 1.0);
        blurX = BlurInputSupport(blurX, pass.sourceWidth, pass.targetWidth, reach);
        blurY = BlurInputSupport(blurY, pass.sourceHeight, pass.targetHeight, reach);
    }
    copiedX = Union(copiedX, blurX); copiedY = Union(copiedY, blurY);

    constexpr std::array<std::array<float, 2>, 5> phases = {{{0, 0}, {-.25f, -.25f}, {.25f, -.25f}, {-.25f, .25f}, {.25f, .25f}}};
    for (const auto& phase : phases)
    {
        const float ux = -phase[0] * request.panelWidth / 16.f;
        const float uy = -phase[1] * request.panelHeight / 12.f;
        float dx = ux, dy = uy;
        if (request.rotation == 1) { dx = uy; dy = -ux; }
        else if (request.rotation == 2) { dx = -ux; dy = -uy; }
        else if (request.rotation == 3) { dx = -uy; dy = ux; }
        dx = std::clamp(dx, -crop[0], request.sourceWidth - crop[2]);
        dy = std::clamp(dy, -crop[1], request.sourceHeight - crop[3]);
        copiedX = Union(copiedX, TexelSupport(crop[0] + dx, crop[2] + dx, request.sourceWidth));
        copiedY = Union(copiedY, TexelSupport(crop[1] + dy, crop[3] + dy, request.sourceHeight));
    }
    return {copiedX.low, copiedY.low, copiedX.high, copiedY.high, copiedX.low < copiedX.high && copiedY.low < copiedY.high};
}
}
