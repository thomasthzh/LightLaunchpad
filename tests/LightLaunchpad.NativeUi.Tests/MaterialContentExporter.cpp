#include "MaterialRenderer.h"
#include "nlohmann/json.hpp"
// Test-only translation unit reuse calls the real private shell icon loader.
// Unused broker workflows are removed by the same function-section link policy.
#include "../../src/LightLaunchpad.NativeUi/ShellBroker.cpp"

#include <filesystem>
#include <fstream>
#include <iostream>
#include <cmath>
#include <stdexcept>

extern "C" int LLP_MaterialRenderSceneContentPixels(const llp::material::SceneSnapshot*, int, int, std::uint8_t*, std::size_t);
extern "C" int LLP_MaterialRenderSceneOverlayPixels(const llp::material::SceneSnapshot*, int, int, std::uint8_t*, std::size_t);
extern "C" int LLP_MaterialRenderSceneContentPixelsWithInk(const llp::material::SceneSnapshot*, const llp::material::ContentPresentationEvidence*, int, int, std::uint8_t*, std::size_t);
extern "C" int LLP_MaterialRenderSceneOverlayPixelsWithInk(const llp::material::SceneSnapshot*, const llp::material::ContentPresentationEvidence*, int, int, std::uint8_t*, std::size_t);

namespace
{
using Json = nlohmann::json;
llp::geometry::Rect ReadRect(const Json& value)
{
    return { value.at("left").get<int>(), value.at("top").get<int>(), value.at("right").get<int>(), value.at("bottom").get<int>() };
}
llp::material::InkStyle ReadInk(const Json& value)
{
    const auto& color = value.at("foreground");
    for (const char* field : { "red", "green", "blue" })
        if (!color.at(field).is_number_integer() || color.at(field).get<int>() < 0 || color.at(field).get<int>() > 255)
            throw std::runtime_error("Invalid actual committed ink foreground.");
    return { { color.at("red").get<std::uint8_t>(), color.at("green").get<std::uint8_t>(), color.at("blue").get<std::uint8_t>() }, value.at("haloEnabled").get<bool>() };
}
std::wstring Wide(const std::string& text)
{
    if (text.empty()) return {};
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (count < 1) throw std::runtime_error("Invalid UTF8 capture text.");
    std::wstring result(static_cast<std::size_t>(count), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()), result.data(), count) != count) throw std::runtime_error("UTF8 conversion failed.");
    return result;
}
void WritePixels(const std::filesystem::path& path, const std::vector<std::uint8_t>& pixels)
{
    std::ofstream stream(path, std::ios::binary | std::ios::trunc);
    stream.write(reinterpret_cast<const char*>(pixels.data()), static_cast<std::streamsize>(pixels.size()));
    if (!stream) throw std::runtime_error("Failed writing owned BGRA export.");
}
}

int wmain(int argc, wchar_t** argv)
{
    if (argc != 4) return 2;
    const HRESULT apartment = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(apartment)) return 3;
    int result = 0;
    try
    {
        std::ifstream input{ std::filesystem::path(argv[1]) };
        Json capture;
        input >> capture;
        if (!input || capture.at("query") != "Flow" || (capture.at("focus") != "results" && capture.at("focus") != "auxiliary")) throw std::runtime_error("Only the actual fixed Flow fixture and supported host focus are accepted.");
        const bool resultKeyboardFocused = capture.at("focus") == "results";
        if (capture.at("resultKeyboardFocused").get<bool>() != resultKeyboardFocused
            || capture.at("evidenceFocusTarget") != capture.at("focus"))
            throw std::runtime_error("Actual result keyboard focus differs from requested/captured host focus.");
        const auto viewport = ReadRect(capture.at("viewport"));
        const int width = viewport.right - viewport.left, height = viewport.bottom - viewport.top;
        if (width < 1 || height < 1 || width > 8192 || height > 8192) throw std::runtime_error("Invalid captured physical viewport.");
        llp::material::SceneSnapshot scene;
        scene.generation = capture.at("sceneGeneration").get<std::uint64_t>();
        scene.metrics.dpi = capture.at("effectiveDpi").get<int>();
        const auto& geometry = capture.at("scene");
        scene.metrics.search = ReadRect(geometry.at("search"));
        scene.metrics.searchText = ReadRect(geometry.at("searchText"));
        scene.metrics.contentClip = ReadRect(geometry.at("contentClip"));
        scene.metrics.auxiliary = ReadRect(geometry.at("auxiliary"));
        scene.metrics.tileSizePx = geometry.at("tileSizePx").get<int>();
        scene.metrics.gapPx = geometry.at("gapPx").get<int>();
        scene.metrics.searchFontPx = geometry.at("searchFontPx").get<int>();
        scene.metrics.tileFontPx = geometry.at("tileFontPx").get<int>();
        scene.policy.solidSurface = capture.at("solidSurface").get<bool>();
        scene.policy.highContrast = capture.at("highContrast").get<bool>();
        scene.policy.reducedMotion = capture.at("reducedMotion").get<bool>();
        // Solid HWNDs are painted by the host Direct2D/GDI path, not this
        // material backend. Its different glyph/rim raster is not host coverage.
        if (scene.policy.solidSurface || scene.policy.highContrast)
            throw std::runtime_error("HostSolidCoverageUnavailable: actual host Direct2D/GDI coverage is not exported by the material backend.");
        // This comes from the actual compiled production header/resolvers,
        // not from a copied capture declaration or a manually authored mask.
        const Json compiledStyle = {
            {"source", "compiled-production-shared-constants-and-resolvers-not-pixel-proof"},
            {"effectiveDpi", scene.metrics.dpi},
            {"textHaloRadiusDip", llp::material::TextHaloRadiusDip},
            {"textHaloRadiusPx", scene.policy.solidSurface ? 0.0f : llp::material::TextHaloRadiusDip * std::max(1, scene.metrics.dpi) / 96.0f},
            {"focusRimWidthDip", llp::material::FocusRimWidthDip},
            {"focusHaloWidthDip", llp::material::FocusHaloWidthDip},
            {"focusRimWidthPx", llp::material::ResolveFocusRimWidthPx(scene.metrics.dpi)},
            {"focusHaloWidthPx", llp::material::ResolveFocusHaloWidthPx(scene.metrics.dpi)},
            {"focusRasterOffsetPx", llp::material::ResolveFocusRasterOffsetPx(scene.metrics.dpi)}
        };
        for (const char* field : { "textHaloRadiusDip", "textHaloRadiusPx", "focusRimWidthDip", "focusHaloWidthDip", "focusRimWidthPx", "focusHaloWidthPx", "focusRasterOffsetPx" })
        {
            const double declared = capture.at("contentRaster").at(field).get<double>();
            if (!std::isfinite(declared) || declared != compiledStyle.at(field).get<double>())
                throw std::runtime_error(std::string("Actual submitted raster style differs from compiled production: ") + field);
        }
        // Coverage sentinel changes only foreground/halo colors, never style,
        // clipping, geometry, font, or the actual submitted search presentation.
        scene.policy.surface = { 0, 0, 0 };
        scene.policy.text = scene.policy.focus = scene.policy.focusText = scene.policy.boundary = { 255, 255, 255 };
        const auto& search = capture.at("searchPresentation");
        scene.search.displayText = Wide(search.at("displayText").get<std::string>());
        scene.search.caret = search.at("caret").get<std::size_t>();
        scene.search.selectionStart = search.at("selectionStart").get<std::size_t>();
        scene.search.selectionEnd = search.at("selectionEnd").get<std::size_t>();
        scene.search.compositionStart = search.at("compositionStart").get<std::size_t>();
        scene.search.compositionEnd = search.at("compositionEnd").get<std::size_t>();
        scene.search.horizontalOffsetPx = search.at("horizontalOffsetPx").get<int>();
        scene.search.active = search.at("active").get<bool>();
        scene.search.composing = search.at("composing").get<bool>();
        const auto& auxiliary = capture.at("auxiliaryPresentation");
        scene.auxiliary.bounds = ReadRect(auxiliary.at("bounds"));
        scene.auxiliary.text = Wide(auxiliary.at("text").get<std::string>());
        scene.auxiliary.focused = auxiliary.at("focused").get<bool>();
        if (scene.auxiliary.focused == resultKeyboardFocused || (scene.auxiliary.focused && scene.policy.solidSurface))
            throw std::runtime_error("Actual auxiliary/result keyboard focus is inconsistent or has unavailable solid coverage.");
        const auto sameRect = [](const llp::geometry::Rect& a, const llp::geometry::Rect& b) {
            return a.left == b.left && a.top == b.top && a.right == b.right && a.bottom == b.bottom;
        };
        if (scene.auxiliary.text.empty() || !sameRect(scene.auxiliary.bounds, scene.metrics.auxiliary))
            throw std::runtime_error("Actual auxiliary presentation differs from submitted scene geometry.");
        if (scene.policy.solidSurface)
        {
            if (auxiliary.at("source") != "submitted-host-state-not-pixel-proof")
                throw std::runtime_error("Solid auxiliary omitted actual submitted host state authority.");
        }
        else if (auxiliary.at("source") != "committed-backend-auxiliary-not-pixel-proof"
            || !auxiliary.at("rendered").get<bool>()
            || auxiliary.at("sceneGeneration").get<std::uint64_t>() != scene.generation)
            throw std::runtime_error("Actual auxiliary has no committed rendered scene authority.");
        llp::material::SceneItem focused;
        focused.bounds = ReadRect(capture.at("focusedTile"));
        focused.title = L"Flow Beta";
        // The first fixture is focused only in the actual Results route. Real
        // Auxiliary keyboard focus must not manufacture a second focus rim.
        focused.focused = resultKeyboardFocused;
        scene.items.push_back(focused);
        llp::material::SceneItem neighbor;
        neighbor.bounds = focused.bounds;
        const int offset = focused.bounds.right - focused.bounds.left + scene.metrics.gapPx;
        neighbor.bounds.left += offset;
        neighbor.bounds.right += offset;
        neighbor.title = L"Flow Alpha";
        scene.items.push_back(neighbor);
        Json presentation;
        llp::material::ContentPresentationEvidence coverageInk;
        if (!scene.policy.solidSurface)
        {
            presentation = capture.at("contentPresentation");
            coverageInk.valid = presentation.at("valid").get<bool>();
            coverageInk.revision = presentation.at("revision").get<std::uint64_t>();
            coverageInk.sceneGeneration = presentation.at("sceneGeneration").get<std::uint64_t>();
            coverageInk.desktopFrameIdentity = presentation.at("desktopFrameIdentity").get<std::uint64_t>();
            coverageInk.luminanceFrameIdentity = presentation.at("luminanceFrameIdentity").get<std::uint64_t>();
            coverageInk.luminanceValid = presentation.at("luminanceValid").get<bool>();
            if (!coverageInk.valid || coverageInk.revision == 0 || coverageInk.sceneGeneration != scene.generation
                || coverageInk.sceneGeneration != capture.at("presentedSceneGeneration").get<std::uint64_t>()
                || coverageInk.desktopFrameIdentity == 0
                || coverageInk.desktopFrameIdentity != capture.at("freezeFrameIdentity").get<std::uint64_t>()
                || coverageInk.desktopFrameIdentity != capture.at("presentedDesktopFrameIdentity").get<std::uint64_t>()
                || coverageInk.luminanceFrameIdentity > coverageInk.desktopFrameIdentity
                || (coverageInk.luminanceValid && coverageInk.luminanceFrameIdentity == 0))
                throw std::runtime_error("Actual ink is not bound to the captured committed scene/desktop/luminance authority.");
            coverageInk.search = ReadInk(presentation.at("search"));
            coverageInk.focusRim = ReadInk(presentation.at("focusRim"));
            coverageInk.auxiliaryText = ReadInk(presentation.at("auxiliaryText"));
            coverageInk.auxiliaryRim = ReadInk(presentation.at("auxiliaryRim"));
            coverageInk.auxiliaryBounds = ReadRect(presentation.at("auxiliaryBounds"));
            coverageInk.auxiliaryLabel = Wide(presentation.at("auxiliaryLabel").get<std::string>());
            coverageInk.auxiliaryFocused = presentation.at("auxiliaryFocused").get<bool>();
            if (!sameRect(coverageInk.auxiliaryBounds, scene.auxiliary.bounds)
                || coverageInk.auxiliaryLabel != scene.auxiliary.text
                || coverageInk.auxiliaryFocused != scene.auxiliary.focused)
                throw std::runtime_error("Actual committed ink belongs to a different auxiliary geometry/label/focus.");
            const auto& captions = presentation.at("captions");
            if (!captions.is_array() || captions.size() != scene.items.size()) throw std::runtime_error("Actual committed ink omitted fixture caption ownership.");
            bool allProtected = coverageInk.search.haloEnabled && coverageInk.focusRim.haloEnabled
                && coverageInk.auxiliaryText.haloEnabled && coverageInk.auxiliaryRim.haloEnabled;
            for (std::size_t index = 0; index < captions.size(); ++index)
            {
                const auto bounds = ReadRect(captions.at(index).at("bounds"));
                const auto& item = scene.items.at(index).bounds;
                if (bounds.left != item.left || bounds.top != item.top || bounds.right != item.right || bounds.bottom != item.bottom)
                    throw std::runtime_error("Actual committed caption ink belongs to a different scene item.");
                const auto ink = ReadInk(captions.at(index).at("ink"));
                allProtected = allProtected && ink.haloEnabled;
                coverageInk.captions.push_back({ bounds, ink });
            }
            if (!coverageInk.luminanceValid && !allProtected) throw std::runtime_error("Unprotected actual ink lacks committed luminance selection authority.");
            // Force only foreground RGB for an independent identity sentinel.
            // Preserve actual per-region halo flags, scene geometry, and style.
            coverageInk.search.foreground = coverageInk.focusRim.foreground = { 255, 255, 255 };
            coverageInk.auxiliaryText.foreground = coverageInk.auxiliaryRim.foreground = { 255, 255, 255 };
            for (auto& caption : coverageInk.captions) caption.ink.foreground = { 255, 255, 255 };
        }
        const std::filesystem::path output(argv[2]);
        std::vector<std::uint8_t> pixels(static_cast<std::size_t>(width) * height * 4);
        const int contentResult = scene.policy.solidSurface
            ? LLP_MaterialRenderSceneContentPixels(&scene, width, height, pixels.data(), pixels.size())
            : LLP_MaterialRenderSceneContentPixelsWithInk(&scene, &coverageInk, width, height, pixels.data(), pixels.size());
        if (contentResult != 0) throw std::runtime_error("Actual DrawContent export failed.");
        WritePixels(output / L"content.bgra", pixels);
        const int overlayResult = scene.policy.solidSurface
            ? LLP_MaterialRenderSceneOverlayPixels(&scene, width, height, pixels.data(), pixels.size())
            : LLP_MaterialRenderSceneOverlayPixelsWithInk(&scene, &coverageInk, width, height, pixels.data(), pixels.size());
        if (overlayResult != 0) throw std::runtime_error("Actual DrawOverlay export failed.");
        WritePixels(output / L"overlay.bgra", pixels);
        const int iconSize = capture.at("contentRaster").at("iconSizePx").get<int>();
        HICON sourceIcon = llp::shell::LoadItemIcon(argv[3], iconSize);
        if (!sourceIcon) throw std::runtime_error("Actual fixture EXE icon loader failed.");
        auto raster = llp::material::RasterizeIcon(sourceIcon, iconSize);
        DestroyIcon(sourceIcon);
        if (!raster || raster->width != iconSize || raster->height != iconSize || raster->stride != iconSize * 4) throw std::runtime_error("Actual production fixture raster failed.");
        WritePixels(output / L"fixture-icon.bgra", raster->premultipliedBgra);
        std::ofstream metadata(output / L"native-export.json", std::ios::binary | std::ios::trunc);
        metadata << Json{ {"width", width}, {"height", height}, {"iconSizePx", iconSize},
            {"focus", capture.at("focus")}, {"resultKeyboardFocused", resultKeyboardFocused},
            {"compiledStyle", compiledStyle},
            {"contentPresentation", presentation},
            {"auxiliaryPresentation", auxiliary},
            {"contentAbi", scene.policy.solidSurface ? "LLP_MaterialRenderSceneContentPixels" : "LLP_MaterialRenderSceneContentPixelsWithInk"},
            {"overlayAbi", scene.policy.solidSurface ? "LLP_MaterialRenderSceneOverlayPixels" : "LLP_MaterialRenderSceneOverlayPixelsWithInk"},
            {"pixelFormat", "premultiplied-BGRA8"}, {"iconLoader", "production-ShellBroker-LoadItemIcon"} }.dump(2);
        if (!metadata) throw std::runtime_error("Failed writing native export metadata.");
    }
    catch (const std::exception& error) { std::cerr << error.what() << '\n'; result = 4; }
    CoUninitialize();
    return result;
}
