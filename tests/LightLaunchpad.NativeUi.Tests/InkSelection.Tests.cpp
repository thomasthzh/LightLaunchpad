#include <array>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

// LLP_MATERIAL_TESTING seam: actual production selector, no renderer/device,
// no supplied output pixels, and no claim of actual composed contrast.
extern "C" int LLP_MaterialSelectInkForTest(int dpi, int valid, int confident,
    float target, std::uint32_t previousRgbPacked, const float* grid,
    std::size_t gridCount, std::int64_t* values, std::size_t valueCount);

namespace
{
using Grid = std::array<float, 16 * 12>;
constexpr std::uint32_t Black = 0x000000;
constexpr std::uint32_t White = 0xFFFFFF;
constexpr std::uint32_t Blue = 0x93A6BC;
int passed = 0;

Grid Uniform(float value)
{
    Grid grid = {};
    grid.fill(value);
    return grid;
}

Grid Alternating(float low, float high)
{
    Grid grid = {};
    for (int y = 0; y < 12; ++y)
        for (int x = 0; x < 16; ++x)
            grid[static_cast<std::size_t>(y * 16 + x)] = (x + y) % 2 ? high : low;
    return grid;
}

void Expect(const char* name, int dpi, bool valid, bool confident, float target,
    std::uint32_t previous, const Grid& grid, std::uint32_t rgb, bool halo)
{
    std::array<std::int64_t, 2> actual = {-1, -1};
    const int result = LLP_MaterialSelectInkForTest(dpi, valid ? 1 : 0,
        confident ? 1 : 0, target, previous, grid.data(), grid.size(),
        actual.data(), actual.size());
    std::cout << "METRIC InkSelection name=" << name << " dpi=" << dpi
        << " valid=" << valid << " confident=" << confident << " target=" << target
        << " rgb=" << actual[0] << " halo=" << actual[1]
        << " expectedRgb=" << rgb << " expectedHalo=" << halo << '\n';
    if (result != 0) throw std::runtime_error(std::string(name) + ": production selector seam failed.");
    if (actual[0] != rgb || actual[1] != (halo ? 1 : 0))
        throw std::runtime_error(std::string(name) + ": selected foreground/protection differs.");
}

void Pass(const char* name)
{
    ++passed;
    std::cout << "PASS " << name << '\n';
}

void TestValidUntrustedSelectsLightAndDarkForegroundButKeepsProtection()
{
    for (int dpi : {96, 144, 192})
    {
        // First assertion distinguishes the old confidence=false return of
        // previous white from a valid local choice of protected black.
        Expect("valid-untrusted-light", dpi, true, false, 4.5f, White, Uniform(.75f), Black, true);
        Expect("valid-untrusted-dark", dpi, true, false, 4.5f, Black, Uniform(.04f), White, true);
    }
    Pass("InkSelection_ValidUntrustedLocalForegroundRemainsProtected");
}

void TestComplexJumpUsesIndependentMaximinChoicesWithoutClaimingCleanInk()
{
    for (int dpi : {96, 144, 192})
    {
        // Independent contrast ranges: [.10,.60] gives black worst=3.0,
        // white worst=1.615; [.01,.25] gives black=1.2, white=3.5.
        // Neither pattern is certified clean, regardless of its chosen RGB.
        Expect("jump-black-maximin", dpi, true, false, 4.5f, White,
            Alternating(.10f, .60f), Black, true);
        Expect("jump-white-maximin", dpi, true, false, 4.5f, Black,
            Alternating(.01f, .25f), White, true);
    }
    Pass("InkSelection_ComplexSourceJumpChangesForegroundNotCleanConfidence");
}

void TestTrustedCleanThresholdsAndAmbiguousRetentionStayUnchanged()
{
    for (int dpi : {96, 144, 192})
    {
        // Samples sit on either side of the old .19/.17/.115 thresholds,
        // avoiding floating-point equality as a fixture artefact.
        Expect("trusted-glyph-bright", dpi, true, true, 4.5f, Blue, Uniform(.191f), Black, false);
        Expect("trusted-glyph-dark", dpi, true, true, 4.5f, Blue, Uniform(.169f), White, false);
        Expect("trusted-glyph-between", dpi, true, true, 4.5f, Blue, Uniform(.18f), Blue, true);
        Expect("trusted-focus-bright", dpi, true, true, 3.f, Blue, Uniform(.116f), Black, false);
        Expect("trusted-focus-below-black-margin", dpi, true, true, 3.f, Blue, Uniform(.114f), Blue, true);
        Expect("trusted-focus-dark-still-protected", dpi, true, true, 3.f, Blue, Uniform(.01f), Blue, true);
    }
    Pass("InkSelection_TrustedExistingCleanMarginsAndFocusGlintProtection");
}

void TestInvalidOrNonfiniteSamplesRetainPreviousProtectedInk()
{
    for (int dpi : {96, 144, 192})
    {
        Expect("invalid-light", dpi, false, false, 4.5f, Blue, Uniform(.75f), Blue, true);
        Expect("invalid-even-if-confident", dpi, false, true, 4.5f, Blue, Uniform(.75f), Blue, true);
        Expect("nan-untrusted", dpi, true, false, 4.5f, Blue,
            Uniform(std::numeric_limits<float>::quiet_NaN()), Blue, true);
        Expect("nan-trusted", dpi, true, true, 4.5f, Blue,
            Uniform(std::numeric_limits<float>::quiet_NaN()), Blue, true);
        Expect("negative-grid", dpi, true, false, 4.5f, Blue, Uniform(-.1f), Blue, true);
        Expect("out-of-range-grid", dpi, true, false, 4.5f, Blue, Uniform(1.1f), Blue, true);
    }
    Pass("InkSelection_InvalidSamplesNeverAcquireNewForegroundAuthority");
}

void TestUntrustedLocalChoiceDoesNotInheritPreviousBlue()
{
    for (int dpi : {96, 144, 192})
    {
        Expect("blue-previous-untrusted-light", dpi, true, false, 4.5f, Blue, Uniform(.75f), Black, true);
        Expect("blue-previous-untrusted-dark", dpi, true, false, 4.5f, Blue, Uniform(.04f), White, true);
        Expect("blue-previous-untrusted-focus", dpi, true, false, 3.f, Blue, Uniform(.75f), Black, true);
    }
    Pass("InkSelection_ValidLocalChoiceReplacesUnrelatedPreviousForeground");
}

void TestConfidenceOnlyControlsWhetherCleanInkIsAllowed()
{
    for (int dpi : {96, 144, 192})
    {
        Expect("bright-confident", dpi, true, true, 4.5f, White, Uniform(.75f), Black, false);
        Expect("bright-not-confident", dpi, true, false, 4.5f, White, Uniform(.75f), Black, true);
        Expect("dark-confident", dpi, true, true, 4.5f, Black, Uniform(.04f), White, false);
        Expect("dark-not-confident", dpi, true, false, 4.5f, Black, Uniform(.04f), White, true);
    }
    Pass("InkSelection_CleanConfidenceAndSampleValidityRemainDistinct");
}
}

int main()
{
    try
    {
        TestValidUntrustedSelectsLightAndDarkForegroundButKeepsProtection();
        TestComplexJumpUsesIndependentMaximinChoicesWithoutClaimingCleanInk();
        TestTrustedCleanThresholdsAndAmbiguousRetentionStayUnchanged();
        TestInvalidOrNonfiniteSamplesRetainPreviousProtectedInk();
        TestUntrustedLocalChoiceDoesNotInheritPreviousBlue();
        TestConfidenceOnlyControlsWhetherCleanInkIsAllowed();
        std::cout << "PASS InkSelection_All " << passed << "/6 (CPU selector only; not pixel acceptance)\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL InkSelection " << error.what() << '\n';
        return 1;
    }
}
