#include "render/DynamicPill.h"
#include "render/GlassDesignTokens.h"

#include <d2d1.h>
#include <dwrite.h>
#include <shellapi.h>
#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <mutex>
#include <vector>

namespace llp::render
{
namespace
{

constexpr wchar_t kDynamicPillClass[] = L"LightLaunchpad.DynamicPillV2";
constexpr UINT_PTR kAnimTimerId = 4801;
constexpr UINT_PTR kFullscreenPollTimerId = 4802;
constexpr UINT kMsgSyncDispatch = WM_APP + 77;

struct PendingUpdate
{
    bool hasStatus = false;
    DynamicPillState status;

    bool hasPrompt = false;
    std::wstring promptMessage;
    std::wstring promptPrimaryLabel;
    std::function<void()> promptOnPrimary;
    int promptDurationMs = 6500;

    bool dismissPrompt = false;
};

struct PillRuntime
{
    HWND hwnd = nullptr;
    DWORD uiThreadId = 0;

    std::mutex pendingMutex;
    PendingUpdate pending;

    DynamicPillState state;

    bool promptActive = false;
    std::wstring promptMessage;
    std::wstring promptPrimaryLabel;
    std::function<void()> promptOnPrimary;
    std::chrono::steady_clock::time_point promptDeadline{};
    int promptTotalDurationMs = 6500;
    int promptPausedRemainMs = 6500;
    bool promptHovered = false;
    float primaryBtnWidthDip = 72.0f;
    D2D1_RECT_F primaryBtnRect{};
    D2D1_RECT_F dismissBtnRect{};

    // Snapshot for smooth fade-out (prevents empty black pill during 320ms exit animation)
    std::wstring lastRenderedText;
    D2D1_COLOR_F lastAccent = llp::design::GlassTokens::AccentFocus(1.0f);
    bool lastWasTimer = false;
    float lastTimerProgress = 0.0f;

    // Anchored monitor locked when transitioning from hidden -> visible (prevents cross-monitor jumping)
    HMONITOR anchoredMonitor = nullptr;
    float dpiScale = 1.0f;
    float targetWidthDip = 200.0f;
    float targetHeightDip = 32.0f;

    llp::design::SpringSolver widthSpring{ 200.0f, llp::design::SpringSpec::Snappy() };
    llp::design::SpringSolver heightSpring{ 32.0f, llp::design::SpringSpec::Snappy() };
    llp::design::SpringSolver alphaSpring{ 0.0f, llp::design::SpringSpec::Buoyant() };
    std::chrono::steady_clock::time_point lastTick = std::chrono::steady_clock::now();

    // Shared D2D / DWrite / WIC factories (created once, reused across all frames)
    ID2D1Factory* d2d = nullptr;
    IDWriteFactory* dwrite = nullptr;
    IWICImagingFactory* wic = nullptr;
    IDWriteTextFormat* fmtMain = nullptr;
    IDWriteTextFormat* fmtBtn = nullptr;

    // Cached offscreen backbuffer (rebuilt ONLY when pxW/pxH/dpiScale changes -> zero per-frame GDI/WIC churn)
    IWICBitmap* cachedWicBmp = nullptr;
    ID2D1RenderTarget* cachedRt = nullptr;
    ID2D1SolidColorBrush* cachedBrush = nullptr;
    HDC cachedMemDc = nullptr;
    HBITMAP cachedDib = nullptr;
    HGDIOBJ cachedOldBmp = nullptr;
    void* cachedBits = nullptr;
    int cachedPxW = 0;
    int cachedPxH = 0;
    float cachedDpiScale = 0.0f;
};

PillRuntime g_pill;

float QueryMonitorDpiScale(HMONITOR mon, HWND hwnd)
{
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static auto fnMon = []() -> GetDpiForMonitorFn {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        return shcore ? reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor")) : nullptr;
    }();
    if (fnMon && mon)
    {
        UINT dx = 96, dy = 96;
        if (SUCCEEDED(fnMon(mon, 0 /* MDT_EFFECTIVE_DPI */, &dx, &dy)) && dx >= 96)
        {
            return std::clamp(static_cast<float>(dx) / 96.0f, 1.0f, 3.0f);
        }
    }
    using GetDpiForWindowFn = UINT(WINAPI*)(HWND);
    static auto fnWin = []() -> GetDpiForWindowFn {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        return u32 ? reinterpret_cast<GetDpiForWindowFn>(GetProcAddress(u32, "GetDpiForWindow")) : nullptr;
    }();
    if (fnWin && hwnd)
    {
        const UINT d = fnWin(hwnd);
        if (d >= 96) return std::clamp(static_cast<float>(d) / 96.0f, 1.0f, 3.0f);
    }
    return 1.0f;
}

bool IsFullscreenBusy()
{
    QUERY_USER_NOTIFICATION_STATE state = QUNS_ACCEPTS_NOTIFICATIONS;
    if (SUCCEEDED(SHQueryUserNotificationState(&state)))
    {
        return state == QUNS_BUSY || state == QUNS_RUNNING_D3D_FULL_SCREEN || state == QUNS_PRESENTATION_MODE;
    }
    return false;
}

bool HasAnyVisibleContent()
{
    if (g_pill.promptActive) return true;
    const auto& s = g_pill.state;
    return s.clickerActive || s.timerActive || s.keepAwakeActive || s.pinnedImageCount > 0;
}

bool ShouldBeVisibleNow()
{
    if (!HasAnyVisibleContent()) return false;
    if (IsFullscreenBusy() && !g_pill.state.clickerActive) return false;
    return true;
}

void ReleaseCachedSurfaces()
{
    if (g_pill.cachedBrush) { g_pill.cachedBrush->Release(); g_pill.cachedBrush = nullptr; }
    if (g_pill.cachedRt) { g_pill.cachedRt->Release(); g_pill.cachedRt = nullptr; }
    if (g_pill.cachedWicBmp) { g_pill.cachedWicBmp->Release(); g_pill.cachedWicBmp = nullptr; }
    if (g_pill.cachedMemDc)
    {
        if (g_pill.cachedOldBmp) SelectObject(g_pill.cachedMemDc, g_pill.cachedOldBmp);
        DeleteDC(g_pill.cachedMemDc);
        g_pill.cachedMemDc = nullptr;
        g_pill.cachedOldBmp = nullptr;
    }
    if (g_pill.cachedDib) { DeleteObject(g_pill.cachedDib); g_pill.cachedDib = nullptr; }
    g_pill.cachedBits = nullptr;
    g_pill.cachedPxW = 0;
    g_pill.cachedPxH = 0;
    g_pill.cachedDpiScale = 0.0f;
}

void ApplyEllipsisTrimming(IDWriteTextFormat* fmt)
{
    if (!g_pill.dwrite || !fmt) return;
    IDWriteInlineObject* ellipsis = nullptr;
    if (SUCCEEDED(g_pill.dwrite->CreateEllipsisTrimmingSign(fmt, &ellipsis)) && ellipsis)
    {
        DWRITE_TRIMMING trim{ DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0 };
        fmt->SetTrimming(&trim, ellipsis);
        ellipsis->Release();
    }
}

void EnsureFactories()
{
    if (!g_pill.d2d) D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_pill.d2d);
    if (!g_pill.dwrite) DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_pill.dwrite));
    if (!g_pill.wic) CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&g_pill.wic));
    if (g_pill.dwrite && !g_pill.fmtMain)
    {
        g_pill.dwrite->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.5f, L"", &g_pill.fmtMain);
        if (g_pill.fmtMain)
        {
            g_pill.fmtMain->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            g_pill.fmtMain->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            g_pill.fmtMain->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            ApplyEllipsisTrimming(g_pill.fmtMain);
        }
    }
    if (g_pill.dwrite && !g_pill.fmtBtn)
    {
        g_pill.dwrite->CreateTextFormat(L"Microsoft YaHei UI", nullptr, DWRITE_FONT_WEIGHT_BOLD,
            DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 11.5f, L"", &g_pill.fmtBtn);
        if (g_pill.fmtBtn)
        {
            g_pill.fmtBtn->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            g_pill.fmtBtn->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
            g_pill.fmtBtn->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
            ApplyEllipsisTrimming(g_pill.fmtBtn);
        }
    }
}

float MeasureTextWidthDip(const std::wstring& text, IDWriteTextFormat* fmt)
{
    if (text.empty()) return 0.0f;
    EnsureFactories();
    if (!g_pill.dwrite || !fmt) return static_cast<float>(text.size()) * 11.0f;
    IDWriteTextLayout* layout = nullptr;
    if (SUCCEEDED(g_pill.dwrite->CreateTextLayout(
            text.c_str(), static_cast<UINT32>(text.size()), fmt, 2000.0f, 48.0f, &layout)) && layout)
    {
        DWRITE_TEXT_METRICS m{};
        const float w = SUCCEEDED(layout->GetMetrics(&m)) ? m.widthIncludingTrailingWhitespace : 0.0f;
        layout->Release();
        return std::ceil(w);
    }
    return static_cast<float>(text.size()) * 11.0f;
}

std::wstring BuildStatusText(D2D1_COLOR_F& outAccent, bool& outIsTimer, float& outTimerProg)
{
    outIsTimer = false;
    outTimerProg = 0.0f;
    const auto& s = g_pill.state;
    if (s.clickerActive)
    {
        outAccent = llp::design::GlassTokens::AccentSuccess(1.0f);
        return L"连点中 · " + s.clickerLabel + L" · Ctrl+Alt+D 停";
    }
    if (s.timerActive)
    {
        outAccent = llp::design::GlassTokens::AccentFocus(1.0f);
        outIsTimer = true;
        outTimerProg = std::clamp(static_cast<float>(s.timerRemainingSec) / static_cast<float>(std::max(1, s.timerTotalSec)), 0.0f, 1.0f);
        wchar_t tbuf[32]{};
        std::swprintf(tbuf, 32, L"%02d:%02d", s.timerRemainingSec / 60, s.timerRemainingSec % 60);
        std::wstring text = std::wstring(tbuf) + L" · " + s.timerTitle;
        if (s.keepAwakeActive) text += L" · 防休眠";
        if (s.pinnedImageCount > 0) text += L" · 贴图×" + std::to_wstring(s.pinnedImageCount);
        return text;
    }
    std::wstring text;
    if (s.keepAwakeActive)
    {
        outAccent = llp::design::GlassTokens::AccentAmber(1.0f);
        text = L"防休眠已开";
    }
    if (s.pinnedImageCount > 0)
    {
        if (!s.keepAwakeActive) outAccent = llp::design::GlassTokens::AccentViolet(1.0f);
        if (!text.empty()) text += L" · ";
        text += L"置顶贴图 ×" + std::to_wstring(s.pinnedImageCount);
    }
    return text;
}

HMONITOR PickAnchorMonitor()
{
    HWND fg = GetForegroundWindow();
    if (fg && IsWindow(fg) && fg != g_pill.hwnd)
    {
        HMONITOR m = MonitorFromWindow(fg, MONITOR_DEFAULTTONEAREST);
        if (m) return m;
    }
    POINT zero{ 0, 0 };
    return MonitorFromPoint(zero, MONITOR_DEFAULTTOPRIMARY);
}

void RecomputeLayoutTargets()
{
    EnsureFactories();
    if (!g_pill.anchoredMonitor) g_pill.anchoredMonitor = PickAnchorMonitor();
    MONITORINFO mi{ sizeof(mi) };
    float maxWorkW = 520.0f;
    if (GetMonitorInfoW(g_pill.anchoredMonitor, &mi))
    {
        const float scale = QueryMonitorDpiScale(g_pill.anchoredMonitor, g_pill.hwnd);
        const float workDip = static_cast<float>(mi.rcWork.right - mi.rcWork.left) / std::max(1.0f, scale);
        maxWorkW = std::clamp(workDip * 0.65f, 260.0f, 520.0f);
    }

    if (g_pill.promptActive && !g_pill.state.clickerActive)
    {
        const float btnTextW = MeasureTextWidthDip(g_pill.promptPrimaryLabel, g_pill.fmtBtn);
        g_pill.primaryBtnWidthDip = std::clamp(btnTextW + 22.0f, 58.0f, 136.0f);
        const float msgW = MeasureTextWidthDip(g_pill.promptMessage, g_pill.fmtMain);
        const float total = 34.0f + msgW + 14.0f + g_pill.primaryBtnWidthDip + 6.0f + 26.0f + 12.0f;
        g_pill.targetWidthDip = std::clamp(total, 260.0f, maxWorkW);
        g_pill.targetHeightDip = 42.0f;
        return;
    }

    if (HasAnyVisibleContent())
    {
        D2D1_COLOR_F acc{};
        bool isT = false;
        float prog = 0.0f;
        const std::wstring text = BuildStatusText(acc, isT, prog);
        const float textW = MeasureTextWidthDip(text, g_pill.fmtMain);
        g_pill.targetWidthDip = std::clamp(32.0f + textW + 18.0f, 136.0f, maxWorkW);
        g_pill.targetHeightDip = 32.0f;
    }
}

void UpdateClickThroughStyle()
{
    if (!g_pill.hwnd || !IsWindow(g_pill.hwnd)) return;
    LONG_PTR ex = GetWindowLongPtrW(g_pill.hwnd, GWL_EXSTYLE);
    const bool interactive = g_pill.promptActive && !g_pill.state.clickerActive && ShouldBeVisibleNow();
    bool changed = false;
    if (interactive)
    {
        if (ex & WS_EX_TRANSPARENT)
        {
            SetWindowLongPtrW(g_pill.hwnd, GWL_EXSTYLE, ex & ~WS_EX_TRANSPARENT);
            changed = true;
        }
    }
    else
    {
        if ((ex & WS_EX_TRANSPARENT) == 0)
        {
            SetWindowLongPtrW(g_pill.hwnd, GWL_EXSTYLE, ex | WS_EX_TRANSPARENT);
            changed = true;
        }
    }
    if (changed)
    {
        SetWindowPos(g_pill.hwnd, nullptr, 0, 0, 0, 0,
            SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
    }
}

bool EnsureCachedSurfaces(int pxW, int pxH, float dpiScale)
{
    if (g_pill.cachedWicBmp && g_pill.cachedRt && g_pill.cachedBrush &&
        g_pill.cachedMemDc && g_pill.cachedDib && g_pill.cachedBits &&
        g_pill.cachedPxW == pxW && g_pill.cachedPxH == pxH &&
        std::abs(g_pill.cachedDpiScale - dpiScale) < 0.001f)
    {
        return true;
    }

    ReleaseCachedSurfaces();

    if (FAILED(g_pill.wic->CreateBitmap(static_cast<UINT>(pxW), static_cast<UINT>(pxH),
            GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &g_pill.cachedWicBmp)) || !g_pill.cachedWicBmp)
        return false;

    const float dpi = 96.0f * dpiScale;
    const auto rtProps = D2D1::RenderTargetProperties(
        D2D1_RENDER_TARGET_TYPE_DEFAULT,
        D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
        dpi, dpi);
    if (FAILED(g_pill.d2d->CreateWicBitmapRenderTarget(g_pill.cachedWicBmp, rtProps, &g_pill.cachedRt)) || !g_pill.cachedRt)
    {
        ReleaseCachedSurfaces();
        return false;
    }
    if (FAILED(g_pill.cachedRt->CreateSolidColorBrush(llp::design::GlassTokens::PillBgDark(0.90f), &g_pill.cachedBrush)) || !g_pill.cachedBrush)
    {
        ReleaseCachedSurfaces();
        return false;
    }

    HDC screenDc = GetDC(nullptr);
    g_pill.cachedMemDc = CreateCompatibleDC(screenDc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = pxW;
    bmi.bmiHeader.biHeight = -pxH;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    g_pill.cachedDib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &g_pill.cachedBits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (!g_pill.cachedMemDc || !g_pill.cachedDib || !g_pill.cachedBits)
    {
        ReleaseCachedSurfaces();
        return false;
    }
    g_pill.cachedOldBmp = SelectObject(g_pill.cachedMemDc, g_pill.cachedDib);
    g_pill.cachedPxW = pxW;
    g_pill.cachedPxH = pxH;
    g_pill.cachedDpiScale = dpiScale;
    return true;
}

void RenderPillFrame()
{
    if (!g_pill.hwnd || !IsWindow(g_pill.hwnd)) return;
    EnsureFactories();
    if (!g_pill.d2d || !g_pill.wic || !g_pill.fmtMain) return;

    const bool wantShow = ShouldBeVisibleNow();
    const float alpha = std::clamp(g_pill.alphaSpring.Value(), 0.0f, 1.0f);
    if (alpha <= 0.01f && !wantShow)
    {
        ShowWindow(g_pill.hwnd, SW_HIDE);
        UpdateClickThroughStyle();
        KillTimer(g_pill.hwnd, kAnimTimerId);
        // If hidden solely due to fullscreen suppression while content is still active, poll lightly for fullscreen exit
        if (HasAnyVisibleContent())
        {
            SetTimer(g_pill.hwnd, kFullscreenPollTimerId, 1500, nullptr);
        }
        else
        {
            KillTimer(g_pill.hwnd, kFullscreenPollTimerId);
            g_pill.anchoredMonitor = nullptr;
        }
        return;
    }

    if (!g_pill.anchoredMonitor) g_pill.anchoredMonitor = PickAnchorMonitor();
    MONITORINFO mi{ sizeof(mi) };
    if (!GetMonitorInfoW(g_pill.anchoredMonitor, &mi))
    {
        g_pill.anchoredMonitor = PickAnchorMonitor();
        GetMonitorInfoW(g_pill.anchoredMonitor, &mi);
    }
    const float dpiScale = QueryMonitorDpiScale(g_pill.anchoredMonitor, g_pill.hwnd);
    g_pill.dpiScale = dpiScale;

    const float widthDip = std::clamp(g_pill.widthSpring.Value(), 132.0f, 520.0f);
    const float heightDip = std::clamp(g_pill.heightSpring.Value(), 30.0f, 46.0f);
    const int pxW = std::max(64, static_cast<int>(std::ceil(widthDip * dpiScale)));
    const int pxH = std::max(28, static_cast<int>(std::ceil(heightDip * dpiScale)));

    if (!EnsureCachedSurfaces(pxW, pxH, dpiScale)) return;

    ID2D1RenderTarget* rt = g_pill.cachedRt;
    ID2D1SolidColorBrush* br = g_pill.cachedBrush;

    rt->BeginDraw();
    rt->SetAntialiasMode(D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
    rt->Clear(D2D1::ColorF(0, 0, 0, 0));

    const float rad = heightDip * 0.5f;
    const D2D1_ROUNDED_RECT pillRect = D2D1::RoundedRect(
        D2D1::RectF(1.0f, 1.0f, widthDip - 1.0f, heightDip - 1.0f), rad - 1.0f, rad - 1.0f);

    const bool showPromptMode = g_pill.promptActive && !g_pill.state.clickerActive;
    D2D1_COLOR_F accent = g_pill.lastAccent;
    std::wstring statusText;
    bool isTimer = false;
    float timerProg = 0.0f;

    if (showPromptMode)
    {
        accent = llp::design::GlassTokens::AccentAmber(1.0f);
        g_pill.lastAccent = accent;
        g_pill.lastRenderedText = g_pill.promptMessage;
        g_pill.lastWasTimer = false;
    }
    else if (HasAnyVisibleContent())
    {
        statusText = BuildStatusText(accent, isTimer, timerProg);
        g_pill.lastAccent = accent;
        g_pill.lastRenderedText = statusText;
        g_pill.lastWasTimer = isTimer;
        g_pill.lastTimerProgress = timerProg;
    }
    else
    {
        // Exit fade-out frame: preserve last snapshot so pill never flashes blank black
        statusText = g_pill.lastRenderedText;
        accent = g_pill.lastAccent;
        isTimer = g_pill.lastWasTimer;
        timerProg = g_pill.lastTimerProgress;
    }

    // 1. Dark frosted liquid glass body
    br->SetColor(llp::design::GlassTokens::PillBgDark(0.90f));
    rt->FillRoundedRectangle(pillRect, br);

    // 2. Top meniscus sheen
    br->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f));
    rt->FillRoundedRectangle(D2D1::RoundedRect(
        D2D1::RectF(2.0f, 1.5f, widthDip - 2.0f, heightDip * 0.48f), rad - 2.0f, rad - 2.0f), br);

    // 3. Dual-angle Liquid Glass rim gradient
    D2D1_GRADIENT_STOP stops[3] = {
        { 0.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.58f) },
        { 0.5f, D2D1::ColorF(accent.r, accent.g, accent.b, 0.65f) },
        { 1.0f, D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.28f) }
    };
    ID2D1GradientStopCollection* gsc = nullptr;
    ID2D1LinearGradientBrush* rimBr = nullptr;
    if (SUCCEEDED(rt->CreateGradientStopCollection(stops, 3, &gsc)) && gsc)
    {
        rt->CreateLinearGradientBrush(
            D2D1::LinearGradientBrushProperties(D2D1::Point2F(0, 0), D2D1::Point2F(widthDip, heightDip)),
            gsc, &rimBr);
        gsc->Release();
    }
    if (rimBr)
    {
        rt->DrawRoundedRectangle(pillRect, rimBr, 1.35f);
        rimBr->Release();
    }

    // 4. Glowing semantic status dot
    br->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, 0.28f));
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(16.0f, heightDip * 0.5f), 7.5f, 7.5f), br);
    br->SetColor(accent);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(16.0f, heightDip * 0.5f), 4.2f, 4.2f), br);

    // 5. Content clipped cleanly inside pill interior (prevents button squeeze during width transitions)
    rt->PushAxisAlignedClip(D2D1::RectF(26.0f, 1.0f, widthDip - 6.0f, heightDip - 1.0f), D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);

    if (showPromptMode)
    {
        const float layoutW = std::max(widthDip, g_pill.targetWidthDip);
        int remainMs = g_pill.promptPausedRemainMs;
        if (!g_pill.promptHovered)
        {
            const auto now = std::chrono::steady_clock::now();
            remainMs = static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(g_pill.promptDeadline - now).count());
        }
        const float remain = std::clamp(static_cast<float>(remainMs) / static_cast<float>(std::max(1000, g_pill.promptTotalDurationMs)), 0.0f, 1.0f);
        br->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, 0.78f));
        rt->FillRectangle(D2D1::RectF(18.0f, heightDip - 3.0f, 18.0f + (widthDip - 36.0f) * remain, heightDip - 1.2f), br);

        const float dismissRight = layoutW - 10.0f;
        const float dismissLeft = dismissRight - 26.0f;
        const float primaryRight = dismissLeft - 6.0f;
        const float primaryLeft = primaryRight - g_pill.primaryBtnWidthDip;

        g_pill.dismissBtnRect = D2D1::RectF(dismissLeft, 8.0f, dismissRight, heightDip - 8.0f);
        g_pill.primaryBtnRect = D2D1::RectF(primaryLeft, 7.0f, primaryRight, heightDip - 7.0f);

        br->SetColor(llp::design::GlassTokens::TextPrimary());
        rt->DrawTextW(g_pill.promptMessage.c_str(), static_cast<UINT32>(g_pill.promptMessage.size()),
            g_pill.fmtMain, D2D1::RectF(30.0f, 0.0f, std::max(38.0f, primaryLeft - 10.0f), heightDip),
            br, D2D1_DRAW_TEXT_OPTIONS_CLIP);

        br->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, 0.28f));
        rt->FillRoundedRectangle(D2D1::RoundedRect(g_pill.primaryBtnRect, 7.0f, 7.0f), br);
        br->SetColor(accent);
        rt->DrawTextW(g_pill.promptPrimaryLabel.c_str(), static_cast<UINT32>(g_pill.promptPrimaryLabel.size()),
            g_pill.fmtBtn, g_pill.primaryBtnRect, br, D2D1_DRAW_TEXT_OPTIONS_CLIP);

        br->SetColor(D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.08f));
        rt->FillRoundedRectangle(D2D1::RoundedRect(g_pill.dismissBtnRect, 7.0f, 7.0f), br);
        br->SetColor(llp::design::GlassTokens::TextMuted());
        rt->DrawTextW(L"×", 1, g_pill.fmtBtn, g_pill.dismissBtnRect, br);
    }
    else
    {
        if (isTimer)
        {
            br->SetColor(D2D1::ColorF(accent.r, accent.g, accent.b, 0.72f));
            rt->FillRectangle(D2D1::RectF(16.0f, heightDip - 2.6f, 16.0f + (widthDip - 32.0f) * timerProg, heightDip - 1.0f), br);
        }
        br->SetColor(llp::design::GlassTokens::TextPrimary());
        rt->DrawTextW(statusText.c_str(), static_cast<UINT32>(statusText.size()),
            g_pill.fmtMain, D2D1::RectF(30.0f, 0.0f, widthDip - 14.0f, heightDip),
            br, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }

    rt->PopAxisAlignedClip();
    rt->EndDraw();

    // Upload cached premultiplied PBGRA pixels via UpdateLayeredWindow (zero per-frame GDI/WIC allocation)
    g_pill.cachedWicBmp->CopyPixels(nullptr, static_cast<UINT>(pxW * 4), static_cast<UINT>(pxW * pxH * 4), static_cast<BYTE*>(g_pill.cachedBits));

    const int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - pxW) / 2;
    const int y = mi.rcWork.top + static_cast<int>(std::round(12.0f * dpiScale));

    HDC screenDc = GetDC(nullptr);
    POINT dstPt{ x, y };
    POINT srcPt{ 0, 0 };
    SIZE sz{ pxW, pxH };
    BLENDFUNCTION bf{ AC_SRC_OVER, 0, static_cast<BYTE>(std::round(alpha * 255.0f)), AC_SRC_ALPHA };
    UpdateLayeredWindow(g_pill.hwnd, screenDc, &dstPt, &sz, g_pill.cachedMemDc, &srcPt, 0, &bf, ULW_ALPHA);
    ReleaseDC(nullptr, screenDc);

    if (wantShow && !IsWindowVisible(g_pill.hwnd))
    {
        ShowWindow(g_pill.hwnd, SW_SHOWNOACTIVATE);
        UpdateClickThroughStyle();
    }
}

void StartOrRefreshAnimation()
{
    if (!g_pill.hwnd || !IsWindow(g_pill.hwnd)) return;

    if (g_pill.promptActive && !g_pill.promptHovered && std::chrono::steady_clock::now() >= g_pill.promptDeadline)
    {
        g_pill.promptActive = false;
        g_pill.promptOnPrimary = nullptr;
    }

    const bool wantShow = ShouldBeVisibleNow();
    const bool wasHidden = !IsWindowVisible(g_pill.hwnd) && g_pill.alphaSpring.Value() <= 0.01f;

    if (wantShow)
    {
        KillTimer(g_pill.hwnd, kFullscreenPollTimerId);
        if (wasHidden)
        {
            g_pill.anchoredMonitor = PickAnchorMonitor();
        }
        RecomputeLayoutTargets();
        if (wasHidden)
        {
            // Cold start from hidden: snap geometry before first paint (zero shrink/flash)
            g_pill.widthSpring.SnapTo(g_pill.targetWidthDip);
            g_pill.heightSpring.SnapTo(g_pill.targetHeightDip);
        }
        else
        {
            g_pill.widthSpring.SetTarget(g_pill.targetWidthDip);
            g_pill.heightSpring.SetTarget(g_pill.targetHeightDip);
        }
        g_pill.alphaSpring.SetTarget(1.0f);
    }
    else
    {
        g_pill.alphaSpring.SetTarget(0.0f);
        if (wasHidden)
        {
            UpdateClickThroughStyle();
            if (HasAnyVisibleContent())
            {
                SetTimer(g_pill.hwnd, kFullscreenPollTimerId, 1500, nullptr);
            }
            else
            {
                KillTimer(g_pill.hwnd, kFullscreenPollTimerId);
            }
            return;
        }
    }

    UpdateClickThroughStyle();
    g_pill.lastTick = std::chrono::steady_clock::now();

    const bool promptTicking = g_pill.promptActive && !g_pill.state.clickerActive && !g_pill.promptHovered && wantShow;
    const bool needAnim =
        !g_pill.alphaSpring.IsSettled(0.005f, 0.01f) ||
        !g_pill.widthSpring.IsSettled(0.25f, 0.5f) ||
        !g_pill.heightSpring.IsSettled(0.25f, 0.5f) ||
        promptTicking;

    if (needAnim)
    {
        // Step a tiny initial frame if waking from alpha 0 so first ShowWindow is already positioned & non-zero
        if (wasHidden && wantShow)
        {
            g_pill.alphaSpring.Step(0.016f);
        }
        RenderPillFrame();
        SetTimer(g_pill.hwnd, kAnimTimerId, 16, nullptr);
    }
    else
    {
        // Settled 1Hz update (e.g. FocusTimer tick): render exactly once and do NOT spin a 16ms timer
        RenderPillFrame();
        KillTimer(g_pill.hwnd, kAnimTimerId);
    }
}

void DrainPendingUpdatesOnUiThread()
{
    PendingUpdate local;
    {
        std::lock_guard<std::mutex> lock(g_pill.pendingMutex);
        local = std::move(g_pill.pending);
        g_pill.pending = PendingUpdate{};
    }

    if (local.hasStatus)
    {
        g_pill.state = local.status;
    }
    if (local.dismissPrompt)
    {
        g_pill.promptActive = false;
        g_pill.promptOnPrimary = nullptr;
        g_pill.promptHovered = false;
    }
    if (local.hasPrompt)
    {
        // Safety interlock: never override active AutoClicker warning or display in fullscreen
        if (!g_pill.state.clickerActive && !IsFullscreenBusy())
        {
            g_pill.promptActive = true;
            g_pill.promptMessage = std::move(local.promptMessage);
            g_pill.promptPrimaryLabel = std::move(local.promptPrimaryLabel);
            g_pill.promptOnPrimary = std::move(local.promptOnPrimary);
            g_pill.promptTotalDurationMs = std::clamp(local.promptDurationMs, 2000, 15000);
            g_pill.promptPausedRemainMs = g_pill.promptTotalDurationMs;
            g_pill.promptDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(g_pill.promptTotalDurationMs);
            g_pill.promptHovered = false;
            g_pill.anchoredMonitor = PickAnchorMonitor();
        }
    }

    StartOrRefreshAnimation();
}

LRESULT CALLBACK DynamicPillWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case kMsgSyncDispatch:
        DrainPendingUpdatesOnUiThread();
        return 0;

    case WM_TIMER:
        if (wParam == kFullscreenPollTimerId)
        {
            if (ShouldBeVisibleNow())
            {
                KillTimer(hwnd, kFullscreenPollTimerId);
                StartOrRefreshAnimation();
            }
            else if (!HasAnyVisibleContent())
            {
                KillTimer(hwnd, kFullscreenPollTimerId);
            }
            return 0;
        }
        if (wParam == kAnimTimerId)
        {
            const auto now = std::chrono::steady_clock::now();
            const float dt = std::chrono::duration<float>(now - g_pill.lastTick).count();
            g_pill.lastTick = now;

            if (g_pill.promptActive && !g_pill.promptHovered)
            {
                if (now >= g_pill.promptDeadline)
                {
                    g_pill.promptActive = false;
                    g_pill.promptOnPrimary = nullptr;
                    RecomputeLayoutTargets();
                    UpdateClickThroughStyle();
                }
            }

            const bool wantShow = ShouldBeVisibleNow();
            g_pill.alphaSpring.SetTarget(wantShow ? 1.0f : 0.0f);
            if (wantShow)
            {
                g_pill.widthSpring.SetTarget(g_pill.targetWidthDip);
                g_pill.heightSpring.SetTarget(g_pill.targetHeightDip);
            }
            g_pill.alphaSpring.Step(dt);
            g_pill.widthSpring.Step(dt);
            g_pill.heightSpring.Step(dt);

            if (!wantShow && g_pill.alphaSpring.Value() <= 0.01f)
            {
                g_pill.alphaSpring.SnapTo(0.0f);
            }

            UpdateClickThroughStyle();
            RenderPillFrame();

            const bool promptTicking = g_pill.promptActive && !g_pill.state.clickerActive && !g_pill.promptHovered && wantShow;
            const bool animating =
                !g_pill.alphaSpring.IsSettled(0.005f, 0.01f) ||
                !g_pill.widthSpring.IsSettled(0.25f, 0.5f) ||
                !g_pill.heightSpring.IsSettled(0.25f, 0.5f) ||
                promptTicking;
            if (!animating)
            {
                KillTimer(hwnd, kAnimTimerId);
            }
            return 0;
        }
        break;

    case WM_MOUSEMOVE:
        if (g_pill.promptActive && !g_pill.state.clickerActive && !g_pill.promptHovered)
        {
            g_pill.promptHovered = true;
            const auto now = std::chrono::steady_clock::now();
            g_pill.promptPausedRemainMs = std::max(500,
                static_cast<int>(std::chrono::duration_cast<std::chrono::milliseconds>(g_pill.promptDeadline - now).count()));
            TRACKMOUSEEVENT tme{ sizeof(tme), TME_LEAVE, hwnd, 0 };
            TrackMouseEvent(&tme);
            // If springs have already settled, freeze progress bar and stop 60Hz spin while hovered
            if (g_pill.alphaSpring.IsSettled(0.005f, 0.01f) &&
                g_pill.widthSpring.IsSettled(0.25f, 0.5f) &&
                g_pill.heightSpring.IsSettled(0.25f, 0.5f))
            {
                KillTimer(hwnd, kAnimTimerId);
            }
        }
        return 0;

    case WM_MOUSELEAVE:
        if (g_pill.promptHovered)
        {
            g_pill.promptHovered = false;
            g_pill.promptDeadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(g_pill.promptPausedRemainMs);
            if (g_pill.promptActive && ShouldBeVisibleNow())
            {
                g_pill.lastTick = std::chrono::steady_clock::now();
                SetTimer(hwnd, kAnimTimerId, 16, nullptr);
            }
        }
        return 0;

    case WM_LBUTTONDOWN:
        if (g_pill.promptActive && !g_pill.state.clickerActive && ShouldBeVisibleNow())
        {
            const float invDpi = 1.0f / std::max(1.0f, g_pill.dpiScale);
            const float x = static_cast<float>(GET_X_LPARAM(lParam)) * invDpi;
            const float y = static_cast<float>(GET_Y_LPARAM(lParam)) * invDpi;
            if (x >= g_pill.primaryBtnRect.left && x <= g_pill.primaryBtnRect.right &&
                y >= g_pill.primaryBtnRect.top && y <= g_pill.primaryBtnRect.bottom)
            {
                auto cb = std::move(g_pill.promptOnPrimary);
                DynamicPill::DismissPrompt();
                if (cb) cb();
                return 0;
            }
            if (x >= g_pill.dismissBtnRect.left && x <= g_pill.dismissBtnRect.right &&
                y >= g_pill.dismissBtnRect.top && y <= g_pill.dismissBtnRect.bottom)
            {
                DynamicPill::DismissPrompt();
                return 0;
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void EnsurePillWindowOnUiThread()
{
    if (g_pill.hwnd && IsWindow(g_pill.hwnd)) return;
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = DynamicPillWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kDynamicPillClass;
        RegisterClassExW(&wc);
        registered = true;
    }
    g_pill.uiThreadId = GetCurrentThreadId();
    g_pill.hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE,
        kDynamicPillClass,
        L"LightLaunchpad Dynamic Pill",
        WS_POPUP,
        -32000, -32000, 1, 1,
        nullptr, nullptr, hInst, nullptr);
}

void DispatchUpdate()
{
    if (g_pill.hwnd && IsWindow(g_pill.hwnd))
    {
        if (GetCurrentThreadId() == g_pill.uiThreadId)
        {
            DrainPendingUpdatesOnUiThread();
        }
        else
        {
            PostMessageW(g_pill.hwnd, kMsgSyncDispatch, 0, 0);
        }
        return;
    }
    // Fallback lazy creation only if called directly on the UI thread before explicit Initialize()
    if (g_pill.uiThreadId == 0 || GetCurrentThreadId() == g_pill.uiThreadId)
    {
        EnsurePillWindowOnUiThread();
        if (g_pill.hwnd) DrainPendingUpdatesOnUiThread();
    }
}

} // namespace

void DynamicPill::Initialize(HWND mainUiHwnd)
{
    if (mainUiHwnd && IsWindow(mainUiHwnd))
    {
        g_pill.uiThreadId = GetWindowThreadProcessId(mainUiHwnd, nullptr);
    }
    if (GetCurrentThreadId() == g_pill.uiThreadId || g_pill.uiThreadId == 0)
    {
        EnsurePillWindowOnUiThread();
    }
}

void DynamicPill::SyncStatus(const DynamicPillState& state)
{
    {
        std::lock_guard<std::mutex> lock(g_pill.pendingMutex);
        g_pill.pending.hasStatus = true;
        g_pill.pending.status = state;
    }
    DispatchUpdate();
}

void DynamicPill::ShowTransientPrompt(
    const std::wstring& message,
    const std::wstring& primaryActionLabel,
    std::function<void()> onPrimary,
    int durationMs)
{
    {
        std::lock_guard<std::mutex> lock(g_pill.pendingMutex);
        g_pill.pending.dismissPrompt = false;
        g_pill.pending.hasPrompt = true;
        g_pill.pending.promptMessage = message;
        g_pill.pending.promptPrimaryLabel = primaryActionLabel;
        g_pill.pending.promptOnPrimary = std::move(onPrimary);
        g_pill.pending.promptDurationMs = std::clamp(durationMs, 2000, 15000);
    }
    DispatchUpdate();
}

void DynamicPill::DismissPrompt()
{
    {
        std::lock_guard<std::mutex> lock(g_pill.pendingMutex);
        g_pill.pending.hasPrompt = false;
        g_pill.pending.promptOnPrimary = nullptr;
        g_pill.pending.dismissPrompt = true;
    }
    DispatchUpdate();
}

void DynamicPill::Shutdown()
{
    {
        std::lock_guard<std::mutex> lock(g_pill.pendingMutex);
        g_pill.pending = PendingUpdate{};
    }
    g_pill.promptActive = false;
    g_pill.promptOnPrimary = nullptr;
    if (g_pill.hwnd && IsWindow(g_pill.hwnd))
    {
        KillTimer(g_pill.hwnd, kAnimTimerId);
        KillTimer(g_pill.hwnd, kFullscreenPollTimerId);
        DestroyWindow(g_pill.hwnd);
        g_pill.hwnd = nullptr;
    }
    ReleaseCachedSurfaces();
    if (g_pill.fmtBtn) { g_pill.fmtBtn->Release(); g_pill.fmtBtn = nullptr; }
    if (g_pill.fmtMain) { g_pill.fmtMain->Release(); g_pill.fmtMain = nullptr; }
    if (g_pill.wic) { g_pill.wic->Release(); g_pill.wic = nullptr; }
    if (g_pill.dwrite) { g_pill.dwrite->Release(); g_pill.dwrite = nullptr; }
    if (g_pill.d2d) { g_pill.d2d->Release(); g_pill.d2d = nullptr; }
}

} // namespace llp::render
