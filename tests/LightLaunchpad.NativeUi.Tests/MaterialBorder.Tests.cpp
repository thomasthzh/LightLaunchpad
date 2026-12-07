#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "MaterialRenderer.h"
#include "SceneGeometry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

extern "C" int LLP_MaterialRenderAdaptiveCompositePixels(const llp::material::SceneSnapshot*,
    int, int, int, std::uint8_t*, std::size_t, llp::material::ContentPresentationEvidence*);

namespace
{
void Require(bool condition, const std::string& message)
{
    if (!condition) throw std::runtime_error(message);
}

llp::material::SceneSnapshot MakeScene(int dpi, int policy)
{
    llp::adaptive::Environment environment;
    environment.darkMode = false;
    environment.transparencyEnabled = policy == 0;
    environment.highContrast = policy == 2;
    environment.systemWindow = {232, 232, 232};
    environment.systemWindowText = {0, 0, 0};
    llp::material::SceneSnapshot scene;
    scene.generation = 101;
    scene.policy = llp::adaptive::ResolvePolicy(environment);
    scene.metrics = llp::geometry::BuildSceneMetrics({980 * dpi / 96, 720 * dpi / 96, dpi, 100, true, 128, 16});
    scene.search.displayText = L"Flow";
    const int left = scene.metrics.contentLeftPx, top = scene.metrics.initialContentTopPx;
    const int size = scene.metrics.tileSizePx, second = left + size + scene.metrics.gapPx;
    scene.items.push_back({{left, top, left + size, top + size}, L"Flow Beta", L"", nullptr, true, false});
    scene.items.push_back({{second, top, second + size, top + size}, L"Flow Alpha", L"", nullptr, false, false});
    scene.auxiliary = {scene.metrics.auxiliary, L"...", false};
    return scene;
}

double Linear(std::uint8_t encoded)
{
    const double channel = static_cast<double>(encoded) / 255;
    return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
}

double Luminance(const std::vector<std::uint8_t>& pixels, int width, int x, int y, int& minimumAlpha)
{
    const auto offset = (static_cast<std::size_t>(y) * width + x) * 4;
    minimumAlpha = std::min(minimumAlpha, static_cast<int>(pixels[offset + 3]));
    return 0.2126 * Linear(pixels[offset + 2]) + 0.7152 * Linear(pixels[offset + 1]) + 0.0722 * Linear(pixels[offset]);
}

struct EdgeProbe
{
    const char* name;
    int rimX, rimY, inwardX, inwardY, alongX, alongY;
};

double MeasureEdge(const std::vector<std::uint8_t>& pixels, int width, const EdgeProbe& probe,
    int dpi, int backdrop, const char* policy)
{
    double rim = 0, inward = 0;
    int minimumAlpha = 255;
    for (int offset = -4; offset <= 4; ++offset)
    {
        rim += Luminance(pixels, width, probe.rimX + offset * probe.alongX,
            probe.rimY + offset * probe.alongY, minimumAlpha);
        inward += Luminance(pixels, width, probe.inwardX + offset * probe.alongX,
            probe.inwardY + offset * probe.alongY, minimumAlpha);
    }
    Require(minimumAlpha >= 254, "An edge sample is unpainted or nonopaque; luminance ratio is not valid.");
    Require(inward > 0.09, "A bright flat-backdrop edge probe must have nonblack inward samples.");
    const double ratio = rim / inward;
    std::cout << "METRIC MaterialBorder dpi=" << dpi << " backdrop=" << backdrop << " policy=" << policy
        << " edge=" << probe.name << " rimLinear=" << rim / 9 << " inwardLinear=" << inward / 9
        << " ratio=" << ratio << " minimumAlpha=" << minimumAlpha << '\n';
    return ratio;
}

void TestActualCompositeHasNoUniformNormalInnerOutline()
{
    int normalFailures = 0, opaqueFailures = 0;
    for (int dpi : {96, 144, 192})
    {
        const int width = 980 * dpi / 96, height = 720 * dpi / 96;
        // Physical pixels deliberately do not scale: the unwanted rectangle is
        // a four-physical-pixel stroke. Each comparison is sixteen pixels inward.
        const std::array<EdgeProbe, 4> probes = {{
            {"left", 2, height / 2, 18, height / 2, 0, 1},
            {"right", width - 3, height / 2, width - 19, height / 2, 0, 1},
            {"top", width / 2, 3, width / 2, 19, 1, 0},
            {"bottom", width / 2, height - 2, width / 2, height - 18, 1, 0}
        }};
        for (int policy : {0, 1, 2})
        {
            const auto scene = MakeScene(dpi, policy);
            Require(scene.policy.solidSurface == (policy != 0) && scene.policy.highContrast == (policy == 2),
                "The normal, opaque and high-contrast control scenes must exercise distinct actual policies.");
            for (int backdrop : {128, 232})
            {
                if (policy != 0 && backdrop != 232) continue;
                std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
                llp::material::ContentPresentationEvidence ink;
                Require(LLP_MaterialRenderAdaptiveCompositePixels(&scene, backdrop, width, height,
                    pixels.data(), pixels.size(), &ink) == 0, "Actual production material/overlay/content GPU rendering failed.");
                const char* name = policy == 0 ? "normal" : policy == 1 ? "opaque" : "high-contrast";
                if (policy == 0)
                {
                    // Permit real directional optical shading (at most ~13.2%
                    // linear darkening at the boundary), not a uniform encoded-
                    // black 20% inner stroke (~39% linear luminance loss).
                    for (const auto& probe : probes)
                        if (MeasureEdge(pixels, width, probe, dpi, backdrop, name) < 0.85) ++normalFailures;
                }
                else
                {
                    // Preserve existing solid/high-contrast boundary semantics;
                    // deleting the stroke globally must not satisfy this test.
                    if (MeasureEdge(pixels, width, probes[0], dpi, backdrop, name) >= 0.85) ++opaqueFailures;
                }
            }
        }
    }
    std::cout << "METRIC MaterialBorderSummary normalEdges=24 normalFailures=" << normalFailures
        << " opaqueControlEdges=6 opaqueFailures=" << opaqueFailures << '\n';
    Require(normalFailures == 0, "Normal flat glass retains a broad dark inside outline: " + std::to_string(normalFailures) + " edges.");
    Require(opaqueFailures == 0, "Opaque/high-contrast border semantics changed: " + std::to_string(opaqueFailures) + " controls.");
}
}

int main()
{
    try
    {
        std::cout << std::fixed << std::setprecision(6);
        TestActualCompositeHasNoUniformNormalInnerOutline();
        std::cout << "PASS actual normal glass avoids uniform inner outline while opaque/high-contrast borders remain.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
