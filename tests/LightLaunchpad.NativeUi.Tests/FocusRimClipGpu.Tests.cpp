#include "MaterialRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <vector>

extern "C" int LLP_MaterialRenderSceneOverlayPixelsWithInk(
    const llp::material::SceneSnapshot*, const llp::material::ContentPresentationEvidence*,
    int, int, std::uint8_t*, std::size_t);

namespace
{
constexpr int Width = 980, Height = 720;
using Pixels = std::vector<std::uint8_t>;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

bool Core(const Pixels& image, int p)
{
    return image[p + 3] >= 254 && image[p] >= 254 && image[p + 1] >= 254 && image[p + 2] >= 254;
}

bool Halo(const Pixels& image, int p)
{
    return image[p + 3] >= 191 && image[p] <= 1 && image[p + 1] <= 1 && image[p + 2] <= 1;
}

llp::adaptive::Color Composite(const Pixels& actualOverlay, int p)
{
    // Actual production premultiplied overlay, independently composited over
    // known encoded128 gray. This isolates raster support, not glass optics or
    // HWND equivalence; those retain their separate captured-pixel acceptance.
    const auto channel = [&](int i) {
        return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(
            actualOverlay[p + i] + (255 - actualOverlay[p + 3]) * 128.0 / 255)), 0, 255));
    };
    return {channel(2), channel(1), channel(0)};
}

struct Measurement
{
    int cores = 0, halos = 0, unpairedCore = 0, unpairedHalo = 0, wrongCore = 0;
    double minimumContrast = 100;
};

bool Nearest(const Pixels& mask, const Pixels& actual, llp::geometry::Rect roi,
    int x, int y, bool seekCore, double& minimum)
{
    int nearestDistance = 17;
    double nearestMinimum = 100;
    // Freeze the OLD96DPI acceptance reach4, even if a wider production halo
    // increases its derived metadata radius. A fix must restore actual nearby
    // high-coverage raster support, not merely increase the search distance.
    for (int dy = -4; dy <= 4; ++dy) for (int dx = -4; dx <= 4; ++dx)
    {
        const int nx = x + dx, ny = y + dy, distance = dx * dx + dy * dy;
        if (nx < roi.left || nx >= roi.right || ny < roi.top || ny >= roi.bottom
            || distance > 16 || distance > nearestDistance) continue;
        const int q = (ny * Width + nx) * 4;
        if (seekCore ? !Core(mask, q) : !Halo(mask, q)) continue;
        if (distance < nearestDistance) nearestMinimum = 100;
        nearestDistance = distance;
        const int p = (y * Width + x) * 4;
        nearestMinimum = std::min(nearestMinimum,
            llp::adaptive::ContrastRatio(Composite(actual, p), Composite(actual, q)));
    }
    if (nearestDistance > 16) return false;
    minimum = std::min(minimum, nearestMinimum);
    return true;
}

Measurement Measure(const Pixels& mask, const Pixels& actual, llp::geometry::Rect roi)
{
    Measurement result;
    for (int y = roi.top; y < roi.bottom; ++y) for (int x = roi.left; x < roi.right; ++x)
    {
        const int p = (y * Width + x) * 4;
        if (Core(mask, p))
        {
            ++result.cores;
            const auto color = Composite(actual, p);
            if (std::max({color.red, color.green, color.blue}) > 4) ++result.wrongCore;
            if (!Nearest(mask, actual, roi, x, y, false, result.minimumContrast))
            {
                ++result.unpairedCore;
                std::cout << "UNPAIRED_FOCUS_CORE x=" << x << " y=" << y << "\n";
            }
        }
        if (Halo(mask, p))
        {
            ++result.halos;
            if (!Nearest(mask, actual, roi, x, y, true, result.minimumContrast))
            {
                ++result.unpairedHalo;
                std::cout << "UNPAIRED_FOCUS_HALO x=" << x << " y=" << y << "\n";
            }
        }
    }
    return result;
}

Measurement Run(bool clipped)
{
    // Exact observed96DPI failure scene: focus tile touches contentClip.left.
    // The unclipped translated control distinguishes clipping from backdrop,
    // alpha-threshold, renderer initialization or rounded-stroke failure.
    const int tileLeft = clipped ? 68 : 80;
    llp::material::SceneSnapshot scene;
    scene.generation = 15;
    scene.policy = llp::adaptive::ResolvePolicy({});
    scene.metrics.dpi = 96;
    scene.metrics.contentClip = {68, 100, 912, 648};
    scene.items.push_back({{tileLeft, 114, tileLeft + 128, 242}, L"", L"", nullptr, true, false});
    llp::material::ContentPresentationEvidence ink;
    ink.valid = true;
    ink.sceneGeneration = scene.generation;
    ink.focusRim = {{0, 0, 0}, true};
    ink.captions.push_back({scene.items[0].bounds, {{0, 0, 0}, true}});
    Pixels actual(static_cast<std::size_t>(Width) * Height * 4), mask(actual.size());
    Require(LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene, &ink, Width, Height,
        actual.data(), actual.size()) == 0, "Actual production black focus overlay render failed.");
    auto coverage = ink;
    coverage.focusRim.foreground = {255, 255, 255};
    Require(LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene, &coverage, Width, Height,
        mask.data(), mask.size()) == 0, "Actual production identity focus overlay render failed.");

    const float half = llp::material::ResolveFocusHaloWidthPx(96) * .5f;
    const float offset = llp::material::ResolveFocusRasterOffsetPx(96);
    const auto& tile = scene.items[0].bounds;
    const llp::geometry::Rect roi = {
        std::max(68, static_cast<int>(std::floor(tile.left + offset - half))),
        std::max(100, static_cast<int>(std::floor(tile.top + offset - half))),
        std::min(912, static_cast<int>(std::ceil(tile.right + offset + half))),
        std::min(648, static_cast<int>(std::ceil(tile.bottom + offset + half)))};
    const auto result = Measure(mask, actual, roi);
    std::cout << "METRIC FocusRimClip dpi=96 clipped=" << clipped
        << " rimWidth=" << llp::material::ResolveFocusRimWidthPx(96)
        << " haloWidth=" << llp::material::ResolveFocusHaloWidthPx(96)
        << " fixedCircularReach=4 cores=" << result.cores << " halos=" << result.halos
        << " unpairedCore=" << result.unpairedCore << " unpairedHalo=" << result.unpairedHalo
        << " wrongForeground=" << result.wrongCore << " minimumContrast=" << result.minimumContrast << "\n";
    return result;
}
}

int main()
{
    try
    {
        const auto clipped = Run(true), unclipped = Run(false);
        for (const auto& measured : {clipped, unclipped})
            Require(measured.cores >= 8 && measured.halos >= 8 && measured.unpairedCore == 0
                && measured.unpairedHalo == 0 && measured.wrongCore == 0 && measured.minimumContrast >= 3,
                "Every real focus core/halo must be bidirectionally paired within fixedreach4 at actual contrast3.");
        std::cout << "PASS FocusRimClipGpu_ActualRoundedSupportAtContentClip\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << "\n";
        return 1;
    }
}
