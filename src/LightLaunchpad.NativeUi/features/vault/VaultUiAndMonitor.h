#pragma once

#include "core/CommandRegistry.h"
#include "features/vault/BrowserDomainResolver.h"

#include <windows.h>

#include <functional>
#include <memory>
#include <string>

namespace llp::vault
{

// Custom messages posted to mainUiHwnd when async context resolution completes or vault unlocks.
constexpr UINT kMsgVaultContextUpdated = WM_APP + 81;
constexpr UINT kMsgVaultReopenSpotlight = WM_APP + 82;

// Returns true if hwnd belongs to Windows taskbar/desktop shell (Shell_TrayWnd, Progman, WorkerW, etc.)
// and must never be captured as an external Auto-Type target.
bool IsSystemShellWindow(HWND hwnd);

// Registers a host callback invoked with (+1 / -1) around modal Vault dialogs so Spotlight's
// g_modalDialogDepth stays synchronized and never triggers premature WA_INACTIVE hides.
void SetVaultModalDepthCallback(std::function<void(int delta)> cb);

// Background low-power login field monitor (EVENT_OBJECT_FOCUS + managed MTA UIA worker,
// 120ms coalescing slot, zero keylogging, zero detached threads).
class LoginMonitor
{
public:
    static void Start(HWND mainUiHwnd);
    static void Stop();

    // Queues an async context capture onto the managed worker thread (with generation counter)
    // and posts kMsgVaultContextUpdated to mainUiHwnd when done.
    static void CaptureContextBeforeSpotlight(HWND foregroundHwnd);
    static ResolvedTarget GetLastCapturedTarget();
};

// Native capture-protected (WDA_EXCLUDEFROMCAPTURE) Per-Monitor-DPI-aware modal dialogs.
bool ShowSaveCredentialDialog(
    HWND ownerHwnd,
    const std::wstring& defaultTargetKey,
    const std::wstring& defaultDisplayName,
    const std::wstring& defaultUsername);

bool ShowMasterPasswordUnlockDialog(HWND ownerHwnd);
bool ShowSetMasterPasswordDialog(HWND ownerHwnd);

// Ensures VaultStore is unlocked (DPAPI auto-unlock, or master-password prompt if configured).
bool EnsureVaultUnlockedInteractive(HWND ownerHwnd);

// Spotlight `pw ` provider registered into llp::core::CommandRegistry.
std::unique_ptr<llp::core::ICommandProvider> CreateVaultSearchProvider();

} // namespace llp::vault
