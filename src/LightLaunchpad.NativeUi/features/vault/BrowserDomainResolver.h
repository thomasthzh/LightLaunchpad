#pragma once

#include <windows.h>

#include <string>

namespace llp::vault
{

struct ResolvedTarget
{
    bool valid = false;
    bool isBrowser = false;
    std::wstring targetKey;   // e.g. "github.com", "mail.qq.com" -> "qq.com", or "app:QQ", "app:Foxmail"
    std::wstring displayName; // Friendly display name
    std::wstring processName; // Lowercase exe name
    HWND hwnd = nullptr;
};

// Pure deterministic eTLD+1 domain normalizer (unit-testable without UIA/HWND).
// Strips scheme, userinfo, port, path, query, fragment, leading "www.", and folds multi-part public suffixes
// (e.g. .com.cn, .co.uk, .co.jp, .com.hk, .com.tw, .com.au).
// Returns empty string for non-web schemes (chrome://, edge://, file://, about:).
std::wstring NormalizeDomain(const std::wstring& rawUrlOrHost);

// Maps known desktop login executables (QQ.exe, Foxmail.exe, WeChat.exe, TIM.exe, Outlook.exe, etc.)
// to canonical "app:<Name>" keys. Returns empty if not a known desktop app.
std::wstring ResolveDesktopAppKey(const std::wstring& processExeLower, std::wstring* outDisplayName = nullptr);

bool IsSupportedBrowserProcess(const std::wstring& processExeLower);

// Resolves the target site/app for a given top-level window.
// For browsers, queries UIAutomation address bar (skipping UIA_DocumentControlTypeId DOM subtrees)
// with a hard timeout budget so UI never stalls.
ResolvedTarget ResolveWindowTarget(HWND hwnd, int timeoutMs = 380);

} // namespace llp::vault
