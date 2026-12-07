#define wWinMain LLP_MaterialEvidenceBackgroundEntryForTest
#include "MaterialEvidenceBackground.cpp"
#undef wWinMain

#include <cstdio>

int main()
{
    const HWND foregroundBefore = GetForegroundWindow();
    WNDCLASSW windowClass = {};
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.lpszClassName = L"LightLaunchpadBackgroundActivationTest";
    if (!RegisterClassW(&windowClass)) return 2;
    // Intentionally omit NOACTIVATE here: the real procedure must also reject
    // WM_MOUSEACTIVATE, which active-window tracking can send despite that style.
    HWND window = CreateWindowExW(0, windowClass.lpszClassName, L"Hidden activation test",
        WS_POPUP, -32000, -32000, 192, 128, nullptr, nullptr, windowClass.hInstance, nullptr);
    if (!window) return 2;
    HDC memory = CreateCompatibleDC(nullptr);
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = 192;
    info.bmiHeader.biHeight = -128;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(memory, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (!memory || !bitmap || !bits)
    {
        if (bitmap) DeleteObject(bitmap);
        if (memory) DeleteDC(memory);
        DestroyWindow(window);
        return 2;
    }
    HGDIOBJ oldBitmap = SelectObject(memory, bitmap);
    for (int index = 0; index < static_cast<int>(Cases.size()); ++index)
        for (int variant = 0; variant < 4; ++variant)
        {
            g_caseIndex = index;
            g_phase = variant == 3 ? 0 : variant;
            g_capturePulse = variant == 3;
            PaintBackground(window, memory);
            GdiFlush();
            std::uint64_t digest = 1469598103934665603ull;
            const auto* bytes = static_cast<const std::uint8_t*>(bits);
            for (std::size_t pixel = 0; pixel < 192u * 128u * 4u; ++pixel)
            {
                digest ^= bytes[pixel];
                digest *= 1099511628211ull;
            }
            std::printf("PIXEL case=%d phase=%d pulse=%d bgraFnv=%016llx\n",
                index, g_phase, g_capturePulse ? 1 : 0, static_cast<unsigned long long>(digest));
        }
    bool rejected = true;
    for (UINT trigger : {WM_LBUTTONDOWN, WM_MOUSEMOVE})
    {
        const LRESULT response = SendMessageW(window, WM_MOUSEACTIVATE,
            reinterpret_cast<WPARAM>(window), MAKELPARAM(HTCLIENT, trigger));
        std::printf("METRIC BackgroundMouseActivate trigger=%u response=%lld expected=%d\n",
            trigger, static_cast<long long>(response), MA_NOACTIVATE);
        rejected = rejected && response == MA_NOACTIVATE;
    }
    const bool remainedPassive = !IsWindowVisible(window)
        && GetForegroundWindow() == foregroundBefore;
    std::printf("METRIC BackgroundActivationTest hidden=%d foregroundUnchanged=%d\n",
        !IsWindowVisible(window), GetForegroundWindow() == foregroundBefore);
    HWND peer = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
        windowClass.lpszClassName, L"Offscreen Z-order peer", WS_POPUP,
        -32000, -32000, 192, 128, nullptr, nullptr, windowClass.hInstance, nullptr);
    const auto above = [](HWND upper, HWND lower) {
        if (!upper || !lower) return false;
        HWND next = upper;
        for (int count = 0; next && count < 10000; ++count)
        {
            next = GetWindow(next, GW_HWNDNEXT);
            if (next == lower) return true;
        }
        return false;
    };
    const bool backgroundShown = ShowPassiveBackground(window);
    const bool peerShown = peer && SetWindowPos(peer, HWND_TOP, 0, 0, 0, 0,
        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    const bool peerInitiallyAbove = above(peer, window);
    const bool backgroundRaised = ShowPassiveBackground(window);
    const bool backgroundFinallyAbove = above(window, peer);
    const bool zOrderForegroundUnchanged = GetForegroundWindow() == foregroundBefore;
    const bool noTopmost = (GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0
        && (!peer || (GetWindowLongPtrW(peer, GWL_EXSTYLE) & WS_EX_TOPMOST) == 0);
    std::printf("METRIC BackgroundPassiveZOrder peerInitiallyAbove=%d backgroundFinallyAbove=%d foregroundUnchanged=%d noTopmost=%d\n",
        peerInitiallyAbove, backgroundFinallyAbove, zOrderForegroundUnchanged, noTopmost);
    const bool zOrderPassed = backgroundShown && peerShown && backgroundRaised
        && peerInitiallyAbove && backgroundFinallyAbove && zOrderForegroundUnchanged && noTopmost;
    if (peer) DestroyWindow(peer);
    SelectObject(memory, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
    DestroyWindow(window);
    UnregisterClassW(windowClass.lpszClassName, windowClass.hInstance);
    if (!rejected || !remainedPassive || !zOrderPassed)
    {
        std::puts("FAIL Background helper must reject mouse activation and raise its offscreen HWND without changing foreground.");
        return 1;
    }
    std::puts("PASS MaterialEvidenceBackground_RealHwndRejectsMouseActivation");
    std::puts("PASS MaterialEvidenceBackground_OffscreenZOrderWithoutActivation");
    return 0;
}
