#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

extern "C" int LLP_MaterialRenderOpticsPixels(
    int dpi, int rotation, int mode, std::uint8_t* output, std::size_t outputSize);

namespace
{
constexpr std::array<int, 5> Dpis = {96, 120, 144, 168, 192};
struct Knot
{
    int fixture;
    const char* region;
    int x, y;
    std::array<int, 3> expectedX, expectedY;
    bool oldDomainDiffers;
};

// Fixed independent CPU literals, not recorded native output. Provenance:
// artifacts/zenit-corner-20261012/corner-ray-literals.json and
// sampling-domain-targets.json, pin42f435480bc9dfc6b548928f451cf6475a84a4e6.
// The existing180 direction-only assertions remain unchanged elsewhere.
constexpr std::array<Knot, 30> Knots = {{
    {0, "TL", 9, 20, {125, 121, 117}, {214, 212, 210}, false},
    {0, "TR", 970, 20, {43, 47, 51}, {214, 212, 210}, false},
    {0, "BL", 9, 699, {125, 121, 117}, {202, 204, 206}, false},
    {0, "BR", 970, 699, {43, 47, 51}, {202, 204, 206}, false},
    {0, "left-near-edge-valid", 5, 360, {98, 98, 98}, {209, 209, 209}, true},
    {0, "left-near-edge-valid", 6, 360, {116, 112, 107}, {209, 209, 209}, false},
    {1, "TL", 8, 33, {128, 124, 119}, {29, 28, 26}, false},
    {1, "TR", 1216, 33, {18, 22, 27}, {29, 28, 26}, false},
    {1, "BL", 8, 866, {128, 124, 119}, {235, 236, 238}, false},
    {1, "BR", 1216, 866, {18, 22, 27}, {235, 236, 238}, false},
    {1, "left-near-edge-valid", 4, 450, {59, 59, 59}, {133, 133, 133}, true},
    {1, "left-near-edge-valid", 5, 450, {59, 59, 59}, {133, 133, 133}, true},
    {2, "TL", 29, 14, {247, 245, 243}, {169, 166, 162}, false},
    {2, "TR", 1440, 14, {133, 135, 137}, {169, 166, 162}, false},
    {2, "BL", 29, 1065, {247, 245, 243}, {199, 202, 206}, false},
    {2, "BR", 1440, 1065, {133, 135, 137}, {199, 202, 206}, false},
    {2, "left-near-edge-valid", 4, 540, {19, 19, 19}, {57, 57, 57}, true},
    {2, "left-near-edge-valid", 5, 540, {22, 19, 19}, {57, 57, 57}, true},
    {3, "TL", 17, 35, {208, 206, 203}, {24, 22, 20}, false},
    {3, "TR", 1697, 35, {150, 152, 155}, {24, 22, 20}, false},
    {3, "BL", 17, 1224, {208, 206, 203}, {192, 194, 196}, false},
    {3, "BR", 1697, 1224, {150, 152, 155}, {192, 194, 196}, false},
    {3, "left-near-edge-valid", 4, 630, {236, 236, 236}, {237, 237, 237}, true},
    {3, "left-near-edge-valid", 5, 630, {31, 26, 19}, {237, 237, 237}, false},
    {4, "TL", 19, 40, {221, 219, 216}, {39, 38, 36}, false},
    {4, "TR", 1940, 40, {115, 117, 120}, {39, 38, 36}, false},
    {4, "BL", 19, 1399, {221, 219, 216}, {25, 26, 28}, false},
    {4, "BR", 1940, 1399, {115, 117, 120}, {25, 26, 28}, false},
    {4, "left-near-edge-valid", 4, 720, {235, 229, 221}, {161, 161, 161}, false},
    {4, "left-near-edge-valid", 5, 720, {40, 35, 28}, {161, 161, 161}, false}
}};

struct BoundaryLiterals { int fixture, rotation, left, right, top, bottom; };
// Independent extension of the same encoded-ramp oracle to first interior
// pixels. Intersect raw capture rectangle BEFORE bucket*.001 inset; interpolate
// independently sRGB-decoded real texels, then encode/round. Raw upright source
// margins(left,top,right,bottom), from fixture crop(165,171) and source dimensions
// (crop.right+139,crop.bottom+141), are rotation0:(165,171,139,141),
// rotation1:(141,165,171,139), rotation2:(139,141,165,171),
// rotation3:(171,139,141,165).80DIP pad;64physical-pixel buckets.
// At168/192DPI these fixed targets specifically distinguish source clipping
// from assuming an infinitely populated padded capture. No runtime oracle calls
// a production geometry/domain helper.
constexpr std::array<BoundaryLiterals, 20> Boundaries = {{
    {0, 0, 98, 70, 98, 62}, {0, 1, 98, 70, 98, 62},
    {0, 2, 98, 70, 98, 62}, {0, 3, 98, 70, 98, 62},
    {1, 0, 59, 87, 58, 206}, {1, 1, 59, 87, 58, 206},
    {1, 2, 59, 87, 58, 206}, {1, 3, 59, 87, 58, 206},
    {2, 0, 19, 105, 19, 93}, {2, 1, 19, 105, 19, 93},
    {2, 2, 19, 105, 19, 93}, {2, 3, 19, 105, 19, 93},
    {3, 0, 236, 120, 235, 237}, {3, 1, 236, 122, 235, 235},
    {3, 2, 238, 122, 235, 237}, {3, 3, 236, 122, 237, 237},
    {4, 0, 197, 97, 196, 86}, {4, 1, 235, 139, 196, 82},
    {4, 2, 239, 139, 234, 124}, {4, 3, 197, 101, 238, 124}
}};

using Frame = std::vector<std::uint8_t>;
struct Totals { int samples = 0, errors = 0, worst = 0, oldDomainDivergentPositions = 0; };

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

Frame Render(int dpi, int rotation, int mode, std::size_t bytes)
{
    Frame output(bytes);
    const int result = LLP_MaterialRenderOpticsPixels(dpi, rotation, mode, output.data(), output.size());
    if (result != 0)
    {
        std::cerr << "Render failed dpi=" << dpi << " rotation=" << rotation
            << " mode=" << mode << " result=" << result << "\n";
        throw std::runtime_error("Actual production-shader fixture failed.");
    }
    return output;
}

void Check(const Knot& knot, int dpi, int rotation, int width,
    const std::array<Frame, 2>& actual, const std::array<Frame, 2>& neutral,
    const std::array<Frame, 2>& oldDomain, Totals& totals)
{
    const auto pixel = (static_cast<std::size_t>(knot.y) * width + knot.x) * 4;
    bool oldDiffers = false;
    for (int axis = 0; axis < 2; ++axis)
    {
        const auto& expected = axis == 0 ? knot.expectedX : knot.expectedY;
        const int neutralByte = 2 * ((axis == 0 ? knot.x : knot.y) % 128) + 1;
        Require(actual[axis][pixel + 3] == 255 && neutral[axis][pixel + 3] == 255,
            "Capture-domain and neutral probe pixels must retain opaque alpha.");
        for (int channel = 0; channel < 3; ++channel)
        {
            const int bgra = 2 - channel;
            Require(std::abs(static_cast<int>(neutral[axis][pixel + bgra]) - neutralByte) <= 1,
                "Neutral physical ramp source orientation/phase does not match its fixed texel.");
            const int value = actual[axis][pixel + bgra];
            const int error = std::abs(value - expected[channel]);
            ++totals.samples;
            totals.errors += error > 1;
            totals.worst = std::max(totals.worst, error);
            if (!oldDomain[axis].empty()
                && std::abs(static_cast<int>(oldDomain[axis][pixel + bgra]) - expected[channel]) > 1)
                oldDiffers = true;
            std::cout << "METRIC CaptureDomainKnot dpi=" << dpi << " rotation=" << rotation
                << " region=" << knot.region << " x=" << knot.x << " y=" << knot.y
                << " axis=" << (axis == 0 ? 'X' : 'Y') << " rgbChannel=" << channel
                << " actual=" << value << " literal=" << expected[channel] << " error255=" << error << "\n";
        }
    }
    if (knot.oldDomainDiffers)
    {
        Require(oldDiffers, "An independently identified old-domain near-edge regression was not observable.");
        ++totals.oldDomainDivergentPositions;
    }
}
}

int main(int argc, char** argv)
{
    try
    {
        const bool red = argc == 2 && std::string(argv[1]) == "--expect-red";
        Require(argc == 1 || (argc == 2 && (red || std::string(argv[1]) == "--green")),
            "Usage: CaptureDomainGpu.Tests.exe [--green|--expect-red]");
        Totals totals;
        for (int fixture = 0; fixture < static_cast<int>(Dpis.size()); ++fixture)
        {
            const int dpi = Dpis[fixture], width = 980 * dpi / 96, height = 720 * dpi / 96;
            const auto bytes = static_cast<std::size_t>(width) * height * 4;
            for (int rotation = 0; rotation < 4; ++rotation)
            {
                const std::array<Frame, 2> neutral = {Render(dpi, rotation, 53, bytes), Render(dpi, rotation, 55, bytes)};
                const std::array<Frame, 2> actual = {
                    Render(dpi, rotation, red ? 52 : 56, bytes), Render(dpi, rotation, red ? 54 : 57, bytes)};
                std::array<Frame, 2> oldDomain;
                if (rotation == 0)
                {
                    oldDomain = red ? actual : std::array<Frame, 2>{Render(dpi, rotation, 52, bytes), Render(dpi, rotation, 54, bytes)};
                    for (const auto& knot : Knots)
                        if (knot.fixture == fixture) Check(knot, dpi, rotation, width, actual, neutral, oldDomain, totals);
                }
                const auto& boundary = Boundaries[fixture * 4 + rotation];
                Require(boundary.fixture == fixture && boundary.rotation == rotation, "Fixed boundary table index mismatch.");
                const int centerX = 2 * ((width / 2) % 128) + 1, centerY = 2 * ((height / 2) % 128) + 1;
                const std::array<Knot, 4> edges = {{
                    {fixture, "left-first", 0, height / 2, {boundary.left, boundary.left, boundary.left}, {centerY, centerY, centerY}, false},
                    {fixture, "right-first", width - 1, height / 2, {boundary.right, boundary.right, boundary.right}, {centerY, centerY, centerY}, false},
                    {fixture, "top-first", width / 2, 0, {centerX, centerX, centerX}, {boundary.top, boundary.top, boundary.top}, false},
                    {fixture, "bottom-first", width / 2, height - 1, {centerX, centerX, centerX}, {boundary.bottom, boundary.bottom, boundary.bottom}, false}
                }};
                for (const auto& knot : edges) Check(knot, dpi, rotation, width, actual, neutral, {}, totals);
            }
        }
        std::cout << "METRIC CaptureDomainTotal mode=" << (red ? "old-domain-red" : "new-domain-green")
            << " rgbSamples=" << totals.samples << " worstError255=" << totals.worst
            << " outsideLiteralTolerance=" << totals.errors
            << " oldDomainDivergentPositions=" << totals.oldDomainDivergentPositions << "\n";
        Require(totals.samples == 660 && totals.oldDomainDivergentPositions == 6,
            "Capture-domain suite did not cover all fixed DPI/rotation/old-regression samples.");
        Require(totals.errors == 0, "Capture-domain actual RGB pixels differ from independent literals by more than1/255.");
        std::cout << "PASS CaptureDomainGpu_FixedCornersPaddedAndClippedBounds\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL " << error.what() << "\n";
        return 1;
    }
}
