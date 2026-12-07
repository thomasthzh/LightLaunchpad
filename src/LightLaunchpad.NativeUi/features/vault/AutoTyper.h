#pragma once

#include "features/vault/VaultCrypto.h"

#include <windows.h>

#include <atomic>
#include <string>

namespace llp::vault
{

enum class AutoTypeMode
{
    UsernameAndPassword,
    PasswordOnly,
    UsernameOnly
};

struct AutoTypeResult
{
    bool success = false;
    bool abortedByFocusGuard = false;
    std::wstring error;
};

// Securely injects credentials into expectedHwnd via Win32 SendInput:
// - Never touches the clipboard.
// - Activates llp::stats::SetTransientSuppress(true) via RAII with 120ms tail drain (zero async WM_INPUT leakage).
// - Enforces microsecond Focus Guard (GetForegroundWindow() == expectedRootHwnd before every char) + cancelFlag check.
// - Uses IME-immune KEYEVENTF_UNICODE by default, with synchronized KEYEVENTF_SCANCODE + CapsLock-aware fallback for QQ/TIM.
AutoTypeResult PerformSecureAutoType(
    HWND expectedHwnd,
    const std::wstring& targetKey,
    const std::wstring& username,
    const SecureWString& password,
    AutoTypeMode mode,
    bool pressEnterAfter = false,
    const std::atomic<bool>* cancelFlag = nullptr,
    int capsLockOverride = -1);

} // namespace llp::vault
