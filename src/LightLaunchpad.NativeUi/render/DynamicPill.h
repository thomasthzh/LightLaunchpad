#pragma once

#include <windows.h>

#include <functional>
#include <string>

namespace llp::render
{

struct DynamicPillState
{
    bool clickerActive = false;
    std::wstring clickerLabel;

    bool timerActive = false;
    int timerRemainingSec = 0;
    int timerTotalSec = 1;
    std::wstring timerTitle;

    bool keepAwakeActive = false;
    std::wstring keepAwakeLabel;

    size_t pinnedImageCount = 0;
};

// Unified anti-aliased Direct2D Dynamic Pill (replaces all legacy GDI HUD strips).
// Always click-through (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE) during normal/clicker operation;
// automatically hides when fullscreen games/videos are detected (except clicker safety indicator).
class DynamicPill
{
public:
    // Must be called once on the main UI thread after the primary HWND is created.
    // All subsequent SyncStatus / ShowTransientPrompt / DismissPrompt calls are thread-safe
    // and automatically marshaled onto the UI thread.
    static void Initialize(HWND mainUiHwnd);

    static void SyncStatus(const DynamicPillState& state);

    // Displays a transient liquid-glass prompt inside the top pill (used by Phase 4 Vault Save Ask).
    // Automatically suppresses during fullscreen games/presentations via SHQueryUserNotificationState.
    static void ShowTransientPrompt(
        const std::wstring& message,
        const std::wstring& primaryActionLabel,
        std::function<void()> onPrimary,
        int durationMs = 6500);

    static void DismissPrompt();
    static void Shutdown();
};

} // namespace llp::render
