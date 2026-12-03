#include "InputStats.h"

#include <cmath>
#include <cstdio>

namespace
{
int g_failures = 0;
int g_passed = 0;

void Expect(bool condition, const char* msg)
{
    if (condition) { ++g_passed; }
    else
    {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        ++g_failures;
    }
}
}

int main()
{
    using namespace llp::stats;

    InputStatsStore store;
    const std::string today = InputStatsStore::CurrentLocalDate();
    store.RecordKeyDown('A', today, 14);
    store.RecordKeyDown('A', today, 14);
    store.RecordKeyDown(VK_SPACE, today, 15);
    store.RecordKeyDown(VK_BACK, today, 15);
    store.RecordMouseButton(0, today, 14);
    store.RecordMouseButton(1, today, 14);
    store.RecordMouseButton(2, today, 15);
    store.RecordWheelNotch(today, 120);
    store.RecordWheelNotch(today, -120);
    store.RecordWheelNotch(today, -120);
    store.RecordMouseDelta(300, 400, today); // 500 px
    store.RecordAppFocusSeconds("Code", 1200, today);
    store.RecordAppFocusSeconds("Chrome", 600, today);
    store.RecordShortcutCombo('C', true, false, false, today);
    store.RecordShortcutCombo('V', true, false, false, today);
    store.RecordShortcutCombo('Z', true, false, false, today);
    store.RecordShortcutCombo('S', true, false, false, today);
    store.RecordShortcutCombo(VK_TAB, false, true, false, today);

    const auto snap = store.GetSnapshot();
    Expect(snap.today.keystrokes == 4, "should aggregate 4 keystrokes");
    Expect(snap.today.keyCounts['A'] == 2, "key 'A' count should be 2");
    Expect(snap.today.hourlyKeystrokes[14] == 2 && snap.today.hourlyKeystrokes[15] == 2, "hourly keystrokes");
    Expect(snap.today.hourlyClicks[14] == 2 && snap.today.hourlyClicks[15] == 1, "hourly clicks");
    Expect(snap.today.TotalClicks() == 3, "should aggregate 3 total clicks");
    Expect(snap.today.wheelSteps == 3 && snap.today.wheelUpSteps == 1 && snap.today.wheelDownSteps == 2, "wheel up/down");
    Expect(snap.today.activeMinutes >= 1, "active minutes tracked");
    Expect(snap.today.peakKpm >= 4, "peak KPM tracked");
    Expect(snap.today.shortcutCount == 5 && snap.today.copyCount == 1 && snap.today.pasteCount == 1 &&
           snap.today.undoCount == 1 && snap.today.saveCount == 1 && snap.today.altTabCount == 1, "shortcut combos tracked");
    Expect(std::abs(snap.today.mouseDistancePx - 500.0) < 0.01, "mouse distance should be 500 px");

    // Disabled store must ignore input.
    store.SetEnabled(false);
    store.RecordKeyDown('Z', today, 16);
    Expect(store.GetSnapshot().today.keystrokes == 4, "disabled store should ignore keystrokes");

    // Persistence round-trip.
    wchar_t tempDir[MAX_PATH] = {};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring statsFile = std::wstring(tempDir) + L"llp_input_stats_test.json";
    DeleteFileW(statsFile.c_str());
    Expect(store.SaveToFile(statsFile, true), "SaveToFile should succeed");

    InputStatsStore reloaded;
    Expect(reloaded.LoadFromFile(statsFile), "LoadFromFile should succeed");
    const auto snap2 = reloaded.GetSnapshot();
    Expect(snap2.today.keystrokes == 4 && snap2.today.hourlyKeystrokes[14] == 2, "reloaded hourly & key counts match");
    Expect(snap2.today.wheelUpSteps == 1 && snap2.today.wheelDownSteps == 2, "reloaded wheel up/down match");
    Expect(snap2.today.shortcutCount == 5 && snap2.today.copyCount == 1 && snap2.today.altTabCount == 1, "reloaded shortcuts match");
    Expect(snap2.today.appFocusSeconds.count("Code") && snap2.today.appFocusSeconds.at("Code") == 1200, "reloaded appFocusSeconds match");
    DeleteFileW(statsFile.c_str());
    DeleteFileW((statsFile + L".bak").c_str());

    std::printf("InputStats tests: %d/%d passed\n", g_passed, g_passed + g_failures);
    return g_failures == 0 ? 0 : 1;
}
