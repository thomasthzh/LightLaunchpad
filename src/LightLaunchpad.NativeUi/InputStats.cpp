#include "InputStats.h"

#include "Persistence.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <vector>

#include <nlohmann/json.hpp>

namespace llp::stats
{
namespace
{
using Json = nlohmann::json;

std::atomic<int> g_transientSuppressDepth{ 0 };

constexpr std::size_t kMaxRetainedDays = 30;
constexpr USHORT kHidUsagePageGeneric = 0x01;
constexpr USHORT kHidUsageGenericMouse = 0x02;
constexpr USHORT kHidUsageGenericKeyboard = 0x06;

bool IsModifierVk(std::uint8_t vk)
{
    return vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
           vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
           vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_LWIN || vk == VK_RWIN;
}
}

InputStatsStore::InputStatsStore() = default;

std::string InputStatsStore::CurrentLocalDate()
{
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    char buf[16] = {};
    std::snprintf(buf, sizeof(buf), "%04u-%02u-%02u",
        static_cast<unsigned>(st.wYear),
        static_cast<unsigned>(st.wMonth),
        static_cast<unsigned>(st.wDay));
    return std::string(buf);
}

int InputStatsStore::CurrentLocalHour()
{
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    return std::clamp(static_cast<int>(st.wHour), 0, 23);
}

void InputStatsStore::SetEnabled(bool enabled)
{
    enabled_ = enabled;
    if (!enabled_) keyDownState_.fill(false);
}

bool InputStatsStore::SyncRawInputRegistration(HWND hwnd)
{
    if (!enabled_)
    {
        UnregisterRawInput();
        return true;
    }
    if (!hwnd || !IsWindow(hwnd)) return false;

    RAWINPUTDEVICE devices[2] = {};
    devices[0].usUsagePage = kHidUsagePageGeneric;
    devices[0].usUsage = kHidUsageGenericKeyboard;
    devices[0].dwFlags = RIDEV_INPUTSINK;
    devices[0].hwndTarget = hwnd;

    devices[1].usUsagePage = kHidUsagePageGeneric;
    devices[1].usUsage = kHidUsageGenericMouse;
    devices[1].dwFlags = RIDEV_INPUTSINK;
    devices[1].hwndTarget = hwnd;

    if (RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE)) != FALSE)
    {
        registered_ = true;
        return true;
    }
    return false;
}

void InputStatsStore::UnregisterRawInput()
{
    if (!registered_) return;
    RAWINPUTDEVICE devices[2] = {};
    devices[0].usUsagePage = kHidUsagePageGeneric;
    devices[0].usUsage = kHidUsageGenericKeyboard;
    devices[0].dwFlags = RIDEV_REMOVE;
    devices[0].hwndTarget = nullptr;

    devices[1].usUsagePage = kHidUsagePageGeneric;
    devices[1].usUsage = kHidUsageGenericMouse;
    devices[1].dwFlags = RIDEV_REMOVE;
    devices[1].hwndTarget = nullptr;

    RegisterRawInputDevices(devices, 2, sizeof(RAWINPUTDEVICE));
    registered_ = false;
    keyDownState_.fill(false);
}

DailyStats& InputStatsStore::EnsureDay(const std::string& date)
{
    for (auto& d : days_)
    {
        if (d.date == date) return d;
    }
    DailyStats created;
    created.date = date;
    days_.push_back(std::move(created));
    std::sort(days_.begin(), days_.end(), [](const DailyStats& a, const DailyStats& b) {
        return a.date < b.date;
    });
    TrimOldDays();
    for (auto& d : days_)
    {
        if (d.date == date) return d;
    }
    return days_.back();
}

void InputStatsStore::TrimOldDays()
{
    if (days_.size() > kMaxRetainedDays)
    {
        days_.erase(days_.begin(), days_.begin() + static_cast<std::ptrdiff_t>(days_.size() - kMaxRetainedDays));
    }
}

void InputStatsStore::TouchActiveMinute(DailyStats& day)
{
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    const int bucket = static_cast<int>(st.wHour) * 60 + static_cast<int>(st.wMinute);
    if (lastActiveMinuteBucket_ != bucket || lastActiveMinuteDate_ != day.date)
    {
        lastActiveMinuteBucket_ = bucket;
        lastActiveMinuteDate_ = day.date;
        day.activeMinutes += 1;
    }
}

void InputStatsStore::RecordKeyBurst(DailyStats& day)
{
    const ULONGLONG now = GetTickCount64();
    if (kpmWindowStartTick_ == 0 || now < kpmWindowStartTick_ || (now - kpmWindowStartTick_) >= 60000ULL)
    {
        kpmWindowStartTick_ = now;
        kpmWindowKeys_ = 1;
    }
    else
    {
        kpmWindowKeys_ += 1;
    }
    if (kpmWindowKeys_ > day.peakKpm)
    {
        day.peakKpm = kpmWindowKeys_;
    }
}

void SetTransientSuppress(bool suppress) noexcept
{
    if (suppress)
    {
        g_transientSuppressDepth.fetch_add(1, std::memory_order_acq_rel);
    }
    else
    {
        int prev = g_transientSuppressDepth.fetch_sub(1, std::memory_order_acq_rel);
        if (prev <= 0) g_transientSuppressDepth.store(0, std::memory_order_release);
    }
}

bool IsTransientSuppressed() noexcept
{
    return g_transientSuppressDepth.load(std::memory_order_acquire) > 0;
}

void InputStatsStore::RecordKeyDown(std::uint8_t vkey, const std::string& dateOverride, int hourOverride)
{
    if (!enabled_ || vkey == 0 || IsTransientSuppressed()) return;
    const std::string date = dateOverride.empty() ? CurrentLocalDate() : dateOverride;
    const int hour = (hourOverride >= 0 && hourOverride < 24) ? hourOverride : CurrentLocalHour();
    DailyStats& day = EnsureDay(date);
    day.keystrokes += 1;
    day.keyCounts[vkey] += 1;
    day.hourlyKeystrokes[static_cast<size_t>(hour)] += 1;
    if (!activeAppName_.empty())
    {
        day.appKeystrokes[activeAppName_] += 1;
    }
    TouchActiveMinute(day);
    RecordKeyBurst(day);
    dirty_ = true;
}

void InputStatsStore::RecordShortcutCombo(std::uint8_t vkey, bool ctrl, bool alt, bool win, const std::string& dateOverride)
{
    if (!enabled_ || vkey == 0 || IsModifierVk(vkey)) return;
    if (!ctrl && !alt && !win) return;
    const std::string date = dateOverride.empty() ? CurrentLocalDate() : dateOverride;
    DailyStats& day = EnsureDay(date);
    day.shortcutCount += 1;
    if (ctrl && !alt && !win)
    {
        if (vkey == 'C') day.copyCount += 1;
        else if (vkey == 'V') day.pasteCount += 1;
        else if (vkey == 'Z') day.undoCount += 1;
        else if (vkey == 'S') day.saveCount += 1;
    }
    else if (alt && !ctrl && !win && vkey == VK_TAB)
    {
        day.altTabCount += 1;
    }
    dirty_ = true;
}

void InputStatsStore::RecordMouseDelta(int dx, int dy, const std::string& dateOverride)
{
    if (!enabled_) return;
    if (dx == 0 && dy == 0) return;
    const double dist = std::hypot(static_cast<double>(dx), static_cast<double>(dy));
    if (!std::isfinite(dist) || dist <= 0.0 || dist > 20000.0) return;
    DailyStats& day = EnsureDay(dateOverride.empty() ? CurrentLocalDate() : dateOverride);
    day.mouseDistancePx += dist;
    TouchActiveMinute(day);
    dirty_ = true;
}

void InputStatsStore::RecordMouseButton(int buttonIndex, const std::string& dateOverride, int hourOverride)
{
    if (!enabled_) return;
    const int hour = (hourOverride >= 0 && hourOverride < 24) ? hourOverride : CurrentLocalHour();
    DailyStats& day = EnsureDay(dateOverride.empty() ? CurrentLocalDate() : dateOverride);
    if (buttonIndex == 0) day.leftClicks += 1;
    else if (buttonIndex == 1) day.rightClicks += 1;
    else if (buttonIndex == 2) day.middleClicks += 1;
    day.hourlyClicks[static_cast<size_t>(hour)] += 1;

    // Sample cursor screen position into compact 64x36 spatial click heatmap grid
    POINT pt{};
    if (GetCursorPos(&pt))
    {
        const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
        const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
        const int vw = std::max(1, GetSystemMetrics(SM_CXVIRTUALSCREEN));
        const int vh = std::max(1, GetSystemMetrics(SM_CYVIRTUALSCREEN));
        const int gx = std::clamp((static_cast<int>(pt.x) - vx) * DailyStats::kClickGridW / vw, 0, DailyStats::kClickGridW - 1);
        const int gy = std::clamp((static_cast<int>(pt.y) - vy) * DailyStats::kClickGridH / vh, 0, DailyStats::kClickGridH - 1);
        day.clickGrid[static_cast<size_t>(gy * DailyStats::kClickGridW + gx)] += 1;
    }
    TouchActiveMinute(day);
    dirty_ = true;
}

void InputStatsStore::RecordWheelNotch(const std::string& dateOverride, int delta)
{
    if (!enabled_) return;
    DailyStats& day = EnsureDay(dateOverride.empty() ? CurrentLocalDate() : dateOverride);
    day.wheelSteps += 1;
    if (delta >= 0) day.wheelUpSteps += 1;
    else day.wheelDownSteps += 1;
    TouchActiveMinute(day);
    dirty_ = true;
}

void InputStatsStore::RecordAppFocusSeconds(const std::string& appName, std::uint64_t seconds, const std::string& dateOverride)
{
    if (!enabled_ || appName.empty() || seconds == 0) return;
    DailyStats& day = EnsureDay(dateOverride.empty() ? CurrentLocalDate() : dateOverride);
    day.appFocusSeconds[appName] += seconds;
    dirty_ = true;
}

void InputStatsStore::FlushActiveAppFocus()
{
    const ULONGLONG now = GetTickCount64();
    if (enabled_ && !activeAppName_.empty() && activeAppStartTick_ > 0 && now > activeAppStartTick_)
    {
        const std::uint64_t elapsedSec = std::min<std::uint64_t>((now - activeAppStartTick_) / 1000ULL, 1800ULL);
        if (elapsedSec > 0)
        {
            RecordAppFocusSeconds(activeAppName_, elapsedSec);
        }
    }
    activeAppStartTick_ = now;
}

void InputStatsStore::OnForegroundWindowChanged(HWND fgHwnd)
{
    FlushActiveAppFocus();
    activeAppName_.clear();
    if (!enabled_ || !fgHwnd) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(fgHwnd, &pid);
    if (pid == 0) return;
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return;
    wchar_t path[MAX_PATH]{};
    DWORD len = MAX_PATH;
    if (QueryFullProcessImageNameW(proc, 0, path, &len))
    {
        std::wstring full(path, len);
        const size_t slash = full.find_last_of(L"\\/");
        std::wstring base = (slash == std::wstring::npos) ? full : full.substr(slash + 1);
        if (base.size() > 4)
        {
            const std::wstring ext = base.substr(base.size() - 4);
            if (_wcsicmp(ext.c_str(), L".exe") == 0) base.resize(base.size() - 4);
        }
        activeAppName_ = llp::persistence::WideToUtf8(base);
    }
    CloseHandle(proc);
    activeAppStartTick_ = GetTickCount64();
}

void InputStatsStore::ProcessRawInput(HRAWINPUT rawInputHandle)
{
    if (!enabled_ || !rawInputHandle || IsTransientSuppressed()) return;
    UINT size = 0;
    if (GetRawInputData(rawInputHandle, RID_INPUT, nullptr, &size, sizeof(RAWINPUTHEADER)) != 0 || size == 0 || size > 4096)
    {
        return;
    }
    std::vector<BYTE> buffer(size);
    if (GetRawInputData(rawInputHandle, RID_INPUT, buffer.data(), &size, sizeof(RAWINPUTHEADER)) != size)
    {
        return;
    }
    const auto* raw = reinterpret_cast<const RAWINPUT*>(buffer.data());
    if (raw->header.dwType == RIM_TYPEKEYBOARD)
    {
        const RAWKEYBOARD& kb = raw->data.keyboard;
        const UINT vk = kb.VKey;
        if (vk == 0 || vk >= 256) return;
        const bool isBreak = (kb.Flags & RI_KEY_BREAK) != 0;
        if (isBreak)
        {
            keyDownState_[vk] = false;
        }
        else if (!keyDownState_[vk])
        {
            keyDownState_[vk] = true;
            const auto vk8 = static_cast<std::uint8_t>(vk);
            RecordKeyDown(vk8);
            const bool ctrl = keyDownState_[VK_CONTROL] || keyDownState_[VK_LCONTROL] || keyDownState_[VK_RCONTROL];
            const bool alt = keyDownState_[VK_MENU] || keyDownState_[VK_LMENU] || keyDownState_[VK_RMENU];
            const bool win = keyDownState_[VK_LWIN] || keyDownState_[VK_RWIN];
            if ((ctrl || alt || win) && !IsModifierVk(vk8))
            {
                RecordShortcutCombo(vk8, ctrl, alt, win);
            }
        }
    }
    else if (raw->header.dwType == RIM_TYPEMOUSE)
    {
        const RAWMOUSE& ms = raw->data.mouse;
        if ((ms.usFlags & MOUSE_MOVE_ABSOLUTE) == 0)
        {
            if (ms.lLastX != 0 || ms.lLastY != 0)
            {
                RecordMouseDelta(static_cast<int>(ms.lLastX), static_cast<int>(ms.lLastY));
            }
        }
        const USHORT bf = ms.usButtonFlags;
        if (bf & RI_MOUSE_LEFT_BUTTON_DOWN) RecordMouseButton(0);
        if (bf & RI_MOUSE_RIGHT_BUTTON_DOWN) RecordMouseButton(1);
        if (bf & RI_MOUSE_MIDDLE_BUTTON_DOWN) RecordMouseButton(2);
        if (bf & RI_MOUSE_WHEEL)
        {
            const SHORT wheelDelta = static_cast<SHORT>(ms.usButtonData);
            if (wheelDelta != 0) RecordWheelNotch({}, static_cast<int>(wheelDelta));
        }
    }
}

void InputStatsStore::ClearAll()
{
    days_.clear();
    lastActiveMinuteBucket_ = -1;
    lastActiveMinuteDate_.clear();
    kpmWindowStartTick_ = 0;
    kpmWindowKeys_ = 0;
    dirty_ = true;
}

Snapshot InputStatsStore::GetSnapshot() const
{
    Snapshot snap;
    const std::string todayStr = CurrentLocalDate();
    snap.today.date = todayStr;
    snap.recentDays = days_;
    bool foundToday = false;
    for (const auto& d : days_)
    {
        if (d.date == todayStr)
        {
            snap.today = d;
            foundToday = true;
            break;
        }
    }
    if (!foundToday)
    {
        snap.recentDays.push_back(snap.today);
        if (snap.recentDays.size() > kMaxRetainedDays)
        {
            snap.recentDays.erase(snap.recentDays.begin());
        }
    }
    return snap;
}

bool InputStatsStore::LoadFromFile(const std::wstring& path)
{
    const auto loaded = llp::persistence::LoadJsonWithRecovery(path);
    if (!loaded.found) return false;
    try
    {
        const Json& doc = loaded.document;
        if (!doc.is_object() || !doc.contains("Days") || !doc["Days"].is_array()) return false;
        days_.clear();
        for (const auto& entry : doc["Days"])
        {
            if (!entry.is_object() || !entry.contains("Date") || !entry["Date"].is_string()) continue;
            DailyStats day;
            day.date = entry["Date"].get<std::string>();
            if (day.date.size() != 10) continue;
            day.keystrokes = entry.value("Keystrokes", std::uint64_t{0});
            day.leftClicks = entry.value("LeftClicks", std::uint64_t{0});
            day.rightClicks = entry.value("RightClicks", std::uint64_t{0});
            day.middleClicks = entry.value("MiddleClicks", std::uint64_t{0});
            day.wheelSteps = entry.value("WheelSteps", std::uint64_t{0});
            day.wheelUpSteps = entry.value("WheelUpSteps", std::uint64_t{0});
            day.wheelDownSteps = entry.value("WheelDownSteps", std::uint64_t{0});
            day.mouseDistancePx = entry.value("MouseDistancePx", 0.0);
            if (!std::isfinite(day.mouseDistancePx) || day.mouseDistancePx < 0.0) day.mouseDistancePx = 0.0;

            day.activeMinutes = entry.value("ActiveMinutes", std::uint64_t{0});
            day.peakKpm = entry.value("PeakKpm", std::uint64_t{0});
            day.shortcutCount = entry.value("ShortcutCount", std::uint64_t{0});
            day.copyCount = entry.value("CopyCount", std::uint64_t{0});
            day.pasteCount = entry.value("PasteCount", std::uint64_t{0});
            day.undoCount = entry.value("UndoCount", std::uint64_t{0});
            day.saveCount = entry.value("SaveCount", std::uint64_t{0});
            day.altTabCount = entry.value("AltTabCount", std::uint64_t{0});

            if (entry.contains("HourlyKeystrokes") && entry["HourlyKeystrokes"].is_array())
            {
                const auto& arr = entry["HourlyKeystrokes"];
                for (size_t h = 0; h < std::min<size_t>(24, arr.size()); ++h)
                {
                    if (arr[h].is_number_unsigned() || arr[h].is_number_integer())
                    {
                        const auto v = arr[h].get<std::int64_t>();
                        if (v > 0) day.hourlyKeystrokes[h] = static_cast<std::uint64_t>(v);
                    }
                }
            }
            if (entry.contains("HourlyClicks") && entry["HourlyClicks"].is_array())
            {
                const auto& arr = entry["HourlyClicks"];
                for (size_t h = 0; h < std::min<size_t>(24, arr.size()); ++h)
                {
                    if (arr[h].is_number_unsigned() || arr[h].is_number_integer())
                    {
                        const auto v = arr[h].get<std::int64_t>();
                        if (v > 0) day.hourlyClicks[h] = static_cast<std::uint64_t>(v);
                    }
                }
            }
            if (entry.contains("KeyCounts") && entry["KeyCounts"].is_object())
            {
                for (auto it = entry["KeyCounts"].begin(); it != entry["KeyCounts"].end(); ++it)
                {
                    if (!it.value().is_number_unsigned() && !it.value().is_number_integer()) continue;
                    const int vk = std::atoi(it.key().c_str());
                    if (vk > 0 && vk < 256)
                    {
                        const auto val = it.value().get<std::int64_t>();
                        if (val > 0) day.keyCounts[static_cast<std::size_t>(vk)] = static_cast<std::uint64_t>(val);
                    }
                }
            }
            if (entry.contains("AppFocusSeconds") && entry["AppFocusSeconds"].is_object())
            {
                for (auto it = entry["AppFocusSeconds"].begin(); it != entry["AppFocusSeconds"].end(); ++it)
                {
                    if (!it.value().is_number_unsigned() && !it.value().is_number_integer()) continue;
                    const auto secs = it.value().get<std::int64_t>();
                    if (secs > 0 && !it.key().empty()) day.appFocusSeconds[it.key()] = static_cast<std::uint64_t>(secs);
                }
            }
            if (entry.contains("AppKeystrokes") && entry["AppKeystrokes"].is_object())
            {
                for (auto it = entry["AppKeystrokes"].begin(); it != entry["AppKeystrokes"].end(); ++it)
                {
                    if (!it.value().is_number_unsigned() && !it.value().is_number_integer()) continue;
                    const auto ks = it.value().get<std::int64_t>();
                    if (ks > 0 && !it.key().empty()) day.appKeystrokes[it.key()] = static_cast<std::uint64_t>(ks);
                }
            }
            if (entry.contains("ClickGrid") && entry["ClickGrid"].is_object())
            {
                for (auto it = entry["ClickGrid"].begin(); it != entry["ClickGrid"].end(); ++it)
                {
                    if (!it.value().is_number_unsigned() && !it.value().is_number_integer()) continue;
                    const int idx = std::atoi(it.key().c_str());
                    const auto val = it.value().get<std::int64_t>();
                    if (idx >= 0 && idx < DailyStats::kClickGridW * DailyStats::kClickGridH && val > 0)
                    {
                        day.clickGrid[static_cast<size_t>(idx)] = static_cast<std::uint32_t>(val);
                    }
                }
            }
            days_.push_back(std::move(day));
        }
        std::sort(days_.begin(), days_.end(), [](const DailyStats& a, const DailyStats& b) {
            return a.date < b.date;
        });
        TrimOldDays();
        dirty_ = false;
        return true;
    }
    catch (...)
    {
        return false;
    }
}

bool InputStatsStore::SaveToFile(const std::wstring& path, bool force)
{
    FlushActiveAppFocus();
    if (!dirty_ && !force) return true;
    Json daysJson = Json::array();
    for (const auto& d : days_)
    {
        Json kc = Json::object();
        for (std::size_t vk = 1; vk < 256; ++vk)
        {
            if (d.keyCounts[vk] > 0) kc[std::to_string(vk)] = d.keyCounts[vk];
        }
        Json af = Json::object();
        for (const auto& kv : d.appFocusSeconds)
        {
            if (kv.second > 0) af[kv.first] = kv.second;
        }
        Json ak = Json::object();
        for (const auto& kv : d.appKeystrokes)
        {
            if (kv.second > 0) ak[kv.first] = kv.second;
        }
        Json hk = Json::array();
        Json hc = Json::array();
        for (size_t h = 0; h < 24; ++h)
        {
            hk.push_back(d.hourlyKeystrokes[h]);
            hc.push_back(d.hourlyClicks[h]);
        }
        Json cg = Json::object();
        for (size_t gi = 0; gi < d.clickGrid.size(); ++gi)
        {
            if (d.clickGrid[gi] > 0) cg[std::to_string(gi)] = d.clickGrid[gi];
        }
        daysJson.push_back({
            { "Date", d.date },
            { "Keystrokes", d.keystrokes },
            { "LeftClicks", d.leftClicks },
            { "RightClicks", d.rightClicks },
            { "MiddleClicks", d.middleClicks },
            { "WheelSteps", d.wheelSteps },
            { "WheelUpSteps", d.wheelUpSteps },
            { "WheelDownSteps", d.wheelDownSteps },
            { "MouseDistancePx", d.mouseDistancePx },
            { "ActiveMinutes", d.activeMinutes },
            { "PeakKpm", d.peakKpm },
            { "ShortcutCount", d.shortcutCount },
            { "CopyCount", d.copyCount },
            { "PasteCount", d.pasteCount },
            { "UndoCount", d.undoCount },
            { "SaveCount", d.saveCount },
            { "AltTabCount", d.altTabCount },
            { "HourlyKeystrokes", std::move(hk) },
            { "HourlyClicks", std::move(hc) },
            { "KeyCounts", std::move(kc) },
            { "AppFocusSeconds", std::move(af) },
            { "AppKeystrokes", std::move(ak) },
            { "ClickGrid", std::move(cg) }
        });
    }
    Json doc = {
        { "SchemaVersion", 2 },
        { "Days", std::move(daysJson) }
    };
    std::wstring error;
    const bool ok = llp::persistence::WriteJsonAtomicWithBackup(path, doc, error);
    if (ok) dirty_ = false;
    return ok;
}
}
