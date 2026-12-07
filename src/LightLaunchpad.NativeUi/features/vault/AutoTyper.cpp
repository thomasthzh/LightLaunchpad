#include "features/vault/AutoTyper.h"
#include "InputStats.h"
#include "features/vault/VaultStore.h"

#include <algorithm>
#include <cwctype>

namespace llp::vault
{
namespace
{

struct PrivacySuppressGuard
{
    PrivacySuppressGuard() { llp::stats::SetTransientSuppress(true); }
    ~PrivacySuppressGuard()
    {
        // Hold suppress briefly so asynchronous WM_INPUT notifications for the final
        // SendInput keystrokes drain through the message pump before re-enabling telemetry.
        Sleep(120);
        llp::stats::SetTransientSuppress(false);
    }
};

bool IsForegroundMatching(HWND expectedRoot)
{
    if (!expectedRoot || !IsWindow(expectedRoot)) return false;
    HWND fg = GetForegroundWindow();
    if (!fg) return false;
    HWND fgRoot = GetAncestor(fg, GA_ROOT);
    return fg == expectedRoot || fgRoot == expectedRoot;
}

void ReleaseStuckModifiers()
{
    static constexpr WORD kMods[] = { VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_MENU, VK_LMENU, VK_RMENU, VK_SHIFT, VK_LSHIFT, VK_RSHIFT, VK_LWIN, VK_RWIN };
    for (WORD vk : kMods)
    {
        if (GetAsyncKeyState(vk) & 0x8000)
        {
            INPUT up{};
            up.type = INPUT_KEYBOARD;
            up.ki.wVk = vk;
            up.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &up, sizeof(INPUT));
        }
    }
}

void SendVirtualKeyTap(WORD vk)
{
    const WORD scan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    INPUT seq[2]{};
    seq[0].type = INPUT_KEYBOARD;
    seq[0].ki.wVk = vk;
    seq[0].ki.wScan = scan;
    seq[1].type = INPUT_KEYBOARD;
    seq[1].ki.wVk = vk;
    seq[1].ki.wScan = scan;
    seq[1].ki.dwFlags = KEYEVENTF_KEYUP;
    SendInput(2, seq, sizeof(INPUT));
}

bool SendSingleCharUnicode(wchar_t ch)
{
    INPUT seq[2]{};
    seq[0].type = INPUT_KEYBOARD;
    seq[0].ki.wScan = static_cast<WORD>(ch);
    seq[0].ki.dwFlags = KEYEVENTF_UNICODE;
    seq[1].type = INPUT_KEYBOARD;
    seq[1].ki.wScan = static_cast<WORD>(ch);
    seq[1].ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
    return SendInput(2, seq, sizeof(INPUT)) == 2;
}

bool SendSingleCharScancodeFallback(wchar_t ch, bool capsLockOn)
{
    const SHORT vkScan = VkKeyScanW(ch);
    if (vkScan == -1) return SendSingleCharUnicode(ch);
    const BYTE vk = LOBYTE(vkScan);
    const BYTE shiftState = HIBYTE(vkScan);
    // If Ctrl or AltGr (bits 1 or 2) is required by keyboard layout, fall back to Unicode injection
    if ((shiftState & 6) != 0) return SendSingleCharUnicode(ch);

    const WORD scan = static_cast<WORD>(MapVirtualKeyW(vk, MAPVK_VK_TO_VSC));
    if (scan == 0) return SendSingleCharUnicode(ch);

    bool needShift = (shiftState & 1) != 0;
    // Compensate for physical CapsLock state on ASCII letters so case never inverts
    if ((ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z'))
    {
        if (capsLockOn) needShift = !needShift;
    }

    const WORD shiftScan = static_cast<WORD>(MapVirtualKeyW(VK_LSHIFT, MAPVK_VK_TO_VSC));
    INPUT seq[4]{};
    int count = 0;
    if (needShift)
    {
        seq[count].type = INPUT_KEYBOARD;
        seq[count].ki.wScan = shiftScan;
        seq[count].ki.dwFlags = KEYEVENTF_SCANCODE;
        ++count;
    }
    seq[count].type = INPUT_KEYBOARD;
    seq[count].ki.wScan = scan;
    seq[count].ki.dwFlags = KEYEVENTF_SCANCODE;
    ++count;

    seq[count].type = INPUT_KEYBOARD;
    seq[count].ki.wScan = scan;
    seq[count].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
    ++count;

    if (needShift)
    {
        seq[count].type = INPUT_KEYBOARD;
        seq[count].ki.wScan = shiftScan;
        seq[count].ki.dwFlags = KEYEVENTF_SCANCODE | KEYEVENTF_KEYUP;
        ++count;
    }
    return SendInput(static_cast<UINT>(count), seq, sizeof(INPUT)) == static_cast<UINT>(count);
}

bool ShouldUseScancodeMode(const std::wstring& targetKey)
{
    return targetKey == L"app:QQ" || targetKey == L"app:TIM";
}

bool TypeTextWithFocusGuard(
    HWND expectedRoot,
    const wchar_t* data,
    size_t len,
    bool useScancode,
    bool capsLockOn,
    bool requireUnlocked,
    const std::atomic<bool>* cancelFlag)
{
    for (size_t i = 0; i < len; ++i)
    {
        if (cancelFlag && cancelFlag->load(std::memory_order_acquire)) return false;
        if (requireUnlocked && !VaultStore::Instance().IsUnlocked()) return false;
        if (!IsForegroundMatching(expectedRoot)) return false;
        const bool ok = useScancode ? SendSingleCharScancodeFallback(data[i], capsLockOn) : SendSingleCharUnicode(data[i]);
        if (!ok) return false;
        Sleep(4);
    }
    return true;
}

} // namespace

AutoTypeResult PerformSecureAutoType(
    HWND expectedHwnd,
    const std::wstring& targetKey,
    const std::wstring& username,
    const SecureWString& password,
    AutoTypeMode mode,
    bool pressEnterAfter,
    const std::atomic<bool>* cancelFlag,
    int capsLockOverride)
{
    AutoTypeResult res;
    if (!expectedHwnd || !IsWindow(expectedHwnd))
    {
        res.error = L"目标窗口无效或已关闭";
        return res;
    }
    HWND expectedRoot = GetAncestor(expectedHwnd, GA_ROOT);
    if (!expectedRoot) expectedRoot = expectedHwnd;

    // Wait briefly for Spotlight to hide and target window to regain foreground
    if (!IsForegroundMatching(expectedRoot))
    {
        SetForegroundWindow(expectedRoot);
        for (int i = 0; i < 20 && !IsForegroundMatching(expectedRoot); ++i)
        {
            if (cancelFlag && cancelFlag->load(std::memory_order_acquire))
            {
                res.abortedByFocusGuard = true;
                res.error = L"自动填充已取消";
                return res;
            }
            Sleep(15);
        }
    }
    if (!IsForegroundMatching(expectedRoot))
    {
        res.abortedByFocusGuard = true;
        res.error = L"目标窗口未回到前台，已安全中止填充";
        return res;
    }

    PrivacySuppressGuard suppressGuard;
    ReleaseStuckModifiers();
    Sleep(20);

    const bool useScancode = ShouldUseScancodeMode(targetKey);
    const bool capsLockOn = (capsLockOverride >= 0) ? (capsLockOverride != 0) : ((GetKeyState(VK_CAPITAL) & 1) != 0);

    if (mode == AutoTypeMode::UsernameAndPassword)
    {
        if (!username.empty())
        {
            if (!TypeTextWithFocusGuard(expectedRoot, username.data(), username.size(), useScancode, capsLockOn, true, cancelFlag))
            {
                res.abortedByFocusGuard = true;
                res.error = L"焦点变化或密码库已锁定，已安全中止填充";
                return res;
            }
            Sleep(25);
            if (!IsForegroundMatching(expectedRoot))
            {
                res.abortedByFocusGuard = true;
                res.error = L"焦点已切换，已安全中止填充";
                return res;
            }
            SendVirtualKeyTap(VK_TAB);
            Sleep(35);
        }
        if (!password.Empty())
        {
            if (!TypeTextWithFocusGuard(expectedRoot, password.Data(), password.Size(), useScancode, capsLockOn, true, cancelFlag))
            {
                res.abortedByFocusGuard = true;
                res.error = L"焦点变化或密码库已锁定，已安全中止填充";
                return res;
            }
        }
    }
    else if (mode == AutoTypeMode::PasswordOnly)
    {
        if (!password.Empty() && !TypeTextWithFocusGuard(expectedRoot, password.Data(), password.Size(), useScancode, capsLockOn, true, cancelFlag))
        {
            res.abortedByFocusGuard = true;
            res.error = L"焦点变化或密码库已锁定，已安全中止填充";
            return res;
        }
    }
    else if (mode == AutoTypeMode::UsernameOnly)
    {
        if (!username.empty() && !TypeTextWithFocusGuard(expectedRoot, username.data(), username.size(), useScancode, capsLockOn, false, cancelFlag))
        {
            res.abortedByFocusGuard = true;
            res.error = L"焦点已切换，已安全中止填充";
            return res;
        }
    }

    if (pressEnterAfter && IsForegroundMatching(expectedRoot))
    {
        Sleep(20);
        SendVirtualKeyTap(VK_RETURN);
    }

    res.success = true;
    return res;
}

} // namespace llp::vault
