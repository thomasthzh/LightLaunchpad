#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "GlassOptics.h"
#include "PhysicalCaptureRegion.h"

#include <d2d1_1.h>
#include <d2d1effects.h>
#include <d3d11.h>
#include <dxgi.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
namespace glass = llp::material::glass;
using Pixels = std::vector<std::uint8_t>;

template<class T> class Owner
{
public:
    Owner() = default;
    Owner(const Owner&) = delete;
    Owner& operator=(const Owner&) = delete;
    ~Owner() { if (value_) value_->Release(); }
    T* Get() const { return value_; }
    T** Put() { if (value_) value_->Release(); value_ = nullptr; return &value_; }
    void** PutVoid() { return reinterpret_cast<void**>(Put()); }
private:
    T* value_ = nullptr;
};

void Require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}

void Check(HRESULT result, const char* operation)
{
    if (FAILED(result))
    {
        std::cerr << "HRESULT operation=" << operation << " value=0x" << std::hex
            << static_cast<unsigned long>(result) << std::dec << '\n';
        throw std::runtime_error(operation);
    }
}

struct Device
{
    Owner<ID3D11Device> d3d;
    Owner<ID3D11DeviceContext> immediate;
    Owner<ID2D1Factory1> factory;
    Owner<ID2D1Device> d2d;
    Owner<ID2D1DeviceContext> context;

    Device()
    {
        // Hardware only. A software fallback must not masquerade as actual GPU evidence.
        Check(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION,
            d3d.Put(), nullptr, immediate.Put()), "D3D11CreateDevice hardware");
        D2D1_FACTORY_OPTIONS options = {};
        Check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
            __uuidof(ID2D1Factory1), &options, factory.PutVoid()), "D2D1CreateFactory");
        Owner<IDXGIDevice> dxgi;
        Check(d3d.Get()->QueryInterface(__uuidof(IDXGIDevice), dxgi.PutVoid()), "Query DXGI device");
        Check(factory.Get()->CreateDevice(dxgi.Get(), d2d.Put()), "Create D2D device");
        Check(d2d.Get()->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,
            context.Put()), "Create D2D context");
        context.Get()->SetDpi(96, 96);
    }
};

struct Source
{
    Owner<ID3D11Texture2D> texture;
    Owner<ID2D1Bitmap1> bitmap;
};

void BitmapForTexture(Device& device, ID3D11Texture2D* texture, Owner<ID2D1Bitmap1>& bitmap,
    D2D1_BITMAP_OPTIONS flags = D2D1_BITMAP_OPTIONS_NONE)
{
    Owner<IDXGISurface> surface;
    Check(texture->QueryInterface(__uuidof(IDXGISurface), surface.PutVoid()), "Query texture surface");
    const auto properties = D2D1::BitmapProperties1(flags,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_IGNORE), 96, 96);
    Check(device.context.Get()->CreateBitmapFromDxgiSurface(surface.Get(), &properties,
        bitmap.Put()), "Create texture bitmap");
}

void Upload(Device& device, int width, int height, const Pixels& pixels, Source& source)
{
    D3D11_TEXTURE2D_DESC description = {};
    description.Width = width; description.Height = height;
    description.MipLevels = description.ArraySize = 1;
    description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    const D3D11_SUBRESOURCE_DATA initial = {pixels.data(), static_cast<UINT>(width * 4), 0};
    Check(device.d3d.Get()->CreateTexture2D(&description, &initial, source.texture.Put()), "Upload source");
    BitmapForTexture(device, source.texture.Get(), source.bitmap);
}

void CopyRegion(Device& device, ID3D11Texture2D* full, const glass::PhysicalCaptureRegion& region,
    Source& source, Owner<ID2D1Effect>& translated)
{
    Require(region.valid && region.left >= 0 && region.top >= 0
        && region.right > region.left && region.bottom > region.top, "Invalid physical copy region");
    D3D11_TEXTURE2D_DESC description = {};
    full->GetDesc(&description);
    Require(region.right <= static_cast<int>(description.Width)
        && region.bottom <= static_cast<int>(description.Height), "Copy region escapes actual source");
    description.Width = region.right - region.left;
    description.Height = region.bottom - region.top;
    Check(device.d3d.Get()->CreateTexture2D(&description, nullptr, source.texture.Put()), "Create physical ROI");
    const D3D11_BOX box = {static_cast<UINT>(region.left), static_cast<UINT>(region.top), 0,
        static_cast<UINT>(region.right), static_cast<UINT>(region.bottom), 1};
    device.immediate.Get()->CopySubresourceRegion(source.texture.Get(), 0, 0, 0, 0, full, 0, &box);
    BitmapForTexture(device, source.texture.Get(), source.bitmap);
    Check(device.context.Get()->CreateEffect(CLSID_D2D12DAffineTransform, translated.Put()), "Create integer ROI view");
    translated.Get()->SetInput(0, source.bitmap.Get());
    Check(translated.Get()->SetValue(D2D1_2DAFFINETRANSFORM_PROP_INTERPOLATION_MODE,
        D2D1_2DAFFINETRANSFORM_INTERPOLATION_MODE_NEAREST_NEIGHBOR), "Set POINT integer ROI view");
    Check(translated.Get()->SetValue(D2D1_2DAFFINETRANSFORM_PROP_TRANSFORM_MATRIX,
        D2D1::Matrix3x2F::Translation(static_cast<float>(region.left), static_cast<float>(region.top))),
        "Restore native source coordinates");
}

D2D1_MATRIX_3X2_F CropTransform(const glass::Parameters& parameters)
{
    const auto& crop = parameters.crop;
    const float width = crop[2] - crop[0], height = crop[3] - crop[1];
    auto matrix = D2D1::Matrix3x2F::Translation(-crop[0], -crop[1]);
    // Exact quarter-turn coefficients avoid a trigonometric epsilon at the target boundary.
    if (parameters.options[0] == 1) matrix = matrix * D2D1::Matrix3x2F(0, 1, -1, 0, height, 0);
    else if (parameters.options[0] == 2) matrix = matrix * D2D1::Matrix3x2F(-1, 0, 0, -1, width, height);
    else if (parameters.options[0] == 3) matrix = matrix * D2D1::Matrix3x2F(0, -1, 1, 0, 0, width);
    return matrix;
}

Pixels Render(Device& device, ID2D1Image* source, int fullWidth, int fullHeight,
    const glass::Parameters& parameters)
{
    Owner<ID2D1Effect> blur, optical;
    Check(glass::CreateBlurEffect(device.context.Get(), blur.Put()), "Create production blur effect");
    blur.Get()->SetInput(0, source);
    Check(glass::SetBlurParameters(blur.Get(), fullWidth, fullHeight, 14, parameters.panel[3]),
        "Set ORIGINAL full-monitor blur grids");
    Owner<ID2D1Image> softened;
    blur.Get()->GetOutput(softened.Put());
    Check(glass::CreateEffect(device.context.Get(), optical.Put()), "Create production optical effect");
    optical.Get()->SetInput(0, source);
    optical.Get()->SetInput(1, softened.Get());
    Check(glass::SetParameters(optical.Get(), parameters), "Set identical optical constants");

    const int width = static_cast<int>(parameters.panel[0]), height = static_cast<int>(parameters.panel[1]);
    D3D11_TEXTURE2D_DESC description = {};
    description.Width = width; description.Height = height;
    description.MipLevels = description.ArraySize = 1;
    description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_RENDER_TARGET;
    Owner<ID3D11Texture2D> target, staging;
    Check(device.d3d.Get()->CreateTexture2D(&description, nullptr, target.Put()), "Create output target");
    Owner<ID2D1Bitmap1> bitmap;
    BitmapForTexture(device, target.Get(), bitmap,
        static_cast<D2D1_BITMAP_OPTIONS>(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW));
    auto* context = device.context.Get();
    context->SetTarget(bitmap.Get());
    context->SetTransform(CropTransform(parameters));
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0, 0));
    context->DrawImage(optical.Get(), D2D1::Point2F(parameters.crop[0], parameters.crop[1]),
        D2D1::RectF(parameters.crop[0], parameters.crop[1], parameters.crop[2], parameters.crop[3]),
        D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_COPY);
    const HRESULT result = context->EndDraw();
    context->SetTarget(nullptr);
    Check(result, "Render actual optical/blur graph");
    description.Usage = D3D11_USAGE_STAGING;
    description.BindFlags = 0;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Check(device.d3d.Get()->CreateTexture2D(&description, nullptr, staging.Put()), "Create output readback");
    device.immediate.Get()->CopyResource(staging.Get(), target.Get());
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    Check(device.immediate.Get()->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map actual output pixels");
    Pixels pixels(static_cast<std::size_t>(width) * height * 4);
    for (int row = 0; row < height; ++row)
    {
        const auto* bytes = static_cast<const std::uint8_t*>(mapped.pData) + row * mapped.RowPitch;
        std::copy(bytes, bytes + width * 4, pixels.data() + static_cast<std::size_t>(row) * width * 4);
    }
    device.immediate.Get()->Unmap(staging.Get(), 0);
    return pixels;
}

Pixels RenderAtlas(Device& device, ID2D1Image* source, int fullWidth, int fullHeight,
    const glass::Parameters& parameters)
{
    constexpr int width = 16, height = 60;
    constexpr std::array<std::array<float, 2>, 5> phases = {{{0, 0}, {-.25f, -.25f},
        {.25f, -.25f}, {-.25f, .25f}, {.25f, .25f}}};
    D3D11_TEXTURE2D_DESC description = {};
    description.Width = width; description.Height = height;
    description.MipLevels = description.ArraySize = 1;
    description.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    description.SampleDesc.Count = 1;
    description.Usage = D3D11_USAGE_DEFAULT;
    description.BindFlags = D3D11_BIND_RENDER_TARGET;
    Owner<ID3D11Texture2D> target, staging;
    Check(device.d3d.Get()->CreateTexture2D(&description, nullptr, target.Put()), "Create five-strip atlas");
    Owner<ID2D1Bitmap1> bitmap;
    BitmapForTexture(device, target.Get(), bitmap,
        static_cast<D2D1_BITMAP_OPTIONS>(D2D1_BITMAP_OPTIONS_TARGET | D2D1_BITMAP_OPTIONS_CANNOT_DRAW));
    auto* context = device.context.Get();
    context->SetTarget(bitmap.Get());
    context->SetTransform(D2D1::Matrix3x2F::Identity());
    context->BeginDraw();
    context->Clear(D2D1::ColorF(0, 0));
    for (std::size_t phase = 0; phase < phases.size(); ++phase)
    {
        const float top = static_cast<float>(phase * 12);
        const float ux = -phases[phase][0] * parameters.panel[0] / 16;
        const float uy = -phases[phase][1] * parameters.panel[1] / 12;
        float dx = ux, dy = uy;
        const int rotation = static_cast<int>(parameters.options[0]);
        if (rotation == 1) { dx = uy; dy = -ux; }
        else if (rotation == 2) { dx = -ux; dy = -uy; }
        else if (rotation == 3) { dx = -uy; dy = ux; }
        // Clamp to ORIGINAL monitor dimensions, never the physical ROI bitmap.
        dx = std::clamp(dx, -parameters.crop[0], fullWidth - parameters.crop[2]);
        dy = std::clamp(dy, -parameters.crop[1], fullHeight - parameters.crop[3]);
        context->SetTransform(D2D1::Matrix3x2F::Identity());
        context->PushAxisAlignedClip(D2D1::RectF(0, top, 16, top + 12), D2D1_ANTIALIAS_MODE_ALIASED);
        context->SetTransform(CropTransform(parameters)
            * D2D1::Matrix3x2F::Scale(16 / parameters.panel[0], 12 / parameters.panel[1])
            * D2D1::Matrix3x2F::Translation(0, top));
        context->DrawImage(source, D2D1::Point2F(parameters.crop[0], parameters.crop[1]),
            D2D1::RectF(parameters.crop[0] + dx, parameters.crop[1] + dy,
                parameters.crop[2] + dx, parameters.crop[3] + dy),
            D2D1_INTERPOLATION_MODE_LINEAR, D2D1_COMPOSITE_MODE_SOURCE_COPY);
        context->PopAxisAlignedClip();
    }
    const HRESULT result = context->EndDraw();
    context->SetTarget(nullptr);
    Check(result, "Draw five independent luma strips");
    description.Usage = D3D11_USAGE_STAGING;
    description.BindFlags = 0;
    description.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    Check(device.d3d.Get()->CreateTexture2D(&description, nullptr, staging.Put()), "Create atlas readback");
    device.immediate.Get()->CopyResource(staging.Get(), target.Get());
    D3D11_MAPPED_SUBRESOURCE mapped = {};
    Check(device.immediate.Get()->Map(staging.Get(), 0, D3D11_MAP_READ, 0, &mapped), "Map actual atlas pixels");
    Pixels pixels(static_cast<std::size_t>(width) * height * 4);
    for (int row = 0; row < height; ++row)
    {
        const auto* bytes = static_cast<const std::uint8_t*>(mapped.pData) + row * mapped.RowPitch;
        std::copy(bytes, bytes + width * 4, pixels.data() + static_cast<std::size_t>(row) * width * 4);
    }
    device.immediate.Get()->Unmap(staging.Get(), 0);
    return pixels;
}

glass::Parameters Parameters(int dpi, int rotation, int width, int height, int location)
{
    const float scale = dpi / 96.f;
    const float panelWidth = 320 * scale, panelHeight = 240 * scale;
    const bool quarter = rotation == 1 || rotation == 3;
    glass::Parameters parameters;
    parameters.crop = {273, 137, 273 + (quarter ? panelHeight : panelWidth),
        137 + (quarter ? panelWidth : panelHeight)};
    const float cropWidth = parameters.crop[2] - parameters.crop[0];
    const float cropHeight = parameters.crop[3] - parameters.crop[1];
    if (location >= 1 && location <= 4)
    {
        const float left = location == 2 || location == 4 ? width - cropWidth : 0;
        const float top = location >= 3 ? height - cropHeight : 0;
        parameters.crop = {left, top, left + cropWidth, top + cropHeight};
    }
    else if (location == 5)
    {
        parameters.crop = {273.25f, 137.5f, 273.25f + cropWidth, 137.5f + cropHeight};
    }
    parameters.available = {0, 0, static_cast<float>(width), static_cast<float>(height)};
    parameters.panel = {panelWidth, panelHeight, 34 * scale, scale};
    parameters.options = {static_cast<float>(rotation), 0, 1, 1};
    parameters.pointer = {panelWidth * .8f, panelHeight * .6f, .55f, 1};
    parameters.softSource = {std::ceil(width * .5f) / width, std::ceil(height * .5f) / height,
        std::ceil(width * .5f), std::ceil(height * .5f)};
    parameters.search = {20 * scale, 16 * scale, 300 * scale, 50 * scale};
    parameters.focus = {24 * scale, 75 * scale, 122 * scale, 185 * scale};
    parameters.resultClip = {16 * scale, 65 * scale, 304 * scale, 195 * scale};
    parameters.shapes = {17 * scale, 18 * scale, 1, 1};
    parameters.auxiliary = {256 * scale, 202 * scale, 304 * scale, 230 * scale};
    parameters.auxiliaryShape = {14 * scale, 1, 0, 0};
    Check(glass::ConfigureCaptureDomain(parameters), "Configure production virtual capture domain");
    return parameters;
}

Pixels Pattern(int width, int height, int pattern)
{
    Pixels pixels(static_cast<std::size_t>(width) * height * 4);
    for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x)
    {
        const auto offset = (static_cast<std::size_t>(y) * width + x) * 4;
        if (pattern == 0)
        {
            pixels[offset] = (x + y) % 2 ? 241 : 17;
            pixels[offset + 1] = y % 2 ? 230 : 31;
            pixels[offset + 2] = x % 2 ? 219 : 43;
        }
        else if (pattern == 1)
        {
            const bool light = (x / 5 + y / 7) % 2;
            pixels[offset] = light ? 237 : 68;
            pixels[offset + 1] = light ? 206 : 27;
            pixels[offset + 2] = light ? 172 : 21;
        }
        else
        {
            pixels[offset] = static_cast<std::uint8_t>((x * 3 + y * 7) % 256);
            pixels[offset + 1] = static_cast<std::uint8_t>((x + y * 5) % 256);
            pixels[offset + 2] = static_cast<std::uint8_t>((x * 11 + y) % 256);
        }
        pixels[offset + 3] = 255;
    }
    return pixels;
}

struct Difference { int maximum = 0; std::size_t outside = 0; };
Difference Compare(const Pixels& a, const Pixels& b)
{
    Require(a.size() == b.size(), "Pixel comparator received mismatched viewports");
    Difference difference;
    for (std::size_t index = 0; index < a.size(); ++index)
    {
        const int delta = std::abs(static_cast<int>(a[index]) - b[index]);
        difference.maximum = std::max(difference.maximum, delta);
        difference.outside += delta > 1;
    }
    return difference;
}

void Verify()
{
    Device device;
    int cases = 0, negativeControls = 0;
    struct Fixture { bool odd; int dpi, rotation, pattern, location; };
    std::vector<Fixture> fixtures;
    for (bool odd : {false, true}) for (int dpi : {96, 144, 192})
        for (int rotation = 0; rotation < 4; ++rotation) for (int pattern = 0; pattern < 3; ++pattern)
            fixtures.push_back({odd, dpi, rotation, pattern, 0});
    // Focused source-edge and fractional-origin controls supplement the full
    // DPI/rotation/pattern matrix; their optical constants remain identical A/B.
    for (int rotation = 0; rotation < 4; ++rotation) for (int location = 1; location <= 5; ++location)
        fixtures.push_back({true, 144, rotation, location == 5 ? 2 : 1, location});
    for (const auto& fixture : fixtures)
    {
        const bool odd = fixture.odd;
        const int dpi = fixture.dpi, rotation = fixture.rotation, pattern = fixture.pattern;
        const int width = odd ? 1279 : 1280, height = odd ? 961 : 960;
        const auto parameters = Parameters(dpi, rotation, width, height, fixture.location);
        const float reach = 96 * parameters.panel[3];
        const glass::PhysicalCaptureRequest request = {static_cast<std::uint32_t>(width),
            static_cast<std::uint32_t>(height), parameters.crop, rotation,
            parameters.panel[0], parameters.panel[1], parameters.panel[3], reach, reach};
        const auto region = glass::ComputePhysicalCaptureRegion(request);
        Require(region.valid, "Physical capture contract rejected an ordinary fixture");
        Require(region.left > 0 || region.top > 0 || region.right < width || region.bottom < height,
            "Equivalence fixture must exercise a genuinely smaller physical bitmap");
        const auto sourcePixels = Pattern(width, height, pattern);
        Source full, roi;
        Upload(device, width, height, sourcePixels, full);
        const auto baseline = Render(device, full.bitmap.Get(), width, height, parameters);
        int minimum = 255, maximum = 0;
        for (std::size_t index = 0; index < baseline.size(); ++index)
            if (index % 4 != 3) { minimum = std::min(minimum, static_cast<int>(baseline[index])); maximum = std::max(maximum, static_cast<int>(baseline[index])); }
        Require(maximum - minimum >= 40, "Baseline output is empty/constant; an equal empty frame is not evidence");
        Owner<ID2D1Effect> translated;
        CopyRegion(device, full.texture.Get(), region, roi, translated);
        Owner<ID2D1Image> roiImage;
        translated.Get()->GetOutput(roiImage.Put());
        const auto physical = Render(device, roiImage.Get(), width, height, parameters);
        const auto difference = Compare(baseline, physical);
        const auto baselineAtlas = RenderAtlas(device, full.bitmap.Get(), width, height, parameters);
        const auto atlas = Compare(baselineAtlas, RenderAtlas(device, roiImage.Get(), width, height, parameters));

        // Poison every source pixel omitted by the physical copy. The full-image
        // oracle must remain unchanged: otherwise that ROI omitted a dependency.
        auto poisonedPixels = sourcePixels;
        for (int y = 0; y < height; ++y) for (int x = 0; x < width; ++x)
            if (x < region.left || x >= region.right || y < region.top || y >= region.bottom)
            {
                const auto p = (static_cast<std::size_t>(y) * width + x) * 4;
                poisonedPixels[p] = (x + y) % 2 ? 255 : 0;
                poisonedPixels[p + 1] = 255 - poisonedPixels[p];
                poisonedPixels[p + 2] = 255;
            }
        Source poisoned;
        Upload(device, width, height, poisonedPixels, poisoned);
        const auto poison = Compare(baseline, Render(device, poisoned.bitmap.Get(), width, height, parameters));
        const auto poisonAtlas = Compare(baselineAtlas, RenderAtlas(device, poisoned.bitmap.Get(), width, height, parameters));
        std::cout << "METRIC PhysicalCapture dpi=" << dpi << " rotation=" << rotation << " odd=" << odd
            << " pattern=" << pattern << " location=" << fixture.location << " full=" << width << 'x' << height
            << " roi=" << region.left << ',' << region.top << ',' << region.right << ',' << region.bottom
            << " maximumError255=" << difference.maximum << " outsideTolerance=" << difference.outside
            << " outsidePoisonMaximum255=" << poison.maximum << " outsidePoisonErrors=" << poison.outside
            << " atlasMaximum255=" << atlas.maximum << " atlasErrors=" << atlas.outside
            << " outsidePoisonAtlasMaximum255=" << poisonAtlas.maximum << " outsidePoisonAtlasErrors=" << poisonAtlas.outside << '\n';
        Require(difference.outside == 0, "Physical ROI plus integer translated view differs from full source by more than1/255");
        Require(poison.outside == 0, "Pixels outside computed ROI still affect the full-source optical/blur graph");
        Require(atlas.outside == 0, "Physical ROI view changed the five-strip full-monitor-clamped luma atlas");
        Require(poisonAtlas.outside == 0, "Pixels outside computed ROI still affect the raw luma atlas");

        if (!odd && dpi == 96 && rotation == 0 && fixture.location == 0)
        {
            // Deliberately remove all padded/blur reach. A poisoned or undersized
            // input must not pass merely because both paths paint a constant.
            const glass::PhysicalCaptureRegion insufficient = {static_cast<int>(parameters.crop[0]),
                static_cast<int>(parameters.crop[1]), static_cast<int>(parameters.crop[2]),
                static_cast<int>(parameters.crop[3]), true};
            Source badRoi;
            Owner<ID2D1Effect> badView;
            CopyRegion(device, full.texture.Get(), insufficient, badRoi, badView);
            Owner<ID2D1Image> badImage;
            badView.Get()->GetOutput(badImage.Put());
            const auto bad = Compare(baseline, Render(device, badImage.Get(), width, height, parameters));
            std::cout << "METRIC PhysicalCaptureNegative pattern=" << pattern << " maximumError255="
                << bad.maximum << " outsideTolerance=" << bad.outside << '\n';
            Require(bad.maximum > 1 && bad.outside >= 16, "Pixel oracle failed to reject a deliberately undersized physical capture");
            ++negativeControls;
        }
        ++cases;
    }
    Require(cases == 92 && negativeControls == 3, "Physical-capture fixture coverage changed");
    std::cout << "PASS PhysicalCaptureGpu_FullSourceVsIntegerTranslatedRoi cases=" << cases
        << " negativeControls=" << negativeControls << '\n';
}
}

int main()
{
    try { Verify(); return 0; }
    catch (const std::exception& error) { std::cerr << "FAIL " << error.what() << '\n'; return 1; }
}
