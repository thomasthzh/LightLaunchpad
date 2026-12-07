#include <windows.h>

#include <iostream>
#include <string>

#include "Hotwords.h"

namespace
{
int g_passed = 0;
int g_failed = 0;

void Check(bool cond, const char* name)
{
    if (cond) { ++g_passed; }
    else { ++g_failed; std::cerr << "FAIL: " << name << "\n"; }
}
}

int main()
{
    using namespace llp::hotwords;
    HotwordStore store;

    // 1. Zero-conflict: partial word "sl" must NOT trigger "sleep" without prefix
    Check(store.MatchQuery(L"sl", true).empty(), "no-prefix partial does not conflict with apps");

    // 2. Zero-conflict: single-char "g" without arg must NOT hijack app search
    Check(store.MatchQuery(L"g", true).empty(), "single-char web hotword without arg does not hijack");

    // 3. Exact match without prefix triggers "sleep" and "recycle"
    auto mSleep = store.MatchQuery(L"sleep", true);
    Check(mSleep.size() == 1 && mSleep[0].entry.trigger == L"sleep" && !mSleep[0].explicitPrefix, "exact no-prefix sleep");
    auto mRecycle = store.MatchQuery(L"RECYCLE", true);
    Check(mRecycle.size() == 1 && mRecycle[0].entry.trigger == L"recycle", "exact case-insensitive recycle");

    // 4. Explicit '>' prefix allows partial matching and listing
    auto mPref = store.MatchQuery(L">sl", false);
    Check(mPref.size() == 1 && mPref[0].entry.trigger == L"sleep" && mPref[0].explicitPrefix, "explicit >sl matches sleep even when no-prefix disabled");

    // 5. Parameterized hotword with argument ("gh lightlaunchpad" and ">g c++")
    auto mGh = store.MatchQuery(L"gh lightlaunchpad", true);
    Check(mGh.size() == 1 && mGh[0].entry.trigger == L"gh" && mGh[0].argument == L"lightlaunchpad", "parameterized gh query");

    // 6. Inline calculator tests
    auto c1 = EvaluateInlineCalculator(L"128*36");
    Check(c1.valid && c1.copyValue == L"4608" && c1.displayValue == L"4,608", "calc 128*36");
    auto c2 = EvaluateInlineCalculator(L"(1920-740)/2");
    Check(c2.valid && c2.copyValue == L"590", "calc parentheses");
    auto c3 = EvaluateInlineCalculator(L"0xff");
    Check(c3.valid && c3.copyValue == L"255", "calc hex 0xff");
    auto cBin = EvaluateInlineCalculator(L"0b101010");
    Check(cBin.valid && cBin.copyValue == L"42", "calc binary 0b101010");
    auto cUnit1 = EvaluateInlineCalculator(L"2048 mb to gb");
    Check(cUnit1.valid && cUnit1.copyValue == L"2", "unit 2048 mb to gb");
    auto cUnit2 = EvaluateInlineCalculator(L"32px to rem");
    Check(cUnit2.valid && cUnit2.copyValue == L"2", "unit 32px to rem");
    auto cUnit3 = EvaluateInlineCalculator(L"100 c to f");
    Check(cUnit3.valid && cUnit3.copyValue == L"212", "unit 100 c to f");
    auto cTs = EvaluateInlineCalculator(L"=ts");
    Check(cTs.valid && !cTs.copyValue.empty(), "timestamp =ts");
    auto c4 = EvaluateInlineCalculator(L"feishu");
    Check(!c4.valid, "plain word does not trigger calc");
    auto c5 = EvaluateInlineCalculator(L"2026");
    Check(!c5.valid, "bare number without operator does not trigger calc");

    // 7. Persistence round-trip + custom hotword
    wchar_t tempDir[MAX_PATH]{};
    GetTempPathW(MAX_PATH, tempDir);
    const std::wstring testPath = std::wstring(tempDir) + L"llp_hotwords_test.json";
    DeleteFileW(testPath.c_str());

    Check(store.AddOrUpdateEntry({L"deploy", L"部署官网", ActionKind::Command, L"echo ok", true}), "add custom hotword");
    Check(store.SaveToFile(testPath), "save hotwords.json");

    HotwordStore reloaded;
    Check(reloaded.LoadFromFile(testPath), "load hotwords.json");
    auto mDep = reloaded.MatchQuery(L">deploy", false);
    Check(mDep.size() == 1 && mDep[0].entry.title == L"部署官网", "custom hotword persisted");
    DeleteFileW(testPath.c_str());

    // Offline developer micro-utilities (=uuid, =b64, =b64d, =url, =urld, =md5, =sha256, JSON)
    {
        const auto u = llp::hotwords::EvaluateInlineCalculator(L"=uuid");
        Check(u.valid && u.copyValue.size() == 36 && u.copyValue[8] == L'-', "uuid v4 format");

        const auto b64 = llp::hotwords::EvaluateInlineCalculator(L"=b64 hello");
        Check(b64.valid && b64.copyValue == L"aGVsbG8=", "base64 encode");

        const auto b64d = llp::hotwords::EvaluateInlineCalculator(L"=b64d aGVsbG8=");
        Check(b64d.valid && b64d.copyValue == L"hello", "base64 decode");

        const auto url = llp::hotwords::EvaluateInlineCalculator(L"=url a b+c");
        Check(url.valid && url.copyValue == L"a+b%2Bc", "url encode");

        const auto urld = llp::hotwords::EvaluateInlineCalculator(L"=urld a+b%2Bc");
        Check(urld.valid && urld.copyValue == L"a b+c", "url decode");

        const auto md5 = llp::hotwords::EvaluateInlineCalculator(L"=md5 hello");
        Check(md5.valid && md5.copyValue == L"5d41402abc4b2a76b9719d911017c592", "md5 hash");

        const auto sha = llp::hotwords::EvaluateInlineCalculator(L"=sha256 hello");
        Check(sha.valid && sha.copyValue == L"2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824", "sha256 hash");

        std::wstring pretty;
        int lines = 0;
        Check(llp::hotwords::FormatJsonPretty(L"{\"a\":1,\"b\":[2,3]}", pretty, lines) && lines >= 5, "json pretty format");
    }

    // New builtin quick-tool hotwords & argument matching
    {
        llp::hotwords::HotwordStore s2;
        const auto mAwake = s2.MatchQuery(L"awake 60", true);
        Check(!mAwake.empty() && mAwake[0].entry.target == L"keep_awake" && mAwake[0].argument == L"60", "awake with arg");

        const auto mBright = s2.MatchQuery(L">bright 75", true);
        Check(!mBright.empty() && mBright[0].entry.target == L"monitor_bright" && mBright[0].argument == L"75", "bright with arg");

        const auto mColor = s2.MatchQuery(L">color", true);
        Check(!mColor.empty() && mColor[0].entry.target == L"color_picker", "color picker hotword");

        const auto mClick = s2.MatchQuery(L"click 50", true);
        Check(!mClick.empty() && mClick[0].entry.target == L"auto_clicker" && mClick[0].argument == L"50", "auto clicker with arg");

        const auto mTimer = s2.MatchQuery(L"timer 25 喝水", true);
        Check(!mTimer.empty() && mTimer[0].entry.target == L"focus_timer" && mTimer[0].argument == L"25 喝水", "focus timer with arg");

        const auto mMute = s2.MatchQuery(L">mute", true);
        Check(!mMute.empty() && mMute[0].entry.target == L"media_mute", "media mute hotword");

        const auto pwd = llp::hotwords::EvaluateInlineCalculator(L"=pwd 24");
        Check(pwd.valid && pwd.copyValue.size() == 24, "secure password 24 chars");

        const auto up = llp::hotwords::EvaluateInlineCalculator(L"=upper hello world");
        Check(up.valid && up.copyValue == L"HELLO WORLD", "uppercase transform");

        const auto lo = llp::hotwords::EvaluateInlineCalculator(L"=lower HeLLo");
        Check(lo.valid && lo.copyValue == L"hello", "lowercase transform");

        const auto ln = llp::hotwords::EvaluateInlineCalculator(L"=len abcdef");
        Check(ln.valid && ln.copyValue == L"6", "string length counter");

        const auto procs = llp::hotwords::EnumerateKillableProcesses(L"");
        Check(!procs.empty(), "enumerate killable processes");

        std::wstring capturedTarget, capturedArg, status;
        llp::hotwords::SetQuickToolExecutor([&](const std::wstring& t, const std::wstring& a, HWND, HWND, std::wstring& out) {
            capturedTarget = t;
            capturedArg = a;
            out = L"ok";
            return true;
        });
        bool openS = false, openSt = false;
        Check(llp::hotwords::ExecuteHotword(mAwake[0], nullptr, status, openS, openSt, nullptr), "quicktool callback dispatch");
        Check(capturedTarget == L"keep_awake" && capturedArg == L"60", "quicktool target & arg forwarded");
        llp::hotwords::SetQuickToolExecutor(nullptr);
    }

    std::cout << "Hotwords tests: " << g_passed << "/" << (g_passed + g_failed) << " passed\n";
    return g_failed == 0 ? 0 : 1;
}
