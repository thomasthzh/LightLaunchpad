#include "features/vault/VaultUiAndMonitor.h"

#include "features/vault/AutoTyper.h"
#include "features/vault/VaultCrypto.h"
#include "features/vault/VaultStore.h"
#include "render/DynamicPill.h"

#include <dwmapi.h>
#include <objbase.h>
#include <oleauto.h>
#include <uiautomation.h>
#include <uxtheme.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cwctype>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace llp::vault
{
namespace
{

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

constexpr wchar_t kVaultSaveDlgClass[] = L"LightLaunchpad.VaultSecureDialogV2";
constexpr wchar_t kVaultUnlockDlgClass[] = L"LightLaunchpad.VaultUnlockDialogV2";
constexpr wchar_t kVaultMasterDlgClass[] = L"LightLaunchpad.VaultMasterDialogV2";

std::mutex g_modalCbMutex;
std::function<void(int)> g_modalDepthCb;

struct HostModalGuard
{
    HWND disabledOwner = nullptr;
    explicit HostModalGuard(HWND owner)
    {
        {
            std::lock_guard<std::mutex> lock(g_modalCbMutex);
            if (g_modalDepthCb) g_modalDepthCb(+1);
        }
        if (owner && IsWindow(owner) && IsWindowVisible(owner) && IsWindowEnabled(owner))
        {
            EnableWindow(owner, FALSE);
            disabledOwner = owner;
        }
    }
    ~HostModalGuard()
    {
        if (disabledOwner && IsWindow(disabledOwner))
        {
            EnableWindow(disabledOwner, TRUE);
            SetForegroundWindow(disabledOwner);
        }
        std::lock_guard<std::mutex> lock(g_modalCbMutex);
        if (g_modalDepthCb) g_modalDepthCb(-1);
    }
};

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

void WipeStdWString(std::wstring& s) noexcept
{
    if (!s.empty())
    {
        SecureZeroMemory(&s[0], s.size() * sizeof(wchar_t));
        s.clear();
    }
}

void ScrubEditControl(HWND hEdit)
{
    if (!hEdit || !IsWindow(hEdit)) return;
    const int len = GetWindowTextLengthW(hEdit);
    if (len > 0)
    {
        std::wstring zeros(static_cast<size_t>(len), L' ');
        SetWindowTextW(hEdit, zeros.c_str());
        SetWindowTextW(hEdit, L"");
        WipeStdWString(zeros);
    }
}

std::wstring ReadAndScrubEdit(HWND hEdit, bool scrubNow)
{
    if (!hEdit || !IsWindow(hEdit)) return {};
    const int len = GetWindowTextLengthW(hEdit);
    if (len <= 0) return {};
    std::wstring buf(static_cast<size_t>(len) + 1, L'\0');
    const int copied = GetWindowTextW(hEdit, &buf[0], len + 1);
    buf.resize(static_cast<size_t>(std::max(0, copied)));
    if (scrubNow) ScrubEditControl(hEdit);
    return buf;
}

std::wstring GenerateStrongPassword(size_t length = 18)
{
    static constexpr wchar_t kChars[] = L"ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789!@#$%^&*-_";
    constexpr size_t kPool = (sizeof(kChars) / sizeof(wchar_t)) - 1;
    std::vector<uint8_t> rnd(length);
    if (!GenerateRandomBytes(rnd.data(), rnd.size())) return {};
    std::wstring out;
    out.reserve(length);
    for (uint8_t b : rnd) out.push_back(kChars[b % kPool]);
    SecureZeroMemory(rnd.data(), rnd.size());
    return out;
}

UINT QueryMonitorDpi(HMONITOR mon)
{
    using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
    static auto fnMon = []() -> GetDpiForMonitorFn {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        return shcore ? reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor")) : nullptr;
    }();
    if (fnMon && mon)
    {
        UINT dx = 96, dy = 96;
        if (SUCCEEDED(fnMon(mon, 0, &dx, &dy)) && dx >= 96) return std::clamp(dx, 96u, 288u);
    }
    return 96u;
}

int ScaleDip(int dip, UINT dpi)
{
    return MulDiv(dip, static_cast<int>(dpi), 96);
}

RECT ComputeCenteredWindowRect(HWND ownerHwnd, int clientDipW, int clientDipH, DWORD style, DWORD exStyle, UINT& outDpi)
{
    HMONITOR mon = nullptr;
    if (ownerHwnd && IsWindow(ownerHwnd) && IsWindowVisible(ownerHwnd))
    {
        mon = MonitorFromWindow(ownerHwnd, MONITOR_DEFAULTTONEAREST);
    }
    else
    {
        POINT pt{};
        GetCursorPos(&pt);
        mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
    }
    outDpi = QueryMonitorDpi(mon);

    RECT rc{ 0, 0, ScaleDip(clientDipW, outDpi), ScaleDip(clientDipH, outDpi) };
    using AdjustForDpiFn = BOOL(WINAPI*)(LPRECT, DWORD, BOOL, DWORD, UINT);
    static auto fnAdj = []() -> AdjustForDpiFn {
        HMODULE u32 = GetModuleHandleW(L"user32.dll");
        return u32 ? reinterpret_cast<AdjustForDpiFn>(GetProcAddress(u32, "AdjustWindowRectExForDpi")) : nullptr;
    }();
    if (fnAdj)
    {
        fnAdj(&rc, style, FALSE, exStyle, outDpi);
    }
    else
    {
        AdjustWindowRectEx(&rc, style, FALSE, exStyle);
    }

    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    MONITORINFO mi{ sizeof(mi) };
    GetMonitorInfoW(mon, &mi);
    const int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
    const int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;
    return RECT{ x, y, x + w, y + h };
}

void ApplyDarkDialogChrome(HWND hwnd)
{
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    const DWORD corner = 2 /* DWMWCP_ROUND */;
    DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
    SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE);
}

void ApplyDarkControlTheme(HWND ctrl)
{
    if (ctrl) SetWindowTheme(ctrl, L"DarkMode_Explorer", nullptr);
}

bool HandleEditCtrlA(const MSG& msg, HWND dlg)
{
    if (msg.message == WM_KEYDOWN && msg.wParam == 'A' && (GetKeyState(VK_CONTROL) & 0x8000))
    {
        HWND focused = GetFocus();
        if (focused && IsChild(dlg, focused))
        {
            wchar_t cls[32]{};
            GetClassNameW(focused, cls, 32);
            if (_wcsicmp(cls, L"Edit") == 0)
            {
                SendMessageW(focused, EM_SETSEL, 0, -1);
                return true;
            }
        }
    }
    return false;
}

// ============================================================================
// 1. Capture-Protected Native Save/Add Credential Dialog (Per-Monitor DPI)
// ============================================================================

struct SaveDialogState
{
    UINT dpi = 96;
    HWND editTarget = nullptr;
    HWND editUser = nullptr;
    HWND editPass = nullptr;
    HWND btnEye = nullptr;
    HWND btnGen = nullptr;
    HWND btnSave = nullptr;
    HWND btnCancel = nullptr;
    bool passwordVisible = false;
    HFONT font = nullptr;
    HBRUSH bgBrush = nullptr;
    HBRUSH editBrush = nullptr;
    bool accepted = false;
    bool done = false;
    std::wstring defaultTarget;
    std::wstring defaultDisplay;
    std::wstring defaultUser;
};

constexpr int kIdEditTarget = 6101;
constexpr int kIdEditUser = 6102;
constexpr int kIdEditPass = 6103;
constexpr int kIdBtnGen = 6104;
constexpr int kIdBtnSave = 6105;
constexpr int kIdBtnCancel = 6106;
constexpr int kIdBtnEye = 6107;

LRESULT CALLBACK SaveDialogWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* st = reinterpret_cast<SaveDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg)
    {
    case WM_CREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<SaveDialogState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        ApplyDarkDialogChrome(hwnd);

        const UINT d = st->dpi;
        auto S = [d](int v) { return ScaleDip(v, d); };

        st->font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
        st->bgBrush = CreateSolidBrush(RGB(22, 26, 36));
        st->editBrush = CreateSolidBrush(RGB(34, 40, 54));

        HINSTANCE hInst = GetModuleHandleW(nullptr);
        auto mkLabel = [&](const wchar_t* text, int y) {
            HWND lbl = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE,
                S(20), S(y), S(380), S(20), hwnd, nullptr, hInst, nullptr);
            SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
        };

        mkLabel(L"站点域名或桌面应用 (例如 github.com / app:QQ)", 14);
        st->editTarget = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->defaultTarget.c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            S(20), S(38), S(380), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdEditTarget)), hInst, nullptr);

        mkLabel(L"账号 / 邮箱 / QQ 号", 76);
        st->editUser = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", st->defaultUser.c_str(),
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
            S(20), S(100), S(380), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdEditUser)), hInst, nullptr);

        mkLabel(L"密码 (AES-256-GCM 本地加密 · 窗口已防截屏)", 138);
        st->editPass = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
            S(20), S(162), S(246), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdEditPass)), hInst, nullptr);
        st->btnEye = CreateWindowExW(0, L"BUTTON", L"显示",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(272), S(162), S(48), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnEye)), hInst, nullptr);
        st->btnGen = CreateWindowExW(0, L"BUTTON", L"随机强密",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(326), S(162), S(74), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnGen)), hInst, nullptr);

        st->btnSave = CreateWindowExW(0, L"BUTTON", L"加密保存",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            S(222), S(208), S(88), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnSave)), hInst, nullptr);
        st->btnCancel = CreateWindowExW(0, L"BUTTON", L"取消",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(318), S(208), S(82), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnCancel)), hInst, nullptr);

        for (HWND c : { st->editTarget, st->editUser, st->editPass, st->btnEye, st->btnGen, st->btnSave, st->btnCancel })
        {
            SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
            ApplyDarkControlTheme(c);
        }
        SetFocus(st->defaultTarget.empty() ? st->editTarget : (st->defaultUser.empty() ? st->editUser : st->editPass));
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(214, 224, 240));
        SetBkColor(hdc, RGB(22, 26, 36));
        return reinterpret_cast<LRESULT>(st ? st->bgBrush : GetStockObject(BLACK_BRUSH));
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(242, 247, 255));
        SetBkColor(hdc, RGB(34, 40, 54));
        return reinterpret_cast<LRESULT>(st ? st->editBrush : GetStockObject(BLACK_BRUSH));
    }
    case WM_ERASEBKGND:
    {
        if (st && st->bgBrush)
        {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(reinterpret_cast<HDC>(wParam), &rc, st->bgBrush);
            return 1;
        }
        break;
    }
    case WM_COMMAND:
    {
        if (!st) break;
        const int id = LOWORD(wParam);
        if (id == kIdBtnEye)
        {
            st->passwordVisible = !st->passwordVisible;
            SendMessageW(st->editPass, EM_SETPASSWORDCHAR, st->passwordVisible ? 0 : L'●', 0);
            SetWindowTextW(st->btnEye, st->passwordVisible ? L"隐藏" : L"显示");
            InvalidateRect(st->editPass, nullptr, TRUE);
            return 0;
        }
        if (id == kIdBtnGen)
        {
            std::wstring pwd = GenerateStrongPassword(18);
            SetWindowTextW(st->editPass, pwd.c_str());
            WipeStdWString(pwd);
            return 0;
        }
        if (id == kIdBtnSave)
        {
            std::wstring rawTarget = TrimW(ReadAndScrubEdit(st->editTarget, false));
            std::wstring user = TrimW(ReadAndScrubEdit(st->editUser, false));
            const int passLen = GetWindowTextLengthW(st->editPass);
            if (rawTarget.empty() || passLen <= 0)
            {
                MessageBeep(MB_ICONWARNING);
                return 0;
            }
            // Unlock FIRST before scrubbing or closing this dialog so a cancelled unlock preserves user's input
            if (!EnsureVaultUnlockedInteractive(hwnd))
            {
                return 0;
            }
            std::wstring pass = ReadAndScrubEdit(st->editPass, true);
            std::wstring targetKey = rawTarget;
            if (targetKey.rfind(L"app:", 0) != 0)
            {
                const std::wstring norm = NormalizeDomain(targetKey);
                if (!norm.empty()) targetKey = norm;
            }
            const std::wstring disp = st->defaultDisplay.empty() ? targetKey : st->defaultDisplay;
            st->accepted = VaultStore::Instance().UpsertEntry(targetKey, disp, user, pass);
            WipeStdWString(pass);
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == kIdBtnCancel)
        {
            ScrubEditControl(st->editPass);
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        if (st) { ScrubEditControl(st->editPass); st->done = true; }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (st)
        {
            ScrubEditControl(st->editPass);
            if (st->font) { DeleteObject(st->font); st->font = nullptr; }
            if (st->bgBrush) { DeleteObject(st->bgBrush); st->bgBrush = nullptr; }
            if (st->editBrush) { DeleteObject(st->editBrush); st->editBrush = nullptr; }
            st->done = true;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// 2. Capture-Protected Master Password Unlock Dialog (Per-Monitor DPI)
// ============================================================================

struct UnlockDialogState
{
    UINT dpi = 96;
    HWND editPwd = nullptr;
    HWND btnOk = nullptr;
    HWND btnCancel = nullptr;
    HFONT font = nullptr;
    HBRUSH bgBrush = nullptr;
    HBRUSH editBrush = nullptr;
    bool unlocked = false;
    bool done = false;
};

constexpr int kIdUnlockEdit = 6201;
constexpr int kIdUnlockOk = 6202;
constexpr int kIdUnlockCancel = 6203;

LRESULT CALLBACK UnlockDialogWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* st = reinterpret_cast<UnlockDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg)
    {
    case WM_CREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<UnlockDialogState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        ApplyDarkDialogChrome(hwnd);

        const UINT d = st->dpi;
        auto S = [d](int v) { return ScaleDip(v, d); };

        st->font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
        st->bgBrush = CreateSolidBrush(RGB(22, 26, 36));
        st->editBrush = CreateSolidBrush(RGB(34, 40, 54));

        HINSTANCE hInst = GetModuleHandleW(nullptr);
        HWND lbl = CreateWindowExW(0, L"STATIC", L"输入密码库主密码以解锁 (PBKDF2-SHA256 · 防截屏)",
            WS_CHILD | WS_VISIBLE, S(20), S(16), S(356), S(22), hwnd, nullptr, hInst, nullptr);
        SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);

        st->editPwd = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
            S(20), S(46), S(356), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdUnlockEdit)), hInst, nullptr);
        st->btnOk = CreateWindowExW(0, L"BUTTON", L"解锁",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            S(204), S(90), S(82), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdUnlockOk)), hInst, nullptr);
        st->btnCancel = CreateWindowExW(0, L"BUTTON", L"取消",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(294), S(90), S(82), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdUnlockCancel)), hInst, nullptr);

        for (HWND c : { st->editPwd, st->btnOk, st->btnCancel })
        {
            SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
            ApplyDarkControlTheme(c);
        }
        SetFocus(st->editPwd);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(214, 224, 240));
        SetBkColor(hdc, RGB(22, 26, 36));
        return reinterpret_cast<LRESULT>(st ? st->bgBrush : GetStockObject(BLACK_BRUSH));
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(242, 247, 255));
        SetBkColor(hdc, RGB(34, 40, 54));
        return reinterpret_cast<LRESULT>(st ? st->editBrush : GetStockObject(BLACK_BRUSH));
    }
    case WM_ERASEBKGND:
    {
        if (st && st->bgBrush)
        {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(reinterpret_cast<HDC>(wParam), &rc, st->bgBrush);
            return 1;
        }
        break;
    }
    case WM_COMMAND:
    {
        if (!st) break;
        const int id = LOWORD(wParam);
        if (id == kIdUnlockOk)
        {
            std::wstring pwd = ReadAndScrubEdit(st->editPwd, true);
            const bool ok = VaultStore::Instance().UnlockWithMasterPassword(pwd);
            WipeStdWString(pwd);
            if (ok)
            {
                st->unlocked = true;
                st->done = true;
                DestroyWindow(hwnd);
            }
            else
            {
                MessageBeep(MB_ICONERROR);
                SetFocus(st->editPwd);
            }
            return 0;
        }
        if (id == kIdUnlockCancel)
        {
            ScrubEditControl(st->editPwd);
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        if (st) { ScrubEditControl(st->editPwd); st->done = true; }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (st)
        {
            ScrubEditControl(st->editPwd);
            if (st->font) { DeleteObject(st->font); st->font = nullptr; }
            if (st->bgBrush) { DeleteObject(st->bgBrush); st->bgBrush = nullptr; }
            if (st->editBrush) { DeleteObject(st->editBrush); st->editBrush = nullptr; }
            st->done = true;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// 3. Capture-Protected Master Password Setup/Remove Dialog (Per-Monitor DPI)
// ============================================================================

struct MasterDialogState
{
    UINT dpi = 96;
    HWND editNew1 = nullptr;
    HWND editNew2 = nullptr;
    HWND btnSave = nullptr;
    HWND btnRemove = nullptr;
    HWND btnCancel = nullptr;
    HFONT font = nullptr;
    HBRUSH bgBrush = nullptr;
    HBRUSH editBrush = nullptr;
    bool changed = false;
    bool done = false;
};

constexpr int kIdMasterEdit1 = 6301;
constexpr int kIdMasterEdit2 = 6302;
constexpr int kIdMasterSave = 6303;
constexpr int kIdMasterRemove = 6304;
constexpr int kIdMasterCancel = 6305;

LRESULT CALLBACK MasterDialogWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    auto* st = reinterpret_cast<MasterDialogState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (msg)
    {
    case WM_CREATE:
    {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        st = reinterpret_cast<MasterDialogState*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        ApplyDarkDialogChrome(hwnd);

        const UINT d = st->dpi;
        auto S = [d](int v) { return ScaleDip(v, d); };

        st->font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei UI");
        st->bgBrush = CreateSolidBrush(RGB(22, 26, 36));
        st->editBrush = CreateSolidBrush(RGB(34, 40, 54));

        HINSTANCE hInst = GetModuleHandleW(nullptr);
        auto mkLabel = [&](const wchar_t* text, int y) {
            HWND lbl = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE,
                S(20), S(y), S(360), S(20), hwnd, nullptr, hInst, nullptr);
            SendMessageW(lbl, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
        };

        mkLabel(L"新主密码 (PBKDF2-HMAC-SHA256 310,000 轮加密)", 14);
        st->editNew1 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
            S(20), S(38), S(360), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdMasterEdit1)), hInst, nullptr);

        mkLabel(L"再次输入确认主密码", 76);
        st->editNew2 = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | ES_PASSWORD,
            S(20), S(100), S(360), S(28), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdMasterEdit2)), hInst, nullptr);

        st->btnRemove = CreateWindowExW(0, L"BUTTON", L"改回 DPAPI 免密",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(20), S(146), S(124), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdMasterRemove)), hInst, nullptr);
        st->btnSave = CreateWindowExW(0, L"BUTTON", L"启用主密码",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            S(200), S(146), S(92), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdMasterSave)), hInst, nullptr);
        st->btnCancel = CreateWindowExW(0, L"BUTTON", L"取消",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(300), S(146), S(80), S(32), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdMasterCancel)), hInst, nullptr);

        for (HWND c : { st->editNew1, st->editNew2, st->btnRemove, st->btnSave, st->btnCancel })
        {
            SendMessageW(c, WM_SETFONT, reinterpret_cast<WPARAM>(st->font), TRUE);
            ApplyDarkControlTheme(c);
        }
        SetFocus(st->editNew1);
        return 0;
    }
    case WM_CTLCOLORSTATIC:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(214, 224, 240));
        SetBkColor(hdc, RGB(22, 26, 36));
        return reinterpret_cast<LRESULT>(st ? st->bgBrush : GetStockObject(BLACK_BRUSH));
    }
    case WM_CTLCOLOREDIT:
    {
        HDC hdc = reinterpret_cast<HDC>(wParam);
        SetTextColor(hdc, RGB(242, 247, 255));
        SetBkColor(hdc, RGB(34, 40, 54));
        return reinterpret_cast<LRESULT>(st ? st->editBrush : GetStockObject(BLACK_BRUSH));
    }
    case WM_ERASEBKGND:
    {
        if (st && st->bgBrush)
        {
            RECT rc{};
            GetClientRect(hwnd, &rc);
            FillRect(reinterpret_cast<HDC>(wParam), &rc, st->bgBrush);
            return 1;
        }
        break;
    }
    case WM_COMMAND:
    {
        if (!st) break;
        const int id = LOWORD(wParam);
        if (id == kIdMasterSave)
        {
            std::wstring p1 = ReadAndScrubEdit(st->editNew1, false);
            std::wstring p2 = ReadAndScrubEdit(st->editNew2, false);
            if (p1.size() < 4 || p1 != p2)
            {
                WipeStdWString(p1);
                WipeStdWString(p2);
                MessageBeep(MB_ICONWARNING);
                return 0;
            }
            if (!EnsureVaultUnlockedInteractive(hwnd))
            {
                WipeStdWString(p1);
                WipeStdWString(p2);
                return 0;
            }
            ScrubEditControl(st->editNew1);
            ScrubEditControl(st->editNew2);
            st->changed = VaultStore::Instance().SetMasterPassword(p1);
            WipeStdWString(p1);
            WipeStdWString(p2);
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        if (id == kIdMasterRemove)
        {
            if (EnsureVaultUnlockedInteractive(hwnd))
            {
                st->changed = VaultStore::Instance().RemoveMasterPassword();
                st->done = true;
                DestroyWindow(hwnd);
            }
            return 0;
        }
        if (id == kIdMasterCancel)
        {
            ScrubEditControl(st->editNew1);
            ScrubEditControl(st->editNew2);
            st->done = true;
            DestroyWindow(hwnd);
            return 0;
        }
        break;
    }
    case WM_CLOSE:
        if (st) { ScrubEditControl(st->editNew1); ScrubEditControl(st->editNew2); st->done = true; }
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        if (st)
        {
            ScrubEditControl(st->editNew1);
            ScrubEditControl(st->editNew2);
            if (st->font) { DeleteObject(st->font); st->font = nullptr; }
            if (st->bgBrush) { DeleteObject(st->bgBrush); st->bgBrush = nullptr; }
            if (st->editBrush) { DeleteObject(st->editBrush); st->editBrush = nullptr; }
            st->done = true;
        }
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

// ============================================================================
// 4. Managed MTA Worker for LoginMonitor, Context Capture & AutoTyper (Zero .detach())
// ============================================================================

struct AutoTypeJob
{
    bool pending = false;
    HWND targetHwnd = nullptr;
    std::wstring entryId;
    std::wstring targetKey;
    std::wstring username;
    SecureWString password;
    AutoTypeMode mode = AutoTypeMode::UsernameAndPassword;
    bool capsLockOn = false;
};

struct MonitorRuntime
{
    std::atomic<bool> running{ false };
    std::atomic<bool> cancelAutoType{ false };
    HWND mainUiHwnd = nullptr;
    HWINEVENTHOOK focusHook = nullptr;

    std::mutex workMutex;
    std::condition_variable workCv;
    HWND pendingFocusHwnd = nullptr;
    bool hasPendingFocus = false;
    std::chrono::steady_clock::time_point lastFocusEventAt{};

    // Managed context capture slot (replaces detached threads)
    HWND pendingCaptureHwnd = nullptr;
    uint64_t pendingCaptureGen = 0;
    bool hasPendingCapture = false;

    std::thread worker;

    // Managed single-slot AutoType worker (replaces detached threads)
    std::mutex typeMutex;
    std::condition_variable typeCv;
    AutoTypeJob pendingTypeJob;
    std::thread typeWorker;

    // Last resolved external window context
    std::mutex ctxMutex;
    ResolvedTarget lastCapturedTarget;
    uint64_t appliedCaptureGen = 0;

    // Active password field session tracking
    bool wasInPasswordField = false;
    ResolvedTarget activeLoginTarget;
    std::unordered_map<std::wstring, std::chrono::steady_clock::time_point> promptCooldown;
};

MonitorRuntime g_mon;

void CALLBACK FocusWinEventProc(
    HWINEVENTHOOK, DWORD event, HWND hwnd, LONG idObject, LONG, DWORD, DWORD)
{
    // Allow OBJID_CLIENT (0) and positive child object IDs (Chromium/Edge/Electron/QQ form controls)
    if (event != EVENT_OBJECT_FOCUS || !hwnd || (idObject != OBJID_CLIENT && idObject < 0)) return;
    if (!g_mon.running.load(std::memory_order_relaxed)) return;
    HWND root = GetAncestor(hwnd, GA_ROOT);
    if (!root || root == g_mon.mainUiHwnd || IsSystemShellWindow(root)) return;

    {
        std::lock_guard<std::mutex> lock(g_mon.workMutex);
        g_mon.pendingFocusHwnd = root;
        g_mon.hasPendingFocus = true;
        g_mon.lastFocusEventAt = std::chrono::steady_clock::now();
    }
    g_mon.workCv.notify_one();
}

void AutoTypeWorkerMain()
{
    while (g_mon.running.load(std::memory_order_acquire))
    {
        AutoTypeJob job;
        {
            std::unique_lock<std::mutex> lock(g_mon.typeMutex);
            g_mon.typeCv.wait(lock, []() {
                return !g_mon.running.load(std::memory_order_relaxed) || g_mon.pendingTypeJob.pending;
            });
            if (!g_mon.running.load(std::memory_order_relaxed)) break;
            job = std::move(g_mon.pendingTypeJob);
            g_mon.pendingTypeJob = AutoTypeJob{};
        }

        if (!job.pending) continue;
        if (!g_mon.running.load(std::memory_order_acquire))
        {
            job.password.Wipe();
            break;
        }
        g_mon.cancelAutoType.store(false, std::memory_order_release);

        // Wait cleanly for Spotlight close animation to settle before restoring target foreground
        for (int i = 0; i < 12 && g_mon.running.load(std::memory_order_acquire); ++i)
        {
            if (g_mon.cancelAutoType.load(std::memory_order_acquire)) break;
            if (!g_mon.mainUiHwnd || !IsWindowVisible(g_mon.mainUiHwnd)) break;
            Sleep(20);
        }
        Sleep(30);

        const AutoTypeResult res = PerformSecureAutoType(
            job.targetHwnd, job.targetKey, job.username, job.password, job.mode, false, &g_mon.cancelAutoType, job.capsLockOn ? 1 : 0);
        job.password.Wipe();

        if (res.success)
        {
            if (!job.entryId.empty() && job.mode != AutoTypeMode::UsernameOnly)
            {
                VaultStore::Instance().MarkEntryUsed(job.entryId);
            }
        }
        else if (!res.error.empty() && g_mon.running.load(std::memory_order_acquire))
        {
            llp::render::DynamicPill::ShowTransientPrompt(
                L"自动填充未完成：" + res.error,
                L"知道了",
                []() {},
                4200);
        }
    }
}

void EnqueueAutoTypeJob(
    HWND targetHwnd,
    const std::wstring& entryId,
    const std::wstring& targetKey,
    const std::wstring& username,
    SecureWString&& password,
    AutoTypeMode mode)
{
    if (!g_mon.running.load(std::memory_order_acquire)) return;
    g_mon.cancelAutoType.store(true, std::memory_order_release);
    {
        std::lock_guard<std::mutex> lock(g_mon.typeMutex);
        g_mon.pendingTypeJob.password.Wipe();
        g_mon.pendingTypeJob.pending = true;
        g_mon.pendingTypeJob.targetHwnd = targetHwnd;
        g_mon.pendingTypeJob.entryId = entryId;
        g_mon.pendingTypeJob.targetKey = targetKey;
        g_mon.pendingTypeJob.username = username;
        g_mon.pendingTypeJob.password = std::move(password);
        g_mon.pendingTypeJob.mode = mode;
        // Sample CapsLock on the UI thread (which owns a live Win32 message queue) so worker thread gets exact toggle state
        g_mon.pendingTypeJob.capsLockOn = (GetKeyState(VK_CAPITAL) & 1) != 0;
    }
    g_mon.typeCv.notify_one();
}

void MonitorWorkerMain()
{
    const HRESULT coHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    IUIAutomation* uia = nullptr;
    CoCreateInstance(CLSID_CUIAutomation, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&uia));

    while (g_mon.running.load(std::memory_order_acquire))
    {
        HWND captureHwnd = nullptr;
        uint64_t captureGen = 0;
        bool doCapture = false;

        HWND focusHwnd = nullptr;
        bool doFocus = false;

        {
            std::unique_lock<std::mutex> lock(g_mon.workMutex);
            g_mon.workCv.wait(lock, []() {
                return !g_mon.running.load(std::memory_order_relaxed) || g_mon.hasPendingCapture || g_mon.hasPendingFocus;
            });
            if (!g_mon.running.load(std::memory_order_relaxed)) break;

            // Prioritize Spotlight context capture immediately (no 120ms delay)
            if (g_mon.hasPendingCapture)
            {
                captureHwnd = g_mon.pendingCaptureHwnd;
                captureGen = g_mon.pendingCaptureGen;
                g_mon.hasPendingCapture = false;
                doCapture = true;
            }
            else if (g_mon.hasPendingFocus)
            {
                const auto waitUntil = g_mon.lastFocusEventAt + std::chrono::milliseconds(120);
                g_mon.workCv.wait_until(lock, waitUntil, []() {
                    return !g_mon.running.load(std::memory_order_relaxed) || g_mon.hasPendingCapture;
                });
                if (!g_mon.running.load(std::memory_order_relaxed)) break;
                if (g_mon.hasPendingCapture)
                {
                    captureHwnd = g_mon.pendingCaptureHwnd;
                    captureGen = g_mon.pendingCaptureGen;
                    g_mon.hasPendingCapture = false;
                    doCapture = true;
                }
                else
                {
                    focusHwnd = g_mon.pendingFocusHwnd;
                    g_mon.hasPendingFocus = false;
                    doFocus = true;
                }
            }
        }

        if (doCapture && captureHwnd && IsWindow(captureHwnd))
        {
            ResolvedTarget rt = ResolveWindowTarget(captureHwnd, 280);
            bool updated = false;
            {
                std::lock_guard<std::mutex> lock(g_mon.ctxMutex);
                if (captureGen >= g_mon.appliedCaptureGen)
                {
                    g_mon.appliedCaptureGen = captureGen;
                    g_mon.lastCapturedTarget = rt;
                    updated = true;
                }
            }
            if (updated && g_mon.mainUiHwnd && IsWindow(g_mon.mainUiHwnd))
            {
                PostMessageW(g_mon.mainUiHwnd, kMsgVaultContextUpdated, 0, 0);
            }
            continue;
        }

        if (!doFocus || !focusHwnd || !IsWindow(focusHwnd) || !uia) continue;

        bool isPasswordFocused = false;
        CONTROLTYPEID focusedControlType = 0;
        IUIAutomationElement* focusedEl = nullptr;
        if (SUCCEEDED(uia->GetFocusedElement(&focusedEl)) && focusedEl)
        {
            BOOL isPwd = FALSE;
            if (SUCCEEDED(focusedEl->get_CurrentIsPassword(&isPwd)) && isPwd)
            {
                isPasswordFocused = true;
            }
            focusedEl->get_CurrentControlType(&focusedControlType);
            focusedEl->Release();
        }

        if (isPasswordFocused)
        {
            ResolvedTarget rt = ResolveWindowTarget(focusHwnd, 340);
            if (rt.valid)
            {
                g_mon.wasInPasswordField = true;
                g_mon.activeLoginTarget = rt;
            }
        }
        else if (g_mon.wasInPasswordField)
        {
            // Reduce false positives: if user simply clicked/tabbed to another Edit box (e.g. fixing username),
            // do not nag yet; wait until leaving the input fields (button/navigation/window change).
            if (focusedControlType == UIA_EditControlTypeId && focusHwnd == g_mon.activeLoginTarget.hwnd)
            {
                continue;
            }

            g_mon.wasInPasswordField = false;
            const ResolvedTarget finished = g_mon.activeLoginTarget;
            g_mon.activeLoginTarget = ResolvedTarget{};

            if (finished.valid && !finished.targetKey.empty())
            {
                const auto now = std::chrono::steady_clock::now();
                auto it = g_mon.promptCooldown.find(finished.targetKey);
                const bool inCooldown = (it != g_mon.promptCooldown.end()) &&
                    (std::chrono::duration_cast<std::chrono::seconds>(now - it->second).count() < 180);

                if (!inCooldown)
                {
                    g_mon.promptCooldown[finished.targetKey] = now;
                    // Dedup works even while locked (non-sensitive targetKey set / one-shot DPAPI check)
                    if (!VaultStore::Instance().HasEntryForTarget(finished.targetKey))
                    {
                        const std::wstring keyCopy = finished.targetKey;
                        const std::wstring dispCopy = finished.displayName.empty() ? finished.targetKey : finished.displayName;
                        llp::render::DynamicPill::ShowTransientPrompt(
                            L"检测到 " + dispCopy + L" 登录，是否保存凭据？",
                            L"保存到密码库",
                            [keyCopy, dispCopy]() {
                                ShowSaveCredentialDialog(nullptr, keyCopy, dispCopy, L"");
                            },
                            8000);
                    }
                }
            }
        }
    }

    if (uia) uia->Release();
    if (SUCCEEDED(coHr)) CoUninitialize();
}

// ============================================================================
// 5. CommandRegistry Provider: `pw ` (Cross-Browser & App Vault Search)
// ============================================================================

class VaultSearchProvider final : public llp::core::ICommandProvider
{
public:
    llp::core::ProviderCategory Category() const override { return llp::core::ProviderCategory::Vault; }

    bool IsExclusivePrefix(const llp::core::QueryContext& ctx) const override
    {
        const std::wstring q = LowerW(TrimW(ctx.rawQuery));
        return ctx.isSpotlight && (q == L"pw" || q.rfind(L"pw ", 0) == 0 || q == L"vault" || q.rfind(L"vault ", 0) == 0);
    }

    bool Accepts(const llp::core::QueryContext& ctx) const override
    {
        return IsExclusivePrefix(ctx);
    }

    void Query(const llp::core::QueryContext& ctx, std::vector<llp::core::CommandCandidate>& out) override
    {
        if (!IsExclusivePrefix(ctx)) return;

        const std::wstring trimmed = TrimW(ctx.rawQuery);
        const std::wstring low = LowerW(trimmed);
        std::wstring arg;
        if (low.rfind(L"pw ", 0) == 0) arg = TrimW(trimmed.substr(3));
        else if (low.rfind(L"vault ", 0) == 0) arg = TrimW(trimmed.substr(6));
        const std::wstring argLower = LowerW(arg);

        auto& store = VaultStore::Instance();
        store.CheckIdleAutoLock(15);

        const ResolvedTarget captured = LoginMonitor::GetLastCapturedTarget();
        HWND targetHwnd = captured.hwnd ? captured.hwnd : ctx.targetExternalHwnd;
        if (IsSystemShellWindow(targetHwnd)) targetHwnd = nullptr;
        const std::wstring activeKey = captured.valid ? captured.targetKey : ctx.activeBrowserDomain;
        const std::wstring activeDisp = captured.valid ? captured.displayName : activeKey;

        if (argLower == L"lock")
        {
            llp::core::CommandCandidate r;
            r.uniqueId = L"cmd:vault:lock";
            r.category = llp::core::ProviderCategory::Vault;
            r.title = L"立即锁定本地密码库";
            r.subtitle = L"清除内存中的加密密钥与凭据 (SecureZeroMemory)";
            r.score = 62000;
            r.execute = [](const llp::core::QueryContext&, std::wstring& statusOut) {
                VaultStore::Instance().Lock();
                statusOut = L"密码库已锁定";
                return true;
            };
            out.push_back(std::move(r));
            return;
        }

        if (argLower == L"master" || argLower == L"config")
        {
            llp::core::CommandCandidate r;
            r.uniqueId = L"cmd:vault:master";
            r.category = llp::core::ProviderCategory::Vault;
            r.title = store.RequiresMasterPassword() ? L"修改或移除密码库主密码..." : L"设置密码库主密码 (PBKDF2 310k)...";
            r.subtitle = L"可在 Windows DPAPI 免密保护与主密码双重加密之间随时切换";
            r.score = 62000;
            r.execute = [](const llp::core::QueryContext& qctx, std::wstring& statusOut) {
                const bool ok = ShowSetMasterPasswordDialog(qctx.hostHwnd);
                statusOut = ok ? L"主密码安全设置已更新" : L"已取消";
                return ok;
            };
            out.push_back(std::move(r));
            return;
        }

        if (argLower == L"+" || argLower == L"add" || argLower == L"new")
        {
            llp::core::CommandCandidate r;
            r.uniqueId = L"cmd:vault:add";
            r.category = llp::core::ProviderCategory::Vault;
            r.title = activeKey.empty() ? L"新增网站或桌面应用凭据..." : (L"保存 " + activeDisp + L" 登录凭据...");
            r.subtitle = L"打开防截屏加密录入窗 (AES-256-GCM + DPAPI)";
            r.score = 62000;
            r.execute = [activeKey, activeDisp](const llp::core::QueryContext& qctx, std::wstring& statusOut) {
                const bool ok = ShowSaveCredentialDialog(qctx.hostHwnd, activeKey, activeDisp, L"");
                statusOut = ok ? L"凭据已加密保存" : L"已取消";
                return ok;
            };
            out.push_back(std::move(r));
            return;
        }

        if (!store.IsUnlocked())
        {
            if (!store.RequiresMasterPassword())
            {
                store.UnlockWithDpapi();
            }
            else
            {
                llp::core::CommandCandidate r;
                r.uniqueId = L"cmd:vault:unlock";
                r.category = llp::core::ProviderCategory::Vault;
                r.title = L"解锁加密密码库";
                r.subtitle = L"输入主密码解锁后将自动回到此列表";
                r.score = 62000;
                r.execute = [](const llp::core::QueryContext& qctx, std::wstring& statusOut) {
                    const bool ok = ShowMasterPasswordUnlockDialog(qctx.hostHwnd);
                    statusOut = ok ? L"密码库已解锁" : L"解锁取消或密码错误";
                    if (ok && g_mon.mainUiHwnd && IsWindow(g_mon.mainUiHwnd))
                    {
                        PostMessageW(g_mon.mainUiHwnd, kMsgVaultReopenSpotlight, 0, 0);
                    }
                    return ok;
                };
                out.push_back(std::move(r));
                return;
            }
        }

        const auto matches = store.Search(arg, activeKey);
        int rank = 0;
        for (const auto& m : matches)
        {
            if (rank >= 8) break;
            const bool isCurrentSite = !activeKey.empty() && LowerW(m.targetKey) == LowerW(activeKey);
            llp::core::CommandCandidate r;
            r.uniqueId = L"cmd:vault:entry:" + m.id;
            r.category = llp::core::ProviderCategory::Vault;
            r.title = (isCurrentSite ? L"★ " : L"") + m.displayName + (m.username.empty() ? L"" : (L" · " + m.username));
            r.subtitle = isCurrentSite
                ? (L"匹配当前窗口 (" + m.targetKey + L") · Enter 自动填充 · Ctrl+K 更多")
                : (m.targetKey + L" · Enter 自动填充 · Ctrl+K 仅填密码/账号");
            r.copyPayload = m.username;
            r.score = (isCurrentSite ? 65000 : 58000) - rank * 10;

            const std::wstring entryId = m.id;
            const std::wstring entryUser = m.username;
            const std::wstring entryTarget = m.targetKey;
            const std::wstring entryDisp = m.displayName;

            r.execute = [entryId, targetHwnd](const llp::core::QueryContext&, std::wstring& statusOut) {
                std::wstring u, tk;
                SecureWString p;
                if (!VaultStore::Instance().GetEntrySecret(entryId, u, p, &tk))
                {
                    statusOut = L"读取凭据失败";
                    return false;
                }
                EnqueueAutoTypeJob(targetHwnd, entryId, tk, u, std::move(p), AutoTypeMode::UsernameAndPassword);
                statusOut = L"正在安全自动填充...";
                return true;
            };

            r.secondaryActions.push_back({
                L"vault_pass_only",
                L"仅自动填充密码",
                L"Ctrl+K",
                [entryId, targetHwnd](const llp::core::QueryContext&, std::wstring& statusOut) {
                    std::wstring u, tk;
                    SecureWString p;
                    if (!VaultStore::Instance().GetEntrySecret(entryId, u, p, &tk)) return false;
                    EnqueueAutoTypeJob(targetHwnd, entryId, tk, u, std::move(p), AutoTypeMode::PasswordOnly);
                    statusOut = L"正在仅填充密码...";
                    return true;
                }
            });
            r.secondaryActions.push_back({
                L"vault_user_only",
                L"仅自动填充账号",
                L"",
                [entryId, entryUser, entryTarget, targetHwnd](const llp::core::QueryContext&, std::wstring& statusOut) {
                    // Never decrypt or touch password for UsernameOnly!
                    SecureWString emptyPwd;
                    EnqueueAutoTypeJob(targetHwnd, entryId, entryTarget, entryUser, std::move(emptyPwd), AutoTypeMode::UsernameOnly);
                    statusOut = L"正在仅填充账号...";
                    return true;
                }
            });
            r.secondaryActions.push_back({
                L"vault_delete",
                L"删除此凭据...",
                L"",
                [entryId, entryDisp, entryUser](const llp::core::QueryContext& qctx, std::wstring& statusOut) {
                    HostModalGuard guard(qctx.hostHwnd);
                    const std::wstring prompt = L"确认从本地加密密码库永久删除以下凭据？\n\n" + entryDisp +
                        (entryUser.empty() ? L"" : (L" (" + entryUser + L")"));
                    if (MessageBoxW(qctx.hostHwnd, prompt.c_str(), L"LightLaunchpad 密码库", MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
                    {
                        statusOut = L"已取消删除";
                        return false;
                    }
                    const bool ok = VaultStore::Instance().DeleteEntry(entryId);
                    statusOut = ok ? L"凭据已永久删除" : L"删除失败";
                    if (ok && g_mon.mainUiHwnd && IsWindow(g_mon.mainUiHwnd))
                    {
                        PostMessageW(g_mon.mainUiHwnd, kMsgVaultContextUpdated, 0, 0);
                    }
                    return ok;
                }
            });

            out.push_back(std::move(r));
            ++rank;
        }

        // Quick-add & master-password config entries
        llp::core::CommandCandidate addCmd;
        addCmd.uniqueId = L"cmd:vault:quickadd";
        addCmd.category = llp::core::ProviderCategory::Vault;
        addCmd.title = activeKey.empty() ? L"新增网站 / QQ / 邮箱登录凭据..." : (L"为 " + activeDisp + L" 新增登录凭据...");
        addCmd.subtitle = L"pw + 新增 · pw master 设置主密码 · pw lock 锁定密码库";
        addCmd.score = 50000;
        addCmd.execute = [activeKey, activeDisp](const llp::core::QueryContext& qctx, std::wstring& statusOut) {
            const bool ok = ShowSaveCredentialDialog(qctx.hostHwnd, activeKey, activeDisp, L"");
            statusOut = ok ? L"凭据已加密保存" : L"已取消";
            return ok;
        };
        out.push_back(std::move(addCmd));
    }
};

} // namespace

bool IsSystemShellWindow(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd)) return true;
    wchar_t cls[64]{};
    if (GetClassNameW(hwnd, cls, 64) <= 0) return false;
    return _wcsicmp(cls, L"Shell_TrayWnd") == 0
        || _wcsicmp(cls, L"Shell_SecondaryTrayWnd") == 0
        || _wcsicmp(cls, L"NotifyIconOverflowWindow") == 0
        || _wcsicmp(cls, L"Progman") == 0
        || _wcsicmp(cls, L"WorkerW") == 0
        || _wcsicmp(cls, L"TaskListThumbnailWnd") == 0;
}

void SetVaultModalDepthCallback(std::function<void(int delta)> cb)
{
    std::lock_guard<std::mutex> lock(g_modalCbMutex);
    g_modalDepthCb = std::move(cb);
}

bool EnsureVaultUnlockedInteractive(HWND ownerHwnd)
{
    auto& store = VaultStore::Instance();
    if (store.IsUnlocked()) return true;
    if (!store.RequiresMasterPassword()) return store.UnlockWithDpapi();
    return ShowMasterPasswordUnlockDialog(ownerHwnd);
}

bool ShowSaveCredentialDialog(
    HWND ownerHwnd,
    const std::wstring& defaultTargetKey,
    const std::wstring& defaultDisplayName,
    const std::wstring& defaultUsername)
{
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = SaveDialogWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kVaultSaveDlgClass;
        RegisterClassExW(&wc);
        registered = true;
    }

    HWND effectiveOwner = (ownerHwnd && IsWindow(ownerHwnd) && IsWindowVisible(ownerHwnd)) ? ownerHwnd : nullptr;
    HostModalGuard modalGuard(effectiveOwner);

    SaveDialogState st;
    st.defaultTarget = defaultTargetKey;
    st.defaultDisplay = defaultDisplayName;
    st.defaultUser = defaultUsername;

    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    const DWORD exStyle = WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    const RECT wr = ComputeCenteredWindowRect(effectiveOwner, 420, 256, style, exStyle, st.dpi);

    HWND dlg = CreateWindowExW(
        exStyle, kVaultSaveDlgClass, L"LightLaunchpad 加密密码库 · 保存凭据", style,
        wr.left, wr.top, wr.right - wr.left, wr.bottom - wr.top,
        effectiveOwner, nullptr, hInst, &st);
    if (!dlg) return false;

    SetForegroundWindow(dlg);
    MSG msg{};
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        const bool isOurs = (msg.hwnd == dlg || IsChild(dlg, msg.hwnd));
        if (isOurs)
        {
            if (HandleEditCtrlA(msg, dlg)) continue;
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
            {
                PostMessageW(dlg, WM_CLOSE, 0, 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
            {
                HWND foc = GetFocus();
                if (foc == st.btnCancel) { SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdBtnCancel, BN_CLICKED), 0); continue; }
                if (foc == st.btnGen) { SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdBtnGen, BN_CLICKED), 0); continue; }
                if (foc == st.btnEye) { SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdBtnEye, BN_CLICKED), 0); continue; }
                SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdBtnSave, BN_CLICKED), 0);
                continue;
            }
        }
        if (!IsDialogMessageW(dlg, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return st.accepted;
}

bool ShowMasterPasswordUnlockDialog(HWND ownerHwnd)
{
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = UnlockDialogWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kVaultUnlockDlgClass;
        RegisterClassExW(&wc);
        registered = true;
    }

    HWND effectiveOwner = (ownerHwnd && IsWindow(ownerHwnd) && IsWindowVisible(ownerHwnd)) ? ownerHwnd : nullptr;
    HostModalGuard modalGuard(effectiveOwner);

    UnlockDialogState st;
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    const DWORD exStyle = WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    const RECT wr = ComputeCenteredWindowRect(effectiveOwner, 396, 138, style, exStyle, st.dpi);

    HWND dlg = CreateWindowExW(
        exStyle, kVaultUnlockDlgClass, L"解锁 LightLaunchpad 密码库", style,
        wr.left, wr.top, wr.right - wr.left, wr.bottom - wr.top,
        effectiveOwner, nullptr, hInst, &st);
    if (!dlg) return false;

    SetForegroundWindow(dlg);
    MSG msg{};
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        const bool isOurs = (msg.hwnd == dlg || IsChild(dlg, msg.hwnd));
        if (isOurs)
        {
            if (HandleEditCtrlA(msg, dlg)) continue;
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
            {
                PostMessageW(dlg, WM_CLOSE, 0, 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
            {
                if (GetFocus() == st.btnCancel) SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdUnlockCancel, BN_CLICKED), 0);
                else SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdUnlockOk, BN_CLICKED), 0);
                continue;
            }
        }
        if (!IsDialogMessageW(dlg, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return st.unlocked;
}

bool ShowSetMasterPasswordDialog(HWND ownerHwnd)
{
    static bool registered = false;
    HINSTANCE hInst = GetModuleHandleW(nullptr);
    if (!registered)
    {
        WNDCLASSEXW wc{ sizeof(wc) };
        wc.lpfnWndProc = MasterDialogWndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kVaultMasterDlgClass;
        RegisterClassExW(&wc);
        registered = true;
    }

    HWND effectiveOwner = (ownerHwnd && IsWindow(ownerHwnd) && IsWindowVisible(ownerHwnd)) ? ownerHwnd : nullptr;
    HostModalGuard modalGuard(effectiveOwner);

    MasterDialogState st;
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_VISIBLE;
    const DWORD exStyle = WS_EX_TOPMOST | WS_EX_DLGMODALFRAME;
    const RECT wr = ComputeCenteredWindowRect(effectiveOwner, 400, 194, style, exStyle, st.dpi);

    HWND dlg = CreateWindowExW(
        exStyle, kVaultMasterDlgClass, L"LightLaunchpad 密码库 · 主密码安全设置", style,
        wr.left, wr.top, wr.right - wr.left, wr.bottom - wr.top,
        effectiveOwner, nullptr, hInst, &st);
    if (!dlg) return false;

    SetForegroundWindow(dlg);
    MSG msg{};
    while (!st.done && GetMessageW(&msg, nullptr, 0, 0) > 0)
    {
        const bool isOurs = (msg.hwnd == dlg || IsChild(dlg, msg.hwnd));
        if (isOurs)
        {
            if (HandleEditCtrlA(msg, dlg)) continue;
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_ESCAPE)
            {
                PostMessageW(dlg, WM_CLOSE, 0, 0);
                continue;
            }
            if (msg.message == WM_KEYDOWN && msg.wParam == VK_RETURN)
            {
                HWND foc = GetFocus();
                if (foc == st.btnCancel) SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdMasterCancel, BN_CLICKED), 0);
                else if (foc == st.btnRemove) SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdMasterRemove, BN_CLICKED), 0);
                else SendMessageW(dlg, WM_COMMAND, MAKEWPARAM(kIdMasterSave, BN_CLICKED), 0);
                continue;
            }
        }
        if (!IsDialogMessageW(dlg, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return st.changed;
}

void LoginMonitor::Start(HWND mainUiHwnd)
{
    if (g_mon.running.exchange(true)) return;
    g_mon.mainUiHwnd = mainUiHwnd;
    g_mon.worker = std::thread(MonitorWorkerMain);
    g_mon.typeWorker = std::thread(AutoTypeWorkerMain);
    g_mon.focusHook = SetWinEventHook(
        EVENT_OBJECT_FOCUS, EVENT_OBJECT_FOCUS,
        nullptr, FocusWinEventProc, 0, 0,
        WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

void LoginMonitor::Stop()
{
    if (!g_mon.running.exchange(false)) return;
    g_mon.cancelAutoType.store(true, std::memory_order_release);
    if (g_mon.focusHook)
    {
        UnhookWinEvent(g_mon.focusHook);
        g_mon.focusHook = nullptr;
    }
    g_mon.workCv.notify_all();
    g_mon.typeCv.notify_all();
    if (g_mon.worker.joinable()) g_mon.worker.join();
    if (g_mon.typeWorker.joinable()) g_mon.typeWorker.join();
    {
        std::lock_guard<std::mutex> lock(g_mon.typeMutex);
        g_mon.pendingTypeJob.password.Wipe();
        g_mon.pendingTypeJob = AutoTypeJob{};
    }
    VaultStore::Instance().Lock();
}

void LoginMonitor::CaptureContextBeforeSpotlight(HWND foregroundHwnd)
{
    if (!g_mon.running.load(std::memory_order_acquire)) return;
    if (!foregroundHwnd || !IsWindow(foregroundHwnd) || foregroundHwnd == g_mon.mainUiHwnd) return;
    HWND root = GetAncestor(foregroundHwnd, GA_ROOT);
    if (!root || root == g_mon.mainUiHwnd || IsSystemShellWindow(root)) return;

    {
        std::lock_guard<std::mutex> lock(g_mon.workMutex);
        g_mon.pendingCaptureHwnd = root;
        ++g_mon.pendingCaptureGen;
        g_mon.hasPendingCapture = true;
    }
    g_mon.workCv.notify_one();
}

ResolvedTarget LoginMonitor::GetLastCapturedTarget()
{
    std::lock_guard<std::mutex> lock(g_mon.ctxMutex);
    return g_mon.lastCapturedTarget;
}

std::unique_ptr<llp::core::ICommandProvider> CreateVaultSearchProvider()
{
    return std::make_unique<VaultSearchProvider>();
}

} // namespace llp::vault
