#Requires -Version 5.1
[CmdletBinding()]
param([string]$ExecutablePath = '')

$ErrorActionPreference = 'Stop'
$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
if ([string]::IsNullOrWhiteSpace($ExecutablePath)) {
    $ExecutablePath = Join-Path $llpRepoRoot 'artifacts\native-ui-llp015-dev\LightLaunchpad.NativeUi.exe'
}
$llpExecutable = (Resolve-Path -LiteralPath $ExecutablePath).ProviderPath
$llpExecutableInfo = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($llpExecutable)
if ($llpExecutableInfo.ProductVersion -notlike '*-dev+*') {
    throw 'Settings page behavior tests require a Development EXE and must not run against an installed Stable build.'
}
$llpTempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('lightlaunchpad-settings-pages-tests-' + [System.Guid]::NewGuid().ToString('N'))
$llpAppData = Join-Path $llpTempRoot 'appdata'
$llpLocalAppData = Join-Path $llpTempRoot 'localappdata'
$llpUserProfile = Join-Path $llpTempRoot 'profile'
$llpSettingsPath = Join-Path $llpAppData 'LightLaunchpad\settings.json'
$llpHistoryPath = Join-Path $llpAppData 'LightLaunchpad\search-history.json'
$llpRegistryTestId = [System.Guid]::NewGuid().ToString('N')
$llpStartupRegistrySubkey = "Software\LightLaunchpad\Tests\$llpRegistryTestId"
$llpStartupRegistryPsPath = "HKCU:\$llpStartupRegistrySubkey"
$llpProcess = $null
$llpConflictReservation = $null
$llpSettingsLock = $null
$llpHistoryLock = $null

function Assert-Equal {
    param([object]$Expected, [object]$Actual, [string]$Message)
    if ($Expected -ne $Actual) { throw "$Message Expected '$Expected', actual '$Actual'." }
}

function Assert-True {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw $Message }
}

Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;

namespace LightLaunchpad.SettingsPagesTests
{
    public sealed class ReservedHotkey : IDisposable
    {
        private static int nextId = 0x5B00;
        private readonly int id;
        private readonly uint key;
        private readonly Thread thread;
        private readonly ManualResetEvent ready = new ManualResetEvent(false);
        private uint threadId;
        private bool registered;

        [StructLayout(LayoutKind.Sequential)]
        private struct Message
        {
            public IntPtr window;
            public uint message;
            public UIntPtr wParam;
            public IntPtr lParam;
            public uint time;
            public int x;
            public int y;
            public uint privateData;
        }

        [DllImport("user32.dll")]
        private static extern bool RegisterHotKey(IntPtr window, int id, uint modifiers, uint key);
        [DllImport("user32.dll")]
        private static extern bool UnregisterHotKey(IntPtr window, int id);
        [DllImport("user32.dll")]
        private static extern int GetMessage(out Message message, IntPtr window, uint minimum, uint maximum);
        [DllImport("user32.dll")]
        private static extern bool PostThreadMessage(uint threadId, uint message, UIntPtr wParam, IntPtr lParam);
        [DllImport("kernel32.dll")]
        private static extern uint GetCurrentThreadId();

        private ReservedHotkey(uint key)
        {
            this.key = key;
            id = Interlocked.Increment(ref nextId);
            thread = new Thread(Run);
            thread.IsBackground = true;
            thread.Start();
            if (!ready.WaitOne(3000)) throw new InvalidOperationException("Hotkey reservation thread did not become ready.");
        }

        public static ReservedHotkey TryCreate(uint key)
        {
            ReservedHotkey reservation = new ReservedHotkey(key);
            if (reservation.registered) return reservation;
            reservation.Dispose();
            return null;
        }

        private void Run()
        {
            threadId = GetCurrentThreadId();
            registered = RegisterHotKey(IntPtr.Zero, id, 0x4007, key);
            ready.Set();
            if (!registered) return;
            Message message;
            while (GetMessage(out message, IntPtr.Zero, 0, 0) > 0) { }
            UnregisterHotKey(IntPtr.Zero, id);
        }

        public void Dispose()
        {
            if (thread.IsAlive)
            {
                PostThreadMessage(threadId, 0x0012, UIntPtr.Zero, IntPtr.Zero);
                if (!thread.Join(3000)) throw new InvalidOperationException("Hotkey reservation thread did not stop.");
            }
            ready.Dispose();
        }
    }

    public static class Windows
    {
        private delegate bool EnumWindowsCallback(IntPtr window, IntPtr parameter);
        [StructLayout(LayoutKind.Sequential)]
        private struct Rect { public int left, top, right, bottom; }
        [StructLayout(LayoutKind.Sequential)]
        private struct GuiThreadInfo
        {
            public uint size, flags;
            public IntPtr active, focus, capture, menuOwner, moveSize, caret;
            public Rect caretRect;
        }

        [DllImport("user32.dll")]
        private static extern bool EnumWindows(EnumWindowsCallback callback, IntPtr parameter);
        [DllImport("user32.dll")]
        private static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern int GetClassName(IntPtr window, StringBuilder className, int capacity);
        [DllImport("user32.dll")]
        public static extern IntPtr GetDlgItem(IntPtr parent, int controlId);
        [DllImport("user32.dll")]
        public static extern bool IsWindowVisible(IntPtr window);
        [DllImport("user32.dll")]
        private static extern int GetWindowLong(IntPtr window, int index);
        [DllImport("user32.dll")]
        public static extern int GetDlgCtrlID(IntPtr window);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wParam, StringBuilder lParam);
        [DllImport("user32.dll", CharSet = CharSet.Unicode)]
        private static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wParam, string lParam);
        [DllImport("user32.dll")]
        private static extern IntPtr SendMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")]
        private static extern bool PostMessage(IntPtr window, uint message, IntPtr wParam, IntPtr lParam);
        [DllImport("user32.dll")]
        private static extern bool GetGUIThreadInfo(uint threadId, ref GuiThreadInfo info);
        [DllImport("user32.dll")]
        private static extern bool AttachThreadInput(uint source, uint target, bool attach);
        [DllImport("user32.dll")]
        private static extern IntPtr SetFocus(IntPtr window);
        [DllImport("kernel32.dll")]
        private static extern uint GetCurrentThreadId();

        public static IntPtr FindWindow(int processId, string className, bool prefix)
        {
            IntPtr found = IntPtr.Zero;
            EnumWindows(delegate(IntPtr window, IntPtr parameter)
            {
                uint owner;
                GetWindowThreadProcessId(window, out owner);
                if (owner != (uint)processId) return true;
                string actual = ClassName(window);
                if (prefix ? actual.StartsWith(className, StringComparison.Ordinal) : actual == className)
                {
                    found = window;
                    return false;
                }
                return true;
            }, IntPtr.Zero);
            return found;
        }

        public static string ClassName(IntPtr window)
        {
            StringBuilder name = new StringBuilder(256);
            GetClassName(window, name, name.Capacity);
            return name.ToString();
        }

        public static void Command(IntPtr parent, int id)
        {
            SendMessage(parent, 0x0111, new IntPtr(id), IntPtr.Zero);
        }

        public static void Notify(IntPtr parent, int id, int notification)
        {
            SendMessage(parent, 0x0111, new IntPtr(id | (notification << 16)), GetDlgItem(parent, id));
        }

        public static void Click(IntPtr parent, int id)
        {
            SendMessage(GetDlgItem(parent, id), 0x00F5, IntPtr.Zero, IntPtr.Zero);
        }

        public static void PostClick(IntPtr parent, int id)
        {
            if (!PostMessage(GetDlgItem(parent, id), 0x00F5, IntPtr.Zero, IntPtr.Zero)) throw new InvalidOperationException("Cannot queue settings button click.");
        }

        public static bool Checked(IntPtr parent, int id)
        {
            return SendMessage(GetDlgItem(parent, id), 0x00F0, IntPtr.Zero, IntPtr.Zero).ToInt32() == 1;
        }

        public static void SetChecked(IntPtr parent, int id, bool value)
        {
            SendMessage(GetDlgItem(parent, id), 0x00F1, new IntPtr(value ? 1 : 0), IntPtr.Zero);
        }

        public static void SetText(IntPtr parent, int id, string value)
        {
            SendMessage(GetDlgItem(parent, id), 0x000C, IntPtr.Zero, value);
        }

        public static string Text(IntPtr window)
        {
            int length = SendMessage(window, 0x000E, IntPtr.Zero, IntPtr.Zero).ToInt32();
            StringBuilder value = new StringBuilder(length + 1);
            SendMessage(window, 0x000D, new IntPtr(value.Capacity), value);
            return value.ToString();
        }

        public static void Category(IntPtr parent, int index)
        {
            SendMessage(GetDlgItem(parent, 3030), 0x0186, new IntPtr(index), IntPtr.Zero);
            Notify(parent, 3030, 1);
        }

        public static int CategoryIndex(IntPtr parent)
        {
            return SendMessage(GetDlgItem(parent, 3030), 0x0188, IntPtr.Zero, IntPtr.Zero).ToInt32();
        }

        public static int CategoryCount(IntPtr parent)
        {
            return SendMessage(GetDlgItem(parent, 3030), 0x018B, IntPtr.Zero, IntPtr.Zero).ToInt32();
        }

        public static string CategoryText(IntPtr parent, int index)
        {
            StringBuilder value = new StringBuilder(256);
            SendMessage(GetDlgItem(parent, 3030), 0x0189, new IntPtr(index), value);
            return value.ToString();
        }

        public static bool CategoryNotifies(IntPtr parent)
        {
            return (GetWindowLong(GetDlgItem(parent, 3030), -16) & 1) != 0;
        }

        public static void Combo(IntPtr parent, int id, int index)
        {
            SendMessage(GetDlgItem(parent, id), 0x014E, new IntPtr(index), IntPtr.Zero);
            Notify(parent, id, 1);
        }

        public static IntPtr Focus(IntPtr parent)
        {
            uint owner;
            uint thread = GetWindowThreadProcessId(parent, out owner);
            GuiThreadInfo info = new GuiThreadInfo();
            info.size = (uint)Marshal.SizeOf(info);
            if (!GetGUIThreadInfo(thread, ref info)) throw new InvalidOperationException("Cannot read settings keyboard focus.");
            return info.focus;
        }

        public static void FocusControl(IntPtr parent, int id)
        {
            uint owner;
            uint target = GetWindowThreadProcessId(parent, out owner);
            uint source = GetCurrentThreadId();
            if (!AttachThreadInput(source, target, true)) throw new InvalidOperationException("Cannot attach to isolated settings input queue.");
            try { SetFocus(GetDlgItem(parent, id)); }
            finally { AttachThreadInput(source, target, false); }
        }

        public static void Tab(IntPtr control)
        {
            if (!PostMessage(control, 0x0100, new IntPtr(9), IntPtr.Zero)) throw new InvalidOperationException("Cannot queue settings Tab key.");
            PostMessage(control, 0x0101, new IntPtr(9), IntPtr.Zero);
        }

        public static void Close(IntPtr window)
        {
            PostMessage(window, 0x0010, IntPtr.Zero, IntPtr.Zero);
        }
    }
}
'@

function Wait-ForWindow {
    param([string]$ClassName, [bool]$Prefix = $false, [bool]$Absent = $false)
    $llpDeadline = [DateTime]::UtcNow.AddSeconds(8)
    do {
        $llpWindow = [LightLaunchpad.SettingsPagesTests.Windows]::FindWindow($llpProcess.Id, $ClassName, $Prefix)
        if (($llpWindow -eq [IntPtr]::Zero) -eq $Absent) { return $llpWindow }
        if ($llpProcess.HasExited) { throw "Settings test EXE exited while waiting for $ClassName." }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $llpDeadline)
    throw "Timed out waiting for $ClassName (absent=$Absent)."
}

function Start-IsolatedProcess {
    $llpPriorAppData = $env:APPDATA
    $llpPriorLocalAppData = $env:LOCALAPPDATA
    $llpPriorUserProfile = $env:USERPROFILE
    try {
        $env:APPDATA = $llpAppData
        $env:LOCALAPPDATA = $llpLocalAppData
        $env:USERPROFILE = $llpUserProfile
        return Start-Process -FilePath $llpExecutable -ArgumentList @(
            '--diagnostics-log-file', (Join-Path $llpTempRoot 'settings.log'),
            '--startup-registry-subkey', $llpStartupRegistrySubkey
        ) -PassThru -WindowStyle Hidden -WorkingDirectory $llpUserProfile
    }
    finally {
        $env:APPDATA = $llpPriorAppData
        $env:LOCALAPPDATA = $llpPriorLocalAppData
        $env:USERPROFILE = $llpPriorUserProfile
    }
}

function Stop-IsolatedProcess {
    if (-not $llpProcess -or $llpProcess.HasExited) { return }
    Assert-Equal $llpExecutable $llpProcess.MainModule.FileName 'Refusing to stop a process outside the tested Development EXE.'
    $llpMainWindow = [LightLaunchpad.SettingsPagesTests.Windows]::FindWindow($llpProcess.Id, 'LightLaunchpadNativeUiWindow.development.', $true)
    if ($llpMainWindow -ne [IntPtr]::Zero) { [LightLaunchpad.SettingsPagesTests.Windows]::Close($llpMainWindow) }
    if (-not $llpProcess.WaitForExit(3000)) {
        Stop-Process -Id $llpProcess.Id -Force
        $llpProcess.WaitForExit()
    }
}

function Read-Settings { Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8 | ConvertFrom-Json }

function Assert-ProtectedStartup {
    Assert-Equal $llpActualStartupBefore ([string](Get-ItemProperty -LiteralPath 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run').LightLaunchpad) 'The real LightLaunchpad startup value changed.'
}

function Assert-VisiblePage {
    param([int]$Page)
    Assert-Equal $Page ([LightLaunchpad.SettingsPagesTests.Windows]::CategoryIndex($llpSettingsWindow)) 'Settings category selection is incorrect.'
    foreach ($llpGroup in $llpPageControls.GetEnumerator()) {
        foreach ($llpId in $llpGroup.Value) {
            Assert-Equal ($llpGroup.Key -eq $Page) ([LightLaunchpad.SettingsPagesTests.Windows]::IsWindowVisible([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, $llpId))) "Control $llpId is visible on the wrong settings page."
        }
    }
    foreach ($llpId in @(3030, 3031, 3011, 3012, 3013)) {
        Assert-True ([LightLaunchpad.SettingsPagesTests.Windows]::IsWindowVisible([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, $llpId))) "Shared control $llpId disappeared on page $Page."
    }
}

function Assert-StatusContains {
    param([string]$Text)
    $llpStatus = [LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3031))
    Assert-True ($llpStatus.IndexOf($Text, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) "Visible settings feedback did not contain '$Text': $llpStatus"
}

function Wait-ForStatus {
    param([string]$Text)
    $llpDeadline = [DateTime]::UtcNow.AddSeconds(8)
    do {
        $llpStatus = [LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3031))
        if ($llpStatus.IndexOf($Text, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) { return }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $llpDeadline)
    throw "Settings did not report '$Text': $llpStatus"
}

function Confirm-ClearHistory {
    param([bool]$Confirm = $true)
    [LightLaunchpad.SettingsPagesTests.Windows]::PostClick($llpSettingsWindow, 3036)
    $llpConfirmation = Wait-ForWindow -ClassName '#32770'
    Assert-Equal 'Clear launch history' ([LightLaunchpad.SettingsPagesTests.Windows]::Text($llpConfirmation)) 'Unexpected modal appeared instead of history-clear confirmation.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpConfirmation, $(if ($Confirm) { 6 } else { 7 }))
    Wait-ForWindow -ClassName '#32770' -Absent $true | Out-Null
}

$llpPageControls = @{
    0 = @(3004, 3005, 3010)
    1 = @(3002, 3014, 3033, 3034, 3036)
    2 = @(3006, 3007, 3035)
    3 = @(3001, 3032, 3003, 3008, 3009)
    4 = @(3015)
}

try {
    $llpActualStartupBefore = [string](Get-ItemProperty -LiteralPath 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run').LightLaunchpad
    Assert-True (-not [string]::IsNullOrEmpty($llpActualStartupBefore)) 'The protected LightLaunchpad Run baseline is missing; refusing to start the test.'
    $llpExistingSameExe = @(Get-Process -Name 'LightLaunchpad.NativeUi' -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq $llpExecutable })
    Assert-Equal 0 $llpExistingSameExe.Count 'The tested EXE is already running; run settings GUI tests sequentially.'
    foreach ($llpDirectory in @((Split-Path -Parent $llpSettingsPath), $llpLocalAppData, $llpUserProfile)) {
        New-Item -ItemType Directory -Path $llpDirectory -Force | Out-Null
    }
    $llpLaunchpadFolder = Join-Path $llpUserProfile 'Launchpad'
    New-Item -ItemType Directory -Path $llpLaunchpadFolder | Out-Null
    $llpSettings = [ordered]@{
        SchemaVersion = 2
        LaunchpadFolder = $llpLaunchpadFolder
        Hotkey = 'Ctrl+Alt+Shift+9'
        DisplayMode = 'Spotlight'
        Language = 'English'
        StartWithWindows = $false
        ResetSearchOnOpen = $true
        ShowRecentAndFavorites = $true
        TrackLaunchHistory = $true
        ReduceMotion = $false
        LastSettingsPage = 0
    } | ConvertTo-Json
    [System.IO.File]::WriteAllText($llpSettingsPath, $llpSettings, [System.Text.UTF8Encoding]::new($false))
    $llpSeededHistory = [ordered]@{
        SchemaVersion = 1
        Items = @(
            @{ StableId = 'settings-page-favorite'; LaunchCount = 17; LastLaunchedUnixMilliseconds = 1234567890; Favorite = $true },
            @{ StableId = 'settings-page-recent'; LaunchCount = 5; LastLaunchedUnixMilliseconds = 1234567891; Favorite = $false }
        )
    } | ConvertTo-Json -Depth 4
    [System.IO.File]::WriteAllText($llpHistoryPath, $llpSeededHistory, [System.Text.UTF8Encoding]::new($false))
    Write-Output "Settings pages EXE: $llpExecutable"
    Write-Output "Build identity: $($llpExecutableInfo.ProductVersion); channel=development; SHA256=$((Get-FileHash -LiteralPath $llpExecutable -Algorithm SHA256).Hash)"
    $llpProcess = Start-IsolatedProcess
    $llpMainWindow = Wait-ForWindow -ClassName 'LightLaunchpadNativeUiWindow.development.' -Prefix $true
    [LightLaunchpad.SettingsPagesTests.Windows]::Command($llpMainWindow, 1004)
    $llpSettingsWindow = Wait-ForWindow -ClassName 'LightLaunchpadNativeSettingsWindow'
    foreach ($llpId in @(3001, 3002, 3003, 3004, 3005, 3006, 3007, 3008, 3009, 3010, 3011, 3012, 3013, 3014, 3015, 3030, 3031, 3032, 3033, 3034, 3035, 3036)) {
        Assert-True ([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, $llpId) -ne [IntPtr]::Zero) "Required settings control $llpId is absent."
    }
    Assert-Equal 'ListBox' ([LightLaunchpad.SettingsPagesTests.Windows]::ClassName([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3030))) 'Settings categories are not a native LISTBOX.'
    Assert-True ([LightLaunchpad.SettingsPagesTests.Windows]::CategoryNotifies($llpSettingsWindow)) 'Settings category list lacks LBS_NOTIFY.'
    Assert-Equal 'Static' ([LightLaunchpad.SettingsPagesTests.Windows]::ClassName([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3031))) 'Always-visible settings feedback is not a STATIC.'
    Assert-Equal 5 ([LightLaunchpad.SettingsPagesTests.Windows]::CategoryCount($llpSettingsWindow)) 'Settings does not expose exactly five categories.'
    $llpCategoryKeywords = @('General', 'Search', 'Appearance', 'Apps', 'Advanced')
    for ($llpPage = 0; $llpPage -lt 5; $llpPage++) {
        Assert-True ([LightLaunchpad.SettingsPagesTests.Windows]::CategoryText($llpSettingsWindow, $llpPage).Contains($llpCategoryKeywords[$llpPage])) "Settings category $llpPage is in the wrong order."
        [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, $llpPage)
        Assert-VisiblePage $llpPage
        Assert-Equal $llpPage ([int](Read-Settings).LastSettingsPage) 'Category navigation did not persist LastSettingsPage.'
    }
    Write-Output 'PASS SettingsPages_OnlyActiveCategoryAndSharedFeedbackAreVisible'

    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 3)
    [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, 3013)
    Wait-ForWindow -ClassName 'LightLaunchpadNativeSettingsWindow' -Absent $true | Out-Null
    [LightLaunchpad.SettingsPagesTests.Windows]::Command($llpMainWindow, 1004)
    $llpSettingsWindow = Wait-ForWindow -ClassName 'LightLaunchpadNativeSettingsWindow'
    Assert-VisiblePage 3
    Stop-IsolatedProcess
    $llpProcess = Start-IsolatedProcess
    $llpMainWindow = Wait-ForWindow -ClassName 'LightLaunchpadNativeUiWindow.development.' -Prefix $true
    [LightLaunchpad.SettingsPagesTests.Windows]::Command($llpMainWindow, 1004)
    $llpSettingsWindow = Wait-ForWindow -ClassName 'LightLaunchpadNativeSettingsWindow'
    Assert-VisiblePage 3
    Write-Output 'PASS SettingsPages_LastCategoryRestoredOnReopenAndProcessRestart'

    foreach ($llpToggle in @(
        @{ Page = 1; Id = 3014; Property = 'ResetSearchOnOpen' },
        @{ Page = 1; Id = 3033; Property = 'ShowRecentAndFavorites' },
        @{ Page = 1; Id = 3034; Property = 'TrackLaunchHistory' },
        @{ Page = 2; Id = 3035; Property = 'ReduceMotion' },
        @{ Page = 0; Id = 3010; Property = 'StartWithWindows' }
    )) {
        [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, $llpToggle.Page)
        $llpOriginal = [bool](Read-Settings).($llpToggle.Property)
        [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, $llpToggle.Id)
        Assert-Equal (-not $llpOriginal) ([bool](Read-Settings).($llpToggle.Property)) "Checkbox $($llpToggle.Property) did not save immediately."
        Assert-Equal (-not $llpOriginal) ([LightLaunchpad.SettingsPagesTests.Windows]::Checked($llpSettingsWindow, $llpToggle.Id)) 'Saved checkbox state differs from its control.'
        [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, $llpToggle.Id)
        Assert-Equal $llpOriginal ([bool](Read-Settings).($llpToggle.Property)) "Checkbox $($llpToggle.Property) did not restore immediately."
        Assert-ProtectedStartup
    }
    Write-Output 'PASS SettingsPages_CheckboxesSaveImmediatelyWithoutApply'

    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 0)
    [LightLaunchpad.SettingsPagesTests.Windows]::Combo($llpSettingsWindow, 3004, 0)
    Assert-Equal 'Launchpad' ([string](Read-Settings).DisplayMode) 'Open mode combo did not save immediately.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Combo($llpSettingsWindow, 3004, 1)
    Assert-Equal 'Spotlight' ([string](Read-Settings).DisplayMode) 'Open mode combo did not restore immediately.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Combo($llpSettingsWindow, 3005, 1)
    Assert-Equal 'Chinese' ([string](Read-Settings).Language) 'Language combo did not save immediately.'
    Assert-True ([LightLaunchpad.SettingsPagesTests.Windows]::Text($llpSettingsWindow).Contains(([string][char]0x8bbe + [char]0x7f6e))) 'Language switch did not update settings text immediately.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Combo($llpSettingsWindow, 3005, 0)
    Assert-Equal 'English' ([string](Read-Settings).Language) 'Language combo did not restore immediately.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 3)
    [LightLaunchpad.SettingsPagesTests.Windows]::Combo($llpSettingsWindow, 3003, 2)
    Assert-Equal 'Large' ([string](Read-Settings).IconSize) 'Icon size combo did not save immediately.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Combo($llpSettingsWindow, 3003, 1)
    Assert-Equal 'Medium' ([string](Read-Settings).IconSize) 'Icon size combo did not restore immediately.'
    Write-Output 'PASS SettingsPages_CombosSaveAndLanguageUpdatesImmediately'

    foreach ($llpField in @(
        @{ Page = 2; Id = 3006; Property = 'SpotlightWidth'; Valid = '1000'; Invalid = @('', 'abc', '720px', '519', '1601', '720.5', 'NaN', '1e3', '0x400') },
        @{ Page = 2; Id = 3007; Property = 'SpotlightHeight'; Valid = '700'; Invalid = @('419', '1001', '600.5') },
        @{ Page = 3; Id = 3008; Property = 'AppSpacing'; Valid = '12'; Invalid = @('-1', '29', '2.5') },
        @{ Page = 3; Id = 3009; Property = 'WheelSensitivity'; Valid = '1.5'; Invalid = @('NaN', 'Infinity', '1.0x', '0.49', '3.01') }
    )) {
        [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, $llpField.Page)
        $llpOriginalText = [LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, $llpField.Id))
        $llpBeforeInvalid = Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8
        foreach ($llpInvalid in $llpField.Invalid) {
            [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, $llpField.Id, $llpInvalid)
            [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, $llpField.Id, 0x0200)
            Assert-Equal $llpBeforeInvalid (Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8) "Invalid $($llpField.Property) blur changed persisted settings."
            Assert-Equal $llpInvalid ([LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, $llpField.Id))) 'Invalid input did not remain editable.'
            Assert-StatusContains 'not saved'
        }
        [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, $llpField.Id, $llpField.Valid)
        [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, $llpField.Id, 0x0200)
        Assert-Equal ([double]$llpField.Valid) ([double](Read-Settings).($llpField.Property)) 'Valid numeric blur did not save immediately.'
        [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, $llpField.Id, $llpOriginalText)
        [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, $llpField.Id, 0x0200)
    }
    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 2)
    $llpBeforeInvalid = Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3006, 'invalid')
    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 3)
    Assert-VisiblePage 2
    Assert-Equal 3006 ([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgCtrlID([LightLaunchpad.SettingsPagesTests.Windows]::Focus($llpSettingsWindow))) 'Blocked category change did not focus the visible invalid field.'
    Assert-Equal $llpBeforeInvalid (Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8) 'Blocked category change persisted an invalid draft or new page.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, 3035)
    Assert-Equal $llpBeforeInvalid (Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8) 'An immediate checkbox change bypassed validation of another field.'
    [LightLaunchpad.SettingsPagesTests.Windows]::SetChecked($llpSettingsWindow, 3035, $false)
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3006, '980')
    [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, 3006, 0x0200)
    Write-Output 'PASS SettingsPages_NumericBlurValidatesAllFieldsBeforeSaving'

    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 3)
    $llpFolderBeforeInvalid = Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8
    $llpFolderCatalogPath = [string](Read-Settings).LaunchpadFolder
    Assert-True (Test-Path -LiteralPath $llpFolderCatalogPath -PathType Container) 'Folder validation requires the existing isolated catalog directory.'
    Assert-True (Test-Path -LiteralPath $llpExecutable -PathType Leaf) 'Folder validation requires an existing actual Development EXE as its nondirectory case.'
    foreach ($llpInvalidFolder in @(
        ($llpFolderCatalogPath + '\<bad>'),
        ($llpFolderCatalogPath + '\bad|folder'),
        ($llpFolderCatalogPath + '\bad"folder'),
        ($llpFolderCatalogPath + '\bad?folder'),
        ($llpFolderCatalogPath + '\bad*folder'),
        ($llpFolderCatalogPath + '\bad:folder'),
        ($llpFolderCatalogPath + '\CON'),
        ($llpFolderCatalogPath + '\COM1.txt'),
        $llpExecutable,
        ($llpExecutable + '\child')
    )) {
        [LightLaunchpad.SettingsPagesTests.Windows]::FocusControl($llpSettingsWindow, 3008)
        [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3001, $llpInvalidFolder)
        [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, 3001, 0x0200)
        Assert-Equal $llpFolderBeforeInvalid (Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8) 'Invalid folder blur changed persisted settings.'
        Assert-Equal $llpFolderCatalogPath ([string](Read-Settings).LaunchpadFolder) 'Invalid folder blur switched the configured catalog path.'
        Assert-Equal $llpInvalidFolder ([LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3001))) 'Invalid folder draft did not remain editable.'
        Assert-VisiblePage 3
        Assert-Equal 3001 ([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgCtrlID([LightLaunchpad.SettingsPagesTests.Windows]::Focus($llpSettingsWindow))) 'Invalid folder blur did not focus the visible folder draft.'
        Assert-StatusContains 'not saved'
    }
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3001, $llpFolderCatalogPath)
    [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, 3001, 0x0200)
    Assert-Equal $llpFolderCatalogPath ([string](Read-Settings).LaunchpadFolder) 'Corrected existing folder did not save immediately.'
    Assert-Equal $llpFolderCatalogPath ([LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3001))) 'Corrected folder draft differs from the saved catalog path.'
    Assert-StatusContains 'Settings saved'
    foreach ($llpNewFolderCase in @(
        @{ Draft = (Join-Path $llpUserProfile 'New Folder Validation\Nested'); Expected = (Join-Path $llpUserProfile 'New Folder Validation\Nested') },
        @{ Draft = 'Relative Folder Validation\Nested'; Expected = (Join-Path $llpUserProfile 'Relative Folder Validation\Nested') }
    )) {
        Assert-Equal $false (Test-Path -LiteralPath $llpNewFolderCase.Expected) 'New-folder regression requires a path that does not already exist.'
        [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3001, $llpNewFolderCase.Draft)
        [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, 3001, 0x0200)
        Assert-Equal $llpNewFolderCase.Expected ([string](Read-Settings).LaunchpadFolder) 'Valid new folder did not persist its absolute path immediately before catalog creation.'
        Assert-Equal $llpNewFolderCase.Expected ([LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3001))) 'Saved new-folder draft did not show its resolved absolute path.'
        Assert-StatusContains 'Settings saved'
        $llpFolderCreateDeadline = [DateTime]::UtcNow.AddSeconds(8)
        do {
            if (Test-Path -LiteralPath $llpNewFolderCase.Expected -PathType Container) { break }
            Start-Sleep -Milliseconds 25
        } while ([DateTime]::UtcNow -lt $llpFolderCreateDeadline)
        Assert-True (Test-Path -LiteralPath $llpNewFolderCase.Expected -PathType Container) 'Catalog did not asynchronously create the saved new nested folder.'
    }
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3001, '')
    [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, 3001, 0x0200)
    Assert-Equal $llpFolderCatalogPath ([string](Read-Settings).LaunchpadFolder) 'Empty folder did not restore the isolated default folder before later settings gates.'
    Assert-Equal $llpFolderCatalogPath ([LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3001))) 'Empty-folder normalization did not show the restored default folder.'
    Assert-StatusContains 'Settings saved'
    Write-Output 'PASS SettingsPages_FolderBlurRejectsInvalidNamesAndFilesBeforeSaving'

    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 1)
    $llpConflictReservation = [LightLaunchpad.SettingsPagesTests.ReservedHotkey]::TryCreate([uint32][char]'8')
    Assert-True ($null -ne $llpConflictReservation) 'Cannot reserve a conflicting candidate hotkey.'
    $llpBeforeConflict = Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3002, 'Ctrl+Alt+Shift+8')
    [LightLaunchpad.SettingsPagesTests.Windows]::Notify($llpSettingsWindow, 3002, 0x0200)
    Assert-Equal $llpBeforeConflict (Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8) 'Immediate hotkey conflict changed persisted settings.'
    Assert-Equal 'Ctrl+Alt+Shift+9' ([LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3002))) 'Immediate hotkey conflict did not restore the prior control.'
    Assert-StatusContains 'conflict'
    $llpPriorProbe = [LightLaunchpad.SettingsPagesTests.ReservedHotkey]::TryCreate([uint32][char]'9')
    if ($llpPriorProbe) {
        $llpPriorProbe.Dispose()
        throw 'Immediate hotkey conflict released the prior working registration.'
    }
    $llpConflictReservation.Dispose()
    $llpConflictReservation = $null
    Write-Output 'PASS SettingsPages_ImmediateHotkeyConflictRetainsPriorRegistration'

    $llpBeforeWriteFailure = Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8
    $llpSettingsLock = [System.IO.File]::Open($llpSettingsPath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::Read)
    [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, 3033)
    Assert-Equal $llpBeforeWriteFailure (Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8) 'Immediate write failure changed persisted settings.'
    Assert-Equal $true ([LightLaunchpad.SettingsPagesTests.Windows]::Checked($llpSettingsWindow, 3033)) 'Immediate write failure did not restore the checkbox.'
    Assert-StatusContains 'write failed'
    Assert-StatusContains 'kept'
    Assert-Equal $false (Test-Path -LiteralPath "$llpSettingsPath.tmp") 'Immediate write failure left a temporary settings file.'
    $llpSettingsLock.Dispose()
    $llpSettingsLock = $null
    [LightLaunchpad.SettingsPagesTests.Windows]::SetChecked($llpSettingsWindow, 3033, $false)
    [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, 3012)
    Assert-Equal $false ([bool](Read-Settings).ShowRecentAndFavorites) 'Apply did not save a retried valid draft after the write obstruction was removed.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, 3033)
    Assert-Equal $true ([bool](Read-Settings).ShowRecentAndFavorites) 'Immediate save did not recover after a failed write.'
    Assert-ProtectedStartup
    Write-Output 'PASS SettingsPages_WriteFailureRestoresStateAndApplyCanRetry'

    $llpDeadline = [DateTime]::UtcNow.AddSeconds(8)
    do {
        [LightLaunchpad.SettingsPagesTests.Windows]::Click($llpSettingsWindow, 3012)
        $llpDiagnostics = [LightLaunchpad.SettingsPagesTests.Windows]::Text([LightLaunchpad.SettingsPagesTests.Windows]::GetDlgItem($llpSettingsWindow, 3015))
        if ($llpDiagnostics.Contains('Local usage history loaded with catalog snapshot.')) { break }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $llpDeadline)
    Assert-True ($llpDiagnostics.Contains('Local usage history loaded with catalog snapshot.')) 'Opening cold tray Settings did not load the existing local history.'
    $llpHistoryBeforeClear = Get-Content -LiteralPath $llpHistoryPath -Raw -Encoding UTF8
    Confirm-ClearHistory -Confirm $false
    Assert-Equal $llpHistoryBeforeClear (Get-Content -LiteralPath $llpHistoryPath -Raw -Encoding UTF8) 'Declining history-clear confirmation changed history.'
    $llpHistoryLock = [System.IO.File]::Open($llpHistoryPath, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::Read)
    Confirm-ClearHistory
    Wait-ForStatus 'History could not be cleared'
    Assert-Equal $llpHistoryBeforeClear (Get-Content -LiteralPath $llpHistoryPath -Raw -Encoding UTF8) 'Failed history clear changed persisted launch counts or favorites.'
    Assert-Equal $false (Test-Path -LiteralPath "$llpHistoryPath.tmp") 'Failed history clear left a temporary file.'
    $llpHistoryLock.Dispose()
    $llpHistoryLock = $null
    Confirm-ClearHistory
    Wait-ForStatus 'Launch history cleared'
    $llpClearedHistory = Get-Content -LiteralPath $llpHistoryPath -Raw -Encoding UTF8 | ConvertFrom-Json
    Assert-Equal 1 @($llpClearedHistory.Items).Count 'History clear did not remove the nonfavorite recent record.'
    Assert-Equal 'settings-page-favorite' ([string]$llpClearedHistory.Items[0].StableId) 'History clear lost the persisted favorite.'
    Assert-Equal $true ([bool]$llpClearedHistory.Items[0].Favorite) 'History clear unset the favorite flag.'
    Assert-Equal 0 ([long]$llpClearedHistory.Items[0].LaunchCount) 'History clear kept a favorite launch count.'
    Assert-Equal 0 ([long]$llpClearedHistory.Items[0].LastLaunchedUnixMilliseconds) 'History clear kept a favorite recency timestamp.'
    Write-Output 'PASS SettingsPages_ClearHistoryConfirmsPreservesFavoritesAndRecoversFromWriteFailure'

    foreach ($llpTabPage in 0..4) {
        [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, $llpTabPage)
        [LightLaunchpad.SettingsPagesTests.Windows]::FocusControl($llpSettingsWindow, 3030)
        $llpTabIds = @(3030, 3011, 3012, 3013) + $llpPageControls[$llpTabPage]
        $llpVisitedIds = @{}
        for ($llpStep = 0; $llpStep -lt $llpTabIds.Count * 2; $llpStep++) {
            $llpFocus = [LightLaunchpad.SettingsPagesTests.Windows]::Focus($llpSettingsWindow)
            $llpFocusId = [LightLaunchpad.SettingsPagesTests.Windows]::GetDlgCtrlID($llpFocus)
            Assert-True ($llpTabIds -contains $llpFocusId) "Page $llpTabPage Tab focused a hidden or unexpected control $llpFocusId."
            $llpVisitedIds[$llpFocusId] = $true
            [LightLaunchpad.SettingsPagesTests.Windows]::Tab($llpFocus)
            $llpDeadline = [DateTime]::UtcNow.AddSeconds(2)
            do {
                $llpNextFocus = [LightLaunchpad.SettingsPagesTests.Windows]::Focus($llpSettingsWindow)
                $llpNextFocusId = [LightLaunchpad.SettingsPagesTests.Windows]::GetDlgCtrlID($llpNextFocus)
                if ($llpNextFocus -ne $llpFocus -and $llpTabIds -contains $llpNextFocusId) { break }
                Start-Sleep -Milliseconds 10
            } while ([DateTime]::UtcNow -lt $llpDeadline)
            Assert-True ($llpNextFocus -ne $llpFocus -and $llpTabIds -contains $llpNextFocusId) "Page $llpTabPage step $llpStep Tab did not advance from $llpFocusId to a visible control; actual $llpNextFocusId."
        }
        Assert-Equal $llpTabIds.Count $llpVisitedIds.Count "Modeless Tab did not reach every visible control on page $llpTabPage."
    }
    Write-Output 'PASS SettingsPages_ModelessTabSkipsHiddenCategories'

    [LightLaunchpad.SettingsPagesTests.Windows]::Category($llpSettingsWindow, 2)
    [LightLaunchpad.SettingsPagesTests.Windows]::FocusControl($llpSettingsWindow, 3006)
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3006, '1000')
    [LightLaunchpad.SettingsPagesTests.Windows]::Close($llpSettingsWindow)
    Wait-ForWindow -ClassName 'LightLaunchpadNativeSettingsWindow' -Absent $true | Out-Null
    Assert-Equal 1000 ([int](Read-Settings).SpotlightWidth) 'Title-bar close lost the valid focused numeric draft.'
    [LightLaunchpad.SettingsPagesTests.Windows]::Command($llpMainWindow, 1004)
    $llpSettingsWindow = Wait-ForWindow -ClassName 'LightLaunchpadNativeSettingsWindow'
    Assert-VisiblePage 2
    [LightLaunchpad.SettingsPagesTests.Windows]::FocusControl($llpSettingsWindow, 3006)
    $llpBeforeCloseInvalid = Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3006, 'invalid')
    [LightLaunchpad.SettingsPagesTests.Windows]::Close($llpSettingsWindow)
    Wait-ForStatus 'not saved'
    Assert-Equal $llpBeforeCloseInvalid (Get-Content -LiteralPath $llpSettingsPath -Raw -Encoding UTF8) 'Title-bar close persisted an invalid focused numeric draft.'
    Assert-True ([LightLaunchpad.SettingsPagesTests.Windows]::IsWindowVisible($llpSettingsWindow)) 'Title-bar close discarded the invalid draft instead of leaving it editable.'
    [LightLaunchpad.SettingsPagesTests.Windows]::SetText($llpSettingsWindow, 3006, '980')
    [LightLaunchpad.SettingsPagesTests.Windows]::Close($llpSettingsWindow)
    Wait-ForWindow -ClassName 'LightLaunchpadNativeSettingsWindow' -Absent $true | Out-Null
    Assert-Equal 980 ([int](Read-Settings).SpotlightWidth) 'Corrected close draft did not save.'
    Write-Output 'PASS SettingsPages_TitleBarCloseCommitsValidDraftAndKeepsInvalidDraftEditable'
    Assert-ProtectedStartup
    Write-Output 'SettingsPagesBehavior: 11/11 tests passed.'
}
finally {
    if ($llpSettingsLock) { $llpSettingsLock.Dispose() }
    if ($llpHistoryLock) { $llpHistoryLock.Dispose() }
    if ($llpConflictReservation) { $llpConflictReservation.Dispose() }
    Stop-IsolatedProcess
    if ($null -ne $llpActualStartupBefore) { Assert-ProtectedStartup }
    if (Test-Path -LiteralPath $llpStartupRegistryPsPath) {
        Assert-Equal "HKCU:\Software\LightLaunchpad\Tests\$llpRegistryTestId" $llpStartupRegistryPsPath 'Refusing to remove a non-test registry key.'
        Remove-Item -LiteralPath $llpStartupRegistryPsPath -Force
    }
    if (Test-Path -LiteralPath $llpTempRoot) {
        $llpResolvedTemp = (Get-Item -LiteralPath $llpTempRoot -Force).FullName
        $llpExpectedParent = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\')
        Assert-Equal $llpExpectedParent ([System.IO.Path]::GetDirectoryName($llpResolvedTemp)) 'Refusing cleanup outside the temporary test parent.'
        Assert-True ([System.IO.Path]::GetFileName($llpResolvedTemp) -match '^lightlaunchpad-settings-pages-tests-[0-9a-f]{32}$') 'Refusing cleanup of an unexpected temporary root.'
        $llpCleanupItems = [System.Collections.Generic.List[System.IO.FileSystemInfo]]::new()
        $llpPendingDirectories = [System.Collections.Generic.Stack[string]]::new()
        $llpRootItem = Get-Item -LiteralPath $llpResolvedTemp -Force
        Assert-True ($llpRootItem.PSIsContainer -and ($llpRootItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Refusing cleanup of an unexpected or linked temporary root.'
        $llpCleanupItems.Add($llpRootItem)
        $llpPendingDirectories.Push($llpResolvedTemp)
        while ($llpPendingDirectories.Count -gt 0) {
            foreach ($llpItem in @(Get-ChildItem -LiteralPath $llpPendingDirectories.Pop() -Force)) {
                Assert-True (($llpItem.FullName -eq $llpResolvedTemp) -or $llpItem.FullName.StartsWith("$llpResolvedTemp\", [System.StringComparison]::OrdinalIgnoreCase)) 'Refusing cleanup of a path outside the isolated test root.'
                Assert-True (($llpItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) "Refusing cleanup of reparse point $($llpItem.FullName)."
                $llpCleanupItems.Add($llpItem)
                if ($llpItem.PSIsContainer) { $llpPendingDirectories.Push($llpItem.FullName) }
            }
        }
        Remove-Item -LiteralPath $llpResolvedTemp -Recurse -Force
        Write-Output "Removed isolated settings test profile ($($llpCleanupItems.Count) entries); no user profile or installed runtime was changed."
    }
}
