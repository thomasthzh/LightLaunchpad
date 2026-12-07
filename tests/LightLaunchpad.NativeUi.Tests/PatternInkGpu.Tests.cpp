#include "MaterialRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

// Test-only ABI, matching FullCoolComposite. The seam must upload the REAL
// MaterialEvidenceBackground.cpp case6 byte formula to a2560x1600 texture:
// phaseX=(x+phase*11)%196, phaseY=(y+phase*7)%32;
// grid=(x+phase*3)%32==0 || (y+phase*2)%32==0;
// text=phaseY>=8 && phaseY<=11 && phaseX>=12 && phaseX<174
//      && (phaseX/13)%3!=1;
// RGB=text?(22,31,43):grid?(110,126,146):(224,230,238), alpha255.
// phase0..3, source origin(300,44), normal automatic production readback/ink,
// candidateDesktopIdentity101 throughout. No supplied luminance grid or ink.
extern "C" int LLP_MaterialRenderFullPatternComposite(
    const llp::material::SceneSnapshot*, int phase, int width, int height,
    int sourceLeft, int sourceTop, float pointerX, float pointerY,
    const llp::material::ContentPresentationEvidence* forcedInk,
    std::uint8_t* output, std::size_t bytes,
    llp::material::ContentPresentationEvidence* rasterInk, float* sampledGrid);
extern "C" int LLP_MaterialRenderAdaptiveCompositeAtLight(
    const llp::material::SceneSnapshot*, int backdrop, int width, int height,
    float pointerX, float pointerY, std::uint8_t*, std::size_t,
    llp::material::ContentPresentationEvidence*);
extern "C" int LLP_MaterialRenderSceneOverlayPixelsWithInk(
    const llp::material::SceneSnapshot*, const llp::material::ContentPresentationEvidence*,
    int, int, std::uint8_t*, std::size_t);
extern "C" int LLP_MaterialProbeInkAtlasFlat(int rotation, int inset, int backdrop,
    std::int64_t*, std::size_t);

namespace
{
constexpr int Width = 1960, Height = 1440, Dpi = 192;
using Pixels = std::vector<std::uint8_t>;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void VerifyFlatAtlasAcrossRotationsAndRealBitmapEdges()
{
    int checked = 0;
    for (int rotation = 0; rotation < 4; ++rotation)
        for (int inset : {0, 1}) for (int backdrop : {0, 128, 235})
        {
            std::array<std::int64_t, 7> facts = {};
            Require(LLP_MaterialProbeInkAtlasFlat(rotation, inset, backdrop,
                facts.data(), facts.size()) == 0, "Actual rotated/edge atlas readback failed.");
            std::cout << "METRIC InkAtlasFlat rotation=" << rotation << " inset=" << inset
                << " gray=" << backdrop << " copy=" << facts[0] << " complete=" << facts[1]
                << " tone1000=" << facts[2] << " centreLinear1000000=" << facts[3]
                << " sameFrame=" << facts[4] << " detailConfident=" << facts[5]
                << " maxCentreByteDelta=" << facts[6] << '\n';
            Require(facts[0] == 1 && facts[1] == 1 && facts[4] == 1,
                "Atlas must complete one same-frame copy/readback.");
            const double encoded = backdrop / 255.0;
            const double linear = encoded <= .04045 ? encoded / 12.92
                : std::pow((encoded + .055) / 1.055, 2.4);
            Require(std::abs(facts[2] - encoded * 1000) <= 1
                && std::abs(facts[3] - linear * 1000000) <= 2 && facts[6] <= 1,
                "Old centre samples/tone changed on a uniform source.");
            Require(facts[5] == 1, "Probe geometry fabricated complexity on a flat source.");
            ++checked;
        }
    std::cout << "PASS PatternInk_ActualFlatAtlasRotationsAndEdges " << checked << "/24\n";
}

llp::material::SceneSnapshot MakeScene()
{
    llp::material::SceneSnapshot scene;
    scene.generation = 16;
    scene.policy = llp::adaptive::ResolvePolicy({});
    llp::geometry::MetricsRequest metrics;
    metrics.clientWidthPx = Width;
    metrics.clientHeightPx = Height;
    metrics.dpi = Dpi;
    metrics.spotlight = true;
    scene.metrics = llp::geometry::BuildSceneMetrics(metrics);
    llp::geometry::LayoutRequest layout;
    layout.clientWidth = Width;
    layout.tileSize = scene.metrics.tileSizePx;
    layout.gap = scene.metrics.gapPx;
    layout.left = scene.metrics.contentLeftPx;
    layout.initialContentTop = scene.metrics.initialContentTopPx;
    layout.regionHeaderHeight = scene.metrics.regionHeaderHeightPx;
    layout.groupByRegion = false;
    layout.items = {{0, L""}, {1, L""}};
    const auto geometry = llp::geometry::BuildScene(layout);
    Require(geometry.items.size() == 2, "Production geometry did not produce the two fixture items.");
    scene.items.push_back({geometry.items[0].viewportBounds, L"Flow Beta", L"", nullptr, true, false});
    scene.items.push_back({geometry.items[1].viewportBounds, L"Flow Alpha", L"", nullptr, false, false});
    scene.search.displayText = L"Flow";
    scene.auxiliary = {scene.metrics.auxiliary, L"...", false};
    const auto& tile = scene.items[0].bounds;
    Require(tile.left == 136 && tile.top == 228 && tile.right == 392 && tile.bottom == 484
        && scene.metrics.contentClip.left == 136 && scene.metrics.contentClip.top == 200,
        "Production geometry no longer reproduces the observed192DPI layout.");
    return scene;
}

bool Core(const Pixels& image, int p)
{
    return image[p + 3] >= 254 && image[p] >= 254 && image[p + 1] >= 254 && image[p + 2] >= 254;
}

bool Halo(const Pixels& image, int p)
{
    return image[p + 3] >= 191 && image[p] <= 1 && image[p + 1] <= 1 && image[p + 2] <= 1;
}

bool TransparentContour(const Pixels& image, llp::geometry::Rect roi, int x, int y)
{
    if (image[(y * Width + x) * 4 + 3] > 1) return false;
    for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx)
    {
        const int nx = x + dx, ny = y + dy;
        if (nx >= roi.left && nx < roi.right && ny >= roi.top && ny < roi.bottom
            && image[(ny * Width + nx) * 4 + 3] > 1) return true;
    }
    return false;
}

llp::adaptive::Color ColorAt(const Pixels& image, int p)
{
    return {image[p + 2], image[p + 1], image[p]};
}

struct Measurement
{
    int cores = 0, contours = 0, unpairedCore = 0, unpairedContour = 0, wrongCore = 0;
    double minimum = 100;
    int worstCore = -1, worstNeighbor = -1;
};

Measurement Measure(const Pixels& actual, const Pixels& mask,
    llp::geometry::Rect roi, llp::material::InkStyle ink, int reach)
{
    Measurement result;
    const auto eligible = [&](int x, int y) {
        return ink.haloEnabled ? Halo(mask, (y * Width + x) * 4) : TransparentContour(mask, roi, x, y);
    };
    const auto nearest = [&](int x, int y, bool seekCore) {
        int bestDistance = reach * reach + 1;
        double nearestMinimum = 100;
        int worstCore = -1, worstNeighbor = -1;
        for (int dy = -reach; dy <= reach; ++dy) for (int dx = -reach; dx <= reach; ++dx)
        {
            const int nx = x + dx, ny = y + dy, distance = dx * dx + dy * dy;
            if (nx < roi.left || nx >= roi.right || ny < roi.top || ny >= roi.bottom
                || distance > reach * reach || distance > bestDistance) continue;
            const int q = (ny * Width + nx) * 4;
            if (seekCore ? !Core(mask, q) : !eligible(nx, ny)) continue;
            if (distance < bestDistance) nearestMinimum = 100;
            bestDistance = distance;
            const int p = (y * Width + x) * 4, core = seekCore ? q : p, neighbor = seekCore ? p : q;
            const double contrast = llp::adaptive::ContrastRatio(ColorAt(actual, core), ColorAt(actual, neighbor));
            // Every equally nearest sample participates in BOTH directions.
            if (contrast < nearestMinimum)
            {
                nearestMinimum = contrast;
                worstCore = core;
                worstNeighbor = neighbor;
            }
        }
        if (bestDistance > reach * reach) return false;
        if (nearestMinimum < result.minimum)
        {
            result.minimum = nearestMinimum;
            result.worstCore = worstCore;
            result.worstNeighbor = worstNeighbor;
        }
        return true;
    };
    for (int y = roi.top; y < roi.bottom; ++y) for (int x = roi.left; x < roi.right; ++x)
    {
        const int p = (y * Width + x) * 4;
        if (Core(mask, p))
        {
            ++result.cores;
            const auto color = ColorAt(actual, p);
            if (std::abs(color.red - ink.foreground.red) > 4
                || std::abs(color.green - ink.foreground.green) > 4
                || std::abs(color.blue - ink.foreground.blue) > 4) ++result.wrongCore;
            if (!nearest(x, y, false)) ++result.unpairedCore;
        }
        if (eligible(x, y))
        {
            ++result.contours;
            if (!nearest(x, y, true)) ++result.unpairedContour;
        }
    }
    return result;
}

bool Verify(const char* name, int phase, const llp::material::SceneSnapshot& scene,
    const Pixels& actual, const llp::material::ContentPresentationEvidence& ink)
{
    Require(ink.valid && ink.luminanceValid && ink.sceneGeneration == scene.generation
        && ink.desktopFrameIdentity == 101 && ink.luminanceFrameIdentity == 101,
        "Pattern fixture must use automatic SAME-FRAME actual GPU luminance, not a supplied/stale grid.");
    auto coverage = ink;
    coverage.focusRim.foreground = {255, 255, 255};
    Pixels mask(actual.size());
    Require(LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene, &coverage, Width, Height,
        mask.data(), mask.size()) == 0, "Same production focus identity overlay render failed.");
    const auto& tile = scene.items[0].bounds;
    const float half = llp::material::ResolveFocusHaloWidthPx(Dpi) * .5f;
    const float offset = llp::material::ResolveFocusRasterOffsetPx(Dpi);
    const auto& clip = scene.metrics.contentClip;
    const llp::geometry::Rect roi = {
        std::max(clip.left, static_cast<int>(std::floor(tile.left + offset - half))),
        std::max(clip.top, static_cast<int>(std::floor(tile.top + offset - half))),
        std::min(clip.right, static_cast<int>(std::ceil(tile.right + offset + half))),
        std::min(clip.bottom, static_cast<int>(std::ceil(tile.bottom + offset + half)))};
    const int reach = static_cast<int>(std::ceil((llp::material::ResolveFocusHaloWidthPx(Dpi)
        - llp::material::ResolveFocusRimWidthPx(Dpi)) * .5 + 3));
    const auto result = Measure(actual, mask, roi, ink.focusRim, reach);
    std::cout << "METRIC PatternInk name=" << name << " phase=" << phase << " dpi=192"
        << " desktopId=" << ink.desktopFrameIdentity << " luminanceId=" << ink.luminanceFrameIdentity
        << " halo=" << ink.focusRim.haloEnabled << " cores=" << result.cores << " contours=" << result.contours
        << " unpaired=" << result.unpairedCore << ',' << result.unpairedContour << " wrongCore=" << result.wrongCore
        << " minimum=" << result.minimum
        << " worstCore=" << result.worstCore / 4 % Width << ',' << result.worstCore / 4 / Width
        << " worstNeighbor=" << result.worstNeighbor / 4 % Width << ',' << result.worstNeighbor / 4 / Width << '\n';
    return result.cores >= 8 && result.contours >= 8 && result.unpairedCore == 0
        && result.unpairedContour == 0 && result.wrongCore == 0 && result.minimum >= 3;
}
}

int main(int argc, char** argv)
{
    try
    {
        int onlyPhase = -1;
        if (argc == 3 && std::string(argv[1]) == "--phase") onlyPhase = std::stoi(argv[2]);
        Require((argc == 1 || (argc == 3 && onlyPhase >= 0 && onlyPhase <= 3)),
            "Usage: PatternInkGpu.Tests.exe [--phase0..3, as two arguments]");
        VerifyFlatAtlasAcrossRotationsAndRealBitmapEdges();
        const auto scene = MakeScene();
        Pixels actual(static_cast<std::size_t>(Width) * Height * 4);
        llp::material::ContentPresentationEvidence ink;
        Require(LLP_MaterialRenderAdaptiveCompositeAtLight(&scene, 235, Width, Height,
            -1, 0, actual.data(), actual.size(), &ink) == 0, "Automatic uniform bright control render failed.");
        Require(!ink.focusRim.haloEnabled, "Uniform bright source must retain clean focus ink; global forced halo is not a fix.");
        int failures = Verify("uniform-bright-control", -1, scene, actual, ink) ? 0 : 1;
        int phases = 0;
        for (int phase = 0; phase < 4; ++phase)
        {
            if (onlyPhase >= 0 && phase != onlyPhase) continue;
            std::array<float, 16 * 12> sampledGrid = {};
            Require(LLP_MaterialRenderFullPatternComposite(&scene, phase, Width, Height, 300, 44,
                -1, 0, nullptr, actual.data(), actual.size(), &ink, sampledGrid.data()) == 0,
                "Automatic same-frame full text-grid composite render failed.");
            const auto extrema = std::minmax_element(sampledGrid.begin(), sampledGrid.end());
            float jump = 0;
            for (int y = 0; y < 12; ++y) for (int x = 0; x < 16; ++x)
            {
                const int i = y * 16 + x;
                if (x < 15) jump = std::max(jump, std::abs(sampledGrid[i] - sampledGrid[i + 1]));
                if (y < 11) jump = std::max(jump, std::abs(sampledGrid[i] - sampledGrid[i + 16]));
            }
            std::cout << "METRIC PatternInkActualGrid phase=" << phase << " minimum=" << *extrema.first
                << " maximum=" << *extrema.second << " maximumAdjacentJump=" << jump << '\n';
            if (!Verify("text-grid-automatic", phase, scene, actual, ink)) ++failures;
            ++phases;
        }
        Require(phases == (onlyPhase >= 0 ? 1 : 4), "Requested pattern replay coverage was incomplete.");
        Require(failures == 0, "Actual focus contrast/bidirectional adjacency failed on automatic same-frame source.");
        std::cout << "PASS PatternInkGpu_SameFrameAutomaticFocusContrastAndFlatCleanControl\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
