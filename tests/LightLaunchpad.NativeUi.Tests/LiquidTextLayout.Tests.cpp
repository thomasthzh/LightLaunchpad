#include "LiquidMaterialRenderer.h"
#include <cmath>
#include <iostream>
#include <stdexcept>

static void Require(bool value, const char* message)
{
    if (!value) throw std::runtime_error(message);
}

int main()
{
    IDWriteFactory* factory = nullptr;
    try {
        Require(SUCCEEDED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory),
            reinterpret_cast<IUnknown**>(&factory))), "DWrite factory failed");
        const std::wstring text = L"WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW\u8bb0\u4e8b\u672c\U0001F680";
        float unscaled = 0;
        for (float size : {26.f, 39.f, 58.5f}) {
            IDWriteTextLayout* narrow = nullptr;
            IDWriteTextLayout* wide = nullptr;
            Require(SUCCEEDED(llp::material::CreateSpotlightSearchLayout(factory, text, size, 180, 140, &narrow)), "Narrow layout failed");
            Require(SUCCEEDED(llp::material::CreateSpotlightSearchLayout(factory, text, size, 4000, 140, &wide)), "Wide layout failed");
            DWRITE_TEXT_METRICS metrics{};
            Require(SUCCEEDED(narrow->GetMetrics(&metrics)), "Text metrics failed");
            Require(metrics.lineCount == 1 && metrics.widthIncludingTrailingWhitespace > 180, "Long query wrapped or lost its full width");
            FLOAT end = 0, y = 0, wideEnd = 0;
            DWRITE_HIT_TEST_METRICS hit{};
            Require(SUCCEEDED(narrow->HitTestTextPosition(UINT32(text.size()), FALSE, &end, &y, &hit)), "End caret failed");
            Require(SUCCEEDED(wide->HitTestTextPosition(UINT32(text.size()), FALSE, &wideEnd, &y, &hit)), "Wide end caret failed");
            Require(std::abs(end-wideEnd) < .1f && std::abs(end-metrics.widthIncludingTrailingWhitespace) < .1f,
                "Visible width changed the query caret advance");
            for (UINT32 position : {0u, 5u, 32u, 33u, 34u, 35u}) {
                FLOAT x = 0;
                Require(SUCCEEDED(narrow->HitTestTextPosition(position, FALSE, &x, &y, &hit)), "Glyph caret failed");
                BOOL trailing = FALSE, inside = FALSE;
                Require(SUCCEEDED(narrow->HitTestPoint(x+.01f, 70, &trailing, &inside, &hit)), "Mouse hit test failed");
                const auto actual = hit.textPosition+(trailing ? hit.length : 0);
                Require(actual == position, "Mouse and caret disagree at a Unicode boundary");
            }
            if (size == 26.f) unscaled = end;
            else Require(std::abs(end/unscaled-size/26.f) < .02f, "DPI/text scale did not reach hit testing");
            narrow->Release(); wide->Release();
        }
        IDWriteTextLayout* empty = nullptr;
        Require(SUCCEEDED(llp::material::CreateSpotlightSearchLayout(factory, L"", 39, 0, 0, &empty)), "Empty query layout failed");
        empty->Release(); factory->Release();
        std::cout << "PASS: long query, Unicode mouse/caret, DPI scale, empty query\n";
        return 0;
    } catch (const std::exception& error) {
        if (factory) factory->Release();
        std::cerr << error.what() << '\n';
        return 1;
    }
}
