#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include "MaterialRenderer.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cmath>
#include <iostream>
#include <fstream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

struct MaterialLifecycleTestReport
{
    int selectedAdapter = -1;
    int selectedOutput = -1;
    int duplicateCalls = 0;
    int acquireCalls = 0;
    unsigned int maximumWaitMilliseconds = 0;
    int releaseCalls = 0;
    int redraws = 0;
    int rebuilds = 0;
    std::uint64_t acquiredFrames = 0;
    std::uint64_t presentedFrames = 0;
    std::uint64_t lastFrameIdentity = 0;
    int finalState = 0;
    int finalPath = 0;
    int finalFailure = 0;
    long long firstFrameMicroseconds = 0;
    int releaseBeforeReacquire = 0;
    int releaseBeforeRebuild = 0;
    int releaseBeforeHide = 0;
    int releaseBeforeFreeze = 0;
    int hiddenTimedWaits = 0;
    int hiddenAcquireCalls = 0;
    int affinityExcluded = 0;
    int affinityCleared = 0;
    int partialCropRejected = 0;
    int selectionOperationCalls = 0;
    int reducedMotionObserved = 0;
    int startCalls = 0;
    int freezeComposeCalls = 0;
    int diagnosticsDpi = 0;
    int diagnosticsReducedMotion = 0;
    int diagnosticsAdapterMatched = 0;
    int diagnosticsOutputMatched = 0;
    long long frameP95Microseconds = 0;
    std::uint64_t freezeSceneGeneration = 0;
    int freezeCalls = 0;
    int freezeStopOrder = 0;
    int freezeClearOrder = 0;
    int freezeComposeOrder = 0;
    std::uint64_t freezeDesktopIdentity = 0;
    int stopCalls = 0;
    int evidenceCandidateInitialResult = -1;
    int evidenceCandidateRetryResult = -1;
    int evidencePreparationActiveAfterInitial = 0;
    int evidencePreparationActiveAfterRetry = 0;
    int evidenceBaselineSnapshotCalls = 0;
};

extern "C" int LLP_MaterialRunFakeLifecycleScenario(
    int scenario,
    std::int64_t* values,
    std::size_t valueCount);

extern "C" int LLP_MaterialRunDiagnosticsPublicationScenario(
    std::int64_t* values,
    std::size_t valueCount);

extern "C" int LLP_MaterialRunInteractiveAcquireScenario(int liveDesktop, std::int64_t* values, std::size_t count);

extern "C" int LLP_MaterialRunFakeCompositionScenario(
    std::int64_t* values,
    std::size_t valueCount);

extern "C" int LLP_MaterialRunFakeCompositionFailureScenario(
    int failurePoint,
    std::int64_t* values,
    std::size_t valueCount);

extern "C" int LLP_MaterialClassifyRequiredOperation(long result);

extern "C" int LLP_MaterialRunLuminanceRotationScenario(
    int rotation,
    std::int64_t* values,
    std::size_t valueCount);

extern "C" int LLP_MaterialRunRealRequiredResourceFailureScenario(
    int operation,
    std::int64_t* values,
    std::size_t valueCount);

extern "C" int LLP_MaterialRenderOpticsPixels(
    int dpi, int rotation, int mode, std::uint8_t* output, std::size_t outputSize);

extern "C" int LLP_MaterialReadabilityGuardPixels(
    int darkMode, int kind, int backdropValue, std::int64_t* values, std::size_t count);

extern "C" int LLP_MaterialSearchViewportPixels(int chinese, std::int64_t* values, std::size_t count);
extern "C" int LLP_MaterialGlyphHaloPixels(int dpi, int darkMode, int kind, int background, std::int64_t* values, std::size_t count);
extern "C" int LLP_MaterialRenderSceneContentPixels(const llp::material::SceneSnapshot*, int, int, std::uint8_t*,std::size_t);
extern "C" int LLP_MaterialRenderSceneOverlayPixels(const llp::material::SceneSnapshot*, int, int, std::uint8_t*,std::size_t);
extern "C" double LLP_MaterialHaloPixelRatioForTest(const std::uint8_t*,const std::uint8_t*,int,int);
extern "C" int LLP_MaterialFirstStaticInkReadback(std::int64_t*,std::size_t);
extern "C" int LLP_MaterialRenderSceneOverlayPixelsWithInk(const llp::material::SceneSnapshot*,
    const llp::material::ContentPresentationEvidence*,int,int,std::uint8_t*,std::size_t);
extern "C" int LLP_MaterialRunAdaptiveInkCommitScenario(std::int64_t*,std::size_t);
extern "C" int LLP_MaterialRunActualLiveLuminanceProbe(std::int64_t*,std::size_t);
extern "C" int LLP_MaterialMappedLinearLuminanceForTest(int,std::int64_t*,std::size_t);
extern "C" int LLP_MaterialInkStatusForTest(std::int64_t*,std::size_t);
extern "C" int LLP_MaterialRenderAdaptiveCompositePixels(const llp::material::SceneSnapshot*,int,int,int,
    std::uint8_t*,std::size_t,llp::material::ContentPresentationEvidence*);
extern "C" int LLP_MaterialRenderSceneContentPixelsWithInk(const llp::material::SceneSnapshot*,
    const llp::material::ContentPresentationEvidence*,int,int,std::uint8_t*,std::size_t);
extern "C" int LLP_MaterialRenderBlurPixels(int,int,float,int,int,std::uint8_t*,std::size_t);
extern "C" int LLP_MaterialRenderAdaptiveCompositeAtLight(const llp::material::SceneSnapshot*,int,int,int,float,float,
    std::uint8_t*,std::size_t,llp::material::ContentPresentationEvidence*);
extern "C" int LLP_MaterialRenderFullCoolComposite(const llp::material::SceneSnapshot*,int,int,int,int,int,float,float,
    const llp::material::ContentPresentationEvidence*,std::uint8_t*,std::size_t,llp::material::ContentPresentationEvidence*,float*);
extern "C" int LLP_MaterialLocalInkJumpGuardForTest(float);
extern "C" int LLP_MaterialRunDesktopBitmapReuse(int dpi, int explicitLayer, std::int64_t* values, std::size_t count);

namespace
{
using llp::material::AdvanceLifecycle;
using llp::material::ComputeSearchSample;
using llp::material::MapWindowCrop;
using llp::material::PixelsToDip;
using llp::material::RasterizeIcon;
using llp::material::RendererDependenciesAvailable;
using llp::material::ResolveMaterialTone;

int passed = 0;

enum MaterialLifecycleValue : std::size_t
{
    SelectedAdapter,
    SelectedOutput,
    DuplicateCalls,
    AcquireCalls,
    MaximumWaitMilliseconds,
    ReleaseCalls,
    Redraws,
    Rebuilds,
    AcquiredFrames,
    LastFrameIdentity,
    FinalState,
    FinalPath,
    FinalFailure,
    FirstFrameMicroseconds,
    ReleaseBeforeReacquire,
    ReleaseBeforeRebuild,
    ReleaseBeforeHide,
    ReleaseBeforeFreeze,
    HiddenTimedWaits,
    HiddenAcquireCalls,
    AffinityExcluded,
    AffinityCleared,
    PartialCropRejected,
    SelectionOperationCalls,
    ReducedMotionObserved,
    StartCalls,
    PresentedFrames,
    FreezeComposeCalls,
    DiagnosticsDpi,
    DiagnosticsReducedMotion,
    DiagnosticsAdapterMatched,
    DiagnosticsOutputMatched,
    FrameP95Microseconds,
    FreezeSceneGeneration,
    FreezeCalls,
    FreezeStopOrder,
    FreezeClearOrder,
    FreezeComposeOrder,
    FreezeDesktopIdentity,
    StopCalls,
    EvidenceCandidateInitialResult,
    EvidenceCandidateRetryResult,
    EvidencePreparationActiveAfterInitial,
    EvidencePreparationActiveAfterRetry,
    EvidenceBaselineSnapshotCalls,
    MaterialLifecycleValueCount
};

enum LuminanceRotationValue : std::size_t
{
    LuminanceOutputLeft,
    LuminanceOutputTop,
    LuminanceSourceWidth,
    LuminanceSourceHeight,
    LuminanceUprightWidth,
    LuminanceUprightHeight,
    LuminanceGridTopLeft,
    LuminanceGridTopRight,
    LuminanceGridBottomLeft,
    LuminanceGridBottomRight,
    LuminanceRotationValueCount
};

enum RealRequiredResourceFailureValue : std::size_t
{
    RealFailureReason,
    RealFailureCommittedFrames,
    RealFailurePresentedFrames,
    RealFailureNamedOperationCalls,
    RealRequiredResourceFailureValueCount
};

static_assert(sizeof(std::int64_t) == 8, "The private fake ABI requires 64-bit values.");

enum MaterialCompositionValue : std::size_t
{
    CompositionTargetCount,
    CompositionRootCount,
    CompositionVisualCount,
    CompositionSurfaceCount,
    CompositionSurfaceClears,
    CompositionCommandCount,
    CompositionCommand0,
    CompositionCommand1,
    CompositionCommand2,
    CompositionCommand3,
    CompositionCommand4,
    CompositionCommand5,
    CompositionDesktopReferences,
    CompositionOverlayDesktopReferences,
    CompositionContentDesktopReferences,
    CompositionCropCount,
    CompositionRotationNormalizations,
    CompositionMaterialAtlasOffsetX,
    CompositionMaterialAtlasOffsetY,
    CompositionOverlayAtlasOffsetX,
    CompositionOverlayAtlasOffsetY,
    CompositionContentAtlasOffsetX,
    CompositionContentAtlasOffsetY,
    CompositionBlurPasses,
    CompositionTintPasses,
    CompositionSearchOpticalPasses,
    CompositionSearchOpticalSamples,
    CompositionSearchCenterDisplacementMilli,
    CompositionSearchEdgeMaximumDisplacementMilli,
    CompositionSearchSourceOutOfBounds,
    CompositionSearchVerticalBiasMilli,
    CompositionSearchEdgeCommandCount,
    CompositionSearchEdgeCommand0,
    CompositionSearchEdgeCommand23 = CompositionSearchEdgeCommand0 + 23,
    CompositionReducedMotionMaximumDisplacementMilli,
    CompositionClarityShapePasses,
    CompositionClarityCenterOpacityMilli,
    CompositionClarityEdgeOpacityMilli,
    CompositionLocalContrastGuards,
    CompositionDarkGuardOpacityMilli,
    CompositionLightGuardOpacityMilli,
    CompositionDegenerateGuardOpacityMilli,
    CompositionClampedGuardOpacityMilli,
    CompositionRimPasses,
    CompositionShadowPasses,
    CompositionLuminanceWidth,
    CompositionLuminanceHeight,
    CompositionStagingBufferCount,
    CompositionDoNotWaitMaps,
    CompositionMinimumReadbackIntervalMs,
    CompositionCopiedBgraIcons,
    CompositionHiconReferences,
    CompositionPresentedAfterDesktop,
    CompositionPresentedAfterTimeout,
    CompositionPresentedAfterUnchanged,
    CompositionPresentedAfterScene,
    CompositionPresentedAfterLifecycle,
    CompositionDesktopOnlySurfaceClears,
    CompositionDesktopOnlyCommandCount,
    CompositionDesktopOnlyCommand0,
    CompositionDesktopOnlyCommand3 = CompositionDesktopOnlyCommand0 + 3,
    MaterialCompositionValueCount
};

enum MaterialCompositionFailureValue : std::size_t
{
    CompositionFailureReason,
    CompositionFailureCommits,
    CompositionFailurePresented,
    MaterialCompositionFailureValueCount
};

struct ExpectedModernPixel
{
    int x;
    int y;
    std::array<std::uint8_t, 4> bgra;
};

constexpr std::array<ExpectedModernPixel, 2> expectedModernPixels = { {
    { 0, 0, { 64, 32, 16, 128 } },
    { 1, 0, { 24, 144, 80, 192 } }
} };

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void RequireNear(float actual, float expected, float tolerance, const char* message)
{
    Require(std::abs(actual - expected) <= tolerance, message);
}

void RequireByteNear(std::uint8_t actual, std::uint8_t expected, int tolerance, const char* message)
{
    if (std::abs(static_cast<int>(actual) - static_cast<int>(expected)) > tolerance)
    {
        throw std::runtime_error(std::string(message) + " actual=" + std::to_string(actual)
            + " expected=" + std::to_string(expected));
    }
}

std::uint8_t ExpectedDrawIconChannel(std::uint8_t premultipliedChannel, std::uint8_t alpha)
{
    return static_cast<std::uint8_t>(
        (static_cast<unsigned int>(premultipliedChannel) * alpha + 127u) / 255u);
}

void Pass(const char* name)
{
    ++passed;
    std::cout << "PASS " << name << "\n";
}

HICON CreateOwnedTestIcon()
{
    constexpr int size = 16;
    BITMAPINFO bitmapInfo = {};
    bitmapInfo.bmiHeader.biSize = sizeof(bitmapInfo.bmiHeader);
    bitmapInfo.bmiHeader.biWidth = size;
    bitmapInfo.bmiHeader.biHeight = -size;
    bitmapInfo.bmiHeader.biPlanes = 1;
    bitmapInfo.bmiHeader.biBitCount = 32;
    bitmapInfo.bmiHeader.biCompression = BI_RGB;

    void* rawBits = nullptr;
    HBITMAP colorBitmap = CreateDIBSection(nullptr, &bitmapInfo, DIB_RGB_COLORS, &rawBits, nullptr, 0);
    Require(colorBitmap != nullptr && rawBits != nullptr, "Could not create the owned test icon color bitmap.");
    auto* pixels = static_cast<std::uint8_t*>(rawBits);
    for (int index = 0; index < size * size; ++index)
    {
        pixels[index * 4 + 0] = 24;
        pixels[index * 4 + 1] = 48;
        pixels[index * 4 + 2] = 12;
        pixels[index * 4 + 3] = 96;
    }
    for (const auto& expected : expectedModernPixels)
    {
        const auto offset = (expected.y * size + expected.x) * 4;
        for (std::size_t channel = 0; channel < expected.bgra.size(); ++channel)
        {
            pixels[offset + channel] = expected.bgra[channel];
        }
    }

    std::vector<std::uint8_t> maskBits(static_cast<std::size_t>(size * size) / 8, 0);
    HBITMAP maskBitmap = CreateBitmap(size, size, 1, 1, maskBits.data());
    if (!maskBitmap)
    {
        DeleteObject(colorBitmap);
        throw std::runtime_error("Could not create the owned test icon mask bitmap.");
    }

    ICONINFO iconInfo = {};
    iconInfo.fIcon = TRUE;
    iconInfo.hbmColor = colorBitmap;
    iconInfo.hbmMask = maskBitmap;
    HICON icon = CreateIconIndirect(&iconInfo);
    DeleteObject(maskBitmap);
    DeleteObject(colorBitmap);
    Require(icon != nullptr, "Could not create the owned test HICON.");
    return icon;
}

HICON CreateOwnedLegacyMaskIcon()
{
    constexpr int size = 16;
    constexpr std::size_t bytesPerMaskRow = 2;
    std::vector<std::uint8_t> andBits(bytesPerMaskRow * size, 0);
    std::vector<std::uint8_t> xorBits(bytesPerMaskRow * size, 0);
    andBits[0] = 0x40; // x=1 is transparent; x=0 remains opaque black.
    HICON icon = CreateIcon(
        GetModuleHandleW(nullptr), size, size, 1, 1, andBits.data(), xorBits.data());
    Require(icon != nullptr, "Could not create the owned legacy AND/XOR test HICON.");
    return icon;
}

void TestWindowCropUsesOutputRelativePhysicalCoordinates()
{
    Require(MapWindowCrop({ 100, 200, 1100, 900 }, { 260, 320, 1240, 1040 }, llp::material::OutputRotation::Identity)
                == llp::material::PixelRect{ 160, 120, 1000, 700 },
        "Identity crop was not clamped and output-relative.");
    Require(MapWindowCrop({ 0, 0, 1080, 1920 }, { 140, 420, 860, 1400 }, llp::material::OutputRotation::Rotate90)
                == llp::material::PixelRect{ 420, 220, 1400, 940 },
        "Rotated crop mapping changed the physical viewport.");
    Require(MapWindowCrop({ 100, 200, 1100, 900 }, { 260, 320, 900, 760 }, llp::material::OutputRotation::Rotate180)
                == llp::material::PixelRect{ 200, 140, 840, 580 },
        "Rotate180 did not preserve the physical viewport.");
    Require(MapWindowCrop({ 100, 200, 1100, 900 }, { 260, 320, 900, 760 }, llp::material::OutputRotation::Rotate270)
                == llp::material::PixelRect{ 140, 160, 580, 800 },
        "Rotate270 did not preserve the physical viewport.");
    Require(MapWindowCrop({ 100, 200, 1100, 900 }, { -500, -400, 50, 100 }, llp::material::OutputRotation::Identity)
                == llp::material::PixelRect{},
        "Disjoint window produced a non-empty crop.");
    Require(MapWindowCrop({ -1920, -100, 0, 980 }, { -1800, 0, -1200, 600 }, llp::material::OutputRotation::Identity)
                == llp::material::PixelRect{ 120, 100, 720, 700 },
        "Negative desktop origin changed output-relative coordinates.");
    Require(MapWindowCrop({ -100, -100, 900, 600 }, { -200, -200, 200, 200 }, llp::material::OutputRotation::Rotate90)
                == llp::material::PixelRect{ 0, 700, 300, 1000 },
        "Rotate90 did not preserve a left/top partial intersection.");
    Require(MapWindowCrop({ -100, -100, 900, 600 }, { -200, -200, 200, 200 }, llp::material::OutputRotation::Rotate270)
                == llp::material::PixelRect{ 400, 0, 700, 300 },
        "Rotate270 did not preserve a left/top partial intersection.");
    Require(MapWindowCrop({ 0, 0, 0, 1080 }, { 0, 0, 100, 100 }, llp::material::OutputRotation::Identity)
                == llp::material::PixelRect{},
        "Degenerate output produced a crop.");
    Require(MapWindowCrop({ 0, 0, 1920, 1080 }, { 100, 100, 100, 200 }, llp::material::OutputRotation::Identity)
                == llp::material::PixelRect{},
        "Degenerate window produced a crop.");
    Pass("MaterialRenderer_CropClampsAndMapsEveryRotation");
}

void TestLuminanceGridUsesTheUprightMaterialRotation()
{
    constexpr std::array<std::array<std::int64_t, 4>, 4> expectedGridQuadrants = { {
        { 1, 2, 3, 4 },
        { 3, 1, 4, 2 },
        { 4, 3, 2, 1 },
        { 2, 4, 1, 3 }
    } };
    for (std::size_t rotation = 0; rotation < expectedGridQuadrants.size(); ++rotation)
    {
        std::array<std::int64_t, LuminanceRotationValueCount> values = {};
        Require(LLP_MaterialRunLuminanceRotationScenario(
                    static_cast<int>(rotation), values.data(), values.size()) == 0,
            "The production luminance rotation operation rejected a valid rotation.");
        Require(values[LuminanceOutputLeft] == -1920
                && values[LuminanceOutputTop] == -100,
            "The luminance rotation scenario discarded the negative desktop origin.");
        const bool quarterTurn = rotation == 1 || rotation == 3;
        Require(values[LuminanceSourceWidth] == (quarterTurn ? 720 : 980)
                && values[LuminanceSourceHeight] == (quarterTurn ? 980 : 720)
                && values[LuminanceUprightWidth] == 980
                && values[LuminanceUprightHeight] == 720,
            "Source and upright window dimensions did not follow the output rotation.");
        std::cout << "METRIC MaterialLuminanceRotation rotation=" << rotation
                  << " quadrants=" << values[LuminanceGridTopLeft] << ','
                  << values[LuminanceGridTopRight] << ','
                  << values[LuminanceGridBottomLeft] << ','
                  << values[LuminanceGridBottomRight] << "\n";
        for (std::size_t quadrant = 0; quadrant < 4; ++quadrant)
        {
            Require(values[LuminanceGridTopLeft + quadrant]
                    == expectedGridQuadrants[rotation][quadrant],
                "A quadrant-coded desktop source reached the wrong upright luminance grid quadrant.");
        }
    }
    Pass("MaterialRenderer_LuminanceGridMatchesUprightMaterialRotation");
}

void TestPixelAndSearchCoordinatesStayInDipSpace()
{
    const float infinity = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float largest = std::numeric_limits<float>::max();

    RequireNear(PixelsToDip(96.0f, 96), 96.0f, 0.001f, "96 DPI conversion changed DIP identity.");
    RequireNear(PixelsToDip(144.0f, 144), 96.0f, 0.001f, "Pixel-to-DIP conversion ignored monitor DPI.");
    RequireNear(PixelsToDip(192.0f, 192), 96.0f, 0.001f, "192 DPI conversion ignored monitor DPI.");
    RequireNear(PixelsToDip(48.0f, 0), 48.0f, 0.001f, "Invalid DPI did not use the 96 DPI baseline.");
    RequireNear(PixelsToDip(48.0f, -192), 48.0f, 0.001f, "Negative DPI did not use the 96 DPI baseline.");
    Require(PixelsToDip(nan, 96) == 0.0f, "Non-finite pixels did not return zero.");
    Require(PixelsToDip(infinity, 96) == 0.0f, "Infinite pixels did not return zero.");
    Require(std::isfinite(PixelsToDip(largest, 1)), "Finite pixel conversion overflowed to infinity.");

    for (const int dpi : { 96, 144, 192 })
    {
        const auto center = ComputeSearchSample({ 0.0f, 0.0f, 300.0f, 50.0f }, 150.0f, 25.0f, dpi, false);
        RequireNear(center.sourceXDip, 150.0f, 0.5f, "Search center exceeded 0.5 DIP.");
        RequireNear(center.sourceYDip, 25.0f, 0.5f, "Search center gained vertical bias.");
        RequireNear(center.displacementDip, 0.0f, 0.001f, "Search center gained displacement.");

        const auto edge = ComputeSearchSample({ 0.0f, 0.0f, 300.0f, 50.0f }, 1.0f, 1.0f, dpi, false);
        Require(edge.displacementDip > 1.0f && edge.displacementDip <= 1.5f,
            "Search edge response was absent or exceeded 1.5 DIP.");
        Require(edge.sourceXDip > 1.0f && edge.sourceYDip > 1.0f,
            "Search edge sample did not move inward.");
        Require(edge.sourceXDip >= 0.0f && edge.sourceXDip <= 300.0f
                && edge.sourceYDip >= 0.0f && edge.sourceYDip <= 50.0f,
            "Search sample escaped its control.");
    }

    const auto outside = ComputeSearchSample({ 10.0f, 20.0f, 310.0f, 70.0f }, -50.0f, 200.0f, 144, false);
    Require(outside.sourceXDip >= 10.0f && outside.sourceXDip <= 310.0f
            && outside.sourceYDip >= 20.0f && outside.sourceYDip <= 70.0f,
        "Out-of-range destination escaped the search bounds.");
    Require(outside.displacementDip <= 1.5f, "Clamped search destination exceeded the displacement cap.");

    const auto reduced = ComputeSearchSample({ 10.0f, 20.0f, 310.0f, 70.0f }, 11.0f, 21.0f, 192, true);
    RequireNear(reduced.sourceXDip, 11.0f, 0.001f, "Reduced motion displaced the horizontal search sample.");
    RequireNear(reduced.sourceYDip, 21.0f, 0.001f, "Reduced motion displaced the vertical search sample.");
    RequireNear(reduced.displacementDip, 0.0f, 0.001f, "Reduced motion reported displacement.");

    const auto invalidBounds = ComputeSearchSample({ nan, 0.0f, 300.0f, 50.0f }, 10.0f, 10.0f, 96, false);
    Require(invalidBounds.sourceXDip == 0.0f && invalidBounds.sourceYDip == 0.0f
            && invalidBounds.displacementDip == 0.0f,
        "Non-finite search bounds did not return the deterministic zero sample.");
    const auto infiniteBounds = ComputeSearchSample({ 0.0f, 0.0f, infinity, 50.0f }, 10.0f, 10.0f, 96, false);
    Require(infiniteBounds.sourceXDip == 0.0f && infiniteBounds.sourceYDip == 0.0f
            && infiniteBounds.displacementDip == 0.0f,
        "Infinite search bounds did not return the deterministic zero sample.");
    const auto reversedBounds = ComputeSearchSample({ 300.0f, 0.0f, 0.0f, 50.0f }, 10.0f, 10.0f, 96, false);
    Require(reversedBounds.sourceXDip == 0.0f && reversedBounds.sourceYDip == 0.0f
            && reversedBounds.displacementDip == 0.0f,
        "Reversed search bounds did not return the deterministic zero sample.");
    const auto degenerateBounds = ComputeSearchSample({ 0.0f, 20.0f, 300.0f, 20.0f }, 10.0f, 20.0f, 96, false);
    Require(degenerateBounds.sourceXDip == 0.0f && degenerateBounds.sourceYDip == 0.0f
            && degenerateBounds.displacementDip == 0.0f,
        "Degenerate search bounds did not return the deterministic zero sample.");

    const auto invalidDestination = ComputeSearchSample(
        { 10.0f, 20.0f, 310.0f, 70.0f }, nan, infinity, 144, false);
    Require(std::isfinite(invalidDestination.sourceXDip) && std::isfinite(invalidDestination.sourceYDip)
            && std::isfinite(invalidDestination.displacementDip),
        "Non-finite destination produced a non-finite search sample.");
    Require(invalidDestination.sourceXDip >= 10.0f && invalidDestination.sourceXDip <= 310.0f
            && invalidDestination.sourceYDip >= 20.0f && invalidDestination.sourceYDip <= 70.0f,
        "Normalized destination escaped valid search bounds.");

    const auto hugeBounds = ComputeSearchSample(
        { largest * 0.5f, largest * 0.5f, largest, largest }, nan, nan, 96, false);
    Require(std::isfinite(hugeBounds.sourceXDip) && std::isfinite(hugeBounds.sourceYDip)
            && std::isfinite(hugeBounds.displacementDip),
        "Large finite search bounds overflowed the sample.");
    Pass("MaterialRenderer_SearchSamplingIsBoundedAcrossDpi");
}

void TestMaterialToneKeepsPolicyContrastAndBoundedCoolTint()
{
    const float infinity = std::numeric_limits<float>::infinity();
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const auto lightTone = ResolveMaterialTone(0.92f, false);
    const auto darkTone = ResolveMaterialTone(0.05f, true);
    Require(llp::adaptive::ContrastRatio(lightTone.text, lightTone.guardedSurface) >= 4.5,
        "Light material text contrast fell below 4.5:1.");
    Require(llp::adaptive::ContrastRatio(lightTone.focus, lightTone.guardedSurface) >= 3.0,
        "Light material focus contrast fell below 3:1.");
    Require(llp::adaptive::ContrastRatio(darkTone.text, darkTone.guardedSurface) >= 4.5,
        "Dark material text contrast fell below 4.5:1.");
    Require(llp::adaptive::ContrastRatio(darkTone.focus, darkTone.guardedSurface) >= 3.0,
        "Dark material focus contrast fell below 3:1.");
    for (const auto& tone : { ResolveMaterialTone(-1.0f, false), ResolveMaterialTone(2.0f, true) })
    {
        Require(tone.tint.red <= tone.tint.green && tone.tint.green <= tone.tint.blue,
            "Material tint was not restrained cool white-blue.");
        Require(tone.tintOpacity >= 0.08f && tone.tintOpacity <= 0.18f,
            "Material tint opacity escaped its bounded range.");
        Require(tone.blurRadiusDip >= 16.0f && tone.blurRadiusDip <= 24.0f,
            "Material blur radius escaped its bounded range.");
    }

    for (const bool darkMode : { false, true })
    {
        for (const float luminance : { 0.0f, 0.05f, 0.1f, 0.25f, 0.5f, 0.75f, 0.92f, 1.0f })
        {
            const auto tone = ResolveMaterialTone(luminance, darkMode);
            Require(llp::adaptive::ContrastRatio(tone.text, tone.guardedSurface) >= 4.5,
                "Dense luminance text color was not finally verified at 4.5:1.");
            Require(llp::adaptive::ContrastRatio(tone.focus, tone.guardedSurface) >= 3.0,
                "Dense luminance focus color was not finally verified at 3:1.");
            Require(std::isfinite(tone.tintOpacity) && std::isfinite(tone.blurRadiusDip),
                "Finite luminance produced non-finite material values.");
        }

        const auto neutral = ResolveMaterialTone(0.5f, darkMode);
        for (const float luminance : { nan, infinity, -infinity })
        {
            const auto tone = ResolveMaterialTone(luminance, darkMode);
            RequireNear(tone.tintOpacity, neutral.tintOpacity, 0.001f,
                "Non-finite luminance did not use neutral tint strength.");
            RequireNear(tone.blurRadiusDip, neutral.blurRadiusDip, 0.001f,
                "Non-finite luminance did not use neutral blur strength.");
            Require(llp::adaptive::ContrastRatio(tone.text, tone.guardedSurface) >= 4.5,
                "Non-finite luminance text color was not finally verified.");
            Require(llp::adaptive::ContrastRatio(tone.focus, tone.guardedSurface) >= 3.0,
                "Non-finite luminance focus color was not finally verified.");
        }
    }
    Pass("MaterialRenderer_ToneUsesAdaptiveContrastAndBoundedTint");
}

void TestLifecycleStartsFallsBackAndConsumesOneRebuild()
{
    auto transition = AdvanceLifecycle(llp::material::LifecycleState::Hidden,
        llp::material::LifecycleEvent::ShowRequested, false);
    Require(transition.next == llp::material::LifecycleState::Starting, "Show did not enter Starting.");
    transition = AdvanceLifecycle(transition.next, llp::material::LifecycleEvent::FirstFrameTimedOut, false);
    Require(transition.next == llp::material::LifecycleState::Fallback, "32 ms timeout did not select fallback.");

    transition = AdvanceLifecycle(llp::material::LifecycleState::Live,
        llp::material::LifecycleEvent::AccessLost, false);
    Require(transition.next == llp::material::LifecycleState::Rebuilding && transition.consumeRebuild,
        "First access loss did not consume the one rebuild.");
    transition = AdvanceLifecycle(llp::material::LifecycleState::Rebuilding,
        llp::material::LifecycleEvent::InitializationFailed, true);
    Require(transition.next == llp::material::LifecycleState::Fallback && !transition.consumeRebuild,
        "Failed rebuild did not remain in fallback.");

    transition = AdvanceLifecycle(llp::material::LifecycleState::Live,
        llp::material::LifecycleEvent::DeviceRemoved, true);
    Require(transition.next == llp::material::LifecycleState::Fallback && !transition.consumeRebuild,
        "A second device loss attempted another rebuild.");
    Pass("MaterialRenderer_LifecycleAllowsOneBoundedRebuild");
}

void TestLifecycleHandlesReadyFreezeAndHideEvents()
{
    auto transition = AdvanceLifecycle(llp::material::LifecycleState::Starting,
        llp::material::LifecycleEvent::FirstFrameReady, false);
    Require(transition.next == llp::material::LifecycleState::Live, "First frame did not enter Live.");
    transition = AdvanceLifecycle(transition.next, llp::material::LifecycleEvent::FreezeEvidence, false);
    Require(transition.next == llp::material::LifecycleState::FrozenEvidence,
        "Evidence freeze did not retain the rendered scene.");
    transition = AdvanceLifecycle(transition.next, llp::material::LifecycleEvent::HideRequested, false);
    Require(transition.next == llp::material::LifecycleState::Stopping, "Hide did not enter Stopping.");
    transition = AdvanceLifecycle(transition.next, llp::material::LifecycleEvent::Hidden, false);
    Require(transition.next == llp::material::LifecycleState::Hidden, "Hidden event did not finish stopping.");
    transition = AdvanceLifecycle(llp::material::LifecycleState::Rebuilding,
        llp::material::LifecycleEvent::RebuildSucceeded, true);
    Require(transition.next == llp::material::LifecycleState::Live && !transition.consumeRebuild,
        "Successful rebuild did not return to Live.");
    Pass("MaterialRenderer_LifecycleHandlesReadyFreezeAndHide");
}

void TestSceneSnapshotsOwnCopiedPremultipliedIconBytes()
{
    HICON sourceIcon = CreateOwnedTestIcon();
    Require(RasterizeIcon(nullptr, 16) == nullptr, "RasterizeIcon accepted a null HICON.");
    Require(RasterizeIcon(sourceIcon, 0) == nullptr, "RasterizeIcon accepted a zero target size.");
    Require(RasterizeIcon(sourceIcon, -1) == nullptr, "RasterizeIcon accepted a negative target size.");
    Require(RasterizeIcon(sourceIcon, std::numeric_limits<int>::max()) == nullptr,
        "RasterizeIcon did not reject stride arithmetic overflow.");
    auto icon = RasterizeIcon(sourceIcon, 16);
    Require(icon != nullptr, "RasterizeIcon rejected a valid owned HICON.");
    Require(icon->width == 16 && icon->height == 16, "Rasterized icon dimensions changed.");
    Require(icon->stride >= icon->width * 4, "Rasterized icon stride was too small.");
    Require(icon->premultipliedBgra.size()
            == static_cast<std::size_t>(icon->stride) * static_cast<std::size_t>(icon->height),
        "Rasterized icon byte count did not match stride times height.");
    Require(!icon->premultipliedBgra.empty(), "Rasterized icon did not own BGRA bytes.");
    bool foundModernPartialAlpha = false;
    for (std::size_t offset = 0; offset + 3 < icon->premultipliedBgra.size(); offset += 4)
    {
        const auto alpha = icon->premultipliedBgra[offset + 3];
        foundModernPartialAlpha = foundModernPartialAlpha || (alpha > 0 && alpha < 255);
        if (alpha != 0)
        {
            Require(icon->premultipliedBgra[offset + 0] <= alpha
                    && icon->premultipliedBgra[offset + 1] <= alpha
                    && icon->premultipliedBgra[offset + 2] <= alpha,
                "Rasterized icon contained non-premultiplied color channels.");
        }
    }
    Require(foundModernPartialAlpha, "Modern 32-bit icon lost its partial alpha coverage.");
    for (const auto& expected : expectedModernPixels)
    {
        const auto offset = static_cast<std::size_t>(expected.y) * static_cast<std::size_t>(icon->stride)
            + static_cast<std::size_t>(expected.x) * 4;
        // CreateIconIndirect plus DrawIconEx applies one per-pixel blend with byte rounding.
        // RasterizeIcon must preserve that black-background result without applying it again.
        RequireByteNear(icon->premultipliedBgra[offset + 0],
            ExpectedDrawIconChannel(expected.bgra[0], expected.bgra[3]), 1,
            "Modern icon blue channel changed beyond DrawIconEx blending or was premultiplied again.");
        RequireByteNear(icon->premultipliedBgra[offset + 1],
            ExpectedDrawIconChannel(expected.bgra[1], expected.bgra[3]), 1,
            "Modern icon green channel changed beyond DrawIconEx blending or was premultiplied again.");
        RequireByteNear(icon->premultipliedBgra[offset + 2],
            ExpectedDrawIconChannel(expected.bgra[2], expected.bgra[3]), 1,
            "Modern icon red channel changed beyond DrawIconEx blending or was premultiplied again.");
        RequireByteNear(icon->premultipliedBgra[offset + 3], expected.bgra[3], 1,
            "Modern icon alpha changed during DrawIconEx coverage recovery.");
    }

    const auto expectedBytes = icon->premultipliedBgra;
    auto firstScene = std::make_shared<llp::material::SceneSnapshot>();
    firstScene->generation = 1;
    firstScene->items.push_back({ { 1, 2, 17, 18 }, L"First", L"Producer", icon, true, false });
    auto newestScene = std::make_shared<llp::material::SceneSnapshot>();
    newestScene->generation = 2;
    newestScene->items.push_back({ { 3, 4, 19, 20 }, L"Newest", L"Owned", icon, false, true });

    llp::material::LatestSceneSlot slot;
    slot.Submit(firstScene);
    icon.reset();
    Require(DestroyIcon(sourceIcon) != FALSE,
        "Caller could not destroy the modern input HICON after RasterizeIcon returned.");
    sourceIcon = nullptr;
    slot.Submit(newestScene);
    firstScene.reset();
    newestScene.reset();

    const auto taken = slot.Take();
    Require(taken != nullptr && taken->generation == 2, "Replacing an unrendered scene lost the newest scene.");
    Require(taken->items.size() == 1 && taken->items[0].icon != nullptr,
        "Newest immutable scene did not retain its shared icon raster.");
    Require(taken->items[0].icon->premultipliedBgra == expectedBytes,
        "Icon bytes changed after producer references and input HICON were released.");
    Pass("MaterialRenderer_SceneOwnsCopiedPremultipliedIconBytes");
}

void TestLegacyMaskIconDistinguishesOpaqueBlackFromTransparency()
{
    HICON sourceIcon = CreateOwnedLegacyMaskIcon();
    const auto icon = RasterizeIcon(sourceIcon, 16);
    Require(DestroyIcon(sourceIcon) != FALSE,
        "Caller could not destroy the legacy input HICON after RasterizeIcon returned.");
    Require(icon != nullptr, "RasterizeIcon rejected a valid legacy AND/XOR HICON.");
    Require(icon->stride >= icon->width * 4, "Legacy icon stride was too small.");

    const auto pixelOffset = [icon](int x, int y) {
        return static_cast<std::size_t>(y) * static_cast<std::size_t>(icon->stride)
            + static_cast<std::size_t>(x) * 4;
    };
    const auto opaqueBlack = pixelOffset(0, 0);
    Require(icon->premultipliedBgra[opaqueBlack + 0] == 0
            && icon->premultipliedBgra[opaqueBlack + 1] == 0
            && icon->premultipliedBgra[opaqueBlack + 2] == 0
            && icon->premultipliedBgra[opaqueBlack + 3] == 255,
        "Legacy opaque black pixel lost full alpha coverage.");
    const auto transparent = pixelOffset(1, 0);
    Require(icon->premultipliedBgra[transparent + 3] == 0,
        "Legacy transparent mask pixel gained alpha coverage.");
    Pass("MaterialRenderer_LegacyMaskSeparatesOpaqueBlackAndTransparentPixels");
}

void TestLatestSceneSlotReturnsOnlyNewestCompleteGeneration()
{
    llp::material::LatestSceneSlot slot;
    std::thread producer([&slot]() {
        for (std::uint64_t generation = 1; generation <= 3; ++generation)
        {
            auto scene = std::make_shared<llp::material::SceneSnapshot>();
            scene->generation = generation;
            scene->search.displayText = L"generation-" + std::to_wstring(generation);
            scene->items.push_back({ { static_cast<int>(generation), 0,
                                          static_cast<int>(generation + 10), 10 },
                scene->search.displayText, L"complete", nullptr, generation == 3, false });
            slot.Submit(std::move(scene));
        }
    });
    producer.join();

    const auto newest = slot.Take();
    Require(newest != nullptr && newest->generation == 3, "Latest scene slot did not replace generations 1 and 2.");
    Require(newest->search.displayText == L"generation-3"
            && newest->items.size() == 1 && newest->items[0].focused,
        "Latest scene slot returned torn scene ownership.");
    Require(slot.Take() == nullptr, "Taking a scene did not atomically clear the slot.");

    auto pending = std::make_shared<llp::material::SceneSnapshot>();
    pending->generation = 4;
    slot.Submit(std::move(pending));
    slot.Submit(nullptr);
    Require(slot.Take() == nullptr, "Submitting null did not deterministically clear the pending scene.");
    Pass("MaterialRenderer_LatestSceneSlotKeepsOnlyNewestCompleteGeneration");
}

void TestWorkerCommandsSurviveRetirementAndCleanupFence()
{
    // A solid lifecycle uses the real worker/COM apartment without a GPU or HWND.
    for (int command = 0; command < 3; ++command)
    {
        llp::material::MaterialRenderer renderer;
        llp::material::ShowRequest initial;
        initial.policy.solidSurface = true;
        initial.activation = 41;
        initial.window = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(1));
        initial.statusMessage = WM_APP + 1;
        renderer.Show(initial);
        Require(renderer.WaitUntilLiveOrFallbackForTest(2000), "Solid worker did not start.");
        renderer.ArmWorkerBarrierForTest(0); // Caller restart/queue boundary.
        renderer.ArmWorkerBarrierForTest(1); // Hidden, before worker retire decision.
        renderer.Hide();
        const bool hiddenHeld = renderer.WaitWorkerBarrierForTest(1, 2000);
        if (!hiddenHeld) renderer.ReleaseWorkerBarrierForTest(1);
        Require(hiddenHeld, "Worker did not reach the deterministic retirement boundary.");
        auto next = initial;
        next.activation = 42;
        next.dpi = 144;
        std::thread caller([&]() {
            if (command == 0) renderer.Show(next);
            else if (command == 1) renderer.Rebuild(next);
            else renderer.RequestStatusForDevelopment();
        });
        const bool callerHeld = renderer.WaitWorkerBarrierForTest(0, 2000);
        renderer.ReleaseWorkerBarrierForTest(1);
        const bool decisionReached = renderer.WaitWorkerBarrierForTest(3, 2000);
        renderer.ReleaseWorkerBarrierForTest(0);
        caller.join();
        bool consumed = false;
        if (command == 2) consumed = renderer.WaitWorkerBarrierForTest(4, 2000);
        else consumed = renderer.WaitUntilLiveOrFallbackForTest(2000)
            && renderer.SnapshotDiagnostics().dpi == 144;
        std::cout << "METRIC MaterialWorkerRetirement command=" << command
                  << " callerHeld=" << callerHeld << " decisionReached=" << decisionReached
                  << " consumed=" << consumed << "\n";
        Require(callerHeld && decisionReached && consumed,
            "A real worker command was stranded between restart inspection and retirement.");
        renderer.Hide();
        Require(renderer.WaitUntilHiddenForTest(2000), "Retirement command control did not hide.");
    }
    Pass("MaterialRenderer_ShowRebuildAndStatusSurviveDeterministicRetirement");
}

void TestLatestHideCancelsShowQueuedDuringApartmentCleanup()
{
    llp::material::MaterialRenderer renderer;
    llp::material::ShowRequest first;
    first.policy.solidSurface = true;
    first.activation = 61;
    renderer.Show(first);
    Require(renderer.WaitUntilLiveOrFallbackForTest(2000), "Latest-hide control did not start.");
    renderer.ArmWorkerBarrierForTest(2);
    renderer.Hide();
    const bool apartmentHeld = renderer.WaitWorkerBarrierForTest(2, 2000);
    if (!apartmentHeld) renderer.ReleaseWorkerBarrierForTest(2);
    Require(apartmentHeld, "Latest-hide control did not hold the old apartment cleanup.");
    renderer.ArmWorkerBarrierForTest(0);
    auto next = first;
    next.activation = 62;
    next.dpi = 192;
    std::thread caller([&]() { renderer.Show(next); });
    const bool showQueued = renderer.WaitWorkerBarrierForTest(0, 2000);
    // The only overlapping main-thread command is Hide, which never joins.
    // Release both barriers and join the sole restart caller before assertions.
    renderer.Hide();
    renderer.ReleaseWorkerBarrierForTest(2);
    renderer.ReleaseWorkerBarrierForTest(0);
    caller.join();
    const bool completed = renderer.WaitUntilWorkerCleanupForTest(2000);
    const auto hidden = renderer.SnapshotDiagnostics();
    std::cout << "METRIC MaterialWorkerLatestHide showQueued=" << showQueued
              << " completed=" << completed
              << " hidden=" << (hidden.state == llp::material::LifecycleState::Hidden)
              << " dpi=" << hidden.dpi << " cleanupActivation=" << hidden.workerCleanupActivation << "\n";
    Require(showQueued && completed && hidden.state == llp::material::LifecycleState::Hidden
            && hidden.workerCleanupActivation == 62 && hidden.dpi == 96,
        "Latest Hide failed to cancel Show already queued while the previous apartment retired.");
    Pass("MaterialRenderer_LatestHideCancelsShowQueuedDuringApartmentCleanup");
}

void TestWorkerCleanupIsPublishedOnlyAfterApartmentReturns()
{
    llp::material::MaterialRenderer renderer;
    llp::material::ShowRequest request;
    request.policy.solidSurface = true;
    request.activation = 51;
    renderer.Show(request);
    Require(renderer.WaitUntilLiveOrFallbackForTest(2000), "Cleanup control worker did not start.");
    renderer.ArmWorkerBarrierForTest(2); // Released backend, apartment still alive.
    renderer.Hide();
    const bool apartmentHeld = renderer.WaitWorkerBarrierForTest(2, 2000);
    const auto before = renderer.SnapshotDiagnostics();
    renderer.ReleaseWorkerBarrierForTest(2);
    const bool completed = renderer.WaitUntilWorkerCleanupForTest(2000);
    const auto after = renderer.SnapshotDiagnostics();
    std::cout << "METRIC MaterialWorkerCleanup apartmentHeld=" << apartmentHeld
              << " hiddenBefore=" << (before.state == llp::material::LifecycleState::Hidden)
              << " completeBefore=" << before.workerCleanupComplete
              << " completeAfter=" << after.workerCleanupComplete
              << " activation=" << after.workerCleanupActivation << "\n";
    Require(apartmentHeld && before.state == llp::material::LifecycleState::Hidden
            && !before.workerCleanupComplete,
        "Hidden falsely acknowledged an apartment which had not returned.");
    Require(completed && after.workerCleanupComplete && after.workerCleanupActivation == 51,
        "No activation-bound completion was published after actual worker apartment cleanup.");
    Require(llp::material::CanFinalizeHiddenWorkerCleanup(after, 51, false, false),
        "The current hidden completed activation cannot run its one pending final trim.");
    Require(!llp::material::CanFinalizeHiddenWorkerCleanup(after, 51, false, true),
        "A hidden HWND in reopen prewarm was allowed to trim its new resources.");
    Require(!llp::material::CanFinalizeHiddenWorkerCleanup(after, 52, false, false),
        "An old worker completion was allowed to trim a newer activation.");
    Require(!llp::material::CanFinalizeHiddenWorkerCleanup(after, 51, true, false)
            && !llp::material::CanFinalizeHiddenWorkerCleanup(before, 51, false, false),
        "A visible or not-yet-cleaned worker was allowed to finalize hidden resources.");
    request.activation = 52;
    renderer.Show(request);
    Require(renderer.WaitUntilLiveOrFallbackForTest(2000)
            && !renderer.SnapshotDiagnostics().workerCleanupComplete,
        "Reopened worker retained the previous hidden completion authority.");
    renderer.Hide();
    Require(renderer.WaitUntilHiddenForTest(2000), "Cleanup control did not hide after reopen.");
    Pass("MaterialRenderer_WorkerCleanupCompletionIsAfterApartmentAndInvalidatedByShow");
}

void TestRendererThreadBootstrapsGpuDependenciesAndReturnsHidden()
{
    std::uint32_t featureLevel = 0;
    llp::material::FailureReason probeFailure = llp::material::FailureReason::ForcedForTest;
    Require(RendererDependenciesAvailable(&featureLevel, &probeFailure),
        "D3D11, DXGI, Direct2D, or DirectComposition dependency probe failed.");
    Require(probeFailure == llp::material::FailureReason::None,
        "Successful renderer dependency probe retained a failure reason.");
    Require(featureLevel != 0, "Renderer dependency probe did not record the selected D3D feature level.");

    llp::material::MaterialRenderer renderer;
    const auto initial = renderer.SnapshotDiagnostics();
    Require(initial.state == llp::material::LifecycleState::Hidden,
        "Renderer thread did not begin in the hidden state.");
    Require(initial.path == llp::material::RenderPath::Fallback,
        "Hidden renderer did not retain the safe fallback path.");
    Require(initial.failure == llp::material::FailureReason::None,
        "Hidden renderer began with a failure reason.");

    HWND probeWindow = CreateWindowExW(
        WS_EX_TOOLWINDOW, L"STATIC", L"LightLaunchpad material dependency probe",
        WS_POPUP, 40, 40, 320, 180, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
    Require(probeWindow != nullptr, "Could not create the renderer dependency probe window.");
    RECT probeRect = {};
    Require(GetWindowRect(probeWindow, &probeRect) != FALSE,
        "Could not read the renderer dependency probe window rectangle.");
    llp::material::ShowRequest showRequest;
    showRequest.window = probeWindow;
    showRequest.monitor = MonitorFromWindow(probeWindow, MONITOR_DEFAULTTONEAREST);
    showRequest.windowDesktop = { probeRect.left, probeRect.top, probeRect.right, probeRect.bottom };
    renderer.Show(showRequest);
    const auto startDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(2);
    llp::material::Diagnostics started;
    do
    {
        started = renderer.SnapshotDiagnostics();
        if (started.path == llp::material::RenderPath::HighFidelity
            || (started.state == llp::material::LifecycleState::Fallback
                && started.failure != llp::material::FailureReason::None))
        {
            break;
        }
        std::this_thread::yield();
    } while (std::chrono::steady_clock::now() < startDeadline);
    Require((started.path == llp::material::RenderPath::HighFidelity
                && started.failure == llp::material::FailureReason::None)
            || (started.state == llp::material::LifecycleState::Fallback
                && started.failure != llp::material::FailureReason::None),
        "Renderer did not publish either a live-capable path or a stable machine-specific fallback.");

    renderer.Hide();
    Require(renderer.WaitUntilHiddenForTest(2000),
        "Renderer thread did not acknowledge hide without a periodic wake loop.");
    Require(renderer.SnapshotDiagnostics().state == llp::material::LifecycleState::Hidden,
        "Renderer diagnostics did not return to Hidden after hide acknowledgement.");
    DestroyWindow(probeWindow);
    std::cout << "INFO MaterialRenderer featureLevel=0x" << std::hex << featureLevel << std::dec << "\n";
    Pass("MaterialRenderer_RenderThreadBootstrapsDependenciesAndReturnsHidden");
}

void TestRendererConstructionAndImmediateDestructionStress()
{
    constexpr int iterations = 1000;
    const auto started = std::chrono::steady_clock::now();
    for (int iteration = 0; iteration < iterations; ++iteration)
    {
        llp::material::MaterialRenderer renderer;
    }
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count();
    std::cout << "METRIC MaterialRenderer constructDestroyIterations=" << iterations
              << " elapsedMs=" << elapsedMs << "\n";
    Pass("MaterialRenderer_ConstructImmediateDestroyStressIsStable");
}

void TestRendererImmediateShowHideStress()
{
    constexpr int iterations = 500;
    const auto started = std::chrono::steady_clock::now();
    for (int iteration = 0; iteration < iterations; ++iteration)
    {
        llp::material::MaterialRenderer renderer;
        renderer.Show({});
        renderer.Hide();
        Require(renderer.WaitUntilHiddenForTest(2000),
            "Immediate Show/Hide stress did not reach Hidden.");
    }
    const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now() - started).count();
    std::cout << "METRIC MaterialRenderer immediateShowHideIterations=" << iterations
              << " elapsedMs=" << elapsedMs << "\n";
    Pass("MaterialRenderer_ImmediateShowHideStressIsStable");
}

MaterialLifecycleTestReport RunFakeLifecycle(int scenario)
{
    constexpr std::int64_t guard = 0x1122334455667788ll;
    std::array<std::int64_t, MaterialLifecycleValueCount + 1> values = {};
    values.back() = guard;
    Require(LLP_MaterialRunFakeLifecycleScenario(
                scenario, values.data(), MaterialLifecycleValueCount) == 0,
        "The private fake capture backend rejected a lifecycle scenario.");
    Require(values.back() == guard,
        "The private fake capture ABI wrote beyond the caller-provided value count.");
    MaterialLifecycleTestReport report;
    report.selectedAdapter = static_cast<int>(values[SelectedAdapter]);
    report.selectedOutput = static_cast<int>(values[SelectedOutput]);
    report.duplicateCalls = static_cast<int>(values[DuplicateCalls]);
    report.acquireCalls = static_cast<int>(values[AcquireCalls]);
    report.maximumWaitMilliseconds = static_cast<unsigned int>(values[MaximumWaitMilliseconds]);
    report.releaseCalls = static_cast<int>(values[ReleaseCalls]);
    report.redraws = static_cast<int>(values[Redraws]);
    report.rebuilds = static_cast<int>(values[Rebuilds]);
    report.acquiredFrames = static_cast<std::uint64_t>(values[AcquiredFrames]);
    report.presentedFrames = static_cast<std::uint64_t>(values[PresentedFrames]);
    report.lastFrameIdentity = static_cast<std::uint64_t>(values[LastFrameIdentity]);
    report.finalState = static_cast<int>(values[FinalState]);
    report.finalPath = static_cast<int>(values[FinalPath]);
    report.finalFailure = static_cast<int>(values[FinalFailure]);
    report.firstFrameMicroseconds = values[FirstFrameMicroseconds];
    report.releaseBeforeReacquire = static_cast<int>(values[ReleaseBeforeReacquire]);
    report.releaseBeforeRebuild = static_cast<int>(values[ReleaseBeforeRebuild]);
    report.releaseBeforeHide = static_cast<int>(values[ReleaseBeforeHide]);
    report.releaseBeforeFreeze = static_cast<int>(values[ReleaseBeforeFreeze]);
    report.hiddenTimedWaits = static_cast<int>(values[HiddenTimedWaits]);
    report.hiddenAcquireCalls = static_cast<int>(values[HiddenAcquireCalls]);
    report.affinityExcluded = static_cast<int>(values[AffinityExcluded]);
    report.affinityCleared = static_cast<int>(values[AffinityCleared]);
    report.partialCropRejected = static_cast<int>(values[PartialCropRejected]);
    report.selectionOperationCalls = static_cast<int>(values[SelectionOperationCalls]);
    report.reducedMotionObserved = static_cast<int>(values[ReducedMotionObserved]);
    report.startCalls = static_cast<int>(values[StartCalls]);
    report.freezeComposeCalls = static_cast<int>(values[FreezeComposeCalls]);
    report.diagnosticsDpi = static_cast<int>(values[DiagnosticsDpi]);
    report.diagnosticsReducedMotion = static_cast<int>(values[DiagnosticsReducedMotion]);
    report.diagnosticsAdapterMatched = static_cast<int>(values[DiagnosticsAdapterMatched]);
    report.diagnosticsOutputMatched = static_cast<int>(values[DiagnosticsOutputMatched]);
    report.frameP95Microseconds = values[FrameP95Microseconds];
    report.freezeSceneGeneration = static_cast<std::uint64_t>(values[FreezeSceneGeneration]);
    report.freezeCalls = static_cast<int>(values[FreezeCalls]);
    report.freezeStopOrder = static_cast<int>(values[FreezeStopOrder]);
    report.freezeClearOrder = static_cast<int>(values[FreezeClearOrder]);
    report.freezeComposeOrder = static_cast<int>(values[FreezeComposeOrder]);
    report.freezeDesktopIdentity = static_cast<std::uint64_t>(values[FreezeDesktopIdentity]);
    report.stopCalls = static_cast<int>(values[StopCalls]);
    report.evidenceCandidateInitialResult = static_cast<int>(values[EvidenceCandidateInitialResult]);
    report.evidenceCandidateRetryResult = static_cast<int>(values[EvidenceCandidateRetryResult]);
    report.evidencePreparationActiveAfterInitial =
        static_cast<int>(values[EvidencePreparationActiveAfterInitial]);
    report.evidencePreparationActiveAfterRetry =
        static_cast<int>(values[EvidencePreparationActiveAfterRetry]);
    report.evidenceBaselineSnapshotCalls =
        static_cast<int>(values[EvidenceBaselineSnapshotCalls]);
    return report;
}

void TestPrivateFakeAbiIsExplicitAndBounded()
{
    std::array<std::int64_t, MaterialLifecycleValueCount + 1> values = {};
    Require(LLP_MaterialRunFakeLifecycleScenario(
                0, nullptr, MaterialLifecycleValueCount) == 2,
        "The private fake ABI accepted a null output buffer.");
    Require(LLP_MaterialRunFakeLifecycleScenario(
                0, values.data(), MaterialLifecycleValueCount - 1) == 2,
        "The private fake ABI accepted a short output buffer.");
    Require(LLP_MaterialRunFakeLifecycleScenario(
                0, values.data(), MaterialLifecycleValueCount + 1) == 2,
        "The private fake ABI accepted a mismatched output count.");
    Require(LLP_MaterialRunFakeLifecycleScenario(
                -1, values.data(), MaterialLifecycleValueCount) == 2,
        "The private fake ABI accepted an unknown scenario.");
    Pass("MaterialRenderer_PrivateFakeAbiIsExplicitAndBounded");
}

std::array<std::int64_t, MaterialCompositionValueCount> RunCompositionScenario()
{
    constexpr std::int64_t guard = 0x2233445566778811ll;
    std::array<std::int64_t, MaterialCompositionValueCount + 1> guarded = {};
    guarded.back() = guard;
    Require(LLP_MaterialRunFakeCompositionScenario(
                guarded.data(), MaterialCompositionValueCount) == 0,
        "The production composition path rejected the recording backend scenario.");
    Require(guarded.back() == guard,
        "The private composition ABI wrote beyond the caller-provided value count.");
    std::array<std::int64_t, MaterialCompositionValueCount> values = {};
    std::copy_n(guarded.begin(), values.size(), values.begin());
    return values;
}

bool SatisfiesSearchEdgeSequence(
    const std::array<std::int64_t, MaterialCompositionValueCount>& values)
{
    constexpr std::array<std::int64_t, 6> edgeOperations = { 1, 2, 3, 4, 5, 6 };
    constexpr std::array<std::int64_t, 6> transformStates = { 1, 1, 2, 2, 2, 1 };
    if (values[CompositionSearchEdgeCommandCount] != 24) return false;
    for (std::size_t edge = 0; edge < 4; ++edge)
    {
        for (std::size_t step = 0; step < edgeOperations.size(); ++step)
        {
            const std::int64_t expected = edgeOperations[step]
                | (static_cast<std::int64_t>(edge + 1) << 8)
                | (transformStates[step] << 16)
                | ((step > 0 && step < 5
                        ? static_cast<std::int64_t>(edge + 1)
                        : 0)
                    << 24);
            if (values[CompositionSearchEdgeCommand0 + edge * edgeOperations.size() + step]
                != expected)
            {
                return false;
            }
        }
    }
    return true;
}

bool SatisfiesOpticalMaterialContract(
    const std::array<std::int64_t, MaterialCompositionValueCount>& values)
{
    return SatisfiesSearchEdgeSequence(values)
        && values[CompositionBlurPasses] == 1
        && values[CompositionTintPasses] == 1
        && values[CompositionSearchOpticalPasses] == 1
        && values[CompositionSearchOpticalSamples] == 5
        && values[CompositionSearchCenterDisplacementMilli] >= 0
        && values[CompositionSearchCenterDisplacementMilli] <= 500
        && values[CompositionSearchEdgeMaximumDisplacementMilli] > 0
        && values[CompositionSearchEdgeMaximumDisplacementMilli] <= 1500
        && values[CompositionSearchSourceOutOfBounds] == 0
        && std::abs(values[CompositionSearchVerticalBiasMilli]) <= 1
        && values[CompositionReducedMotionMaximumDisplacementMilli] == 0
        && values[CompositionClarityShapePasses] == 1
        && values[CompositionClarityCenterOpacityMilli] >= 0
        && values[CompositionClarityEdgeOpacityMilli]
            > values[CompositionClarityCenterOpacityMilli]
        && values[CompositionClarityEdgeOpacityMilli] <= 250
        && values[CompositionLocalContrastGuards] == 0
        && values[CompositionRimPasses] == 1
        && values[CompositionShadowPasses] == 0;
}

void TestUnifiedCompositionUsesThreeIsolatedLayersAndOneCommit()
{
    const auto values = RunCompositionScenario();
    Require(values[CompositionTargetCount] == 1 && values[CompositionRootCount] == 1,
        "Spotlight composition did not create one target and one root.");
    Require(values[CompositionVisualCount] == 3 && values[CompositionSurfaceCount] == 3,
        "Spotlight composition did not create exactly three child visuals and surfaces.");
    Require(values[CompositionSurfaceClears] == 3,
        "A redraw did not clear every premultiplied-alpha surface to transparent.");
    // Source/sample/style preparation precedes the clear so a discrete ink
    // change can redraw the crisp layers in this same atomic frame.
    const std::array<std::int64_t, 6> expectedCommands = { 2, 1, 3, 4, 5, 6 };
    Require(values[CompositionCommandCount] == static_cast<std::int64_t>(expectedCommands.size()),
        "The unified frame emitted an unexpected number of render commands.");
    for (std::size_t index = 0; index < expectedCommands.size(); ++index)
    {
        Require(values[CompositionCommand0 + index] == expectedCommands[index],
            "The unified frame command order changed.");
    }
    Require(values[CompositionDesktopReferences] == 1
            && values[CompositionOverlayDesktopReferences] == 0
            && values[CompositionContentDesktopReferences] == 0,
        "Desktop pixels escaped the single material input into overlay or content.");
    Require(values[CompositionCropCount] == 1
            && values[CompositionRotationNormalizations] == 1,
        "Desktop crop or output rotation was applied more than once.");
    Require(values[CompositionMaterialAtlasOffsetX] == 7
            && values[CompositionMaterialAtlasOffsetY] == 11
            && values[CompositionOverlayAtlasOffsetX] == values[CompositionMaterialAtlasOffsetX]
            && values[CompositionOverlayAtlasOffsetY] == values[CompositionMaterialAtlasOffsetY]
            && values[CompositionContentAtlasOffsetX] == values[CompositionMaterialAtlasOffsetX]
            && values[CompositionContentAtlasOffsetY] == values[CompositionMaterialAtlasOffsetY],
        "A nonzero DirectComposition atlas offset did not align material, overlay, and content.");
    Require(SatisfiesSearchEdgeSequence(values),
        "A search edge clip was pushed under the previous edge transform.");
    Require(SatisfiesOpticalMaterialContract(values),
        "The shared production orchestration omitted a bounded optical, clarity, guard, or focus command.");
    Require(values[CompositionLuminanceWidth] == 16
            && values[CompositionLuminanceHeight] == 12
            && values[CompositionStagingBufferCount] == 2
            && values[CompositionDoNotWaitMaps] == 1
            && values[CompositionMinimumReadbackIntervalMs] == 100,
        "Luminance analysis was not a nonblocking 16x12 alternating readback.");
    Require(values[CompositionDarkGuardOpacityMilli] == 0 && values[CompositionLightGuardOpacityMilli] == 0,
        "Normal glass unexpectedly retained opaque search/focus backing.");
    Require(values[CompositionDegenerateGuardOpacityMilli] >= 160
            && values[CompositionDegenerateGuardOpacityMilli] <= 240
            && values[CompositionClampedGuardOpacityMilli] >= 160
            && values[CompositionClampedGuardOpacityMilli] <= 240,
        "Degenerate or clipped guard geometry escaped the bounded luminance policy.");
    Require(values[CompositionCopiedBgraIcons] == 1
            && values[CompositionHiconReferences] == 0,
        "Content did not consume the scene's copied BGRA icon bytes.");
    Require(values[CompositionPresentedAfterDesktop] == 1
            && values[CompositionPresentedAfterTimeout] == 1
            && values[CompositionPresentedAfterUnchanged] == 1
            && values[CompositionPresentedAfterScene] == 2
            && values[CompositionPresentedAfterLifecycle] == 3,
        "Presentation was not limited to desktop, scene, or rebuild/freeze dirtiness.");
    constexpr std::array<std::int64_t, 4> desktopOnlyCommands = { 2, 1, 3, 6 };
    Require(values[CompositionDesktopOnlySurfaceClears] == 1
            && values[CompositionDesktopOnlyCommandCount] == desktopOnlyCommands.size(),
        "A desktop-only update cleared or redrew unchanged overlay/content surfaces.");
    for (std::size_t index = 0; index < desktopOnlyCommands.size(); ++index)
    {
        Require(values[CompositionDesktopOnlyCommand0 + index] == desktopOnlyCommands[index],
            "A desktop-only update changed scene-layer content or skipped the live material commit.");
    }
    Pass("MaterialRenderer_UnifiedCompositionUsesThreeIsolatedLayersAndOneCommit");
}

void TestCompositionContractRejectsDiscardedCommands()
{
    const auto valid = RunCompositionScenario();
    auto discardedSearch = valid;
    discardedSearch[CompositionSearchOpticalPasses] = 0;
    Require(!SatisfiesOpticalMaterialContract(discardedSearch),
        "The composition test accepted a backend that discarded the search optical response.");
    auto leakedEdgeTransform = valid;
    leakedEdgeTransform[CompositionSearchEdgeCommand0 + 6] =
        leakedEdgeTransform[CompositionSearchEdgeCommand0 + 8];
    Require(!SatisfiesOpticalMaterialContract(leakedEdgeTransform),
        "The composition test accepted a later search clip under the previous edge transform.");
    auto discardedClarity = valid;
    discardedClarity[CompositionClarityShapePasses] = 0;
    Require(!SatisfiesOpticalMaterialContract(discardedClarity),
        "The composition test accepted a backend that discarded center-to-edge clarity shaping.");
    auto discardedGuards = valid;
    discardedGuards[CompositionLocalContrastGuards] = 1;
    Require(!SatisfiesOpticalMaterialContract(discardedGuards),
        "The composition test accepted opaque readability plates in normal glass.");
    auto legacyInnerOutline = valid;
    legacyInnerOutline[CompositionShadowPasses] = 1;
    Require(!SatisfiesOpticalMaterialContract(legacyInnerOutline),
        "The composition test accepted the legacy uniform inside outline over normal glass.");
    Pass("MaterialRenderer_CompositionContractRejectsDiscardedCommands");
}

void TestRequiredCompositionResourceFailuresStopBeforeCommit()
{
    Require(LLP_MaterialClassifyRequiredOperation(S_OK)
            == static_cast<int>(llp::material::FailureReason::None),
        "A successful required composition operation was classified as failure.");
    Require(LLP_MaterialClassifyRequiredOperation(E_FAIL)
            == static_cast<int>(llp::material::FailureReason::CompositionUnavailable)
            && LLP_MaterialClassifyRequiredOperation(E_OUTOFMEMORY)
                == static_cast<int>(llp::material::FailureReason::CompositionUnavailable),
        "A failed required composition operation was not classified for propagation.");
    Require(LLP_MaterialClassifyRequiredOperation(DXGI_ERROR_DEVICE_REMOVED)
                == static_cast<int>(llp::material::FailureReason::DeviceRemoved)
            && LLP_MaterialClassifyRequiredOperation(DXGI_ERROR_DEVICE_RESET)
                == static_cast<int>(llp::material::FailureReason::DeviceRemoved),
        "A required composition operation collapsed DXGI device loss into CompositionUnavailable.");
    constexpr std::array<const char*, 4> names = {
        "material desktop bitmap",
        "material blur effect",
        "content text format",
        "content icon bitmap"
    };
    for (std::size_t failurePoint = 0; failurePoint < names.size(); ++failurePoint)
    {
        std::array<std::int64_t, MaterialCompositionFailureValueCount> values = {};
        Require(LLP_MaterialRunFakeCompositionFailureScenario(
                    static_cast<int>(failurePoint), values.data(), values.size()) == 0,
            "The production composition path rejected a required-resource failure scenario.");
        Require(values[CompositionFailureReason]
                == static_cast<std::int64_t>(llp::material::FailureReason::CompositionUnavailable),
            "A required composition resource failure was not classified.");
        Require(values[CompositionFailureCommits] == 0
                && values[CompositionFailurePresented] == 0,
            "A required composition resource failure reached commit or presentation.");
    }
    Pass("MaterialRenderer_RequiredResourceFailuresStopBeforeCommit");
}

void TestActualRequiredResourceFailuresStopTheProductionFrame()
{
    constexpr std::array<const char*, 4> operations = {
        "material desktop bitmap",
        "material blur effect",
        "content text format",
        "content icon bitmap"
    };
    for (std::size_t operation = 0; operation < operations.size(); ++operation)
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(
                    static_cast<int>(operation), values.data(), values.size()) == 0,
            "The production DirectComposition failure scenario did not run.");
        Require(values[RealFailureNamedOperationCalls] == 1,
            "The requested actual production Create* operation was not reached exactly once.");
        Require(values[RealFailureReason]
                    == static_cast<int>(llp::material::FailureReason::CompositionUnavailable)
                && values[RealFailureCommittedFrames] == 0
                && values[RealFailurePresentedFrames] == 0,
            operations[operation]);
    }
    Pass("MaterialRenderer_ActualResourceFailuresStopBeforeCommit");
}

void TestActualCommitDeviceLossUsesTheProductionClassifier()
{
    for (const int operation : { 4, 5 })
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(
                    operation, values.data(), values.size()) == 0,
            "The production DirectComposition commit/wait device-loss scenario did not run.");
        Require(values[RealFailureNamedOperationCalls] == 1,
            "The selected actual Commit/Wait operation was not reached exactly once.");
        Require(values[RealFailureReason]
                    == static_cast<int>(llp::material::FailureReason::DeviceRemoved)
                && values[RealFailurePresentedFrames] == 0,
            "An actual Commit/Wait device-loss HRESULT did not propagate as DeviceRemoved before presentation.");
    }
    Pass("MaterialRenderer_ActualCommitDeviceLossUsesProductionClassifier");
}

void TestActualOpticalResourceFailuresStopBeforeCommit()
{
    for (const int scenario : { 27, 28, 33 })
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(scenario,
            values.data(), values.size()) == 0,
            "Actual custom optical effect failure scenario did not run.");
        Require(values[RealFailureNamedOperationCalls] == 1
            && values[RealFailureReason] == static_cast<int>(llp::material::FailureReason::CompositionUnavailable)
            && values[RealFailureCommittedFrames] == 0 && values[RealFailurePresentedFrames] == 0,
            "Custom optical effect creation/constant failure reached a commit or discarded its HRESULT.");
    }
    Pass("MaterialRenderer_ActualOpticalFailuresStopBeforeCommit");
}

void TestLightingOnlyRedrawPreservesSharpSceneAndIdlePixels()
{
    for (const int scenario : { 29, 30 })
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(scenario,
            values.data(), values.size()) == 0, "Actual optical lighting scenario did not run.");
        Require(values[RealFailureNamedOperationCalls] == 0
            && values[RealFailureReason] == static_cast<int>(llp::material::FailureReason::None)
            && values[RealFailureCommittedFrames] == (scenario == 29 ? 1 : 0)
            && values[RealFailurePresentedFrames] == (scenario == 29 ? 1 : 0),
            "Lighting repainted the crisp scene or unchanged lighting scheduled a new commit.");
    }
    Pass("MaterialRenderer_LightingRedrawIsMaterialOnlyAndUnchangedLightingIsIdle");
}

void TestVisibleOpticalEffectsAreReusedAcrossDesktopFrames()
{
    for (const int scenario : { 31, 32 })
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(scenario,
            values.data(), values.size()) == 0, "Actual optical resource reuse scenario did not run.");
        Require(values[RealFailureNamedOperationCalls] == 0
            && values[RealFailureReason] == static_cast<int>(llp::material::FailureReason::None)
            && values[RealFailureCommittedFrames] == 1 && values[RealFailurePresentedFrames] == 1,
            "A desktop update recreated the visible-epoch Gaussian or optical effect.");
    }
    Pass("MaterialRenderer_VisibleOpticalEffectsAreReusedAcrossDesktopFrames");
}

void TestActualMotionOpacityFailuresStopBeforeCommit()
{
    constexpr std::array<const char*, 3> operations = {
        "CreateEffectGroup",
        "SetOpacity",
        "SetEffect"
    };
    for (int channel = 0; channel < 3; ++channel)
    {
        for (std::size_t index = 0; index < operations.size(); ++index)
        {
            std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
            Require(LLP_MaterialRunRealRequiredResourceFailureScenario(
                        static_cast<int>(9 + channel * 3 + index), values.data(), values.size()) == 0,
                "The actual DirectComposition motion-opacity scenario did not run.");
            std::cout << "METRIC MaterialMotionRequiredOperation channel=" << channel
                      << " operation=" << operations[index]
                      << " calls=" << values[RealFailureNamedOperationCalls]
                      << " commits=" << values[RealFailureCommittedFrames]
                      << " reason=" << values[RealFailureReason] << "\n";
            Require(values[RealFailureNamedOperationCalls] == 1,
                "The real motion backend discarded opacity instead of reaching its required operation.");
            Require(values[RealFailureReason]
                        == static_cast<int>(llp::material::FailureReason::CompositionUnavailable)
                    && values[RealFailureCommittedFrames] == 0
                    && values[RealFailurePresentedFrames] == 0,
                operations[index]);
        }
    }
    Pass("MaterialRenderer_ActualMotionOpacityFailuresStopBeforeCommit");
}

void TestActualDesktopFramesReuseSceneLayersAndRefreshChangedScenes()
{
    for (const int scenario : { 18, 19, 20 })
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(
                    scenario, values.data(), values.size()) == 0,
            "The actual scene-layer reuse scenario did not run.");
        std::cout << "METRIC MaterialSceneLayerReuse scenario=" << scenario
                  << " textFormatCalls=" << values[RealFailureNamedOperationCalls]
                  << " commits=" << values[RealFailureCommittedFrames]
                  << " reason=" << values[RealFailureReason] << "\n";
        if (scenario == 18)
        {
            Require(values[RealFailureNamedOperationCalls] == 0
                    && values[RealFailureReason] == static_cast<int>(llp::material::FailureReason::None)
                    && values[RealFailureCommittedFrames] == 1
                    && values[RealFailurePresentedFrames] == 1,
                "A desktop-only update rebuilt unchanged text instead of preserving the scene surfaces.");
        }
        else
        {
            Require(values[RealFailureNamedOperationCalls] == 1
                    && values[RealFailureReason]
                        == static_cast<int>(llp::material::FailureReason::CompositionUnavailable)
                    && values[RealFailureCommittedFrames] == 0
                    && values[RealFailurePresentedFrames] == 0,
                "A changed scene or resized tree reused stale content instead of drawing the new scene.");
        }
    }
    Pass("MaterialRenderer_DesktopFramesReuseSceneLayersAndRefreshChangedScenes");
}

void TestActualFirstTreeAppliesPreviouslySubmittedMotion()
{
    for (const int scenario : { 21, 22, 23 })
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(
                    scenario, values.data(), values.size()) == 0,
            "The actual first-tree pending-motion scenario did not run.");
        Require(values[RealFailureNamedOperationCalls] == 1
                && values[RealFailureReason]
                    == static_cast<int>(llp::material::FailureReason::CompositionUnavailable)
                && values[RealFailureCommittedFrames] == 0
                && values[RealFailurePresentedFrames] == 0,
            "The first tree discarded previously submitted opacity or committed before applying it.");
    }
    Pass("MaterialRenderer_FirstTreeAppliesPreviouslySubmittedMotion");
}

void TestAtomicShowMotionAppliesBeforeFirstCommit()
{
    for (const int scenario : { 24, 25, 26 })
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(
                    scenario, values.data(), values.size()) == 0,
            "The actual renderer-thread atomic Show scenario did not run.");
        std::cout << "METRIC MaterialAtomicShow channel=" << scenario - 24
                  << " opacityCalls=" << values[RealFailureNamedOperationCalls]
                  << " commits=" << values[RealFailureCommittedFrames]
                  << " reason=" << values[RealFailureReason] << "\n";
        Require(values[RealFailureNamedOperationCalls] == 1
                && values[RealFailureReason]
                    == static_cast<int>(llp::material::FailureReason::CompositionUnavailable)
                && values[RealFailureCommittedFrames] == 0
                && values[RealFailurePresentedFrames] == 0,
            "Show discarded its initial opacity or committed its first frame before applying it.");
    }
    Pass("MaterialRenderer_AtomicShowMotionAppliesBeforeFirstCommit");
}

void TestActualProductionHresultBoundariesPreserveDeviceLoss()
{
    constexpr std::array<const char*, 3> operations = {
        "CreateTargetForHwnd",
        "IDCompositionSurface::BeginDraw",
        "retained desktop CreateTexture2D"
    };
    for (std::size_t index = 0; index < operations.size(); ++index)
    {
        std::array<std::int64_t, RealRequiredResourceFailureValueCount> values = {};
        Require(LLP_MaterialRunRealRequiredResourceFailureScenario(
                    static_cast<int>(index + 6), values.data(), values.size()) == 0,
            "The actual production HRESULT boundary scenario did not run.");
        Require(values[RealFailureNamedOperationCalls] == 1,
            "The selected production HRESULT boundary was not reached exactly once after success.");
        Require(values[RealFailureReason]
                    == static_cast<int>(llp::material::FailureReason::DeviceRemoved)
                && values[RealFailureCommittedFrames] == 0
                && values[RealFailurePresentedFrames] == 0,
            operations[index]);
    }

    const auto acquireRecovery = RunFakeLifecycle(11);
    const auto compositionRecovery = RunFakeLifecycle(23);
    Require(acquireRecovery.rebuilds == 1 && compositionRecovery.rebuilds == 1,
        "A production DeviceRemoved classification did not retain the one-rebuild lifecycle contract.");
    Pass("MaterialRenderer_ActualProductionHresultBoundariesPreserveDeviceLoss");
}

void TestCaptureCoordinatesCoverAllRotationsAndRejectPartialViewport()
{
    const llp::material::PixelRect output = { -1920, -100, 0, 980 };
    const llp::material::PixelRect window = { -1800, 20, -1400, 420 };
    Require(MapWindowCrop(output, window, llp::material::OutputRotation::Identity)
            == llp::material::PixelRect{ 120, 120, 520, 520 },
        "Negative-origin identity crop changed desktop alignment.");
    Require(MapWindowCrop(output, window, llp::material::OutputRotation::Rotate90)
            == llp::material::PixelRect{ 120, 1400, 520, 1800 },
        "90-degree output rotation changed desktop alignment.");
    Require(MapWindowCrop(output, window, llp::material::OutputRotation::Rotate180)
            == llp::material::PixelRect{ 1400, 560, 1800, 960 },
        "180-degree output rotation changed desktop alignment.");
    Require(MapWindowCrop(output, window, llp::material::OutputRotation::Rotate270)
            == llp::material::PixelRect{ 560, 120, 960, 520 },
        "270-degree output rotation changed desktop alignment.");

    const auto report = RunFakeLifecycle(0);
    Require(report.selectedAdapter == 1 && report.selectedOutput == 1,
        "Shared output selection did not skip wrong and partial candidates for the later exact output.");
    Require(report.duplicateCalls == 1,
        "DuplicateOutput was not called exactly once for the visible activation.");
    Require(report.partialCropRejected == 1,
        "Capture accepted a partially clamped window instead of requiring full containment.");
    Require(report.selectionOperationCalls == 1,
        "The fake backend bypassed the production output selection operation.");
    std::cout << "METRIC MaterialCaptureOutput adapter=" << report.selectedAdapter
              << " output=" << report.selectedOutput
              << " duplicateCalls=" << report.duplicateCalls
              << " partialRejected=" << report.partialCropRejected << "\n";
    Pass("MaterialRenderer_OutputSelectionRotationsAndContainmentAreExact");
}


void TestReleaseAccessLossRecoversBeforeAnotherAcquire()
{
    const auto report = RunFakeLifecycle(10);
    Require(report.rebuilds == 1 && report.duplicateCalls == 2,
        "ReleaseFrame access loss did not consume exactly one bounded duplication rebuild.");
    Require(report.acquireCalls == 2 && report.acquiredFrames == 2
            && report.lastFrameIdentity == 102,
        "ReleaseFrame access loss waited for an extra Acquire or lost the recovered frame.");
    Require(report.releaseCalls == 1 && report.releaseBeforeRebuild == 1
            && report.releaseBeforeReacquire == 1,
        "ReleaseFrame access loss did not release ownership before rebuild and reacquire.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Live)
            && report.finalPath == static_cast<int>(llp::material::RenderPath::HighFidelity)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::None),
        "ReleaseFrame access-loss recovery did not return to a stable live state.");
    std::cout << "METRIC MaterialReleaseAccessLost acquireCalls=" << report.acquireCalls
              << " releases=" << report.releaseCalls
              << " rebuilds=" << report.rebuilds
              << " duplicateCalls=" << report.duplicateCalls << "\n";
    Pass("MaterialRenderer_ReleaseAccessLossRecoversBeforeAcquire");
}

void TestAcquireDeviceRemovalUsesOneBoundedRebuild()
{
    const auto report = RunFakeLifecycle(11);
    Require(report.rebuilds == 1 && report.duplicateCalls == 2,
        "AcquireNextFrame device removal did not consume exactly one bounded rebuild.");
    Require(report.acquireCalls == 2 && report.acquiredFrames == 1
            && report.lastFrameIdentity == 111,
        "AcquireNextFrame device-removal recovery did not publish the recovered frame.");
    Require(report.releaseBeforeRebuild == 1,
        "Device-removal recovery did not establish released ownership before rebuild.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Live)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::None),
        "Device-removal recovery did not return to a stable live state.");
    std::cout << "METRIC MaterialAcquireDeviceRemoved acquireCalls=" << report.acquireCalls
              << " rebuilds=" << report.rebuilds
              << " duplicateCalls=" << report.duplicateCalls << "\n";
    Pass("MaterialRenderer_AcquireDeviceRemovalUsesOneRebuild");
}

void TestEvidenceCandidateLossUsesTheBoundedRecoveryContract()
{
    for (const int scenario : { 25, 26 })
    {
        const auto report = RunFakeLifecycle(scenario);
        std::cout << "METRIC MaterialEvidenceCandidateRecovery scenario=" << scenario
                  << " starts=" << report.startCalls
                  << " stops=" << report.stopCalls
                  << " rebuilds=" << report.rebuilds
                  << " initialResult=" << report.evidenceCandidateInitialResult
                  << " initialPreparationActive="
                  << report.evidencePreparationActiveAfterInitial
                  << " retryResult=" << report.evidenceCandidateRetryResult
                  << " retryPreparationActive="
                  << report.evidencePreparationActiveAfterRetry << "\n";
        Require(report.startCalls == 2 && report.stopCalls == 2
                && report.rebuilds == 1,
            "Evidence candidate loss did not consume exactly one bounded reconstruction.");
        Require(report.evidenceCandidateInitialResult == 1
                && report.evidencePreparationActiveAfterInitial == 0,
            "Recovered evidence candidate loss left preparation active.");
        Require(report.evidenceCandidateRetryResult == 0
                && report.evidencePreparationActiveAfterRetry == 1
                && report.evidenceBaselineSnapshotCalls == 2,
            "Evidence preparation could not be explicitly requested again after recovery.");
        Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Live)
                && report.finalPath == static_cast<int>(llp::material::RenderPath::HighFidelity)
                && report.finalFailure == static_cast<int>(llp::material::FailureReason::None),
            "Recovered evidence candidate loss did not return to live capture.");
    }

    const auto failed = RunFakeLifecycle(27);
    std::cout << "METRIC MaterialEvidenceCandidateFallback starts=" << failed.startCalls
              << " stops=" << failed.stopCalls
              << " rebuilds=" << failed.rebuilds
              << " acquireCalls=" << failed.acquireCalls
              << " initialResult=" << failed.evidenceCandidateInitialResult
              << " preparationActive="
              << failed.evidencePreparationActiveAfterInitial << "\n";
    Require(failed.startCalls == 2 && failed.stopCalls == 3 && failed.rebuilds == 1
            && failed.acquireCalls == 2,
        "Failed evidence reconstruction retried or resumed candidate acquisition.");
    Require(failed.evidenceCandidateInitialResult == 2
            && failed.evidencePreparationActiveAfterInitial == 0
            && failed.evidenceCandidateRetryResult == 2
            && failed.evidencePreparationActiveAfterRetry == 0,
        "Failed evidence reconstruction left preparation active.");
    Require(failed.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
            && failed.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
            && failed.finalFailure
                == static_cast<int>(llp::material::FailureReason::DuplicationUnavailable),
        "Failed evidence reconstruction did not publish truthful stable fallback.");
    Pass("MaterialRenderer_EvidenceCandidateLossUsesBoundedRecovery");
}

void TestCompositionDeviceRemovalUsesOneBoundedRebuild()
{
    const auto recovered = RunFakeLifecycle(23);
    Require(recovered.rebuilds == 1 && recovered.startCalls == 2
            && recovered.duplicateCalls == 2,
        "Composition device removal did not consume exactly one bounded rebuild.");
    Require(recovered.presentedFrames == 1
            && recovered.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
            && recovered.finalFailure == static_cast<int>(llp::material::FailureReason::DeviceRemoved),
        "A second composition device loss did not remain in fallback for the epoch.");

    const auto failed = RunFakeLifecycle(24);
    Require(failed.rebuilds == 1 && failed.startCalls == 2
            && failed.duplicateCalls == 1,
        "A failed composition-device reconstruction retried the backend.");
    Require(failed.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
            && failed.finalFailure
                == static_cast<int>(llp::material::FailureReason::DuplicationUnavailable),
        "A failed composition-device reconstruction did not publish truthful fallback.");
    Pass("MaterialRenderer_CompositionDeviceRemovalUsesOneRebuild");
}

void TestReleaseGenericFailureFallsBackWithoutRebuild()
{
    const auto report = RunFakeLifecycle(12);
    Require(report.acquireCalls == 1 && report.releaseCalls == 1,
        "A generic ReleaseFrame failure continued into another acquisition.");
    Require(report.rebuilds == 0 && report.duplicateCalls == 1,
        "A generic ReleaseFrame failure incorrectly consumed the rebuild budget.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
            && report.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::DuplicationUnavailable),
        "A generic ReleaseFrame failure did not publish stable duplication fallback.");
    Require(report.affinityCleared >= 1,
        "Generic ReleaseFrame fallback retained capture exclusion affinity.");
    std::cout << "METRIC MaterialReleaseGeneric acquireCalls=" << report.acquireCalls
              << " rebuilds=" << report.rebuilds
              << " failure=" << report.finalFailure << "\n";
    Pass("MaterialRenderer_ReleaseGenericFailureFallsBack");
}

void TestFirstFrameDeadlineAndTimeoutDoNotRedraw()
{
    const auto report = RunFakeLifecycle(1);
    Require(report.acquireCalls == 2 && report.maximumWaitMilliseconds <= 16,
        "First-frame acquisition did not use two bounded waits within the 32 ms budget.");
    Require(report.firstFrameMicroseconds >= 32000 && report.firstFrameMicroseconds < 33000,
        "First-frame timeout did not use the QPC 32 ms deadline.");
    Require(report.redraws == 0 && report.acquiredFrames == 0,
        "A wait timeout incorrectly caused a redraw or acquired-frame advance.");
    Require(report.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::FirstFrameTimeout),
        "First-frame timeout did not publish the stable fallback decision.");
    Require(report.affinityExcluded == 1 && report.affinityCleared >= 1,
        "Fallback did not clear the capture-exclusion affinity.");
    std::cout << "METRIC MaterialFirstFrame acquireCalls=" << report.acquireCalls
              << " maxWaitMs=" << report.maximumWaitMilliseconds
              << " firstFrameUs=" << report.firstFrameMicroseconds
              << " timeoutRedraws=" << report.redraws
              << " affinitySet=" << report.affinityExcluded
              << " affinityClears=" << report.affinityCleared << "\n";
    Pass("MaterialRenderer_FirstFrameDeadlineIsBoundedAndTimeoutIsIdle");
}

void TestInteractiveSceneDoesNotWaitForUnchangedDesktop()
{
    for (int live : {0, 1})
    {
        std::array<std::int64_t, 14> values = {};
        Require(LLP_MaterialRunInteractiveAcquireScenario(live, values.data(), values.size()) == 0,
            "Interactive acquisition fixture rejected its exact ABI.");
        std::cout << "METRIC MaterialInteractiveAcquire live=" << live << " firstWait=" << values[0]
            << " dirtyWait=" << values[1] << " dirtyStepMs=" << values[2]
            << " p95Us=" << values[8] << " idleWait=" << values[9] << "\n";
        Require(values[0] == 16, "A changed first scene bypassed the bounded first desktop frame wait.");
        Require(values[1] == 0 && values[2] <= 6,
            "An already pending scene blocked on a desktop change before it could compose.");
        Require(values[3] == 2 && values[4] == (live ? 2 : 1) && values[5] == 2
                && values[6] == (live ? 2 : 1) && values[13] == 41,
            "Immediate scene composition lost capture freshness or acknowledged the wrong scene/activation.");
        Require(values[7] == 1 && values[12] == 1,
            "Interactive acquisition failed to release the previous captured frame before reacquisition.");
        Require(values[8] == 6000, "Frame P95 no longer includes the entire step, acquisition and composition.");
        Require(values[9] == 16 && values[10] == (live ? 3 : 2),
            "The following unchanged scene spun or redrew without an actual desktop change.");
        Require(values[11] == 0, "A hidden dirty scene reactivated capture.");
    }
    Pass("MaterialRenderer_InteractiveSceneDoesNotWaitForUnchangedDesktop");
}

void TestFramesReleaseBeforeReacquireRebuildAndHide()
{
    const auto report = RunFakeLifecycle(2);
    Require(report.acquiredFrames == 2 && report.lastFrameIdentity == 22,
        "Latest desktop frame counters did not survive one access-loss rebuild.");
    Require(report.rebuilds == 1 && report.duplicateCalls == 2,
        "Access loss did not perform exactly one bounded duplication rebuild.");
    Require(report.releaseBeforeReacquire == 1
            && report.releaseBeforeRebuild == 1
            && report.releaseBeforeHide == 1,
        "An acquired Desktop Duplication frame was retained across a lifecycle boundary.");
    Require(report.maximumWaitMilliseconds <= 16,
        "Visible frame acquisition exceeded the 16 ms wait cap.");
    Require(report.hiddenTimedWaits == 0 && report.hiddenAcquireCalls == 0,
        "Hidden renderer retained a timed wait or capture loop.");
    Require(report.affinityCleared >= 1,
        "Hide did not clear the window display affinity.");
    std::cout << "METRIC MaterialRecovery acquired=" << report.acquiredFrames
              << " lastIdentity=" << report.lastFrameIdentity
              << " rebuilds=" << report.rebuilds
              << " duplicateCalls=" << report.duplicateCalls
              << " releases=" << report.releaseCalls
              << " hiddenAcquireCalls=" << report.hiddenAcquireCalls
              << " hiddenWaits=" << report.hiddenTimedWaits << "\n";
    Pass("MaterialRenderer_ReleasesFramesAndStopsAllHiddenPolling");
}

void TestSecondAccessLossFallsBackWithoutRecurringRetry()
{
    const auto report = RunFakeLifecycle(3);
    Require(report.rebuilds == 1 && report.duplicateCalls == 2,
        "Repeated access loss exceeded the one-rebuild budget.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
            && report.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::AccessLost),
        "Second access loss did not remain in stable fallback.");
    Require(report.hiddenTimedWaits == 0,
        "Fallback introduced a recurring recovery timer.");
    Pass("MaterialRenderer_AccessLossConsumesExactlyOneRebuild");
}

void TestFailedImmediateRebuildFallsBackWithoutRecurringRetry()
{
    const auto report = RunFakeLifecycle(16);
    Require(report.rebuilds == 1 && report.duplicateCalls == 1,
        "A failed immediate reconstruction retried Desktop Duplication.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
            && report.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::DuplicationUnavailable),
        "A failed immediate reconstruction did not publish stable fallback diagnostics.");
    Require(report.acquireCalls == 1 && report.affinityCleared >= 1,
        "Failed reconstruction resumed acquisition or retained display affinity.");
    Pass("MaterialRenderer_FailedRebuildFallsBackWithoutRecurringRetry");
}

void TestDisplayChangeStartsANewRecoveryEpochAfterFallback()
{
    const auto report = RunFakeLifecycle(17);
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Live)
            && report.finalPath == static_cast<int>(llp::material::RenderPath::HighFidelity)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::None),
        "A display-change rebuild did not leave prior fallback and return live.");
    Require(report.rebuilds == 2 && report.duplicateCalls == 3,
        "Display change did not establish exactly one new reconstruction epoch.");
    Require(report.acquiredFrames == 2 && report.lastFrameIdentity == 172,
        "Display-change recovery did not present a new desktop frame.");
    Pass("MaterialRenderer_DisplayChangeRebuildStartsNewRecoveryEpoch");
}

void TestDisplayChangeRebuildConsumesTheEpochRecoveryBudget()
{
    const auto report = RunFakeLifecycle(19);
    std::cout << "METRIC MaterialDisplayEpochAccessLost rebuilds=" << report.rebuilds
              << " starts=" << report.startCalls
              << " duplicateCalls=" << report.duplicateCalls
              << " acquireCalls=" << report.acquireCalls
              << " state=" << report.finalState << "\n";
    Require(report.rebuilds == 1 && report.startCalls == 2
            && report.duplicateCalls == 2,
        "Access loss after a successful display rebuild consumed a second rebuild in the same epoch.");
    Require(report.acquireCalls == 1 && report.acquiredFrames == 0,
        "Access loss after a display rebuild resumed capture before a new recovery epoch.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
            && report.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::AccessLost),
        "Access loss after a display rebuild did not remain in fallback until a new epoch.");
    Pass("MaterialRenderer_DisplayRebuildConsumesRecoveryBudget");
}

void TestAdaptiveSolidSurfaceNeverStartsDesktopCapture()
{
    for (const int scenario : { 13, 14 })
    {
        const auto report = RunFakeLifecycle(scenario);
        Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Live)
                && report.finalPath == static_cast<int>(llp::material::RenderPath::Solid)
                && report.finalFailure == static_cast<int>(llp::material::FailureReason::None),
            "An adaptive solid surface did not publish a ready Solid render path.");
        Require(report.affinityExcluded == 0 && report.selectionOperationCalls == 0
                && report.duplicateCalls == 0 && report.acquireCalls == 0,
            "An adaptive solid surface touched display affinity or Desktop Duplication.");
        Require(report.rebuilds == 0 && report.redraws == 0,
            "An adaptive solid surface entered capture recovery or presented a captured frame.");
    }
    Pass("MaterialRenderer_AdaptiveSolidSurfaceSkipsDesktopCapture");
}

void TestReducedMotionKeepsLiveMaterialWithoutSearchDisplacement()
{
    const auto report = RunFakeLifecycle(15);
    Require(report.reducedMotionObserved == 1 && report.diagnosticsReducedMotion == 1,
        "Reduced-motion policy was not recorded at the production capture/diagnostics boundary.");
    Require(report.diagnosticsDpi == 144 && report.diagnosticsAdapterMatched == 1
            && report.diagnosticsOutputMatched == 1,
        "Copied diagnostics did not retain renderer-owned adapter/output/DPI identity.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Live)
            && report.finalPath == static_cast<int>(llp::material::RenderPath::HighFidelity)
            && report.acquiredFrames == 1,
        "Reduced motion disabled the allowed live blur/tint material path.");
    const auto composition = RunCompositionScenario();
    Require(composition[CompositionReducedMotionMaximumDisplacementMilli] == 0,
        "Reduced motion retained non-identity search sampling.");
    Pass("MaterialRenderer_ReducedMotionKeepsLiveMaterialWithoutDisplacement");
}

void TestDiagnosticsSchemaHasOwnedValueSemantics()
{
    llp::material::Diagnostics source;
    source.adapter = L"Adapter Alpha";
    source.output = L"\\\\.\\DISPLAY1";
    source.dpi = 144;
    source.reducedMotion = true;
    const llp::material::Diagnostics copied = source;
    source.adapter.clear();
    source.output.clear();
    source.dpi = 96;
    source.reducedMotion = false;
    Require(copied.adapter == L"Adapter Alpha" && copied.output == L"\\\\.\\DISPLAY1"
            && copied.dpi == 144 && copied.reducedMotion,
        "Diagnostics snapshot did not own a stable copy of the fixed device/adaptive schema.");
    Pass("MaterialRenderer_DiagnosticsSchemaUsesOwnedCopiedValues");
}

void TestCaptureStepDiagnosticsAvoidOwnedValueCopies()
{
    std::array<std::int64_t, 2> values = {};
    Require(LLP_MaterialRunDiagnosticsPublicationScenario(values.data(), values.size()) == 0,
        "Diagnostics publication scenario rejected its exact private ABI.");
    std::cout << "METRIC MaterialDiagnosticsCaptureCopies strings=" << values[0]
        << " vectors=" << values[1] << "\n";
    Require(values[0] == 0 && values[1] == 0,
        "Repeated capture-step diagnostics copied owned strings or vectors.");
    Pass("MaterialRenderer_CaptureStepDiagnosticsAvoidOwnedValueCopies");
}

void TestDevelopmentForcedFailuresMapToStableReason()
{
    for (const int scenario : { 4, 5, 6 })
    {
        const auto report = RunFakeLifecycle(scenario);
        Require(report.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
                && report.finalFailure == static_cast<int>(llp::material::FailureReason::ForcedForTest),
            "A development forced failure did not map to ForcedForTest fallback.");
    }
    Require(RunFakeLifecycle(4).rebuilds == 0,
        "Forced initialization failure consumed a device rebuild.");
    Require(RunFakeLifecycle(5).rebuilds == 0,
        "Forced duplication failure consumed a device rebuild.");
    Require(RunFakeLifecycle(6).rebuilds == 1,
        "Forced access loss did not exercise exactly one rebuild before fallback.");
    Pass("MaterialRenderer_DevelopmentForcedFailuresUseStableMapping");
}

void TestFreezeReleasesCaptureAndClearsAffinity()
{
    const auto report = RunFakeLifecycle(7);
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::FrozenEvidence),
        "Freeze did not enter the terminal evidence state.");
    Require(report.releaseBeforeFreeze == 1,
        "Freeze retained an acquired Desktop Duplication frame.");
    Require(report.affinityCleared >= 1,
        "Freeze retained WDA_EXCLUDEFROMCAPTURE.");
    Pass("MaterialRenderer_FreezeReleasesFrameAndCaptureAffinity");
}

void TestFrozenEvidenceCommitsOnceAndNeverResumesCapture()
{
    const auto report = RunFakeLifecycle(18);
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::FrozenEvidence),
        "A later Show request escaped terminal FrozenEvidence state.");
    Require(report.startCalls == 1 && report.duplicateCalls == 1
            && report.acquireCalls == 1 && report.acquiredFrames == 1,
        "Frozen evidence resumed Desktop Duplication in the same process.");
    Require(report.freezeComposeCalls == 1 && report.presentedFrames == 2,
        "Freeze did not commit the retained exact frame exactly once.");
    Require(report.releaseBeforeFreeze == 1 && report.affinityCleared >= 1,
        "Frozen evidence retained an acquired frame or display affinity.");
    Pass("MaterialRenderer_FrozenEvidenceCommitsOnceAndNeverResumesCapture");
}

void TestFreezeUsesTheLastSuccessfullyPresentedScene()
{
    const auto report = RunFakeLifecycle(20);
    std::cout << "METRIC MaterialFreezePresentedScene generation="
              << report.freezeSceneGeneration
              << " desktopIdentity=" << report.freezeDesktopIdentity
              << " presented=" << report.presentedFrames << "\n";
    Require(report.freezeSceneGeneration == 1,
        "A pending uncommitted scene replaced the last successfully presented scene during freeze.");
    Require(report.freezeDesktopIdentity == 201,
        "A newly acquired but uncommitted desktop texture replaced the last committed desktop frame during freeze.");
    Require(report.finalState == static_cast<int>(llp::material::LifecycleState::FrozenEvidence)
            && report.presentedFrames == 2,
        "The retained successfully presented scene was not committed exactly once for evidence.");
    Pass("MaterialRenderer_FreezeUsesLastSuccessfullyPresentedScene");
}

void TestFreezeFailureDoesNotPublishFrozenEvidence()
{
    for (const int scenario : { 21, 22 })
    {
        const auto report = RunFakeLifecycle(scenario);
        std::cout << "METRIC MaterialFreezeFailure scenario=" << scenario
                  << " state=" << report.finalState
                  << " failure=" << report.finalFailure
                  << " order=" << report.freezeStopOrder << ','
                  << report.freezeClearOrder << ',' << report.freezeComposeOrder
                  << " presented=" << report.presentedFrames << "\n";
        Require(report.freezeCalls == 1 && report.freezeComposeCalls == 1,
            "Freeze did not make exactly one terminal retained-frame redraw attempt.");
        Require(report.freezeStopOrder > 0
                && report.freezeStopOrder < report.freezeClearOrder
                && report.freezeClearOrder < report.freezeComposeOrder,
            "Freeze did not stop duplication and clear display affinity before redrawing evidence.");
        Require(report.finalState == static_cast<int>(llp::material::LifecycleState::Fallback)
                && report.finalPath == static_cast<int>(llp::material::RenderPath::Fallback)
                && report.finalFailure
                    == static_cast<int>(llp::material::FailureReason::CompositionUnavailable),
            "A failed or non-presented freeze redraw was reported as FrozenEvidence.");
        Require(report.presentedFrames == 1,
            "A failed or non-presented freeze redraw advanced the committed frame count.");
    }
    Pass("MaterialRenderer_FreezeFailureIsTruthfulAndTerminal");
}

void TestLateFirstFrameIsReleasedAndFallsBack()
{
    const auto report = RunFakeLifecycle(8);
    Require(report.firstFrameMicroseconds == 33000
            && report.finalFailure == static_cast<int>(llp::material::FailureReason::FirstFrameTimeout),
        "A first frame arriving after the 32 ms QPC deadline was accepted.");
    Require(report.acquiredFrames == 0 && report.releaseCalls == 1,
        "Late first frame was counted as usable or retained during fallback.");
    Pass("MaterialRenderer_LateFirstFrameIsReleasedBeforeFallback");
}

void TestBackendStartupDoesNotConsumeFirstFrameAcquireBudget()
{
    const auto report = RunFakeLifecycle(9);
    Require(report.acquireCalls == 1,
        "Backend startup time consumed the 32 ms first-frame acquisition window before Acquire ran.");
    Require(report.acquiredFrames == 1 && report.lastFrameIdentity == 99,
        "A prompt frame in the post-start acquisition window was not accepted.");
    Require(report.firstFrameMicroseconds == 5000
            && report.finalPath == static_cast<int>(llp::material::RenderPath::HighFidelity),
        "First-frame timing did not begin after successful backend startup.");
    Require(report.frameP95Microseconds == 5000,
        "Frame P95 diagnostics remained a placeholder instead of measuring presented work.");
    Pass("MaterialRenderer_BackendStartupPrecedesFirstFrameDeadline");
}

void TestScrolledSelectionStaysInsideOneLineSearchViewport()
{
    for (const int chinese : { 0, 1 })
    {
        std::array<std::int64_t, 3> values = {};
        Require(LLP_MaterialSearchViewportPixels(chinese, values.data(), values.size()) == 0,
            "Actual DrawContent search viewport GPU probe failed.");
        std::cout << "METRIC MaterialSearchViewport chinese=" << chinese << " outsidePixels=" << values[0]
            << " selectedPixels=" << values[1] << " wrappedGlyphPixels=" << values[2] << "\n";
        Require(values[0] == 0 && values[1] > 8000,
            "Scrolled Select All painted outside the actual search viewport or lost its selection.");
        Require(values[2] == 0, "Long search query wrapped into a second selected text line.");
    }
    Pass("MaterialRenderer_ScrolledSelectionUsesOneLineClippedProductionContent");
}

void TestScrolledResultGuardsStayInsideTheContentViewport()
{
    for (int kind : { 3, 4 })
    {
        std::array<std::int64_t, 5> values = {};
        Require(LLP_MaterialGlyphHaloPixels(96, 1, kind, 255, values.data(), values.size()) == 0,
            "The actual scrolled result guard GPU probe failed.");
        std::cout << "METRIC MaterialRenderer resultGuardFocused=" << (kind == 4)
            << " outsideViewportPixels=" << values[0] << " visibleGuardPixels=" << values[1] << "\n";
        Require(values[0] == 0 && values[1] > 100,
            "A partially visible result guard bled into the search/footer or lost its visible caption backing.");
    }
    Pass("MaterialRenderer_ScrolledResultGuardsStayInsideTheContentViewport");
}

void TestLocalReadabilityGuardsUseActualGpuCompositedContrast()
{
    for (const int dpi : {96,144,192})for (const int darkMode : { 1, 0 })
    {
        for (const int background : { 255, 0 })
        {
            for (int kind : {0,1,2,7,8,9})
            {
                std::array<std::int64_t, 11> values = {};
                Require(LLP_MaterialGlyphHaloPixels(dpi, darkMode, kind, background,
                    values.data(), values.size()) == 0, "Actual GPU readability guard probe failed.");
                std::cout << "METRIC MaterialReadability dpi=" << dpi << " dark=" << darkMode << " background=" << background
                    << " kind=" << kind << " textContrast=" << values[0] / 1000.0
                    << " focusInside=" << values[1] / 1000.0 << " focusOutside=" << values[2] / 1000.0
                    << " pairs=" << values[3] << " unpaired=" << values[4]
                    << " minimumHaloBGRA=" << values[5] << "," << values[6] << "," << values[7] << "," << values[8]
                    << " distanceSquared=" << values[9] << " coreAlpha=" << values[10] << "\n";
                Require(values[0] >= 4500 && values[3] >= 20 && values[4] == 0,
                    "Actual composited search/caption/focused text contrast fell below 4.5:1.");
                if (kind == 2 || kind == 9) Require(values[1] >= 3000 && values[2] >= 3000,
                    "Actual focus boundary contrast fell below 3:1 on an adjacent side.");
            }
        }
    }
    Pass("MaterialRenderer_LocalReadabilityGuardsMeetActualGpuCompositedContrast");
}

void TestCaretAndCompositionUseActualNarrowHalo()
{
    for (int dpi : {96,144,192})for (int darkMode : { 0, 1 }) for (int kind : { 5, 6 })
    {
        std::array<std::int64_t, 11> values = {};
        Require(LLP_MaterialGlyphHaloPixels(dpi, darkMode, kind, 255, values.data(), values.size()) == 0,
            "Actual caret/composition GPU probe failed.");
        std::cout << "METRIC MaterialInputHalo dpi=" << dpi << " dark=" << darkMode << " kind=" << kind
            << " contrast=" << values[0] / 1000.0 << " pairs=" << values[3] << " unpaired=" << values[4]
            << " minimumHaloBGRA=" << values[5] << "," << values[6] << "," << values[7] << "," << values[8]
            << " distanceSquared=" << values[9] << " coreAlpha=" << values[10] << "\n";
        Require(values[0] >= 4500 && values[3] >= 8 && values[4] == 0,
            "The actual active caret/composition line has no fully paired contrasting halo.");
    }
    Pass("MaterialRenderer_CaretAndCompositionUseActualNarrowHalo");
}

void TestContinuousOpticsUsesRealGpuPixelsAcrossDpiAndRotations()
{
    for (const int dpi : { 96, 144, 192 })
    {
        const int width = 320 * dpi / 96;
        const int height = 240 * dpi / 96;
        for (int rotation = 0; rotation < 4; ++rotation)
        {
            std::array<std::vector<std::uint8_t>, 5> frames;
            for (int mode = 0; mode < 5; ++mode)
            {
                frames[mode].resize(static_cast<std::size_t>(width) * height * 4);
                Require(LLP_MaterialRenderOpticsPixels(dpi, rotation, mode,
                    frames[mode].data(), frames[mode].size()) == 0,
                    "Production optical helper could not render real GPU pixels.");
            }
            const auto chromaX = [&](int mode, int x, int y) {
                const std::size_t offset = (static_cast<std::size_t>(y) * width + x) * 4;
                const auto& frame = frames[mode];
                const double red = frame[offset + 2] - frame[offset];
                const double green = frame[offset + 1] - frame[offset];
                Require(green > 8, "Optical pixel lost its coordinate-encoded backdrop.");
                return (red / green * (8.0 + (y + 0.5) * 160.0 / height) - 8.0)
                    * width / 160.0;
            };
            const int edgeX = 9 * dpi / 96;
            const int midY = height / 2;
            const double warp = chromaX(1, edgeX, midY) - chromaX(0, edgeX, midY);
            std::cout << "METRIC MaterialOptics dpi=" << dpi << " rotation=" << rotation
                << " edgeWarpPixels=" << warp << "\n";
            Require(warp <= -2.0 * dpi / 96.0,
                "Main glass bezel does not continuously sample outward through real background.");
            const std::size_t center = (static_cast<std::size_t>(midY) * width + width / 2) * 4;
            for (int channel = 0; channel < 4; ++channel)
            {
                Require(std::abs(static_cast<int>(frames[0][center + channel])
                    - static_cast<int>(frames[1][center + channel])) <= 1,
                    "Main glass center moved or received a moving highlight.");
            }
            Require(frames[0] == frames[4],
                "Reduced motion retained pointer-driven displacement or lighting.");
            std::uint64_t lightDifference = 0;
            for (std::size_t pixel = 0; pixel < frames[2].size(); pixel += 4)
            {
                lightDifference += std::abs(static_cast<int>(frames[2][pixel + 2])
                    - static_cast<int>(frames[3][pixel + 2]));
            }
            Require(lightDifference > static_cast<std::uint64_t>(width) * 2,
                "Glass highlight did not respond to the pointer's changed light direction.");
        }
    }
    Pass("MaterialRenderer_ContinuousGpuOpticsAcrossDpiRotationAtlasAndReducedMotion");
}

void TestReferenceOpticsReadsOutsideTheShapeAndHasDispersionAndBodyMagnification()
{
    std::array<std::vector<std::uint8_t>, 4> frames;
    constexpr int width = 320, height = 240;
    for (int frame = 0; frame < 4; ++frame)
    {
        frames[frame].resize(width * height * 4);
        Require(LLP_MaterialRenderOpticsPixels(96, 0, frame == 0 ? 0 : frame + 4,
            frames[frame].data(), frames[frame].size()) == 0, "Reference optical GPU probe failed.");
    }
    const auto at = [&](int frame, int x, int y, int channel) {
        return frames[frame][(y * width + x) * 4 + channel];
    };
    const int outwardDelta = at(1, 9, 120, 2) - at(0, 9, 120, 2);
    const int outsideRed = at(1, 2, 120, 2);
    int dispersed = 0;
    for (int y = 30; y < height - 30; ++y)
        for (int x = 2; x < 35; ++x)
            if (std::abs(at(2, x, y, 2) - at(2, x, y, 0)) >= 3) ++dispersed;
    const int bodyZoom = std::abs(at(1, 80, 120, 2) - at(3, 80, 120, 2));
    std::array<std::vector<std::uint8_t>, 2> bodyFrames;
    for (int mode : { 9, 10 })
    {
        bodyFrames[mode - 9].resize(width * height * 4);
        Require(LLP_MaterialRenderOpticsPixels(96, 0, mode, bodyFrames[mode - 9].data(), bodyFrames[mode - 9].size()) == 0,
            "Continuous body sag GPU probe failed.");
    }
    int bodyProfilePixels = 0;
    for (int y = 60; y < 180; ++y) for (int x = 40; x < 140; ++x)
        if (bodyFrames[0][(y * width + x) * 4] != bodyFrames[1][(y * width + x) * 4]) ++bodyProfilePixels;
    std::cout << "METRIC MaterialReference outwardRedDelta=" << outwardDelta
        << " outsideRed=" << outsideRed << " dispersedPixels=" << dispersed << " bodyZoomDelta=" << bodyZoom
        << " bodyProfilePixels=" << bodyProfilePixels << "\n";
    Require(outwardDelta <= -3, "The left bezel still reads inward or clamps to the shape, not real outside background.");
    Require(outsideRed < 32, "The curved bezel did not read coordinate-encoded background outside its own shape.");
    Require(dispersed >= 50, "An achromatic backdrop did not show wavelength-dependent refraction.");
    Require(bodyZoom >= 2, "The optical body lacks the calibrated magnification field.");
    Require(bodyProfilePixels > 50, "Beyond-bezel optical body is only affine magnification, not continuous sag-derived refraction.");
    Pass("MaterialRenderer_ReferenceOutwardBackgroundDispersionAndBodyField");
}

void TestDefaultMagnificationFollowsRecordedReferenceFieldPixels()
{
    // Numeric response samples, not reference source: pinned current Zenit
    // 42f4354, radius .58 / falloff 2.2 / scale 1. Historical demo is unavailable.
    constexpr std::array<double, 9> depths = {.0625,.125,.25,.375,.5,.625,.75,.875,1};
    constexpr std::array<double, 9> fields = {.194461,.375257,.609230,.732934,.799447,.835492,.854136,.862143,.863802};
    for (int dpi : {96,144,192})
    {
        const int width=980*dpi/96, height=720*dpi/96;
        const double scale=dpi/96.0;
        std::array<std::vector<std::uint8_t>,2> frames;
        for (int frame=0;frame<2;++frame)
        {
            frames[frame].resize(static_cast<std::size_t>(width)*height*4);
            Require(LLP_MaterialRenderOpticsPixels(dpi,0,36+frame,frames[frame].data(),frames[frame].size())==0,
                "Offscreen production magnification ramp failed.");
        }
        double maximumError=0; int measured=0;
        for (std::size_t sample=0;sample<depths.size();++sample)
        {
            const int x=width-1-static_cast<int>(std::lround(depths[sample]*height*.5));
            const double local=(x+.5)/scale-490;
            const double source=490+local*(1+.1*(.10+.26*fields[sample]));
            const double wrapped=source-64*std::floor(source/64);
            if (wrapped<3 || wrapped>61) continue; // Never interpolate across ramp seams.
            const auto pixel=(static_cast<std::size_t>(height/2)*width+x)*4;
            const double actual=frames[0][pixel+2]/4.0;
            const double neutral=frames[1][pixel+2]/4.0;
            const double original=(x+.5)/scale;
            Require(std::abs(neutral-(original-64*std::floor(original/64)))<=.4,
                "Neutral magnification moved the encoded source coordinate.");
            const double error=std::abs(actual-wrapped);
            maximumError=std::max(maximumError,error); ++measured;
            std::cout<<"METRIC MaterialMagnification dpi="<<dpi<<" depth="<<depths[sample]
                <<" referenceField="<<fields[sample]<<" sourceErrorDip="<<error<<"\n";
            Require(frames[0][pixel+3]==255 && error<=.65,
                "Actual default magnification mapping differs from the recorded reference field.");
        }
        Require(measured>=6,"Too few independent reference field coordinates survived the ramp seams.");
        std::cout<<"METRIC MaterialMagnificationSummary dpi="<<dpi<<" samples="<<measured<<" maximumErrorDip="<<maximumError<<"\n";
    }
    Pass("MaterialRenderer_DefaultMagnificationRecordedReferenceActualPixels");
}

void TestPhysicalInterfacesUseIndependentSlabOracleAndFiniteCenter()
{
    constexpr int width = 320, height = 240;
    constexpr double x = 12.5, thickness = 13, bezel = 36;
    const double u = 1 - x / bezel;
    const double h = std::sqrt(1 - u*u);
    const double slope = thickness * u / (bezel * h);
    const double i = std::atan(slope), r = std::asin(std::sin(i) / 1.5);
    const double normalThickness = 2 * thickness * h / std::sqrt(1 + slope*slope);
    const double oracle = normalThickness * std::sin(i-r) / std::cos(r);
    std::array<std::vector<std::uint8_t>, 9> frames;
    const std::array<int, 9> modes = {11,12,13,14,15,16,17,18,19};
    for (int frame = 0; frame < 9; ++frame)
    {
        frames[frame].resize(width*height*4);
        Require(LLP_MaterialRenderOpticsPixels(96,0,modes[frame],frames[frame].data(),frames[frame].size()) == 0,
            "Actual shader physical-interface probe failed.");
    }
    const auto sourceX = [&](int frame, int column) { return (frames[frame][(120*width+column)*4+2] - 32.0) / 4; };
    std::cout << "METRIC MaterialPhysics parallelSlabOracle=" << oracle << " actual=" << x-sourceX(0,12) << "\n";
    Require(std::abs(x-sourceX(0,12)-oracle) <= .26,
        "Production shader does not agree with the independently derived normal-thickness parallel-slab displacement.");
    for (int frame : {1,2,3}) Require(std::abs(sourceX(frame,12)-x) <= .26,
        "Index1/zero-thickness/flat interfaces do not produce zero refraction.");
    const double flatBackOracle = thickness*h*std::tan(i-r);
    Require(std::abs(x-sourceX(6,12)-flatBackOracle) <= .26,
        "A nonparallel flat rear interface was treated as combined front/rear slope.");
    const double reverseDepth = 2*thickness*(1-h)/std::sqrt(1+slope*slope);
    const double reverseOracle = reverseDepth*std::sin(i-r)/std::cos(r);
    std::cout << "METRIC MaterialPhysics reversedOracle=" << reverseOracle << " actual=" << sourceX(7,12)-x << "\n";
    Require(std::abs(sourceX(7,12)-x-reverseOracle) <= .26,
        "Reversed surface normals did not reverse the physical optical displacement.");
    Require(std::abs(sourceX(8,1)-1.5) <= .26,
        "Total internal reflection produced a nonfinite or spurious transmitted backdrop sample.");
    Require(frames[4] == frames[5], "Reduced motion retained a pointer-dependent moving highlight.");
    std::vector<std::uint8_t> odd(321*241*4);
    Require(LLP_MaterialRenderOpticsPixels(96,0,8,odd.data(),odd.size()) == 0,
        "Odd-dimension center probe failed.");
    const auto center = (120*321+160)*4;
    Require(odd[center] == 24 && std::abs(odd[center+1]-112) <= 1 && std::abs(odd[center+2]-112) <= 1 && odd[center+3] == 255,
        "An exact odd-dimension optical center normalized a zero direction or lost its aligned source pixel.");
    Pass("MaterialRenderer_TwoPhysicalInterfacesSlabOracleTirAndFiniteOddCenter");
}

void TestPressIsLocalToOneSelectedOpticalShape()
{
    for (int dpi : {96,144,192})
    {
        const int width = 320*dpi/96,height = 240*dpi/96;
        std::array<std::vector<std::uint8_t>,4> frames;
        for (int mode=23;mode<=26;++mode)
        {
            frames[mode-23].resize(width*height*4);
            Require(LLP_MaterialRenderOpticsPixels(dpi,0,mode,frames[mode-23].data(),frames[mode-23].size()) == 0,
                "Actual component-local press GPU probe failed.");
        }
        const auto difference = [&](int frame,int top,int bottom) {
            std::uint64_t delta=0;
            for(int y=top*dpi/96;y<bottom*dpi/96;++y)for(int x=100*dpi/96;x<220*dpi/96;++x)
            {
                const double radius = top == 20 ? 25 : 18;
                const double qx = std::abs((x+.5)*96/dpi-160) - (60-radius);
                const double qy = std::abs((y+.5)*96/dpi-(top+bottom)*.5) - ((bottom-top)*.5-radius);
                const double roundedDistance = std::hypot(std::max(qx,0.0),std::max(qy,0.0))
                    + std::min(std::max(qx,qy),0.0)-radius;
                if (roundedDistance > -.25) continue; // Rectangular corners belong to the parent glass.
                for(int channel=0;channel<3;++channel)
                    delta += std::abs(frames[frame][(y*width+x)*4+channel]-frames[3][(y*width+x)*4+channel]);
            }
            return delta;
        };
        Require(difference(0,20,70)==0 && difference(0,100,210)==0,
            "A main-panel press also deformed its search or focused child lens.");
        Require(difference(1,20,70)>100 && difference(1,100,210)==0,
            "A search press was absent or leaked to the focused lens.");
        Require(difference(2,20,70)==0 && difference(2,100,210)>100,
            "A focused-result press was absent or leaked to the search lens.");
        std::cout << "METRIC MaterialPress dpi=" << dpi << " searchDelta=" << difference(1,20,70)
            << " focusDelta=" << difference(2,100,210) << "\n";
    }
    Pass("MaterialRenderer_ComponentPressUsesRoundedShapeOwnershipAcrossDpi");
}

void TestCaptionDoesNotCrossItsFocusRim()
{
    llp::material::SceneSnapshot scene;
    scene.policy = llp::adaptive::ResolvePolicy({});
    scene.metrics.dpi = 144;
    scene.metrics.tileFontPx = 22;
    scene.metrics.searchFontPx = 30;
    scene.metrics.contentClip = {10,10,310,210};
    scene.items.push_back({{40,40,236,200}, L"Flow Beta",L"",{},true,false});
    std::vector<std::uint8_t> pixels(320*220*4);
    Require(LLP_MaterialRenderSceneContentPixels(&scene,320,220,pixels.data(),pixels.size()) == 0,
        "Actual caption production raster failed.");
    int rimOverlap=0;
    for (int y=150;y<200;++y)for(int x=40;x<48;++x)
        if(pixels[(y*320+x)*4+3])++rimOverlap;
    std::cout << "METRIC MaterialCaption leftRimOverlap=" << rimOverlap << "\n";
    Require(rimOverlap == 0, "Actual result caption and halo collide with the focused tile rim.");
    Pass("MaterialRenderer_CenteredCaptionDoesNotCollideWithFocusRim");
}

void TestFirstStaticReadbackCompletesWithoutAnotherDesktopCopy()
{
    std::array<std::int64_t,3> values={};
    Require(LLP_MaterialFirstStaticInkReadback(values.data(),values.size())==0,
        "Actual single-copy static backdrop probe failed.");
    std::cout << "METRIC MaterialStaticInk copies=" << values[0] << " completed=" << values[1]
        << " mappedWhite=" << values[2] << "\n";
    Require(values[0]==1 && values[1]==1 && values[2]>=990,
        "A static first backdrop must complete its existing nonblocking readback without a second capture/copy.");
    Pass("MaterialRenderer_FirstStaticBackdropCompletesOneNonblockingCopy");
}

void TestCommittedInkActuallyControlsCleanGlyphRaster()
{
    for(int dpi:{96,144,192})
    {
        const int width=192*dpi/96,height=128*dpi/96;
        llp::material::SceneSnapshot scene;scene.generation=42;
        llp::adaptive::Environment environment;environment.darkMode=true;
        scene.policy=llp::adaptive::ResolvePolicy(environment);
        scene.metrics.dpi=dpi;scene.metrics.searchFontPx=22*dpi/96;
        scene.metrics.searchText={16*dpi/96,12*dpi/96,176*dpi/96,48*dpi/96};
        scene.search.displayText=L"Flow";
        llp::material::ContentPresentationEvidence ink;
        ink.valid=true;ink.revision=1;ink.sceneGeneration=42;ink.desktopFrameIdentity=ink.luminanceFrameIdentity=101;
        ink.luminanceValid=true;ink.search={{0,0,0},false};ink.focusRim={{0,0,0},false};
        std::vector<std::uint8_t> actual(width*height*4),mask(actual.size());
        Require(LLP_MaterialRenderSceneContentPixelsWithInk(&scene,&ink,width,height,actual.data(),actual.size())==0,
            "Actual clean-ink DrawContent failed.");
        ink.search.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneContentPixelsWithInk(&scene,&ink,width,height,mask.data(),mask.size())==0,
            "Same-production no-halo glyph coverage failed.");
        int cores=0,wrong=0;
        for(std::size_t offset=0;offset<mask.size();offset+=4)
            if(mask[offset+3]>=254 && mask[offset]>=254 && mask[offset+1]>=254 && mask[offset+2]>=254)
            {
                ++cores;if(actual[offset+3]<254 || actual[offset]>1 || actual[offset+1]>1 || actual[offset+2]>1)++wrong;
            }
        std::cout << "METRIC MaterialCleanInk dpi=" << dpi << " opaqueCores=" << cores << " wrongForeground=" << wrong << "\n";
        Require(cores>=20 && wrong==0,"Actual glyph cores must follow committed black/no-halo ink, not submitted white policy.");
    }
    Pass("MaterialRenderer_CommittedInkControlsActualCleanGlyphRaster");
}

void TestAdaptiveInkCommitIsAtomicAndRetainsUnchangedLayers()
{
    std::array<std::int64_t,12> values={};
    Require(LLP_MaterialRunAdaptiveInkCommitScenario(values.data(),values.size())==0,
        "Actual adaptive ink commit scenario failed.");
    for(std::size_t i=0;i<values.size();++i)
    {
        std::cout << "METRIC MaterialAdaptiveCommit boundary=" << i << " passed=" << values[i] << "\n";
        Require(values[i]==1,"Adaptive commit must preserve source identities, unchanged layers, failure atomicity, conservative invalid/mixed ink and frozen ownership.");
    }
    Pass("MaterialRenderer_AdaptiveInkAtomicRetentionInvalidAndFreeze");
}

void TestSameMappedRgbSeparatesLegacyGammaFromWcagLuminance()
{
    std::array<std::int64_t,5> values={};
    Require(LLP_MaterialMappedLinearLuminanceForTest(128,values.data(),values.size())==0,
        "Actual one-copy middle-gray readback failed.");
    std::cout << "METRIC MaterialLinearGrid copies=" << values[0] << " gammaMilli=" << values[2]
        << " linearMillion=" << values[3] << "\n";
    Require(values[0]==1 && values[1]==1 && values[2]>=500 && values[2]<=503
        && std::abs(values[3]-215860)<=1000 && values[4]==1,
        "The same mapped RGB must preserve legacy gamma luma while independently deriving linear WCAG luminance.");
    Pass("MaterialRenderer_SameReadbackLegacyGammaAndLinearWcag");
}

void TestStyleOnlyCommitPublishesActualPaletteWithoutFrameCopyChurn()
{
    std::array<std::int64_t,6> values={};
    Require(LLP_MaterialInkStatusForTest(values.data(),values.size())==0,
        "Shared production ink diagnostics synchronization failed.");
    for(auto value:values) Require(value==1,"Style-only committed changes must notify readiness; scalar frame updates must avoid palette copies/publications.");
    Pass("MaterialRenderer_CommittedStyleReadinessAndNoFrameCopyChurn");
}

void TestActualLiveCaptureCompletesReadabilityWithoutTimeoutOrFlush()
{
    std::array<std::int64_t,12> values={};
    Require(LLP_MaterialRunActualLiveLuminanceProbe(values.data(),values.size())==0,
        "Actual per-monitor live luminance regression probe failed.");
    for(std::size_t i=0;i<values.size();++i)std::cout<<"LIVE_LUMA "<<i<<"="<<values[i]<<"\n";
    Require(values[0]>=1 && values[1]>=2 && values[4]==1 && values[5]>0
        && values[6]==1 && values[7]>=values[5] && values[9]>=990
        && values[10]>=2 && values[11]==0,
        "Real Start→Acquire→Step→Compose must map the known-white desktop and commit nonfuture luminance through continuous Frames, without manual grid/identity/Flush.");
    Pass("MaterialRenderer_ActualContinuousLiveCaptureReadabilityProgress");
}

struct ActualInkContrast { int cores=0,unpaired=0,wrongForeground=0,contours=0,unpairedContours=0;double minimum=100; };
ActualInkContrast MeasureActualInkTiedNeighbors(const std::vector<std::uint8_t>&,
    const std::vector<std::uint8_t>&,int,int,llp::geometry::Rect,llp::material::InkStyle);

void TestAdaptivePlainGlyphsMeetActualComposedContrast()
{
    for(int dpi:{96,144,192}) for(int backdrop:{20,235})
    {
        const int width=400*dpi/96,height=320*dpi/96;
        llp::material::SceneSnapshot scene;scene.generation=51;
        scene.policy=llp::adaptive::ResolvePolicy({});scene.metrics.dpi=dpi;
        const auto scaled=[dpi](llp::geometry::Rect r) {return llp::geometry::Rect{r.left*dpi/96,r.top*dpi/96,r.right*dpi/96,r.bottom*dpi/96};};
        scene.metrics.cornerRadiusPx=34*dpi/96;
        scene.metrics.search=scaled({30,25,370,85});scene.metrics.searchText=scaled({50,35,350,75});
        scene.metrics.searchFontPx=24*dpi/96;scene.metrics.tileFontPx=16*dpi/96;
        scene.metrics.contentClip=scaled({20,100,380,300});scene.search.displayText=L"Flow";
        scene.items.push_back({scaled({40,115,190,245}),L"Flow Beta",L"",nullptr,true,false});
        scene.items.push_back({scaled({210,115,360,245}),L"Flow Alpha",L"",nullptr,false,false});
        llp::material::ContentPresentationEvidence ink;
        std::vector<std::uint8_t> actual(static_cast<std::size_t>(width)*height*4),mask(actual.size());
        Require(LLP_MaterialRenderAdaptiveCompositePixels(&scene,backdrop,width,height,actual.data(),actual.size(),&ink)==0,
            "Actual production material/content adaptive pixel probe failed.");
        Require(ink.luminanceValid && !ink.search.haloEnabled
            && !ink.captions[0].ink.haloEnabled && !ink.captions[1].ink.haloEnabled,
            "Uniform confidently bright/dark source should render clean glyphs, not protected policy outlines.");
        auto coverageInk=ink;coverageInk.search.foreground={255,255,255};coverageInk.focusRim.foreground={255,255,255};
        for(auto& caption:coverageInk.captions) caption.ink.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneContentPixelsWithInk(&scene,&coverageInk,width,height,mask.data(),mask.size())==0,
            "Same production plain-glyph identity coverage failed.");
        int cores=0,unpaired=0;double minimum=100;
        for(int y=0;y<height;++y) for(int x=0;x<width;++x)
        {
            const std::size_t offset=(static_cast<std::size_t>(y)*width+x)*4;
            if(mask[offset+3]<254 || mask[offset]<254 || mask[offset+1]<254 || mask[offset+2]<254) continue;
            ++cores;int best=100000,neighbor=-1;
            for(int dy=-6;dy<=6;++dy) for(int dx=-6;dx<=6;++dx)
            {
                if(!dx && !dy)continue;
                const int nx=x+dx,ny=y+dy,dist=dx*dx+dy*dy;
                if(nx<0||nx>=width||ny<0||ny>=height||dist>=best)continue;
                const int candidate=(ny*width+nx)*4;
                if(mask[candidate+3]!=0)continue;
                best=dist;neighbor=candidate;
            }
            if(neighbor<0){++unpaired;continue;}
            Require(actual[neighbor+3]>=254,"The actual optical backdrop sample must be opaque, not an unpainted transparent probe target.");
            const llp::adaptive::Color foreground={actual[offset+2],actual[offset+1],actual[offset]};
            const llp::adaptive::Color background={actual[neighbor+2],actual[neighbor+1],actual[neighbor]};
            minimum=std::min(minimum,llp::adaptive::ContrastRatio(foreground,background));
        }
        std::cout << "METRIC MaterialAdaptiveActual dpi=" << dpi << " backdrop=" << backdrop
            << " cores=" << cores << " unpaired=" << unpaired << " minimum=" << minimum << "\n";
        Require(cores>=50 && unpaired==0 && minimum>=4.5,
            "Every opaque plain glyph core must pair to real optical-background pixels and retain actual4.5 contrast.");
        Require(LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene,&coverageInk,width,height,mask.data(),mask.size())==0,
            "Same production plain focus-rim identity coverage failed.");
        auto rimBounds=scene.items[0].bounds;const int padding=llp::material::ResolveFocusHaloWidthPx(dpi);
        rimBounds.left-=padding;rimBounds.right+=padding;rimBounds.top-=padding;rimBounds.bottom+=padding;
        const auto rim=MeasureActualInkTiedNeighbors(actual,mask,width,height,rimBounds,ink.focusRim);
        std::cout << "METRIC MaterialAdaptiveFocus dpi=" << dpi << " backdrop=" << backdrop << " halo="<<ink.focusRim.haloEnabled
            << " cores=" << rim.cores << " minimum=" << rim.minimum << " unpaired="<<rim.unpaired<<","<<rim.unpairedContours<<"\n";
        Require(rim.cores>=8&&rim.unpaired==0&&rim.unpairedContours==0&&rim.wrongForeground==0&&rim.minimum>=3,
            "Every plain or protected focused rim core must retain actual3 with complete bidirectional adjacency.");
    }
    Pass("MaterialRenderer_AdaptivePlainGlyphAndRimActualOpticalContrast");
}

void TestProtectiveCoverageStillMeasuresActualContrast()
{
    const std::array<std::uint8_t,4> white={255,255,255,255}, black={0,0,0,255};
    const std::array<std::uint8_t,4> partialBlack={0,0,0,192}, partialWhite={192,192,192,192};
    const std::array<std::uint8_t,4> weakCore={70,70,70,255}, fringe={0,0,0,190};
    const double positive=LLP_MaterialHaloPixelRatioForTest(white.data(),partialBlack.data(),0,255);
    const double reverse=LLP_MaterialHaloPixelRatioForTest(black.data(),partialWhite.data(),1,0);
    const double weak=LLP_MaterialHaloPixelRatioForTest(weakCore.data(),partialBlack.data(),0,255);
    Require(positive>=4.5 && reverse>=4.5, "75% protective halo must use actual premultiplied composition for both polarities.");
    Require(weak>0 && weak<4.5, "Protective coverage must not make weak actual contrast pass.");
    Require(LLP_MaterialHaloPixelRatioForTest(white.data(),fringe.data(),0,255)==0,
        "Below75% fringe must remain an unpaired core, even with a contrasting source color.");
    std::cout << "METRIC MaterialHaloQualification alpha192=" << positive << " reverse=" << reverse
        << " weakActual=" << weak << " alpha190=unpaired\n";
    Pass("MaterialRenderer_PartialHaloCoverageDoesNotReplaceActualContrast");
}

void TestThinFocusHasOpaqueCoreAndTwoContrastingSidesAcrossDpi()
{
    for(int dpi:{96,144,192})for(int darkMode:{0,1})for(int backdrop:{0,255})
    {
        const int width=240*dpi/96,height=180*dpi/96,left=32*dpi/96,top=40*dpi/96;
        llp::material::SceneSnapshot scene;
        llp::adaptive::Environment environment; environment.darkMode=darkMode!=0;
        scene.policy=llp::adaptive::ResolvePolicy(environment);
        scene.metrics.dpi=dpi; scene.metrics.contentClip={0,0,width,height};
        scene.items.push_back({{left,top,208*dpi/96,152*dpi/96},L"",L"",{},true,false});
        std::vector<std::uint8_t> pixels(width*height*4);
        Require(LLP_MaterialRenderSceneOverlayPixels(&scene,width,height,pixels.data(),pixels.size())==0,
            "Actual thin focus production overlay raster failed.");
        const auto foreground=llp::material::ResolveFocusRimColor(scene.policy);
        const int whiteHalo=llp::adaptive::ContrastRatio(foreground,{255,255,255})>=4.5;
        int cores=0,unpaired=0; double minimum=100;
        for(int y=top-4*dpi/96;y<=top+4*dpi/96;++y)for(int x=70*dpi/96;x<170*dpi/96;++x)
        {
            const auto* core=pixels.data()+(y*width+x)*4;
            if(core[3]<254 || std::abs(core[2]-foreground.red)>2 || std::abs(core[1]-foreground.green)>2
                || std::abs(core[0]-foreground.blue)>2)continue;
            ++cores;
            for(int side:{-1,1})
            {
                bool paired=false;
                for(int distance=1;distance<=6*dpi/96;++distance)
                {
                    const auto* halo=pixels.data()+((y+side*distance)*width+x)*4;
                    const double contrast=LLP_MaterialHaloPixelRatioForTest(core,halo,whiteHalo,backdrop);
                    if(contrast==0)continue;
                    minimum=std::min(minimum,contrast); paired=true;break;
                }
                if(!paired)++unpaired;
            }
        }
        std::cout << "METRIC MaterialThinFocus dpi=" << dpi << " dark=" << darkMode << " backdrop=" << backdrop
            << " opaqueCores=" << cores << " unpairedSides=" << unpaired << " minimum=" << minimum << "\n";
        Require(cores>=8 && unpaired==0 && minimum>=3,
            "Thin focus must have true opaque cores and actual>=3:1 adjacent contrast on both sides at everyDPI.");
    }
    Pass("MaterialRenderer_ThinFocusHasOpaqueContrastingCoreAcrossDpi");
}

void TestInternalCornerLightingHasNoMedialAxisSeam()
{
    constexpr int width=1470,height=1080;
    std::vector<std::uint8_t> pixels(width*height*4);
    Require(LLP_MaterialRenderOpticsPixels(144,0,27,pixels.data(),pixels.size()) == 0,
        "Actual internal-bezel corner production shader failed.");
    int maximum=0;
    for(int coordinate=60;coordinate<195;++coordinate)for(int channel=0;channel<3;++channel)
    {
        const int a=pixels[((coordinate-1)*width+coordinate)*4+channel];
        const int b=pixels[(coordinate*width+coordinate-1)*4+channel];
        maximum=std::max(maximum,std::abs(a-b));
    }
    int joinMaximum=0;
    for(int coordinate=60;coordinate<195;++coordinate)for(int channel=0;channel<3;++channel)
    {
        joinMaximum=std::max(joinMaximum,std::abs(int(pixels[(coordinate*width+50)*4+channel])
            -int(pixels[(coordinate*width+51)*4+channel])));
        joinMaximum=std::max(joinMaximum,std::abs(int(pixels[(50*width+coordinate)*4+channel])
            -int(pixels[(51*width+coordinate)*4+channel])));
    }
    std::cout << "METRIC MaterialCorner diagonalAdjacentDelta=" << maximum << "\n";
    std::cout << "METRIC MaterialCorner innerRoundJoinDelta=" << joinMaximum << "\n";
    Require(joinMaximum <= 3, "Internal corner normal jumps at the straight/rounded optical join.");
    Require(maximum <= 3, "Internal corner lighting jumps along the nearest-edge medial diagonal, forming a triangular facet.");
    Pass("MaterialRenderer_InternalBezelNormalsHaveNoDiagonalLightingSeam");
}

void TestHideRequestRemainsAsynchronous()
{
    llp::material::MaterialRenderer renderer;
    renderer.Show({});
    const auto started = std::chrono::steady_clock::now();
    renderer.Hide();
    const auto callerMicroseconds = std::chrono::duration_cast<std::chrono::microseconds>(
        std::chrono::steady_clock::now() - started).count();
    Require(callerMicroseconds < 5000,
        "Hide blocked the caller instead of signaling renderer cleanup.");
    Require(renderer.WaitUntilHiddenForTest(2000),
        "Renderer thread did not signal its hidden condition after asynchronous cleanup.");
    std::cout << "METRIC MaterialRenderer hideCallerUs=" << callerMicroseconds << "\n";
    Pass("MaterialRenderer_HideSignalsImmediatelyAndCleansOnRendererThread");
}
}

void TestLinearLightHalfResolutionBlurUsesActualGpuPixels()
{
    for(int dpi:{96,144,192})
    {
        const int width=128*dpi/96,height=width;
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width)*height*4);
        Require(LLP_MaterialRenderBlurPixels(dpi,1,14,width,height,pixels.data(),pixels.size())==0,"Production blur GPU checker probe failed.");
        const auto center=(static_cast<std::size_t>(height/2)*width+width/2)*4;
        std::cout<<"METRIC MaterialBlur dpi="<<dpi<<" red="<<static_cast<int>(pixels[center+2])<<" blue="<<static_cast<int>(pixels[center])<<"\n";
        Require(std::abs(static_cast<int>(pixels[center])-188)<=6 && std::abs(static_cast<int>(pixels[center+2])-188)<=6,
            "Saturated checker was averaged in encoded RGB rather than decoded linear light.");
        Require(LLP_MaterialRenderBlurPixels(dpi,3,14,width,height,pixels.data(),pixels.size())==0,"Production constant blur probe failed.");
        for(std::size_t p=0;p<pixels.size();p+=4)
        {
            if(std::abs(static_cast<int>(pixels[p])-211)>2 || std::abs(static_cast<int>(pixels[p+1])-123)>2
                || std::abs(static_cast<int>(pixels[p+2])-57)>2 || pixels[p+3]!=255)
                std::cout<<"BLUR_CONSTANT_BAD x="<<(p/4)%width<<" y="<<(p/4)/width<<" BGRA="<<static_cast<int>(pixels[p])<<","<<static_cast<int>(pixels[p+1])<<","<<static_cast<int>(pixels[p+2])<<","<<static_cast<int>(pixels[p+3])<<"\n";
            Require(std::abs(static_cast<int>(pixels[p])-211)<=2 && std::abs(static_cast<int>(pixels[p+1])-123)<=2
                && std::abs(static_cast<int>(pixels[p+2])-57)<=2 && pixels[p+3]==255,"Blur lost constant color or valid-edge coverage.");
        }
    }
    Pass("MaterialRenderer_LinearLightHalfResolutionBlurActualPixels");
}

void TestAuxiliaryEllipsisIsCenteredWithRealOpaqueCores()
{
    for(int dpi:{96,144,192})
    {
    const int width=140*dpi/96,height=100*dpi/96;
    llp::material::SceneSnapshot scene;scene.generation=71;scene.policy=llp::adaptive::ResolvePolicy({});
    scene.policy.text={255,255,255};scene.policy.focusText={255,255,255};
    scene.metrics.dpi=dpi;scene.metrics.searchFontPx=24*dpi/96;scene.metrics.tileFontPx=15*dpi/96;
    scene.auxiliary={{30*dpi/96,30*dpi/96,110*dpi/96,66*dpi/96},L"...",false};
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width)*height*4);
    Require(LLP_MaterialRenderSceneContentPixels(&scene,width,height,pixels.data(),pixels.size())==0,"Production auxiliary coverage failed.");
    int cores=0;double sumY=0;
    for(int y=scene.auxiliary.bounds.top;y<scene.auxiliary.bounds.bottom;++y)
        for(int x=scene.auxiliary.bounds.left;x<scene.auxiliary.bounds.right;++x)
    {
        const auto p=(y*width+x)*4;
        if(pixels[p+3]>=254 && pixels[p]>=250 && pixels[p+1]>=250 && pixels[p+2]>=250){++cores;sumY+=y+.5;}
    }
    const double center=48.0*dpi/96;
    std::cout<<"METRIC MaterialAuxiliary dpi="<<dpi<<" opaqueCores="<<cores<<" centroidY="<<(cores?sumY/cores:0)<<" expectedY="<<center<<"\n";
    Require(cores>=8 && std::abs(sumY/cores-center)<=.51,"Actual auxiliary ellipsis is not vertically centered or lacks readable opaque cores.");
    }
    Pass("MaterialRenderer_AuxiliaryEllipsisCenteredActualCoverage");
}

void TestKawaseKernelSpreadAndLevelBoundaryAreMeasured()
{
    const auto decode=[](int byte){const double c=byte/255.0;return c<=.04045?c/12.92:std::pow((c+.055)/1.055,2.4);};
    std::array<double,5> sigmas{};
    std::size_t sample=0;
    // At radius14DIP, 164/165DPI straddle the old physical24px topology
    // boundary. This is a default-profile regression, not a continuity
    // guarantee for arbitrary logical radii.
    for(int dpi:{96,144,164,165,192})
    {
        const int width=256*dpi/96;
        const auto moment=[&](float radius){
            std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width)*width*4);
            Require(LLP_MaterialRenderBlurPixels(dpi,2,radius,width,width,pixels.data(),pixels.size())==0,"Actual blur step probe failed.");
            double mass=0,first=0,second=0;
            // Differentiate a full-coverage step. A one-texel impulse aliases in
            // a downsample pyramid and cannot identify its low-frequency spread.
            for(int x=1;x<width;++x){const auto p=(static_cast<std::size_t>(width/2)*width+x)*4;
                const double weight=decode(pixels[p])-decode(pixels[p-4]),offset=x-width/2;
                Require(weight>=-1e-8,"Positive blur kernel introduced a nonmonotonic step edge.");
                mass+=weight;first+=weight*offset;second+=weight*offset*offset;}
            std::cout<<"METRIC MaterialBlurStep dpi="<<dpi<<" radiusDip="<<radius<<" edgeMass="<<mass<<"\n";
            Require(std::abs(mass-1)<.01,"Blur step did not preserve black/white source endpoints.");
            return std::sqrt(std::max(0.0,second/mass-std::pow(first/mass,2)))*96/dpi;
        };
        const double sigma=moment(14);
        sigmas[sample++]=sigma;
        std::cout<<"METRIC MaterialBlurMoment dpi="<<dpi<<" sigmaDip="<<sigma<<"\n";
        Require(sigma>5 && sigma<10,"14DIP dual-filter radius retained the old overly-wide Gaussian footprint.");
    }
    const double minimum=std::min({sigmas[0],sigmas[1],sigmas[4]}),maximum=std::max({sigmas[0],sigmas[1],sigmas[4]});
    std::cout<<"METRIC MaterialBlurDefault spread="<<maximum/minimum-1<<" oldBoundaryRatio="<<std::max(sigmas[2],sigmas[3])/std::min(sigmas[2],sigmas[3])<<"\n";
    Require(maximum/minimum<=1.05,"Default14DIP blur effective spread changes by more than5% across DPI.");
    Require(std::max(sigmas[2],sigmas[3])/std::min(sigmas[2],sigmas[3])<=1.03,
        "Default14DIP blur jumps at the old physical24px topology boundary.");
    Require(std::abs(sigmas[1]-7.69393)<.15,"Default14DIP calibration changed the retained144DPI control profile.");
    Pass("MaterialRenderer_KawaseActualKernelSpreadAndLevelBoundary");
}

void TestSharpDispersionDecodesTexelsBeforeInterpolation()
{
    for(int dpi:{96,144,192})
    {
        const int width=128*dpi/96;
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width)*width*4);
        Require(LLP_MaterialRenderBlurPixels(dpi,4,14,width,width,pixels.data(),pixels.size())==0,"Sharp half-texel production probe failed.");
        const auto p=(static_cast<std::size_t>(width/2)*width+width/2+1)*4;
        std::cout<<"METRIC MaterialSharp dpi="<<dpi<<" blue="<<static_cast<int>(pixels[p])<<" red="<<static_cast<int>(pixels[p+2])<<"\n";
        Require(std::abs(static_cast<int>(pixels[p])-188)<=3 && std::abs(static_cast<int>(pixels[p+2])-188)<=3,
            "Sharp dispersion interpolated encoded UNORM texels instead of linear light.");
    }
    Pass("MaterialRenderer_SharpDispersionDecodeBeforeInterpolation");
}

void TestOpticalShoulderHasNarrowMeasuredEnvelope()
{
    const auto decode=[](int byte){const double c=byte/255.0;return c<=.04045?c/12.92:std::pow((c+.055)/1.055,2.4);};
    for(int dpi:{96,144,192})
    {
        const int width=980*dpi/96,height=720*dpi/96;
        std::vector<std::uint8_t> lit(static_cast<std::size_t>(width)*height*4),unlit(lit.size());
        Require(LLP_MaterialRenderOpticsPixels(dpi,0,34,lit.data(),lit.size())==0
            && LLP_MaterialRenderOpticsPixels(dpi,0,35,unlit.data(),unlit.size())==0,"Measured shoulder shader probe failed.");
        const auto delta=[&](double insetDip){const int x=width-1-static_cast<int>(insetDip*dpi/96),y=height/2;
            const auto p=(static_cast<std::size_t>(y)*width+x)*4;double sum=0;
            for(int c=0;c<3;++c)sum+=std::abs(decode(lit[p+c])-decode(unlit[p+c]));return sum;};
        const double outer=delta(10),half=delta(54),ratio=half/outer;
        std::cout<<"METRIC MaterialShoulder dpi="<<dpi<<" outerDelta="<<outer<<" halfDelta="<<half<<" ratio="<<ratio<<"\n";
        Require(outer>.02 && ratio<.25,"Optical shoulder spreads a broad half-bezel glow instead of an edge-local highlight.");
    }
    Pass("MaterialRenderer_NarrowOpticalShoulderActualPixels");
}

void TestCurvedMainBodyReflectionAndLightingOffIdentity()
{
    for (int dpi : {96, 144, 192})
    {
        const int width = 980*dpi/96, height = 720*dpi/96;
        std::vector<std::uint8_t> lit(static_cast<std::size_t>(width)*height*4), unlit(lit.size());
        Require(LLP_MaterialRenderOpticsPixels(dpi,0,58,lit.data(),lit.size()) == 0
            && LLP_MaterialRenderOpticsPixels(dpi,0,59,unlit.data(),unlit.size()) == 0,
            "Actual curved-body lighting pair failed.");
        for (std::size_t p=0; p<unlit.size(); p+=4)
            Require(unlit[p] == 128 && unlit[p+1] == 128 && unlit[p+2] == 128 && unlit[p+3] == 255,
                "Lighting-off curved slab must preserve every constant source texel, including corners.");
        const auto green = [&](double x, double y) {
            return lit[(static_cast<std::size_t>(height*y)*width+static_cast<int>(width*x))*4+1];
        };
        // These points are well beyond the bezel: the existing thin shoulder
        // cannot satisfy this broad interior reflection or its spatial gradient.
        const int toward = green(.70,.30), away = green(.30,.70), center = green(.50,.50);
        const int rim = lit[(static_cast<std::size_t>(height-1)*width+width/2)*4+1];
        const int inner = lit[(static_cast<std::size_t>(height-1-4*dpi/96)*width+width/2)*4+1];
        const int centerStep = std::abs(static_cast<int>(lit[(static_cast<std::size_t>(height/2)*width+width/2)*4+1])
            - static_cast<int>(lit[(static_cast<std::size_t>(height/2)*width+width/2-1)*4+1]));
        std::cout << "METRIC MaterialBodyLight dpi=" << dpi << " toward=" << toward << " away=" << away
            << " center=" << center << " centerStep=" << centerStep << " darkRim=" << rim << " inner=" << inner << "\n";
        Require(toward >= 133 && center >= 131 && toward-away >= 3,
            "Curved glass is missing a broad directional interior reflection cloud.");
        Require(away <= 129,
            "Interior reflection should form a local lobe, not brighten the entire far side of the slab.");
        Require(centerStep <= 1, "Body reflection has a center-normal seam instead of a continuous surface.");
        Require(rim < 116 && inner-rim >= 8,
            "Curved glass needs a thin dark silhouette, not uniform whole-surface dimming.");
    }
    Pass("MaterialRenderer_CurvedBodyReflectionAndLightingOffIdentity");
}

void TestReflectionRetainsLargeBackdropForms(const char* outputPrefix = nullptr)
{
    for (int dpi : {96, 144, 192})
    {
        const int width = 640*dpi/96, height = 360*dpi/96;
        std::array<std::vector<std::uint8_t>, 2> frames;
        for (int state = 0; state < 2; ++state)
        {
            auto& pixels = frames[state];
            pixels.resize(static_cast<std::size_t>(width)*height*4);
            Require(LLP_MaterialRenderOpticsPixels(dpi,0,60+state,pixels.data(),pixels.size()) == 0,
                "Large-form paired backdrop could not render the real optical/blur graph.");
            if (outputPrefix)
            {
                std::ofstream output(std::string(outputPrefix)+"-"+std::to_string(dpi)+"-"+(state ? "unlit" : "lit")+".bgra",std::ios::binary);
                output.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
                Require(output.good(), "Could not retain full-frame large-form evidence.");
            }
        }
        const auto green = [&](int state, double u, double v) {
            return static_cast<int>(frames[state][(static_cast<std::size_t>(height*v)*width+static_cast<int>(width*u))*4+1]);
        };
        const int dark = green(0,.28,.46), gray = green(0,.76,.42), white = green(0,.50,.86);
        std::cout << "METRIC MaterialReflectionForms dpi=" << dpi << " litDark=" << dark
            << " unlitDark=" << green(1,.28,.46) << " litGray=" << gray << " litWhite=" << white << "\n";
        Require(green(1,.28,.46) < 45 && dark < 95 && gray > 140 && gray < 205 && white > 225,
            "Reflection erased the transmitted dark/gray volume or obscured the clear backdrop.");
        Require(dark >= green(1,.28,.46) && dark - green(1,.28,.46) < 55,
            "Dark-region reflection must remain bounded rather than becoming white fog.");
    }
    Pass("MaterialRenderer_ReflectionRetainsActualLargeBackdropForms");
}

void TestHalfBlurCropRotationAtlasAndOddDimensions()
{
    for(int dpi:{96,144,192})for(int rotation:{0,1,2,3})for(int mode:{28,29})
    {
        const int width=321*dpi/96,height=(mode==29?241:240)*dpi/96;
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width)*height*4);
        Require(LLP_MaterialRenderOpticsPixels(dpi,rotation,mode,pixels.data(),pixels.size())==0,"Actual half-linear optical crop/rotation/atlas probe failed.");
        const auto center=(static_cast<std::size_t>(height/2)*width+width/2)*4;
        Require(std::abs(static_cast<int>(pixels[center])-24)<=2
            && std::abs(static_cast<int>(pixels[center+1])-112)<=4
            && std::abs(static_cast<int>(pixels[center+2])-112)<=4,"Half-resolution source coordinates lost the original far crop center.");
        for(std::size_t p=0;p<pixels.size();p+=4)Require(pixels[p+3]==255 && std::abs(static_cast<int>(pixels[p])-24)<=2,
            "Half-resolution ROI or edge-clamp introduced transparent/black source padding.");
        std::cout<<"METRIC MaterialHalfCrop dpi="<<dpi<<" rotation="<<rotation<<" viewport="<<width<<"x"<<height<<" center="<<static_cast<int>(pixels[center+2])<<","<<static_cast<int>(pixels[center+1])<<"\n";
    }
    Pass("MaterialRenderer_HalfLinearBlurFarCropOddRotationAndAtlas");
}

void TestAuxiliaryPressIsComponentLocalInActualShader()
{
    for(int dpi:{96,144,192})
    {
        const int width=320*dpi/96,height=240*dpi/96;
        std::vector<std::uint8_t> pressed(static_cast<std::size_t>(width)*height*4),released(pressed.size());
        Require(LLP_MaterialRenderOpticsPixels(dpi,0,30,pressed.data(),pressed.size())==0
            && LLP_MaterialRenderOpticsPixels(dpi,0,31,released.data(),released.size())==0,"Actual auxiliary optical press probe failed.");
        int changed=0,leaked=0;
        for(int y=0;y<height;++y)for(int x=0;x<width;++x)
        {
            const auto p=(static_cast<std::size_t>(y)*width+x)*4;
            if(pressed[p]==released[p]&&pressed[p+1]==released[p+1]&&pressed[p+2]==released[p+2])continue;
            const bool inside=x>=100*dpi/96&&x<220*dpi/96&&y>=200*dpi/96&&y<235*dpi/96;
            if(inside)++changed;else++leaked;
        }
        std::cout<<"METRIC MaterialAuxiliaryPress dpi="<<dpi<<" changed="<<changed<<" leaked="<<leaked<<"\n";
        Require(changed>=8&&leaked==0,"Auxiliary optical press is absent or leaks to another component.");
    }
    Pass("MaterialRenderer_AuxiliaryOpticsPressIsComponentLocal");
}

void TestCoolGlintsAndDarkFocusUseActualCompositeContrast()
{
    for(int dpi:{96,144,192})for(int backdrop:{0,20,235,256})for(int direction:{0,1})
    {
        const int width=980*dpi/96,height=720*dpi/96;
        const auto scaled=[dpi](llp::geometry::Rect r){return llp::geometry::Rect{r.left*dpi/96,r.top*dpi/96,r.right*dpi/96,r.bottom*dpi/96};};
        llp::material::SceneSnapshot scene;scene.generation=81;scene.policy=llp::adaptive::ResolvePolicy({});
        scene.metrics.dpi=dpi;scene.metrics.cornerRadiusPx=34*dpi/96;scene.metrics.tileFontPx=15*dpi/96;scene.metrics.searchFontPx=26*dpi/96;
        scene.metrics.search=scaled({64,26,916,76});scene.metrics.searchText=scaled({78,34,902,66});
        scene.metrics.contentClip=scaled({64,100,916,648});
        scene.items.push_back({scaled({64,114,192,242}),L"Flow Beta",L"",nullptr,true,false});
        scene.auxiliary={scaled({450,664,530,702}),L"...",true};
        llp::material::ContentPresentationEvidence ink;
        std::vector<std::uint8_t> actual(static_cast<std::size_t>(width)*height*4),mask(actual.size());
        Require(LLP_MaterialRenderAdaptiveCompositeAtLight(&scene,backdrop,width,height,direction?width:0,0,
            actual.data(),actual.size(),&ink)==0,"Production glint material/overlay/content probe failed.");
        auto coverage=ink;coverage.focusRim.foreground=coverage.auxiliaryRim.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene,&coverage,width,height,mask.data(),mask.size())==0,"Actual rim identity coverage failed.");
        for(int region=0;region<2;++region)
        {
            const auto bounds=region?scene.auxiliary.bounds:scene.items[0].bounds;
            const bool protectedInk=region?ink.auxiliaryRim.haloEnabled:ink.focusRim.haloEnabled;
            int cores=0,unpaired=0;double minimum=100;
            for(int y=std::max(0,bounds.top-4*dpi/96);y<std::min(height,bounds.bottom+4*dpi/96);++y)
                for(int x=std::max(0,bounds.left-4*dpi/96);x<std::min(width,bounds.right+4*dpi/96);++x)
                {
                    const auto p=(static_cast<std::size_t>(y)*width+x)*4;
                    if(mask[p+3]<254||mask[p]<254||mask[p+1]<254||mask[p+2]<254)continue;
                    ++cores;int best=100000,neighborCount=0;
                    std::array<int,169> neighbors={};
                    for(int dy=-6;dy<=6;++dy)for(int dx=-6;dx<=6;++dx)
                    {
                        const int nx=x+dx,ny=y+dy,dist=dx*dx+dy*dy;
                        if(!dist||nx<0||nx>=width||ny<0||ny>=height||dist>best)continue;
                        const int q=(ny*width+nx)*4;
                        const bool eligible=protectedInk ? mask[q+3]>=191&&mask[q]<=5&&mask[q+1]<=5&&mask[q+2]<=5 : mask[q+3]==0;
                        if(eligible){if(dist<best)neighborCount=0;best=dist;neighbors[neighborCount++]=q;}
                    }
                    if(!neighborCount){++unpaired;continue;}
                    const auto foreground=region?ink.auxiliaryRim.foreground:ink.focusRim.foreground;
                    Require(std::abs(actual[p+2]-foreground.red)<=2&&std::abs(actual[p+1]-foreground.green)<=2
                        &&std::abs(actual[p]-foreground.blue)<=2,"Actual rim core was covered or differs from committed ink.");
                    for(int n=0;n<neighborCount;++n){const int neighbor=neighbors[n];
                        minimum=std::min(minimum,llp::adaptive::ContrastRatio({actual[p+2],actual[p+1],actual[p]},
                            {actual[neighbor+2],actual[neighbor+1],actual[neighbor]}));}
                }
            std::cout<<"METRIC MaterialGlint dpi="<<dpi<<" backdrop="<<backdrop<<" direction="<<direction<<" auxiliary="<<region<<" halo="<<protectedInk<<" cores="<<cores<<" unpaired="<<unpaired<<" minimum="<<minimum<<"\n";
            Require(cores>=8&&unpaired==0&&minimum>=3,"Every actual focused rim core must retain3 against real glint/background or protective halo.");
        }
        coverage=ink;coverage.search.foreground=coverage.auxiliaryText.foreground={255,255,255};
        for(auto& caption:coverage.captions)caption.ink.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneContentPixelsWithInk(&scene,&coverage,width,height,mask.data(),mask.size())==0,
            "Actual auxiliary glyph identity coverage failed.");
        int glyphCores=0,unpaired=0;double minimum=100;
        const auto bounds=scene.auxiliary.bounds;
        for(int y=bounds.top;y<bounds.bottom;++y)for(int x=bounds.left;x<bounds.right;++x)
        {
            const auto p=(static_cast<std::size_t>(y)*width+x)*4;
            if(mask[p+3]<254||mask[p]<254||mask[p+1]<254||mask[p+2]<254)continue;
            ++glyphCores;int best=100000,neighborCount=0;
            std::array<int,169> neighbors={};
            for(int dy=-6;dy<=6;++dy)for(int dx=-6;dx<=6;++dx){const int nx=x+dx,ny=y+dy,dist=dx*dx+dy*dy;
                if(!dist||nx<0||nx>=width||ny<0||ny>=height||dist>best)continue;
                const int q=(ny*width+nx)*4;
                const bool eligible=ink.auxiliaryText.haloEnabled ? mask[q+3]>=191&&mask[q]<=5&&mask[q+1]<=5&&mask[q+2]<=5 : mask[q+3]==0;
                if(eligible){if(dist<best)neighborCount=0;best=dist;neighbors[neighborCount++]=q;}}
            if(!neighborCount){++unpaired;continue;}
            const auto foreground=ink.auxiliaryText.foreground;
            Require(std::abs(actual[p+2]-foreground.red)<=2&&std::abs(actual[p+1]-foreground.green)<=2
                &&std::abs(actual[p]-foreground.blue)<=2,"Actual auxiliary glyph differs from committed ink.");
            for(int n=0;n<neighborCount;++n){const int neighbor=neighbors[n];
                minimum=std::min(minimum,llp::adaptive::ContrastRatio({actual[p+2],actual[p+1],actual[p]},
                    {actual[neighbor+2],actual[neighbor+1],actual[neighbor]}));}
        }
        std::cout<<"METRIC MaterialAuxiliaryGlyph dpi="<<dpi<<" backdrop="<<backdrop<<" cores="<<glyphCores<<" unpaired="<<unpaired<<" minimum="<<minimum<<"\n";
        Require(glyphCores>=8&&unpaired==0&&minimum>=4.5,"Every actual auxiliary glyph core must retain4.5 against its true composed neighbor.");
    }
    Pass("MaterialRenderer_CoolAndBlackGlintsActualFocusedRimContrast");
}

namespace
{
ActualInkContrast MeasureActualInkTiedNeighbors(const std::vector<std::uint8_t>& actual,
    const std::vector<std::uint8_t>& mask,int width,int height,llp::geometry::Rect bounds,
    llp::material::InkStyle ink)
{
    ActualInkContrast result;
    for(int y=std::max(0,bounds.top);y<std::min(height,bounds.bottom);++y)
        for(int x=std::max(0,bounds.left);x<std::min(width,bounds.right);++x)
        {
            const auto p=(static_cast<std::size_t>(y)*width+x)*4;
            if(mask[p+3]<254||mask[p]<254||mask[p+1]<254||mask[p+2]<254)continue;
            ++result.cores;
            if(std::abs(actual[p+2]-ink.foreground.red)>2||std::abs(actual[p+1]-ink.foreground.green)>2
                ||std::abs(actual[p]-ink.foreground.blue)>2)++result.wrongForeground;
            int best=100000,count=0;std::array<int,169> neighbors={};
            for(int dy=-6;dy<=6;++dy)for(int dx=-6;dx<=6;++dx){const int nx=x+dx,ny=y+dy,distance=dx*dx+dy*dy;
                if(!distance||distance>best||nx<0||nx>=width||ny<0||ny>=height)continue;
                const int q=(ny*width+nx)*4;
                const bool eligible=ink.haloEnabled ? mask[q+3]>=191&&mask[q]<=1&&mask[q+1]<=1&&mask[q+2]<=1 : mask[q+3]<=1;
                if(eligible){if(distance<best)count=0;best=distance;neighbors[count++]=q;}}
            if(!count){++result.unpaired;continue;}
            for(int n=0;n<count;++n){const int q=neighbors[n];result.minimum=std::min(result.minimum,
                llp::adaptive::ContrastRatio({actual[p+2],actual[p+1],actual[p]}, {actual[q+2],actual[q+1],actual[q]}));}
        }
    // Independently check every immediate contour in the reverse direction.
    // All equally near opaque cores count, not just a favourable first match.
    for(int y=std::max(0,bounds.top);y<std::min(height,bounds.bottom);++y)
        for(int x=std::max(0,bounds.left);x<std::min(width,bounds.right);++x)
        {
            const int p=(y*width+x)*4;
            bool eligible=ink.haloEnabled ? mask[p+3]>=191&&mask[p]<=1&&mask[p+1]<=1&&mask[p+2]<=1 : mask[p+3]<=1;
            if(eligible&&!ink.haloEnabled)
            {
                eligible=false;
                for(int dy=-1;dy<=1;++dy)for(int dx=-1;dx<=1;++dx)
                {
                    const int nx=x+dx,ny=y+dy;
                    if(nx>=bounds.left&&nx<bounds.right&&ny>=bounds.top&&ny<bounds.bottom&&nx>=0&&nx<width&&ny>=0&&ny<height
                        &&mask[(ny*width+nx)*4+3]>1)eligible=true;
                }
            }
            if(!eligible)continue;
            ++result.contours;int best=100000,count=0;std::array<int,169> cores={};
            for(int dy=-6;dy<=6;++dy)for(int dx=-6;dx<=6;++dx)
            {
                const int nx=x+dx,ny=y+dy,distance=dx*dx+dy*dy;
                if(distance>36||distance>best||nx<bounds.left||nx>=bounds.right||ny<bounds.top||ny>=bounds.bottom
                    ||nx<0||nx>=width||ny<0||ny>=height)continue;
                const int q=(ny*width+nx)*4;
                if(mask[q+3]>=254&&mask[q]>=254&&mask[q+1]>=254&&mask[q+2]>=254)
                {if(distance<best)count=0;best=distance;cores[count++]=q;}
            }
            if(!count){if(result.unpairedContours<4)std::cout<<"UNPAIRED_CONTOUR x="<<x<<" y="<<y<<"\n";++result.unpairedContours;continue;}
            for(int n=0;n<count;++n){const int q=cores[n];result.minimum=std::min(result.minimum,
                llp::adaptive::ContrastRatio({actual[p+2],actual[p+1],actual[p]}, {actual[q+2],actual[q+1],actual[q]}));}
        }
    return result;
}

llp::material::SceneSnapshot FullInkScene(int dpi)
{
    const auto scaled=[dpi](llp::geometry::Rect r){return llp::geometry::Rect{r.left*dpi/96,r.top*dpi/96,r.right*dpi/96,r.bottom*dpi/96};};
    llp::material::SceneSnapshot scene;scene.generation=91;scene.policy=llp::adaptive::ResolvePolicy({});
    scene.metrics.dpi=dpi;scene.metrics.cornerRadiusPx=34*dpi/96;scene.metrics.tileFontPx=(15*dpi+95)/96;scene.metrics.searchFontPx=26*dpi/96;
    scene.metrics.search=scaled({68,34,912,84});scene.metrics.searchText=scaled({90,34,890,84});
    scene.metrics.contentClip=scaled({68,100,912,648});scene.search.displayText=L"Flow";
    scene.items.push_back({scaled({68,114,196,242}),L"Flow Beta",L"",nullptr,true,false});
    scene.items.push_back({scaled({212,114,340,242}),L"Flow Alpha",L"",nullptr,false,false});
    scene.auxiliary={scaled({904,660,952,700}),L"...",false};
    return scene;
}

void TestFullCoolLayoutUsesCleanInkWithActualContrast(bool diagnostic=false,bool shortRangeProbe=false)
{
    for(int dpi:{96,144,192})for(int location:{0,1})for(int phase:{0,1,2})for(int direction:{-1,0,1})
    {
        if(shortRangeProbe&&(dpi==96||location==0||phase!=0||direction!=-1))continue;
        const int width=980*dpi/96,height=720*dpi/96;
        const int sourceLeft=location==0?417:dpi==96?662:dpi==144?417:0;
        const int sourceTop=location==0?96:dpi==96?288:dpi==144?96:56;
        auto scene=FullInkScene(dpi);
        llp::material::ContentPresentationEvidence ink;
        std::array<float,192> sourceGrid={};
        std::vector<std::uint8_t> actual(static_cast<std::size_t>(width)*height*4),mask(actual.size());
        const float pointer=direction<0?-1.f:direction?static_cast<float>(width):0;
        Require(LLP_MaterialRenderFullCoolComposite(&scene,phase,width,height,sourceLeft,sourceTop,pointer,0,nullptr,actual.data(),actual.size(),&ink,sourceGrid.data())==0,
            "Actual full-layout monitor-field material composite failed.");
        std::uint64_t digest=1469598103934665603ull;for(auto value:actual)digest=(digest^value)*1099511628211ull;
        std::cout<<"METRIC FullCoolStyle dpi="<<dpi<<" phase="<<phase<<" direction="<<direction<<" location="<<location<<" source="<<sourceLeft<<","<<sourceTop<<" digest="<<digest
            <<" halos="<<ink.search.haloEnabled<<","<<ink.captions[0].ink.haloEnabled<<","<<ink.captions[1].ink.haloEnabled
            <<","<<ink.auxiliaryText.haloEnabled<<","<<ink.focusRim.haloEnabled<<"\n";
        if(diagnostic)
        {
            const auto range=[&](llp::geometry::Rect bounds,float target){float minimum=1,maximum=0;
                const float padding=(target>=4.5?8.f:4.f)*dpi/96.f;
                const float left=std::max(0.f,bounds.left-padding),right=std::min(static_cast<float>(width),bounds.right+padding);
                const float top=std::max(0.f,bounds.top-padding),bottom=std::min(static_cast<float>(height),bounds.bottom+padding);
                for(int row=-1;row<=12;++row)for(int col=-1;col<=16;++col)
                {
                    const float x=col<0?left:col==16?right:(col+.5f)*width/16,y=row<0?top:row==12?bottom:(row+.5f)*height/12;
                    if(x<left||x>right||y<top||y>bottom)continue;
                    const float gx=std::clamp(x*16/width-.5f,0.f,15.f),gy=std::clamp(y*12/height-.5f,0.f,11.f);
                    const int ix=static_cast<int>(gx),iy=static_cast<int>(gy),nx=std::min(ix+1,15),ny=std::min(iy+1,11);
                    const float fx=gx-ix,fy=gy-iy;
                    const float value=(sourceGrid[iy*16+ix]*(1-fx)+sourceGrid[iy*16+nx]*fx)*(1-fy)
                        +(sourceGrid[ny*16+ix]*(1-fx)+sourceGrid[ny*16+nx]*fx)*fy;
                    minimum=std::min(minimum,value);maximum=std::max(maximum,value);
                }
                std::cout<<"METRIC FullCoolReconstructedSourceEstimate target="<<target<<" minimum="<<minimum<<" maximum="<<maximum<<"\n";};
            range(scene.metrics.searchText,4.5f);range(scene.items[0].bounds,3.f);range(scene.auxiliary.bounds,4.5f);
            ink.search={{255,255,255},false};for(auto& caption:ink.captions)caption.ink={{255,255,255},false};
            ink.auxiliaryText={{0,0,0},false};ink.focusRim={{0,0,0},false};
            auto forced=ink;
            Require(LLP_MaterialRenderFullCoolComposite(&scene,phase,width,height,sourceLeft,sourceTop,pointer,0,&forced,actual.data(),actual.size(),&ink,nullptr)==0,
                "Forced clean-style diagnostic production draw failed.");
        }
        else
        {
            Require(!ink.search.haloEnabled&&!ink.captions[0].ink.haloEnabled&&!ink.captions[1].ink.haloEnabled
                &&(dpi==96&&location==0 || !ink.auxiliaryText.haloEnabled),
                "Full-layout actual-position cool material still renders outlined glyphs.");
            std::cout<<"GOAL FullCoolCleanFocus dpi="<<dpi<<" location="<<location<<" phase="<<phase<<" light="<<direction
                <<" achieved="<<!ink.focusRim.haloEnabled<<" (style goal, not contrast waiver)\n";
        }
        auto coverage=ink;coverage.search.foreground=coverage.auxiliaryText.foreground={255,255,255};
        for(auto& caption:coverage.captions)caption.ink.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneContentPixelsWithInk(&scene,&coverage,width,height,mask.data(),mask.size())==0,
            "Full-layout production glyph identity coverage failed.");
        std::array<llp::geometry::Rect,4> bounds={scene.metrics.searchText,scene.items[0].bounds,scene.items[1].bounds,scene.auxiliary.bounds};
        for(int region=0;region<4;++region)
        {
            if(region==1||region==2)bounds[region].top=bounds[region].bottom-std::max(36,scene.metrics.tileFontPx*2);
            const auto style=region==0?ink.search:region==3?ink.auxiliaryText:ink.captions[region-1].ink;
            const auto measured=MeasureActualInkTiedNeighbors(actual,mask,width,height,bounds[region],style);
            std::cout<<"METRIC FullCoolGlyph dpi="<<dpi<<" phase="<<phase<<" direction="<<direction<<" region="<<region
                <<" cores="<<measured.cores<<" unpaired="<<measured.unpaired<<" contours="<<measured.contours<<" unpairedContours="<<measured.unpairedContours<<" wrong="<<measured.wrongForeground<<" minimum="<<measured.minimum<<"\n";
            if(!diagnostic)Require(measured.cores>=8&&measured.unpaired==0&&measured.unpairedContours==0&&measured.wrongForeground==0&&measured.minimum>=4.5,
                "Clean actual full-layout glyph violates4.5, paired adjacency or declared foreground.");
        }
        coverage=ink;coverage.focusRim.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene,&coverage,width,height,mask.data(),mask.size())==0,
            "Full-layout production focused-rim identity coverage failed.");
        auto rimBounds=scene.items[0].bounds;
        const float offset=llp::material::ResolveFocusRasterOffsetPx(dpi);
        const float half=llp::material::ResolveFocusHaloWidthPx(dpi)*.5f;
        rimBounds={std::max(scene.metrics.contentClip.left,static_cast<int>(std::floor(rimBounds.left+offset-half))),
            std::max(scene.metrics.contentClip.top,static_cast<int>(std::floor(rimBounds.top+offset-half))),
            std::min(scene.metrics.contentClip.right,static_cast<int>(std::ceil(rimBounds.right+offset+half))),
            std::min(scene.metrics.contentClip.bottom,static_cast<int>(std::ceil(rimBounds.bottom+offset+half)))};
        const auto rim=MeasureActualInkTiedNeighbors(actual,mask,width,height,rimBounds,ink.focusRim);
        std::cout<<"METRIC FullCoolRim dpi="<<dpi<<" phase="<<phase<<" direction="<<direction<<" cores="<<rim.cores
            <<" unpaired="<<rim.unpaired<<" contours="<<rim.contours<<" unpairedContours="<<rim.unpairedContours<<" wrong="<<rim.wrongForeground<<" minimum="<<rim.minimum<<"\n";
        if(!diagnostic)Require(rim.cores>=8&&rim.unpaired==0&&rim.unpairedContours==0&&rim.wrongForeground==0&&rim.minimum>=3,
            "Single actual full-layout focused rim violates3, paired adjacency or declared foreground.");
    }
    if(!diagnostic)Pass("MaterialRenderer_FullMonitorCoolCleanGlyphAndActualFocusContrast");
}

void TestFullInkContrastOracleRejectsWeakTiesAndMissingAdjacency()
{
    const int width=9,height=9;std::vector<std::uint8_t> actual(width*height*4,0),mask(actual.size(),128);
    const auto pixel=[&](std::vector<std::uint8_t>& image,int x,int y,std::array<std::uint8_t,4> color)
        {std::copy(color.begin(),color.end(),image.begin()+(y*width+x)*4);};
    pixel(mask,4,4,{255,255,255,255});pixel(actual,4,4,{255,255,255,255});
    pixel(mask,3,4,{0,0,0,0});pixel(mask,5,4,{0,0,0,0});
    pixel(actual,3,4,{0,0,0,255});pixel(actual,5,4,{235,235,235,255});
    auto measured=MeasureActualInkTiedNeighbors(actual,mask,width,height,{2,3,7,6},{{255,255,255},false});
    Require(measured.cores==1&&measured.contours==2&&measured.unpaired==0&&measured.unpairedContours==0
        &&measured.minimum<1.3,"The unfavourable equal-distance neighbour must fail both-direction actual contrast.");
    pixel(mask,3,4,{0,0,0,128});pixel(mask,5,4,{0,0,0,128});
    measured=MeasureActualInkTiedNeighbors(actual,mask,width,height,{2,3,7,6},{{255,255,255},false});
    Require(measured.unpaired==1,"Missing true transparent glyph adjacency must fail closed.");
    pixel(actual,4,4,{0,0,0,255});
    measured=MeasureActualInkTiedNeighbors(actual,mask,width,height,{2,3,7,6},{{255,255,255},false});
    Require(measured.wrongForeground==1,"Coverage identity cannot excuse a different actual core RGB.");
    Require(LLP_MaterialLocalInkJumpGuardForTest(.079f)==0&&LLP_MaterialLocalInkJumpGuardForTest(.081f)==1,
        "Observed neighbouring grid jumps must preserve protection above the confidence boundary, not unconditionally disable clean ink.");
    Pass("MaterialRenderer_FullInkOracleRejectsWeakTiesMissingAdjacencyAndWrongRgb");
}

void TestFullLayoutFlatAndMixedInkRetainsActualContrast()
{
    for(int dpi:{96,144,192})for(int backdrop:{0,20,92,94,95,96,128,235,255,256,260})for(int light:{0,1})
    {
        const int width=980*dpi/96,height=720*dpi/96;auto scene=FullInkScene(dpi);
        llp::material::ContentPresentationEvidence ink;
        std::vector<std::uint8_t> actual(static_cast<std::size_t>(width)*height*4),mask(actual.size());
        Require(LLP_MaterialRenderAdaptiveCompositeAtLight(&scene,backdrop,width,height,light?width:0,0,
            actual.data(),actual.size(),&ink)==0,"Actual full-layout flat/mixed material render failed.");
        auto coverage=ink;coverage.search.foreground=coverage.auxiliaryText.foreground={255,255,255};
        for(auto& caption:coverage.captions)caption.ink.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneContentPixelsWithInk(&scene,&coverage,width,height,mask.data(),mask.size())==0,
            "Flat/mixed actual glyph identity coverage failed.");
        std::array<llp::geometry::Rect,4> bounds={scene.metrics.searchText,scene.items[0].bounds,scene.items[1].bounds,scene.auxiliary.bounds};
        for(int region=0;region<4;++region)
        {
            if(region==1||region==2)bounds[region].top=bounds[region].bottom-std::max(36,scene.metrics.tileFontPx*2);
            const auto style=region==0?ink.search:region==3?ink.auxiliaryText:ink.captions[region-1].ink;
            const auto measured=MeasureActualInkTiedNeighbors(actual,mask,width,height,bounds[region],style);
            std::cout<<"METRIC FullOtherGlyph dpi="<<dpi<<" backdrop="<<backdrop<<" light="<<light<<" region="<<region
                <<" halo="<<style.haloEnabled<<" minimum="<<measured.minimum<<" unpaired="<<measured.unpaired<<","<<measured.unpairedContours<<"\n";
            Require(measured.cores>=8&&measured.unpaired==0&&measured.unpairedContours==0&&measured.wrongForeground==0&&measured.minimum>=4.5,
                "A full-layout flat/mixed glyph must preserve actual4.5 and complete bidirectional adjacency.");
        }
        coverage=ink;coverage.focusRim.foreground={255,255,255};
        Require(LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene,&coverage,width,height,mask.data(),mask.size())==0,
            "Flat/mixed production rim identity coverage failed.");
        auto rimBounds=scene.items[0].bounds;const float offset=llp::material::ResolveFocusRasterOffsetPx(dpi),half=llp::material::ResolveFocusHaloWidthPx(dpi)*.5f;
        rimBounds={std::max(scene.metrics.contentClip.left,static_cast<int>(std::floor(rimBounds.left+offset-half))),
            std::max(scene.metrics.contentClip.top,static_cast<int>(std::floor(rimBounds.top+offset-half))),
            std::min(scene.metrics.contentClip.right,static_cast<int>(std::ceil(rimBounds.right+offset+half))),
            std::min(scene.metrics.contentClip.bottom,static_cast<int>(std::ceil(rimBounds.bottom+offset+half)))};
        const auto rim=MeasureActualInkTiedNeighbors(actual,mask,width,height,rimBounds,ink.focusRim);
        std::cout<<"METRIC FullOtherRim dpi="<<dpi<<" backdrop="<<backdrop<<" light="<<light<<" halo="<<ink.focusRim.haloEnabled
            <<" minimum="<<rim.minimum<<" unpaired="<<rim.unpaired<<","<<rim.unpairedContours<<"\n";
        Require(rim.cores>=8&&rim.unpaired==0&&rim.unpairedContours==0&&rim.wrongForeground==0&&rim.minimum>=3,
            "Single or protected full-layout rim must preserve actual3 and complete bidirectional adjacency.");
    }
    Pass("MaterialRenderer_FullFlatMixedLayoutActualGlyphAndFocusContrast");
}

void TestDesktopBitmapWrapperReusePreservesSameTextureSourceFreshness()
{
    for (const int dpi : {96, 144, 192})
    {
        // A/B uses the same current shader, scene and changing desktop source.
        // Raw source readback preserves the identity check; every cached material
        // frame must separately match a fresh-wrapper full-BGRA reference exactly.
        // Each digest covers the 24 cached frames plus the promoted frame only.
        std::array<std::array<std::int64_t, 18>, 2> results = {};
        for (const int explicitLayer : {1, 0})
        {
            auto& values = results[explicitLayer];
            Require(LLP_MaterialRunDesktopBitmapReuse(dpi, explicitLayer, values.data(), values.size()) == 0,
                "Actual desktop bitmap reuse/source-freshness fixture failed.");
            std::cout << "METRIC DesktopBitmapReuse dpi=" << dpi
                << " layer=" << (explicitLayer ? "explicit" : "automatic")
                << " cachedDrawMaterialCalls=" << values[0]
                << " freshReferenceDrawMaterialCalls=" << values[11]
                << " totalDrawMaterialCallsIncludingPromotion=" << values[0] + values[11] + 1
                << " rawDesktopCreateBitmapFromDxgiSurfaceCalls=" << values[1]
                << " cachedWrapperCreates=" << values[16]
                << " freshReferenceWrapperCreates=" << values[9]
                << " rawBrightSourceCenterRed=" << values[2]
                << " rawChangedDarkSourceCenterRed=" << values[3]
                << " rawChangedGraySourceCenterRed=" << values[4]
                << " rawSourceReadbacks=" << values[17]
                << " allRawSourcePixelsMatchUpload=" << values[5]
                << " litBrightCenterRed=" << values[12]
                << " litChangedDarkCenterRed=" << values[13]
                << " litChangedGrayCenterRed=" << values[14]
                << " all24CachedFramesMatchFreshFullBGRA=" << values[10]
                << " maxCachedVsFreshByteError=" << values[15]
                << " promotedEvidenceReusesWrapperAndMatchesLastFullBGRA=" << values[6]
                << " explicitMaterialLayerCreates=" << values[7]
                << " all25CachedAndPromotedReadbackPixelDigest=" << static_cast<std::uint64_t>(values[8]) << "\n";
            Require(values[0] == 24,
                "Desktop reuse fixture must complete all 24 actual DrawMaterial draws.");
            Require(values[1] == 25 && values[9] == 24 && values[16] == 1
                    && values[1] - values[9] == values[16],
                "Actual wrapper calls must be one cached wrapper plus 24 fresh reference wrappers.");
            Require(values[2] >= 230 && values[2] <= 255,
                "Raw GPU desktop texture did not preserve the bright uploaded source center.");
            Require(values[3] >= 0 && values[3] <= 22,
                "Raw GPU desktop texture did not preserve the updated dark uploaded source center.");
            Require(values[4] >= 124 && values[4] <= 130,
                "Raw GPU desktop texture did not preserve the updated gray uploaded source center.");
            Require(values[5] == 1 && values[17] == 3,
                "Every BGRA byte of all three actual GPU source readbacks must match its upload.");
            Require(values[10] == 1 && values[11] == 24 && values[15] == 0,
                "Every cached material frame must match its same-input fresh-wrapper reference byte for byte.");
            Require(values[12] - values[13] > 100 && values[14] > values[13]
                    && values[14] < values[12],
                "Lit material output must respond distinctly to bright, dark and gray texture updates.");
            Require(values[6] == 1,
                "Promotion must reuse the cached wrapper and preserve the last same-input complete material frame.");
            Require(values[7] == (explicitLayer ? 49 : 0),
                "Explicit layers must create 49 layers for 24 cached, 24 fresh and one promoted draw; automatic layers create none.");
        }
        Require(results[0][8] == results[1][8],
            "Automatic and explicit layers changed clipped BGRA readback pixels under identical current inputs.");
    }
    Pass("MaterialRenderer_DesktopBitmapWrapperReusePreservesSameTextureSourceFreshness");
}

void TestDefaultMainCornerRayDirectionsMatchPinnedRasterLiterals()
{
    // Independent CPU targets from corner-coordinate-oracle.mjs --literals,
    // pinned42f435480bc9dfc6b548928f451cf6475a84a4e6. All positions are
    // inside the curved mask, have no scalar/source clamp and avoid ramp seams.
    // This tests two-dimensional direction; clamped near-boundary behavior and
    // complete Metal/whole-window appearance are explicitly separate.
    constexpr std::array<int, 5> dpis = {96, 120, 144, 168, 192};
    struct Knot
    {
        int fixture;
        const char* region;
        int x, y, neutralX, neutralY;
        std::array<int, 3> expectedX, expectedY;
    };
    constexpr std::array<Knot, 30> knots = {{
        {0, "TL", 9, 20, 19, 41, {125, 121, 117}, {214, 212, 210}},
        {0, "TR", 970, 20, 149, 41, {43, 47, 51}, {214, 212, 210}},
        {0, "BL", 9, 699, 19, 119, {125, 121, 117}, {202, 204, 206}},
        {0, "BR", 970, 699, 149, 119, {43, 47, 51}, {202, 204, 206}},
        {0, "left-near-edge-valid", 5, 360, 11, 209, {72, 67, 61}, {209, 209, 209}},
        {0, "left-near-edge-valid", 6, 360, 13, 209, {116, 112, 107}, {209, 209, 209}},
        {1, "TL", 8, 33, 17, 67, {128, 124, 119}, {29, 28, 26}},
        {1, "TR", 1216, 33, 129, 67, {18, 22, 27}, {29, 28, 26}},
        {1, "BL", 8, 866, 17, 197, {128, 124, 119}, {235, 236, 238}},
        {1, "BR", 1216, 866, 129, 197, {18, 22, 27}, {235, 236, 238}},
        {1, "left-near-edge-valid", 4, 450, 9, 133, {232, 226, 218}, {133, 133, 133}},
        {1, "left-near-edge-valid", 5, 450, 11, 133, {44, 39, 33}, {133, 133, 133}},
        {2, "TL", 29, 14, 59, 29, {247, 245, 243}, {169, 166, 162}},
        {2, "TR", 1440, 14, 65, 29, {133, 135, 137}, {169, 166, 162}},
        {2, "BL", 29, 1065, 59, 83, {247, 245, 243}, {199, 202, 206}},
        {2, "BR", 1440, 1065, 65, 83, {133, 135, 137}, {199, 202, 206}},
        {2, "left-near-edge-valid", 4, 540, 9, 57, {207, 201, 193}, {57, 57, 57}},
        {2, "left-near-edge-valid", 5, 540, 11, 57, {22, 17, 10}, {57, 57, 57}},
        {3, "TL", 17, 35, 35, 71, {208, 206, 203}, {24, 22, 20}},
        {3, "TR", 1697, 35, 67, 71, {150, 152, 155}, {24, 22, 20}},
        {3, "BL", 17, 1224, 35, 145, {208, 206, 203}, {192, 194, 196}},
        {3, "BR", 1697, 1224, 67, 145, {150, 152, 155}, {192, 194, 196}},
        {3, "left-near-edge-valid", 4, 630, 9, 237, {221, 215, 207}, {237, 237, 237}},
        {3, "left-near-edge-valid", 5, 630, 11, 237, {31, 26, 19}, {237, 237, 237}},
        {4, "TL", 19, 40, 39, 81, {221, 219, 216}, {39, 38, 36}},
        {4, "TR", 1940, 40, 41, 81, {115, 117, 120}, {39, 38, 36}},
        {4, "BL", 19, 1399, 39, 239, {221, 219, 216}, {25, 26, 28}},
        {4, "BR", 1940, 1399, 41, 239, {115, 117, 120}, {25, 26, 28}},
        {4, "left-near-edge-valid", 4, 720, 9, 161, {235, 229, 221}, {161, 161, 161}},
        {4, "left-near-edge-valid", 5, 720, 11, 161, {40, 35, 28}, {161, 161, 161}}
    }};
    int totalErrors = 0, worstError = 0, rgbSamples = 0;
    for (std::size_t fixture = 0; fixture < dpis.size(); ++fixture)
    {
        const int dpi = dpis[fixture];
        const int width = static_cast<int>(std::lround(980 * dpi / 96.0)),
            height = static_cast<int>(std::lround(720 * dpi / 96.0));
        std::array<std::vector<std::uint8_t>, 4> frames;
        for (int variant = 0; variant < 4; ++variant)
        {
            frames[variant].resize(static_cast<std::size_t>(width) * height * 4);
            Require(LLP_MaterialRenderOpticsPixels(dpi, 0, 52 + variant,
                frames[variant].data(), frames[variant].size()) == 0,
                "Actual corner X/Y ramp or neutral production shader fixture failed.");
        }
        int fixtureErrors = 0, fixtureWorst = 0, fixtureSamples = 0;
        for (const auto& knot : knots)
        {
            if (knot.fixture != static_cast<int>(fixture)) continue;
            const auto pixel = (static_cast<std::size_t>(knot.y) * width + knot.x) * 4;
            for (int axis = 0; axis < 2; ++axis)
            {
                const auto& actual = frames[axis * 2];
                const auto& neutral = frames[axis * 2 + 1];
                const auto& expected = axis == 0 ? knot.expectedX : knot.expectedY;
                const int neutralByte = axis == 0 ? knot.neutralX : knot.neutralY;
                Require(actual[pixel + 3] == 255 && neutral[pixel + 3] == 255,
                    "Corner ray and neutral pixels must retain opaque alpha.");
                for (int channel = 0; channel < 3; ++channel)
                {
                    const int bgraChannel = 2 - channel;
                    Require(std::abs(static_cast<int>(neutral[pixel + bgraChannel]) - neutralByte) <= 1,
                        "Corner neutral control did not preserve the known physical-ramp source texel.");
                    const int value = actual[pixel + bgraChannel];
                    const int error = std::abs(value - expected[channel]);
                    if (error > 1) { ++fixtureErrors; ++totalErrors; }
                    fixtureWorst = std::max(fixtureWorst, error);
                    worstError = std::max(worstError, error);
                    ++fixtureSamples; ++rgbSamples;
                    std::cout << "METRIC CornerRayKnot dpi=" << dpi << " region=" << knot.region
                        << " axis=" << (axis == 0 ? "X" : "Y") << " x=" << knot.x << " y=" << knot.y
                        << " rgbChannel=" << channel << " actual=" << value
                        << " literal=" << expected[channel] << " error255=" << error << "\n";
                }
            }
        }
        std::cout << "METRIC CornerRay dpi=" << dpi << " rgbSamples=" << fixtureSamples
            << " worstError255=" << fixtureWorst << " outsideLiteralTolerance=" << fixtureErrors << "\n";
    }
    std::cout << "METRIC CornerRayTotal rgbSamples=" << rgbSamples
        << " worstError255=" << worstError << " outsideLiteralTolerance=" << totalErrors << "\n";
    Require(rgbSamples == 180 && totalErrors == 0,
        "Default main four-corner and valid near-edge ray coordinates must match pinned literals within1/255.");
    Pass("MaterialRenderer_DefaultMainCornerRayDirectionsMatchPinnedRasterLiterals");
}

void TestVerticalPointerChangesActualMainHighlightsAndReducedMotionIsStatic()
{
    bool allDpiRespond = true;
    for (const int dpi : {96, 144, 192})
    {
        const int width = 320 * dpi / 96, height = 240 * dpi / 96;
        const std::size_t byteCount = static_cast<std::size_t>(width) * height * 4;
        std::array<std::vector<std::uint8_t>, 4> frames;
        for (int variant = 0; variant < 4; ++variant)
        {
            frames[variant].resize(byteCount);
            Require(LLP_MaterialRenderOpticsPixels(dpi, 0, 48 + variant,
                frames[variant].data(), frames[variant].size()) == 0,
                "Actual vertical-pointer production shader readback failed.");
            for (std::size_t pixel = 0; pixel < byteCount; pixel += 4)
                Require(frames[variant][pixel + 3] == 255,
                    "Vertical-pointer lighting must preserve opaque alpha across the entire viewport.");
        }
        // Fixed straight-edge bands exclude the rounded corners, not pixels
        // selected from the result. Both long and short edges participate.
        const int cornerMargin = 40 * dpi / 96;
        const int bandDepth = 8 * dpi / 96;
        std::uint64_t absoluteDelta = 0;
        std::size_t samples = 0;
        const auto sample = [&](int x, int y) {
            const auto pixel = (static_cast<std::size_t>(y) * width + x) * 4;
            for (int channel = 0; channel < 3; ++channel)
            {
                absoluteDelta += std::abs(static_cast<int>(frames[0][pixel + channel])
                    - static_cast<int>(frames[1][pixel + channel]));
                ++samples;
            }
        };
        for (int depth = 0; depth < bandDepth; ++depth)
        {
            for (int x = cornerMargin; x < width - cornerMargin; ++x)
            { sample(x, depth); sample(x, height - 1 - depth); }
            for (int y = cornerMargin; y < height - cornerMargin; ++y)
            { sample(depth, y); sample(width - 1 - depth, y); }
        }
        std::size_t reducedDifferentBytes = 0;
        for (std::size_t byte = 0; byte < byteCount; ++byte)
            if (frames[2][byte] != frames[3][byte]) ++reducedDifferentBytes;
        const double meanDelta = static_cast<double>(absoluteDelta) / samples;
        std::cout << "METRIC VerticalPointerHighlight dpi=" << dpi
            << " fixedX=" << width / 2 << " topY=" << 46 * dpi / 96
            << " bottomY=" << height - 46 * dpi / 96
            << " edgeChannelSamples=" << samples << " meanAbsEncodedDelta255=" << meanDelta
            << " reducedDifferentBytes=" << reducedDifferentBytes << "\n";
        Require(reducedDifferentBytes == 0,
            "Reduced-motion material must be byte-identical when only pointer Y changes.");
        allDpiRespond = allDpiRespond && meanDelta >= 1.0;
    }
    Require(allDpiRespond,
        "Changing only pointer Y must change actual edge RGB by at least 1/255 on average at every tested DPI.");
    Pass("MaterialRenderer_VerticalPointerChangesActualMainHighlightsAndReducedMotionIsStatic");
}

void TestReferenceRayRasterMatchesPinnedRgbLiteralsAcrossSizesAndDpi()
{
    // CPU angle-law literals from reference-ray-raster-literals.mjs, pin
    // 42f435480bc9dfc6b548928f451cf6475a84a4e6. They include actual raster
    // insets, unchanged extent clamp and decode-before-interpolate transfer.
    // This exercises the production shader, not a native-ray inverse fit.
    struct Fixture { int widthDip, heightDip, dpi, mode; };
    constexpr std::array<Fixture, 8> fixtures = {{
        {980, 720, 96, 40},
        {980, 720, 120, 40},
        {980, 720, 144, 40},
        {980, 720, 168, 40},
        {980, 720, 192, 40},
        {640, 360, 120, 42},
        {483, 317, 132, 44},
        {116, 116, 120, 46}
    }};
    struct Knot
    {
        int fixture;
        double nominalT;
        int x, neutral;
        std::array<int, 3> expectedRgb;
        std::array<double, 3> recordedShiftRgbPx;
    };
    constexpr std::array<Knot, 39> knots = {{
        {0, 0.125, 13, 27, {235, 233, 231}, {24.189845726, 24.927302732, 25.923107573}},
        {0, 0.25, 27, 55, {43, 43, 42}, {6.028107138, 6.220433049, 6.480856512}},
        {0, 0.5, 54, 109, {107, 107, 107}, {1.041777466, 1.075185313, 1.120436558}},
        {0, 0.75, 81, 163, {162, 162, 162}, {0.270641394, 0.279322511, 0.291081351}},
        {0, 1, 108, 217, {217, 217, 217}, {0.103249977, 0.106561907, 0.111048025}},
        {1, 0.125, 16, 33, {246, 244, 243}, {21.634241918, 22.302017117, 23.204396481}},
        {1, 0.25, 33, 67, {56, 56, 55}, {5.415324271, 5.588332500, 5.822618258}},
        {1, 0.5, 67, 135, {133, 133, 133}, {0.911466322, 0.940697645, 0.980291948}},
        {1, 0.75, 101, 203, {203, 203, 202}, {0.234297114, 0.241812512, 0.251992356}},
        {1, 1, 135, 15, {15, 15, 15}, {0.088658182, 0.091502059, 0.095354183}},
        {2, 0.25, 40, 81, {72, 71, 71}, {4.660977496, 4.810059409, 5.011959230}},
        {2, 0.5, 81, 163, {161, 161, 161}, {0.783936141, 0.809078939, 0.843135392}},
        {2, 0.75, 121, 243, {243, 243, 243}, {0.207933588, 0.214603373, 0.223637811}},
        {2, 1, 162, 69, {69, 69, 69}, {0.078270207, 0.080780872, 0.084181651}},
        {3, 0.125, 23, 47, {15, 14, 13}, {15.820521370, 16.317701085, 16.990286350}},
        {3, 0.25, 47, 95, {87, 87, 87}, {3.942851455, 4.069065078, 4.240003287}},
        {3, 0.5, 94, 189, {188, 188, 188}, {0.684664069, 0.706623703, 0.736368555}},
        {3, 0.75, 141, 27, {27, 27, 27}, {0.179313561, 0.185065338, 0.192856304}},
        {3, 1, 189, 123, {123, 123, 123}, {0.067190980, 0.069346259, 0.072265657}},
        {4, 0.125, 27, 55, {29, 28, 27}, {13.210779799, 13.628341550, 14.193420601}},
        {4, 0.25, 54, 109, {102, 102, 102}, {3.416688636, 3.526114874, 3.674321727}},
        {4, 0.5, 108, 217, {216, 216, 216}, {0.590662801, 0.609607983, 0.635269732}},
        {4, 0.75, 162, 69, {69, 69, 69}, {0.154304149, 0.159253721, 0.165958078}},
        {4, 1, 216, 177, {177, 177, 177}, {0.058859282, 0.060747307, 0.063304700}},
        {5, 0.125, 8, 17, {202, 200, 197}, {35.463874832, 36.487889830, 37.866357958}},
        {5, 0.25, 16, 33, {14, 13, 12}, {9.701351273, 10.008086042, 10.423193086}},
        {5, 0.5, 33, 67, {64, 64, 64}, {1.595962930, 1.647120726, 1.716412584}},
        {5, 0.75, 50, 101, {100, 100, 100}, {0.402276667, 0.415179613, 0.432657005}},
        {5, 1, 67, 135, {135, 135, 135}, {0.151004613, 0.155848325, 0.162409287}},
        {6, 0.125, 8, 17, {204, 202, 199}, {34.540177480, 35.540404932, 36.887066332}},
        {6, 0.25, 16, 33, {14, 14, 13}, {9.308296144, 9.602831547, 10.001448262}},
        {6, 0.5, 32, 65, {62, 62, 61}, {1.632415070, 1.684739389, 1.755611105}},
        {6, 0.75, 49, 99, {98, 98, 98}, {0.396603091, 0.409324067, 0.426554978}},
        {6, 1, 65, 131, {131, 131, 131}, {0.154160227, 0.159105156, 0.165803221}},
        {7, 0.125, 2, 5, {116, 116, 116}, {72.500000000, 72.500000000, 72.500000000}},
        {7, 0.25, 5, 11, {210, 209, 206}, {28.373460789, 29.194967234, 30.300996042}},
        {7, 0.5, 10, 21, {11, 11, 11}, {4.863395412, 5.018321493, 5.228082459}},
        {7, 0.75, 16, 33, {31, 31, 31}, {1.051626505, 1.085341564, 1.131008191}},
        {7, 1, 21, 43, {42, 42, 42}, {0.429617336, 0.443396574, 0.462060873}}
    }};
    // Fixed pre-run exclusion: fixture2 (144DPI),t=.125. Reference G/B phases
    // 1.824982783/1.059922041 are within2px of the physical128px ramp seam.
    // Do not choose or skip samples based on GPU results.
    constexpr std::array<int, 3> bgraChannels = {2, 1, 0};
    int maximumRgbError = 0, positions = 0, rgbAssertions = 0;
    for (std::size_t fixtureIndex = 0; fixtureIndex < fixtures.size(); ++fixtureIndex)
    {
        const auto& fixture = fixtures[fixtureIndex];
        const int width = static_cast<int>(std::lround(fixture.widthDip * fixture.dpi / 96.0));
        const int height = static_cast<int>(std::lround(fixture.heightDip * fixture.dpi / 96.0));
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4), neutral(pixels.size());
        const int rayResult = LLP_MaterialRenderOpticsPixels(fixture.dpi, 0, fixture.mode, pixels.data(), pixels.size());
        const int neutralResult = LLP_MaterialRenderOpticsPixels(fixture.dpi, 0, fixture.mode + 1, neutral.data(), neutral.size());
        std::cout << "METRIC ReferenceRayFixture widthDip=" << fixture.widthDip << " heightDip=" << fixture.heightDip
            << " dpi=" << fixture.dpi << " mode=" << fixture.mode << " rayResult=" << rayResult
            << " neutralResult=" << neutralResult << "\n";
        Require(rayResult == 0 && neutralResult == 0,
            "Actual reference-ray ramp and neutral production-shader probes failed.");
        for (const auto& knot : knots)
        {
            if (knot.fixture != static_cast<int>(fixtureIndex)) continue;
            const auto offset = (static_cast<std::size_t>(height / 2) * width + knot.x) * 4;
            Require(pixels[offset + 3] == 255 && neutral[offset + 3] == 255,
                "Reference-ray and neutral samples must remain opaque inside the actual main shape.");
            std::array<int, 3> actualRgb = {};
            int knotMaximumError = 0;
            for (std::size_t channel = 0; channel < bgraChannels.size(); ++channel)
            {
                actualRgb[channel] = pixels[offset + bgraChannels[channel]];
                Require(std::abs(static_cast<int>(neutral[offset + bgraChannels[channel]]) - knot.neutral) <= 1,
                    "Neutral ray control must match the independently known physical encoded source texel.");
                const int error = std::abs(actualRgb[channel] - knot.expectedRgb[channel]);
                knotMaximumError = std::max(knotMaximumError, error);
                maximumRgbError = std::max(maximumRgbError, error);
                ++rgbAssertions;
            }
            ++positions;
            std::cout << "METRIC ReferenceRayRaster widthDip=" << fixture.widthDip << " heightDip=" << fixture.heightDip
                << " dpi=" << fixture.dpi << " nominalT=" << knot.nominalT << " x=" << knot.x
                << " physicalInsetPx=" << knot.x + .5
                << " actualRgb=" << actualRgb[0] << "," << actualRgb[1] << "," << actualRgb[2]
                << " expectedRgb=" << knot.expectedRgb[0] << "," << knot.expectedRgb[1] << "," << knot.expectedRgb[2]
                << " recordedShiftRgbPx=" << knot.recordedShiftRgbPx[0] << "," << knot.recordedShiftRgbPx[1]
                << "," << knot.recordedShiftRgbPx[2] << " maximumEncodedError255=" << knotMaximumError << "\n";
        }
    }
    std::cout << "METRIC ReferenceRayRasterSummary positions=" << positions << " rgbAssertions=" << rgbAssertions
        << " maximumEncodedError255=" << maximumRgbError << "\n";
    Require(positions == 39 && rgbAssertions == 117,
        "Reference-ray regression must check every fixed literal RGB sample without runtime omissions.");
    Require(maximumRgbError <= 2,
        "Actual default main refraction must match pinned RGB raster literals within2/255 across sizes and DPI.");
    Pass("MaterialRenderer_ReferenceRayRasterMatchesPinnedRgbLiteralsAcrossSizesAndDpi");
}

void TestReferenceRimMatchesRecordedPhysicalKnotsAcrossDpi()
{
    // Independent pinned default-reference .78 reflection profile, before
    // directional lighting. Backside knots test the same physical support with
    // native shadow gain, not whole-reference backside shading or Metal proof.
    constexpr std::array<int, 5> offsets = {0, 1, 2, 4, 5};
    constexpr std::array<double, 5> recordedWeights = {.75816, .61152, .39, .02184, 0.0};
    constexpr std::array<const char*, 4> edgeNames = {"top", "right", "bottom", "left"};
    const double encodedBase = 128.0 / 255.0;
    const double linearBase = std::pow((encodedBase + .055) / 1.055, 2.4);
    const double broadBlinn = std::pow((1.0 + .6 / std::sqrt(1.0 + .36)) / 2.0, 6.0);
    const auto encode = [](double linear) {
        return linear <= .0031308 ? linear * 12.92 : 1.055 * std::pow(linear, 1.0 / 2.4) - .055;
    };
    for (const int dpi : {96, 144, 192})
    {
        const int width = 980 * dpi / 96, height = 720 * dpi / 96;
        std::vector<std::uint8_t> lit(static_cast<std::size_t>(width) * height * 4), neutral(lit.size());
        Require(LLP_MaterialRenderOpticsPixels(dpi, 0, 38, lit.data(), lit.size()) == 0
                && LLP_MaterialRenderOpticsPixels(dpi, 0, 39, neutral.data(), neutral.size()) == 0,
            "Actual flat-normal reference rim and lighting-off probes failed.");
        double totalGreenError = 0.0;
        int worstGreenError = 0, samples = 0;
        for (int edge = 0; edge < 4; ++edge)
        {
            const bool backside = edge >= 2;
            const double directionMagnitude = edge % 2 == 0 ? std::sqrt(3.0) / 2.0 : .5;
            const double litDirection = backside ? 0.0 : directionMagnitude;
            const double backlitDirection = backside ? directionMagnitude : 0.0;
            for (std::size_t knot = 0; knot < offsets.size(); ++knot)
            {
                const int x = edge % 2 == 0 ? width / 2 : edge == 1 ? width - 1 - offsets[knot] : offsets[knot];
                const int y = edge == 0 ? offsets[knot] : edge == 2 ? height - 1 - offsets[knot] : height / 2;
                const auto pixel = (static_cast<std::size_t>(y) * width + x) * 4;
                Require(std::abs(static_cast<int>(neutral[pixel + 1]) - 128) <= 1 && neutral[pixel + 3] == 255,
                    "Lighting-off rim probe must retain opaque encoded gray 128 at every physical knot.");
                Require(lit[pixel + 3] == 255,
                    "All four lit rim edges must retain opaque alpha at every physical knot.");
                const double physicalInset = offsets[knot] + .5;
                const double shoulder = std::pow(1.0 - physicalInset / (.3 * height / 2.0), 3.0);
                // Retain the existing flat-normal broad lighting baseline;
                // only the independent recorded rim weights define the target.
                const double preRim = linearBase + (1.0 - linearBase) * broadBlinn * .6 * shoulder * (.25 + .75 * litDirection);
                const double expectedLinear = backside
                    ? preRim * (1.0 - recordedWeights[knot] * (.6 * .22 / .78) * backlitDirection)
                    : preRim + (1.0 - preRim) * recordedWeights[knot] * litDirection;
                const int expectedGreen = static_cast<int>(std::lround(encode(expectedLinear) * 255.0));
                const int actualGreen = lit[pixel + 1];
                const int error = std::abs(actualGreen - expectedGreen);
                totalGreenError += error;
                worstGreenError = std::max(worstGreenError, error);
                ++samples;
                std::cout << "METRIC ReferenceRimKnot dpi=" << dpi << " edge=" << edgeNames[edge]
                    << " scope=recorded-physical-support-plus-native-shadow-gain"
                    << " physicalInsetPx=" << physicalInset << " recordedWeight=" << recordedWeights[knot]
                    << " actualGreen=" << actualGreen << " expectedGreen=" << expectedGreen << " error255=" << error << "\n";
            }
        }
        std::cout << "METRIC ReferenceRim dpi=" << dpi << " samples=" << samples
            << " meanGreenError255=" << totalGreenError / samples << " worstGreenError255=" << worstGreenError << "\n";
        Require(worstGreenError <= 2,
            "Actual flat-normal rim must match recorded physical support and native shadow gain within 2/255.");
    }
    Pass("MaterialRenderer_ReferenceRimRecordedPhysicalKnotsAcrossDpi");
}

}

int main(int argc, char** argv)
{
    try
    {
        if (argc == 2 && std::string(argv[1]) == "--interactive-acquire")
        { TestInteractiveSceneDoesNotWaitForUnchangedDesktop(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--desktop-reuse")
        { TestDesktopBitmapWrapperReusePreservesSameTextureSourceFreshness(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--reference-rim")
        { TestReferenceRimMatchesRecordedPhysicalKnotsAcrossDpi(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--reference-rays")
        { TestReferenceRayRasterMatchesPinnedRgbLiteralsAcrossSizesAndDpi(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--vertical-highlight")
        { TestVerticalPointerChangesActualMainHighlightsAndReducedMotionIsStatic(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--corner-rays")
        { TestDefaultMainCornerRayDirectionsMatchPinnedRasterLiterals(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--continuous-optics")
        { TestContinuousOpticsUsesRealGpuPixelsAcrossDpiAndRotations(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--resource-failures")
        {
            TestActualRequiredResourceFailuresStopTheProductionFrame();
            TestActualOpticalResourceFailuresStopBeforeCommit();
            return 0;
        }
        if(argc==2 && std::string(argv[1])=="--full-cool") {TestFullCoolLayoutUsesCleanInkWithActualContrast();return 0;}
        if(argc==2 && std::string(argv[1])=="--full-cool-diagnostic") {TestFullCoolLayoutUsesCleanInkWithActualContrast(true);return 0;}
        if(argc==2 && std::string(argv[1])=="--worker-retirement") {TestWorkerCommandsSurviveRetirementAndCleanupFence();return 0;}
        if(argc==2 && std::string(argv[1])=="--worker-latest-hide") {TestLatestHideCancelsShowQueuedDuringApartmentCleanup();return 0;}
        if(argc==2 && std::string(argv[1])=="--worker-cleanup-fence") {TestWorkerCleanupIsPublishedOnlyAfterApartmentReturns();return 0;}
        if(argc==2 && std::string(argv[1])=="--full-cool-range") {TestFullCoolLayoutUsesCleanInkWithActualContrast(true,true);return 0;}
        if(argc==2 && std::string(argv[1])=="--full-other") {TestFullInkContrastOracleRejectsWeakTiesAndMissingAdjacency();TestFullLayoutFlatAndMixedInkRetainsActualContrast();return 0;}
        if(argc==2 && std::string(argv[1])=="--dual-kawase") {TestLinearLightHalfResolutionBlurUsesActualGpuPixels();return 0;}
        if(argc==2 && std::string(argv[1])=="--sharp-linear") {TestSharpDispersionDecodesTexelsBeforeInterpolation();return 0;}
        if(argc==2 && std::string(argv[1])=="--blur-moments") {TestKawaseKernelSpreadAndLevelBoundaryAreMeasured();return 0;}
        if(argc==2 && std::string(argv[1])=="--magnification-field") {TestDefaultMagnificationFollowsRecordedReferenceFieldPixels();return 0;}
        if(argc==2 && std::string(argv[1])=="--shoulder") {TestOpticalShoulderHasNarrowMeasuredEnvelope();return 0;}
        if(argc==2 && std::string(argv[1])=="--body-light") {TestCurvedMainBodyReflectionAndLightingOffIdentity();return 0;}
        if(argc==3 && std::string(argv[1])=="--body-forms") {TestReflectionRetainsLargeBackdropForms(argv[2]);return 0;}
        if(argc==2 && std::string(argv[1])=="--auxiliary") {TestAuxiliaryEllipsisIsCenteredWithRealOpaqueCores();return 0;}
        if(argc==2 && std::string(argv[1])=="--half-crop") {TestHalfBlurCropRotationAtlasAndOddDimensions();TestAuxiliaryPressIsComponentLocalInActualShader();return 0;}
        if(argc==2 && std::string(argv[1])=="--actual-glints") {TestCoolGlintsAndDarkFocusUseActualCompositeContrast();return 0;}
        if(argc==2 && std::string(argv[1])=="--actual-live-luminance")
        {
            TestActualLiveCaptureCompletesReadabilityWithoutTimeoutOrFlush();
            return 0;
        }
        if(argc==2 && std::string(argv[1])=="--static-ink")
        {TestFirstStaticReadbackCompletesWithoutAnotherDesktopCopy();return 0;}
        if(argc==2 && std::string(argv[1])=="--clean-ink")
        {TestCommittedInkActuallyControlsCleanGlyphRaster();return 0;}
        if(argc==2 && std::string(argv[1])=="--adaptive-ink")
        {TestAdaptiveInkCommitIsAtomicAndRetainsUnchangedLayers();TestSameMappedRgbSeparatesLegacyGammaFromWcagLuminance();TestStyleOnlyCommitPublishesActualPaletteWithoutFrameCopyChurn();TestAdaptivePlainGlyphsMeetActualComposedContrast();return 0;}
        if (argc == 2 && std::string(argv[1]) == "--halo-diagnostics")
        {
            for(int dpi:{96,144,192})for(int dark:{0,1})for(int kind:{0,1,2,5,6})
            {
                std::array<std::int64_t,11> values={};
                Require(LLP_MaterialGlyphHaloPixels(dpi,dark,kind,255,values.data(),values.size())==0,
                    "Actual glyph calibration readback failed.");
                std::cout << "DIAGNOSTIC dpi=" << dpi << " dark=" << dark << " kind=" << kind
                    << " actualRatio=" << values[0]/1000.0 << " paired=" << values[3] << " unpaired=" << values[4]
                    << " haloBGRA=" << values[5] << "," << values[6] << "," << values[7] << "," << values[8] << "\n";
            }
            return 0;
        }
        if (argc == 3 && std::string(argv[1]) == "--corner-evidence")
        {
            std::vector<std::uint8_t> pixels(1470*1080*4);
            Require(LLP_MaterialRenderOpticsPixels(144,0,27,pixels.data(),pixels.size())==0,
                "Actual large-panel optical calibration export failed.");
            std::ofstream output(argv[2],std::ios::binary);
            output.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
            Require(output.good(),"Large-panel GPU pixel export failed.");
            return 0;
        }
        if (argc == 3 && std::string(argv[1]) == "--lens-evidence")
        {
            const std::array<const char*,3> names = { "circle", "capsule", "panel" };
            for (int shape = 0; shape < 3; ++shape)
            {
                const int width = shape == 0 ? 116 : shape == 1 ? 232 : 320;
                const int height = shape < 2 ? 116 : 240;
                std::vector<std::uint8_t> pixels(width*height*4);
                Require(LLP_MaterialRenderOpticsPixels(96,0,20+shape,pixels.data(),pixels.size()) == 0,
                    "Authored calibration backdrop could not render the production optical shader.");
                std::ofstream output(std::string(argv[2])+"."+names[shape]+".bgra",std::ios::binary);
                output.write(reinterpret_cast<const char*>(pixels.data()),pixels.size());
                Require(output.good(), "Calibration GPU pixel export failed.");
                std::cout << "EVIDENCE " << names[shape] << " " << width << " " << height << "\n";
            }
            return 0;
        }
        if (argc == 2 && std::string(argv[1]) == "--search-viewport")
        { TestScrolledSelectionStaysInsideOneLineSearchViewport(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--result-viewport")
        { TestScrolledResultGuardsStayInsideTheContentViewport(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--reference-optics")
        { TestReferenceOpticsReadsOutsideTheShapeAndHasDispersionAndBodyMagnification(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--glyph-halo")
        { TestLocalReadabilityGuardsUseActualGpuCompositedContrast(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--input-halo")
        { TestCaretAndCompositionUseActualNarrowHalo(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--physics")
        { TestPhysicalInterfacesUseIndependentSlabOracleAndFiniteCenter(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--local-press")
        { TestPressIsLocalToOneSelectedOpticalShape(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--polish")
        { TestCaptionDoesNotCrossItsFocusRim(); TestInternalCornerLightingHasNoMedialAxisSeam();
          TestProtectiveCoverageStillMeasuresActualContrast(); TestThinFocusHasOpaqueCoreAndTwoContrastingSidesAcrossDpi(); return 0; }
        if (argc == 2 && std::string(argv[1]) == "--corner-seam")
        { TestInternalCornerLightingHasNoMedialAxisSeam(); return 0; }
        TestLinearLightHalfResolutionBlurUsesActualGpuPixels();
        TestFullCoolLayoutUsesCleanInkWithActualContrast();
        TestFullInkContrastOracleRejectsWeakTiesAndMissingAdjacency();
        TestFullLayoutFlatAndMixedInkRetainsActualContrast();
        TestAuxiliaryEllipsisIsCenteredWithRealOpaqueCores();
        TestSharpDispersionDecodesTexelsBeforeInterpolation();
        TestKawaseKernelSpreadAndLevelBoundaryAreMeasured();
        TestOpticalShoulderHasNarrowMeasuredEnvelope();
        TestCurvedMainBodyReflectionAndLightingOffIdentity();
        TestReflectionRetainsLargeBackdropForms();
        TestHalfBlurCropRotationAtlasAndOddDimensions();
        TestAuxiliaryPressIsComponentLocalInActualShader();
        TestCoolGlintsAndDarkFocusUseActualCompositeContrast();
        TestCaptionDoesNotCrossItsFocusRim();
        TestFirstStaticReadbackCompletesWithoutAnotherDesktopCopy();
        TestCommittedInkActuallyControlsCleanGlyphRaster();
        TestAdaptiveInkCommitIsAtomicAndRetainsUnchangedLayers();
        TestSameMappedRgbSeparatesLegacyGammaFromWcagLuminance();
        TestStyleOnlyCommitPublishesActualPaletteWithoutFrameCopyChurn();
        TestActualLiveCaptureCompletesReadabilityWithoutTimeoutOrFlush();
        TestAdaptivePlainGlyphsMeetActualComposedContrast();
        TestInternalCornerLightingHasNoMedialAxisSeam();
        TestProtectiveCoverageStillMeasuresActualContrast();
        TestThinFocusHasOpaqueCoreAndTwoContrastingSidesAcrossDpi();
        TestPressIsLocalToOneSelectedOpticalShape();
        TestPhysicalInterfacesUseIndependentSlabOracleAndFiniteCenter();
        TestCaretAndCompositionUseActualNarrowHalo();
        TestReferenceOpticsReadsOutsideTheShapeAndHasDispersionAndBodyMagnification();
        TestDefaultMagnificationFollowsRecordedReferenceFieldPixels();
        TestReferenceRayRasterMatchesPinnedRgbLiteralsAcrossSizesAndDpi();
        TestVerticalPointerChangesActualMainHighlightsAndReducedMotionIsStatic();
        TestDefaultMainCornerRayDirectionsMatchPinnedRasterLiterals();
        TestReferenceRimMatchesRecordedPhysicalKnotsAcrossDpi();
        TestScrolledSelectionStaysInsideOneLineSearchViewport();
        TestScrolledResultGuardsStayInsideTheContentViewport();
        TestLocalReadabilityGuardsUseActualGpuCompositedContrast();
        TestContinuousOpticsUsesRealGpuPixelsAcrossDpiAndRotations();
        TestWindowCropUsesOutputRelativePhysicalCoordinates();
        TestLuminanceGridUsesTheUprightMaterialRotation();
        TestPixelAndSearchCoordinatesStayInDipSpace();
        TestMaterialToneKeepsPolicyContrastAndBoundedCoolTint();
        TestLifecycleStartsFallsBackAndConsumesOneRebuild();
        TestLifecycleHandlesReadyFreezeAndHideEvents();
        TestSceneSnapshotsOwnCopiedPremultipliedIconBytes();
        TestLegacyMaskIconDistinguishesOpaqueBlackFromTransparency();
        TestLatestSceneSlotReturnsOnlyNewestCompleteGeneration();
        TestWorkerCommandsSurviveRetirementAndCleanupFence();
        TestLatestHideCancelsShowQueuedDuringApartmentCleanup();
        TestWorkerCleanupIsPublishedOnlyAfterApartmentReturns();
        TestRendererThreadBootstrapsGpuDependenciesAndReturnsHidden();
        TestRendererConstructionAndImmediateDestructionStress();
        TestRendererImmediateShowHideStress();
        TestPrivateFakeAbiIsExplicitAndBounded();
        TestUnifiedCompositionUsesThreeIsolatedLayersAndOneCommit();
        TestCompositionContractRejectsDiscardedCommands();
        TestRequiredCompositionResourceFailuresStopBeforeCommit();
        TestActualRequiredResourceFailuresStopTheProductionFrame();
        TestActualOpticalResourceFailuresStopBeforeCommit();
        TestLightingOnlyRedrawPreservesSharpSceneAndIdlePixels();
        TestVisibleOpticalEffectsAreReusedAcrossDesktopFrames();
        TestActualCommitDeviceLossUsesTheProductionClassifier();
        TestActualFirstTreeAppliesPreviouslySubmittedMotion();
        TestAtomicShowMotionAppliesBeforeFirstCommit();
        TestActualDesktopFramesReuseSceneLayersAndRefreshChangedScenes();
        TestDesktopBitmapWrapperReusePreservesSameTextureSourceFreshness();
        TestActualMotionOpacityFailuresStopBeforeCommit();
        TestActualProductionHresultBoundariesPreserveDeviceLoss();
        TestCaptureCoordinatesCoverAllRotationsAndRejectPartialViewport();
        TestFirstFrameDeadlineAndTimeoutDoNotRedraw();
        TestInteractiveSceneDoesNotWaitForUnchangedDesktop();
        TestFramesReleaseBeforeReacquireRebuildAndHide();
        TestSecondAccessLossFallsBackWithoutRecurringRetry();
        TestFailedImmediateRebuildFallsBackWithoutRecurringRetry();
        TestDisplayChangeStartsANewRecoveryEpochAfterFallback();
        TestDisplayChangeRebuildConsumesTheEpochRecoveryBudget();
        TestAdaptiveSolidSurfaceNeverStartsDesktopCapture();
        TestReducedMotionKeepsLiveMaterialWithoutSearchDisplacement();
        TestDiagnosticsSchemaHasOwnedValueSemantics();
        TestCaptureStepDiagnosticsAvoidOwnedValueCopies();
        TestDevelopmentForcedFailuresMapToStableReason();
        TestFreezeReleasesCaptureAndClearsAffinity();
        TestFrozenEvidenceCommitsOnceAndNeverResumesCapture();
        TestFreezeFailureDoesNotPublishFrozenEvidence();
        TestFreezeUsesTheLastSuccessfullyPresentedScene();
        TestLateFirstFrameIsReleasedAndFallsBack();
        TestBackendStartupDoesNotConsumeFirstFrameAcquireBudget();
        TestReleaseAccessLossRecoversBeforeAnotherAcquire();
        TestAcquireDeviceRemovalUsesOneBoundedRebuild();
        TestEvidenceCandidateLossUsesTheBoundedRecoveryContract();
        TestCompositionDeviceRemovalUsesOneBoundedRebuild();
        TestReleaseGenericFailureFallsBackWithoutRebuild();
        TestHideRequestRemainsAsynchronous();
        constexpr int expected = 92;
        std::cout << passed << "/" << expected << " tests passed\n";
        return passed == expected ? 0 : 1;
    }
    catch (const std::exception& exception)
    {
        std::cerr << "FAIL " << exception.what() << "\n";
        return 1;
    }
}
