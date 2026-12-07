#include "PhysicalCaptureRegion.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using llp::material::glass::ComputePhysicalCaptureRegion;
using llp::material::glass::PhysicalCaptureRegion;
using llp::material::glass::PhysicalCaptureRequest;
using llp::material::glass::ComputeBlurPlan;
using llp::material::glass::BlurPassPlan;
int passed = 0;

void Require(bool condition, const std::string& message)
{
    if (!condition) throw std::runtime_error(message);
}

void Pass(const char* name)
{
    ++passed;
    std::cout << "PASS " << name << '\n';
}

PhysicalCaptureRequest Centered(int rotation = 0, float fraction = 0)
{
    PhysicalCaptureRequest request;
    request.sourceWidth = 2560;
    request.sourceHeight = 1600;
    request.crop = {545 + fraction, 224 + fraction, 2015 + fraction, 1304 + fraction};
    request.rotation = rotation;
    request.panelWidth = rotation % 2 ? 1080 : 1470;
    request.panelHeight = rotation % 2 ? 1470 : 1080;
    request.dpiScale = 1.5f;
    request.childReachX = request.childReachY = 100;
    return request;
}

void CheckContained(const PhysicalCaptureRequest& request, PhysicalCaptureRegion region)
{
    Require(region.valid && region.left >= 0 && region.top >= 0 && region.left < region.right && region.top < region.bottom
        && region.right <= static_cast<int>(request.sourceWidth) && region.bottom <= static_cast<int>(request.sourceHeight),
        "Physical ROI is empty or outside its original monitor: rotation=" + std::to_string(request.rotation)
        + " dpi=" + std::to_string(request.dpiScale) + " crop=" + std::to_string(request.crop[0]) + ","
        + std::to_string(request.crop[1]) + "," + std::to_string(request.crop[2]) + "," + std::to_string(request.crop[3]));
}

void TestCenteredCopyActuallyShrinks()
{
    const auto request = Centered();
    const auto region = ComputePhysicalCaptureRegion(request);
    CheckContained(request, region);
    Require(region.left > 0 && region.top > 0 && region.right < 2560 && region.bottom < 1600,
        "Centered physical ROI must not silently retain a full-monitor copy");
    Require(region.left == 360 && region.top == 40 && region.right == 2200 && region.bottom == 1488,
        "Independent 144-DPI five-pass dependency rectangle differs");
    const std::int64_t pixels = static_cast<std::int64_t>(region.right - region.left) * (region.bottom - region.top);
    Require(pixels < 3000000, "Conservative ROI lost the bounded centered-copy reduction");
    Pass("centered physical copy reduces its integer source rectangle, anchored to independent five-pass literals");
}

void TestRotationsFractionalOriginsAndEdges()
{
    for (int rotation = 0; rotation < 4; ++rotation)
    {
        auto request = Centered(rotation);
        const auto region = ComputePhysicalCaptureRegion(request);
        CheckContained(request, region);
        Require(region.left == 360 && region.top == 40 && region.right == 2200 && region.bottom == 1488,
            "Native-axis copy bounds changed merely because upright rotation changed");
        request = Centered(rotation, 0.25f);
        CheckContained(request, ComputePhysicalCaptureRegion(request));
        request.crop = {0, 0, 1470, 1080};
        const auto topLeft = ComputePhysicalCaptureRegion(request);
        CheckContained(request, topLeft);
        Require(topLeft.left == 0 && topLeft.top == 0, "Monitor top/left support must clamp at actual source edges");
        request.crop = {1090, 520, 2560, 1600};
        const auto bottomRight = ComputePhysicalCaptureRegion(request);
        CheckContained(request, bottomRight);
        Require(bottomRight.right == 2560 && bottomRight.bottom == 1600,
            "Monitor bottom/right support must clamp at actual source edges");
    }
    for (int dpi : {96, 120, 144, 192})
    {
        PhysicalCaptureRequest request{2561, 1601, {400.25f, 180.5f, 400.25f + 641 * dpi / 96.f, 180.5f + 421 * dpi / 96.f},
            0, 641 * dpi / 96.f, 421 * dpi / 96.f, dpi / 96.f, 96 * dpi / 96.f, 96 * dpi / 96.f};
        const auto region = ComputePhysicalCaptureRegion(request);
        CheckContained(request, region);
        Require(region.right - region.left < 2100 && region.bottom - region.top < 1500,
            "Odd source grids and fractional origins unexpectedly force an entire monitor copy");
    }
    Pass("four rotations, fractional crop origins, odd monitor dimensions, source boundaries and four DPI scales");
}

void TestChildAndLuminanceCoverage()
{
    for (int rotation = 0; rotation < 4; ++rotation)
    {
        auto request = Centered(rotation, 0.25f);
        request.childReachX = 240;
        request.childReachY = 280;
        const auto region = ComputePhysicalCaptureRegion(request);
        CheckContained(request, region);
        // Independent affine inverse of the upright sampling coordinates.
        for (float x : {-240.f, 0.f, request.panelWidth, request.panelWidth + 240.f})
            for (float y : {-280.f, 0.f, request.panelHeight, request.panelHeight + 280.f})
            {
                double sx = x, sy = y;
                if (rotation == 1) { sx = y; sy = request.crop[3] - request.crop[1] - x; }
                else if (rotation == 2) { sx = request.crop[2] - request.crop[0] - x; sy = request.crop[3] - request.crop[1] - y; }
                else if (rotation == 3) { sx = request.crop[2] - request.crop[0] - y; sy = x; }
                sx = std::clamp(sx + request.crop[0], .5, request.sourceWidth - .5);
                sy = std::clamp(sy + request.crop[1], .5, request.sourceHeight - .5);
                const int ix = std::clamp(static_cast<int>(std::floor(sx - .5)), 0, static_cast<int>(request.sourceWidth) - 1);
                const int iy = std::clamp(static_cast<int>(std::floor(sy - .5)), 0, static_cast<int>(request.sourceHeight) - 1);
                Require(ix >= region.left && ix < region.right && iy >= region.top && iy < region.bottom,
                    "A stable whole-panel child ray escapes physical ROI");
            }
        // Whole shifted source rectangles cover every bilinear 16x12 phase.
        for (int phaseX : {-1, 0, 1}) for (int phaseY : {-1, 0, 1})
        {
            if ((!phaseX || !phaseY) && (phaseX || phaseY)) continue;
            double dx = phaseX * request.panelWidth / 64.0, dy = phaseY * request.panelHeight / 48.0;
            const double uprightX = dx, uprightY = dy;
            if (rotation == 1) { dx = uprightY; dy = -uprightX; }
            else if (rotation == 2) { dx = -uprightX; dy = -uprightY; }
            else if (rotation == 3) { dx = -uprightY; dy = uprightX; }
            dx = std::clamp(dx, -static_cast<double>(request.crop[0]), request.sourceWidth - static_cast<double>(request.crop[2]));
            dy = std::clamp(dy, -static_cast<double>(request.crop[1]), request.sourceHeight - static_cast<double>(request.crop[3]));
            Require(region.left <= std::floor(request.crop[0] + dx) && region.top <= std::floor(request.crop[1] + dy)
                && region.right >= std::ceil(request.crop[2] + dx) && region.bottom >= std::ceil(request.crop[3] + dy),
                "A raw luminance phase shifted source rectangle escapes physical ROI");
        }
    }
    const PhysicalCaptureRequest wide{16384, 512, {2000.25f, 200.5f, 14000.25f, 208.5f}, 0, 12000, 8, 1, 0, 0};
    const auto region = ComputePhysicalCaptureRegion(wide);
    CheckContained(wide, region);
    Require(region.left == 1812 && region.right == 14189,
        "Wide shallow crop must include independently calculated luma phases beyond main blur support");
    Pass("stable child rays and all five whole-shift luminance source rectangles remain in copied pixels");
}

void TestSharedFullMonitorBlurPlan()
{
    const auto plan = ComputeBlurPlan(2560, 1600, 14, 1.5f);
    Require(plan && plan->count == 5, "Default14-DIP profile must keep its five-pass topology");
    const std::array<BlurPassPlan, 5> expected = {{
        {2560, 1600, 1280, 800, .984375f, false, true},
        {1280, 800, 640, 400, 1.640625f, false, false},
        {640, 400, 320, 200, 2.296875f, false, false},
        {320, 200, 640, 400, .6825f, true, false},
        {640, 400, 1280, 800, 1.1375f, true, false}
    }};
    for (std::size_t index = 0; index < expected.size(); ++index)
    {
        const auto& actual = plan->passes[index];
        const auto& literal = expected[index];
        Require(actual.sourceWidth == literal.sourceWidth && actual.sourceHeight == literal.sourceHeight
            && actual.targetWidth == literal.targetWidth && actual.targetHeight == literal.targetHeight
            && actual.upsample == literal.upsample && actual.decodeInput == literal.decodeInput
            && std::abs(actual.offset - literal.offset) < 0.000001f, "Literal144-DPI production blur pass differs");
    }
    const auto odd = ComputeBlurPlan(2561, 1601, 14, 1.5f);
    Require(odd && odd->passes[0].targetWidth == 1281 && odd->passes[0].targetHeight == 801
        && odd->passes[1].targetWidth == 641 && odd->passes[1].targetHeight == 401
        && odd->passes[2].targetWidth == 321 && odd->passes[2].targetHeight == 201
        && odd->passes[4].targetWidth == 1281 && odd->passes[4].targetHeight == 801,
        "Odd full-monitor ceil grids must not be replaced by an ROI-local pyramid");
    const auto lowerDpi = ComputeBlurPlan(2560, 1600, 14, 1);
    Require(lowerDpi && std::abs(lowerDpi->passes[0].offset - .59375f) < .00001f
        && std::abs(lowerDpi->passes[4].offset - .6861111f) < .00001f,
        "96-DPI calibrated full-grid filtering profile differs");
    const auto oneLevel = ComputeBlurPlan(1279, 961, 6, 1);
    const auto fiveLevels = ComputeBlurPlan(1279, 961, 96, 2);
    Require(oneLevel && oneLevel->count == 1 && fiveLevels && fiveLevels->count == 9,
        "Shared generic plan must retain existing nondefault topologies");
    Require(!ComputeBlurPlan(0, 100, 14, 1) && !ComputeBlurPlan(32769, 100, 14, 1)
        && !ComputeBlurPlan(100, 100, 0, 1) && !ComputeBlurPlan(100, 100, 97, 1)
        && !ComputeBlurPlan(100, 100, 14, 0) && !ComputeBlurPlan(100, 100, 14, 9),
        "Shared plan must reject unsupported physical input before arithmetic");
    Pass("shared blur plan matches immutable144/96-DPI tap literals, odd full-monitor grids and generic topology bounds");
}

std::vector<int> FetchAxis(double position, int size)
{
    position = std::clamp(position, .5, size - .5);
    const int first = static_cast<int>(std::floor(position - .5));
    return {first, std::min(first + 1, size - 1)};
}

std::vector<int> EnumerateAxisTaps(std::vector<int> output, int source, int target, float offset, bool upsample)
{
    std::vector<int> input;
    // Enumerate actual tap positions and each bilinear neighbour, rather than
    // sharing the production helper's rectangle/halo recurrence.
    for (int index : output)
        for (int tap = upsample ? -2 : -1; tap <= (upsample ? 2 : 1); ++tap)
        {
            const float position = (static_cast<float>(index) + .5f) * source / target;
            const auto sampled = FetchAxis(position + tap * offset, source);
            input.insert(input.end(), sampled.begin(), sampled.end());
        }
    std::sort(input.begin(), input.end());
    input.erase(std::unique(input.begin(), input.end()), input.end());
    return input;
}

bool ContainsReverseTaps(const PhysicalCaptureRequest& request, PhysicalCaptureRegion region, double sx, double sy)
{
    const auto plan = ComputeBlurPlan(request.sourceWidth, request.sourceHeight, 14, request.dpiScale);
    Require(plan.has_value(), "Independent tap enumeration requires a valid actual full-monitor profile");
    const auto& last = plan->passes[plan->count - 1];
    const float softX = static_cast<float>(last.targetWidth) / request.sourceWidth;
    const float softY = static_cast<float>(last.targetHeight) / request.sourceHeight;
    auto x = FetchAxis(static_cast<float>(sx) * softX, last.targetWidth);
    auto y = FetchAxis(static_cast<float>(sy) * softY, last.targetHeight);
    for (std::size_t index = plan->count; index-- > 0;)
    {
        const auto& pass = plan->passes[index];
        x = EnumerateAxisTaps(x, pass.sourceWidth, pass.targetWidth, pass.offset, pass.upsample);
        y = EnumerateAxisTaps(y, pass.sourceHeight, pass.targetHeight, pass.offset, pass.upsample);
    }
    return x.front() >= region.left && x.back() < region.right && y.front() >= region.top && y.back() < region.bottom;
}

void TestIndependentReverseTapCoverage()
{
    int tested = 0, rejectedShrunkControls = 0;
    std::vector<PhysicalCaptureRequest> requests;
    for (int dpi : {96, 120, 144, 192}) for (int rotation = 0; rotation < 4; ++rotation)
    {
        const float scale = dpi / 96.f, width = 321 * scale, height = 241 * scale;
        requests.push_back({1281, 961,
            {273.25f, 137.5f, 273.25f + (rotation % 2 ? height : width), 137.5f + (rotation % 2 ? width : height)},
            rotation, width, height, scale, 96 * scale, 96 * scale});
    }
    for (float scale : {.5f, .75f, 1.f, 1.25f, 1.5f, 2.f, 4.f, 8.f}) for (int rotation = 0; rotation < 4; ++rotation)
        requests.push_back({16384, 16381,
            {8190.25f, 7000.5f, 8190.25f + (rotation % 2 ? 700 : 1000), 7000.5f + (rotation % 2 ? 1000 : 700)},
            rotation, 1000, 700, scale, 200 * scale, 200 * scale});
    for (const auto& request : requests)
    {
        const float width = request.panelWidth, height = request.panelHeight;
        const int rotation = request.rotation;
        const auto region = ComputePhysicalCaptureRegion(request);
        CheckContained(request, region);
        const PhysicalCaptureRegion shrunk{static_cast<int>(request.crop[0]), static_cast<int>(request.crop[1]),
            static_cast<int>(std::ceil(request.crop[2])), static_cast<int>(std::ceil(request.crop[3])), true};
        for (double x : {-static_cast<double>(request.childReachX), width * .5, static_cast<double>(width + request.childReachX)})
            for (double y : {-static_cast<double>(request.childReachY), height * .5, static_cast<double>(height + request.childReachY)})
            {
                double sx = request.crop[0] + x, sy = request.crop[1] + y;
                if (rotation == 1) { sx = request.crop[0] + y; sy = request.crop[3] - x; }
                else if (rotation == 2) { sx = request.crop[2] - x; sy = request.crop[3] - y; }
                else if (rotation == 3) { sx = request.crop[2] - y; sy = request.crop[1] + x; }
                sx = std::clamp(sx, .5, request.sourceWidth - .5);
                sy = std::clamp(sy, .5, request.sourceHeight - .5);
                Require(ContainsReverseTaps(request, region, sx, sy), "A real five-pass tap lies outside the planned raw copy");
                if (!ContainsReverseTaps(request, shrunk, sx, sy)) ++rejectedShrunkControls;
                ++tested;
            }
    }
    Require(tested == 432 && rejectedShrunkControls >= 64, "Independent fetch oracle failed to reject insufficient panel-only copies");
    std::cout << "METRIC PhysicalCopyReverseTaps cases=" << tested << " rejectedShrunkControls=" << rejectedShrunkControls << '\n';
    Pass("independent actual-tap enumeration fits original-grid ROI across four rotations/DPI and rejects shrunken controls");
}

void TestInvalidRequests()
{
    const float nan = std::numeric_limits<float>::quiet_NaN(), infinity = std::numeric_limits<float>::infinity();
    for (float invalid : {nan, infinity, -infinity, 0.f, -1.f})
    {
        auto request = Centered(); request.panelWidth = invalid;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Invalid panel width accepted");
        request = Centered(); request.panelHeight = invalid;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Invalid panel height accepted");
        request = Centered(); request.dpiScale = invalid;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Invalid DPI scale accepted");
    }
    for (float invalid : {nan, infinity, -infinity, -1.f, 1e30f})
    {
        auto request = Centered(); request.childReachX = invalid;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Invalid child X reach accepted");
        request = Centered(); request.childReachY = invalid;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Invalid child Y reach accepted");
    }
    for (int axis = 0; axis < 4; ++axis) for (float invalid : {nan, infinity, -infinity})
    {
        auto request = Centered(); request.crop[axis] = invalid;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Nonfinite native crop accepted");
    }
    for (int rotation : {-1, 4, 255})
    {
        auto request = Centered(); request.rotation = rotation;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Invalid rotation accepted");
    }
    for (std::uint32_t size : {0u, 16385u, std::numeric_limits<std::uint32_t>::max()})
    {
        auto request = Centered(); request.sourceWidth = size;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Unsafe original source width accepted");
        request = Centered(); request.sourceHeight = size;
        Require(!ComputePhysicalCaptureRegion(request).valid, "Unsafe original source height accepted");
    }
    auto request = Centered(); request.crop[0] = -1;
    Require(!ComputePhysicalCaptureRegion(request).valid, "Crop outside original source accepted");
    request = Centered(); request.crop[2] = request.crop[0];
    Require(!ComputePhysicalCaptureRegion(request).valid, "Empty native crop accepted");
    request = Centered(); request.panelWidth += 1;
    Require(!ComputePhysicalCaptureRegion(request).valid, "Inconsistent native/upright panel dimensions accepted");
    request = Centered(); request.dpiScale = 9;
    Require(!ComputePhysicalCaptureRegion(request).valid, "Unsupported blur DPI accepted");
    request = {2561, 1601, {400.25f, 180.5f, 1680.25f, 1020.5f}, 0, 1280, 840, 2, 192, 192};
    Require(!ComputePhysicalCaptureRegion(request).valid,
        "Existing virtual-domain exact-bucket fractional-enclosure rejection must remain explicit");
    Pass("finite/range/overflow/source-containment/rotation/native-to-upright validation precedes conversion");
}
}

int main()
{
    try
    {
        TestCenteredCopyActuallyShrinks();
        TestRotationsFractionalOriginsAndEdges();
        TestChildAndLuminanceCoverage();
        TestSharedFullMonitorBlurPlan();
        TestIndependentReverseTapCoverage();
        TestInvalidRequests();
        std::cout << passed << " PhysicalCaptureRegion groups passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
