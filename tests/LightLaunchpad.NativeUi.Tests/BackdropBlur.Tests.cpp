#include "BackdropBlur.h"
// Compile the real implementation here to verify its private arithmetic without
// adding a test-only production API or copying the optimized formula.
#include "../../src/LightLaunchpad.NativeUi/BackdropBlur.cpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace
{
using Pixel = std::uint32_t;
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

// Frozen pre-optimization reference: LightLaunchpad.NativeUi.cpp lines 4625-4801.
// In particular its divisor grows at the leading edge; this is NOT a conventional
// fixed-size clamped box, and changing that would change the current material.
template <typename Work>
void ReferenceRanges(int itemCount, bool threaded, Work&& work)
{
    if (itemCount <= 0) return;
    const unsigned int workerCount = threaded ? std::min({4u,
        std::max(1u, std::thread::hardware_concurrency()),
        static_cast<unsigned int>(itemCount)}) : 1u;
    if (workerCount <= 1) { work(0, itemCount); return; }
    const auto runRange = [&](unsigned int worker) {
        work(static_cast<int>(static_cast<std::uint64_t>(itemCount) * worker / workerCount),
            static_cast<int>(static_cast<std::uint64_t>(itemCount) * (worker + 1) / workerCount));
    };
    std::vector<std::thread> workers;
    unsigned int launched = 0;
    try
    {
        workers.reserve(workerCount - 1);
        for (; launched + 1 < workerCount; ++launched)
            workers.emplace_back([&, launched]() { runRange(launched); });
    }
    catch (...)
    {
        for (auto& worker : workers) worker.join();
        for (unsigned int worker = launched; worker < workerCount; ++worker) runRange(worker);
        return;
    }
    runRange(workerCount - 1);
    for (auto& worker : workers) worker.join();
}

void ReferenceHorizontal(Pixel* src, Pixel* dst, int width, int height, int radius, bool threaded)
{
    ReferenceRanges(height, threaded, [&](int firstRow, int lastRow) {
        for (int y = firstRow; y < lastRow; ++y)
        {
            const int rowOffset = y * width;
            std::uint64_t r = 0, g = 0, b = 0, a = 0;
            int count = 0;
            for (int x = -radius; x <= radius; ++x)
            {
                const Pixel pixel = src[rowOffset + std::clamp(x, 0, width - 1)];
                b += (pixel >> 0) & 0xFF; g += (pixel >> 8) & 0xFF;
                r += (pixel >> 16) & 0xFF; a += (pixel >> 24) & 0xFF;
                count++;
            }
            for (int x = 0; x < width; ++x)
            {
                dst[rowOffset + x] = static_cast<Pixel>(
                    (a / count) << 24 | (r / count) << 16 | (g / count) << 8 | (b / count));
                const int left = std::max(0, x - radius);
                const int right = std::min(width - 1, x + radius + 1);
                if (right < width)
                {
                    const Pixel pixel = src[rowOffset + right];
                    b += (pixel >> 0) & 0xFF; g += (pixel >> 8) & 0xFF;
                    r += (pixel >> 16) & 0xFF; a += (pixel >> 24) & 0xFF;
                    count++;
                }
                if (x - radius - 1 >= 0)
                {
                    const Pixel pixel = src[rowOffset + left - 1];
                    b -= (pixel >> 0) & 0xFF; g -= (pixel >> 8) & 0xFF;
                    r -= (pixel >> 16) & 0xFF; a -= (pixel >> 24) & 0xFF;
                    count--;
                }
            }
        }
    });
}

void ReferenceVertical(Pixel* src, Pixel* dst, int width, int height, int radius, bool threaded)
{
    ReferenceRanges(width, threaded, [&](int firstColumn, int lastColumn) {
        for (int x = firstColumn; x < lastColumn; ++x)
        {
            std::uint64_t r = 0, g = 0, b = 0, a = 0;
            int count = 0;
            for (int y = -radius; y <= radius; ++y)
            {
                const Pixel pixel = src[std::clamp(y, 0, height - 1) * width + x];
                b += (pixel >> 0) & 0xFF; g += (pixel >> 8) & 0xFF;
                r += (pixel >> 16) & 0xFF; a += (pixel >> 24) & 0xFF;
                count++;
            }
            for (int y = 0; y < height; ++y)
            {
                dst[y * width + x] = static_cast<Pixel>(
                    (a / count) << 24 | (r / count) << 16 | (g / count) << 8 | (b / count));
                const int top = std::max(0, y - radius);
                const int bottom = std::min(height - 1, y + radius + 1);
                if (bottom < height)
                {
                    const Pixel pixel = src[bottom * width + x];
                    b += (pixel >> 0) & 0xFF; g += (pixel >> 8) & 0xFF;
                    r += (pixel >> 16) & 0xFF; a += (pixel >> 24) & 0xFF;
                    count++;
                }
                if (y - radius - 1 >= 0)
                {
                    const Pixel pixel = src[(top - 1) * width + x];
                    b -= (pixel >> 0) & 0xFF; g -= (pixel >> 8) & 0xFF;
                    r -= (pixel >> 16) & 0xFF; a -= (pixel >> 24) & 0xFF;
                    count--;
                }
            }
        }
    });
}

void ReferenceBlur(Pixel* pixels, int width, int height, int radius, bool threaded)
{
    if (!pixels || radius <= 0 || width <= 0 || height <= 0) return;
    std::vector<Pixel> temp(static_cast<std::size_t>(width) * height);
    for (int pass = 0; pass < 3; ++pass)
    {
        ReferenceHorizontal(pixels, temp.data(), width, height, radius, threaded);
        ReferenceVertical(temp.data(), pixels, width, height, radius, threaded);
    }
}

std::vector<Pixel> MakePixels(int width, int height)
{
    std::vector<Pixel> result(static_cast<std::size_t>(width) * height);
    std::uint32_t state = 0x12AE98D5u;
    for (auto& pixel : result)
    {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        pixel = state;
    }
    return result;
}

void TestLeadingEdgeContract()
{
    std::vector<Pixel> pixels = {0u, 0xFFFFFFFFu};
    llp::backdrop::Blur(pixels.data(), 2, 1, 1);
    Require(pixels == std::vector<Pixel>{0x65656565u, 0x66666666u},
        "Blur changed the original integer rounding or growing leading-edge divisor.");
    Pass("BackdropBlur_LeadingEdgeContract");
}

void TestMatchesAllChannelsAndDimensions()
{
    for (int width : {1, 2, 3, 7, 31, 67})
        for (int height : {1, 2, 5, 19, 43})
            for (int radius : {1, 3, 12, 53})
            {
                auto expected = MakePixels(width, height);
                auto actual = expected;
                ReferenceBlur(expected.data(), width, height, radius, false);
                llp::backdrop::Blur(actual.data(), width, height, radius);
                Require(actual == expected, "Blur pixels differ from the frozen original BGRA reference.");
            }
    Pass("BackdropBlur_120OddTinyAndOversizeRadiusCases");
}

void TestInvalidAndConstantInputs()
{
    llp::backdrop::Blur(nullptr, 10, 10, 12);
    for (const auto& dimensions : std::vector<std::vector<int>>{
        {0, 1, 12}, {1, 0, 12}, {-1, 1, 12}, {1, -1, 12}, {1, 1, 0}, {1, 1, -1}})
    {
        Pixel pixel = 0xD74A210Fu;
        llp::backdrop::Blur(&pixel, dimensions[0], dimensions[1], dimensions[2]);
        Require(pixel == 0xD74A210Fu, "Invalid or identity blur modified its input.");
    }
    for (Pixel constant : {0u, 0xFFFFFFFFu, 0x0080FF10u, 0xD74A210Fu})
    {
        std::vector<Pixel> pixels(37 * 29, constant);
        llp::backdrop::Blur(pixels.data(), 37, 29, 12);
        Require(std::all_of(pixels.begin(), pixels.end(),
            [constant](Pixel pixel) { return pixel == constant; }), "Constant BGRA channel changed.");
    }
    Pass("BackdropBlur_InvalidAndConstantInputs");
}

void TestWideSumsRetainOversizeRadiusCompatibility()
{
    Pixel pixel = 0xFFFFFFFFu;
    const int radius = std::numeric_limits<std::uint32_t>::max() / 255u / 2u + 1u;
    llp::backdrop::Blur(&pixel, 1, 1, radius);
    Require(pixel == 0xFFFFFFFFu, "Large-radius channel sums overflowed the narrow accumulator.");
    Pass("BackdropBlur_WideSumsRetainOversizeRadiusCompatibility");
}

void RequireExactChannelAverage(int count, std::uint64_t sum)
{
    llp::backdrop::ChannelSum<std::uint32_t> channels;
    channels.blue = static_cast<std::uint32_t>(sum);
    channels.green = static_cast<std::uint32_t>(255ULL * count - sum);
    channels.red = static_cast<std::uint32_t>(sum / 2);
    channels.alpha = static_cast<std::uint32_t>(std::min(sum + count - 1, 255ULL * count));
    const Pixel expected = (channels.alpha / count) << 24 | (channels.red / count) << 16 |
        (channels.green / count) << 8 | channels.blue / count;
    Require(channels.Average(llp::backdrop::Divider(count)) == expected,
        "Exact reciprocal changed a BGRA channel's floor division.");
}

void TestExactReciprocalBoundsAndRounding()
{
    // Includes exhaustive sums for the actual radius-12 divisors 25 through 38.
    for (int count = 1; count <= 128; ++count)
        for (std::uint64_t sum = 0; sum <= 255u * count; ++sum)
            RequireExactChannelAverage(count, sum);
    for (int count : {129, 255, 256, 257, 1023, 2047, 4095, 4096, 4097})
        for (std::uint64_t sum = 0; sum <= 255u * count; ++sum)
            RequireExactChannelAverage(count, sum);
    for (int count = 1; count <= 4096; ++count)
        for (int quotient = 0; quotient <= 255; ++quotient)
            for (int offset : {-1, 0, 1})
            {
                const auto sum = static_cast<std::int64_t>(count) * quotient + offset;
                if (sum >= 0 && sum <= 255LL * count) RequireExactChannelAverage(count, sum);
            }
    Pass("BackdropBlur_ExactReciprocalBoundsAndRounding");
}

void TestReciprocalToDivisionBoundaryPixels()
{
    for (int radius : {1364, 1365, 2047, 2048})
    {
        auto expected = MakePixels(5, 7), actual = expected;
        ReferenceBlur(expected.data(), 5, 7, radius, false);
        llp::backdrop::Blur(actual.data(), 5, 7, radius);
        Require(actual == expected, "Switching from reciprocal to division changed pixel output.");
    }
    Pass("BackdropBlur_ReciprocalToDivisionBoundaryPixels");
}

double Percentile(std::vector<double> samples, double fraction)
{
    std::sort(samples.begin(), samples.end());
    return samples[static_cast<std::size_t>(fraction * (samples.size() - 1))];
}

template <typename Blur>
double Measure(const std::vector<Pixel>& input, int width, int height, Blur&& blur)
{
    auto pixels = input;
    const auto start = std::chrono::steady_clock::now();
    blur(pixels.data(), width, height, 12);
    const auto end = std::chrono::steady_clock::now();
    benchmarkChecksum += pixels.front() + pixels.back();
    return std::chrono::duration<double, std::milli>(end - start).count();
}

void Benchmark(const char* outputPath)
{
    std::ofstream output(outputPath);
    Require(output.is_open(), "Could not open benchmark output.");
    output << std::fixed << std::setprecision(4)
        << "{\"schemaVersion\":1,\"radius\":12,\"pairs\":3,\"iterations\":21,"
        << "\"warmupPairs\":2,\"hardwareConcurrency\":" << std::thread::hardware_concurrency()
        << ",\"referenceMaxThreadCreationsPerCall\":18,\"candidateMaxThreadCreationsPerCall\":12,"
        << "\"reference\":\"frozen original / column-major vertical\","
        << "\"candidate\":\"row-major vertical / three bounded lanes / exact bounded reciprocal\",\"samples\":[";
    bool first = true;
    for (const auto& dimensions : std::vector<std::vector<int>>{
        {520, 420}, {980, 720}, {1470, 1080}, {2560, 1600}})
    {
        const int width = dimensions[0], height = dimensions[1];
        const auto input = MakePixels(width, height);
        auto expected = input, actual = input;
        ReferenceBlur(expected.data(), width, height, 12, true);
        llp::backdrop::Blur(actual.data(), width, height, 12);
        Require(actual == expected, "Benchmark-sized pixels differ from original reference.");
        const auto oldBlur = [](Pixel* p, int w, int h, int r) { ReferenceBlur(p, w, h, r, true); };
        for (int warm = 0; warm < 2; ++warm)
        {
            Measure(input, width, height, oldBlur);
            Measure(input, width, height, llp::backdrop::Blur);
        }
        std::vector<double> baseline, candidate;
        for (int iteration = 0; iteration < 21; ++iteration)
        {
            // Alternate order to reduce first/second temperature/cache bias.
            if (iteration % 2 == 0)
            {
                baseline.push_back(Measure(input, width, height, oldBlur));
                candidate.push_back(Measure(input, width, height, llp::backdrop::Blur));
            }
            else
            {
                candidate.push_back(Measure(input, width, height, llp::backdrop::Blur));
                baseline.push_back(Measure(input, width, height, oldBlur));
            }
        }
        const double oldP50 = Percentile(baseline, .5), newP50 = Percentile(candidate, .5);
        const double oldP95 = Percentile(baseline, .95), newP95 = Percentile(candidate, .95);
        std::cout << "BENCH " << width << 'x' << height << " original P50/P95 " << oldP50
            << '/' << oldP95 << " ms candidate " << newP50 << '/' << newP95 << " ms\n";
        if (!first) output << ',';
        first = false;
        output << "{\"width\":" << width << ",\"height\":" << height
            << ",\"referenceP50Ms\":" << oldP50 << ",\"referenceP95Ms\":" << oldP95
            << ",\"candidateP50Ms\":" << newP50 << ",\"candidateP95Ms\":" << newP95
            << ",\"byteExact\":true,\"referenceSamplesMs\":[";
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
        TestLeadingEdgeContract();
        TestMatchesAllChannelsAndDimensions();
        TestInvalidAndConstantInputs();
        TestWideSumsRetainOversizeRadiusCompatibility();
        TestExactReciprocalBoundsAndRounding();
        TestReciprocalToDivisionBoundaryPixels();
        if (argc == 2) Benchmark(argv[1]);
        std::cout << passed << " BackdropBlur groups passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << '\n';
        return 1;
    }
}
