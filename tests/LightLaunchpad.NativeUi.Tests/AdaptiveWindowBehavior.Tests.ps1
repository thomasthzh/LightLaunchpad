param(
    [string]$EvidenceDirectory = '',
    [ValidateSet('actual-monitor', 'dpi-100-text-100', 'dpi-150-text-150-solid-reduced-motion', 'dpi-200-text-200-high-contrast')]
    [string[]]$CaseName = @('actual-monitor', 'dpi-100-text-100', 'dpi-150-text-150-solid-reduced-motion', 'dpi-200-text-200-high-contrast')
)

$ErrorActionPreference = 'Stop'

$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpTempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("lightlaunchpad-adaptive-window-" + [System.Guid]::NewGuid().ToString('N'))
$llpOutputDirectory = Join-Path $llpTempRoot 'development'
$llpTarget = Join-Path $llpTempRoot 'LaunchProbeTarget.exe'
$llpProcesses = [System.Collections.Generic.List[System.Diagnostics.Process]]::new()

function Assert-Equal {
    param([object]$Expected, [object]$Actual, [string]$Message)
    if ($Expected -ne $Actual) { throw "$Message Expected '$Expected', actual '$Actual'." }
}

function Assert-True {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw $Message }
}

function Wait-LlpCondition {
    param([scriptblock]$Condition, [int]$TimeoutMilliseconds, [string]$Message)
    $llpDeadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMilliseconds)
    do {
        if (& $Condition) { return }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $llpDeadline)
    throw $Message
}

function Save-LlpWindowEvidence {
    param([IntPtr]$Window, [string]$Path)
    [void][LightLaunchpadAdaptiveProbeNative]::RedrawWindow($Window, [IntPtr]::Zero, [IntPtr]::Zero, 0x0181)
    [void][LightLaunchpadAdaptiveProbeNative]::UpdateWindow($Window)
    $llpRect = [LightLaunchpadAdaptiveProbeNative+RECT]::new()
    Assert-True ([LightLaunchpadAdaptiveProbeNative]::GetWindowRect($Window, [ref]$llpRect)) 'Could not read adaptive window geometry.'
    $llpWidth = $llpRect.Right - $llpRect.Left
    $llpHeight = $llpRect.Bottom - $llpRect.Top
    $llpBitmap = [System.Drawing.Bitmap]::new($llpWidth, $llpHeight, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $llpGraphics = [System.Drawing.Graphics]::FromImage($llpBitmap)
    $llpDc = $llpGraphics.GetHdc()
    try {
        Assert-True ([LightLaunchpadAdaptiveProbeNative]::PrintWindow($Window, $llpDc, 2)) 'PrintWindow could not capture adaptive window evidence.'
    }
    finally {
        $llpGraphics.ReleaseHdc($llpDc)
        $llpGraphics.Dispose()
    }
    try { $llpBitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png) }
    finally { $llpBitmap.Dispose() }
}

function Test-LlpSettingsPages {
    param([IntPtr]$Window, [string]$CaseName, [string]$EvidenceRoot, [int]$EffectiveDpi)
    $llpPageControls = @{
        0 = @(3004, 3005, 3010, 3023, 3024)
        1 = @(3002, 3014, 3033, 3034, 3036, 3021)
        2 = @(3006, 3007, 3035, 3025, 3029)
        3 = @(3001, 3032, 3003, 3008, 3009, 3020, 3022, 3026, 3027)
        4 = @(3015, 3028)
    }
    $llpPageNames = @('general', 'search-hotkey', 'appearance', 'apps-layout', 'advanced')
    $llpCategoryKeywords = @('General', 'Search', 'Appearance', 'Apps', 'Advanced')
    $llpGeometryEvidence = [System.Collections.Generic.List[object]]::new()
    # Capture all page layouts before the separate semantic UIA gate, so a client
    # provider failure does not discard useful native geometry and screenshot evidence.
    for ($llpPage = 0; $llpPage -lt 5; $llpPage++) {
        [LightLaunchpadAdaptiveProbeNative]::SelectSettingsCategory($Window, $llpPage)
        foreach ($llpGroup in $llpPageControls.GetEnumerator()) {
            foreach ($llpId in $llpGroup.Value) {
                $llpControl = [LightLaunchpadAdaptiveProbeNative]::GetDlgItem($Window, $llpId)
                Assert-True ($llpControl -ne [IntPtr]::Zero) "$CaseName Settings control $llpId is absent."
                Assert-Equal ($llpGroup.Key -eq $llpPage) ([LightLaunchpadAdaptiveProbeNative]::IsWindowVisible($llpControl)) "$CaseName Settings control $llpId is visible on the wrong page."
            }
        }
        $llpExpectedIds = @($llpPageControls[$llpPage]) + @(3030, 3031, 3011, 3012, 3013)
        $llpSeenFullyVisible = @{}
        $llpNativeVisibleIds = @{}
        foreach ($llpScroll in @(@{ Name = 'top'; Command = 6 }, @{ Name = 'bottom'; Command = 7 })) {
            [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($Window, 0x0115, [UIntPtr]::new([uint64]$llpScroll.Command), [IntPtr]::Zero)
            [void][LightLaunchpadAdaptiveProbeNative]::RedrawWindow($Window, [IntPtr]::Zero, [IntPtr]::Zero, 0x0181)
            Start-Sleep -Milliseconds 200
            $llpClient = [LightLaunchpadAdaptiveProbeNative]::ClientScreenRect($Window)
            for ($llpId = 3001; $llpId -le 3036; $llpId++) {
                $llpControl = [LightLaunchpadAdaptiveProbeNative]::GetDlgItem($Window, $llpId)
                if ($llpControl -eq [IntPtr]::Zero -or -not [LightLaunchpadAdaptiveProbeNative]::IsWindowVisible($llpControl)) { continue }
                $llpNativeVisibleIds[$llpId] = $true
                $llpBounds = [LightLaunchpadAdaptiveProbeNative]::SettingsControlRect($llpControl)
                $llpGeometryEvidence.Add([pscustomobject]@{ Page = $llpPage; Scroll = $llpScroll.Name; AutomationId = $llpId; Bounds = $llpBounds; Client = $llpClient })
                Assert-True ($llpBounds.Left -ge $llpClient.Left -and $llpBounds.Right -le $llpClient.Right) "$CaseName page $llpPage control $llpId clips horizontally at $($llpScroll.Name): control=$($llpBounds.Left)..$($llpBounds.Right), client=$($llpClient.Left)..$($llpClient.Right)."
                if ($llpId -in 3010, 3014, 3033, 3034, 3035, 3036, 3031) {
                    $llpPaddingDip = $(if ($llpId -eq 3031) { 0 } elseif ($llpId -eq 3036) { 24 } else { 32 })
                    $llpCaptionHeight = [LightLaunchpadAdaptiveProbeNative]::WrappedCaptionHeight($llpControl, [int][Math]::Round($llpPaddingDip * $EffectiveDpi / 96.0, [MidpointRounding]::AwayFromZero))
                    Assert-True ($llpBounds.Bottom - $llpBounds.Top -ge $llpCaptionHeight) "$CaseName page $llpPage control $llpId clips its wrapped caption: required=$llpCaptionHeight, actual=$($llpBounds.Bottom - $llpBounds.Top)."
                }
                if ($llpBounds.Top -ge $llpClient.Top -and $llpBounds.Bottom -le $llpClient.Bottom) { $llpSeenFullyVisible[$llpId] = $true }
            }
            if (-not [string]::IsNullOrWhiteSpace($EvidenceRoot)) {
                Save-LlpWindowEvidence $Window (Join-Path $EvidenceRoot ("$CaseName-settings-{0:d2}-$($llpPageNames[$llpPage])-$($llpScroll.Name).png" -f $llpPage))
            }
        }
        if (-not [string]::IsNullOrWhiteSpace($EvidenceRoot)) {
            [System.IO.File]::WriteAllText((Join-Path $EvidenceRoot "$CaseName-settings-geometry.json"), ($llpGeometryEvidence | ConvertTo-Json -Depth 5), [System.Text.UTF8Encoding]::new($false))
        }
        foreach ($llpId in (@($llpExpectedIds) + @($llpNativeVisibleIds.Keys) | Sort-Object -Unique)) {
            Assert-True ($llpSeenFullyVisible.ContainsKey($llpId)) "$CaseName page $llpPage control $llpId is never fully visible at either scroll endpoint."
        }
    }

    $llpSettingsElement = [System.Windows.Automation.AutomationElement]::FromHandle($Window)
    $llpCategoryCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::AutomationIdProperty, '3030')
    $llpCategory = $llpSettingsElement.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $llpCategoryCondition)
    Assert-True ($null -ne $llpCategory) "$CaseName Settings category control was not exposed as AutomationId 3030."
    Assert-Equal ([System.Windows.Automation.ControlType]::List.Id) $llpCategory.Current.ControlType.Id "$CaseName Settings categories do not expose the native List role."
    Assert-Equal $true $llpCategory.Current.IsKeyboardFocusable "$CaseName Settings categories are not keyboard accessible."
    Assert-Equal $true $llpCategory.Current.IsEnabled "$CaseName Settings categories are disabled."
    $llpSelectionObject = $null
    Assert-True ($llpCategory.TryGetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern, [ref]$llpSelectionObject)) "$CaseName Settings categories lack the Selection pattern."
    $llpSelection = [System.Windows.Automation.SelectionPattern]$llpSelectionObject
    Assert-Equal $false $llpSelection.Current.CanSelectMultiple "$CaseName Settings categories unexpectedly allow multiple selected pages."
    $llpListItemCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::ControlTypeProperty, [System.Windows.Automation.ControlType]::ListItem)
    Assert-Equal 5 ($llpCategory.FindAll([System.Windows.Automation.TreeScope]::Children, $llpListItemCondition).Count) "$CaseName Settings categories do not expose all five accessible page items."
    $llpInteractiveContracts = @{
        3001 = @{ Role = 'Edit'; Pattern = 'Value' }; 3002 = @{ Role = 'Edit'; Pattern = 'Value' }
        3003 = @{ Role = 'ComboBox'; Pattern = 'Selection'; SelectedValue = 'Medium' }; 3004 = @{ Role = 'ComboBox'; Pattern = 'Selection'; SelectedValue = 'Spotlight' }
        3005 = @{ Role = 'ComboBox'; Pattern = 'Selection'; SelectedValue = 'English' }; 3006 = @{ Role = 'Edit'; Pattern = 'Value'; NameWord = 'width' }
        3007 = @{ Role = 'Edit'; Pattern = 'Value'; NameWord = 'height' }; 3008 = @{ Role = 'Edit'; Pattern = 'Value' }
        3009 = @{ Role = 'Edit'; Pattern = 'Value' }; 3010 = @{ Role = 'CheckBox'; Pattern = 'Toggle' }
        3011 = @{ Role = 'Button'; Pattern = 'Invoke' }; 3012 = @{ Role = 'Button'; Pattern = 'Invoke' }
        3013 = @{ Role = 'Button'; Pattern = 'Invoke' }; 3014 = @{ Role = 'CheckBox'; Pattern = 'Toggle' }
        3015 = @{ Role = 'Document'; Pattern = 'Text' }
        3030 = @{ Role = 'List'; Pattern = 'Selection' }; 3032 = @{ Role = 'Button'; Pattern = 'Invoke' }
        3033 = @{ Role = 'CheckBox'; Pattern = 'Toggle' }; 3034 = @{ Role = 'CheckBox'; Pattern = 'Toggle' }
        3035 = @{ Role = 'CheckBox'; Pattern = 'Toggle' }; 3036 = @{ Role = 'Button'; Pattern = 'Invoke' }
    }
    $llpAccessibilityEvidence = [System.Collections.Generic.List[object]]::new()
    for ($llpPage = 0; $llpPage -lt 5; $llpPage++) {
        [LightLaunchpadAdaptiveProbeNative]::SelectSettingsCategory($Window, $llpPage)
        $llpSelectedItems = $llpSelection.Current.GetSelection()
        Assert-Equal 1 $llpSelectedItems.Count "$CaseName Settings categories do not expose one selected page."
        Assert-True ($llpSelectedItems[0].Current.Name.Contains($llpCategoryKeywords[$llpPage])) "$CaseName Settings page $llpPage did not update its accessible selected item."
        $llpExpectedIds = @($llpPageControls[$llpPage]) + @(3030, 3031, 3011, 3012, 3013)
        foreach ($llpScroll in @(@{ Name = 'top'; Command = 6 }, @{ Name = 'bottom'; Command = 7 })) {
            [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($Window, 0x0115, [UIntPtr]::new([uint64]$llpScroll.Command), [IntPtr]::Zero)
            foreach ($llpId in $llpExpectedIds) {
                $llpIdCondition = [System.Windows.Automation.PropertyCondition]::new([System.Windows.Automation.AutomationElement]::AutomationIdProperty, [string]$llpId)
                $llpAccessibleControl = $llpSettingsElement.FindFirst([System.Windows.Automation.TreeScope]::Descendants, $llpIdCondition)
                Assert-True ($null -ne $llpAccessibleControl) "$CaseName page $llpPage does not expose active control AutomationId $llpId at $($llpScroll.Name)."
                Assert-Equal $true $llpAccessibleControl.Current.IsEnabled "$CaseName page $llpPage accessible control $llpId is disabled."
                if ($llpScroll.Name -eq 'top') {
                    $llpState = [ordered]@{}
                    $llpStatePattern = $null
                    if ($llpAccessibleControl.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$llpStatePattern)) {
                        $llpState.Value = $llpStatePattern.Current.Value
                        $llpState.IsReadOnly = $llpStatePattern.Current.IsReadOnly
                    }
                    $llpStatePattern = $null
                    if ($llpAccessibleControl.TryGetCurrentPattern([System.Windows.Automation.TogglePattern]::Pattern, [ref]$llpStatePattern)) {
                        $llpState.ToggleState = [string]$llpStatePattern.Current.ToggleState
                    }
                    $llpStatePattern = $null
                    if ($llpAccessibleControl.TryGetCurrentPattern([System.Windows.Automation.SelectionPattern]::Pattern, [ref]$llpStatePattern)) {
                        $llpState.Selection = @($llpStatePattern.Current.GetSelection() | ForEach-Object { $_.Current.Name })
                    }
                    $llpStatePattern = $null
                    if ($llpAccessibleControl.TryGetCurrentPattern([System.Windows.Automation.TextPattern]::Pattern, [ref]$llpStatePattern)) {
                        $llpState.Text = $llpStatePattern.DocumentRange.GetText(-1)
                        $llpTextReadOnly = $llpStatePattern.DocumentRange.GetAttributeValue([System.Windows.Automation.TextPattern]::IsReadOnlyAttribute)
                        $llpState.TextIsReadOnly = $(if ($llpTextReadOnly -is [bool]) { $llpTextReadOnly } else { 'NotSupported' })
                    }
                    $llpAccessibilityEvidence.Add([pscustomobject]@{
                        Page = $llpPage
                        AutomationId = $llpId
                        Name = $llpAccessibleControl.Current.Name
                        Role = $llpAccessibleControl.Current.ControlType.ProgrammaticName.Replace('ControlType.', '')
                        IsEnabled = $llpAccessibleControl.Current.IsEnabled
                        IsKeyboardFocusable = $llpAccessibleControl.Current.IsKeyboardFocusable
                        Patterns = @($llpAccessibleControl.GetSupportedPatterns() | ForEach-Object { $_.ProgrammaticName.Replace('PatternIdentifiers.Pattern', '').Replace('PatternIdentifiers.', '').Replace('Pattern.', '') })
                        State = $llpState
                    })
                }
            }
        }
    }
    if (-not [string]::IsNullOrWhiteSpace($EvidenceRoot)) {
        $llpAccessibilityJson = $llpAccessibilityEvidence | ConvertTo-Json -Depth 6
        [System.IO.File]::WriteAllText((Join-Path $EvidenceRoot "$CaseName-settings-accessibility.json"), $llpAccessibilityJson, [System.Text.UTF8Encoding]::new($false))
    }
    foreach ($llpControlEvidence in $llpAccessibilityEvidence) {
        $llpContract = $llpInteractiveContracts[[int]$llpControlEvidence.AutomationId]
        if ($null -eq $llpContract) { continue }
        Assert-Equal $llpContract.Role $llpControlEvidence.Role "$CaseName control $($llpControlEvidence.AutomationId) has an incorrect interactive accessibility role."
        Assert-True ($llpControlEvidence.Patterns -contains $llpContract.Pattern) "$CaseName control $($llpControlEvidence.AutomationId) lacks its $($llpContract.Pattern) action pattern. Actual: $($llpControlEvidence.Patterns -join ', ')."
        Assert-True ($llpControlEvidence.IsKeyboardFocusable) "$CaseName control $($llpControlEvidence.AutomationId) is not keyboard focusable."
        Assert-True (-not [string]::IsNullOrWhiteSpace($llpControlEvidence.Name) -and $llpControlEvidence.Name -ne 'x') "$CaseName control $($llpControlEvidence.AutomationId) has no meaningful accessible name: '$($llpControlEvidence.Name)'."
        if ($llpContract.ContainsKey('NameWord')) {
            Assert-True ($llpControlEvidence.Name.IndexOf($llpContract.NameWord, [System.StringComparison]::OrdinalIgnoreCase) -ge 0) "$CaseName control $($llpControlEvidence.AutomationId) does not identify the Spotlight $($llpContract.NameWord) dimension: '$($llpControlEvidence.Name)'."
        }
        if ($llpContract.Role -eq 'Edit') {
            Assert-Equal $false $llpControlEvidence.State.IsReadOnly "$CaseName editable control $($llpControlEvidence.AutomationId) reports read-only accessibility state."
        }
        if ($llpContract.Role -eq 'Document') {
            Assert-Equal $true $llpControlEvidence.State.TextIsReadOnly "$CaseName diagnostics document is not exposed as read-only text."
            Assert-True (-not [string]::IsNullOrWhiteSpace($llpControlEvidence.State.Text)) "$CaseName diagnostics text is not readable through UI Automation."
        }
        if ($llpContract.ContainsKey('SelectedValue')) {
            Assert-Equal 1 $llpControlEvidence.State.Selection.Count "$CaseName combo $($llpControlEvidence.AutomationId) does not expose one selected choice."
            Assert-Equal $llpContract.SelectedValue $llpControlEvidence.State.Selection[0] "$CaseName combo $($llpControlEvidence.AutomationId) exposes an incorrect selected choice."
        }
        if ($llpContract.Role -eq 'CheckBox') {
            $llpNativeCheck = [LightLaunchpadAdaptiveProbeNative]::SendMessage([LightLaunchpadAdaptiveProbeNative]::GetDlgItem($Window, [int]$llpControlEvidence.AutomationId), 0x00F0, [UIntPtr]::Zero, [IntPtr]::Zero).ToInt32()
            Assert-True ($llpNativeCheck -ge 0 -and $llpNativeCheck -le 2) "$CaseName checkbox returned an invalid native check state."
            Assert-Equal (@('Off', 'On', 'Indeterminate')[$llpNativeCheck]) $llpControlEvidence.State.ToggleState "$CaseName checkbox $($llpControlEvidence.AutomationId) accessibility state differs from the native control."
        }
    }
    Write-Output "PASS AdaptiveSettings_$CaseName categories=5 UIA=5/5 bounds=5/5 scrollEndpoints=10"
}

function Test-LlpSettingsKeyboardVisibility {
    param([IntPtr]$Window, [string]$CaseName, [string]$EvidenceRoot)
    $llpTabPages = @{
        0 = @(3004, 3005, 3010); 1 = @(3002, 3014, 3033, 3034, 3036)
        2 = @(3006, 3007, 3035); 3 = @(3001, 3032, 3003, 3008, 3009); 4 = @(3015)
    }
    $llpKeyboardEvidence = [System.Collections.Generic.List[object]]::new()
    for ($llpPage = 0; $llpPage -lt 5; $llpPage++) {
        [LightLaunchpadAdaptiveProbeNative]::SelectSettingsCategory($Window, $llpPage)
        [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($Window, 0x0115, [UIntPtr]::new([uint64]6), [IntPtr]::Zero)
        [LightLaunchpadAdaptiveProbeNative]::FocusSettingsCategory($Window)
        $llpExpectedTabIds = @(3030, 3011, 3012, 3013) + $llpTabPages[$llpPage]
        $llpVisitedTabIds = @{}
        for ($llpStep = 0; $llpStep -lt $llpExpectedTabIds.Count * 2; $llpStep++) {
            $llpFocusedControl = [LightLaunchpadAdaptiveProbeNative]::FocusedControl($Window)
            $llpFocusedId = [LightLaunchpadAdaptiveProbeNative]::GetDlgCtrlID($llpFocusedControl)
            $llpEntrySnapshot = Get-LlpSettingsKeyboardSnapshot $Window $llpPage $llpStep $llpFocusedId 'entry'
            $llpKeyboardEvidence.Add($llpEntrySnapshot)
            try {
                Assert-True ($llpExpectedTabIds -contains $llpFocusedId) "$CaseName page $llpPage Tab reached hidden/unexpected control $llpFocusedId."
                Wait-LlpCondition {
                    $script:llpFocusedBounds = [LightLaunchpadAdaptiveProbeNative]::SettingsControlRect($llpFocusedControl)
                    $script:llpFocusedClient = [LightLaunchpadAdaptiveProbeNative]::ClientScreenRect($Window)
                    return $script:llpFocusedBounds.Left -ge $script:llpFocusedClient.Left -and $script:llpFocusedBounds.Right -le $script:llpFocusedClient.Right -and $script:llpFocusedBounds.Top -ge $script:llpFocusedClient.Top -and $script:llpFocusedBounds.Bottom -le $script:llpFocusedClient.Bottom
                } 2000 "$CaseName page $llpPage keyboard-focused control $llpFocusedId is not fully visible."
                $llpVisitedTabIds[$llpFocusedId] = $true
                $llpKeyboardEvidence.Add((Get-LlpSettingsKeyboardSnapshot $Window $llpPage $llpStep $llpFocusedId 'visible'))
                if (-not [string]::IsNullOrWhiteSpace($EvidenceRoot)) {
                    [System.IO.File]::WriteAllText((Join-Path $EvidenceRoot "$CaseName-settings-keyboard.json"), ($llpKeyboardEvidence | ConvertTo-Json -Depth 6), [System.Text.UTF8Encoding]::new($false))
                }
                [LightLaunchpadAdaptiveProbeNative]::Tab($llpFocusedControl)
                Wait-LlpCondition { [LightLaunchpadAdaptiveProbeNative]::FocusedControl($Window) -ne $llpFocusedControl } 2000 "$CaseName page $llpPage Tab remained on control $llpFocusedId."
            }
            catch {
                $llpFailureSnapshot = Get-LlpSettingsKeyboardSnapshot $Window $llpPage $llpStep $llpFocusedId 'failure'
                $llpKeyboardEvidence.Add($llpFailureSnapshot)
                Write-Output ("FAIL AdaptiveSettingsKeyboard_$CaseName " + ($llpFailureSnapshot | ConvertTo-Json -Depth 6 -Compress))
                if (-not [string]::IsNullOrWhiteSpace($EvidenceRoot)) {
                    [System.IO.File]::WriteAllText((Join-Path $EvidenceRoot "$CaseName-settings-keyboard.json"), ($llpKeyboardEvidence | ConvertTo-Json -Depth 6), [System.Text.UTF8Encoding]::new($false))
                    Save-LlpWindowEvidence $Window (Join-Path $EvidenceRoot ("$CaseName-settings-keyboard-failure-page{0:d2}-step{1:d2}-focus$($llpFailureSnapshot.LiveFocusId).png" -f $llpPage, $llpStep))
                }
                throw
            }
        }
        Assert-Equal $llpExpectedTabIds.Count $llpVisitedTabIds.Count "$CaseName page $llpPage Tab did not visit every interactive control."
    }
    Write-Output "PASS AdaptiveSettingsKeyboard_$CaseName categories=5 fullyVisibleFocusChecks=$(@($llpKeyboardEvidence | Where-Object { $_.Phase -eq 'visible' }).Count)"
}

function Get-LlpSettingsKeyboardSnapshot {
    param([IntPtr]$Window, [int]$Page, [int]$Step, [int]$ExpectedFocusId, [string]$Phase)
    $llpLiveFocus = [LightLaunchpadAdaptiveProbeNative]::FocusedControl($Window)
    return [pscustomobject]@{
        Page = $Page; Step = $Step; Phase = $Phase; AutomationId = $ExpectedFocusId
        LiveFocusId = [LightLaunchpadAdaptiveProbeNative]::GetDlgCtrlID($llpLiveFocus)
        Bounds = $(if ($llpLiveFocus -ne [IntPtr]::Zero) { [LightLaunchpadAdaptiveProbeNative]::SettingsControlRect($llpLiveFocus) } else { $null })
        Client = [LightLaunchpadAdaptiveProbeNative]::ClientScreenRect($Window)
        DoneBounds = [LightLaunchpadAdaptiveProbeNative]::SettingsControlRect([LightLaunchpadAdaptiveProbeNative]::GetDlgItem($Window, 3011))
        ScrollInfo = [LightLaunchpadAdaptiveProbeNative]::SettingsScrollInfo($Window)
    }
}

function Invoke-LlpAdaptiveCase {
    param(
        [string]$Name,
        [int]$Dpi,
        [int]$TextScale,
        [int]$HighContrast,
        [int]$Transparency,
        [int]$Animations,
        [bool]$UseOverrides
    )

    $llpCaseRoot = Join-Path $llpTempRoot $Name
    $llpAppData = Join-Path $llpCaseRoot 'appdata'
    $llpLocalAppData = Join-Path $llpCaseRoot 'localappdata'
    $llpUserProfile = Join-Path $llpCaseRoot 'profile'
    $llpLaunchpad = Join-Path $llpCaseRoot 'Launchpad'
    $llpDataDirectory = Join-Path $llpAppData 'LightLaunchpad'
    $llpReadyPath = Join-Path $llpCaseRoot 'ready.json'
    $llpProbePath = Join-Path $llpCaseRoot 'probe.json'
    $llpMarker = Join-Path $llpCaseRoot 'launched.txt'
    $llpLogPath = Join-Path $llpCaseRoot 'adaptive.log'
    New-Item -ItemType Directory -Force -Path $llpDataDirectory, $llpLocalAppData, $llpUserProfile, $llpLaunchpad | Out-Null
    Copy-Item -LiteralPath $llpTarget -Destination (Join-Path $llpLaunchpad 'Adaptive Target.exe')
    $llpSettings = [ordered]@{
        SchemaVersion = 2
        LaunchpadFolder = $llpLaunchpad
        Hotkey = 'Alt+D'
        StartWithWindows = $false
        IconSize = 'Medium'
        ViewMode = 'InlineRegions'
        DisplayMode = 'Spotlight'
        Language = 'English'
        SpotlightWidth = 980
        SpotlightHeight = 720
        AppSpacing = 8
        WheelSensitivity = 1.0
        ResetSearchOnOpen = $true
        ShowRecentAndFavorites = $false
        TrackLaunchHistory = $false
    } | ConvertTo-Json -Depth 8
    [System.IO.File]::WriteAllText((Join-Path $llpDataDirectory 'settings.json'), $llpSettings, [System.Text.UTF8Encoding]::new($false))

    $llpArguments = [System.Collections.Generic.List[string]]::new()
    foreach ($llpArgument in @('--spotlight-flow-probe-file', $llpProbePath, '--spotlight-flow-ready-file', $llpReadyPath, '--diagnostics-log-file', $llpLogPath)) { $llpArguments.Add($llpArgument) }
    if ($UseOverrides) {
        foreach ($llpArgument in @(
            '--adaptive-test-dpi', [string]$Dpi,
            '--adaptive-test-text-scale', [string]$TextScale,
            '--adaptive-test-high-contrast', [string]$HighContrast,
            '--adaptive-test-transparency', [string]$Transparency,
            '--adaptive-test-animations', [string]$Animations
        )) { $llpArguments.Add($llpArgument) }
    }

    $llpPriorAppData = $env:APPDATA
    $llpPriorLocalAppData = $env:LOCALAPPDATA
    $llpPriorUserProfile = $env:USERPROFILE
    $llpPriorMarker = $env:LLP_FLOW_MARKER
    try {
        $env:APPDATA = $llpAppData
        $env:LOCALAPPDATA = $llpLocalAppData
        $env:USERPROFILE = $llpUserProfile
        $env:LLP_FLOW_MARKER = $llpMarker
        $llpProcess = Start-Process -FilePath (Join-Path $llpOutputDirectory 'LightLaunchpad.NativeUi.exe') -ArgumentList ([string[]]$llpArguments) -PassThru -WindowStyle Hidden
        $llpProcesses.Add($llpProcess)
    }
    finally {
        $env:APPDATA = $llpPriorAppData
        $env:LOCALAPPDATA = $llpPriorLocalAppData
        $env:USERPROFILE = $llpPriorUserProfile
        $env:LLP_FLOW_MARKER = $llpPriorMarker
    }

    Wait-LlpCondition { Test-Path -LiteralPath $llpReadyPath } 12000 "$Name catalog did not become ready."
    $llpWindow = [LightLaunchpadAdaptiveProbeNative]::FindWindowForProcess([uint32]$llpProcess.Id)
    Assert-True ($llpWindow -ne [IntPtr]::Zero) "$Name real NativeUi window was not found."
    [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
    Assert-True ([LightLaunchpadAdaptiveProbeNative]::IsWindowVisible($llpWindow)) "$Name Spotlight did not become visible."
    foreach ($llpCharacter in 'Adaptive'.ToCharArray()) {
        [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x0102, [UIntPtr]::new([uint64][char]$llpCharacter), [IntPtr]::Zero)
    }
    [void][LightLaunchpadAdaptiveProbeNative]::UpdateWindow($llpWindow)
    [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
    Wait-LlpCondition {
        try {
            $script:llpReady = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpReadyPath | ConvertFrom-Json
            return [int]$script:llpReady.hitCount -gt 0
        }
        catch { return $false }
    } 5000 "$Name did not publish painted scene geometry."

    $llpReady = $script:llpReady
    $llpElement = [System.Windows.Automation.AutomationElement]::FromHandle($llpWindow)
    $llpValueObject = $null
    Assert-True ($llpElement.TryGetCurrentPattern([System.Windows.Automation.ValuePattern]::Pattern, [ref]$llpValueObject)) "$Name search Value pattern is unavailable."
    Assert-Equal $true $llpElement.Current.HasKeyboardFocus "$Name search was not keyboard focused."
    [LightLaunchpadAdaptiveProbeNative]::BeginAlertHook([uint32]$llpProcess.Id)
    try {
        [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::new([uint64]1), [IntPtr]::Zero)
        Wait-LlpCondition { [LightLaunchpadAdaptiveProbeNative]::PumpMessages(); return [LightLaunchpadAdaptiveProbeNative]::AlertCount -gt 0 } 3000 "$Name organization feedback did not raise an accessibility alert."
        Assert-Equal $true $llpElement.Current.HasKeyboardFocus "$Name status announcement stole search focus."
    }
    finally { [LightLaunchpadAdaptiveProbeNative]::EndAlertHook() }
    if ($UseOverrides) {
        Assert-Equal $Dpi ([int]$llpReady.effectiveDpi) "$Name did not use the requested DPI matrix value."
        Assert-Equal $TextScale ([int]$llpReady.textScalePercent) "$Name did not use the requested text scale."
        Assert-Equal ([bool]$HighContrast) ([bool]$llpReady.highContrast) "$Name high-contrast policy mismatch."
        Assert-Equal (-not [bool]$Animations) ([bool]$llpReady.reducedMotion) "$Name reduced-motion policy mismatch."
        Assert-Equal ([bool]($HighContrast -or -not $Transparency)) ([bool]$llpReady.solidSurface) "$Name solid-surface policy mismatch."
        $llpAccessibleTileDip = [Math]::Max(128, 56 + 24 + [Math]::Ceiling(38 * $TextScale / 100.0) + 8)
        Assert-Equal ([int]($llpAccessibleTileDip * $Dpi / 96)) ([int]$llpReady.scene.tileSizePx) "$Name accessible tile DIP conversion mismatch."
    }
    else {
        Assert-True ([int]$llpReady.effectiveDpi -ge 96) 'Actual monitor DPI was invalid.'
    }
    Assert-Equal 'foreground' ([string]$llpReady.monitorSource) "$Name did not select the foreground monitor."
    $llpWidth = [int]$llpReady.windowRect.right - [int]$llpReady.windowRect.left
    $llpHeight = [int]$llpReady.windowRect.bottom - [int]$llpReady.windowRect.top
    Assert-True ($llpWidth -gt 0 -and $llpHeight -gt 0) "$Name reported an empty window."
    Assert-True ([int]$llpReady.scene.search.left -ge 0 -and [int]$llpReady.scene.search.right -le $llpWidth) "$Name search surface clipped horizontally."
    Assert-True ([int]$llpReady.scene.search.bottom -lt [int]$llpReady.scene.contentClip.top) "$Name search and content clip overlap."
    Assert-True ([int]$llpReady.firstHit.top -ge [int]$llpReady.scene.contentClip.top) "$Name first rendered item escaped the content clip."
    Assert-True ([int]$llpReady.firstHit.right -le [int]$llpReady.scene.contentClip.right) "$Name first rendered item clipped horizontally."

    if (-not [string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
        $llpEvidenceRoot = [System.IO.Path]::GetFullPath($EvidenceDirectory)
        New-Item -ItemType Directory -Force -Path $llpEvidenceRoot | Out-Null
        Save-LlpWindowEvidence $llpWindow (Join-Path $llpEvidenceRoot "$Name.png")
    }

    if (-not $UseOverrides) {
        $llpOriginalDpi = [int]$llpReady.effectiveDpi
        $llpOriginalRect = [LightLaunchpadAdaptiveProbeNative+RECT]::new()
        $llpOriginalRect.Left = [int]$llpReady.windowRect.left
        $llpOriginalRect.Top = [int]$llpReady.windowRect.top
        $llpOriginalRect.Right = $llpOriginalRect.Left + 1600
        $llpOriginalRect.Bottom = $llpOriginalRect.Top + 1200
        [void][LightLaunchpadAdaptiveProbeNative]::SendDpiChanged($llpWindow, 192, $llpOriginalRect)
        [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpDpiChanged = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpReadyPath | ConvertFrom-Json
        Assert-Equal 192 ([int]$llpDpiChanged.effectiveDpi) 'WM_DPICHANGED did not update production scene DPI.'
        Assert-Equal 1600 ([int]$llpDpiChanged.windowRect.right - [int]$llpDpiChanged.windowRect.left) 'WM_DPICHANGED did not apply the suggested width.'
        Assert-Equal 1200 ([int]$llpDpiChanged.windowRect.bottom - [int]$llpDpiChanged.windowRect.top) 'WM_DPICHANGED did not apply the suggested height.'
        Assert-Equal 256 ([int]$llpDpiChanged.scene.tileSizePx) 'WM_DPICHANGED did not rebuild DIP scene geometry.'

        $llpRestoreRect = [LightLaunchpadAdaptiveProbeNative+RECT]::new()
        $llpRestoreRect.Left = [int]$llpReady.windowRect.left
        $llpRestoreRect.Top = [int]$llpReady.windowRect.top
        $llpRestoreRect.Right = [int]$llpReady.windowRect.right
        $llpRestoreRect.Bottom = [int]$llpReady.windowRect.bottom
        [void][LightLaunchpadAdaptiveProbeNative]::SendDpiChanged($llpWindow, [uint32]$llpOriginalDpi, $llpRestoreRect)
        Assert-True ([LightLaunchpadAdaptiveProbeNative]::SetForegroundWindowForTest($llpWindow)) 'Could not request the NativeUi window as foreground before WM_DISPLAYCHANGE.'
        Wait-LlpCondition { [LightLaunchpadAdaptiveProbeNative]::GetForegroundWindow() -eq $llpWindow } 3000 'Could not establish the NativeUi window as foreground before WM_DISPLAYCHANGE.'
        $llpCursor = [LightLaunchpadAdaptiveProbeNative+POINT]::new()
        Assert-True ([LightLaunchpadAdaptiveProbeNative]::GetCursorPos([ref]$llpCursor)) 'Could not read the cursor position before WM_DISPLAYCHANGE.'
        $llpCursorMonitor = [LightLaunchpadAdaptiveProbeNative]::MonitorFromPoint($llpCursor, [LightLaunchpadAdaptiveProbeNative]::MonitorDefaultToNull)
        Assert-True ($llpCursorMonitor -ne [IntPtr]::Zero) 'Could not resolve the cursor monitor before WM_DISPLAYCHANGE.'
        Assert-Equal $llpWindow ([LightLaunchpadAdaptiveProbeNative]::GetForegroundWindow()) 'NativeUi lost foreground before WM_DISPLAYCHANGE.'
        [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x007E, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpWindowDpi = [LightLaunchpadAdaptiveProbeNative]::GetDpiForWindow($llpWindow)
        Assert-True ($llpWindowDpi -gt 0) 'NativeUi window DPI was invalid after WM_DISPLAYCHANGE.'
        $llpCursorMonitorInfo = [LightLaunchpadAdaptiveProbeNative+MONITORINFO]::new()
        $llpCursorMonitorInfo.cbSize = [System.Runtime.InteropServices.Marshal]::SizeOf([type][LightLaunchpadAdaptiveProbeNative+MONITORINFO])
        Assert-True ([LightLaunchpadAdaptiveProbeNative]::GetMonitorInfoW($llpCursorMonitor, [ref]$llpCursorMonitorInfo)) 'Could not read the cursor monitor work area after WM_DISPLAYCHANGE.'
        [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpReady = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpReadyPath | ConvertFrom-Json
        Assert-Equal $llpWindowDpi ([uint32]$llpReady.effectiveDpi) 'Display-change reposition did not match the NativeUi window DPI.'
        Assert-Equal 'cursor' ([string]$llpReady.monitorSource) 'Display-change reposition did not use the cursor monitor fallback.'

        $llpDisplayRect = [LightLaunchpadAdaptiveProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadAdaptiveProbeNative]::GetWindowRect($llpWindow, [ref]$llpDisplayRect)) 'Could not read the NativeUi window placement after WM_DISPLAYCHANGE.'
        $llpDisplayWidth = $llpDisplayRect.Right - $llpDisplayRect.Left
        $llpDisplayHeight = $llpDisplayRect.Bottom - $llpDisplayRect.Top
        $llpExpectedLeft = $llpCursorMonitorInfo.rcWork.Left + [int][Math]::Truncate((($llpCursorMonitorInfo.rcWork.Right - $llpCursorMonitorInfo.rcWork.Left) - $llpDisplayWidth) / 2.0)
        $llpExpectedTop = $llpCursorMonitorInfo.rcWork.Top + [int][Math]::Truncate((($llpCursorMonitorInfo.rcWork.Bottom - $llpCursorMonitorInfo.rcWork.Top) - $llpDisplayHeight) / 2.0)
        Assert-True ([Math]::Abs($llpDisplayRect.Left - $llpExpectedLeft) -le 1) 'WM_DISPLAYCHANGE did not horizontally center the NativeUi window in the cursor monitor work area.'
        Assert-True ([Math]::Abs($llpDisplayRect.Top - $llpExpectedTop) -le 1) 'WM_DISPLAYCHANGE did not vertically center the NativeUi window in the cursor monitor work area.'
        Assert-True ($llpDisplayRect.Left -ge $llpCursorMonitorInfo.rcWork.Left -and $llpDisplayRect.Top -ge $llpCursorMonitorInfo.rcWork.Top -and $llpDisplayRect.Right -le $llpCursorMonitorInfo.rcWork.Right -and $llpDisplayRect.Bottom -le $llpCursorMonitorInfo.rcWork.Bottom) 'WM_DISPLAYCHANGE placed the NativeUi window outside the cursor monitor work area.'
    }

    $llpCenterX = ([int]$llpReady.firstHit.left + [int]$llpReady.firstHit.right) / 2
    $llpCenterY = ([int]$llpReady.firstHit.top + [int]$llpReady.firstHit.bottom) / 2
    $llpPoint = [IntPtr](($llpCenterY -shl 16) -bor ($llpCenterX -band 0xFFFF))
    [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x0201, [UIntPtr]::new([uint64]1), $llpPoint)
    [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x0202, [UIntPtr]::Zero, $llpPoint)
    Wait-LlpCondition { Test-Path -LiteralPath $llpMarker } 8000 "$Name shared draw/hit geometry did not launch the rendered target."
    Wait-LlpCondition { -not [LightLaunchpadAdaptiveProbeNative]::IsWindowVisible($llpWindow) } 3000 "$Name did not hide after launch."

    [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1004), [IntPtr]::Zero)
    $llpSettingsWindow = [IntPtr]::Zero
    Wait-LlpCondition { $script:llpSettingsWindow = [LightLaunchpadAdaptiveProbeNative]::FindOtherVisibleWindowForProcess([uint32]$llpProcess.Id, $llpWindow); return $script:llpSettingsWindow -ne [IntPtr]::Zero } 5000 "$Name Settings window did not open."
    $llpSettingsWindow = $script:llpSettingsWindow
    Test-LlpSettingsPages -Window $llpSettingsWindow -CaseName $Name -EffectiveDpi ([int]$llpReady.effectiveDpi) -EvidenceRoot $(if ([string]::IsNullOrWhiteSpace($EvidenceDirectory)) { '' } else { $llpEvidenceRoot })
    if ($Dpi -eq 192 -and $TextScale -eq 200) {
        Test-LlpSettingsKeyboardVisibility -Window $llpSettingsWindow -CaseName $Name -EvidenceRoot $(if ([string]::IsNullOrWhiteSpace($EvidenceDirectory)) { '' } else { $llpEvidenceRoot })
    }
    [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpSettingsWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
    [void][LightLaunchpadAdaptiveProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
    Assert-True ($llpProcess.WaitForExit(10000)) "$Name process did not exit."
    Assert-Equal 0 $llpProcess.ExitCode "$Name process exit code mismatch."
    Write-Output "PASS AdaptiveWindow_$Name dpi=$([int]$llpReady.effectiveDpi) textScale=$([int]$llpReady.textScalePercent) solid=$([bool]$llpReady.solidSurface) reducedMotion=$([bool]$llpReady.reducedMotion) size=${llpWidth}x${llpHeight}"
}

try {
    Add-Type -AssemblyName UIAutomationClient
    Add-Type -AssemblyName UIAutomationTypes
    Add-Type -AssemblyName UIAutomationClientSideProviders
    # Establish the desktop connection before registering the standard Win32 proxies.
    # Otherwise provider bootstrap can inspect PowerShell-generated stack frames.
    [void][System.Windows.Automation.AutomationElement]::RootElement.Current.ControlType.Id
    [System.Windows.Automation.ClientSettings]::RegisterClientSideProviders(
        [UIAutomationClientsideProviders.UIAutomationClientSideProviders]::ClientSideProviderDescriptionTable)
    Add-Type -AssemblyName System.Drawing
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class LightLaunchpadAdaptiveProbeNative {
    public const uint MonitorDefaultToNull = 0;
    [StructLayout(LayoutKind.Sequential)] public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    [StructLayout(LayoutKind.Sequential)] public struct MONITORINFO { public uint cbSize; public RECT rcMonitor; public RECT rcWork; public uint dwFlags; }
    [StructLayout(LayoutKind.Sequential)] public struct SCROLLINFO { public uint cbSize, fMask; public int nMin, nMax; public uint nPage; public int nPos, nTrackPos; }
    [StructLayout(LayoutKind.Sequential)] private struct GUITHREADINFO { public int cbSize; public uint flags; public IntPtr hwndActive, hwndFocus, hwndCapture, hwndMenuOwner, hwndMoveSize, hwndCaret; public RECT rcCaret; }
    [StructLayout(LayoutKind.Sequential)] private struct MSG { public IntPtr hwnd; public uint message; public UIntPtr wParam; public IntPtr lParam; public uint time; public POINT pt; }
    private delegate bool EnumWindowsCallback(IntPtr hwnd, IntPtr state);
    private delegate void WinEventDelegate(IntPtr hook, uint eventType, IntPtr hwnd, int objectId, int childId, uint threadId, uint time);
    private static WinEventDelegate alertCallback;
    private static IntPtr alertHook;
    public static int AlertCount { get; private set; }
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumWindowsCallback callback, IntPtr state);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);
    [DllImport("user32.dll")] private static extern IntPtr SetWinEventHook(uint eventMin, uint eventMax, IntPtr module, WinEventDelegate callback, uint processId, uint threadId, uint flags);
    [DllImport("user32.dll")] private static extern bool UnhookWinEvent(IntPtr hook);
    [DllImport("user32.dll")] private static extern bool PeekMessage(out MSG message, IntPtr hwnd, uint min, uint max, uint remove);
    [DllImport("user32.dll")] private static extern bool TranslateMessage(ref MSG message);
    [DllImport("user32.dll")] private static extern IntPtr DispatchMessage(ref MSG message);
    [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")] public static extern IntPtr GetDlgItem(IntPtr parent, int controlId);
    [DllImport("user32.dll")] public static extern int GetDlgCtrlID(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern bool GetGUIThreadInfo(uint thread, ref GUITHREADINFO info);
    [DllImport("user32.dll")] private static extern IntPtr SetFocus(IntPtr hwnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern bool PostMessage(IntPtr hwnd, uint message, UIntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll")] private static extern bool GetClientRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")] private static extern bool GetScrollInfo(IntPtr hwnd, int bar, ref SCROLLINFO info);
    [DllImport("user32.dll")] private static extern bool ClientToScreen(IntPtr hwnd, ref POINT point);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetClassName(IntPtr hwnd, StringBuilder className, int capacity);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetWindowTextLength(IntPtr hwnd);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int GetWindowText(IntPtr hwnd, StringBuilder text, int capacity);
    [DllImport("user32.dll")] private static extern IntPtr GetDC(IntPtr hwnd);
    [DllImport("user32.dll")] private static extern int ReleaseDC(IntPtr hwnd, IntPtr dc);
    [DllImport("gdi32.dll")] private static extern IntPtr SelectObject(IntPtr dc, IntPtr value);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern int DrawText(IntPtr dc, string text, int count, ref RECT rect, uint flags);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdc, uint flags);
    [DllImport("user32.dll")] public static extern bool UpdateWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool RedrawWindow(IntPtr hwnd, IntPtr updateRect, IntPtr updateRegion, uint flags);
    [DllImport("kernel32.dll")] private static extern uint GetCurrentThreadId();
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr hwnd, IntPtr processId);
    [DllImport("user32.dll")] private static extern bool AttachThreadInput(uint attach, uint attachTo, bool value);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern bool GetCursorPos(out POINT point);
    [DllImport("user32.dll")] public static extern IntPtr MonitorFromPoint(POINT point, uint flags);
    [DllImport("user32.dll", ExactSpelling = true)] public static extern bool GetMonitorInfoW(IntPtr monitor, ref MONITORINFO info);
    [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
    [DllImport("user32.dll")] public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr dpiContext);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] public static extern IntPtr SendMessage(IntPtr hwnd, uint message, UIntPtr wParam, IntPtr lParam);
    public static void SelectSettingsCategory(IntPtr parent, int index) {
        IntPtr category = GetDlgItem(parent, 3030);
        if (category == IntPtr.Zero) throw new InvalidOperationException("Settings category control is absent.");
        SendMessage(category, 0x0186, new UIntPtr((uint)index), IntPtr.Zero);
        SendMessage(parent, 0x0111, new UIntPtr(3030u | (1u << 16)), category);
    }
    public static IntPtr FocusedControl(IntPtr parent) {
        GUITHREADINFO info = new GUITHREADINFO();
        info.cbSize = Marshal.SizeOf(typeof(GUITHREADINFO));
        if (!GetGUIThreadInfo(GetWindowThreadProcessId(parent, IntPtr.Zero), ref info)) throw new InvalidOperationException("Cannot read settings keyboard focus.");
        return info.hwndFocus;
    }
    public static void FocusSettingsCategory(IntPtr parent) {
        uint current = GetCurrentThreadId(), target = GetWindowThreadProcessId(parent, IntPtr.Zero);
        bool attached = target != current && AttachThreadInput(current, target, true);
        try { SetFocus(GetDlgItem(parent, 3030)); }
        finally { if (attached) AttachThreadInput(current, target, false); }
        if (FocusedControl(parent) != GetDlgItem(parent, 3030)) throw new InvalidOperationException("Cannot focus settings categories for keyboard traversal.");
    }
    public static void Tab(IntPtr control) {
        if (!PostMessage(control, 0x0100, new UIntPtr(9), new IntPtr(1)) || !PostMessage(control, 0x0101, new UIntPtr(9), new IntPtr(unchecked((int)0xC0000001)))) throw new InvalidOperationException("Cannot queue native settings Tab input.");
    }
    public static RECT ClientScreenRect(IntPtr hwnd) {
        RECT rect;
        POINT origin = new POINT();
        if (!GetClientRect(hwnd, out rect) || !ClientToScreen(hwnd, ref origin)) throw new InvalidOperationException("Cannot read settings client bounds.");
        rect.Left += origin.X; rect.Right += origin.X; rect.Top += origin.Y; rect.Bottom += origin.Y;
        return rect;
    }
    public static SCROLLINFO SettingsScrollInfo(IntPtr hwnd) {
        SCROLLINFO info = new SCROLLINFO();
        info.cbSize = (uint)Marshal.SizeOf(typeof(SCROLLINFO)); info.fMask = 0x17;
        if (!GetScrollInfo(hwnd, 1, ref info)) throw new InvalidOperationException("Cannot read settings vertical scroll state.");
        return info;
    }
    public static RECT SettingsControlRect(IntPtr hwnd) {
        RECT rect;
        if (!GetWindowRect(hwnd, out rect)) throw new InvalidOperationException("Cannot read settings control bounds.");
        StringBuilder className = new StringBuilder(256);
        GetClassName(hwnd, className, className.Capacity);
        if (String.Equals(className.ToString(), "ComboBox", StringComparison.OrdinalIgnoreCase)) {
            // The HWND height includes the dropdown list, not just the closed field.
            int fieldHeight = SendMessage(hwnd, 0x0154, new UIntPtr(UInt64.MaxValue), IntPtr.Zero).ToInt32();
            if (fieldHeight < 0) throw new InvalidOperationException("Cannot read closed combo field height.");
            rect.Bottom = rect.Top + fieldHeight + 8;
        }
        return rect;
    }
    public static int WrappedCaptionHeight(IntPtr hwnd, int horizontalPadding) {
        RECT client;
        if (!GetClientRect(hwnd, out client)) throw new InvalidOperationException("Cannot read caption client bounds.");
        StringBuilder text = new StringBuilder(GetWindowTextLength(hwnd) + 1);
        GetWindowText(hwnd, text, text.Capacity);
        IntPtr dc = GetDC(hwnd);
        if (dc == IntPtr.Zero) throw new InvalidOperationException("Cannot obtain caption measurement context.");
        IntPtr font = SendMessage(hwnd, 0x0031, UIntPtr.Zero, IntPtr.Zero);
        IntPtr previous = IntPtr.Zero;
        try {
            if (font == IntPtr.Zero) throw new InvalidOperationException("Caption has no assigned UI font.");
            previous = SelectObject(dc, font);
            RECT measured = new RECT();
            measured.Right = Math.Max(1, client.Right - client.Left - horizontalPadding);
            DrawText(dc, text.ToString(), text.Length, ref measured, 0x00000C10); // CALCRECT | WORDBREAK | NOPREFIX
            return measured.Bottom;
        }
        finally {
            if (previous != IntPtr.Zero) SelectObject(dc, previous);
            ReleaseDC(hwnd, dc);
        }
    }
    public static bool SetForegroundWindowForTest(IntPtr hwnd) {
        uint currentThread = GetCurrentThreadId();
        uint targetThread = GetWindowThreadProcessId(hwnd, IntPtr.Zero);
        IntPtr foreground = GetForegroundWindow();
        uint foregroundThread = foreground == IntPtr.Zero ? 0 : GetWindowThreadProcessId(foreground, IntPtr.Zero);
        bool attachedForeground = foregroundThread != 0 && foregroundThread != currentThread && AttachThreadInput(currentThread, foregroundThread, true);
        bool attachedTarget = targetThread != 0 && targetThread != currentThread && targetThread != foregroundThread && AttachThreadInput(currentThread, targetThread, true);
        try { return SetForegroundWindow(hwnd); }
        finally {
            if (attachedTarget) AttachThreadInput(currentThread, targetThread, false);
            if (attachedForeground) AttachThreadInput(currentThread, foregroundThread, false);
        }
    }
    public static IntPtr SendDpiChanged(IntPtr hwnd, uint dpi, RECT suggested) {
        IntPtr memory = Marshal.AllocHGlobal(Marshal.SizeOf(typeof(RECT)));
        try {
            Marshal.StructureToPtr(suggested, memory, false);
            ulong packed = ((ulong)dpi << 16) | dpi;
            return SendMessage(hwnd, 0x02E0, new UIntPtr(packed), memory);
        }
        finally { Marshal.FreeHGlobal(memory); }
    }
    public static IntPtr FindWindowForProcess(uint expectedProcessId) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hwnd, state) => { uint processId; GetWindowThreadProcessId(hwnd, out processId); if (processId == expectedProcessId) { found = hwnd; return false; } return true; }, IntPtr.Zero);
        return found;
    }
    public static IntPtr FindOtherVisibleWindowForProcess(uint expectedProcessId, IntPtr excluded) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hwnd, state) => { uint processId; GetWindowThreadProcessId(hwnd, out processId); if (processId == expectedProcessId && hwnd != excluded && IsWindowVisible(hwnd)) { found = hwnd; return false; } return true; }, IntPtr.Zero);
        return found;
    }
    public static void BeginAlertHook(uint processId) {
        EndAlertHook();
        AlertCount = 0;
        alertCallback = (hook, eventType, hwnd, objectId, childId, threadId, time) => { AlertCount++; };
        alertHook = SetWinEventHook(0x0002, 0x0002, IntPtr.Zero, alertCallback, processId, 0, 0);
        if (alertHook == IntPtr.Zero) throw new InvalidOperationException("SetWinEventHook failed.");
    }
    public static void PumpMessages() {
        MSG message;
        while (PeekMessage(out message, IntPtr.Zero, 0, 0, 1)) { TranslateMessage(ref message); DispatchMessage(ref message); }
    }
    public static void EndAlertHook() {
        if (alertHook != IntPtr.Zero) { UnhookWinEvent(alertHook); alertHook = IntPtr.Zero; }
        alertCallback = null;
    }
}
'@
    Assert-True ([LightLaunchpadAdaptiveProbeNative]::SetThreadDpiAwarenessContext([IntPtr]::new(-4)) -ne [IntPtr]::Zero) 'Could not align adaptive test measurements and captures with per-monitor physical pixels.'

    New-Item -ItemType Directory -Force -Path $llpOutputDirectory | Out-Null
    $llpGpp = (where.exe g++ | Select-Object -First 1)
    if (-not $llpGpp) { throw 'g++ was not found.' }
    Push-Location $llpRepoRoot
    try {
        & $llpGpp 'tests\LightLaunchpad.NativeUi.Tests\LaunchProbeTarget.cpp' -std=c++17 -municode -mwindows -static -static-libgcc -static-libstdc++ -O2 -s -o $llpTarget
        if ($LASTEXITCODE -ne 0) { throw "Launch probe target compilation failed with exit code $LASTEXITCODE." }
    }
    finally { Pop-Location }
    & (Join-Path $llpRepoRoot 'tools\build-native-ui.ps1') -OutputDirectory $llpOutputDirectory -ProductVersion '1.11.0' -BuildCommit 'adaptivewindowtest' -BuildChannel Development | Out-Null

    $llpAdaptiveCases = @(
        @{ Name = 'actual-monitor'; Dpi = 0; TextScale = 0; HighContrast = 0; Transparency = 0; Animations = 0; UseOverrides = $false }
        @{ Name = 'dpi-100-text-100'; Dpi = 96; TextScale = 100; HighContrast = 0; Transparency = 1; Animations = 1; UseOverrides = $true }
        @{ Name = 'dpi-150-text-150-solid-reduced-motion'; Dpi = 144; TextScale = 150; HighContrast = 0; Transparency = 0; Animations = 0; UseOverrides = $true }
        @{ Name = 'dpi-200-text-200-high-contrast'; Dpi = 192; TextScale = 200; HighContrast = 1; Transparency = 0; Animations = 0; UseOverrides = $true }
    )
    $llpSelectedCases = @($llpAdaptiveCases | Where-Object { $CaseName -contains $_.Name })
    foreach ($llpAdaptiveCase in $llpSelectedCases) { Invoke-LlpAdaptiveCase @llpAdaptiveCase }
    Write-Output "$($llpSelectedCases.Count)/$($llpSelectedCases.Count) adaptive real-window cases passed"
}
finally {
    foreach ($llpProcess in $llpProcesses) {
        if ($llpProcess -and -not $llpProcess.HasExited) { Stop-Process -Id $llpProcess.Id -Force; $llpProcess.WaitForExit() }
    }
    if (Test-Path -LiteralPath $llpTempRoot) {
        $llpResolvedTemp = (Get-Item -LiteralPath $llpTempRoot -Force).FullName
        $llpExpectedTempRoot = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\')
        Assert-Equal $llpExpectedTempRoot ([System.IO.Path]::GetDirectoryName($llpResolvedTemp)) 'Refusing cleanup outside the isolated temporary test parent.'
        Assert-True ([System.IO.Path]::GetFileName($llpResolvedTemp) -match '^lightlaunchpad-adaptive-window-[0-9a-f]{32}$') 'Refusing cleanup of an unexpected temporary root.'
        $llpCleanupItems = [System.Collections.Generic.List[System.IO.FileSystemInfo]]::new()
        $llpPendingDirectories = [System.Collections.Generic.Stack[string]]::new()
        $llpTempItem = Get-Item -LiteralPath $llpResolvedTemp -Force
        Assert-True ($llpTempItem.PSIsContainer -and ($llpTempItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Refusing cleanup of an unexpected or linked temporary root.'
        $llpCleanupItems.Add($llpTempItem)
        $llpPendingDirectories.Push($llpResolvedTemp)
        while ($llpPendingDirectories.Count -gt 0) {
            foreach ($llpItem in @(Get-ChildItem -LiteralPath $llpPendingDirectories.Pop() -Force)) {
                Assert-True ($llpItem.FullName.StartsWith("$llpResolvedTemp\", [System.StringComparison]::OrdinalIgnoreCase)) 'Refusing cleanup of a path outside the isolated test root.'
                Assert-True (($llpItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) "Refusing cleanup of reparse point $($llpItem.FullName)."
                $llpCleanupItems.Add($llpItem)
                if ($llpItem.PSIsContainer) { $llpPendingDirectories.Push($llpItem.FullName) }
            }
        }
        Remove-Item -LiteralPath $llpResolvedTemp -Recurse -Force
        Write-Output "Removed isolated adaptive test output ($($llpCleanupItems.Count) entries); screenshot evidence was retained."
    }
}
