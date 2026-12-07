#pragma once

#include <windows.h>

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace llp::stats
{

// Privacy interlock: suppresses RawInput keystroke/mouse aggregation during sensitive Auto-Type operations.
void SetTransientSuppress(bool suppress) noexcept;
bool IsTransientSuppressed() noexcept;

struct DailyStats
{
    std::string date; // YYYY-MM-DD (local time)
    std::uint64_t keystrokes = 0;
    std::uint64_t leftClicks = 0;
    std::uint64_t rightClicks = 0;
    std::uint64_t middleClicks = 0;
    std::uint64_t wheelSteps = 0;
    std::uint64_t wheelUpSteps = 0;
    std::uint64_t wheelDownSteps = 0;
    double mouseDistancePx = 0.0;

    // Rich rhythm, shortcut & circadian dimensions (100% local aggregate, never logs text/sequences)
    std::uint64_t activeMinutes = 0;
    std::uint64_t peakKpm = 0;
    std::uint64_t shortcutCount = 0;
    std::uint64_t copyCount = 0;       // Ctrl+C
    std::uint64_t pasteCount = 0;      // Ctrl+V
    std::uint64_t undoCount = 0;       // Ctrl+Z
    std::uint64_t saveCount = 0;       // Ctrl+S
    std::uint64_t altTabCount = 0;     // Alt+Tab

    std::array<std::uint64_t, 24> hourlyKeystrokes{};
    std::array<std::uint64_t, 24> hourlyClicks{};
    std::array<std::uint64_t, 256> keyCounts{};
    static constexpr int kClickGridW = 64;
    static constexpr int kClickGridH = 36;
    std::array<std::uint32_t, kClickGridW * kClickGridH> clickGrid{};
    std::unordered_map<std::string, std::uint64_t> appFocusSeconds;
    std::unordered_map<std::string, std::uint64_t> appKeystrokes;

    std::uint64_t TotalClicks() const noexcept
    {
        return leftClicks + rightClicks + middleClicks;
    }

    // Approximate physical meters assuming ~96 DPI / 3780 px per meter baseline.
    double MouseDistanceMeters() const noexcept
    {
        return mouseDistancePx / 3780.0;
    }
};

struct Snapshot
{
    DailyStats today;
    std::vector<DailyStats> recentDays; // Up to 30 days, chronological oldest -> newest (including today)
};

// Privacy-first local aggregate input statistics.
// Never records text content, key sequences, window titles, or timestamps of individual keystrokes.
class InputStatsStore
{
public:
    InputStatsStore();

    void SetEnabled(bool enabled);
    bool IsEnabled() const noexcept { return enabled_; }

    // Registers or unregisters Win32 Raw Input (RIDEV_INPUTSINK) on the given message window.
    bool SyncRawInputRegistration(HWND hwnd);
    void UnregisterRawInput();

    // Processes a WM_INPUT message when enabled.
    void ProcessRawInput(HRAWINPUT rawInputHandle);

    // Direct recording helpers (also used by unit tests).
    void RecordKeyDown(std::uint8_t vkey, const std::string& dateOverride = {}, int hourOverride = -1);
    void RecordMouseDelta(int dx, int dy, const std::string& dateOverride = {});
    void RecordMouseButton(int buttonIndex, const std::string& dateOverride = {}, int hourOverride = -1); // 0=left, 1=right, 2=middle
    void RecordWheelNotch(const std::string& dateOverride = {}, int delta = 120);
    void RecordAppFocusSeconds(const std::string& appName, std::uint64_t seconds, const std::string& dateOverride = {});
    void RecordShortcutCombo(std::uint8_t vkey, bool ctrl, bool alt, bool win, const std::string& dateOverride = {});

    // Zero-polling foreground app focus tracker (process basename only, never window titles).
    void OnForegroundWindowChanged(HWND fgHwnd);
    void FlushActiveAppFocus();

    bool LoadFromFile(const std::wstring& path);
    bool SaveToFile(const std::wstring& path, bool force = false);
    void ClearAll();

    bool IsDirty() const noexcept { return dirty_; }
    Snapshot GetSnapshot() const;

    static std::string CurrentLocalDate();
    static int CurrentLocalHour();

private:
    DailyStats& EnsureDay(const std::string& date);
    void TouchActiveMinute(DailyStats& day);
    void RecordKeyBurst(DailyStats& day);
    void TrimOldDays();

    bool enabled_ = true;
    bool registered_ = false;
    bool dirty_ = false;
    std::array<bool, 256> keyDownState_{};
    std::vector<DailyStats> days_;
    std::string activeAppName_;
    ULONGLONG activeAppStartTick_ = 0;

    // Rolling 1-minute activity & KPM burst counters (in-memory only)
    int lastActiveMinuteBucket_ = -1;
    std::string lastActiveMinuteDate_;
    ULONGLONG kpmWindowStartTick_ = 0;
    std::uint64_t kpmWindowKeys_ = 0;
};
}
