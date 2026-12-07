#include "QuickTools.h"
#include "Hotwords.h"
#include "render/DynamicPill.h"

#include <d2d1.h>
#include <dwrite.h>
#include <dwmapi.h>
#include <wincodec.h>
#include <windowsx.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <mutex>
#include <thread>
#include <vector>

namespace llp::quicktools
{
namespace
{

constexpr wchar_t kPinClassName[] = L"LightLaunchpad.PinImageWindow";
constexpr wchar_t kPickerClassName[] = L"LightLaunchpad.ColorPickerWindow";
constexpr wchar_t kTimerClassName[] = L"LightLaunchpad.QuickToolsTimer";

constexpr UINT_PTR kAwakeTimerId = 4101;
constexpr UINT_PTR kFocusTickTimerId = 4102;
constexpr int kPinMenuReset = 5001;
constexpr int kPinMenuAlpha70 = 5002;
constexpr int kPinMenuAlpha100 = 5003;
constexpr int kPinMenuClose = 5004;
constexpr int kPinMenuCloseAll = 5005;

// Global state
std::vector<HWND> g_pinWindows;
HWND g_timerHwnd = nullptr;
HWND g_pickerHwnd = nullptr;

bool g_focusTimerActive = false;
int g_focusTimerTotalSec = 1500;
std::chrono::steady_clock::time_point g_focusTimerEnd{};
std::wstring g_focusTimerTitle = L"专注倒计时";

std::atomic<bool> g_clickerRunning{false};
std::atomic<int> g_clickerIntervalMs{100};
std::atomic<bool> g_clickerRightButton{false};
std::thread g_clickerThread;
std::mutex g_clickerMutex;

bool g_keepAwakeActive = false;
bool g_keepAwakeTimed = false;
std::chrono::steady_clock::time_point g_keepAwakeEnd{};

ID2D1Factory* g_d2dFactory = nullptr;
IDWriteFactory* g_dwriteFactory = nullptr;
IDWriteTextFormat* g_badgeFormat = nullptr;

void EnsureGraphicsFactories()
{
    if (!g_d2dFactory)
    {
        D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, &g_d2dFactory);
    }
    if (!g_dwriteFactory)
    {
        DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&g_dwriteFactory));
    }
    if (g_dwriteFactory && !g_badgeFormat)
    {
        g_dwriteFactory->CreateTextFormat(
            L"Segoe UI",
            nullptr,
            DWRITE_FONT_WEIGHT_SEMI_BOLD,
            DWRITE_FONT_STYLE_NORMAL,
            DWRITE_FONT_STRETCH_NORMAL,
            11.0f,
            L"",
            &g_badgeFormat);
        if (g_badgeFormat)
        {
            g_badgeFormat->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
            g_badgeFormat->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        }
    }
}

std::wstring TrimWide(const std::wstring& s)
{
    size_t b = 0;
    while (b < s.size() && std::iswspace(s[b])) ++b;
    size_t e = s.size();
    while (e > b && std::iswspace(s[e - 1])) --e;
    return s.substr(b, e - b);
}

std::wstring ToLowerWide(std::wstring s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](wchar_t ch) { return static_cast<wchar_t>(std::towlower(ch)); });
    return s;
}

bool LoadImagePixelsWic(const std::wstring& path, UINT& outW, UINT& outH, std::vector<BYTE>& outPbgra)
{
    IWICImagingFactory* factory = nullptr;
    HRESULT hr = CoCreateInstance(
        CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
        IID_PPV_ARGS(&factory));
    if (FAILED(hr) || !factory) return false;

    IWICBitmapDecoder* decoder = nullptr;
    hr = factory->CreateDecoderFromFilename(
        path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnLoad, &decoder);
    if (FAILED(hr) || !decoder)
    {
        factory->Release();
        return false;
    }

    IWICBitmapFrameDecode* frame = nullptr;
    hr = decoder->GetFrame(0, &frame);
    bool ok = false;
    if (SUCCEEDED(hr) && frame)
    {
        IWICFormatConverter* converter = nullptr;
        hr = factory->CreateFormatConverter(&converter);
        if (SUCCEEDED(hr) && converter)
        {
            hr = converter->Initialize(
                frame,
                GUID_WICPixelFormat32bppPBGRA,
                WICBitmapDitherTypeNone,
                nullptr,
                0.0,
                WICBitmapPaletteTypeCustom);
            if (SUCCEEDED(hr))
            {
                UINT w = 0, h = 0;
                if (SUCCEEDED(converter->GetSize(&w, &h)) && w > 0 && h > 0 && w <= 8192 && h <= 8192)
                {
                    const UINT stride = w * 4;
                    outPbgra.resize(static_cast<size_t>(stride) * h);
                    if (SUCCEEDED(converter->CopyPixels(nullptr, stride, static_cast<UINT>(outPbgra.size()), outPbgra.data())))
                    {
                        outW = w;
                        outH = h;
                        ok = true;
                    }
                }
            }
            converter->Release();
        }
        frame->Release();
    }
    decoder->Release();
    factory->Release();
    return ok;
}

// ============================================================================
// 1. Pinned Image Floating Window (Snipaste-style F3 Pin)
// ============================================================================

struct PinWindowState
{
    UINT imgW = 0;
    UINT imgH = 0;
    std::vector<BYTE> pbgra;
    float scale = 1.0f;
    BYTE alpha = 255;
    bool hovered = false;
    bool dragging = false;
    POINT dragStartCursor{};
    POINT dragStartWin{};
    ID2D1HwndRenderTarget* rt = nullptr;
    ID2D1Bitmap* bmp = nullptr;

    ~PinWindowState()
    {
        if (bmp) bmp->Release();
        if (rt) rt->Release();
    }
};

void ApplyWindowRoundCorners(HWND hwnd)
{
    const DWORD pref = 2; // DWMWCP_ROUND
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &pref, sizeof(pref));
}

void EnsurePinRenderTarget(HWND hwnd, PinWindowState* s)
{
    EnsureGraphicsFactories();
    if (!g_d2dFactory || !s) return;
    RECT rc{};
    GetClientRect(hwnd, &rc);
    const UINT w = static_cast<UINT>(std::max<LONG>(1, rc.right - rc.left));
    const UINT h = static_cast<UINT>(std::max<LONG>(1, rc.bottom - rc.top));
    if (!s->rt)
    {
        auto rtProps = D2D1::RenderTargetProperties();
        rtProps.dpiX = 96.0f;
        rtProps.dpiY = 96.0f;
        auto hwndProps = D2D1::HwndRenderTargetProperties(hwnd, D2D1::SizeU(w, h));
        if (FAILED(g_d2dFactory->CreateHwndRenderTarget(rtProps, hwndProps, &s->rt)))
        {
            s->rt = nullptr;
            return;
        }
    }
    if (!s->bmp && s->rt && !s->pbgra.empty())
    {
        D2D1_BITMAP_PROPERTIES props = D2D1::BitmapProperties(
            D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
        s->rt->CreateBitmap(D2D1::SizeU(s->imgW, s->imgH), s->pbgra.data(), s->imgW * 4, &props, &s->bmp);
    }
}

void PaintPinWindow(HWND hwnd, PinWindowState* s)
{
    EnsurePinRenderTarget(hwnd, s);
    if (!s || !s->rt) return;

    RECT rc{};
    GetClientRect(hwnd, &rc);
    const float w = static_cast<float>(std::max<LONG>(1, rc.right - rc.left));
    const float h = static_cast<float>(std::max<LONG>(1, rc.bottom - rc.top));

    s->rt->BeginDraw();
    s->rt->Clear(D2D1::ColorF(0.08f, 0.09f, 0.11f, 1.0f));
    if (s->bmp)
    {
        s->rt->DrawBitmap(
            s->bmp,
            D2D1::RectF(0.0f, 0.0f, w, h),
            1.0f,
            D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }

    // Crisp Liquid Glass outer rim
    ID2D1SolidColorBrush* rimBrush = nullptr;
    s->rt->CreateSolidColorBrush(
        s->hovered ? D2D1::ColorF(0.35f, 0.68f, 1.0f, 0.92f) : D2D1::ColorF(1.0f, 1.0f, 1.0f, 0.42f),
        &rimBrush);
    if (rimBrush)
    {
        s->rt->DrawRectangle(D2D1::RectF(0.5f, 0.5f, w - 0.5f, h - 0.5f), rimBrush, s->hovered ? 2.0f : 1.0f);
        rimBrush->Release();
    }

    // Subtle hover badge showing zoom & close hint
    if (s->hovered && g_badgeFormat && w >= 120.0f && h >= 60.0f)
    {
        wchar_t label[64]{};
        const int pct = static_cast<int>(std::round(s->scale * 100.0f));
        const int alphaPct = static_cast<int>(std::round(static_cast<double>(s->alpha) * 100.0 / 255.0));
        if (alphaPct < 100)
            std::swprintf(label, 64, L"%d%% · 不透明 %d%% · Esc 关闭", pct, alphaPct);
        else
            std::swprintf(label, 64, L"%d%% · 滚轮缩放 · 双击/Esc关闭", pct);

        const float bw = std::min(w - 16.0f, 186.0f);
        const float bh = 22.0f;
        const D2D1_ROUNDED_RECT pill = D2D1::RoundedRect(
            D2D1::RectF(w - bw - 8.0f, h - bh - 8.0f, w - 8.0f, h - 8.0f), 11.0f, 11.0f);

        ID2D1SolidColorBrush* bgBrush = nullptr;
        ID2D1SolidColorBrush* txtBrush = nullptr;
        s->rt->CreateSolidColorBrush(D2D1::ColorF(0.06f, 0.08f, 0.12f, 0.78f), &bgBrush);
        s->rt->CreateSolidColorBrush(D2D1::ColorF(0.95f, 0.97f, 1.0f, 0.95f), &txtBrush);
        if (bgBrush && txtBrush)
        {
            s->rt->FillRoundedRectangle(pill, bgBrush);
            s->rt->DrawTextW(label, static_cast<UINT32>(wcslen(label)), g_badgeFormat, pill.rect, txtBrush);
        }
        if (bgBrush) bgBrush->Release();
        if (txtBrush) txtBrush->Release();
    }

    const HRESULT hr = s->rt->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET)
    {
        if (s->bmp) { s->bmp->Release(); s->bmp = nullptr; }
        if (s->rt) { s->rt->Release(); s->rt = nullptr; }
    }
}

void ResizePinAroundCenter(HWND hwnd, PinWindowState* s, float nextScale)
{
    if (!s) return;
    nextScale = std::clamp(nextScale, 0.2f, 4.0f);
    if (std::abs(nextScale - s->scale) < 0.005f) return;

    RECT wr{};
    GetWindowRect(hwnd, &wr);
    const int cx = (wr.left + wr.right) / 2;
    const int cy = (wr.top + wr.bottom) / 2;

    s->scale = nextScale;
    const int newW = std::max(48, static_cast<int>(std::round(s->imgW * s->scale)));
    const int newH = std::max(48, static_cast<int>(std::round(s->imgH * s->scale)));
    SetWindowPos(hwnd, HWND_TOPMOST, cx - newW / 2, cy - newH / 2, newW, newH, SWP_NOACTIVATE);
    if (s->rt) s->rt->Resize(D2D1::SizeU(static_cast<UINT>(newW), static_cast<UINT>(newH)));
    InvalidateRect(hwnd, nullptr, FALSE);
}

void SyncDynamicPillState();

LRESULT CALLBACK PinWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* s = reinterpret_cast<PinWindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd, &ps);
        PaintPinWindow(hwnd, s);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE:
    {
        if (s)
        {
            if (s->dragging)
            {
                POINT pt{};
                GetCursorPos(&pt);
                const int nx = s->dragStartWin.x + (pt.x - s->dragStartCursor.x);
                const int ny = s->dragStartWin.y + (pt.y - s->dragStartCursor.y);
                SetWindowPos(hwnd, HWND_TOPMOST, nx, ny, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
            }
            else if (!s->hovered)
            {
                s->hovered = true;
                TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
                TrackMouseEvent(&tme);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        }
        return 0;
    }
    case WM_MOUSELEAVE:
        if (s && s->hovered)
        {
            s->hovered = false;
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_LBUTTONDOWN:
        if (s)
        {
            SetFocus(hwnd);
            s->dragging = true;
            GetCursorPos(&s->dragStartCursor);
            RECT wr{};
            GetWindowRect(hwnd, &wr);
            s->dragStartWin = {wr.left, wr.top};
            SetCapture(hwnd);
        }
        return 0;
    case WM_LBUTTONUP:
        if (s && s->dragging)
        {
            s->dragging = false;
            ReleaseCapture();
        }
        return 0;
    case WM_LBUTTONDBLCLK:
    case WM_MBUTTONDOWN:
        DestroyWindow(hwnd);
        return 0;
    case WM_RBUTTONUP:
    {
        HMENU menu = CreatePopupMenu();
        if (menu)
        {
            AppendMenuW(menu, MF_STRING, kPinMenuReset, L"重置 100% 大小");
            AppendMenuW(menu, MF_STRING, kPinMenuAlpha70, L"半透明 (70%)");
            AppendMenuW(menu, MF_STRING, kPinMenuAlpha100, L"不透明 (100%)");
            AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
            AppendMenuW(menu, MF_STRING, kPinMenuClose, L"关闭此贴图 (Esc)");
            if (g_pinWindows.size() > 1)
                AppendMenuW(menu, MF_STRING, kPinMenuCloseAll, L"关闭全部贴图");
            POINT pt{};
            GetCursorPos(&pt);
            const int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, hwnd, nullptr);
            DestroyMenu(menu);
            if (cmd == kPinMenuReset) ResizePinAroundCenter(hwnd, s, 1.0f);
            else if (cmd == kPinMenuAlpha70 && s)
            {
                s->alpha = 178;
                SetLayeredWindowAttributes(hwnd, 0, s->alpha, LWA_ALPHA);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (cmd == kPinMenuAlpha100 && s)
            {
                s->alpha = 255;
                SetLayeredWindowAttributes(hwnd, 0, s->alpha, LWA_ALPHA);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if (cmd == kPinMenuClose) DestroyWindow(hwnd);
            else if (cmd == kPinMenuCloseAll) CloseAllPinnedImages();
        }
        return 0;
    }
    case WM_MOUSEWHEEL:
    {
        if (s)
        {
            const int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            const bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if (ctrl)
            {
                const int nextAlpha = std::clamp(static_cast<int>(s->alpha) + (delta > 0 ? 18 : -18), 76, 255);
                s->alpha = static_cast<BYTE>(nextAlpha);
                SetLayeredWindowAttributes(hwnd, 0, s->alpha, LWA_ALPHA);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else
            {
                const float factor = (delta > 0) ? 1.12f : (1.0f / 1.12f);
                ResizePinAroundCenter(hwnd, s, s->scale * factor);
            }
        }
        return 0;
    }
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) { DestroyWindow(hwnd); return 0; }
        if (wParam == '0' && (GetKeyState(VK_CONTROL) & 0x8000)) { ResizePinAroundCenter(hwnd, s, 1.0f); return 0; }
        return 0;
    case WM_DESTROY:
    {
        g_pinWindows.erase(std::remove(g_pinWindows.begin(), g_pinWindows.end(), hwnd), g_pinWindows.end());
        delete s;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        SyncDynamicPillState();
        return 0;
    }
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// 2. Keep-Awake Timer Window
// ============================================================================

void SyncDynamicPillState()
{
    llp::render::DynamicPillState ps;
    const auto ck = GetAutoClickerStatus();
    ps.clickerActive = ck.active;
    ps.clickerLabel = ck.label;
    const auto ft = GetFocusTimerStatus();
    ps.timerActive = ft.active;
    ps.timerRemainingSec = ft.remainingSeconds;
    ps.timerTotalSec = g_focusTimerTotalSec;
    ps.timerTitle = ft.title;
    const auto aw = GetKeepAwakeStatus();
    ps.keepAwakeActive = aw.active;
    ps.keepAwakeLabel = aw.label;
    ps.pinnedImageCount = g_pinWindows.size();
    llp::render::DynamicPill::SyncStatus(ps);
}

LRESULT CALLBACK TimerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    if (msg == WM_TIMER && wParam == kAwakeTimerId)
    {
        if (g_keepAwakeActive && g_keepAwakeTimed)
        {
            if (std::chrono::steady_clock::now() >= g_keepAwakeEnd)
            {
                SetKeepAwake(false, 0);
            }
        }
        return 0;
    }
    if (msg == WM_TIMER && wParam == kFocusTickTimerId)
    {
        if (g_focusTimerActive)
        {
            const auto now = std::chrono::steady_clock::now();
            if (now >= g_focusTimerEnd)
            {
                const std::wstring finishedTitle = g_focusTimerTitle;
                StopFocusTimer();
                MessageBeep(MB_ICONASTERISK);
                std::thread([finishedTitle]() {
                    Sleep(220);
                    MessageBeep(MB_ICONASTERISK);
                    MessageBoxW(nullptr,
                        (finishedTitle + L" 已完成！").c_str(),
                        L"LightLaunchpad 专注倒计时",
                        MB_OK | MB_ICONINFORMATION | MB_TOPMOST | MB_SETFOREGROUND);
                }).detach();
            }
            else
            {
                SyncDynamicPillState();
            }
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void EnsureTimerWindow()
{
    if (g_timerHwnd && IsWindow(g_timerHwnd)) return;
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = TimerWndProc;
        wc.hInstance = hInst;
        wc.lpszClassName = kTimerClassName;
        RegisterClassExW(&wc);
        registered = true;
    }
    g_timerHwnd = CreateWindowExW(0, kTimerClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, hInst, nullptr);
}

// ============================================================================
// 3. Liquid Glass Screen Color Picker
// ============================================================================

struct ColorPickerState
{
    int vx = 0, vy = 0, vw = 0, vh = 0;
    HDC memDc = nullptr;
    HBITMAP dib = nullptr;
    HGDIOBJ oldBmp = nullptr;
    const uint32_t* pixels = nullptr; // top-down BGRA
    POINT cursorLocal{0, 0};
    COLORREF currentColor = RGB(0, 0, 0);
    std::function<void(const std::wstring&)> onPicked;

    ~ColorPickerState()
    {
        if (memDc)
        {
            if (oldBmp) SelectObject(memDc, oldBmp);
            DeleteDC(memDc);
        }
        if (dib) DeleteObject(dib);
    }
};

COLORREF SamplePickerColor(const ColorPickerState* s, int lx, int ly)
{
    if (!s || !s->pixels || s->vw <= 0 || s->vh <= 0) return RGB(0, 0, 0);
    const int x = std::clamp(lx, 0, s->vw - 1);
    const int y = std::clamp(ly, 0, s->vh - 1);
    const uint32_t bgra = s->pixels[static_cast<size_t>(y) * static_cast<size_t>(s->vw) + static_cast<size_t>(x)];
    const BYTE b = static_cast<BYTE>(bgra & 0xFF);
    const BYTE g = static_cast<BYTE>((bgra >> 8) & 0xFF);
    const BYTE r = static_cast<BYTE>((bgra >> 16) & 0xFF);
    return RGB(r, g, b);
}

std::wstring FormatHexColor(COLORREF c)
{
    wchar_t buf[16]{};
    std::swprintf(buf, 16, L"#%02X%02X%02X", GetRValue(c), GetGValue(c), GetBValue(c));
    return buf;
}

void PaintColorPicker(HWND hwnd, ColorPickerState* s)
{
    PAINTSTRUCT ps{};
    HDC hdc = BeginPaint(hwnd, &ps);
    if (!s || !s->memDc)
    {
        EndPaint(hwnd, &ps);
        return;
    }

    // Backbuffer for flicker-free lens rendering
    HDC backDc = CreateCompatibleDC(hdc);
    HBITMAP backBmp = CreateCompatibleBitmap(hdc, s->vw, s->vh);
    HGDIOBJ oldBack = SelectObject(backDc, backBmp);

    // 1. Frozen desktop background
    BitBlt(backDc, 0, 0, s->vw, s->vh, s->memDc, 0, 0, SRCCOPY);

    // 2. Circular Magnifier Lens (11x11 pixels @ 12px each = 132x132)
    constexpr int kGrid = 11;
    constexpr int kCell = 12;
    constexpr int kLensSize = kGrid * kCell; // 132
    constexpr int kRadius = kLensSize / 2;

    int lensX = s->cursorLocal.x + 28;
    int lensY = s->cursorLocal.y + 28;
    if (lensX + kLensSize + 16 > s->vw) lensX = s->cursorLocal.x - kLensSize - 28;
    if (lensY + kLensSize + 56 > s->vh) lensY = s->cursorLocal.y - kLensSize - 64;
    lensX = std::clamp(lensX, 8, std::max(8, s->vw - kLensSize - 8));
    lensY = std::clamp(lensY, 8, std::max(8, s->vh - kLensSize - 48));

    // Soft shadow ring
    {
        HBRUSH shadowBr = CreateSolidBrush(RGB(14, 18, 26));
        HPEN nullPen = static_cast<HPEN>(GetStockObject(NULL_PEN));
        HGDIOBJ ob = SelectObject(backDc, shadowBr);
        HGDIOBJ op = SelectObject(backDc, nullPen);
        Ellipse(backDc, lensX - 4, lensY - 2, lensX + kLensSize + 4, lensY + kLensSize + 6);
        SelectObject(backDc, ob);
        SelectObject(backDc, op);
        DeleteObject(shadowBr);
    }

    // Clip to circle and draw zoomed pixel cells
    HRGN clipRgn = CreateEllipticRgn(lensX, lensY, lensX + kLensSize, lensY + kLensSize);
    SelectClipRgn(backDc, clipRgn);
    const int half = kGrid / 2;
    for (int dy = -half; dy <= half; ++dy)
    {
        for (int dx = -half; dx <= half; ++dx)
        {
            const COLORREF px = SamplePickerColor(s, s->cursorLocal.x + dx, s->cursorLocal.y + dy);
            HBRUSH br = CreateSolidBrush(px);
            RECT cell{
                lensX + (dx + half) * kCell,
                lensY + (dy + half) * kCell,
                lensX + (dx + half + 1) * kCell,
                lensY + (dy + half + 1) * kCell
            };
            FillRect(backDc, &cell, br);
            DeleteObject(br);
        }
    }
    // Subtle pixel grid lines
    HPEN gridPen = CreatePen(PS_SOLID, 1, RGB(60, 66, 78));
    HGDIOBJ oldPen = SelectObject(backDc, gridPen);
    for (int i = 1; i < kGrid; ++i)
    {
        MoveToEx(backDc, lensX + i * kCell, lensY, nullptr);
        LineTo(backDc, lensX + i * kCell, lensY + kLensSize);
        MoveToEx(backDc, lensX, lensY + i * kCell, nullptr);
        LineTo(backDc, lensX + kLensSize, lensY + i * kCell);
    }
    SelectObject(backDc, oldPen);
    DeleteObject(gridPen);

    // Center target pixel highlight box (double contrast ring)
    {
        RECT centerRc{
            lensX + half * kCell,
            lensY + half * kCell,
            lensX + (half + 1) * kCell,
            lensY + (half + 1) * kCell
        };
        HBRUSH blackBr = CreateSolidBrush(RGB(15, 18, 24));
        HBRUSH whiteBr = CreateSolidBrush(RGB(255, 255, 255));
        FrameRect(backDc, &centerRc, blackBr);
        InflateRect(&centerRc, -1, -1);
        FrameRect(backDc, &centerRc, whiteBr);
        DeleteObject(blackBr);
        DeleteObject(whiteBr);
    }
    SelectClipRgn(backDc, nullptr);
    DeleteObject(clipRgn);

    // Outer Liquid Glass rim around lens
    {
        HPEN rimPen = CreatePen(PS_SOLID, 2, RGB(235, 244, 255));
        HGDIOBJ op = SelectObject(backDc, rimPen);
        HGDIOBJ ob = SelectObject(backDc, GetStockObject(NULL_BRUSH));
        Ellipse(backDc, lensX, lensY, lensX + kLensSize, lensY + kLensSize);
        SelectObject(backDc, ob);
        SelectObject(backDc, op);
        DeleteObject(rimPen);
    }

    // 3. Info Pill under Lens: swatch + #RRGGBB + RGB(...)
    const int pillW = 168;
    const int pillH = 34;
    const int pillX = std::clamp(lensX + kRadius - pillW / 2, 8, std::max(8, s->vw - pillW - 8));
    const int pillY = lensY + kLensSize + 8;
    {
        HBRUSH pillBg = CreateSolidBrush(RGB(18, 22, 30));
        HPEN pillPen = CreatePen(PS_SOLID, 1, RGB(95, 118, 152));
        HGDIOBJ ob = SelectObject(backDc, pillBg);
        HGDIOBJ op = SelectObject(backDc, pillPen);
        RoundRect(backDc, pillX, pillY, pillX + pillW, pillY + pillH, 16, 16);
        SelectObject(backDc, ob);
        SelectObject(backDc, op);
        DeleteObject(pillBg);
        DeleteObject(pillPen);

        // Live color swatch circle
        HBRUSH swBr = CreateSolidBrush(s->currentColor);
        HPEN swPen = CreatePen(PS_SOLID, 1, RGB(230, 236, 245));
        ob = SelectObject(backDc, swBr);
        op = SelectObject(backDc, swPen);
        Ellipse(backDc, pillX + 9, pillY + 8, pillX + 27, pillY + 26);
        SelectObject(backDc, ob);
        SelectObject(backDc, op);
        DeleteObject(swBr);
        DeleteObject(swPen);

        // Hex + RGB text
        HFONT font = CreateFontW(-13, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            FIXED_PITCH | FF_MODERN, L"Consolas");
        HGDIOBJ oldFont = SelectObject(backDc, font);
        SetBkMode(backDc, TRANSPARENT);
        SetTextColor(backDc, RGB(242, 246, 252));
        wchar_t text[48]{};
        std::swprintf(text, 48, L"#%02X%02X%02X  %u,%u,%u",
            GetRValue(s->currentColor), GetGValue(s->currentColor), GetBValue(s->currentColor),
            GetRValue(s->currentColor), GetGValue(s->currentColor), GetBValue(s->currentColor));
        RECT tr{pillX + 33, pillY + 2, pillX + pillW - 6, pillY + pillH - 2};
        DrawTextW(backDc, text, -1, &tr, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        SelectObject(backDc, oldFont);
        DeleteObject(font);
    }

    BitBlt(hdc, 0, 0, s->vw, s->vh, backDc, 0, 0, SRCCOPY);
    SelectObject(backDc, oldBack);
    DeleteObject(backBmp);
    DeleteDC(backDc);
    EndPaint(hwnd, &ps);
}

LRESULT CALLBACK PickerWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* s = reinterpret_cast<ColorPickerState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
        return TRUE;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, IDC_CROSS));
        return TRUE;
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEMOVE:
        if (s)
        {
            s->cursorLocal.x = GET_X_LPARAM(lParam);
            s->cursorLocal.y = GET_Y_LPARAM(lParam);
            s->currentColor = SamplePickerColor(s, s->cursorLocal.x, s->cursorLocal.y);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        return 0;
    case WM_PAINT:
        PaintColorPicker(hwnd, s);
        return 0;
    case WM_LBUTTONDOWN:
        if (s)
        {
            const std::wstring hex = FormatHexColor(s->currentColor);
            llp::hotwords::CopyTextToClipboard(hwnd, hex);
            auto cb = std::move(s->onPicked);
            DestroyWindow(hwnd);
            if (cb) cb(hex);
        }
        return 0;
    case WM_RBUTTONDOWN:
        DestroyWindow(hwnd);
        return 0;
    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE)
        {
            DestroyWindow(hwnd);
            return 0;
        }
        return 0;
    case WM_DESTROY:
        if (g_pickerHwnd == hwnd) g_pickerHwnd = nullptr;
        delete s;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// 4. Window Control Helpers
// ============================================================================

bool IsManageableExternalWindow(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd) || !IsWindowVisible(hwnd)) return false;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) return false;

    wchar_t cls[64]{};
    GetClassNameW(hwnd, cls, 64);
    const std::wstring clsName(cls);
    if (clsName == L"Progman" || clsName == L"WorkerW" || clsName == L"Shell_TrayWnd" || clsName == L"Shell_SecondaryTrayWnd")
    {
        return false;
    }
    return true;
}

} // namespace

bool PinImageFileToScreen(const std::wstring& imagePath, POINT anchorScreen)
{
    UINT w = 0, h = 0;
    std::vector<BYTE> pixels;
    if (!LoadImagePixelsWic(imagePath, w, h, pixels)) return false;

    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.style = CS_DBLCLKS;
        wc.lpfnWndProc = PinWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
        wc.lpszClassName = kPinClassName;
        RegisterClassExW(&wc);
        registered = true;
    }

    auto* state = new PinWindowState();
    state->imgW = w;
    state->imgH = h;
    state->pbgra = std::move(pixels);

    // Clamp initial display size to 70% of current monitor work area
    POINT pt = anchorScreen;
    if (pt.x < 0 && pt.y < 0) GetCursorPos(&pt);
    HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof(mi)};
    GetMonitorInfoW(mon, &mi);
    const int workW = mi.rcWork.right - mi.rcWork.left;
    const int workH = mi.rcWork.bottom - mi.rcWork.top;
    const float maxW = workW * 0.70f;
    const float maxH = workH * 0.70f;
    float initScale = 1.0f;
    if (static_cast<float>(w) > maxW || static_cast<float>(h) > maxH)
    {
        initScale = std::min(maxW / static_cast<float>(w), maxH / static_cast<float>(h));
    }
    state->scale = initScale;
    const int winW = std::max(64, static_cast<int>(std::round(w * initScale)));
    const int winH = std::max(64, static_cast<int>(std::round(h * initScale)));

    int posX = std::clamp(static_cast<int>(pt.x) - winW / 2, static_cast<int>(mi.rcWork.left) + 16, static_cast<int>(mi.rcWork.right) - winW - 16);
    int posY = std::clamp(static_cast<int>(pt.y) - winH / 2, static_cast<int>(mi.rcWork.top) + 16, static_cast<int>(mi.rcWork.bottom) - winH - 16);

    HWND hwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED,
        kPinClassName,
        L"LightLaunchpad Pin",
        WS_POPUP,
        posX, posY, winW, winH,
        nullptr, nullptr, hInst, state);
    if (!hwnd)
    {
        delete state;
        return false;
    }
    SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
    ApplyWindowRoundCorners(hwnd);
    g_pinWindows.push_back(hwnd);
    ShowWindow(hwnd, SW_SHOWNOACTIVATE);
    UpdateWindow(hwnd);
    SyncDynamicPillState();
    return true;
}

void CloseAllPinnedImages()
{
    const auto copy = g_pinWindows;
    for (HWND h : copy)
    {
        if (IsWindow(h)) DestroyWindow(h);
    }
    g_pinWindows.clear();
    SyncDynamicPillState();
}

size_t GetPinnedImageCount()
{
    return g_pinWindows.size();
}

bool SetKeepAwake(bool enabled, int durationMinutes)
{
    EnsureTimerWindow();
    if (enabled)
    {
        SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
        g_keepAwakeActive = true;
        if (durationMinutes > 0)
        {
            g_keepAwakeTimed = true;
            g_keepAwakeEnd = std::chrono::steady_clock::now() + std::chrono::minutes(durationMinutes);
            if (g_timerHwnd) SetTimer(g_timerHwnd, kAwakeTimerId, 15000, nullptr);
        }
        else
        {
            g_keepAwakeTimed = false;
            if (g_timerHwnd) KillTimer(g_timerHwnd, kAwakeTimerId);
        }
        SyncDynamicPillState();
        return true;
    }
    else
    {
        SetThreadExecutionState(ES_CONTINUOUS);
        g_keepAwakeActive = false;
        g_keepAwakeTimed = false;
        if (g_timerHwnd) KillTimer(g_timerHwnd, kAwakeTimerId);
        SyncDynamicPillState();
        return true;
    }
}

bool ToggleKeepAwake()
{
    return SetKeepAwake(!g_keepAwakeActive, 0);
}

KeepAwakeStatus GetKeepAwakeStatus()
{
    KeepAwakeStatus st;
    st.active = g_keepAwakeActive;
    if (!g_keepAwakeActive)
    {
        st.label = L"未开启";
        return st;
    }
    if (g_keepAwakeTimed)
    {
        const auto now = std::chrono::steady_clock::now();
        if (now >= g_keepAwakeEnd)
        {
            SetKeepAwake(false, 0);
            st.active = false;
            st.label = L"未开启";
            return st;
        }
        const auto remSec = std::chrono::duration_cast<std::chrono::seconds>(g_keepAwakeEnd - now).count();
        st.remainingMinutes = static_cast<int>((remSec + 59) / 60);
        st.label = L"已开启（剩余 " + std::to_wstring(st.remainingMinutes) + L" 分钟）";
    }
    else
    {
        st.remainingMinutes = 0;
        st.label = L"已开启（持续）";
    }
    return st;
}

bool ToggleWindowTopmost(HWND targetHwnd, bool& isTopmostNow)
{
    if (!IsManageableExternalWindow(targetHwnd)) return false;
    const LONG_PTR ex = GetWindowLongPtrW(targetHwnd, GWL_EXSTYLE);
    const bool currentlyTop = (ex & WS_EX_TOPMOST) != 0;
    const BOOL ok = SetWindowPos(
        targetHwnd,
        currentlyTop ? HWND_NOTOPMOST : HWND_TOPMOST,
        0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (!ok) return false;
    isTopmostNow = !currentlyTop;
    return true;
}

bool SnapWindow(HWND targetHwnd, WindowSnapMode mode)
{
    if (!IsManageableExternalWindow(targetHwnd)) return false;
    if (IsIconic(targetHwnd) || IsZoomed(targetHwnd))
    {
        ShowWindow(targetHwnd, SW_RESTORE);
    }

    HMONITOR curMon = MonitorFromWindow(targetHwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO curMi{sizeof(curMi)};
    if (!GetMonitorInfoW(curMon, &curMi)) return false;

    const RECT& wk = curMi.rcWork;
    const int wkW = wk.right - wk.left;
    const int wkH = wk.bottom - wk.top;

    if (mode == WindowSnapMode::LeftHalf)
    {
        return SetWindowPos(targetHwnd, nullptr, wk.left, wk.top, wkW / 2, wkH, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    }
    if (mode == WindowSnapMode::RightHalf)
    {
        return SetWindowPos(targetHwnd, nullptr, wk.left + wkW / 2, wk.top, wkW - wkW / 2, wkH, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    }
    if (mode == WindowSnapMode::Center)
    {
        RECT wr{};
        GetWindowRect(targetHwnd, &wr);
        int w = wr.right - wr.left;
        int h = wr.bottom - wr.top;
        if (w > static_cast<int>(wkW * 0.88) || h > static_cast<int>(wkH * 0.88))
        {
            w = static_cast<int>(wkW * 0.76);
            h = static_cast<int>(wkH * 0.80);
        }
        const int x = wk.left + (wkW - w) / 2;
        const int y = wk.top + (wkH - h) / 2;
        return SetWindowPos(targetHwnd, nullptr, x, y, w, h, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    }
    if (mode == WindowSnapMode::NextMonitor)
    {
        std::vector<HMONITOR> monitors;
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL {
            reinterpret_cast<std::vector<HMONITOR>*>(lp)->push_back(hm);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&monitors));
        if (monitors.size() < 2) return false;

        size_t idx = 0;
        for (size_t i = 0; i < monitors.size(); ++i)
        {
            if (monitors[i] == curMon) { idx = i; break; }
        }
        HMONITOR nextMon = monitors[(idx + 1) % monitors.size()];
        MONITORINFO nextMi{sizeof(nextMi)};
        if (!GetMonitorInfoW(nextMon, &nextMi)) return false;

        RECT wr{};
        GetWindowRect(targetHwnd, &wr);
        const int nw = std::min(static_cast<int>(wr.right - wr.left), static_cast<int>(nextMi.rcWork.right - nextMi.rcWork.left));
        const int nh = std::min(static_cast<int>(wr.bottom - wr.top), static_cast<int>(nextMi.rcWork.bottom - nextMi.rcWork.top));
        const int nx = nextMi.rcWork.left + ((nextMi.rcWork.right - nextMi.rcWork.left) - nw) / 2;
        const int ny = nextMi.rcWork.top + ((nextMi.rcWork.bottom - nextMi.rcWork.top) - nh) / 2;
        return SetWindowPos(targetHwnd, nullptr, nx, ny, nw, nh, SWP_NOZORDER | SWP_NOACTIVATE) != FALSE;
    }
    return false;
}

bool SetWindowOpacityPercent(HWND targetHwnd, int percent)
{
    if (!IsManageableExternalWindow(targetHwnd)) return false;
    percent = std::clamp(percent, 25, 100);
    LONG_PTR ex = GetWindowLongPtrW(targetHwnd, GWL_EXSTYLE);
    if (percent >= 100)
    {
        if ((ex & WS_EX_LAYERED) != 0)
        {
            SetLayeredWindowAttributes(targetHwnd, 0, 255, LWA_ALPHA);
            SetWindowLongPtrW(targetHwnd, GWL_EXSTYLE, ex & ~WS_EX_LAYERED);
        }
        return true;
    }
    if ((ex & WS_EX_LAYERED) == 0)
    {
        SetWindowLongPtrW(targetHwnd, GWL_EXSTYLE, ex | WS_EX_LAYERED);
    }
    const BYTE alpha = static_cast<BYTE>(std::round(percent * 255.0 / 100.0));
    return SetLayeredWindowAttributes(targetHwnd, 0, alpha, LWA_ALPHA) != FALSE;
}

void SetMonitorsBrightnessAsync(int percent)
{
    const int clamped = std::clamp(percent, 0, 100);
    std::thread([clamped]() {
        struct PhysicalMonitorW
        {
            HANDLE hPhysicalMonitor;
            WCHAR szPhysicalMonitorDescription[128];
        };
        using GetNumFn = BOOL(WINAPI*)(HMONITOR, LPDWORD);
        using GetPhysFn = BOOL(WINAPI*)(HMONITOR, DWORD, PhysicalMonitorW*);
        using GetBriFn = BOOL(WINAPI*)(HANDLE, LPDWORD, LPDWORD, LPDWORD);
        using SetBriFn = BOOL(WINAPI*)(HANDLE, DWORD);
        using DestroyFn = BOOL(WINAPI*)(DWORD, PhysicalMonitorW*);

        HMODULE mod = LoadLibraryW(L"dxva2.dll");
        if (!mod) return;
        auto fnNum = reinterpret_cast<GetNumFn>(GetProcAddress(mod, "GetNumberOfPhysicalMonitorsFromHMONITOR"));
        auto fnPhys = reinterpret_cast<GetPhysFn>(GetProcAddress(mod, "GetPhysicalMonitorsFromHMONITOR"));
        auto fnGet = reinterpret_cast<GetBriFn>(GetProcAddress(mod, "GetMonitorBrightness"));
        auto fnSet = reinterpret_cast<SetBriFn>(GetProcAddress(mod, "SetMonitorBrightness"));
        auto fnDestroy = reinterpret_cast<DestroyFn>(GetProcAddress(mod, "DestroyPhysicalMonitors"));
        if (!fnNum || !fnPhys || !fnGet || !fnSet || !fnDestroy)
        {
            FreeLibrary(mod);
            return;
        }

        std::vector<HMONITOR> monitors;
        EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL {
            reinterpret_cast<std::vector<HMONITOR>*>(lp)->push_back(hm);
            return TRUE;
        }, reinterpret_cast<LPARAM>(&monitors));

        for (HMONITOR hm : monitors)
        {
            DWORD count = 0;
            if (!fnNum(hm, &count) || count == 0) continue;
            std::vector<PhysicalMonitorW> phys(count);
            if (!fnPhys(hm, count, phys.data())) continue;
            for (DWORD i = 0; i < count; ++i)
            {
                DWORD minB = 0, curB = 0, maxB = 100;
                if (fnGet(phys[i].hPhysicalMonitor, &minB, &curB, &maxB) && maxB >= minB)
                {
                    const DWORD target = minB + static_cast<DWORD>(std::round((maxB - minB) * (clamped / 100.0)));
                    fnSet(phys[i].hPhysicalMonitor, target);
                }
            }
            fnDestroy(count, phys.data());
        }
        FreeLibrary(mod);
    }).detach();
}

bool StartScreenColorPicker(HWND ownerHwnd, std::function<void(const std::wstring& hex)> onPicked)
{
    if (g_pickerHwnd && IsWindow(g_pickerHwnd))
    {
        DestroyWindow(g_pickerHwnd);
    }

    const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int vw = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int vh = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (vw <= 0 || vh <= 0) return false;

    auto* state = new ColorPickerState();
    state->vx = vx;
    state->vy = vy;
    state->vw = vw;
    state->vh = vh;
    state->onPicked = std::move(onPicked);

    HDC screenDc = GetDC(nullptr);
    state->memDc = CreateCompatibleDC(screenDc);
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = vw;
    bmi.bmiHeader.biHeight = -vh; // top-down
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits = nullptr;
    state->dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!state->dib || !bits)
    {
        ReleaseDC(nullptr, screenDc);
        delete state;
        return false;
    }
    state->pixels = static_cast<const uint32_t*>(bits);
    state->oldBmp = SelectObject(state->memDc, state->dib);
    BitBlt(state->memDc, 0, 0, vw, vh, screenDc, vx, vy, SRCCOPY | CAPTUREBLT);
    ReleaseDC(nullptr, screenDc);

    POINT cur{};
    GetCursorPos(&cur);
    state->cursorLocal = {cur.x - vx, cur.y - vy};
    state->currentColor = SamplePickerColor(state, state->cursorLocal.x, state->cursorLocal.y);

    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{sizeof(wc)};
        wc.lpfnWndProc = PickerWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_CROSS);
        wc.lpszClassName = kPickerClassName;
        RegisterClassExW(&wc);
        registered = true;
    }

    g_pickerHwnd = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_TOOLWINDOW,
        kPickerClassName,
        L"LightLaunchpad Color Picker",
        WS_POPUP,
        vx, vy, vw, vh,
        ownerHwnd, nullptr, hInst, state);
    if (!g_pickerHwnd)
    {
        delete state;
        return false;
    }
    ShowWindow(g_pickerHwnd, SW_SHOW);
    SetForegroundWindow(g_pickerHwnd);
    SetFocus(g_pickerHwnd);
    return true;
}

bool ExecuteBuiltinQuickTool(
    const std::wstring& target,
    const std::wstring& arg,
    HWND hostHwnd,
    HWND targetWindow,
    std::wstring& statusOut)
{
    const std::wstring argLower = ToLowerWide(TrimWide(arg));

    if (target == L"keep_awake")
    {
        if (argLower == L"off" || argLower == L"0" || argLower == L"stop")
        {
            SetKeepAwake(false, 0);
            statusOut = L"已关闭防休眠模式";
            return true;
        }
        int minutes = 0;
        if (!argLower.empty())
        {
            try { minutes = std::stoi(argLower); } catch (...) { minutes = 0; }
        }
        if (argLower.empty() && g_keepAwakeActive)
        {
            SetKeepAwake(false, 0);
            statusOut = L"已关闭防休眠模式";
            return true;
        }
        SetKeepAwake(true, std::max(0, minutes));
        statusOut = (minutes > 0)
            ? (L"防休眠已开启（" + std::to_wstring(minutes) + L" 分钟后自动恢复）")
            : L"防休眠已开启（持续保持唤醒）";
        return true;
    }

    if (target == L"color_picker")
    {
        const bool ok = StartScreenColorPicker(hostHwnd);
        statusOut = ok ? L"屏幕取色器已启动（左键复制 #HEX，Esc 取消）" : L"启动屏幕取色器失败";
        return ok;
    }

    if (target == L"win_topmost")
    {
        bool isTop = false;
        if (ToggleWindowTopmost(targetWindow, isTop))
        {
            statusOut = isTop ? L"已置顶当前窗口" : L"已取消当前窗口置顶";
            return true;
        }
        statusOut = L"无可操作的外部窗口";
        return true;
    }

    if (target == L"win_left")
    {
        const bool ok = SnapWindow(targetWindow, WindowSnapMode::LeftHalf);
        statusOut = ok ? L"当前窗口已靠左半屏" : L"无可操作的外部窗口";
        return true;
    }

    if (target == L"win_right")
    {
        const bool ok = SnapWindow(targetWindow, WindowSnapMode::RightHalf);
        statusOut = ok ? L"当前窗口已靠右半屏" : L"无可操作的外部窗口";
        return true;
    }

    if (target == L"win_center")
    {
        const bool ok = SnapWindow(targetWindow, WindowSnapMode::Center);
        statusOut = ok ? L"当前窗口已居中" : L"无可操作的外部窗口";
        return true;
    }

    if (target == L"win_next")
    {
        const bool ok = SnapWindow(targetWindow, WindowSnapMode::NextMonitor);
        statusOut = ok ? L"当前窗口已移到下一块显示器" : L"未检测到多块显示器或无可操作窗口";
        return true;
    }

    if (target == L"win_alpha")
    {
        int pct = 82;
        if (!argLower.empty())
        {
            try { pct = std::stoi(argLower); } catch (...) { pct = 82; }
        }
        pct = std::clamp(pct, 25, 100);
        const bool ok = SetWindowOpacityPercent(targetWindow, pct);
        statusOut = ok ? (L"当前窗口不透明度已设为 " + std::to_wstring(pct) + L"%") : L"无可操作的外部窗口";
        return true;
    }

    if (target == L"monitor_bright")
    {
        int pct = 70;
        if (!argLower.empty())
        {
            try { pct = std::stoi(argLower); } catch (...) { pct = 70; }
        }
        pct = std::clamp(pct, 0, 100);
        SetMonitorsBrightnessAsync(pct);
        statusOut = L"正在设置外接显示器硬件亮度为 " + std::to_wstring(pct) + L"%";
        return true;
    }

    if (target == L"auto_clicker")
    {
        if (argLower == L"off" || argLower == L"0" || argLower == L"stop")
        {
            StopAutoClicker();
            statusOut = L"已停止鼠标连点器";
            return true;
        }
        if (argLower.empty())
        {
            const bool nowActive = ToggleAutoClicker();
            statusOut = nowActive
                ? (L"鼠标连点器已开启 (" + GetAutoClickerStatus().label + L")")
                : L"已停止鼠标连点器";
            return true;
        }
        int intervalMs = g_clickerIntervalMs.load();
        bool rightBtn = g_clickerRightButton.load();
        if (argLower.find(L"right") != std::wstring::npos || argLower.find(L"r") == 0) rightBtn = true;
        if (argLower.find(L"left") != std::wstring::npos) rightBtn = false;
        // Parse first positive integer as intervalMs
        size_t pos = 0;
        while (pos < argLower.size() && (argLower[pos] < L'0' || argLower[pos] > L'9')) ++pos;
        if (pos < argLower.size())
        {
            try { intervalMs = std::stoi(argLower.substr(pos)); } catch (...) {}
        }
        StartAutoClicker(intervalMs, rightBtn);
        statusOut = L"鼠标连点器已开启 (" + GetAutoClickerStatus().label + L")";
        return true;
    }

    if (target == L"focus_timer")
    {
        if (argLower == L"off" || argLower == L"0" || argLower == L"stop")
        {
            StopFocusTimer();
            statusOut = L"已取消专注倒计时";
            return true;
        }
        if (argLower.empty() && g_focusTimerActive)
        {
            StopFocusTimer();
            statusOut = L"已取消专注倒计时";
            return true;
        }
        int minutes = 25;
        std::wstring title = L"专注倒计时";
        const std::wstring trimmedArg = TrimWide(arg);
        if (!trimmedArg.empty())
        {
            const size_t sp = trimmedArg.find(L' ');
            const std::wstring firstTok = (sp == std::wstring::npos) ? trimmedArg : trimmedArg.substr(0, sp);
            try { minutes = std::stoi(firstTok); } catch (...) { minutes = 25; }
            if (sp != std::wstring::npos)
            {
                const std::wstring rest = TrimWide(trimmedArg.substr(sp + 1));
                if (!rest.empty()) title = rest;
            }
        }
        StartFocusTimer(minutes, title);
        statusOut = L"倒计时已开始：" + title + L" (" + std::to_wstring(std::clamp(minutes, 1, 240)) + L" 分钟)";
        return true;
    }

    if (target == L"media_mute")
    {
        SendMediaVirtualKey(VK_VOLUME_MUTE);
        statusOut = L"已切换系统静音";
        return true;
    }

    if (target == L"media_play")
    {
        SendMediaVirtualKey(VK_MEDIA_PLAY_PAUSE);
        statusOut = L"已切换媒体播放 / 暂停";
        return true;
    }

    if (target == L"media_next")
    {
        SendMediaVirtualKey(VK_MEDIA_NEXT_TRACK);
        statusOut = L"已切换下一曲";
        return true;
    }

    return false;
}

bool StartFocusTimer(int durationMinutes, const std::wstring& title)
{
    EnsureTimerWindow();
    const int clamped = std::clamp(durationMinutes, 1, 240);
    g_focusTimerActive = true;
    g_focusTimerTotalSec = clamped * 60;
    g_focusTimerTitle = title.empty() ? L"专注倒计时" : title;
    g_focusTimerEnd = std::chrono::steady_clock::now() + std::chrono::minutes(clamped);
    if (g_timerHwnd) SetTimer(g_timerHwnd, kFocusTickTimerId, 1000, nullptr);
    SyncDynamicPillState();
    return true;
}

void StopFocusTimer()
{
    g_focusTimerActive = false;
    if (g_timerHwnd) KillTimer(g_timerHwnd, kFocusTickTimerId);
    SyncDynamicPillState();
}

FocusTimerStatus GetFocusTimerStatus()
{
    FocusTimerStatus st;
    st.active = g_focusTimerActive;
    st.title = g_focusTimerTitle;
    if (!g_focusTimerActive)
    {
        st.label = L"未开启";
        return st;
    }
    const auto now = std::chrono::steady_clock::now();
    if (now >= g_focusTimerEnd)
    {
        st.remainingSeconds = 0;
        st.label = L"00:00";
        return st;
    }
    const auto remMs = std::chrono::duration_cast<std::chrono::milliseconds>(g_focusTimerEnd - now).count();
    st.remainingSeconds = static_cast<int>((remMs + 999) / 1000);
    wchar_t buf[32]{};
    std::swprintf(buf, 32, L"%02d:%02d", st.remainingSeconds / 60, st.remainingSeconds % 60);
    st.label = buf;
    return st;
}

void SendMediaVirtualKey(WORD vk)
{
    INPUT inputs[2]{};
    inputs[0].type = INPUT_KEYBOARD;
    inputs[0].ki.wVk = vk;
    inputs[1].type = INPUT_KEYBOARD;
    inputs[1].ki.wVk = vk;
    inputs[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, inputs, sizeof(INPUT));
}

bool StartAutoClicker(int intervalMs, bool rightButton)
{
    StopAutoClicker();
    const int clamped = std::clamp(intervalMs, 10, 5000);
    g_clickerIntervalMs.store(clamped);
    g_clickerRightButton.store(rightButton);
    g_clickerRunning.store(true);
    SyncDynamicPillState();

    std::lock_guard<std::mutex> lock(g_clickerMutex);
    g_clickerThread = std::thread([]() {
        while (g_clickerRunning.load(std::memory_order_relaxed))
        {
            const bool rb = g_clickerRightButton.load(std::memory_order_relaxed);
            INPUT inputs[2]{};
            inputs[0].type = INPUT_MOUSE;
            inputs[0].mi.dwFlags = rb ? MOUSEEVENTF_RIGHTDOWN : MOUSEEVENTF_LEFTDOWN;
            inputs[1].type = INPUT_MOUSE;
            inputs[1].mi.dwFlags = rb ? MOUSEEVENTF_RIGHTUP : MOUSEEVENTF_LEFTUP;
            SendInput(2, inputs, sizeof(INPUT));

            const int totalWait = g_clickerIntervalMs.load(std::memory_order_relaxed);
            int waited = 0;
            while (waited < totalWait && g_clickerRunning.load(std::memory_order_relaxed))
            {
                const int step = std::min(5, totalWait - waited);
                Sleep(static_cast<DWORD>(step));
                waited += step;
            }
        }
    });
    return true;
}

void StopAutoClicker()
{
    g_clickerRunning.store(false);
    {
        std::lock_guard<std::mutex> lock(g_clickerMutex);
        if (g_clickerThread.joinable()) g_clickerThread.join();
    }
    SyncDynamicPillState();
}

bool ToggleAutoClicker()
{
    if (g_clickerRunning.load())
    {
        StopAutoClicker();
        return false;
    }
    StartAutoClicker(g_clickerIntervalMs.load(), g_clickerRightButton.load());
    return true;
}

AutoClickerStatus GetAutoClickerStatus()
{
    AutoClickerStatus st;
    st.active = g_clickerRunning.load();
    st.intervalMs = g_clickerIntervalMs.load();
    st.rightButton = g_clickerRightButton.load();
    const int cps = std::max(1, static_cast<int>(std::round(1000.0 / std::max(10, st.intervalMs))));
    st.label = (st.rightButton ? L"右键 · " : L"左键 · ") + std::to_wstring(st.intervalMs) + L"ms (" + std::to_wstring(cps) + L" CPS)";
    return st;
}

void ShutdownQuickTools()
{
    StopAutoClicker();
    StopFocusTimer();
    g_keepAwakeActive = false;
    SetThreadExecutionState(ES_CONTINUOUS);
    CloseAllPinnedImages();
    llp::render::DynamicPill::Shutdown();
    if (g_pickerHwnd && IsWindow(g_pickerHwnd))
    {
        DestroyWindow(g_pickerHwnd);
        g_pickerHwnd = nullptr;
    }
    if (g_timerHwnd && IsWindow(g_timerHwnd))
    {
        DestroyWindow(g_timerHwnd);
        g_timerHwnd = nullptr;
    }
    if (g_badgeFormat) { g_badgeFormat->Release(); g_badgeFormat = nullptr; }
    if (g_dwriteFactory) { g_dwriteFactory->Release(); g_dwriteFactory = nullptr; }
    if (g_d2dFactory) { g_d2dFactory->Release(); g_d2dFactory = nullptr; }
}

} // namespace llp::quicktools
