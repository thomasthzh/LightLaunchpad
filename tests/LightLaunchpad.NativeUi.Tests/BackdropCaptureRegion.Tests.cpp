#include "BackdropCaptureRegion.h"

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace
{
using llp::material::glass::CaptureRegion;
using llp::material::glass::ComputeCaptureRegion;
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

void Check(float width, float height, float scale, float x, float y,
    std::uint32_t sourceWidth, std::uint32_t sourceHeight,
    const CaptureRegion& expected, const char* name)
{
    const auto actual = ComputeCaptureRegion(width, height, scale, x, y, sourceWidth, sourceHeight);
    Require(actual.has_value(), std::string(name) + ": valid region rejected");
    Require(actual->textureWidth == expected.textureWidth && actual->textureHeight == expected.textureHeight,
        std::string(name) + ": padded bucket dimensions differ");
    Require(actual->sourceLeft == expected.sourceLeft && actual->sourceTop == expected.sourceTop
        && actual->copyWidth == expected.copyWidth && actual->copyHeight == expected.copyHeight,
        std::string(name) + ": clipped enclosing source rectangle differs");
    Require(actual->destinationLeft == expected.destinationLeft && actual->destinationTop == expected.destinationTop,
        std::string(name) + ": continuous clipped destination offset differs");
    for (std::size_t axis = 0; axis < expected.sampleBounds.size(); ++axis)
    {
        Require(std::isfinite(actual->sampleBounds[axis])
            && std::abs(actual->sampleBounds[axis] - expected.sampleBounds[axis]) < 0.0003f,
            std::string(name) + ": literal panel-local sampling bound " + std::to_string(axis) + " differs");
    }
    Require(actual->sourceLeft >= 0 && actual->sourceTop >= 0 && actual->copyWidth > 0 && actual->copyHeight > 0
        && actual->sourceLeft + actual->copyWidth <= static_cast<int>(sourceWidth)
        && actual->sourceTop + actual->copyHeight <= static_cast<int>(sourceHeight),
        std::string(name) + ": source rectangle escapes available pixels");
    Require(actual->destinationLeft >= 0 && actual->destinationTop >= 0
        && actual->destinationLeft + actual->copyWidth <= static_cast<int>(actual->textureWidth)
        && actual->destinationTop + actual->copyHeight <= static_cast<int>(actual->textureHeight),
        std::string(name) + ": copy escapes padded texture");
    Require(actual->sampleBounds[0] < actual->sampleBounds[2]
        && actual->sampleBounds[1] < actual->sampleBounds[3], std::string(name) + ": sampling domain inverted");
}

void TestDpiAndFractionalOrigins()
{
    // Immutable, independently calculated pixel coordinates, not a second implementation.
    Check(980, 720, 1, 300, 200, 2560, 1600,
        {1152, 896, 220, 120, 1140, 880, 0, 0, {-78.848f, -79.104f, 1058.848f, 799.104f}}, "96 DPI");
    Check(1225, 900, 1.25f, 375.25f, 250.5f, 3200, 2000,
        {1472, 1152, 275, 150, 1426, 1101, 0, 0, {-98.528f, -98.848f, 1323.528f, 998.848f}}, "120 DPI fractional");
    Check(1470, 1080, 1.5f, 417, 224, 2560, 1600,
        {1728, 1344, 297, 104, 1710, 1320, 0, 0, {-118.272f, -118.656f, 1588.272f, 1198.656f}}, "144 DPI");
    Check(1960, 1440, 2, 834.25f, 448.5f, 5120, 3200,
        {2304, 1792, 674, 288, 2281, 1761, 0, 0, {-157.696f, -158.208f, 2117.696f, 1598.208f}}, "192 DPI fractional");
    Pass("96/120/144/192 DPI, independent fractional origins and continuous .001 inset literals");
}

void TestSourceEdgeClipping()
{
    Check(980, 720, 1, 20.25f, 10.5f, 2560, 1600,
        {1152, 896, 0, 0, 1081, 811, 59, 69, {-19.098f, -9.604f, 1058.848f, 799.104f}}, "top-left clipped");
    Check(980, 720, 1, 1700.25f, 1100.5f, 2560, 1600,
        {1152, 896, 1620, 1020, 940, 580, 0, 0, {-78.848f, -79.104f, 858.598f, 498.604f}}, "bottom-right clipped");
    Check(980, 720, 1, -900.25f, -650.5f, 2560, 1600,
        {1152, 896, 0, 0, 160, 150, 980, 730, {901.402f, 651.396f, 1058.848f, 799.104f}}, "mostly outside monitor");
    Pass("top/left/right/bottom clipping preserves panel-local valid domain without bucket overshoot");
}

void TestPaddingAndBucketLimits()
{
    Check(2, 1, 1, 30, 30, 2560, 1600,
        {64, 64, 16, 16, 30, 29, 0, 0, {-13.936f, -13.936f, 15.936f, 14.936f}}, "14 DIP padding floor");
    Check(50, 20, 1, 300.25f, 200.5f, 2560, 1600,
        {128, 64, 285, 185, 81, 51, 0, 0, {-14.872f, -14.936f, 64.872f, 34.936f}}, "15 DIP intermediate padding");
    Check(120, 60, 1.25f, 300.25f, 200.5f, 2560, 1600,
        {192, 128, 269, 169, 183, 123, 0, 0, {-30.808f, -30.872f, 150.808f, 90.872f}}, "fractional DIP intermediate padding");
    Check(16224, 16224, 1, 80, 80, 16384, 16384,
        {16384, 16384, 0, 0, 16384, 16384, 0, 0, {-63.616f, -63.616f, 16287.616f, 16287.616f}}, "maximum D3D11 extent");
    Require(!ComputeCaptureRegion(16225, 16224, 1, 80, 80, 32768, 32768), "Oversized bucket was accepted");
    Pass("14 DIP minimum, intermediate/80 DIP maximum, 64 pixel buckets and 16384 texture limit");
}

void TestInvalidAndNonfiniteInputs()
{
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float infinity = std::numeric_limits<float>::infinity();
    for (float invalid : {0.0f, -1.0f, nan, infinity, -infinity})
    {
        Require(!ComputeCaptureRegion(invalid, 720, 1, 300, 200, 2560, 1600), "Invalid panel width accepted");
        Require(!ComputeCaptureRegion(980, invalid, 1, 300, 200, 2560, 1600), "Invalid panel height accepted");
        Require(!ComputeCaptureRegion(980, 720, invalid, 300, 200, 2560, 1600), "Invalid DPI scale accepted");
    }
    for (float invalid : {nan, infinity, -infinity})
    {
        Require(!ComputeCaptureRegion(980, 720, 1, invalid, 200, 2560, 1600), "Nonfinite X origin accepted");
        Require(!ComputeCaptureRegion(980, 720, 1, 300, invalid, 2560, 1600), "Nonfinite Y origin accepted");
    }
    Require(!ComputeCaptureRegion(980, 720, 1, 300, 200, 0, 1600), "Zero source width accepted");
    Require(!ComputeCaptureRegion(980, 720, 1, 300, 200, 2560, 0), "Zero source height accepted");
    const auto huge = std::numeric_limits<std::uint32_t>::max();
    Require(!ComputeCaptureRegion(980, 720, 1, 300, 200, huge, 1600), "Unrepresentable source width accepted");
    Require(!ComputeCaptureRegion(980, 720, 1, 300, 200, 2560, huge), "Unrepresentable source height accepted");
    Require(!ComputeCaptureRegion(1e30f, 720, 1, 300, 200, 2560, 1600), "Overflow panel size accepted");
    Require(!ComputeCaptureRegion(980, 720, 1e30f, 300, 200, 2560, 1600), "Overflow padding accepted");
    Pass("nonpositive/nonfinite dimensions/DPI, nonfinite origins, empty sources and pre-cast overflow rejection");
}

void TestEmptyAndUnsafeIntersections()
{
    for (const auto& origin : {std::array<float, 2>{-1060, 200}, {2640, 200}, {300, -800}, {300, 1680}, {1e30f, 200}})
        Require(!ComputeCaptureRegion(980, 720, 1, origin[0], origin[1], 2560, 1600), "Empty intersection accepted");
    Require(!ComputeCaptureRegion(980, 720, 1, -1059.75f, 200, 2560, 1600),
        "Sub-inset intersection must not invert valid bounds or invent a sample domain");
    Require(!ComputeCaptureRegion(980, 720, 1, 0, 0, 1, 1), "Sub-inset source must not invent valid bounds");
    // 100 + 2*14 = 128 exactly, but fractional source enclosure would need 129 pixels.
    Require(!ComputeCaptureRegion(100, 1, 1, 24.25f, 30, 2560, 1600),
        "Fractional enclosure outside exact bucket must not produce an unsafe copy rectangle");
    Pass("empty/sub-inset source intersections and fractional enclosure beyond an exact bucket reject safely");
}
}

int main()
{
    try
    {
        TestDpiAndFractionalOrigins();
        TestSourceEdgeClipping();
        TestPaddingAndBucketLimits();
        TestInvalidAndNonfiniteInputs();
        TestEmptyAndUnsafeIntersections();
        std::cout << passed << " BackdropCaptureRegion groups passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
