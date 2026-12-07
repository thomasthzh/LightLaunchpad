#include "features/vault/BrowserDomainResolver.h"

#include <objbase.h>
#include <oleauto.h>
#include <psapi.h>
#include <uiautomation.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cwctype>
#include <vector>

namespace llp::vault
{
namespace
{

std::wstring LowerW(std::wstring s)
{
    for (wchar_t& ch : s) ch = static_cast<wchar_t>(std::towlower(ch));
    return s;
}

std::wstring TrimW(const std::wstring& s)
{
    size_t a = 0;
    while (a < s.size() && std::iswspace(s[a])) ++a;
    size_t b = s.size();
    while (b > a && std::iswspace(s[b - 1])) --b;
    return s.substr(a, b - a);
}

bool IsIpAddressHost(const std::wstring& host)
{
    if (host.empty()) return false;
    if (host.front() == L'[' && host.back() == L']') return true; // IPv6 literal
    int dots = 0;
    for (wchar_t ch : host)
    {
        if (ch == L'.') ++dots;
        else if (ch < L'0' || ch > L'9') return false;
    }
    return dots == 3;
}

bool IsMultiPartPublicSuffix(const std::wstring& secondLast, const std::wstring& last)
{
    static constexpr const wchar_t* kTwoPart[] = {
        L"com.cn", L"net.cn", L"org.cn", L"gov.cn", L"edu.cn", L"ac.cn",
        L"co.uk", L"org.uk", L"ac.uk", L"gov.uk",
        L"co.jp", L"ne.jp", L"or.jp", L"ac.jp", L"go.jp",
        L"com.hk", L"org.hk", L"edu.hk", L"gov.hk",
        L"com.tw", L"org.tw", L"edu.tw", L"gov.tw",
        L"com.au", L"net.au", L"org.au", L"edu.au",
        L"co.kr", L"or.kr", L"com.sg", L"com.br", L"co.in", L"com.mx"
    };
    const std::wstring pair = secondLast + L"." + last;
    for (const wchar_t* s : kTwoPart)
    {
        if (pair == s) return true;
    }
    return false;
}

std::wstring GetWindowProcessNameLower(HWND hwnd)
{
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == 0) return {};
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return {};
    wchar_t path[MAX_PATH]{};
    DWORD len = MAX_PATH;
    std::wstring exe;
    if (QueryFullProcessImageNameW(hProc, 0, path, &len) && len > 0)
    {
        std::wstring full(path, len);
        const size_t slash = full.find_last_of(L"\\/");
        exe = LowerW(slash == std::wstring::npos ? full : full.substr(slash + 1));
    }
    CloseHandle(hProc);
    return exe;
}

// Shallow bounded DFS over browser chrome UIA tree that strictly skips UIA_DocumentControlTypeId (web DOM).
bool FindAddressBarUrl(
    IUIAutomation* uia,
    IUIAutomationTreeWalker* walker,
    IUIAutomationElement* node,
    int depth,
    const std::chrono::steady_clock::time_point& deadline,
    int& visitedBudget,
    std::wstring& outUrl)
{
    if (!node || depth > 7 || visitedBudget <= 0 || std::chrono::steady_clock::now() >= deadline)
        return false;
    --visitedBudget;

    CONTROLTYPEID ct = 0;
    if (SUCCEEDED(node->get_CurrentControlType(&ct)))
    {
        // Hard rule: NEVER descend into webpage DOM subtrees!
        if (ct == UIA_DocumentControlTypeId) return false;

        if (ct == UIA_EditControlTypeId || ct == UIA_ComboBoxControlTypeId)
        {
            VARIANT val{};
            VariantInit(&val);
            if (SUCCEEDED(node->GetCurrentPropertyValue(UIA_ValueValuePropertyId, &val)) &&
                val.vt == VT_BSTR && val.bstrVal && val.bstrVal[0] != L'\0')
            {
                const std::wstring candidate = TrimW(val.bstrVal);
                VariantClear(&val);
                if (!candidate.empty() && candidate.find(L' ') == std::wstring::npos &&
                    (candidate.find(L'.') != std::wstring::npos || candidate.rfind(L"http", 0) == 0 || candidate.rfind(L"localhost", 0) == 0))
                {
                    if (!NormalizeDomain(candidate).empty())
                    {
                        outUrl = candidate;
                        return true;
                    }
                }
            }
            else
            {
                VariantClear(&val);
            }
        }
    }

    IUIAutomationElement* child = nullptr;
    if (SUCCEEDED(walker->GetFirstChildElement(node, &child)) && child)
    {
        while (child)
        {
            if (FindAddressBarUrl(uia, walker, child, depth + 1, deadline, visitedBudget, outUrl))
            {
                child->Release();
                return true;
            }
            IUIAutomationElement* next = nullptr;
            const HRESULT hr = walker->GetNextSiblingElement(child, &next);
            child->Release();
            child = SUCCEEDED(hr) ? next : nullptr;
            if (visitedBudget <= 0 || std::chrono::steady_clock::now() >= deadline)
            {
                if (child) child->Release();
                return false;
            }
        }
    }
    return false;
}

} // namespace

std::wstring NormalizeDomain(const std::wstring& rawUrlOrHost)
{
    std::wstring s = LowerW(TrimW(rawUrlOrHost));
    if (s.empty()) return {};

    // Reject internal / non-web schemes
    const size_t schemePos = s.find(L"://");
    if (schemePos != std::wstring::npos)
    {
        const std::wstring scheme = s.substr(0, schemePos);
        if (scheme != L"http" && scheme != L"https") return {};
        s.erase(0, schemePos + 3);
    }
    else
    {
        const size_t colonPos = s.find(L':');
        const size_t dotPos = s.find(L'.');
        const size_t slashPos = s.find(L'/');
        if (colonPos != std::wstring::npos && (dotPos == std::wstring::npos || colonPos < dotPos) &&
            (slashPos == std::wstring::npos || colonPos < slashPos))
        {
            // e.g. about:blank, javascript:..., chrome:...
            const std::wstring maybeScheme = s.substr(0, colonPos);
            if (maybeScheme != L"localhost") return {};
        }
    }

    // Strip path, query, fragment
    const size_t cut = s.find_first_of(L"/?#\\");
    if (cut != std::wstring::npos) s.erase(cut);

    // Strip userinfo (user:pass@host)
    const size_t at = s.rfind(L'@');
    if (at != std::wstring::npos) s.erase(0, at + 1);

    // Strip port (preserve IPv6 [::1]:8080)
    if (!s.empty() && s.front() == L'[')
    {
        const size_t rb = s.find(L']');
        if (rb != std::wstring::npos) s = s.substr(0, rb + 1);
    }
    else
    {
        const size_t port = s.rfind(L':');
        if (port != std::wstring::npos) s.erase(port);
    }

    // Strip trailing dots
    while (!s.empty() && s.back() == L'.') s.pop_back();
    if (s.empty() || s.find(L' ') != std::wstring::npos) return {};

    if (s == L"localhost" || IsIpAddressHost(s)) return s;

    // Strip leading "www."
    if (s.rfind(L"www.", 0) == 0 && s.size() > 4) s.erase(0, 4);

    // Split labels
    std::vector<std::wstring> parts;
    size_t start = 0;
    while (start <= s.size())
    {
        const size_t dot = s.find(L'.', start);
        const std::wstring tok = (dot == std::wstring::npos) ? s.substr(start) : s.substr(start, dot - start);
        if (tok.empty()) return {};
        parts.push_back(tok);
        if (dot == std::wstring::npos) break;
        start = dot + 1;
    }
    if (parts.size() < 2) return {};
    if (parts.size() == 2) return parts[0] + L"." + parts[1];

    const size_t n = parts.size();
    if (IsMultiPartPublicSuffix(parts[n - 2], parts[n - 1]))
    {
        return parts[n - 3] + L"." + parts[n - 2] + L"." + parts[n - 1];
    }
    return parts[n - 2] + L"." + parts[n - 1];
}

std::wstring ResolveDesktopAppKey(const std::wstring& processExeLower, std::wstring* outDisplayName)
{
    struct AppMap { const wchar_t* exe; const wchar_t* key; const wchar_t* label; };
    static constexpr AppMap kApps[] = {
        { L"qq.exe", L"app:QQ", L"QQ" },
        { L"qqsclauncher.exe", L"app:QQ", L"QQ" },
        { L"tim.exe", L"app:TIM", L"TIM" },
        { L"wechat.exe", L"app:WeChat", L"微信" },
        { L"weixin.exe", L"app:WeChat", L"微信" },
        { L"foxmail.exe", L"app:Foxmail", L"Foxmail 邮箱" },
        { L"outlook.exe", L"app:Outlook", L"Outlook 邮箱" },
        { L"olk.exe", L"app:Outlook", L"Outlook 邮箱" },
        { L"thunderbird.exe", L"app:Thunderbird", L"Thunderbird 邮箱" },
        { L"mailmaster.exe", L"app:MailMaster", L"网易邮箱大师" },
        { L"steam.exe", L"app:Steam", L"Steam" },
        { L"discord.exe", L"app:Discord", L"Discord" }
    };
    const std::wstring low = LowerW(processExeLower);
    for (const auto& a : kApps)
    {
        if (low == a.exe)
        {
            if (outDisplayName) *outDisplayName = a.label;
            return a.key;
        }
    }
    return {};
}

bool IsSupportedBrowserProcess(const std::wstring& processExeLower)
{
    static constexpr const wchar_t* kBrowsers[] = {
        L"chrome.exe", L"msedge.exe", L"firefox.exe", L"brave.exe",
        L"opera.exe", L"vivaldi.exe", L"arc.exe", L"zen.exe",
        L"360se.exe", L"360chrome.exe", L"360chromex.exe",
        L"qqbrowser.exe", L"quark.exe", L"sogouexplorer.exe", L"waterfox.exe"
    };
    const std::wstring low = LowerW(processExeLower);
    for (const wchar_t* b : kBrowsers)
    {
        if (low == b) return true;
    }
    return false;
}

ResolvedTarget ResolveWindowTarget(HWND hwnd, int timeoutMs)
{
    ResolvedTarget res;
    if (!hwnd || !IsWindow(hwnd)) return res;
    HWND root = GetAncestor(hwnd, GA_ROOT);
    if (!root) root = hwnd;
    res.hwnd = root;
    res.processName = GetWindowProcessNameLower(root);
    if (res.processName.empty()) return res;

    // 1. Desktop client match (QQ, Foxmail, Outlook, WeChat, Steam...)
    std::wstring appLabel;
    const std::wstring appKey = ResolveDesktopAppKey(res.processName, &appLabel);
    if (!appKey.empty())
    {
        res.valid = true;
        res.isBrowser = false;
        res.targetKey = appKey;
        res.displayName = appLabel;
        return res;
    }

    // 2. Cross-browser address bar extraction via UIA (strictly skips webpage DOM)
    if (!IsSupportedBrowserProcess(res.processName)) return res;
    res.isBrowser = true;

    IUIAutomation* uia = nullptr;
    if (FAILED(CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&uia))) || !uia)
        return res;

    IUIAutomationElement* rootEl = nullptr;
    IUIAutomationTreeWalker* walker = nullptr;
    if (SUCCEEDED(uia->ElementFromHandle(root, &rootEl)) && rootEl &&
        SUCCEEDED(uia->get_ControlViewWalker(&walker)) && walker)
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(std::clamp(timeoutMs, 80, 600));
        int budget = 180;
        std::wstring rawUrl;
        if (FindAddressBarUrl(uia, walker, rootEl, 0, deadline, budget, rawUrl))
        {
            const std::wstring dom = NormalizeDomain(rawUrl);
            if (!dom.empty())
            {
                res.valid = true;
                res.targetKey = dom;
                res.displayName = dom;
            }
        }
    }

    if (walker) walker->Release();
    if (rootEl) rootEl->Release();
    uia->Release();
    return res;
}

} // namespace llp::vault
