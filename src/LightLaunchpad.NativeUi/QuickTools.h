#pragma once

#include <windows.h>

#include <functional>
#include <string>

namespace llp::quicktools
{

enum class WindowSnapMode
{
    LeftHalf,
    RightHalf,
    Center,
    NextMonitor
};

struct KeepAwakeStatus
{
    bool active = false;
    int remainingMinutes = 0; // 0 means indefinite while active
    std::wstring label;
};

struct AutoClickerStatus
{
    bool active = false;
    int intervalMs = 100;
    bool rightButton = false;
    std::wstring label;
};

struct FocusTimerStatus
{
    bool active = false;
    int remainingSeconds = 0;
    std::wstring title;
    std::wstring label;
};

// Pin an image file (PNG/JPG/BMP) onto the desktop as a frameless topmost floating window.
// Supports drag to move, mouse wheel to zoom, Ctrl+wheel to adjust opacity, double-click/Esc to close.
bool PinImageFileToScreen(const std::wstring& imagePath, POINT anchorScreen = {-1, -1});
void CloseAllPinnedImages();
size_t GetPinnedImageCount();

// Caffeine / Keep-Awake mode via SetThreadExecutionState.
// durationMinutes <= 0 means keep awake indefinitely until manually disabled.
bool SetKeepAwake(bool enabled, int durationMinutes = 0);
bool ToggleKeepAwake();
KeepAwakeStatus GetKeepAwakeStatus();

// Fast window management for the previously active external window.
bool ToggleWindowTopmost(HWND targetHwnd, bool& isTopmostNow);
bool SnapWindow(HWND targetHwnd, WindowSnapMode mode);
bool SetWindowOpacityPercent(HWND targetHwnd, int percent);

// Hardware DDC/CI brightness control for all compatible monitors (0..100), executed asynchronously.
void SetMonitorsBrightnessAsync(int percent);

// Interactive Liquid Glass screen color picker with live 11x11 magnifier.
// Copies #RRGGBB to clipboard on left-click and invokes optional callback.
bool StartScreenColorPicker(HWND ownerHwnd, std::function<void(const std::wstring& hex)> onPicked = nullptr);

// High-precision native Auto-Clicker (default hotkey Ctrl+Alt+D).
// intervalMs clamped to [10, 5000]; shows a click-through HUD pill while active.
bool StartAutoClicker(int intervalMs = 100, bool rightButton = false);
void StopAutoClicker();
bool ToggleAutoClicker();
AutoClickerStatus GetAutoClickerStatus();

// Focus countdown timer with top-right click-through HUD pill & completion chime.
bool StartFocusTimer(int durationMinutes, const std::wstring& title = L"专注倒计时");
void StopFocusTimer();
FocusTimerStatus GetFocusTimerStatus();

// Global system media / volume key injection (zero external dependencies).
void SendMediaVirtualKey(WORD vk);

// Unified builtin command executor registered into llp::hotwords::SetQuickToolExecutor.
bool ExecuteBuiltinQuickTool(
    const std::wstring& target,
    const std::wstring& arg,
    HWND hostHwnd,
    HWND targetWindow,
    std::wstring& statusOut);

// Clean up keep-awake state, pinned image windows, and helper windows on app exit.
void ShutdownQuickTools();

} // namespace llp::quicktools
