#include "SpotlightAlpha.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
using Pixel = std::uint32_t;
using Parameters = llp::spotlight::AlphaParameters;
int passed = 0;
volatile std::uint64_t benchmarkChecksum = 0;

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void Pass(const char* name)
{
    ++passed;
    std::cout << "PASS " << name << '\n';
}

// Frozen pre-optimization BGRA math from LightLaunchpad.NativeUi.cpp.
// The original feather is 44 physical pixels even at higher DPI; only radius scales.
double ReferenceRoundedCoverage(int x, int y, int widthPx, int heightPx, int radius)
{
    const double width = static_cast<double>(widthPx);
    const double height = static_cast<double>(heightPx);
    if (width <= 0.0 || height <= 0.0) return 0.0;
    const double r = std::max(1.0, std::min<double>(radius, std::min(width, height) * 0.5));
    const double centerX = width * 0.5;
    const double centerY = height * 0.5;
    const double halfW = width * 0.5;
    const double halfH = height * 0.5;
    const double px = static_cast<double>(x) + 0.5;
    const double py = static_cast<double>(y) + 0.5;
    const double qx = std::abs(px - centerX) - (halfW - r);
    const double qy = std::abs(py - centerY) - (halfH - r);
    const double outsideX = std::max(qx, 0.0);
    const double outsideY = std::max(qy, 0.0);
    const double outsideDistance = std::sqrt(outsideX * outsideX + outsideY * outsideY);
    const double insideDistance = std::min(std::max(qx, qy), 0.0);
    const double signedDistance = outsideDistance + insideDistance - r;
    return std::clamp(0.5 - signedDistance, 0.0, 1.0);
}

double ReferenceSmoothStep(double start, double end, double value)
{
    if (start == end) return value >= end ? 1.0 : 0.0;
    const double t = std::clamp((value - start) / (end - start), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

double ReferenceContentCoverage(int y, const Parameters& parameters)
{
    if (y < parameters.contentClip.top) return 1.0;
    const double py = static_cast<double>(y) + 0.5;
    const double feather = static_cast<double>(parameters.featherSizePx);
    const double top = ReferenceSmoothStep(static_cast<double>(parameters.contentClip.top),
        static_cast<double>(parameters.contentClip.top) + feather, py);
    const double bottom = 1.0 - ReferenceSmoothStep(
        static_cast<double>(parameters.contentClip.bottom) - feather,
        static_cast<double>(parameters.contentClip.bottom), py);
    return std::clamp(std::min(top, bottom), 0.0, 1.0);
}

bool ReferenceDiffers(Pixel left, Pixel right)
{
    const int lb = static_cast<int>(left & 0xFF), lg = static_cast<int>((left >> 8) & 0xFF);
    const int lr = static_cast<int>((left >> 16) & 0xFF), rb = static_cast<int>(right & 0xFF);
    const int rg = static_cast<int>((right >> 8) & 0xFF), rr = static_cast<int>((right >> 16) & 0xFF);
    return std::abs(lb - rb) + std::abs(lg - rg) + std::abs(lr - rr) > 12;
}

Pixel ReferenceBlend(Pixel base, Pixel content, double amount)
{
    amount = std::clamp(amount, 0.0, 1.0);
    const int bb = static_cast<int>(base & 0xFF), bg = static_cast<int>((base >> 8) & 0xFF);
    const int br = static_cast<int>((base >> 16) & 0xFF), cb = static_cast<int>(content & 0xFF);
    const int cg = static_cast<int>((content >> 8) & 0xFF), cr = static_cast<int>((content >> 16) & 0xFF);
    const auto b = static_cast<Pixel>(std::clamp(static_cast<int>(std::round(bb + (cb - bb) * amount)), 0, 255));
    const auto g = static_cast<Pixel>(std::clamp(static_cast<int>(std::round(bg + (cg - bg) * amount)), 0, 255));
    const auto r = static_cast<Pixel>(std::clamp(static_cast<int>(std::round(br + (cr - br) * amount)), 0, 255));
    return (r << 16) | (g << 8) | b;
}

Pixel ReferencePremultiply(Pixel pixel, std::uint8_t alpha)
{
    if (alpha == 0) return 0;
    if (alpha == 255) return (pixel & 0x00FFFFFF) | 0xFF000000;
    const auto b = static_cast<std::uint8_t>(((pixel & 0xFF) * alpha + 127) / 255);
    const auto g = static_cast<std::uint8_t>((((pixel >> 8) & 0xFF) * alpha + 127) / 255);
    const auto r = static_cast<std::uint8_t>((((pixel >> 16) & 0xFF) * alpha + 127) / 255);
    return (static_cast<Pixel>(alpha) << 24) | (static_cast<Pixel>(r) << 16)
        | (static_cast<Pixel>(g) << 8) | b;
}

void ReferenceApply(const Pixel* base, Pixel* full, int width, int height, const Parameters& parameters)
{
    if (!base || !full || width <= 0 || height <= 0) return;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const std::size_t index = static_cast<std::size_t>(y) * width + x;
            const double coverage = ReferenceRoundedCoverage(x, y, width, height, parameters.cornerRadiusPx);
            if (coverage <= 0.0) { full[index] = 0; continue; }
            const bool contentPixel = ReferenceDiffers(base[index], full[index]);
            const bool persistentControl = x >= parameters.auxiliary.left && x < parameters.auxiliary.right
                && y >= parameters.auxiliary.top && y < parameters.auxiliary.bottom;
            const double contentCoverage = contentPixel
                ? (persistentControl ? 1.0 : ReferenceContentCoverage(y, parameters)) : 1.0;
            if (contentPixel && contentCoverage < 1.0)
                full[index] = ReferenceBlend(base[index], full[index], contentCoverage);
            const auto targetAlpha = contentPixel ? static_cast<std::uint8_t>(std::round(parameters.glassAlpha
                + (255 - parameters.glassAlpha) * contentCoverage)) : parameters.glassAlpha;
            const auto alpha = static_cast<std::uint8_t>(std::clamp(
                static_cast<int>(std::round(targetAlpha * coverage)), 0, 255));
            full[index] = ReferencePremultiply(full[index], alpha);
        }
    }
}

std::vector<Pixel> MakePixels(int width, int height, std::uint32_t seed)
{
    std::mt19937 random(seed);
    std::vector<Pixel> result(static_cast<std::size_t>(width) * height);
    for (auto& pixel : result) pixel = random();
    return result;
}

void Compare(const std::vector<Pixel>& base, const std::vector<Pixel>& full,
    int width, int height, const Parameters& parameters)
{
    auto expected = full;
    ReferenceApply(base.data(), expected.data(), width, height, parameters);
    constexpr Pixel sentinel = 0x1A2B3C4Du;
    auto guardedBase = base, guardedFull = full;
    guardedBase.insert(guardedBase.begin(), sentinel); guardedBase.push_back(sentinel);
    guardedFull.insert(guardedFull.begin(), sentinel); guardedFull.push_back(sentinel);
    llp::spotlight::ApplyAlpha(guardedBase.data() + 1, guardedFull.data() + 1, width, height, parameters);
    Require(guardedFull.front() == sentinel && guardedFull.back() == sentinel,
        "Alpha processing wrote outside the full buffer.");
    Require(guardedBase.front() == sentinel && guardedBase.back() == sentinel
        && std::equal(base.begin(), base.end(), guardedBase.begin() + 1), "Alpha processing mutated the base buffer.");
    for (std::size_t index = 0; index < expected.size(); ++index)
    {
        if (expected[index] != guardedFull[index + 1])
            throw std::runtime_error("Byte mismatch at " + std::to_string(width) + "x" + std::to_string(height)
                + " radius " + std::to_string(parameters.cornerRadiusPx) + " index " + std::to_string(index));
    }
}

void TestDimensionsRadiiAndDpi()
{
    for (const auto& dimensions : std::vector<std::vector<int>>{
        {1, 1}, {1, 7}, {2, 2}, {3, 5}, {17, 11}, {37, 29}, {520, 420}, {1470, 1080}})
    {
        const int width = dimensions[0], height = dimensions[1];
        const auto base = MakePixels(width, height, 1), full = MakePixels(width, height, 2);
        for (const int radius : {0, 1, 8, 51, std::min(width, height) * 2})
        {
            Parameters parameters;
            parameters.cornerRadiusPx = radius;
            parameters.contentClip = {7, height / 4, width - 7, height - 17};
            parameters.auxiliary = {width / 3, height - 28, width * 2 / 3, height - 8};
            Compare(base, full, width, height, parameters);
        }
    }
    for (const int dpi : {96, 144, 192})
    {
        const int width = 520 * dpi / 96, height = 420 * dpi / 96;
        Parameters parameters;
        parameters.cornerRadiusPx = 34 * dpi / 96;
        parameters.contentClip = {20 * dpi / 96, 96 * dpi / 96, width - 20 * dpi / 96, height - 60 * dpi / 96};
        parameters.auxiliary = {40 * dpi / 96, height - 48 * dpi / 96, width - 40 * dpi / 96, height - 16 * dpi / 96};
        Compare(MakePixels(width, height, 3), MakePixels(width, height, 4), width, height, parameters);
    }
    Pass("exact rounded BGRA output across tiny, clamped-radius and 100/150/200-percent DPI images");
}

void TestDiffThresholdAndFeather()
{
    constexpr int width = 23, height = 121;
    std::vector<Pixel> base(width * height, 0xA0404040u), full = base;
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            full[static_cast<std::size_t>(y) * width + x] = x % 3 == 0 ? 0xF0444444u
                : (x % 3 == 1 ? 0x70454444u : 0x00F01870u);
    full[90 * width + 12] = 0x00F01870u;
    Parameters parameters;
    parameters.contentClip = {0, 21, width, 103};
    parameters.auxiliary = {5, 80, 12, 111};
    Compare(base, full, width, height, parameters);
    auto actual = full;
    llp::spotlight::ApplyAlpha(base.data(), actual.data(), width, height, parameters);
    const int y = 30;
    Require((actual[y * width + 3] >> 24) == 200, "RGB difference sum 12 must remain material alpha.");
    Require((actual[y * width + 4] >> 24) > 200 && (actual[y * width + 4] >> 24) < 255,
        "RGB difference sum 13 must receive the row feather.");
    Require((actual[90 * width + 5] >> 24) == 255, "Auxiliary left/top interior must remain opaque.");
    Require((actual[90 * width + 12] >> 24) < 255, "Auxiliary right is exclusive.");
    Require((actual[79 * width + 5] >> 24) < 255, "Auxiliary top exterior must remain feathered.");
    Require((actual[80 * width + 5] >> 24) == 255, "Auxiliary top is inclusive.");
    Require((actual[111 * width + 5] >> 24) == 200, "Auxiliary bottom is exclusive.");
    Pass("content threshold 12/13, feather and exclusive auxiliary edges preserved");
}

void TestRoundingAndAlphaEndpoints()
{
    for (const std::uint8_t alpha : {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{128}, std::uint8_t{200}, std::uint8_t{255}})
    {
        Parameters parameters;
        parameters.cornerRadiusPx = 12;
        parameters.glassAlpha = alpha;
        parameters.contentClip = {0, 7, 31, 39};
        for (const int feather : {0, 1, 44})
        {
            parameters.featherSizePx = feather;
            Compare(MakePixels(31, 47, 5), MakePixels(31, 47, 6), 31, 47, parameters);
        }
    }
    Pass("premultiplication/feather rounding and alpha endpoints remain byte exact");
}

void TestAliasedAndInvalidBuffers()
{
    Parameters parameters;
    parameters.cornerRadiusPx = 11;
    parameters.contentClip = {0, 9, 27, 35};
    auto expected = MakePixels(27, 39, 7), actual = expected;
    ReferenceApply(expected.data(), expected.data(), 27, 39, parameters);
    llp::spotlight::ApplyAlpha(actual.data(), actual.data(), 27, 39, parameters);
    Require(actual == expected, "Aliased base/full output differs.");
    Pixel pixel = 0xDEADBEEFu;
    llp::spotlight::ApplyAlpha(nullptr, &pixel, 1, 1, parameters);
    llp::spotlight::ApplyAlpha(&pixel, nullptr, 1, 1, parameters);
    llp::spotlight::ApplyAlpha(&pixel, &pixel, 0, 1, parameters);
    llp::spotlight::ApplyAlpha(&pixel, &pixel, 1, 0, parameters);
    llp::spotlight::ApplyAlpha(&pixel, &pixel, -1, 1, parameters);
    Require(pixel == 0xDEADBEEFu, "Invalid inputs must be unchanged.");
    Pass("aliased buffers and null/empty/negative input boundaries");
}

// Independent frozen Host IsPointInsideRoundedRect integer hit-test rule.
// This is deliberately not the antialiased visual coverage or corner-fill kernel.
bool ReferenceCompositionHit(int x, int y, int width, int height, int radius)
{
    if (x < 0 || x >= width || y < 0 || y >= height) return false;
    const int r = std::clamp(radius, 1, std::max(1, std::min(width, height) / 2));
    if ((x >= r && x < width - r) || (y >= r && y < height - r)) return true;
    const int centerX = x < r ? r : width - r - 1;
    const int centerY = y < r ? r : height - r - 1;
    const std::int64_t dx = static_cast<std::int64_t>(x) - centerX;
    const std::int64_t dy = static_cast<std::int64_t>(y) - centerY;
    return dx * dx + dy * dy <= static_cast<std::int64_t>(r) * r;
}

void CompareCompositionHitMask(int width, int height, int radius)
{
    constexpr Pixel canary = 0xDEADBEEFu;
    const std::size_t count = static_cast<std::size_t>(width) * height;
    std::vector<Pixel> guarded(count + 2, canary);
    llp::spotlight::FillCompositionHitMask(guarded.data() + 1, width, height, radius);
    Require(guarded.front() == canary && guarded.back() == canary,
        "Composition hit mask wrote outside its owned buffer.");
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const Pixel expected = ReferenceCompositionHit(x, y, width, height, radius)
                ? 0x01000000u : 0u;
            const Pixel actual = guarded[static_cast<std::size_t>(y) * width + x + 1];
            if (actual != expected)
                throw std::runtime_error("Composition hit mask mismatch at "
                    + std::to_string(width) + "x" + std::to_string(height)
                    + " radius " + std::to_string(radius) + " point "
                    + std::to_string(x) + "," + std::to_string(y));
        }
    }
}

void TestCompositionHitMaskPreservesRoundedInputShape()
{
    for (const int dpi : {96, 144, 192})
    {
        const int width = 980 * dpi / 96, height = 720 * dpi / 96;
        CompareCompositionHitMask(width, height, 34 * dpi / 96);
    }
    for (const auto& dimensions : std::vector<std::vector<int>>{
        {1, 1}, {1, 7}, {7, 1}, {2, 2}, {3, 5}, {5, 3}, {17, 11}, {37, 29}})
    {
        for (const int radius : {-7, 0, 1, 2, 8, std::min(dimensions[0], dimensions[1]) * 2})
            CompareCompositionHitMask(dimensions[0], dimensions[1], radius);
    }
    Pixel cardinal[25] = {};
    llp::spotlight::FillCompositionHitMask(cardinal, 5, 5, 2);
    Require(cardinal[0] == 0 && cardinal[4] == 0 && cardinal[20] == 0 && cardinal[24] == 0,
        "Rounded exterior corners must pass through with alpha zero.");
    Require(cardinal[2] == 0x01000000u && cardinal[10] == 0x01000000u
            && cardinal[14] == 0x01000000u && cardinal[22] == 0x01000000u,
        "The exact circular boundary must retain nonzero input alpha and zero RGB.");
    Pixel untouched = 0xDEADBEEFu;
    llp::spotlight::FillCompositionHitMask(nullptr, 1, 1, 1);
    for (const auto& dimensions : std::vector<std::vector<int>>{
        {0, 1}, {1, 0}, {-1, 1}, {1, -1}, {-1, -1}})
        llp::spotlight::FillCompositionHitMask(&untouched, dimensions[0], dimensions[1], 1);
    Require(untouched == 0xDEADBEEFu, "Invalid hit-mask input must not modify the buffer.");
    Pass("composition hit mask matches all Host pixels at 96/144/192 DPI, rounded/clamped tiny shapes and guard canaries");
}

double Percentile(std::vector<double> values, double percentile)
{
    std::sort(values.begin(), values.end());
    return values[static_cast<std::size_t>(std::ceil(values.size() * percentile)) - 1];
}

template <typename Apply>
double Measure(const std::vector<Pixel>& base, const std::vector<Pixel>& full,
    int width, int height, const Parameters& parameters, Apply apply)
{
    auto work = full;
    const auto start = std::chrono::steady_clock::now();
    apply(base.data(), work.data(), width, height, parameters);
    const auto end = std::chrono::steady_clock::now();
    benchmarkChecksum += work[work.size() / 2];
    return std::chrono::duration<double, std::milli>(end - start).count();
}

void Benchmark(const char* outputPath)
{
    std::ofstream output(outputPath);
    Require(output.is_open(), "Could not open alpha benchmark output.");
    output << std::fixed << std::setprecision(4)
        << "{\"schemaVersion\":1,\"iterations\":21,\"warmupPairs\":2,\"reference\":\"frozen pre-optimization alpha math\","
        << "\"candidate\":\"production allocation-free row-feather/corner-only kernel\",\"samples\":[";
    bool first = true;
    for (const auto& dimensions : std::vector<std::vector<int>>{{1470, 1080}, {2560, 1600}})
    {
        const int width = dimensions[0], height = dimensions[1];
        const auto base = MakePixels(width, height, 8);
        auto full = base;
        const auto content = MakePixels(width, height, 9);
        for (std::size_t index = 0; index < full.size(); ++index)
            if (index % 10 < 3) full[index] = content[index];
        Parameters parameters;
        parameters.cornerRadiusPx = 51;
        parameters.contentClip = {30, 150, width - 30, height - 75};
        parameters.auxiliary = {60, height - 60, width - 60, height - 20};
        Compare(base, full, width, height, parameters);
        for (int warmup = 0; warmup < 2; ++warmup)
        {
            Measure(base, full, width, height, parameters, ReferenceApply);
            Measure(base, full, width, height, parameters, llp::spotlight::ApplyAlpha);
        }
        std::vector<double> baseline, candidate;
        for (int iteration = 0; iteration < 21; ++iteration)
        {
            if (iteration % 2 == 0)
            {
                baseline.push_back(Measure(base, full, width, height, parameters, ReferenceApply));
                candidate.push_back(Measure(base, full, width, height, parameters, llp::spotlight::ApplyAlpha));
            }
            else
            {
                candidate.push_back(Measure(base, full, width, height, parameters, llp::spotlight::ApplyAlpha));
                baseline.push_back(Measure(base, full, width, height, parameters, ReferenceApply));
            }
        }
        std::cout << "BENCH " << width << 'x' << height << " original P50/P95 "
            << Percentile(baseline, .5) << '/' << Percentile(baseline, .95) << " ms candidate "
            << Percentile(candidate, .5) << '/' << Percentile(candidate, .95) << " ms\n";
        if (!first) output << ',';
        first = false;
        output << "{\"width\":" << width << ",\"height\":" << height << ",\"byteExact\":true"
            << ",\"referenceP50Ms\":" << Percentile(baseline, .5) << ",\"referenceP95Ms\":" << Percentile(baseline, .95)
            << ",\"candidateP50Ms\":" << Percentile(candidate, .5) << ",\"candidateP95Ms\":" << Percentile(candidate, .95)
            << ",\"referenceSamplesMs\":[";
        for (std::size_t index = 0; index < baseline.size(); ++index)
        {
            if (index) output << ',';
            output << baseline[index];
        }
        output << "],\"candidateSamplesMs\":[";
        for (std::size_t index = 0; index < candidate.size(); ++index)
        {
            if (index) output << ',';
            output << candidate[index];
        }
        output << "]}";
    }
    output << "]}";
}
}

int main(int argc, char** argv)
{
    try
    {
        TestDimensionsRadiiAndDpi();
        TestDiffThresholdAndFeather();
        TestRoundingAndAlphaEndpoints();
        TestAliasedAndInvalidBuffers();
        TestCompositionHitMaskPreservesRoundedInputShape();
        if (argc == 2) Benchmark(argv[1]);
        std::cout << passed << " SpotlightAlpha groups passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
