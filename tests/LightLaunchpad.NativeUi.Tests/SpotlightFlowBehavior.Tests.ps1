param(
    [string]$EvidenceDirectory = '',

    [ValidateSet('None', 'initialization')]
    [string]$MaterialFailure = 'None',

    [switch]$TransparentTransitionFailure,

    [switch]$HideSceneRace,

    [ValidateSet('None', 'ShowHide', 'SubmitHide')]
    [string]$LatestHideRace = 'None',

    [switch]$ComposeHideLifetime,

    [switch]$SelfCaptureTransition,

    [switch]$EvidenceOnly,

    [switch]$PerformanceOnly,

    [switch]$HiddenResourcesOnly,

    [switch]$DisplayExperienceOnly,

    [switch]$MemoryMap,

    [switch]$PostWorkloadMemoryTimeline,

    [uint64]$EvidenceBackgroundWindow = 0,

    [string]$ExistingExecutable = '',

    [string]$ExistingExecutableSha256 = '',

    [ValidateSet(0, 96, 144, 192)]
    [int]$EvidenceDpi = 0,

    [ValidateSet('normal', 'reduced-motion', 'opaque', 'high-contrast')]
    [string]$EvidencePolicy = 'normal',

    [ValidateSet('neutral', 'top-left', 'bottom-right', 'pressed')]
    [string]$EvidenceInteraction = 'neutral',

    [ValidateSet('results', 'auxiliary')]
    [string]$EvidenceFocusTarget = 'results',

    [ValidateRange(-8192, 8192)]
    [int]$EvidenceWindowOffsetX = 0,

    [ValidateRange(-8192, 8192)]
    [int]$EvidenceWindowOffsetY = 0
)

$ErrorActionPreference = 'Stop'
if (-not $EvidenceOnly -and ($EvidenceDpi -ne 0 -or $EvidencePolicy -ne 'normal' -or $EvidenceInteraction -ne 'neutral')) {
    throw 'EvidenceDpi, EvidencePolicy, and EvidenceInteraction are valid only with EvidenceOnly.'
}
if (-not $EvidenceOnly -and ($PSBoundParameters.ContainsKey('EvidenceWindowOffsetX') -or $PSBoundParameters.ContainsKey('EvidenceWindowOffsetY'))) {
    throw 'EvidenceWindowOffsetX and EvidenceWindowOffsetY are valid only with EvidenceOnly.'
}
if (-not $EvidenceOnly -and $PSBoundParameters.ContainsKey('EvidenceFocusTarget')) {
    throw 'EvidenceFocusTarget is valid only with EvidenceOnly.'
}
if ($EvidenceFocusTarget -eq 'auxiliary' -and $EvidencePolicy -in @('opaque', 'high-contrast')) {
    throw 'Auxiliary focus evidence requires normal or reduced-motion glass; actual host solid auxiliary coverage is not exported.'
}
$llpEvidenceSolid = $EvidenceOnly -and $EvidencePolicy -in @('opaque', 'high-contrast')

$llpSpecialScenarioCount = @(
    $TransparentTransitionFailure.IsPresent,
    $HideSceneRace.IsPresent,
    ($LatestHideRace -ne 'None'),
    $ComposeHideLifetime.IsPresent,
    $SelfCaptureTransition.IsPresent
).Where({ $_ }).Count
if ($llpSpecialScenarioCount -gt 1) {
    throw 'Only one specialized Spotlight flow scenario may run at a time.'
}
if ($EvidenceOnly -and ($MaterialFailure -ne 'None' -or $llpSpecialScenarioCount -ne 0)) {
    throw 'EvidenceOnly requires the normal high-fidelity flow without another scenario or forced failure.'
}
if ($PerformanceOnly -and ([string]::IsNullOrWhiteSpace($EvidenceDirectory) -or $EvidenceOnly -or $MaterialFailure -ne 'None' -or $llpSpecialScenarioCount -ne 0)) {
    throw 'PerformanceOnly requires an evidence directory and the normal high-fidelity flow without another scenario.'
}
if ($HiddenResourcesOnly -and ([string]::IsNullOrWhiteSpace($EvidenceDirectory) -or $PerformanceOnly -or $EvidenceOnly -or $llpSpecialScenarioCount -ne 0)) {
    throw 'HiddenResourcesOnly requires an evidence directory and no other specialized scenario.'
}
if ($DisplayExperienceOnly -and ([string]::IsNullOrWhiteSpace($EvidenceDirectory) -or $HiddenResourcesOnly -or $PerformanceOnly -or $EvidenceOnly -or $llpSpecialScenarioCount -ne 0)) {
    throw 'DisplayExperienceOnly requires an evidence directory and no other specialized scenario.'
}
if (-not [string]::IsNullOrWhiteSpace($ExistingExecutable) -or -not [string]::IsNullOrWhiteSpace($ExistingExecutableSha256)) {
    if ((-not $DisplayExperienceOnly -and -not $EvidenceOnly -and -not $PerformanceOnly -and -not $HiddenResourcesOnly) -or [string]::IsNullOrWhiteSpace($ExistingExecutable) -or $ExistingExecutableSha256 -notmatch '^[a-fA-F0-9]{64}$') {
        throw 'ExistingExecutable requires DisplayExperienceOnly, EvidenceOnly, PerformanceOnly, or HiddenResourcesOnly, an exact Development test executable, and its expected SHA256.'
    }
}
if ($MemoryMap -and -not $HiddenResourcesOnly) {
    throw 'MemoryMap is a diagnostic adjunct to HiddenResourcesOnly, never a performance measurement.'
}
if ($PostWorkloadMemoryTimeline -and (-not $PerformanceOnly -or $MemoryMap)) {
    throw 'PostWorkloadMemoryTimeline requires PerformanceOnly without MemoryMap; extra observations never replace the original two-second result.'
}
if ($EvidenceBackgroundWindow -ne 0 -and -not $EvidenceOnly) {
    throw 'EvidenceBackgroundWindow is valid only with EvidenceOnly.'
}
if ($MaterialFailure -ne 'None' -and $llpSpecialScenarioCount -ne 0) {
    throw 'A forced material failure cannot be combined with a specialized Spotlight flow scenario.'
}

$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpTempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("lightlaunchpad-spotlight-flow-" + [System.Guid]::NewGuid().ToString('N'))
$llpOutputDirectory = Join-Path $llpTempRoot 'development'
$llpAppData = Join-Path $llpTempRoot 'appdata'
$llpLocalAppData = Join-Path $llpTempRoot 'localappdata'
$llpUserProfile = Join-Path $llpTempRoot 'profile'
$llpDataDirectory = Join-Path $llpAppData 'LightLaunchpad'
$llpLaunchpad = Join-Path $llpTempRoot 'Launchpad'
$llpMarker = Join-Path $llpTempRoot 'launched.txt'
$llpProbePath = Join-Path $llpTempRoot 'spotlight-flow.json'
$llpReadyPath = Join-Path $llpTempRoot 'spotlight-ready.json'
$llpLogPath = Join-Path $llpTempRoot 'spotlight-flow.log'
$llpTarget = Join-Path $llpTempRoot 'LaunchProbeTarget.exe'
$llpProcess = $null
$llpDisplayBackgroundProcess = $null
$llpDisplayBackgroundWindow = [IntPtr]::Zero
$llpTestMonitorDevice = '\\.\DISPLAY1'
$llpSettingsRegisteredHotkey = $false
$llpVisibleMemorySampler = $null
$llpEvidenceOriginalCursor = $null

function Assert-Equal {
    param([object]$Expected, [object]$Actual, [string]$Message)
    if ($Expected -ne $Actual) { throw "$Message Expected '$Expected', actual '$Actual'." }
}

function Assert-True {
    param([bool]$Condition, [string]$Message)
    if (-not $Condition) { throw $Message }
}

function Get-LlpEvidenceWindowOffsetRect($Rect, $Monitor, [ValidateRange(-8192, 8192)][int]$OffsetX, [ValidateRange(-8192, 8192)][int]$OffsetY) {
    $llpLeft = [long]$Rect.left + $OffsetX
    $llpTop = [long]$Rect.top + $OffsetY
    $llpRight = [long]$Rect.right + $OffsetX
    $llpBottom = [long]$Rect.bottom + $OffsetY
    Assert-True ($llpRight -gt $llpLeft -and $llpBottom -gt $llpTop -and
        $llpLeft -ge [long]$Monitor.left -and $llpTop -ge [long]$Monitor.top -and
        $llpRight -le [long]$Monitor.right -and $llpBottom -le [long]$Monitor.bottom) 'The explicit evidence window offset would put the full HWND outside DISPLAY1.'
    [pscustomobject]@{ left = [int]$llpLeft; top = [int]$llpTop; right = [int]$llpRight; bottom = [int]$llpBottom }
}

function Get-LlpEvidenceCandidateBounds($WindowRect) {
    $llpAvailableWidth = [long]$WindowRect.right - [long]$WindowRect.left
    $llpAvailableHeight = [long]$WindowRect.bottom - [long]$WindowRect.top
    if ($llpAvailableWidth -le 0 -or $llpAvailableHeight -le 0) { throw 'Evidence candidate requires a positive window rectangle.' }
    $llpCandidateWidth = [int][Math]::Min([long]240, $llpAvailableWidth)
    $llpCandidateHeight = [int][Math]::Min([long]160, $llpAvailableHeight)
    $llpCandidateLeft = [long]$WindowRect.left + [long][Math]::Floor(($llpAvailableWidth - $llpCandidateWidth) / 2.0)
    $llpCandidateTop = [long]$WindowRect.top + [long][Math]::Floor(($llpAvailableHeight - $llpCandidateHeight) / 2.0)
    [pscustomobject]@{ left = [int]$llpCandidateLeft; top = [int]$llpCandidateTop
        right = [int]($llpCandidateLeft + $llpCandidateWidth); bottom = [int]($llpCandidateTop + $llpCandidateHeight)
        width = $llpCandidateWidth; height = $llpCandidateHeight }
}

function Assert-LlpEvidenceFocusState($Ready, [ValidateSet('results', 'auxiliary')][string]$Target) {
    Assert-True ($null -ne $Ready -and [string]$Ready.focus -eq $Target) 'Actual evidence focus does not match its requested keyboard target.'
    Assert-True ([bool]$Ready.auxiliaryPresentation.focused -eq ($Target -eq 'auxiliary')) 'Actual submitted auxiliary focus disagrees with host keyboard focus.'
    if ($Target -eq 'auxiliary') {
        Assert-True (-not [bool]$Ready.solidSurface) 'Auxiliary evidence used unexported solid auxiliary painting.'
    }
    # Legacy focusedResultPath is the selected-item path, not active keyboard
    # focus authority. Only the real focus enum determines result focus here.
    if (-not [bool]$Ready.solidSurface) {
        Assert-True ([bool]$Ready.materialAuxiliaryRendered -and
            [bool]$Ready.materialAuxiliaryFocused -eq ($Target -eq 'auxiliary') -and
            [uint64]$Ready.materialAuxiliarySceneGeneration -eq [uint64]$Ready.materialSceneGeneration -and
            [uint64]$Ready.materialAuxiliarySceneGeneration -eq [uint64]$Ready.materialPresentedSceneGeneration) 'Actual evidence auxiliary focus is not bound to its committed scene.'
    }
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

function Test-LlpFileReadyForLaunch {
    param([string]$Path)
    try {
        $llpStream = [System.IO.File]::Open($Path, [System.IO.FileMode]::Open, [System.IO.FileAccess]::Read, [System.IO.FileShare]::None)
        $llpStream.Dispose()
        return $true
    }
    catch {
        return $false
    }
}

function Write-LlpNavigationDiagnostic {
    param([string]$Stage)
    $llpNavigationState = Get-LlpReadyState
    Write-Output "METRIC SpotlightNavigation stage=$Stage focus=$([string]$llpNavigationState.focus) uiaSearchFocused=$([bool]$llpElement.Current.HasKeyboardFocus) foregroundHwnd=$([uint64]$llpNavigationState.foregroundWindow) foregroundPid=$([uint32]$llpNavigationState.foregroundProcessId) composing=$([bool]$llpNavigationState.searchComposing) searchValue='$([string]$llpNavigationState.searchValue)' visible=$([bool]$llpNavigationState.windowVisible) actualVisible=$([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)) actualForegroundHwnd=$([LightLaunchpadSpotlightProbeNative]::GetForegroundWindow()) motionTargetVisible=$([bool]$llpNavigationState.motionTargetVisible) sceneGeneration=$([uint64]$llpNavigationState.materialSceneGeneration)"
}

function Send-LlpText {
    param([IntPtr]$Window, [string]$Text)
    # Direct WM_CHAR injection represents committed text, so cancel any ambient
    # desktop IME composition that began when the real window took focus.
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($Window, 0x010E, [UIntPtr]::Zero, [IntPtr]::Zero)
    foreach ($llpCharacter in $Text.ToCharArray()) {
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($Window, 0x0102, [UIntPtr]::new([uint64]$llpCharacter), [IntPtr]::Zero)
    }
}

function Send-LlpKey {
    param([IntPtr]$Window, [UInt16]$Key)
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($Window, 0x0100, [UIntPtr]::new([uint64]$Key), [IntPtr]::Zero)
}

function Show-LlpWithConfiguredHotkey {
    param([IntPtr]$Window)
    if ($MaterialFailure -eq 'None' -or $llpSettingsRegisteredHotkey) {
        [LightLaunchpadSpotlightProbeNative]::PressAlt9()
    }
    else {
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($Window, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
    }
    try {
        Wait-LlpCondition { [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($Window) } 3000 'The configured test hotkey path did not show the requested surface.'
    }
    catch {
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($Window, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        Write-Output ('METRIC SpotlightHotkeyFailure ready=' + ((Get-LlpReadyState) | Select-Object windowVisible, motionActive, motionTargetVisible, motionOpacity, displayMode, materialPath, materialState, materialRequestedActivation, materialCommittedActivation, foregroundWindow, foregroundProcessId, searchValue | ConvertTo-Json -Depth 4 -Compress))
        Write-Output ('METRIC SpotlightHotkeyFailure settings=' + (Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $llpDataDirectory 'settings.json')))
        if (Test-Path -LiteralPath $llpLogPath) {
            Select-String -LiteralPath $llpLogPath -SimpleMatch 'hotkey-registered' | ForEach-Object { Write-Output ('METRIC SpotlightStartupHotkey ' + $_.Line) }
            Get-Content -Encoding UTF8 -LiteralPath $llpLogPath -Tail 25 | Write-Output
        }
        throw
    }
}

function Get-LlpMarkerNames {
    if (-not (Test-Path -LiteralPath $llpMarker)) { return @() }
    return @((Get-Content -Encoding UTF8 -LiteralPath $llpMarker | Where-Object { -not [string]::IsNullOrWhiteSpace($_) }) | ForEach-Object { [System.IO.Path]::GetFileName($_) })
}

function Get-LlpMarkerPaths {
    if (-not (Test-Path -LiteralPath $llpMarker)) { return @() }
    return @(
        Get-Content -Encoding UTF8 -LiteralPath $llpMarker |
            Where-Object { -not [string]::IsNullOrWhiteSpace($_) } |
            ForEach-Object { [System.IO.Path]::GetFullPath($_) }
    )
}

function Get-LlpCommandExecutablePath {
    param([string]$CommandLine)
    if ([string]::IsNullOrWhiteSpace($CommandLine)) { return '' }
    $llpCommand = $CommandLine.Trim()
    if ($llpCommand.StartsWith('"', [System.StringComparison]::Ordinal)) {
        $llpClosingQuote = $llpCommand.IndexOf('"', 1)
        if ($llpClosingQuote -gt 1) { return [System.IO.Path]::GetFullPath($llpCommand.Substring(1, $llpClosingQuote - 1)) }
    }
    try {
        $llpUnquoted = [System.IO.Path]::GetFullPath($llpCommand)
        if (Test-Path -LiteralPath $llpUnquoted -PathType Leaf) { return $llpUnquoted }
    }
    catch {}
    return ''
}

function Get-LlpIsolatedProbeProcesses {
    param([string[]]$ExactPaths = @(), [switch]$AnyWithinTempRoot)
    $llpTempBoundary = [System.IO.Path]::GetFullPath($llpTempRoot).TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar
    $llpExpected = @($ExactPaths | ForEach-Object {
        $llpPath = [System.IO.Path]::GetFullPath($_)
        Assert-True ($llpPath.StartsWith($llpTempBoundary, [System.StringComparison]::OrdinalIgnoreCase)) "Refusing to inspect a probe process outside the isolated temp root: $llpPath."
        $llpPath
    })
    $llpNativeProcessIds = @()
    if ($AnyWithinTempRoot) {
        $llpNativeProcessIds = @([LightLaunchpadSpotlightProbeNative]::FindProcessIdsWithinDirectory([System.IO.Path]::GetFullPath($llpTempRoot)))
    }
    else {
        foreach ($llpExpectedPath in $llpExpected) {
            $llpNativeProcessIds += @([LightLaunchpadSpotlightProbeNative]::FindProcessIdsByExecutablePath($llpExpectedPath))
        }
    }
    $llpNativeProcessIds = @($llpNativeProcessIds | Sort-Object -Unique)
    $llpMatches = @()
    foreach ($llpCandidate in @(Get-CimInstance Win32_Process)) {
        $llpExecutablePath = ''
        if (-not [string]::IsNullOrWhiteSpace([string]$llpCandidate.ExecutablePath)) {
            try { $llpExecutablePath = [System.IO.Path]::GetFullPath([string]$llpCandidate.ExecutablePath) } catch {}
        }
        $llpCommandPath = Get-LlpCommandExecutablePath ([string]$llpCandidate.CommandLine)
        $llpInsideTemp = ($llpExecutablePath.StartsWith($llpTempBoundary, [System.StringComparison]::OrdinalIgnoreCase) -or
            $llpCommandPath.StartsWith($llpTempBoundary, [System.StringComparison]::OrdinalIgnoreCase))
        $llpExact = @($llpExpected | Where-Object {
            $_.Equals($llpExecutablePath, [System.StringComparison]::OrdinalIgnoreCase) -or
            $_.Equals($llpCommandPath, [System.StringComparison]::OrdinalIgnoreCase)
        }).Count -gt 0
        $llpNativeExact = $llpNativeProcessIds -contains [uint32]$llpCandidate.ProcessId
        if ($llpNativeExact -or ($AnyWithinTempRoot -and $llpInsideTemp) -or ($llpExpected.Count -gt 0 -and $llpExact)) {
            $llpMatches += $llpCandidate
        }
    }
    foreach ($llpNativeProcessId in $llpNativeProcessIds) {
        if (@($llpMatches | Where-Object { [uint32]$_.ProcessId -eq [uint32]$llpNativeProcessId }).Count -eq 0) {
            $llpMatches += [pscustomobject]@{ ProcessId = $llpNativeProcessId; ExecutablePath = ''; CommandLine = '<Toolhelp exact-path match>' }
        }
    }
    return @($llpMatches)
}

function Wait-LlpIsolatedProbeProcessesExited {
    param([string[]]$ExactPaths = @(), [switch]$AnyWithinTempRoot, [string]$Stage)
    $llpDeadline = [DateTime]::UtcNow.AddSeconds(10)
    do {
        $llpMatches = @(Get-LlpIsolatedProbeProcesses -ExactPaths $ExactPaths -AnyWithinTempRoot:$AnyWithinTempRoot)
        if ($llpMatches.Count -eq 0) { return }
        Start-Sleep -Milliseconds 25
    } while ([DateTime]::UtcNow -lt $llpDeadline)
    $llpHeld = @($llpMatches | ForEach-Object { "PID=$($_.ProcessId) EXE='$($_.ExecutablePath)' CMD='$($_.CommandLine)'" }) -join '; '
    throw "Timed out waiting for isolated launch-probe processes after $Stage; retained temp root without deletion. $llpHeld"
}

function Wait-LlpMarkerProcessesExited {
    param([string]$Stage)
    $llpPaths = @(Get-LlpMarkerPaths)
    if ($llpPaths.Count -gt 0) {
        Wait-LlpIsolatedProbeProcessesExited -ExactPaths $llpPaths -Stage $Stage
    }
}

function Open-LlpReadyStateReader([string]$Path) {
    # ShareDelete alone does not permit classic MoveFileEx replacement of an
    # open destination. Get-LlpReadyState must close this reader before parsing.
    $llpReadyStream = [IO.File]::Open($Path, [IO.FileMode]::Open, [IO.FileAccess]::Read, ([IO.FileShare]::ReadWrite -bor [IO.FileShare]::Delete))
    try { return [IO.StreamReader]::new($llpReadyStream, [Text.Encoding]::UTF8, $true) }
    catch { $llpReadyStream.Dispose(); throw }
}

function Get-LlpReadyState {
    param([switch]$SnapshotOnly)
    if ($SnapshotOnly) {
        if (-not $EvidenceOnly -or $null -eq $llpProcess -or $llpWindow -eq [IntPtr]::Zero) { return $null }
        try {
            if ([LightLaunchpadSpotlightProbeNative]::WindowProcessId($llpWindow) -ne [uint32]$llpProcess.Id) { return $null }
            $llpSnapshotReply = [UIntPtr]::Zero
            $llpSnapshotSent = [LightLaunchpadSpotlightProbeNative]::SendMessageTimeout($llpWindow, 0x804B, [UIntPtr]::new([uint64]7), [IntPtr]::Zero, 3, 100, [ref]$llpSnapshotReply)
            if ($llpSnapshotSent -eq [IntPtr]::Zero -or $llpSnapshotReply.ToUInt64() -ne 1) { return $null }
        }
        catch { return $null }
    }
    if (-not (Test-Path -LiteralPath $llpReadyPath)) { return $null }
    try {
        $llpReadyReader = Open-LlpReadyStateReader $llpReadyPath
        try { $llpReadyJson = $llpReadyReader.ReadToEnd() }
        finally { $llpReadyReader.Dispose() }
        return $llpReadyJson | ConvertFrom-Json
    }
    catch {
        return $null
    }
}

function Save-LlpPostWorkloadMemoryTimeline {
    # Called only AFTER performance.json is finalized. All state belongs to the
    # same already-hidden isolated process; no rendering/input/trim is requested.
    $llpPostPath = Join-Path $llpEvidenceRoot 'post-workload-memory-timeline.json'
    if (Test-Path -LiteralPath $llpPostPath) {
        $llpPostExisting = Get-Item -LiteralPath $llpPostPath -Force
        Assert-True (-not $llpPostExisting.PSIsContainer -and ($llpPostExisting.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0) 'Post-workload diagnostic target must be an ordinary file.'
    }
    Assert-True ($null -ne $llpPerformanceReady.PSObject.Properties['readySnapshotProtocolVersion'] -and [int]$llpPerformanceReady.readySnapshotProtocolVersion -eq 1) 'Post-workload diagnostics require the acknowledged read-only snapshot protocol.'
    $llpPostSamples = @()
    $llpPostAnchorMilliseconds = ([DateTime]::UtcNow - $llpHiddenStarted).TotalMilliseconds
    $llpPostClock = [Diagnostics.Stopwatch]::StartNew()
    $llpPostPreviousPerformance = $llpHiddenPerformanceAfter
    $llpPostPreviousElapsed = $llpHiddenElapsed * 1000.0
    foreach ($llpPostAtMilliseconds in @(2000, 4000, 6000, 8000, 20000, 30000)) {
        $llpPostRemaining = [int][Math]::Ceiling($llpPostAtMilliseconds - $llpPostAnchorMilliseconds - $llpPostClock.Elapsed.TotalMilliseconds)
        if ($llpPostRemaining -gt 0) { Start-Sleep -Milliseconds $llpPostRemaining }
        $llpProcess.Refresh()
        Assert-True (-not $llpProcess.HasExited) 'The exact post-workload process exited before its diagnostic observation.'
        Assert-Equal ([uint32]$llpProcess.Id) ([LightLaunchpadSpotlightProbeNative]::WindowProcessId($llpWindow)) 'Post-workload HWND no longer belongs to the exact owned process.'
        $llpPostBefore = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        $llpPostElapsed = $llpPostAnchorMilliseconds + $llpPostClock.Elapsed.TotalMilliseconds
        $llpPostCpuInterval = ($llpPostElapsed - $llpPostPreviousElapsed) / 1000.0
        $llpPostCpu = Get-LlpCpuPercent $llpPostPreviousPerformance $llpPostBefore $llpPostCpuInterval
        $llpPostReply = [UIntPtr]::Zero
        $llpPostSent = [LightLaunchpadSpotlightProbeNative]::SendMessageTimeout($llpWindow, 0x804B, [UIntPtr]::new([uint64]7), [IntPtr]::Zero, 3, 100, [ref]$llpPostReply)
        Assert-True ($llpPostSent -ne [IntPtr]::Zero -and $llpPostReply.ToUInt64() -eq 1) 'Post-workload read-only snapshot was not freshly acknowledged.'
        $llpPostReady = Get-LlpReadyState
        Assert-True ($null -ne $llpPostReady) 'Post-workload acknowledged ready snapshot could not be read.'
        foreach ($llpPostField in @('windowVisible', 'materialState', 'materialPresentedFrames', 'materialAcquiredFrames', 'directRendererResident', 'spotlightLayerResident', 'spotlightBackdropResident', 'residentIconCount', 'pendingIconCount', 'hiddenIconResults')) {
            Assert-True ($null -ne $llpPostReady.PSObject.Properties[$llpPostField]) "Post-workload snapshot omitted $llpPostField."
        }
        $llpPostMapStarted = $llpPostAnchorMilliseconds + $llpPostClock.Elapsed.TotalMilliseconds
        $llpPostMap = [LightLaunchpadSpotlightProbeNative]::ReadMemoryMap($llpProcess.Handle)
        $llpPostMapCompleted = $llpPostAnchorMilliseconds + $llpPostClock.Elapsed.TotalMilliseconds
        $llpPostAfter = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        $llpProcess.Refresh()
        $llpPostSamples += [pscustomobject]@{
            stage = $(if ($llpPostAtMilliseconds -eq 2000) { 'post-result-baseline' } else { "hidden-after-$($llpPostAtMilliseconds / 1000)s" })
            scheduledMilliseconds = $llpPostAtMilliseconds
            elapsedSinceHiddenMilliseconds = [Math]::Round($llpPostElapsed, 3)
            scheduleLatenessMilliseconds = [Math]::Round([Math]::Max(0, $llpPostElapsed - $llpPostAtMilliseconds), 3)
            capturedUtc = [DateTime]::UtcNow.ToString('o')
            cpuIntervalMilliseconds = [Math]::Round($llpPostCpuInterval * 1000.0, 3)
            cpuPercentSincePreviousSample = [Math]::Round($llpPostCpu, 4)
            privateBytesBeforeScan = [uint64]$llpPostBefore[0]
            privateBytesAfterScan = [uint64]$llpPostAfter[0]
            threadCountAfterScan = $llpProcess.Threads.Count
            handleCountAfterScan = $llpProcess.HandleCount
            mapStartedSinceHiddenMilliseconds = [Math]::Round($llpPostMapStarted, 3)
            mapCompletedSinceHiddenMilliseconds = [Math]::Round($llpPostMapCompleted, 3)
            actualWindowVisible = [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)
            readyWindowVisible = [bool]$llpPostReady.windowVisible
            materialState = [string]$llpPostReady.materialState
            acquiredFrames = [uint64]$llpPostReady.materialAcquiredFrames
            presentedFrames = [uint64]$llpPostReady.materialPresentedFrames
            acquiredUnchangedFromOriginal = [uint64]$llpPostReady.materialAcquiredFrames -eq $llpHiddenAcquiredAfter
            presentedUnchangedFromOriginal = [uint64]$llpPostReady.materialPresentedFrames -eq $llpHiddenPresentedAfter
            directRendererResident = [bool]$llpPostReady.directRendererResident
            spotlightLayerResident = [bool]$llpPostReady.spotlightLayerResident
            spotlightBackdropResident = [bool]$llpPostReady.spotlightBackdropResident
            residentIconCount = [int]$llpPostReady.residentIconCount
            pendingIconCount = [int]$llpPostReady.pendingIconCount
            hiddenIconResults = [uint64]$llpPostReady.hiddenIconResults
            memoryMap = $llpPostMap
        }
        [ordered]@{
            schemaVersion = 1
            kind = 'post-workload-memory-retirement-diagnostic-only'
            diagnosticOnly = $true
            complete = $llpPostSamples.Count -eq 6
            nativeUiPid = $llpProcess.Id
            executableSha256 = $llpExecutableSha256
            buildIdentity = $llpExecutableBuildIdentity
            rendererEvidenceMode = ($llpArguments -contains '--spotlight-ownership-probe')
            sourcePerformanceFile = 'performance.json'
            workload = [ordered]@{ warmOpenCount = $llpPerformanceEvidence.warmOpenCount; interactionFrameCount = $llpPerformanceEvidence.interactionFrameCount; focusChangeCount = $llpPerformanceEvidence.focusChangeCount }
            originalTwoSecondObservation = [ordered]@{
                elapsedMilliseconds = $llpPerformanceEvidence.hiddenObservationMilliseconds
                privateBytes = $llpPerformanceEvidence.hiddenPrivateBytes
                cpuPercent = $llpPerformanceEvidence.hiddenCpuPercent
                acquiredBefore = $llpHiddenAcquiredBefore; acquiredAfter = $llpHiddenAcquiredAfter
                presentedBefore = $llpHiddenPresentedBefore; presentedAfter = $llpHiddenPresentedAfter
            }
            measurement = 'Extra observations begin after the original fair workload and two-second result are finalized. Scheduled stages may be late: use measured monotonic elapsed and scan timestamps. VirtualQueryEx metadata is read-only/non-atomic, not allocation ownership. MEM_IMAGE/MEM_MAPPED totals may include private COW; ReservedBytes is not committed memory; process Private Bytes exclude GPU memory.'
            clock = 'Original hidden-start UTC anchor captured at diagnostic entry; monotonic Stopwatch thereafter. The original two-second collector is unchanged.'
            cpuScope = 'Between pre-snapshot process reads, all logical cores; includes previous diagnostic snapshot requests and is not performance acceptance.'
            samples = $llpPostSamples
        } | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $llpPostPath -Encoding UTF8
        Write-Output "DIAGNOSTIC SpotlightPostWorkloadMemory targetMs=$llpPostAtMilliseconds elapsedMs=$([Math]::Round($llpPostElapsed, 3)) privateBytes=$([uint64]$llpPostBefore[0]) cpuPercent=$([Math]::Round($llpPostCpu, 4)) scanMs=$($llpPostMap.ScanMilliseconds)"
        $llpPostPreviousPerformance = $llpPostBefore
        $llpPostPreviousElapsed = $llpPostElapsed
    }
}

function Save-LlpWindowEvidence {
    param([IntPtr]$Window, [string]$Path)
    [void][LightLaunchpadSpotlightProbeNative]::UpdateWindow($Window)
    $llpRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
    Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($Window, [ref]$llpRect)) 'Could not read the Spotlight evidence window geometry.'
    $llpWidth = $llpRect.Right - $llpRect.Left
    $llpHeight = $llpRect.Bottom - $llpRect.Top
    Assert-True ($llpWidth -gt 0 -and $llpHeight -gt 0) 'Spotlight evidence window geometry was empty.'
    $llpBitmap = [System.Drawing.Bitmap]::new($llpWidth, $llpHeight, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $llpGraphics = [System.Drawing.Graphics]::FromImage($llpBitmap)
    $llpDc = $llpGraphics.GetHdc()
    try {
        Assert-True ([LightLaunchpadSpotlightProbeNative]::PrintWindow($Window, $llpDc, 2)) 'PrintWindow could not capture the rendered Spotlight window.'
    }
    finally {
        $llpGraphics.ReleaseHdc($llpDc)
        $llpGraphics.Dispose()
    }
    try {
        $llpBitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    }
    finally {
        $llpBitmap.Dispose()
    }
}

function Save-LlpScreenEvidence {
    param([IntPtr]$Window, [string]$Path, [object]$MarkerBounds)
    [void][LightLaunchpadSpotlightProbeNative]::DwmFlush()
    $llpRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
    Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($Window, [ref]$llpRect)) 'Could not read the Spotlight screen-capture geometry.'
    $llpOriginalCursor = [LightLaunchpadSpotlightProbeNative+POINT]::new()
    Assert-True ([LightLaunchpadSpotlightProbeNative]::GetCursorPos([ref]$llpOriginalCursor)) 'Could not read the cursor before compositor evidence.'
    $llpEvidenceCursorX = [int]$script:llpMonitorReady.monitorBounds.left + 16
    $llpEvidenceCursorY = [int]$script:llpMonitorReady.monitorBounds.bottom - 16
    Assert-True (
        $llpEvidenceCursorX -ge [int]$script:llpMonitorReady.monitorBounds.left -and
        $llpEvidenceCursorX -lt [int]$script:llpMonitorReady.monitorBounds.right -and
        $llpEvidenceCursorY -ge [int]$script:llpMonitorReady.monitorBounds.top -and
        $llpEvidenceCursorY -lt [int]$script:llpMonitorReady.monitorBounds.bottom -and
        -not ($llpEvidenceCursorX -ge $llpRect.Left -and $llpEvidenceCursorX -lt $llpRect.Right -and $llpEvidenceCursorY -ge $llpRect.Top -and $llpEvidenceCursorY -lt $llpRect.Bottom)
    ) 'The deterministic compositor-evidence cursor point was not on DISPLAY1 outside the Spotlight window.'
    Assert-True ([LightLaunchpadSpotlightProbeNative]::SetCursorPos($llpEvidenceCursorX, $llpEvidenceCursorY)) 'Could not move the cursor outside Spotlight for deterministic compositor evidence.'
    try {
        $llpEvidenceCursor = [LightLaunchpadSpotlightProbeNative+POINT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetCursorPos([ref]$llpEvidenceCursor)) 'Could not verify the cursor position for compositor evidence.'
        Assert-Equal $llpEvidenceCursorX $llpEvidenceCursor.X 'Compositor-evidence cursor X escaped the requested DISPLAY1 point.'
        Assert-Equal $llpEvidenceCursorY $llpEvidenceCursor.Y 'Compositor-evidence cursor Y escaped the requested DISPLAY1 point.'
        $llpWidth = $llpRect.Right - $llpRect.Left
        $llpHeight = $llpRect.Bottom - $llpRect.Top
        Assert-True ($llpWidth -gt 0 -and $llpHeight -gt 0) 'Spotlight screen-capture geometry was empty.'
        $llpBitmap = [System.Drawing.Bitmap]::new($llpWidth, $llpHeight, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
        $llpGraphics = [System.Drawing.Graphics]::FromImage($llpBitmap)
        $llpDestination = $llpGraphics.GetHdc()
        $llpScreen = [LightLaunchpadSpotlightProbeNative]::GetDC([IntPtr]::Zero)
        try {
            Assert-True ($llpScreen -ne [IntPtr]::Zero) 'Could not acquire the real desktop DC for Spotlight evidence.'
            Assert-True ([LightLaunchpadSpotlightProbeNative]::BitBlt(
                $llpDestination, 0, 0, $llpWidth, $llpHeight,
                $llpScreen, $llpRect.Left, $llpRect.Top, 0x40CC0020)) 'BitBlt could not capture the real composed desktop pixels.'
        }
        finally {
            if ($llpScreen -ne [IntPtr]::Zero) { [void][LightLaunchpadSpotlightProbeNative]::ReleaseDC([IntPtr]::Zero, $llpScreen) }
            $llpGraphics.ReleaseHdc($llpDestination)
            $llpGraphics.Dispose()
        }
        try {
            $llpBitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
            if ($EvidenceOnly -and $EvidenceBackgroundWindow -ne 0) {
                # Read-only point ownership helps distinguish an external HWND
                # from a real material-boundary defect; no failure is waived.
                $llpPointOwners = @(
                    [LightLaunchpadSpotlightProbeNative]::PointOwners($llpRect.Left, $llpRect.Top),
                    [LightLaunchpadSpotlightProbeNative]::PointOwners($llpRect.Right - 1, $llpRect.Top),
                    [LightLaunchpadSpotlightProbeNative]::PointOwners($llpRect.Left, $llpRect.Bottom - 1),
                    [LightLaunchpadSpotlightProbeNative]::PointOwners($llpRect.Right - 1, $llpRect.Bottom - 1),
                    [LightLaunchpadSpotlightProbeNative]::PointOwners($llpRect.Right - 10, $llpRect.Bottom - 1),
                    [LightLaunchpadSpotlightProbeNative]::PointOwners($llpRect.Right + 5, $llpRect.Bottom + 5)
                )
                $llpPointOwners | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath ($Path + '.window-owners.json') -Encoding UTF8
                $llpPadding = 40
                $llpPadBitmap = [System.Drawing.Bitmap]::new($llpPadding * 2, $llpPadding * 2)
                $llpPadGraphics = [System.Drawing.Graphics]::FromImage($llpPadBitmap)
                try {
                    $llpPadDestination = $llpPadGraphics.GetHdc()
                    $llpPadScreen = [LightLaunchpadSpotlightProbeNative]::GetDC([IntPtr]::Zero)
                    try {
                        Assert-True ($llpPadScreen -ne [IntPtr]::Zero) 'Could not acquire padded evidence desktop DC.'
                        Assert-True ([LightLaunchpadSpotlightProbeNative]::BitBlt(
                            $llpPadDestination, 0, 0, $llpPadding * 2, $llpPadding * 2,
                            $llpPadScreen, $llpRect.Right - $llpPadding, $llpRect.Bottom - $llpPadding, 0x40CC0020
                        )) 'Could not capture the same layered compositor pixels around the evidence corner.'
                    }
                    finally {
                        if ($llpPadScreen -ne [IntPtr]::Zero) { [void][LightLaunchpadSpotlightProbeNative]::ReleaseDC([IntPtr]::Zero, $llpPadScreen) }
                        $llpPadGraphics.ReleaseHdc($llpPadDestination)
                    }
                    $llpPadBitmap.Save($Path + '.bottom-right-context.png', [System.Drawing.Imaging.ImageFormat]::Png)
                }
                finally { $llpPadGraphics.Dispose(); $llpPadBitmap.Dispose() }
            }
            $llpMarkerPixels = 0
            for ($llpY = [int]$MarkerBounds.top; $llpY -lt [int]$MarkerBounds.bottom; $llpY++) {
                for ($llpX = [int]$MarkerBounds.left; $llpX -lt [int]$MarkerBounds.right; $llpX++) {
                    $llpPixel = $llpBitmap.GetPixel($llpX, $llpY)
                    if ($llpPixel.R -ge 248 -and $llpPixel.G -le 7 -and $llpPixel.B -ge 248) { $llpMarkerPixels++ }
                }
            }
            return $llpMarkerPixels
        }
        finally {
            $llpBitmap.Dispose()
        }
    }
    finally {
        [void][LightLaunchpadSpotlightProbeNative]::SetCursorPos($llpOriginalCursor.X, $llpOriginalCursor.Y)
    }
}

function Save-LlpMonitorEvidence {
    param([string]$Path, [object]$MonitorBounds)
    [void][LightLaunchpadSpotlightProbeNative]::DwmFlush()
    $llpWidth = [int]$MonitorBounds.right - [int]$MonitorBounds.left
    $llpHeight = [int]$MonitorBounds.bottom - [int]$MonitorBounds.top
    Assert-True ($llpWidth -gt 0 -and $llpHeight -gt 0) 'DISPLAY1 evidence bounds were empty.'
    $llpBitmap = [System.Drawing.Bitmap]::new($llpWidth, $llpHeight, [System.Drawing.Imaging.PixelFormat]::Format32bppArgb)
    $llpGraphics = [System.Drawing.Graphics]::FromImage($llpBitmap)
    $llpDestination = $llpGraphics.GetHdc()
    $llpScreen = [LightLaunchpadSpotlightProbeNative]::GetDC([IntPtr]::Zero)
    try {
        Assert-True ($llpScreen -ne [IntPtr]::Zero) 'Could not acquire the real desktop DC for DISPLAY1 evidence.'
        Assert-True ([LightLaunchpadSpotlightProbeNative]::BitBlt(
            $llpDestination, 0, 0, $llpWidth, $llpHeight,
            $llpScreen, [int]$MonitorBounds.left, [int]$MonitorBounds.top, 0x40CC0020)) 'BitBlt could not capture real DISPLAY1 pixels.'
    }
    finally {
        if ($llpScreen -ne [IntPtr]::Zero) { [void][LightLaunchpadSpotlightProbeNative]::ReleaseDC([IntPtr]::Zero, $llpScreen) }
        $llpGraphics.ReleaseHdc($llpDestination)
        $llpGraphics.Dispose()
    }
    try {
        $llpBitmap.Save($Path, [System.Drawing.Imaging.ImageFormat]::Png)
    }
    finally {
        $llpBitmap.Dispose()
    }
}

try {
    Add-Type -AssemblyName UIAutomationClient
    Add-Type -AssemblyName UIAutomationTypes
    Add-Type -AssemblyName System.Drawing
    Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
public static class LightLaunchpadSpotlightProbeNative {
    [StructLayout(LayoutKind.Sequential)]
    public struct RECT { public int Left, Top, Right, Bottom; }
    [StructLayout(LayoutKind.Sequential)]
    public struct POINT { public int X, Y; }
    [StructLayout(LayoutKind.Sequential)]
    private struct MONITORINFO { public uint Size; public RECT Monitor, Work; public uint Flags; }
    [StructLayout(LayoutKind.Sequential)]
    private struct PROCESS_MEMORY_COUNTERS_EX {
        public uint cb;
        public uint PageFaultCount;
        public UIntPtr PeakWorkingSetSize;
        public UIntPtr WorkingSetSize;
        public UIntPtr QuotaPeakPagedPoolUsage;
        public UIntPtr QuotaPagedPoolUsage;
        public UIntPtr QuotaPeakNonPagedPoolUsage;
        public UIntPtr QuotaNonPagedPoolUsage;
        public UIntPtr PagefileUsage;
        public UIntPtr PeakPagefileUsage;
        public UIntPtr PrivateUsage;
    }
    [StructLayout(LayoutKind.Sequential)]
    private struct FILETIME { public uint Low; public uint High; }
    [StructLayout(LayoutKind.Sequential, CharSet = CharSet.Unicode)]
    private struct PROCESSENTRY32 {
        public uint dwSize;
        public uint cntUsage;
        public uint th32ProcessID;
        public IntPtr th32DefaultHeapID;
        public uint th32ModuleID;
        public uint cntThreads;
        public uint th32ParentProcessID;
        public int pcPriClassBase;
        public uint dwFlags;
        [MarshalAs(UnmanagedType.ByValTStr, SizeConst = 260)]
        public string szExeFile;
    }
    private delegate bool EnumWindowsCallback(IntPtr hwnd, IntPtr state);
    [DllImport("user32.dll")]
    private static extern bool EnumWindows(EnumWindowsCallback callback, IntPtr state);
    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(IntPtr hwnd, out uint processId);
    public static uint WindowProcessId(IntPtr hwnd) {
        uint pid;
        return GetWindowThreadProcessId(hwnd, out pid) != 0 ? pid : 0;
    }
    [DllImport("user32.dll")]
    public static extern bool IsWindowVisible(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern bool IsWindow(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern bool GetWindowRect(IntPtr hwnd, out RECT rect);
    [DllImport("user32.dll")]
    private static extern IntPtr WindowFromPoint(POINT point);
    [DllImport("user32.dll")]
    private static extern IntPtr GetAncestor(IntPtr hwnd, uint flags);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern int GetClassNameW(IntPtr hwnd, StringBuilder name, int count);
    private static object PointOwnerDetails(IntPtr hwnd) {
        uint pid;
        bool pidKnown = GetWindowThreadProcessId(hwnd, out pid) != 0;
        var name = new StringBuilder(256);
        bool classKnown = GetClassNameW(hwnd, name, name.Capacity) != 0;
        RECT rect;
        bool rectKnown = GetWindowRect(hwnd, out rect);
        uint affinity;
        bool affinityKnown = GetWindowDisplayAffinity(hwnd, out affinity);
        return new { hwnd = hwnd.ToInt64(), pidKnown, pid, classKnown,
            windowClass = name.ToString(), rectKnown, rect, affinityKnown, affinity };
    }
    public static object PointOwners(int x, int y) {
        string observedAtUtc = DateTime.UtcNow.ToString("o");
        IntPtr hit = WindowFromPoint(new POINT { X = x, Y = y });
        IntPtr root = GetAncestor(hit, 2);
        // Read direct hit/root immediately, independently of EnumWindows:
        // transient shell surfaces may be absent from the overlap enumeration.
        object hitOwner = PointOwnerDetails(hit);
        object rootOwner = PointOwnerDetails(root);
        var overlaps = new List<object>();
        EnumWindows(delegate(IntPtr hwnd, IntPtr state) {
            RECT rect;
            if (!IsWindowVisible(hwnd) || !GetWindowRect(hwnd, out rect) || x < rect.Left || x >= rect.Right || y < rect.Top || y >= rect.Bottom) return true;
            uint pid;
            GetWindowThreadProcessId(hwnd, out pid);
            var name = new StringBuilder(256);
            GetClassNameW(hwnd, name, name.Capacity);
            uint affinity;
            bool affinityKnown = GetWindowDisplayAffinity(hwnd, out affinity);
            overlaps.Add(new { hwnd = hwnd.ToInt64(), pid, windowClass = name.ToString(), rect, affinityKnown, affinity });
            return overlaps.Count < 16;
        }, IntPtr.Zero);
        return new { x, y, observedAtUtc, hitHwnd = hit.ToInt64(), rootHwnd = root.ToInt64(),
            hitOwner, rootOwner, overlaps };
    }
    [DllImport("user32.dll", EntryPoint = "SendMessageW", CharSet = CharSet.Unicode)]
    private static extern IntPtr SendMessageText(IntPtr hwnd, uint message, UIntPtr wParam, string text);
    [DllImport("user32.dll", EntryPoint = "SendMessageW", CharSet = CharSet.Unicode)]
    private static extern IntPtr SendMessageBuffer(IntPtr hwnd, uint message, UIntPtr wParam, StringBuilder text);
    public static bool SetControlText(IntPtr hwnd, string text) {
        return SendMessageText(hwnd, 0x000C, UIntPtr.Zero, text) != IntPtr.Zero;
    }
    public static string ControlText(IntPtr hwnd) {
        var length = SendMessage(hwnd, 0x000E, UIntPtr.Zero, IntPtr.Zero).ToInt32();
        var text = new StringBuilder(length + 1);
        SendMessageBuffer(hwnd, 0x000D, new UIntPtr((uint)text.Capacity), text);
        return text.ToString();
    }
    [DllImport("user32.dll")]
    private static extern IntPtr MonitorFromWindow(IntPtr hwnd, uint flags);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern bool GetMonitorInfoW(IntPtr monitor, ref MONITORINFO info);
    public static RECT MonitorWorkArea(IntPtr hwnd) {
        var info = new MONITORINFO();
        info.Size = (uint)Marshal.SizeOf(typeof(MONITORINFO));
        if (!GetMonitorInfoW(MonitorFromWindow(hwnd, 2), ref info)) throw new InvalidOperationException("Cannot inspect the Spotlight monitor work area.");
        return info.Work;
    }
    [DllImport("user32.dll")]
    public static extern bool PrintWindow(IntPtr hwnd, IntPtr hdc, uint flags);
    [DllImport("user32.dll")]
    public static extern bool UpdateWindow(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern bool SetWindowPos(IntPtr hwnd, IntPtr insertAfter, int x, int y, int width, int height, uint flags);
    [DllImport("user32.dll")]
    public static extern bool GetWindowDisplayAffinity(IntPtr hwnd, out uint affinity);
    [DllImport("user32.dll")]
    public static extern bool GetCursorPos(out POINT point);
    [DllImport("user32.dll")]
    public static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll")]
    public static extern IntPtr SetThreadDpiAwarenessContext(IntPtr dpiContext);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr CreateWindowExW(uint extendedStyle, string className, string title, uint style, int x, int y, int width, int height, IntPtr parent, IntPtr menu, IntPtr instance, IntPtr parameter);
    [DllImport("user32.dll")]
    public static extern bool DestroyWindow(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern bool SetForegroundWindow(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")]
    public static extern IntPtr GetDC(IntPtr hwnd);
    [DllImport("user32.dll")]
    public static extern int ReleaseDC(IntPtr hwnd, IntPtr hdc);
    [DllImport("gdi32.dll")]
    public static extern bool BitBlt(IntPtr destination, int x, int y, int width, int height, IntPtr source, int sourceX, int sourceY, uint operation);
    [DllImport("gdi32.dll")]
    public static extern uint GetPixel(IntPtr dc, int x, int y);
    [DllImport("dwmapi.dll")]
    public static extern int DwmFlush();
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    public static extern IntPtr SendMessage(IntPtr hwnd, uint message, UIntPtr wParam, IntPtr lParam);
    [DllImport("user32.dll", EntryPoint = "SendMessageTimeoutW", SetLastError = true)]
    public static extern IntPtr SendMessageTimeout(IntPtr hwnd, uint message, UIntPtr wParam, IntPtr lParam, uint flags, uint timeout, out UIntPtr result);
    [DllImport("user32.dll")]
    private static extern void keybd_event(byte virtualKey, byte scanCode, uint flags, UIntPtr extraInfo);
    [DllImport("user32.dll")]
    public static extern IntPtr GetDlgItem(IntPtr hwnd, int controlId);
    [DllImport("user32.dll", EntryPoint = "GetWindowLongPtrW")]
    public static extern IntPtr GetWindowLongPtr(IntPtr hwnd, int index);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr CreateToolhelp32Snapshot(uint flags, uint processId);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool Process32FirstW(IntPtr snapshot, ref PROCESSENTRY32 entry);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool Process32NextW(IntPtr snapshot, ref PROCESSENTRY32 entry);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern IntPtr OpenProcess(uint access, bool inheritHandle, uint processId);
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern bool QueryFullProcessImageNameW(IntPtr process, uint flags, StringBuilder path, ref uint size);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool CloseHandle(IntPtr handle);
    [DllImport("psapi.dll", SetLastError = true)]
    private static extern bool GetProcessMemoryInfo(IntPtr process, out PROCESS_MEMORY_COUNTERS_EX counters, uint size);
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern bool GetProcessTimes(IntPtr process, out FILETIME creation, out FILETIME exit, out FILETIME kernel, out FILETIME user);
    [DllImport("user32.dll")]
    public static extern uint GetGuiResources(IntPtr process, uint flags);

    // Explicit x64 layout: keep reserved address space separate from commitment.
    [StructLayout(LayoutKind.Explicit, Size = 48)]
    private struct MEMORY_BASIC_INFORMATION64 {
        [FieldOffset(0)] public ulong BaseAddress;
        [FieldOffset(8)] public ulong AllocationBase;
        [FieldOffset(16)] public uint AllocationProtect;
        [FieldOffset(24)] public ulong RegionSize;
        [FieldOffset(32)] public uint State;
        [FieldOffset(36)] public uint Protect;
        [FieldOffset(40)] public uint Type;
    }
    public sealed class MemoryRegion {
        public string BaseAddress;
        public string AllocationBase;
        public ulong Bytes;
        public uint State;
        public uint Type;
        public uint Protect;
        public string MappedFile;
    }
    public sealed class MemoryMapSnapshot {
        public double ScanMilliseconds;
        public ulong PrivateCommittedBytes;
        public ulong ImageCommittedBytes;
        public ulong MappedCommittedBytes;
        public ulong ReservedBytes;
        public MemoryRegion[] Regions;
    }
    [DllImport("kernel32.dll", SetLastError = true)]
    private static extern UIntPtr VirtualQueryEx(IntPtr process, IntPtr address, out MEMORY_BASIC_INFORMATION64 information, UIntPtr length);
    [DllImport("psapi.dll", CharSet = CharSet.Unicode, SetLastError = true)]
    private static extern uint GetMappedFileNameW(IntPtr process, IntPtr address, StringBuilder name, uint size);

    public static MemoryMapSnapshot ReadMemoryMap(IntPtr process) {
        if (IntPtr.Size != 8) throw new InvalidOperationException("MemoryMap requires a 64-bit harness.");
        var result = new MemoryMapSnapshot();
        var regions = new List<MemoryRegion>();
        var names = new Dictionary<ulong, string>();
        var timer = System.Diagnostics.Stopwatch.StartNew();
        ulong address = 0;
        for (int query = 0; ; ++query) {
            if (query >= 100000 || timer.ElapsedMilliseconds > 10000) throw new InvalidOperationException("MemoryMap scan exceeded its bound.");
            MEMORY_BASIC_INFORMATION64 information;
            ulong bytes = VirtualQueryEx(process, new IntPtr(checked((long)address)), out information, new UIntPtr(48)).ToUInt64();
            if (bytes == 0) {
                int error = Marshal.GetLastWin32Error();
                // Above the accessible address space, VirtualQueryEx returns 87.
                if (error != 87) throw new System.ComponentModel.Win32Exception(error, "VirtualQueryEx failed before completing the address space.");
                break;
            }
            if (bytes != 48 || information.RegionSize == 0) throw new InvalidOperationException("MemoryMap returned an invalid x64 region.");
            if (information.State == 0x1000 || information.State == 0x2000) {
                string name = "";
                if (information.Type == 0x1000000 || information.Type == 0x40000) {
                    if (!names.TryGetValue(information.AllocationBase, out name)) {
                        var path = new StringBuilder(32768);
                        name = GetMappedFileNameW(process, new IntPtr(checked((long)information.BaseAddress)), path, (uint)path.Capacity) == 0 ? "" : path.ToString();
                        names[information.AllocationBase] = name;
                    }
                }
                regions.Add(new MemoryRegion { BaseAddress = "0x" + information.BaseAddress.ToString("X"), AllocationBase = "0x" + information.AllocationBase.ToString("X"), Bytes = information.RegionSize, State = information.State, Type = information.Type, Protect = information.Protect, MappedFile = name });
                if (information.State == 0x2000) result.ReservedBytes += information.RegionSize;
                else if (information.Type == 0x20000) result.PrivateCommittedBytes += information.RegionSize;
                else if (information.Type == 0x1000000) result.ImageCommittedBytes += information.RegionSize;
                else if (information.Type == 0x40000) result.MappedCommittedBytes += information.RegionSize;
            }
            ulong next = checked(information.BaseAddress + information.RegionSize);
            if (next <= address) throw new InvalidOperationException("MemoryMap scan did not advance.");
            address = next;
        }
        result.ScanMilliseconds = timer.Elapsed.TotalMilliseconds;
        result.Regions = regions.ToArray();
        return result;
    }

    private static ulong FileTimeValue(FILETIME value) { return ((ulong)value.High << 32) | value.Low; }
    public static ulong[] GetProcessPerformance(IntPtr process) {
        PROCESS_MEMORY_COUNTERS_EX memory;
        uint size = (uint)Marshal.SizeOf(typeof(PROCESS_MEMORY_COUNTERS_EX));
        if (!GetProcessMemoryInfo(process, out memory, size)) throw new InvalidOperationException("GetProcessMemoryInfo failed.");
        FILETIME creation, exit, kernel, user;
        if (!GetProcessTimes(process, out creation, out exit, out kernel, out user)) throw new InvalidOperationException("GetProcessTimes failed.");
        return new ulong[] { memory.PrivateUsage.ToUInt64(), memory.WorkingSetSize.ToUInt64(), FileTimeValue(kernel), FileTimeValue(user) };
    }

    // This thread belongs only to the test host, not NativeUi. It reads the
    // exact process while its exact HWND is visible, including synchronous
    // opening work that a PowerShell polling loop cannot observe.
    public sealed class VisibleMemorySampler : IDisposable {
        private readonly IntPtr process;
        private readonly IntPtr window;
        private readonly System.Threading.ManualResetEvent stop = new System.Threading.ManualResetEvent(false);
        private readonly System.Threading.Thread worker;
        private readonly System.Diagnostics.Stopwatch clock = System.Diagnostics.Stopwatch.StartNew();
        private double previousSampleMs;
        private bool disposed;
        private string failure;
        public ulong PeakPrivateBytes;
        public uint SampleCount;
        public double MinimumVisibleSampleGapMs = double.MaxValue;
        public double MaximumVisibleSampleGapMs;
        public const int RequestedIntervalMs = 10;
        public VisibleMemorySampler(IntPtr process, IntPtr window) {
            this.process = process;
            this.window = window;
            worker = new System.Threading.Thread(Run);
            worker.IsBackground = true;
            worker.Name = "LLP test visible memory sampler";
            worker.Start();
        }
        private void Sample() {
            if (!IsWindowVisible(window)) return;
            PROCESS_MEMORY_COUNTERS_EX memory;
            uint size = (uint)Marshal.SizeOf(typeof(PROCESS_MEMORY_COUNTERS_EX));
            if (!GetProcessMemoryInfo(process, out memory, size)) throw new InvalidOperationException("Visible memory sample failed.");
            double nowMs = clock.Elapsed.TotalMilliseconds;
            if (SampleCount != 0) {
                double gap = nowMs - previousSampleMs;
                MinimumVisibleSampleGapMs = Math.Min(MinimumVisibleSampleGapMs, gap);
                MaximumVisibleSampleGapMs = Math.Max(MaximumVisibleSampleGapMs, gap);
            }
            previousSampleMs = nowMs;
            PeakPrivateBytes = Math.Max(PeakPrivateBytes, memory.PrivateUsage.ToUInt64());
            ++SampleCount;
        }
        private void Run() {
            try {
                Sample();
                while (!stop.WaitOne(RequestedIntervalMs)) Sample();
                Sample();
            }
            catch (Exception error) { failure = error.Message; }
        }
        public void Dispose() {
            if (disposed) return;
            stop.Set();
            if (!worker.Join(2000)) throw new InvalidOperationException("Visible memory sampler did not stop.");
            stop.Dispose();
            disposed = true;
            if (failure != null) throw new InvalidOperationException(failure);
        }
    }

    private static uint[] FindProcessIds(Func<string, bool> matches) {
        const uint SnapshotProcesses = 0x00000002;
        const uint QueryLimitedInformation = 0x00001000;
        IntPtr snapshot = CreateToolhelp32Snapshot(SnapshotProcesses, 0);
        if (snapshot == new IntPtr(-1)) return new uint[0];
        var found = new List<uint>();
        try {
            var entry = new PROCESSENTRY32();
            entry.dwSize = (uint)Marshal.SizeOf(typeof(PROCESSENTRY32));
            if (!Process32FirstW(snapshot, ref entry)) return found.ToArray();
            do {
                IntPtr process = OpenProcess(QueryLimitedInformation, false, entry.th32ProcessID);
                if (process == IntPtr.Zero) continue;
                try {
                    var path = new StringBuilder(32768);
                    uint size = (uint)path.Capacity;
                    if (QueryFullProcessImageNameW(process, 0, path, ref size)) {
                        string normalized = Path.GetFullPath(path.ToString());
                        if (matches(normalized)) found.Add(entry.th32ProcessID);
                    }
                }
                finally { CloseHandle(process); }
            } while (Process32NextW(snapshot, ref entry));
        }
        finally { CloseHandle(snapshot); }
        return found.ToArray();
    }

    public static uint[] FindProcessIdsByExecutablePath(string expectedPath) {
        string expected = Path.GetFullPath(expectedPath);
        return FindProcessIds(path => string.Equals(path, expected, StringComparison.OrdinalIgnoreCase));
    }

    public static uint[] FindProcessIdsWithinDirectory(string directory) {
        string boundary = Path.GetFullPath(directory).TrimEnd(Path.DirectorySeparatorChar) + Path.DirectorySeparatorChar;
        return FindProcessIds(path => path.StartsWith(boundary, StringComparison.OrdinalIgnoreCase));
    }

    public static IntPtr FindWindowForProcess(uint expectedProcessId) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hwnd, state) => {
            uint processId;
            GetWindowThreadProcessId(hwnd, out processId);
            if (processId == expectedProcessId) { found = hwnd; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    public static IntPtr FindOtherVisibleWindowForProcess(uint expectedProcessId, IntPtr excluded) {
        IntPtr found = IntPtr.Zero;
        EnumWindows((hwnd, state) => {
            uint processId;
            GetWindowThreadProcessId(hwnd, out processId);
            if (processId == expectedProcessId && hwnd != excluded && IsWindowVisible(hwnd)) { found = hwnd; return false; }
            return true;
        }, IntPtr.Zero);
        return found;
    }
    public static void PressAlt9() {
        const uint KeyUp = 0x0002;
        keybd_event(0x12, 0, 0, UIntPtr.Zero);
        keybd_event(0x39, 0, 0, UIntPtr.Zero);
        keybd_event(0x39, 0, KeyUp, UIntPtr.Zero);
        keybd_event(0x12, 0, KeyUp, UIntPtr.Zero);
    }
    public static IntPtr CreateAuxiliaryWindow(int x, int y, int width, int height) {
        return CreateAuxiliaryWindow(x, y, width, height, true);
    }
    public static IntPtr CreateAuxiliaryWindow(int x, int y, int width, int height, bool activate) {
        const uint ToolWindow = 0x00000080;
        const uint NoActivate = 0x08000000;
        const uint OverlappedWindowVisible = 0x10CF0000;
        return CreateWindowExW(ToolWindow | (activate ? 0 : NoActivate), "STATIC", "LightLaunchpad DISPLAY1 focus probe", OverlappedWindowVisible, x, y, width, height, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero);
    }
    public static string StableItemId(string sourcePath) {
        string identity = Path.GetFullPath(sourcePath).Replace('/', '\\');
        while (identity.Length > 3 && identity.EndsWith("\\", StringComparison.Ordinal)) {
            identity = identity.Substring(0, identity.Length - 1);
        }
        identity = identity.ToLowerInvariant();
        ulong hash = 1469598103934665603UL;
        unchecked {
            foreach (char ch in identity) {
                hash ^= (byte)(ch & 0xFF);
                hash *= 1099511628211UL;
                hash ^= (byte)((ch >> 8) & 0xFF);
                hash *= 1099511628211UL;
            }
        }
        return "item-" + hash.ToString("x16");
    }
}
'@
    Assert-True (
        [LightLaunchpadSpotlightProbeNative]::SetThreadDpiAwarenessContext([IntPtr]::new(-4)) -ne [IntPtr]::Zero
    ) 'Could not make DISPLAY1 evidence coordinates per-monitor DPI aware.'
    if ($DisplayExperienceOnly) {
        Add-Type -Path (Join-Path $PSScriptRoot 'DisplayExperienceProbe.cs') -ReferencedAssemblies System.Drawing
    }

    New-Item -ItemType Directory -Force -Path $llpOutputDirectory, $llpDataDirectory, $llpLocalAppData, $llpUserProfile, $llpLaunchpad | Out-Null
    $llpGpp = (where.exe g++ | Select-Object -First 1)
    if (-not $llpGpp) { throw 'g++ was not found.' }
    Push-Location $llpRepoRoot
    try {
        & $llpGpp 'tests\LightLaunchpad.NativeUi.Tests\LaunchProbeTarget.cpp' -std=c++17 -municode -mwindows -static -static-libgcc -static-libstdc++ -O2 -s -o $llpTarget
        if ($LASTEXITCODE -ne 0) { throw "Launch probe target compilation failed with exit code $LASTEXITCODE." }
        if ($DisplayExperienceOnly) {
            $llpDisplayBackgroundExecutable = Join-Path $llpTempRoot 'MaterialEvidenceBackground.exe'
            & $llpGpp 'tests\LightLaunchpad.NativeUi.Tests\MaterialEvidenceBackground.cpp' -std=c++17 -municode -mwindows -static -static-libgcc -static-libstdc++ -O2 -s -lshell32 -o $llpDisplayBackgroundExecutable
            if ($LASTEXITCODE -ne 0) { throw "Display experience background compilation failed with exit code $LASTEXITCODE." }
        }
    }
    finally {
        Pop-Location
    }
    Copy-Item -LiteralPath $llpTarget -Destination (Join-Path $llpLaunchpad 'Beta.exe')
    Copy-Item -LiteralPath $llpTarget -Destination (Join-Path $llpLaunchpad 'Flow Alpha.exe')
    Copy-Item -LiteralPath $llpTarget -Destination (Join-Path $llpLaunchpad 'Flow Beta.exe')
    $llpRefreshSeedPath = [System.IO.Path]::GetFullPath((Join-Path $llpLaunchpad 'Refresh Seed.exe'))
    $llpRefreshAddedPath = [System.IO.Path]::GetFullPath((Join-Path $llpLaunchpad 'Refresh Added.exe'))
    $llpRefreshRenamedPath = [System.IO.Path]::GetFullPath((Join-Path $llpLaunchpad 'Refresh Renamed.exe'))
    Copy-Item -LiteralPath $llpTarget -Destination $llpRefreshSeedPath
    foreach ($llpIndex in 1..48) {
        Copy-Item -LiteralPath $llpTarget -Destination (Join-Path $llpLaunchpad ("Scroll Item {0:D2}.exe" -f $llpIndex))
    }

    $llpSettings = [ordered]@{
        SchemaVersion = 2
        LaunchpadFolder = $llpLaunchpad
        Hotkey = 'Alt+9'
        StartWithWindows = $false
        IconSize = 'Medium'
        ViewMode = 'InlineRegions'
        DisplayMode = $(if ($SelfCaptureTransition) { 'Launchpad' } else { 'Spotlight' })
        Language = 'English'
        SpotlightWidth = 980
        SpotlightHeight = 720
        AppSpacing = 8
        WheelSensitivity = 1.0
        ResetSearchOnOpen = $true
        ShowRecentAndFavorites = $true
        TrackLaunchHistory = $false
    } | ConvertTo-Json -Depth 8
    [System.IO.File]::WriteAllText((Join-Path $llpDataDirectory 'settings.json'), $llpSettings, [System.Text.UTF8Encoding]::new($false))
    $llpSearchHistory = [ordered]@{
        SchemaVersion = 1
        Items = @(
            [ordered]@{ StableId = [LightLaunchpadSpotlightProbeNative]::StableItemId($llpRefreshSeedPath); LaunchCount = [uint64]1; LastLaunchedUnixMilliseconds = [uint64]1; Favorite = $true },
            [ordered]@{ StableId = [LightLaunchpadSpotlightProbeNative]::StableItemId((Join-Path $llpLaunchpad 'Beta.exe')); LaunchCount = [uint64]0; LastLaunchedUnixMilliseconds = [uint64]0; Favorite = $true },
            [ordered]@{ StableId = [LightLaunchpadSpotlightProbeNative]::StableItemId($llpRefreshAddedPath); LaunchCount = [uint64]20; LastLaunchedUnixMilliseconds = [uint64]20; Favorite = $true },
            [ordered]@{ StableId = [LightLaunchpadSpotlightProbeNative]::StableItemId($llpRefreshRenamedPath); LaunchCount = [uint64]30; LastLaunchedUnixMilliseconds = [uint64]30; Favorite = $true }
        )
    } | ConvertTo-Json -Depth 8
    [System.IO.File]::WriteAllText((Join-Path $llpDataDirectory 'search-history.json'), $llpSearchHistory, [System.Text.UTF8Encoding]::new($false))

    $llpExecutable = Join-Path $llpOutputDirectory 'LightLaunchpad.NativeUi.exe'
    $llpExecutableBuildIdentity = 'development:spotlightflowtest'
    if ([string]::IsNullOrWhiteSpace($ExistingExecutable)) {
        & (Join-Path $llpRepoRoot 'tools\build-native-ui.ps1') -OutputDirectory $llpOutputDirectory -ProductVersion '1.11.0' -BuildCommit 'spotlightflowtest' -BuildChannel Development | Out-Null
    }
    else {
        $llpExistingPath = (Resolve-Path -LiteralPath $ExistingExecutable -ErrorAction Stop).ProviderPath
        $llpExistingItem = Get-Item -LiteralPath $llpExistingPath -Force
        Assert-True (-not $llpExistingItem.PSIsContainer -and ($llpExistingItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'ExistingExecutable must be an exact regular file.'
        $llpSourceExecutableSha256 = (Get-FileHash -LiteralPath $llpExistingPath -Algorithm SHA256).Hash.ToLowerInvariant()
        Assert-Equal $ExistingExecutableSha256.ToLowerInvariant() $llpSourceExecutableSha256 'ExistingExecutable byte identity mismatch.'
        Assert-True ($llpExistingItem.VersionInfo.ProductVersion.StartsWith('1.11.0-dev+', [StringComparison]::Ordinal)) 'ExistingExecutable PE metadata is not the expected Development product version.'
        Assert-Equal 0 @([LightLaunchpadSpotlightProbeNative]::FindProcessIdsByExecutablePath($llpExistingPath)).Count 'ExistingExecutable is already running; refusing to target another session.'
        Copy-Item -LiteralPath $llpExistingPath -Destination $llpExecutable
        $llpIdentityPath = Join-Path $llpTempRoot 'existing-identity.json'
        $llpIdentityLogPath = Join-Path $llpTempRoot 'existing-identity.log'
        $llpIdentityProcess = Start-Process -FilePath $llpExecutable -ArgumentList @('--diagnostics-file', $llpIdentityPath, '--diagnostics-log-file', $llpIdentityLogPath) -WindowStyle Hidden -PassThru
        try {
            if (-not $llpIdentityProcess.WaitForExit(10000)) { throw 'ExistingExecutable diagnostics exceeded its bound.' }
            Assert-Equal 0 $llpIdentityProcess.ExitCode 'ExistingExecutable diagnostics failed.'
        }
        finally {
            if (-not $llpIdentityProcess.HasExited) { Stop-Process -Id $llpIdentityProcess.Id -Force; $llpIdentityProcess.WaitForExit() }
        }
        $llpIdentity = Get-Content -LiteralPath $llpIdentityPath -Raw -Encoding UTF8 | ConvertFrom-Json
        Assert-Equal 'development' ([string]$llpIdentity.channel) 'ExistingExecutable channel mismatch.'
        Assert-True ([string]$llpIdentity.buildId -eq ('development:' + [string]$llpIdentity.commit) -and -not [string]::IsNullOrWhiteSpace([string]$llpIdentity.commit)) 'The supplied Development executable omitted its build identity.'
        $llpExecutableBuildIdentity = [string]$llpIdentity.buildId
        Assert-Equal $llpExecutable ([string]$llpIdentity.executablePath) 'ExistingExecutable diagnostics ran a different executable.'
        Assert-True (-not [string]::IsNullOrWhiteSpace([string]$llpIdentity.singletonName)) 'ExistingExecutable has no singleton identity.'
        $llpExistingMutex = $null
        if ([System.Threading.Mutex]::TryOpenExisting([string]$llpIdentity.singletonName, [ref]$llpExistingMutex)) {
            $llpExistingMutex.Dispose()
            throw 'A candidate with the same test singleton is already running; serialize GUI tests.'
        }
    }
    $llpExecutableStream = [System.IO.File]::OpenRead($llpExecutable)
    try {
        $llpExecutableHasher = [System.Security.Cryptography.SHA256]::Create()
        try {
            $llpExecutableSha256 = ([System.BitConverter]::ToString($llpExecutableHasher.ComputeHash($llpExecutableStream))).Replace('-', '').ToLowerInvariant()
        }
        finally { $llpExecutableHasher.Dispose() }
    }
    finally { $llpExecutableStream.Dispose() }
    if (-not [string]::IsNullOrWhiteSpace($ExistingExecutable)) {
        Assert-Equal $llpSourceExecutableSha256 $llpExecutableSha256 'The isolated Development executable copy changed bytes.'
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
        $llpArguments = @(
            '--spotlight-flow-probe-file', $llpProbePath,
            '--spotlight-flow-ready-file', $llpReadyPath,
            '--diagnostics-log-file', $llpLogPath,
            '--test-monitor-device', $llpTestMonitorDevice,
            '--adaptive-test-high-contrast', $(if ($llpEvidenceSolid -and $EvidencePolicy -eq 'high-contrast') { '1' } else { '0' }),
            '--adaptive-test-transparency', $(if ($llpEvidenceSolid) { '0' } else { '1' }),
            '--adaptive-test-animations', $(if ($EvidenceOnly -and $EvidencePolicy -eq 'reduced-motion') { '0' } else { '1' })
        )
        if ($EvidenceDpi -ne 0) { $llpArguments += @('--adaptive-test-dpi', [string]$EvidenceDpi) }
        # Ownership/freeze evidence keeps a second desktop texture and the hidden
        # worker alive. Performance must exercise the normal production teardown.
        if (-not $PerformanceOnly -and -not $HiddenResourcesOnly -and -not $DisplayExperienceOnly -and -not $llpEvidenceSolid) { $llpArguments += '--spotlight-ownership-probe' }
        if ($MaterialFailure -ne 'None') {
            $llpArguments += @('--material-force-failure', $MaterialFailure)
        }
        if ($SelfCaptureTransition) {
            $llpArguments += @(
                '--material-force-failure', 'initialization',
                '--spotlight-force-self-capture-evidence',
                '--adaptive-test-high-contrast', '0',
                '--adaptive-test-transparency', '1'
            )
        }
        if ($TransparentTransitionFailure) {
            $llpArguments += '--spotlight-force-transparent-transition-failure'
        }
        if ($HideSceneRace) {
            $llpArguments += @('--spotlight-force-transparent-transition-failure', '--spotlight-force-hide-scene-race')
        }
        if ($LatestHideRace -ne 'None') {
            $llpLatestHideMode = if ($LatestHideRace -eq 'ShowHide') { 'show-hide' } else { 'submit-hide' }
            $llpArguments += @('--spotlight-force-transparent-transition-failure', '--spotlight-force-latest-hide-race', $llpLatestHideMode)
        }
        if ($ComposeHideLifetime) {
            $llpArguments += '--spotlight-force-compose-hide-lifetime'
        }
        $llpProcess = Start-Process -FilePath $llpExecutable -ArgumentList $llpArguments -WindowStyle Hidden -PassThru
        Write-Output "METRIC SpotlightExecutable pid=$($llpProcess.Id) sha256=$llpExecutableSha256 buildIdentity=$llpExecutableBuildIdentity"
    }
    finally {
        $env:APPDATA = $llpPriorAppData
        $env:LOCALAPPDATA = $llpPriorLocalAppData
        $env:USERPROFILE = $llpPriorUserProfile
        $env:LLP_FLOW_MARKER = $llpPriorMarker
    }

    Wait-LlpCondition { Test-Path -LiteralPath $llpReadyPath } 12000 'The Spotlight probe catalog did not become ready.'
    $llpReady = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpReadyPath | ConvertFrom-Json
    Assert-Equal 52 ([int]$llpReady.itemCount) 'Spotlight probe catalog item count mismatch.'
    Assert-Equal $(if ($SelfCaptureTransition) { 'Launchpad' } else { 'Spotlight' }) ([string]$llpReady.displayMode) 'Spotlight probe loaded the wrong initial display mode.'
    $llpCatalogGeneration = [uint64]$llpReady.catalogGeneration
    $llpWindow = [LightLaunchpadSpotlightProbeNative]::FindWindowForProcess([uint32]$llpProcess.Id)
    Assert-True ($llpWindow -ne [IntPtr]::Zero) 'Could not discover the hidden real NativeUi window.'
    $llpColdHiddenPrivateBytes = if ($PerformanceOnly -or $HiddenResourcesOnly) {
        [uint64]([LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)[0])
    }
    else { [uint64]0 }
    $llpMemorySamples = @()
    $llpMemoryClock = [System.Diagnostics.Stopwatch]::StartNew()
    $llpFirstHideClock = $null
    function Save-LlpMemoryMap([string]$Stage) {
        if (-not $MemoryMap) { return }
        $llpMemoryBefore = [uint64]([LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)[0])
        $llpMap = [LightLaunchpadSpotlightProbeNative]::ReadMemoryMap($llpProcess.Handle)
        $llpProcess.Refresh()
        $script:llpMemorySamples += [pscustomobject]@{
            stage = $Stage
            capturedUtc = [DateTime]::UtcNow.ToString('o')
            elapsedSinceColdMilliseconds = $llpMemoryClock.Elapsed.TotalMilliseconds
            elapsedSinceFirstHideMilliseconds = $(if ($null -ne $script:llpFirstHideClock) { $script:llpFirstHideClock.Elapsed.TotalMilliseconds } else { $null })
            privateBytesBeforeScan = $llpMemoryBefore
            privateBytes = [uint64]([LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)[0])
            threadCount = $llpProcess.Threads.Count
            memoryMap = $llpMap
        }
        $llpMemoryEvidenceRoot = [System.IO.Path]::GetFullPath($EvidenceDirectory)
        New-Item -ItemType Directory -Force -Path $llpMemoryEvidenceRoot | Out-Null
        Assert-True (((Get-Item -LiteralPath $llpMemoryEvidenceRoot -Force).Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Memory map evidence root must not be a reparse point.'
        [ordered]@{
            executableSha256 = $llpExecutableSha256
            buildIdentity = $llpExecutableBuildIdentity
            rendererEvidenceMode = $false
            materialFailure = $MaterialFailure
            measurement = 'Read-only, non-atomic VirtualQueryEx metadata; not allocation ownership or latency evidence. Stage times are minimum waits; use measured elapsed fields. MEM_IMAGE/MEM_MAPPED may contain private copy-on-write pages and do not reconcile exactly with PrivateUsage. ReservedBytes is not committed memory.'
            samples = $script:llpMemorySamples
        } | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $llpMemoryEvidenceRoot 'memory-map.json') -Encoding UTF8
    }
    Save-LlpMemoryMap 'cold-hidden'

    $llpVisibleInteractions = 0
    Assert-Equal $llpTestMonitorDevice ([string]$llpReady.monitorDevice) 'Hidden Spotlight test window was not fixed to DISPLAY1 before interaction.'
    $llpPreInteractionRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
    Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpPreInteractionRect)) 'Could not inspect the hidden Spotlight window before interaction.'
    Assert-True (
        $llpPreInteractionRect.Left -ge [int]$llpReady.monitorBounds.left -and
        $llpPreInteractionRect.Top -ge [int]$llpReady.monitorBounds.top -and
        $llpPreInteractionRect.Right -le [int]$llpReady.monitorBounds.right -and
        $llpPreInteractionRect.Bottom -le [int]$llpReady.monitorBounds.bottom
    ) 'Hidden Spotlight test window escaped DISPLAY1 before interaction.'
    Assert-Equal 0 $llpVisibleInteractions 'Spotlight performed a visible interaction before DISPLAY1 containment was asserted.'
    if ($DisplayExperienceOnly) {
        $llpDisplayBackgroundProcess = Start-Process -FilePath $llpDisplayBackgroundExecutable -ArgumentList @('--case', '0') -WindowStyle Hidden -PassThru
        Wait-LlpCondition {
            $script:llpDisplayBackgroundWindow = [LightLaunchpadSpotlightProbeNative]::FindWindowForProcess([uint32]$llpDisplayBackgroundProcess.Id)
            $script:llpDisplayBackgroundWindow -ne [IntPtr]::Zero -and [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($script:llpDisplayBackgroundWindow)
        } 5000 'The constant DISPLAY1 background did not become visible.'
        $llpDisplayBackgroundRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpDisplayBackgroundWindow, [ref]$llpDisplayBackgroundRect)) 'Could not inspect the owned background geometry.'
        Assert-Equal ([int]$llpReady.monitorBounds.left) $llpDisplayBackgroundRect.Left 'The background escaped DISPLAY1 (left).'
        Assert-Equal ([int]$llpReady.monitorBounds.top) $llpDisplayBackgroundRect.Top 'The background escaped DISPLAY1 (top).'
        Assert-Equal ([int]$llpReady.monitorBounds.right) $llpDisplayBackgroundRect.Right 'The background escaped DISPLAY1 (right).'
        Assert-Equal ([int]$llpReady.monitorBounds.bottom) $llpDisplayBackgroundRect.Bottom 'The background escaped DISPLAY1 (bottom).'
        [void][LightLaunchpadSpotlightProbeNative]::SetForegroundWindow($llpDisplayBackgroundWindow)
        [void][LightLaunchpadSpotlightProbeNative]::DwmFlush()
    }
    if ($EvidenceBackgroundWindow -ne 0) {
        $llpEvidenceBackground = [IntPtr]::new([int64]$EvidenceBackgroundWindow)
        Assert-True ([LightLaunchpadSpotlightProbeNative]::IsWindow($llpEvidenceBackground)) 'The exact evidence background window disappeared before Spotlight interaction.'
        Assert-True ([LightLaunchpadSpotlightProbeNative]::SetWindowPos($llpEvidenceBackground, [IntPtr]::Zero, 0, 0, 0, 0, 0x0013)) 'Could not place the evidence background above the desktop before Spotlight interaction.'
        Assert-True ([LightLaunchpadSpotlightProbeNative]::UpdateWindow($llpEvidenceBackground)) 'Could not synchronously repaint the evidence background before Spotlight interaction.'
        [void][LightLaunchpadSpotlightProbeNative]::DwmFlush()
        $llpEvidenceDc = [LightLaunchpadSpotlightProbeNative]::GetDC([IntPtr]::Zero)
        try {
            $llpEvidencePrePixel = [LightLaunchpadSpotlightProbeNative]::GetPixel($llpEvidenceDc, $llpPreInteractionRect.Left, $llpPreInteractionRect.Top)
        }
        finally { if ($llpEvidenceDc -ne [IntPtr]::Zero) { [void][LightLaunchpadSpotlightProbeNative]::ReleaseDC([IntPtr]::Zero, $llpEvidenceDc) } }
        Write-Output "METRIC SpotlightEvidenceBackgroundPreInteraction pixel=$llpEvidencePrePixel"
    }
    if ($EvidenceOnly) {
        Assert-True ($null -ne $llpReady.PSObject.Properties['readySnapshotProtocolVersion'] -and [int]$llpReady.readySnapshotProtocolVersion -eq 1) 'This development executable lacks the acknowledged read-only snapshot protocol.'
    }
    ++$llpVisibleInteractions
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
    Assert-True ([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)) 'First Alt+D path did not show Spotlight.'
    if ($EvidenceOnly) {
        Wait-LlpCondition {
            $script:llpMonitorReady = Get-LlpReadyState -SnapshotOnly
            return $null -ne $script:llpMonitorReady
        } 3000 'Visible Spotlight evidence did not publish an acknowledged monitor snapshot.'
    }
    else { $script:llpMonitorReady = Get-LlpReadyState }
    Assert-Equal $llpTestMonitorDevice ([string]$llpMonitorReady.monitorDevice) 'Visible Spotlight test window was not fixed to DISPLAY1.'
    $llpOffsetTargetRect = $null
    $llpOffsetRequiredActivation = [uint64]0
    if ($EvidenceOnly -and ($EvidenceWindowOffsetX -ne 0 -or $EvidenceWindowOffsetY -ne 0)) {
        Assert-Equal ([uint32]$llpProcess.Id) ([LightLaunchpadSpotlightProbeNative]::WindowProcessId($llpWindow)) 'Refusing to offset a HWND not owned by the exact evidence process.'
        $llpOffsetOriginalRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpOffsetOriginalRect)) 'Could not inspect the owned HWND before explicit offset.'
        $llpOffsetTargetRect = Get-LlpEvidenceWindowOffsetRect $llpOffsetOriginalRect $llpMonitorReady.monitorBounds $EvidenceWindowOffsetX $EvidenceWindowOffsetY
        $llpOffsetActivationBefore = [uint64]$llpMonitorReady.materialRequestedActivation
        Assert-True ([LightLaunchpadSpotlightProbeNative]::SetWindowPos($llpWindow, [IntPtr]::Zero, $llpOffsetTargetRect.left, $llpOffsetTargetRect.top, 0, 0, 0x0015)) 'Could not move the exact owned evidence HWND without resizing or changing activation/Z-order.'
        # The compositor crop is bound to its ShowRequest, not WM_MOVE. Reuse
        # the existing Development rebuild hook to bind the actual moved HWND.
        if (-not $llpEvidenceSolid) { [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::new([uint64]3), [IntPtr]::Zero) }
        else { [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero) }
        Wait-LlpCondition {
            $script:llpMonitorReady = Get-LlpReadyState -SnapshotOnly
            return $null -ne $script:llpMonitorReady
        } 3000 'Moved Spotlight evidence did not publish an acknowledged monitor snapshot.'
        if (-not $llpEvidenceSolid) {
            $llpOffsetRequiredActivation = [uint64]$llpMonitorReady.materialRequestedActivation
            Assert-True ($llpOffsetRequiredActivation -gt $llpOffsetActivationBefore) 'The explicit HWND move did not request a new material activation with its actual position.'
        }
    }
    $llpWindowRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
    Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpWindowRect)) 'Could not inspect the visible Spotlight test window rectangle.'
    Assert-True (
        $llpWindowRect.Left -ge [int]$llpMonitorReady.monitorBounds.left -and
        $llpWindowRect.Top -ge [int]$llpMonitorReady.monitorBounds.top -and
        $llpWindowRect.Right -le [int]$llpMonitorReady.monitorBounds.right -and
        $llpWindowRect.Bottom -le [int]$llpMonitorReady.monitorBounds.bottom
    ) 'Visible Spotlight test window escaped the requested DISPLAY1 bounds.'
    if ($null -ne $llpOffsetTargetRect) {
        foreach ($llpEdge in @('left', 'top', 'right', 'bottom')) { Assert-Equal ([int]$llpOffsetTargetRect.$llpEdge) ([int]$llpWindowRect.$llpEdge) 'The evidence move changed physical size or did not reach its explicit target.' }
        Write-Output "METRIC SpotlightEvidenceWindowOffset xPx=$EvidenceWindowOffsetX yPx=$EvidenceWindowOffsetY scope=explicit-owned-HWND-test-fixture-not-centered-layout"
    }
    if ($EvidenceBackgroundWindow -ne 0) {
        $llpEvidenceDc = [LightLaunchpadSpotlightProbeNative]::GetDC([IntPtr]::Zero)
        try {
            $llpEvidenceVisiblePixel = [LightLaunchpadSpotlightProbeNative]::GetPixel($llpEvidenceDc, $llpWindowRect.Left, $llpWindowRect.Top)
        }
        finally { if ($llpEvidenceDc -ne [IntPtr]::Zero) { [void][LightLaunchpadSpotlightProbeNative]::ReleaseDC([IntPtr]::Zero, $llpEvidenceDc) } }
        Write-Output "METRIC SpotlightEvidenceBackgroundVisible pixel=$llpEvidenceVisiblePixel"
    }
    Write-Output "METRIC SpotlightMonitor device=$([string]$llpMonitorReady.monitorDevice) window=$($llpWindowRect.Left),$($llpWindowRect.Top),$($llpWindowRect.Right),$($llpWindowRect.Bottom) bounds=$([int]$llpMonitorReady.monitorBounds.left),$([int]$llpMonitorReady.monitorBounds.top),$([int]$llpMonitorReady.monitorBounds.right),$([int]$llpMonitorReady.monitorBounds.bottom)"
    if ($SelfCaptureTransition) {
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1004), [IntPtr]::Zero)
        $llpSettingsWindow = [IntPtr]::Zero
        Wait-LlpCondition { $script:llpSettingsWindow = [LightLaunchpadSpotlightProbeNative]::FindOtherVisibleWindowForProcess([uint32]$llpProcess.Id, $llpWindow); $script:llpSettingsWindow -ne [IntPtr]::Zero } 5000 'Visible Launchpad did not open Settings for the self-capture transition.'
        $llpSettingsRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpSettingsWindow, [ref]$llpSettingsRect)) 'Could not inspect self-capture Settings geometry.'
        Assert-True (
            $llpSettingsRect.Left -ge [int]$llpMonitorReady.monitorBounds.left -and
            $llpSettingsRect.Top -ge [int]$llpMonitorReady.monitorBounds.top -and
            $llpSettingsRect.Right -le [int]$llpMonitorReady.monitorBounds.right -and
            $llpSettingsRect.Bottom -le [int]$llpMonitorReady.monitorBounds.bottom
        ) 'The self-capture Settings window escaped DISPLAY1.'
        $llpDisplayModeCombo = [LightLaunchpadSpotlightProbeNative]::GetDlgItem($llpSettingsWindow, 3004)
        Assert-Equal 1 ([int64][LightLaunchpadSpotlightProbeNative]::SendMessage($llpDisplayModeCombo, 0x014E, [UIntPtr]::new([uint64]1), [IntPtr]::Zero)) 'Could not select Spotlight for the self-capture transition.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0111, [UIntPtr]::new([uint64]3012), [IntPtr]::Zero)
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpSelfCaptureApplyReady = Get-LlpReadyState
        $llpSelfCaptureAppliedSettings = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $llpDataDirectory 'settings.json') | ConvertFrom-Json
        Write-Output "METRIC SpotlightSelfCaptureApply readyMode=$([string]$llpSelfCaptureApplyReady.displayMode) persistedMode=$([string]$llpSelfCaptureAppliedSettings.DisplayMode) solidSurface=$([bool]$llpSelfCaptureApplyReady.solidSurface) evidenceActive=$([bool]$llpSelfCaptureApplyReady.spotlightSelfCaptureEvidenceActive) evidenceCaptured=$([bool]$llpSelfCaptureApplyReady.spotlightSelfCaptureEvidenceCaptured) settingsVisible=$([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpSettingsWindow)) mainVisible=$([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow))"
        Wait-LlpCondition {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $script:llpSelfCaptureReady = Get-LlpReadyState
            $null -ne $script:llpSelfCaptureReady -and
                [bool]$script:llpSelfCaptureReady.spotlightSelfCaptureEvidenceCaptured -and
                [string]$script:llpSelfCaptureReady.displayMode -eq 'Spotlight'
        } 10000 'Launchpad-to-Spotlight did not publish self-capture evidence.'
        Write-Output "METRIC SpotlightSelfCaptureMaterial state=$([string]$llpSelfCaptureReady.materialState) path=$([string]$llpSelfCaptureReady.materialPath) failure=$([string]$llpSelfCaptureReady.materialFailure)"
        Assert-Equal 'fallback' ([string]$llpSelfCaptureReady.materialState) 'The self-capture transition did not retain the forced fallback state.'
        Assert-Equal 'fallback' ([string]$llpSelfCaptureReady.materialPath) 'The self-capture transition did not retain direct fallback ownership.'
        Assert-Equal 'ForcedForTest' ([string]$llpSelfCaptureReady.materialFailure) 'The self-capture transition did not retain its forced initialization failure.'
        $llpSelfCaptureWindowRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpSelfCaptureWindowRect)) 'Could not inspect the self-capture fallback window.'
        Assert-True (
            $llpSelfCaptureWindowRect.Left -ge [int]$llpSelfCaptureReady.monitorBounds.left -and
            $llpSelfCaptureWindowRect.Top -ge [int]$llpSelfCaptureReady.monitorBounds.top -and
            $llpSelfCaptureWindowRect.Right -le [int]$llpSelfCaptureReady.monitorBounds.right -and
            $llpSelfCaptureWindowRect.Bottom -le [int]$llpSelfCaptureReady.monitorBounds.bottom
        ) 'The self-capture fallback escaped DISPLAY1.'
        $llpEvidenceRoot = if ([string]::IsNullOrWhiteSpace($EvidenceDirectory)) { $llpTempRoot } else { [System.IO.Path]::GetFullPath($EvidenceDirectory) }
        New-Item -ItemType Directory -Force -Path $llpEvidenceRoot | Out-Null
        $llpSelfCaptureScreenPath = Join-Path $llpEvidenceRoot '00-launchpad-settings-to-spotlight-fallback.png'
        Write-Output "METRIC SpotlightSelfCapturePixels main=$([int]$llpSelfCaptureReady.spotlightSelfCaptureMainMarkerPixels) settings=$([int]$llpSelfCaptureReady.spotlightSelfCaptureSettingsMarkerPixels) settingsWindowExists=$([bool]$llpSelfCaptureReady.settingsWindowExists)"
        Assert-Equal 0 ([int]$llpSelfCaptureReady.spotlightSelfCaptureMainMarkerPixels) 'The Spotlight fallback captured pixels owned by the visible Launchpad window.'
        Assert-Equal 0 ([int]$llpSelfCaptureReady.spotlightSelfCaptureSettingsMarkerPixels) 'The Spotlight fallback captured pixels owned by the visible Settings window.'
        Assert-Equal $false ([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpSettingsWindow)) 'Settings remained visible across the exclusion capture boundary.'
        Assert-Equal $false ([bool]$llpSelfCaptureReady.settingsWindowExists) 'The applied Settings window remained alive and suppressed Spotlight blur-close.'
        $llpSelfCaptureOwnershipPixels = Save-LlpScreenEvidence $llpWindow $llpSelfCaptureScreenPath $llpSelfCaptureReady.materialOwnershipProbeBounds
        Assert-True ($llpSelfCaptureOwnershipPixels -ge 240) 'The forced self-capture fallback did not retain complete fallback ownership pixels.'
        Assert-Equal 0 ([int]$llpSelfCaptureReady.spotlightFallbackRegionHeaderCount) 'The self-capture fallback leaked Launchpad region structure.'
        Assert-Equal 0 ([int]$llpSelfCaptureReady.spotlightFallbackFavoriteBadgeCount) 'The self-capture fallback leaked Launchpad favorite badges.'
        Assert-True (@($llpSelfCaptureReady.spotlightFallbackPresentedItemStableIds).Count -gt 1) 'The self-capture fallback did not paint its Spotlight item payload.'
        Assert-Equal $false ([bool]$llpSelfCaptureReady.materialDirectLayerTransparent) 'The forced self-capture fallback did not own its direct pixels.'
        $llpAuxiliaryX = [int]$llpSelfCaptureReady.monitorBounds.right - 300
        $llpAuxiliaryY = [int]$llpSelfCaptureReady.monitorBounds.top + 48
        $llpAuxiliaryWindow = [LightLaunchpadSpotlightProbeNative]::CreateAuxiliaryWindow($llpAuxiliaryX, $llpAuxiliaryY, 240, 160)
        Assert-True ($llpAuxiliaryWindow -ne [IntPtr]::Zero) 'Could not create the DISPLAY1 blur-close focus target.'
        try {
            $llpAuxiliaryRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpAuxiliaryWindow, [ref]$llpAuxiliaryRect)) 'Could not inspect the DISPLAY1 blur-close focus target.'
            Assert-True (
                $llpAuxiliaryRect.Left -ge [int]$llpSelfCaptureReady.monitorBounds.left -and
                $llpAuxiliaryRect.Top -ge [int]$llpSelfCaptureReady.monitorBounds.top -and
                $llpAuxiliaryRect.Right -le [int]$llpSelfCaptureReady.monitorBounds.right -and
                $llpAuxiliaryRect.Bottom -le [int]$llpSelfCaptureReady.monitorBounds.bottom
            ) 'The blur-close focus target escaped DISPLAY1.'
            [void][LightLaunchpadSpotlightProbeNative]::SetForegroundWindow($llpAuxiliaryWindow)
            if ([LightLaunchpadSpotlightProbeNative]::GetForegroundWindow() -ne $llpAuxiliaryWindow) {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0006, [UIntPtr]::Zero, $llpAuxiliaryWindow)
            }
            Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) } 3000 'Spotlight did not hide after real foreground deactivation.'
        }
        finally {
            [void][LightLaunchpadSpotlightProbeNative]::DestroyWindow($llpAuxiliaryWindow)
        }
        Show-LlpWithConfiguredHotkey $llpWindow
        $llpReopenRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpReopenRect)) 'Could not inspect Spotlight after blur-close reopen.'
        Assert-True (
            $llpReopenRect.Left -ge [int]$llpSelfCaptureReady.monitorBounds.left -and
            $llpReopenRect.Top -ge [int]$llpSelfCaptureReady.monitorBounds.top -and
            $llpReopenRect.Right -le [int]$llpSelfCaptureReady.monitorBounds.right -and
            $llpReopenRect.Bottom -le [int]$llpSelfCaptureReady.monitorBounds.bottom
        ) 'Reopened Spotlight escaped DISPLAY1 after blur-close.'
        Write-Output "METRIC SpotlightSelfCaptureTransition monitor=$([string]$llpSelfCaptureReady.monitorDevice) mainMarkerPixels=$([int]$llpSelfCaptureReady.spotlightSelfCaptureMainMarkerPixels) settingsMarkerPixels=$([int]$llpSelfCaptureReady.spotlightSelfCaptureSettingsMarkerPixels) ownershipPixels=$llpSelfCaptureOwnershipPixels settingsVisible=$([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpSettingsWindow)) blurClosed=True reopened=True screenshot='$llpSelfCaptureScreenPath'"
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Self-capture transition probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Self-capture transition probe exit code mismatch.'
        Write-Output 'PASS SpotlightFlow_LaunchpadToSpotlightFallbackExcludesOwnedWindows'
        return
    }
    $llpElement = $null
    $llpValueObject = $null
    $llpValue = $null
    if (-not $EvidenceOnly -and -not $PerformanceOnly -and -not $HiddenResourcesOnly) {
        Wait-LlpCondition {
            $script:llpElement = [System.Windows.Automation.AutomationElement]::FromHandle($llpWindow)
            $script:llpValueObject = $null
            return $null -ne $script:llpElement -and
                $script:llpElement.TryGetCurrentPattern(
                    [System.Windows.Automation.ValuePattern]::Pattern,
                    [ref]$script:llpValueObject)
        } 3000 'Spotlight search Value pattern is unavailable.'
        $llpElement = $script:llpElement
        $llpValueObject = $script:llpValueObject
        $llpValue = [System.Windows.Automation.ValuePattern]$llpValueObject
        Assert-Equal $true $llpElement.Current.HasKeyboardFocus 'Search was not the only focus after Alt+D.'
    }
    if ($ComposeHideLifetime) {
        Wait-LlpCondition {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $script:llpComposeHideReady = Get-LlpReadyState
            $null -ne $script:llpComposeHideReady -and
                [bool]$script:llpComposeHideReady.materialComposeHideLifetimeInjected -and
                [bool]$script:llpComposeHideReady.materialComposeLifetimeProbeCompleted -and
                [string]$script:llpComposeHideReady.materialState -eq 'hidden'
        } 10000 'The deterministic Compose/Hide lifetime probe did not reach Hidden.'
        Assert-Equal $llpTestMonitorDevice ([string]$llpComposeHideReady.monitorDevice) 'The Compose/Hide lifetime probe escaped DISPLAY1.'
        Assert-Equal $false ([bool]$llpComposeHideReady.materialComposeSceneExpiredDuringHide) 'Hide released the immutable scene while renderer Step still held its raw scene view.'
        Write-Output "METRIC SpotlightComposeHideLifetime monitor=$([string]$llpComposeHideReady.monitorDevice) entered=$([bool]$llpComposeHideReady.materialComposeLifetimeProbeEntered) completed=$([bool]$llpComposeHideReady.materialComposeLifetimeProbeCompleted) sceneExpired=$([bool]$llpComposeHideReady.materialComposeSceneExpiredDuringHide) state=$([string]$llpComposeHideReady.materialState)"
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Compose/Hide lifetime probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Compose/Hide lifetime probe exit code mismatch.'
        Write-Output 'PASS SpotlightFlow_HideKeepsSceneAliveUntilComposeReturns'
        return
    }
    if ($HideSceneRace) {
        try {
            Wait-LlpCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpHideSceneRaceReady = Get-LlpReadyState
                $null -ne $script:llpHideSceneRaceReady -and
                    [bool]$script:llpHideSceneRaceReady.materialHideSceneRaceInjected -and
                    [uint64]$script:llpHideSceneRaceReady.materialCommittedActivation -eq [uint64]$script:llpHideSceneRaceReady.materialHideSceneRaceActivation -and
                    [uint64]$script:llpHideSceneRaceReady.materialPresentedSceneGeneration -ge [uint64]$script:llpHideSceneRaceReady.materialHideSceneRaceGeneration -and
                    [string]$script:llpHideSceneRaceReady.materialState -eq 'live'
            } 10000 'A Submit+Show interleaved with renderer Hide cleanup lost the new immutable scene or activation.'
        }
        catch {
            $llpHideSceneRaceLast = Get-LlpReadyState
            Write-Output "DIAGNOSTIC SpotlightHideSceneRace state=$([string]$llpHideSceneRaceLast.materialState) path=$([string]$llpHideSceneRaceLast.materialPath) requested=$([uint64]$llpHideSceneRaceLast.materialRequestedActivation)/$([uint64]$llpHideSceneRaceLast.materialRequestedSceneGeneration) committed=$([uint64]$llpHideSceneRaceLast.materialCommittedActivation)/$([uint64]$llpHideSceneRaceLast.materialPresentedSceneGeneration) injected=$([bool]$llpHideSceneRaceLast.materialHideSceneRaceInjected) race=$([uint64]$llpHideSceneRaceLast.materialHideSceneRaceActivation)/$([uint64]$llpHideSceneRaceLast.materialHideSceneRaceGeneration)"
            throw
        }
        Assert-Equal $llpTestMonitorDevice ([string]$llpHideSceneRaceReady.monitorDevice) 'The Hide scene-race probe escaped DISPLAY1.'
        Write-Output "METRIC SpotlightHideSceneRace monitor=$([string]$llpHideSceneRaceReady.monitorDevice) activation=$([uint64]$llpHideSceneRaceReady.materialHideSceneRaceActivation) generation=$([uint64]$llpHideSceneRaceReady.materialHideSceneRaceGeneration) committed=$([uint64]$llpHideSceneRaceReady.materialCommittedActivation) presentedGeneration=$([uint64]$llpHideSceneRaceReady.materialPresentedSceneGeneration)"
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Hide scene-race probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Hide scene-race probe exit code mismatch.'
        Write-Output 'PASS SpotlightFlow_HideCleanupPreservesInterleavedSceneAndShow'
        return
    }
    if ($LatestHideRace -ne 'None') {
        try {
            Wait-LlpCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpLatestHideRaceReady = Get-LlpReadyState
                $null -ne $script:llpLatestHideRaceReady -and
                    [bool]$script:llpLatestHideRaceReady.materialLatestHideRaceInjected -and
                    [string]$script:llpLatestHideRaceReady.materialState -ne 'stopping'
            } 10000 'The latest Hide race did not leave its deterministic Stopping barrier.'
        }
        catch {
            $llpLatestHideRaceLast = Get-LlpReadyState
            Write-Output "DIAGNOSTIC SpotlightLatestHideRace mode=$LatestHideRace state=$([string]$llpLatestHideRaceLast.materialState) injected=$([bool]$llpLatestHideRaceLast.materialLatestHideRaceInjected) queued=$([uint64]$llpLatestHideRaceLast.materialQueuedSceneGeneration) current=$([uint64]$llpLatestHideRaceLast.materialCurrentSceneGeneration) showQueued=$([bool]$llpLatestHideRaceLast.materialShowQueued) rebuildQueued=$([bool]$llpLatestHideRaceLast.materialRebuildQueued) requested=$([uint64]$llpLatestHideRaceLast.materialRequestedActivation) committed=$([uint64]$llpLatestHideRaceLast.materialCommittedActivation)"
            throw
        }
        Assert-Equal $llpTestMonitorDevice ([string]$llpLatestHideRaceReady.monitorDevice) 'The latest Hide race escaped DISPLAY1.'
        Assert-Equal 'hidden' ([string]$llpLatestHideRaceReady.materialState) 'A Show/Rebuild queued before the latest Hide restarted after teardown.'
        Assert-Equal 0 ([uint64]$llpLatestHideRaceReady.materialQueuedSceneGeneration) 'A scene submitted before the latest Hide remained queued after teardown.'
        Assert-Equal 0 ([uint64]$llpLatestHideRaceReady.materialCurrentSceneGeneration) 'A scene submitted before the latest Hide crossed the hidden boundary.'
        Assert-Equal $false ([bool]$llpLatestHideRaceReady.materialShowQueued) 'The latest Hide did not cancel a queued Show.'
        Assert-Equal $false ([bool]$llpLatestHideRaceReady.materialRebuildQueued) 'The latest Hide did not cancel a queued Rebuild.'
        if ($LatestHideRace -eq 'ShowHide') {
            Assert-True ([uint64]$llpLatestHideRaceReady.materialCommittedActivation -ne [uint64]$llpLatestHideRaceReady.materialLatestHideRaceActivation) 'The Show queued before the latest Hide committed after teardown.'
        }
        Write-Output "METRIC SpotlightLatestHideRace mode=$LatestHideRace monitor=$([string]$llpLatestHideRaceReady.monitorDevice) state=$([string]$llpLatestHideRaceReady.materialState) queuedGeneration=$([uint64]$llpLatestHideRaceReady.materialQueuedSceneGeneration) currentGeneration=$([uint64]$llpLatestHideRaceReady.materialCurrentSceneGeneration) showQueued=$([bool]$llpLatestHideRaceReady.materialShowQueued) activation=$([uint64]$llpLatestHideRaceReady.materialLatestHideRaceActivation) committed=$([uint64]$llpLatestHideRaceReady.materialCommittedActivation)"
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Latest Hide race probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Latest Hide race probe exit code mismatch.'
        Write-Output "PASS SpotlightFlow_LatestHideWinsOver$LatestHideRace"
        return
    }
    if ($TransparentTransitionFailure) {
        Wait-LlpCondition {
            $script:llpTransitionFailureReady = Get-LlpReadyState
            $null -ne $script:llpTransitionFailureReady -and
                [bool]$script:llpTransitionFailureReady.materialTransparentTransitionFailureInjected -and
                [bool]$script:llpTransitionFailureReady.materialTransitionFallbackRestoredAfterHidden
        } 10000 'The forced transparent-layer transition failure did not restore fallback after renderer Hidden.'
        $llpEvidenceRoot = if ([string]::IsNullOrWhiteSpace($EvidenceDirectory)) { $llpTempRoot } else { [System.IO.Path]::GetFullPath($EvidenceDirectory) }
        New-Item -ItemType Directory -Force -Path $llpEvidenceRoot | Out-Null
        $llpTransitionFailureScreenPath = Join-Path $llpEvidenceRoot '00-transition-failure-hidden-fallback.png'
        $llpTransitionFailureMarkerPixels = Save-LlpScreenEvidence $llpWindow $llpTransitionFailureScreenPath $llpTransitionFailureReady.materialOwnershipProbeBounds
        Assert-True ($llpTransitionFailureMarkerPixels -ge 240) 'The real desktop did not show the restored opaque fallback after Hidden acknowledgement.'
        Assert-Equal 'high-fidelity' ([string]$llpTransitionFailureReady.materialTransitionFailurePath) 'The forced direct-layer failure did not occur after a committed DComp frame.'
        Assert-Equal 'live' ([string]$llpTransitionFailureReady.materialTransitionFailureState) 'The forced direct-layer failure did not observe the active committed renderer.'
        Assert-Equal $false ([bool]$llpTransitionFailureReady.materialTransitionDirectTransparentAfterHandler) 'The realistic pre-clear failure did not leave the cached opaque direct layer intact.'
        Assert-Equal $true ([bool]$llpTransitionFailureReady.materialTransitionWindowHiddenAfterFailureHandler) 'The pre-clear failure handler left opaque direct fallback visible over live DComp.'
        Assert-True ([int]$llpTransitionFailureReady.materialTransitionPreHiddenStatusCallbacks -ge 1) 'The deterministic failure flow did not observe a renderer Stopping callback before Hidden.'
        Assert-Equal $false ([bool]$llpTransitionFailureReady.materialTransitionStoppingStatusCallbackSynchronous) 'The renderer delivered its Stopping evidence through a synchronous cross-thread window call.'
        Assert-Equal $false ([bool]$llpTransitionFailureReady.materialTransitionDirectTransparentAfterPreHiddenCallbacks) 'The realistic pre-clear failure unexpectedly discarded cached opaque direct fallback before Hidden.'
        Assert-Equal $true ([bool]$llpTransitionFailureReady.materialTransitionWindowHiddenDuringPreHiddenCallbacks) 'The HWND became visible with opaque fallback before renderer Hidden.'
        Assert-Equal 0 ([int]$llpTransitionFailureReady.materialTransitionPreHiddenVisibleOpaqueOverlapCallbacks) 'A pre-Hidden callback observed visible opaque fallback over live DComp.'
        Assert-Equal 0 ([int]$llpTransitionFailureReady.materialTransitionPreHiddenOpaqueFallbackPaints) 'A pre-Hidden renderer callback painted opaque fallback over the committed DComp frame.'
        Assert-Equal 'hidden' ([string]$llpTransitionFailureReady.materialTransitionFallbackRestoreState) 'Opaque fallback was not restored from the renderer Hidden acknowledgement.'
        Assert-Equal 1 ([int]$llpTransitionFailureReady.materialTransitionHiddenFallbackRestorePaints) 'The Hidden acknowledgement did not restore cached fallback exactly once.'
        Assert-Equal $true ([bool]$llpTransitionFailureReady.materialTransitionWindowVisibleAfterHiddenRestore) 'The current Spotlight activation was not re-shown after the Hidden fallback restore.'
        Assert-Equal 'hidden' ([string]$llpTransitionFailureReady.materialState) 'The failed transparent transition did not finish renderer teardown.'
        Assert-Equal $false ([bool]$llpTransitionFailureReady.materialDirectLayerTransparent) 'The final hidden fallback did not own opaque direct pixels.'
        Write-Output "METRIC SpotlightTransparentTransitionFailure monitor=$([string]$llpTransitionFailureReady.monitorDevice) failureState=$([string]$llpTransitionFailureReady.materialTransitionFailureState) directAfterHandler=$([bool]$llpTransitionFailureReady.materialTransitionDirectTransparentAfterHandler) preHiddenCallbacks=$([int]$llpTransitionFailureReady.materialTransitionPreHiddenStatusCallbacks) preHiddenDirectTransparent=$([bool]$llpTransitionFailureReady.materialTransitionDirectTransparentAfterPreHiddenCallbacks) preHiddenOpaquePaints=$([int]$llpTransitionFailureReady.materialTransitionPreHiddenOpaqueFallbackPaints) restoreState=$([string]$llpTransitionFailureReady.materialTransitionFallbackRestoreState) hiddenRestorePaints=$([int]$llpTransitionFailureReady.materialTransitionHiddenFallbackRestorePaints) markerPixels=$llpTransitionFailureMarkerPixels screenshot='$llpTransitionFailureScreenPath'"
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Transparent-transition failure probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Transparent-transition failure probe exit code mismatch.'
        Write-Output 'PASS SpotlightFlow_TransparentTransitionFailureWaitsForHiddenBeforeFallbackRestore'
        return
    }
    Wait-LlpCondition {
        $script:llpMaterialReady = Get-LlpReadyState
        if ($null -eq $script:llpMaterialReady -or [uint64]$script:llpMaterialReady.materialSceneGeneration -eq 0) { return $false }
        if ($llpEvidenceSolid) {
            return [bool]$script:llpMaterialReady.solidSurface -and
                [string]$script:llpMaterialReady.materialPath -eq 'solid' -and
                [string]$script:llpMaterialReady.materialState -eq 'live'
        }
        if ($MaterialFailure -eq 'None') {
            return [string]$script:llpMaterialReady.materialPath -eq 'high-fidelity' -and
                [string]$script:llpMaterialReady.materialState -eq 'live' -and
                $null -ne $script:llpMaterialReady.PSObject.Properties['materialRequestedActivation'] -and
                $null -ne $script:llpMaterialReady.PSObject.Properties['materialRequestedSceneGeneration'] -and
                $null -ne $script:llpMaterialReady.PSObject.Properties['materialCommittedActivation'] -and
                $null -ne $script:llpMaterialReady.PSObject.Properties['materialPresentedSceneGeneration'] -and
                [uint64]$script:llpMaterialReady.materialRequestedActivation -gt 0 -and
                [uint64]$script:llpMaterialReady.materialCommittedActivation -eq [uint64]$script:llpMaterialReady.materialRequestedActivation -and
                [uint64]$script:llpMaterialReady.materialRequestedSceneGeneration -gt 0 -and
                [uint64]$script:llpMaterialReady.materialPresentedSceneGeneration -ge [uint64]$script:llpMaterialReady.materialRequestedSceneGeneration
        }
        return [string]$script:llpMaterialReady.materialPath -eq 'fallback' -and [string]$script:llpMaterialReady.materialState -eq 'fallback' -and [string]$script:llpMaterialReady.materialFailure -eq 'ForcedForTest'
    } 10000 'Spotlight did not commit the current activation and immutable scene before accepting input.'
    if ($llpOffsetRequiredActivation -ne 0) { Assert-Equal $llpOffsetRequiredActivation ([uint64]$llpMaterialReady.materialCommittedActivation) 'The offset evidence did not commit its exact rebuilt activation.' }
    $llpInitialMaterialGeneration = [uint64]$llpMaterialReady.materialSceneGeneration
    $llpEvidenceRoot = if ([string]::IsNullOrWhiteSpace($EvidenceDirectory)) { $llpTempRoot } else { [System.IO.Path]::GetFullPath($EvidenceDirectory) }
    New-Item -ItemType Directory -Force -Path $llpEvidenceRoot | Out-Null
    if ($DisplayExperienceOnly) {
        Assert-True (((Get-Item -LiteralPath $llpEvidenceRoot -Force).Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Display experience evidence root must not be a reparse point.'
        Assert-Equal $false ($llpArguments -contains '--spotlight-ownership-probe') 'Display experience must use the normal renderer lifecycle.'
        function Wait-LlpDisplayCondition([scriptblock]$Condition, [string]$Message) {
            $llpDisplayDeadline = [DateTime]::UtcNow.AddMilliseconds(5000)
            do {
                # Hidden status callbacks do not publish ready.json themselves.
                # The existing refresh hook is allocation-free while hidden;
                # never send it during the visible timed pixel sequence.
                if (-not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)) {
                    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                }
                if (& $Condition) { return }
                Start-Sleep -Milliseconds 2
            } while ([DateTime]::UtcNow -lt $llpDisplayDeadline)
            if (Test-Path -LiteralPath $llpReadyPath -PathType Leaf) {
                Copy-Item -LiteralPath $llpReadyPath -Destination (Join-Path $llpEvidenceRoot 'display-experience-failure-ready.json')
            }
            Write-Output ("DIAGNOSTIC SpotlightDisplayFailure '$Message' visible=" + [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) + ' ready=' + ((Get-LlpReadyState) | ConvertTo-Json -Depth 12 -Compress))
            throw $Message
        }
        function Get-LlpDisplayP95([double[]]$Samples) {
            Assert-True ($Samples.Count -gt 0) 'A display experience percentile has no samples.'
            $llpOrdered = @($Samples | Sort-Object)
            return [double]$llpOrdered[[Math]::Max(0, [int][Math]::Ceiling($llpOrdered.Count * 0.95) - 1)]
        }
        $llpDisplaySamples = @()
        $llpDisplayEvidence = [ordered]@{
            schemaVersion = 1
            executableSha256 = $llpExecutableSha256
            buildIdentity = $llpExecutableBuildIdentity
            rendererEvidenceMode = $false
            monitorDevice = $llpTestMonitorDevice
            materialFailure = $MaterialFailure
            background = 'Owned MaterialEvidenceBackground light-flat, constant case 0'
            hotkeyInjection = 'WM_HOTKEY to the exact isolated probe HWND, not physical global hotkey dispatch'
            textInjection = 'Committed WM_CHAR F after actual OS foreground and UIA search focus; not an installed-IME test'
            measurement = 'Observed integration latency includes synchronous HWND dispatch, UIA queries and ready-file polling. Normal feedback is actual renderer scene-commit acknowledgement, not a physical onscreen pixel timestamp. Fallback feedback is handler/paint completion. External DwmFlush does not fence this other process or the whole session.'
            normalFeedbackBasis = 'Actual character scene and activation committed by the real renderer; not an onscreen pixel timestamp'
            fallbackFeedbackBasis = 'Actual WM_CHAR handler/paint completion and exact UIA value; not a GPU or onscreen acknowledgement'
            warmOpenCount = 30
            samples = @()
            closeSequence = $null
            closePixelEvidenceStatus = 'NOT_RUN'
        }
        $llpDisplayEvidencePath = Join-Path $llpEvidenceRoot 'display-experience.json'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
        Wait-LlpDisplayCondition {
            $llpState = Get-LlpReadyState
            $null -ne $llpState -and -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) -and [string]$llpState.materialState -eq 'hidden'
        } 'Display experience setup did not finish the first graphics teardown.'
        foreach ($llpDisplayOpen in 1..30) {
            [void][LightLaunchpadSpotlightProbeNative]::SetForegroundWindow($llpDisplayBackgroundWindow)
            $llpDisplayClock = [System.Diagnostics.Stopwatch]::StartNew()
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
            Wait-LlpDisplayCondition {
                [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) -and
                    [LightLaunchpadSpotlightProbeNative]::GetForegroundWindow() -eq $llpWindow -and $llpElement.Current.HasKeyboardFocus
            } "Warm open $llpDisplayOpen did not give the owned HWND actual foreground and UIA search focus."
            $llpForegroundReadyMs = $llpDisplayClock.Elapsed.TotalMilliseconds
            Assert-Equal '' ([string]$llpValue.Current.Value) "Warm open $llpDisplayOpen retained text despite ResetSearchOnOpen."
            # Cancel ambient composition explicitly: WM_CHAR below is a committed
            # text integration test and cannot stand in for installed IME input.
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x010E, [UIntPtr]::Zero, [IntPtr]::Zero)
            $llpBeforeCharacter = Get-LlpReadyState
            $llpBeforeCharacterGeneration = [uint64]$llpBeforeCharacter.materialSceneGeneration
            $llpFullMaterialObservedMs = $null
            if ($MaterialFailure -eq 'None' -and [string]$llpBeforeCharacter.materialState -eq 'live' -and
                [uint64]$llpBeforeCharacter.materialCommittedActivation -eq [uint64]$llpBeforeCharacter.materialRequestedActivation) {
                $llpFullMaterialObservedMs = $llpDisplayClock.Elapsed.TotalMilliseconds
            }
            Assert-Equal $llpWindow ([LightLaunchpadSpotlightProbeNative]::GetForegroundWindow()) 'Foreground changed before committed-character dispatch.'
            Assert-Equal $true $llpElement.Current.HasKeyboardFocus 'Search focus changed before committed-character dispatch.'
            $llpCharacterStartedMs = $llpDisplayClock.Elapsed.TotalMilliseconds
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0102, [UIntPtr]::new([uint64][char]'F'), [IntPtr]::Zero)
            Assert-Equal 'F' ([string]$llpValue.Current.Value) "Warm open $llpDisplayOpen did not accept exactly the first committed character."
            $llpCharacterAcceptedMs = $llpDisplayClock.Elapsed.TotalMilliseconds
            Wait-LlpDisplayCondition {
                $script:llpDisplayReady = Get-LlpReadyState
                $null -ne $script:llpDisplayReady -and [string]$script:llpDisplayReady.searchValue -eq 'F' -and
                    [uint64]$script:llpDisplayReady.materialSceneGeneration -gt $llpBeforeCharacterGeneration
            } "Warm open $llpDisplayOpen did not submit its actual character scene."
            $llpCharacterGeneration = [uint64]$llpDisplayReady.materialSceneGeneration
            if ($MaterialFailure -eq 'None') {
                Wait-LlpDisplayCondition {
                    $script:llpDisplayReady = Get-LlpReadyState
                    $null -ne $script:llpDisplayReady -and [string]$script:llpDisplayReady.searchValue -eq 'F' -and
                        [string]$script:llpDisplayReady.materialPath -eq 'high-fidelity' -and [string]$script:llpDisplayReady.materialState -eq 'live' -and
                        [uint64]$script:llpDisplayReady.materialCommittedActivation -eq [uint64]$script:llpDisplayReady.materialRequestedActivation -and
                        [uint64]$script:llpDisplayReady.materialPresentedSceneGeneration -ge $llpCharacterGeneration
                } "Warm open $llpDisplayOpen did not commit the character scene in the actual high-fidelity renderer."
                if ($null -eq $llpFullMaterialObservedMs) { $llpFullMaterialObservedMs = $llpDisplayClock.Elapsed.TotalMilliseconds }
                Assert-Equal $true ([bool]$llpDisplayReady.materialDirectLayerTransparent) 'Opaque direct pixels overlap the committed material.'
            }
            else {
                Assert-Equal 'fallback' ([string]$llpDisplayReady.materialPath) 'Forced fallback unexpectedly used a GPU material path.'
                Assert-Equal 'ForcedForTest' ([string]$llpDisplayReady.materialFailure) 'Forced fallback lost its initialization failure identity.'
            }
            Assert-Equal 0 ([LightLaunchpadSpotlightProbeNative]::DwmFlush()) 'Could not synchronize actual first-character presentation.'
            $llpCharacterFeedbackMs = $llpDisplayClock.Elapsed.TotalMilliseconds
            $llpDisplaySamples += [pscustomobject]@{
                index = $llpDisplayOpen
                foregroundAndSearchFocusMs = [Math]::Round($llpForegroundReadyMs, 3)
                firstCharacterDispatchedMs = [Math]::Round($llpCharacterStartedMs, 3)
                firstCharacterAcceptedMs = [Math]::Round($llpCharacterAcceptedMs, 3)
                firstCharacterHandlerAndUiaMs = [Math]::Round($llpCharacterAcceptedMs - $llpCharacterStartedMs, 3)
                firstCharacterFeedbackMs = [Math]::Round($llpCharacterFeedbackMs - $llpCharacterStartedMs, 3)
                hotkeyToCharacterFeedbackMs = [Math]::Round($llpCharacterFeedbackMs, 3)
                hotkeyToFullMaterialObservedMs = $(if ($null -ne $llpFullMaterialObservedMs) { [Math]::Round($llpFullMaterialObservedMs, 3) } else { $null })
                exactSearchValue = [string]$llpValue.Current.Value
                foregroundWindow = [uint64]$llpWindow.ToInt64()
                uiaSearchFocused = [bool]$llpElement.Current.HasKeyboardFocus
                characterSceneGeneration = $llpCharacterGeneration
                committedActivation = [uint64]$llpDisplayReady.materialCommittedActivation
                presentedSceneGeneration = [uint64]$llpDisplayReady.materialPresentedSceneGeneration
                lastOpenTiming = $(if ($null -ne $llpDisplayReady.PSObject.Properties['lastOpenTiming']) { $llpDisplayReady.lastOpenTiming } else { $null })
            }
            $llpDisplayEvidence.samples = $llpDisplaySamples
            $llpDisplayEvidence | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $llpDisplayEvidencePath -Encoding UTF8
            if ($llpDisplayOpen -lt 30) {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
                Wait-LlpDisplayCondition {
                    $llpState = Get-LlpReadyState
                    $null -ne $llpState -and -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) -and [string]$llpState.materialState -eq 'hidden'
                } "Warm close $llpDisplayOpen did not complete the normal hidden teardown."
            }
        }
        $llpDisplayEvidence.firstCharacterAcceptedP95Ms = [Math]::Round((Get-LlpDisplayP95 @($llpDisplaySamples | ForEach-Object { [double]$_.firstCharacterAcceptedMs })), 3)
        $llpDisplayEvidence.firstCharacterFeedbackP95Ms = [Math]::Round((Get-LlpDisplayP95 @($llpDisplaySamples | ForEach-Object { [double]$_.firstCharacterFeedbackMs })), 3)
        $llpDisplayEvidence.hotkeyToCharacterFeedbackP95Ms = [Math]::Round((Get-LlpDisplayP95 @($llpDisplaySamples | ForEach-Object { [double]$_.hotkeyToCharacterFeedbackMs })), 3)
        # Finish normal opening/focus motion before measuring a real close. Do
        # not refresh 0x804B during sampling: that would submit extra scenes.
        Start-Sleep -Milliseconds 250
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpFadeReady = Get-LlpReadyState
        Assert-Equal $false ([bool]$llpFadeReady.motionActive) 'Close fade baseline retained opening/focus motion.'
        if ($MaterialFailure -eq 'None') {
            Assert-Equal 'high-fidelity' ([string]$llpFadeReady.materialPath) 'Close fade must exercise actual high-fidelity composition.'
            Assert-Equal 'live' ([string]$llpFadeReady.materialState) 'Close fade must not use frozen evidence.'
            Assert-Equal $true ([bool]$llpFadeReady.materialDirectLayerTransparent) 'Close fade retained opaque direct fallback pixels.'
        }
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpWindowRect)) 'Close fade window geometry disappeared.'
        $llpRoiX = $llpWindowRect.Left + [int](($llpWindowRect.Right - $llpWindowRect.Left) * 0.75)
        $llpRoiY = $llpWindowRect.Top + [int](($llpWindowRect.Bottom - $llpWindowRect.Top) * 0.75)
        $llpBackgroundIdentity = [LightLaunchpadSpotlightProbeNative]::SendMessage($llpDisplayBackgroundWindow, 0x804A, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpSequence = [LightLaunchpadDisplayExperienceProbe]::CaptureClose($llpWindow, [uint32]$llpProcess.Id, $llpRoiX, $llpRoiY, 64, 64, $llpEvidenceRoot)
        $llpDisplayEvidence.closeSequence = $llpSequence
        $llpDisplayEvidence.closeRoi = [ordered]@{ x = $llpRoiX; y = $llpRoiY; width = 64; height = 64 }
        Assert-Equal $llpBackgroundIdentity ([LightLaunchpadSpotlightProbeNative]::SendMessage($llpDisplayBackgroundWindow, 0x804A, [UIntPtr]::Zero, [IntPtr]::Zero)) 'The controlled background advanced during close sampling.'
        if ($MaterialFailure -eq 'None' -and $llpSequence.SamplingDisplayAffinity -eq 0x11 -and $llpSequence.OpenToHiddenPixelDistance -lt 5.0) {
            $llpDisplayEvidence.closePixelEvidenceStatus = 'INCONCLUSIVE_CAPTURE_EXCLUDED'
            $llpDisplayEvidence.closePixelEvidenceLimitation = 'The actual Live HWND used WDA_EXCLUDEFROMCAPTURE and external BitBlt had insufficient visible-to-hidden contrast. GPU opacity pixels are not verified; capture exclusion was not disabled.'
            Write-Output 'INCONCLUSIVE SpotlightFlow_HighFidelityClosePixels: actual WDA_EXCLUDEFROMCAPTURE excludes observable screen pixels; this is not a pixel PASS.'
        }
        else {
            $llpDisplayEvidence.closePixelEvidenceStatus = 'FAIL'
            $llpDisplayEvidence | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $llpDisplayEvidencePath -Encoding UTF8
            Assert-True ($llpSequence.OpenToHiddenPixelDistance -ge 5.0) 'Close fade ROI lacks visible-to-hidden pixel contrast; it cannot prove opacity.'
            Assert-True ($llpSequence.IntermediateVisibleFrames -ge 2 -and $llpSequence.IntermediateRange -ge 0.15) 'Real composed pixels did not show multiple distinct intermediate opacity frames before hide.'
            $llpDisplayEvidence.closePixelEvidenceStatus = 'PASS'
        }
        $llpDisplayEvidence | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $llpDisplayEvidencePath -Encoding UTF8
        Wait-LlpDisplayCondition {
            $llpState = Get-LlpReadyState
            $null -ne $llpState -and [string]$llpState.materialState -eq 'hidden'
        } 'Close fade did not release its normal renderer resources.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Display experience probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Display experience probe exit code mismatch.'
        Write-Output "METRIC SpotlightDisplayExperience failure=$MaterialFailure characterAcceptedP95Ms=$($llpDisplayEvidence.firstCharacterAcceptedP95Ms) characterFeedbackP95Ms=$($llpDisplayEvidence.firstCharacterFeedbackP95Ms) hotkeyToFeedbackP95Ms=$($llpDisplayEvidence.hotkeyToCharacterFeedbackP95Ms) intermediateCloseFrames=$($llpSequence.IntermediateVisibleFrames) closeContrast=$($llpSequence.OpenToHiddenPixelDistance)"
        Write-Output "PASS SpotlightFlow_DisplayExperience_FirstCommittedCharacter materialFailure=$MaterialFailure"
        if ($llpDisplayEvidence.closePixelEvidenceStatus -eq 'PASS') {
            Write-Output "PASS SpotlightFlow_DisplayExperience_RealCloseFade materialFailure=$MaterialFailure"
        }
        return
    }
    if ($HiddenResourcesOnly) {
        $llpResourceRootItem = Get-Item -LiteralPath $llpEvidenceRoot -Force
        Assert-True (($llpResourceRootItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Hidden resource evidence root must not be a reparse point.'
        $llpResourceSamples = @()
        function Save-LlpResourceSample([string]$Stage) {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $llpState = Get-LlpReadyState
            Assert-True ($null -ne $llpState) 'Resource ownership snapshot is missing.'
            foreach ($llpField in @('directRendererResident', 'spotlightLayerResident', 'spotlightBackdropResident', 'residentIconCount', 'pendingIconCount', 'hiddenIconResults')) {
                Assert-True ($null -ne $llpState.PSObject.Properties[$llpField]) "Resource ownership field '$llpField' is missing."
            }
            $llpProcess.Refresh()
            $script:llpResourceSamples += [pscustomobject]@{
                stage = $Stage
                privateBytes = [uint64]([LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)[0])
                threadCount = $llpProcess.Threads.Count
                handleCount = $llpProcess.HandleCount
                gdiObjectCount = [LightLaunchpadSpotlightProbeNative]::GetGuiResources($llpProcess.Handle, 0)
                userObjectCount = [LightLaunchpadSpotlightProbeNative]::GetGuiResources($llpProcess.Handle, 1)
                state = $llpState
            }
            [ordered]@{
                executableSha256 = $llpExecutableSha256
                buildIdentity = $llpExecutableBuildIdentity
                rendererEvidenceMode = ($llpArguments -contains '--spotlight-ownership-probe')
                materialFailure = $MaterialFailure
                coldHiddenPrivateBytes = $llpColdHiddenPrivateBytes
                samples = $script:llpResourceSamples
            } | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'hidden-resources.json') -Encoding UTF8
            Save-LlpMemoryMap $Stage
            return $llpState
        }
        [void](Save-LlpResourceSample 'visible')
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::new([uint64]6), [IntPtr]::Zero)
        $llpPendingIcons = Save-LlpResourceSample 'visible-pending-icons'
        Assert-True ([int]$llpPendingIcons.pendingIconCount -gt 0) 'The real Shell broker did not have icons pending before hide.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
        Wait-LlpCondition {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $llpState = Get-LlpReadyState
            -not [bool]$llpState.windowVisible -and [string]$llpState.materialState -eq 'hidden'
        } 5000 'Resource regression did not finish hiding.'
        if ($MemoryMap) { $script:llpFirstHideClock = [System.Diagnostics.Stopwatch]::StartNew() }
        [void](Save-LlpResourceSample 'hidden')
        # A queued paint is legal while hidden. It must validate the update region
        # without recreating the just-released DIBs, text renderer or icon requests.
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x000F, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpAfterPaint = Save-LlpResourceSample 'hidden-after-paint'
        Assert-Equal $false ([bool]$llpAfterPaint.directRendererResident) 'Hidden WM_PAINT recreated the direct renderer.'
        Assert-Equal $false ([bool]$llpAfterPaint.spotlightLayerResident) 'Hidden WM_PAINT recreated the Spotlight DIB layer.'
        Assert-Equal $false ([bool]$llpAfterPaint.spotlightBackdropResident) 'Hidden WM_PAINT retained the captured desktop.'
        Assert-Equal 0 ([int]$llpAfterPaint.residentIconCount) 'Hidden WM_PAINT retained late resident icons.'
        Start-Sleep -Milliseconds 2000
        $llpHiddenIdle = Save-LlpResourceSample 'hidden-after-idle'
        Assert-True ([uint64]$llpHiddenIdle.hiddenIconResults -ge ([uint64]$llpPendingIcons.hiddenIconResults + [uint64]$llpPendingIcons.pendingIconCount)) 'The real Shell icon completions did not cross the hide boundary.'
        Assert-Equal $false ([bool]$llpHiddenIdle.directRendererResident) 'Hidden idle messages recreated the direct renderer.'
        Assert-Equal $false ([bool]$llpHiddenIdle.spotlightLayerResident) 'Hidden idle messages recreated the Spotlight DIB layer.'
        Assert-Equal 0 ([int]$llpHiddenIdle.residentIconCount) 'Late icon completions retained icons while hidden.'
        Assert-Equal 0 ([int]$llpHiddenIdle.pendingIconCount) 'Hidden icon completions left requests pending.'
        if ($MemoryMap) {
            foreach ($llpIdleSeconds in @(4, 6, 8, 10, 20, 30)) {
                $llpIdleWait = [int][Math]::Max(0, $llpIdleSeconds * 1000 - $script:llpFirstHideClock.Elapsed.TotalMilliseconds)
                if ($llpIdleWait -gt 0) { Start-Sleep -Milliseconds $llpIdleWait }
                [void](Save-LlpResourceSample "hidden-after-$($llpIdleSeconds)s")
            }
        }
        # Verify pre-show drawing and the full visible path still work on reopen.
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
        Wait-LlpCondition {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $llpState = Get-LlpReadyState
            [bool]$llpState.windowVisible -and $(if ($MaterialFailure -eq 'None') {
                [string]$llpState.materialState -eq 'live' -and [uint64]$llpState.materialCommittedActivation -eq [uint64]$llpState.materialRequestedActivation -and
                    [uint64]$llpState.materialPresentedSceneGeneration -ge [uint64]$llpState.materialRequestedSceneGeneration
            } else { [string]$llpState.materialState -eq 'fallback' })
        } 10000 'Hidden resource fix broke the visible material path on reopen.'
        [void](Save-LlpResourceSample 'reopened')
        if ($MemoryMap) {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
            Wait-LlpCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $llpState = Get-LlpReadyState
                -not [bool]$llpState.windowVisible -and [string]$llpState.materialState -eq 'hidden'
            } 5000 'Memory diagnostic did not finish the second hide.'
            Start-Sleep -Milliseconds 2000
            [void](Save-LlpResourceSample 'hidden-after-reopen-idle')
        }
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Hidden resource regression did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Hidden resource regression exit code mismatch.'
        Write-Output "PASS SpotlightFlow_HiddenPaintAndLateCompletionStayReleased materialFailure=$MaterialFailure"
        return
    }
    if ($PerformanceOnly) {
        $llpPerformanceRootItem = Get-Item -LiteralPath $llpEvidenceRoot -Force
        Assert-True (($llpPerformanceRootItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Performance evidence root must not be a reparse point.'
        function Get-LlpP95([double[]]$Samples) {
            Assert-True ($Samples.Count -gt 0) 'A performance percentile had no samples.'
            $llpSortedSamples = @($Samples | Sort-Object)
            return [double]$llpSortedSamples[[Math]::Min($llpSortedSamples.Count - 1, [Math]::Max(0, [int][Math]::Ceiling($llpSortedSamples.Count * 0.95) - 1))]
        }
        function Get-LlpCpuPercent([uint64[]]$Before, [uint64[]]$After, [double]$ElapsedSeconds) {
            $llpCpuSeconds = [double](($After[2] - $Before[2]) + ($After[3] - $Before[3])) / 10000000.0
            return $llpCpuSeconds / [Math]::Max(0.001, $ElapsedSeconds) * 100.0 / [Math]::Max(1, [Environment]::ProcessorCount)
        }
        function Save-LlpPerformanceFailure([string]$Message, [int]$TimeoutMilliseconds) {
            # Failure observation only: no input, refresh message, retry, or
            # sampler shutdown is permitted here.
            $llpFailureReady = Get-LlpReadyState
            $llpFailureForeground = [LightLaunchpadSpotlightProbeNative]::GetForegroundWindow()
            $llpFailureVisible = [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)
            $llpFailureSampler = if ($llpVisibleMemorySampler) {
                [ordered]@{
                    observedSampleCount = [uint32]$llpVisibleMemorySampler.SampleCount
                    observedPrivatePeakBytes = [uint64]$llpVisibleMemorySampler.PeakPrivateBytes
                    source = 'best-effort reads from the still-running exact-HWND sampler; not a joined final sample or passing performance result'
                }
            } else { $null }
            Write-Output "DIAGNOSTIC SpotlightPerformanceTimeout message='$Message' actualForegroundHwnd=$llpFailureForeground actualVisible=$llpFailureVisible readyVisible=$([bool]$llpFailureReady.windowVisible) motionActive=$([bool]$llpFailureReady.motionActive) motionTargetVisible=$([bool]$llpFailureReady.motionTargetVisible) motionOpacity=$([double]$llpFailureReady.motionOpacity) query='$([string]$llpFailureReady.searchValue)' focus=$([string]$llpFailureReady.focus) path=$([string]$llpFailureReady.materialPath) state=$([string]$llpFailureReady.materialState) scene=$([uint64]$llpFailureReady.materialSceneGeneration) presentedScene=$([uint64]$llpFailureReady.materialPresentedSceneGeneration) presentedFrames=$([uint64]$llpFailureReady.materialPresentedFrames)"
            foreach ($llpFailureName in @('performance-failure-ready.json', 'performance-failure.json')) {
                $llpFailurePath = Join-Path $llpEvidenceRoot $llpFailureName
                if (Test-Path -LiteralPath $llpFailurePath) {
                    $llpFailureItem = Get-Item -LiteralPath $llpFailurePath -Force
                    Assert-True (-not $llpFailureItem.PSIsContainer -and ($llpFailureItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0) 'Performance failure diagnostic target must be an ordinary file.'
                }
            }
            $llpFailureReady | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'performance-failure-ready.json') -Encoding UTF8
            [ordered]@{
                kind = 'performance-timeout-diagnostic-only'; passed = $false
                observedAtUtc = [DateTime]::UtcNow.ToString('o'); message = $Message; timeoutMilliseconds = $TimeoutMilliseconds
                nativeUiPid = $llpProcess.Id; executableSha256 = $llpExecutableSha256; buildIdentity = $llpExecutableBuildIdentity
                windowHwnd = $llpWindow.ToInt64(); actualForegroundHwnd = $llpFailureForeground.ToInt64(); actualWindowVisible = $llpFailureVisible
                motionActive = [bool]$llpFailureReady.motionActive; motionTargetVisible = [bool]$llpFailureReady.motionTargetVisible; motionOpacity = [double]$llpFailureReady.motionOpacity
                query = [string]$llpFailureReady.searchValue; focus = [string]$llpFailureReady.focus
                materialPath = [string]$llpFailureReady.materialPath; materialState = [string]$llpFailureReady.materialState
                sceneGeneration = [uint64]$llpFailureReady.materialSceneGeneration; presentedSceneGeneration = [uint64]$llpFailureReady.materialPresentedSceneGeneration; presentedFrames = [uint64]$llpFailureReady.materialPresentedFrames
                ongoingVisibleMemorySampling = $llpFailureSampler
                readySnapshot = 'performance-failure-ready.json'
            } | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'performance-failure.json') -Encoding UTF8
        }
        function Wait-LlpPerformanceCondition([scriptblock]$Condition, [int]$TimeoutMilliseconds, [string]$Message) {
            $llpDeadline = [DateTime]::UtcNow.AddMilliseconds($TimeoutMilliseconds)
            do {
                if (& $Condition) { return }
                Start-Sleep -Milliseconds 2
            } while ([DateTime]::UtcNow -lt $llpDeadline)
            try { Save-LlpPerformanceFailure $Message $TimeoutMilliseconds }
            catch { Write-Warning "Could not retain the performance timeout diagnostic: $($_.Exception.Message)" }
            throw $Message
        }

        # Drive the production WM_HOTKEY handler on the isolated probe HWND.
        # A user's protected LLP instance may already own the global Alt+9 registration.
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
        try {
            Wait-LlpPerformanceCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpPerformanceReady = Get-LlpReadyState
                -not [bool]$script:llpPerformanceReady.windowVisible -and [string]$script:llpPerformanceReady.materialState -eq 'hidden'
            } 5000 'Performance setup did not reach the hidden warm-open baseline.'
        }
        catch {
            $llpPerformanceLast = Get-LlpReadyState
            Write-Output "DIAGNOSTIC SpotlightPerformanceSetup visible=$([bool]$llpPerformanceLast.windowVisible) focus=$([string]$llpPerformanceLast.focus) query='$([string]$llpPerformanceLast.searchValue)' path=$([string]$llpPerformanceLast.materialPath) state=$([string]$llpPerformanceLast.materialState) requested=$([uint64]$llpPerformanceLast.materialRequestedActivation) committed=$([uint64]$llpPerformanceLast.materialCommittedActivation)"
            throw
        }
        $llpVisiblePerformanceBefore = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        $llpInitialHiddenPrivateBytes = [uint64]$llpVisiblePerformanceBefore[0]
        $llpHiddenTimeline = @()
        $llpHiddenTimer = [Diagnostics.Stopwatch]::StartNew()
        foreach ($llpSampleAtMs in @(0, 250, 2000)) {
            $llpRemainingMs = $llpSampleAtMs - [int]$llpHiddenTimer.Elapsed.TotalMilliseconds
            if ($llpRemainingMs -gt 0) { Start-Sleep -Milliseconds $llpRemainingMs }
            $llpProcess.Refresh()
            $llpHiddenTimeline += [pscustomobject]@{
                elapsedMilliseconds = [Math]::Round($llpHiddenTimer.Elapsed.TotalMilliseconds, 3)
                privateBytes = [uint64]([LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)[0])
                threadCount = $llpProcess.Threads.Count
            }
        }
        $llpWarmHiddenPrivateBytes = @($llpInitialHiddenPrivateBytes)
        $llpWarmOpenElapsed = @()
        $llpWarmOpenTimings = @()
        $llpVisibleMemorySampler = [LightLaunchpadSpotlightProbeNative+VisibleMemorySampler]::new($llpProcess.Handle, $llpWindow)
        # Pair CPU numerator and denominator after the initial hidden timeline.
        $llpVisiblePerformanceBefore = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        $llpWorkloadTimer = [Diagnostics.Stopwatch]::StartNew()
        foreach ($llpWarmOpen in 1..30) {
            $llpWarmPresentedBefore = [uint64]$llpPerformanceReady.materialPresentedSceneGeneration
            $llpWarmTimer = [System.Diagnostics.Stopwatch]::StartNew()
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
            try {
                Wait-LlpPerformanceCondition {
                    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                    $script:llpPerformanceReady = Get-LlpReadyState
                    [bool]$script:llpPerformanceReady.windowVisible -and
                        [string]$script:llpPerformanceReady.materialPath -eq 'high-fidelity' -and
                        [string]$script:llpPerformanceReady.materialState -eq 'live' -and
                        [uint64]$script:llpPerformanceReady.materialCommittedActivation -eq [uint64]$script:llpPerformanceReady.materialRequestedActivation -and
                        [uint64]$script:llpPerformanceReady.materialPresentedSceneGeneration -gt $llpWarmPresentedBefore
                } 5000 "Warm open $llpWarmOpen did not present its committed material scene."
            }
            catch {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $llpWarmOpenLast = Get-LlpReadyState
                Write-Output "DIAGNOSTIC SpotlightWarmOpen index=$llpWarmOpen visible=$([bool]$llpWarmOpenLast.windowVisible) path=$([string]$llpWarmOpenLast.materialPath) failure=$([string]$llpWarmOpenLast.materialFailure) state=$([string]$llpWarmOpenLast.materialState) requested=$([uint64]$llpWarmOpenLast.materialRequestedActivation) committed=$([uint64]$llpWarmOpenLast.materialCommittedActivation) scene=$([uint64]$llpWarmOpenLast.materialSceneGeneration) presentedScene=$([uint64]$llpWarmOpenLast.materialPresentedSceneGeneration) acquired=$([uint64]$llpWarmOpenLast.materialAcquiredFrames) presented=$([uint64]$llpWarmOpenLast.materialPresentedFrames) dropped=$([uint64]$llpWarmOpenLast.materialDroppedScenes)"
                throw
            }
            $llpWarmTimer.Stop()
            $llpWarmOpenElapsed += [double]$llpWarmTimer.Elapsed.TotalMilliseconds
            if ($null -ne $llpPerformanceReady.PSObject.Properties['lastOpenTiming']) {
                $llpWarmOpenTimings += $llpPerformanceReady.lastOpenTiming
            }
            if ($llpWarmOpen -lt 30) {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
                try {
                    Wait-LlpPerformanceCondition {
                        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                        $script:llpPerformanceReady = Get-LlpReadyState
                        -not [bool]$script:llpPerformanceReady.windowVisible -and [string]$script:llpPerformanceReady.materialState -eq 'hidden'
                    } 5000 "Warm open $llpWarmOpen did not return to Hidden."
                }
                catch {
                    $llpWarmCloseLast = Get-LlpReadyState
                    Write-Output "DIAGNOSTIC SpotlightWarmClose index=$llpWarmOpen visible=$([bool]$llpWarmCloseLast.windowVisible) focus=$([string]$llpWarmCloseLast.focus) path=$([string]$llpWarmCloseLast.materialPath) state=$([string]$llpWarmCloseLast.materialState) motionActive=$([bool]$llpWarmCloseLast.motionActive) motionTargetVisible=$([bool]$llpWarmCloseLast.motionTargetVisible) motionOpacity=$([double]$llpWarmCloseLast.motionOpacity)"
                    throw
                }
                $llpWarmHiddenPrivateBytes += [uint64]([LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)[0])
            }
        }
        $llpPerformanceReady = Get-LlpReadyState
        $llpRecordedOpenSamples = @($llpPerformanceReady.hotkeyInputReadyMs | ForEach-Object { [double]$_ })
        Assert-True ($llpRecordedOpenSamples.Count -ge 30) 'Performance flow did not record 30 warm input-ready samples.'
        $llpWarmInputSamples = @($llpRecordedOpenSamples | Select-Object -Last 30)
        $llpHotkeyP95 = Get-LlpP95 $llpWarmInputSamples

        # Normalize the probe's hover state so frame zero is a real visual change
        # even when the physical cursor happened to remain over the first result.
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x02A3, [UIntPtr]::Zero, [IntPtr]::Zero)
        [void][LightLaunchpadSpotlightProbeNative]::UpdateWindow($llpWindow)
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpPerformanceReady = Get-LlpReadyState
        $llpNormalizationScene = [uint64]$llpPerformanceReady.materialSceneGeneration
        Wait-LlpPerformanceCondition {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $script:llpPerformanceReady = Get-LlpReadyState
            [uint64]$script:llpPerformanceReady.materialPresentedSceneGeneration -ge $llpNormalizationScene
        } 1000 'The normalized hover baseline was not presented.'
        $llpInteractionPresentedBefore = [uint64]$llpPerformanceReady.materialPresentedFrames
        foreach ($llpInteraction in 0..599) {
            $llpInteractionSceneBefore = [uint64]$llpPerformanceReady.materialSceneGeneration
            Send-LlpKey $llpWindow 0x09
            Wait-LlpPerformanceCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpPerformanceReady = Get-LlpReadyState
                [uint64]$script:llpPerformanceReady.materialSceneGeneration -gt $llpInteractionSceneBefore
            } 1000 "Visible interaction $llpInteraction did not create a new material scene."
            $llpInteractionScene = [uint64]$llpPerformanceReady.materialSceneGeneration
            Wait-LlpPerformanceCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpPerformanceReady = Get-LlpReadyState
                [uint64]$script:llpPerformanceReady.materialPresentedSceneGeneration -ge $llpInteractionScene
            } 1000 "Visible interaction frame $llpInteraction was not presented."
        }
        $llpInteractionPresentedAfter = [uint64]$llpPerformanceReady.materialPresentedFrames
        Assert-True (($llpInteractionPresentedAfter - $llpInteractionPresentedBefore) -ge 600) 'The renderer did not present all 600 paced interaction frames.'

        $llpFocusFeedbackSamples = @()
        foreach ($llpFocusChange in 1..20) {
            $llpFocusBefore = [string]$llpPerformanceReady.focus
            $llpFocusSceneBefore = [uint64]$llpPerformanceReady.materialPresentedSceneGeneration
            $llpFocusTimer = [System.Diagnostics.Stopwatch]::StartNew()
            Send-LlpKey $llpWindow 0x09
            Wait-LlpPerformanceCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpPerformanceReady = Get-LlpReadyState
                [string]$script:llpPerformanceReady.focus -ne $llpFocusBefore -and
                    [uint64]$script:llpPerformanceReady.materialSceneGeneration -gt $llpFocusSceneBefore
            } 1000 "Focus change $llpFocusChange did not create a new material scene."
            $llpFocusScene = [uint64]$llpPerformanceReady.materialSceneGeneration
            Wait-LlpPerformanceCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpPerformanceReady = Get-LlpReadyState
                [string]$script:llpPerformanceReady.focus -ne $llpFocusBefore -and
                    [uint64]$script:llpPerformanceReady.materialPresentedSceneGeneration -ge $llpFocusScene
            } 1000 "Focus change $llpFocusChange was not presented."
            $llpFocusTimer.Stop()
            $llpFocusFeedbackSamples += [double]$llpFocusTimer.Elapsed.TotalMilliseconds
        }
        $llpFocusP95 = Get-LlpP95 $llpFocusFeedbackSamples
        $llpVisiblePerformanceAfter = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        $llpWorkloadTimer.Stop()
        $llpVisibleMemorySampler.Dispose()
        Assert-True ($llpVisibleMemorySampler.SampleCount -gt 0) 'The visible Private Bytes sampler did not observe the workload.'
        $llpVisibleElapsed = $llpWorkloadTimer.Elapsed.TotalSeconds
        $llpVisibleCpuPercent = Get-LlpCpuPercent $llpVisiblePerformanceBefore $llpVisiblePerformanceAfter $llpVisibleElapsed

        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0312, [UIntPtr]::new([uint64]0x4C55), [IntPtr]::Zero)
        try {
            Wait-LlpPerformanceCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpPerformanceReady = Get-LlpReadyState
                -not [bool]$script:llpPerformanceReady.windowVisible -and [string]$script:llpPerformanceReady.materialState -eq 'hidden'
            } 5000 'Performance flow did not enter Hidden for the two-second observation.'
        }
        catch {
            $llpPerformanceLast = Get-LlpReadyState
            Write-Output "DIAGNOSTIC SpotlightPerformanceClose visible=$([bool]$llpPerformanceLast.windowVisible) focus=$([string]$llpPerformanceLast.focus) path=$([string]$llpPerformanceLast.materialPath) state=$([string]$llpPerformanceLast.materialState) motionActive=$([bool]$llpPerformanceLast.motionActive) motionTargetVisible=$([bool]$llpPerformanceLast.motionTargetVisible) motionOpacity=$([double]$llpPerformanceLast.motionOpacity)"
            throw
        }
        $llpHiddenPresentedBefore = [uint64]$llpPerformanceReady.materialPresentedFrames
        $llpHiddenAcquiredBefore = [uint64]$llpPerformanceReady.materialAcquiredFrames
        $llpHiddenPerformanceBefore = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        $llpHiddenStarted = [DateTime]::UtcNow
        Start-Sleep -Milliseconds 2000
        $llpHiddenElapsed = ([DateTime]::UtcNow - $llpHiddenStarted).TotalSeconds
        $llpHiddenPerformanceAfter = [LightLaunchpadSpotlightProbeNative]::GetProcessPerformance($llpProcess.Handle)
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        Start-Sleep -Milliseconds 100
        $llpPerformanceReady = Get-LlpReadyState
        $llpHiddenPresentedAfter = [uint64]$llpPerformanceReady.materialPresentedFrames
        $llpHiddenAcquiredAfter = [uint64]$llpPerformanceReady.materialAcquiredFrames
        $llpHiddenCpuPercent = Get-LlpCpuPercent $llpHiddenPerformanceBefore $llpHiddenPerformanceAfter $llpHiddenElapsed
        $llpHiddenPrivateGrowthBytes = [uint64][Math]::Max(
            0,
            [double]([uint64]$llpHiddenPerformanceAfter[0] - $llpInitialHiddenPrivateBytes))

        $llpPerformanceEvidence = [ordered]@{
            schemaVersion = 1
            executableSha256 = $llpExecutableSha256
            buildIdentity = $llpExecutableBuildIdentity
            rendererEvidenceMode = ($llpArguments -contains '--spotlight-ownership-probe')
            hotkeyInjection = 'WM_HOTKEY to isolated probe HWND'
            monitorDevice = [string]$llpPerformanceReady.monitorDevice
            effectiveDpi = [int]$llpPerformanceReady.effectiveDpi
            warmOpenCount = 30
            warmOpenObservedP95Ms = [Math]::Round((Get-LlpP95 $llpWarmOpenElapsed), 3)
            warmOpenTimings = $llpWarmOpenTimings
            hotkeyToInputReadyP95Ms = [Math]::Round($llpHotkeyP95, 3)
            interactionFrameCount = 600
            interactionPattern = 'tab-focus-cycle'
            interactionPresentedDelta = [uint64]($llpInteractionPresentedAfter - $llpInteractionPresentedBefore)
            interactionFrameP95Ms = [Math]::Round([double]$llpPerformanceReady.materialFrameP95Ms, 3)
            focusChangeCount = 20
            focusFeedbackP95Ms = [Math]::Round($llpFocusP95, 3)
            hiddenObservationMilliseconds = [Math]::Round($llpHiddenElapsed * 1000.0, 3)
            hiddenPresentedFramesBefore = $llpHiddenPresentedBefore
            hiddenPresentedFramesAfter = $llpHiddenPresentedAfter
            hiddenAcquiredFramesBefore = $llpHiddenAcquiredBefore
            hiddenAcquiredFramesAfter = $llpHiddenAcquiredAfter
            hiddenCpuPercent = [Math]::Round($llpHiddenCpuPercent, 4)
            hiddenPrivateBytes = [uint64]$llpHiddenPerformanceAfter[0]
            coldHiddenPrivateBytes = $llpColdHiddenPrivateBytes
            initialHiddenPrivateBytes = $llpInitialHiddenPrivateBytes
            initialHiddenTimeline = $llpHiddenTimeline
            hiddenPrivateGateBasis = 'growth after first complete graphics teardown'
            hiddenPrivateGrowthBytes = $llpHiddenPrivateGrowthBytes
            warmHiddenPrivateBytes = $llpWarmHiddenPrivateBytes
            warmHiddenPrivateMaxBytes = [uint64](($llpWarmHiddenPrivateBytes | Measure-Object -Maximum).Maximum)
            workloadCpuPercent = [Math]::Round($llpVisibleCpuPercent, 4)
            workloadElapsedSeconds = [Math]::Round($llpVisibleElapsed, 6)
            workloadCpuScope = '30 warm opens and hides, 600 interaction frames, 20 focus changes; excludes initial hidden timeline and final hidden observation'
            visibleCpuPercent = [Math]::Round($llpVisibleCpuPercent, 4)
            visibleCpuPercentMeasurement = 'compatibility alias of workloadCpuPercent, not visible-only CPU'
            visiblePrivateBytes = [uint64]$llpVisiblePerformanceAfter[0]
            visibleSampledPrivatePeakBytes = [uint64]$llpVisibleMemorySampler.PeakPrivateBytes
            visiblePrivateSampling = [ordered]@{
                source = 'test-host thread: exact-process GetProcessMemoryInfo while exact HWND IsWindowVisible'
                requestedIntervalMilliseconds = [LightLaunchpadSpotlightProbeNative+VisibleMemorySampler]::RequestedIntervalMs
                sampleCount = [uint32]$llpVisibleMemorySampler.SampleCount
                minimumVisibleSampleGapMilliseconds = [Math]::Round($llpVisibleMemorySampler.MinimumVisibleSampleGapMs, 3)
                maximumVisibleSampleGapMilliseconds = [Math]::Round($llpVisibleMemorySampler.MaximumVisibleSampleGapMs, 3)
                coverage = '30 warm opens, 600 interaction frames, 20 focus changes; stopped and joined before hidden CPU observation'
                limitation = 'highest observed visible Private Bytes, not a continuous maximum; visible-sample gaps include intentionally hidden intervals'
            }
            visibleWorkingSetBytes = [uint64]$llpVisiblePerformanceAfter[1]
            adapter = [string]$llpPerformanceReady.materialAdapter
            output = [string]$llpPerformanceReady.materialOutput
            acquiredFrames = [uint64]$llpPerformanceReady.materialAcquiredFrames
            presentedFrames = [uint64]$llpPerformanceReady.materialPresentedFrames
            droppedScenes = [uint64]$llpPerformanceReady.materialDroppedScenes
            firstFrameMs = [double]$llpPerformanceReady.materialFirstFrameMs
            deviceRebuilds = [uint64]$llpPerformanceReady.materialDeviceRebuilds
        }
        $llpPerformancePath = Join-Path $llpEvidenceRoot 'performance.json'
        $llpPerformanceEvidence | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $llpPerformancePath -Encoding UTF8
        Write-Output "METRIC SpotlightPerformance hotkeyP95Ms=$([double]$llpPerformanceEvidence.hotkeyToInputReadyP95Ms) frameP95Ms=$([double]$llpPerformanceEvidence.interactionFrameP95Ms) focusP95Ms=$([double]$llpPerformanceEvidence.focusFeedbackP95Ms) hiddenCpuPercent=$([double]$llpPerformanceEvidence.hiddenCpuPercent) hiddenPrivateBytes=$([uint64]$llpPerformanceEvidence.hiddenPrivateBytes) hiddenPrivateGrowthBytes=$([uint64]$llpPerformanceEvidence.hiddenPrivateGrowthBytes)"
        if ($PostWorkloadMemoryTimeline) { Save-LlpPostWorkloadMemoryTimeline }
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Performance probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Performance probe exit code mismatch.'
        Write-Output 'PASS SpotlightFlow_Performance'
        return
    }
    if ($EvidenceOnly) {
        $llpInitialScreenPath = Join-Path $llpEvidenceRoot '00-live-ownership.png'
        function Write-LlpEvidenceBarrierFailure([uint64]$FinalSceneTarget, [string]$Phase = 'presentation') {
            $llpFailureReady = Get-LlpReadyState
            Write-Output ("DIAGNOSTIC SpotlightEvidenceBarrier phase=$Phase finalSceneTarget=$FinalSceneTarget ready=" + (($llpFailureReady | Select-Object materialSceneGeneration, materialPresentedSceneGeneration, materialPresentedFrames, materialState, motionActive, motionOpacity) | ConvertTo-Json -Compress))
            if ($null -ne $llpFailureReady) {
                $llpFailureReady | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'evidence-failure-ready.json') -Encoding UTF8
            }
            [ordered]@{
                phase = $Phase
                finalSceneTarget = $FinalSceneTarget
                actualVisible = [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)
                actualForegroundHwnd = [LightLaunchpadSpotlightProbeNative]::GetForegroundWindow().ToInt64()
                observedUtc = [DateTime]::UtcNow.ToString('o')
            } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'evidence-failure-context.json') -Encoding UTF8
        }
        if ($EvidenceDpi -ne 0) { Assert-Equal $EvidenceDpi ([int]$llpMaterialReady.effectiveDpi) 'Evidence DPI override did not reach the actual window layout.' }
        Assert-Equal ($EvidencePolicy -eq 'reduced-motion') ([bool]$llpMaterialReady.reducedMotion) 'Evidence reduced-motion policy mismatch.'
        Assert-Equal $llpEvidenceSolid ([bool]$llpMaterialReady.solidSurface) 'Evidence solid-surface policy mismatch.'
        Assert-Equal ($EvidencePolicy -eq 'high-contrast') ([bool]$llpMaterialReady.highContrast) 'Evidence high-contrast policy mismatch.'
        Wait-LlpCondition {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
            if ($null -eq $script:llpMaterialReady) { return $false }
            return -not [bool]$script:llpMaterialReady.motionActive -and [double]$script:llpMaterialReady.motionOpacity -ge 0.999
        } 5000 'Evidence capture did not reach a fully visible, settled opening.'
        # The same actual fixture input is required on controlled and real
        # desktops; the optional background HWND owns only backdrop control.
        $llpEvidenceQueryGeneration = [uint64]$llpMaterialReady.materialSceneGeneration
        Send-LlpText $llpWindow 'Flow'
        Wait-LlpCondition {
            $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
            if ($null -eq $script:llpMaterialReady) { return $false }
            return [string]$script:llpMaterialReady.searchValue -eq 'Flow' -and
                [uint64]$script:llpMaterialReady.materialSceneGeneration -gt $llpEvidenceQueryGeneration -and
                ($llpEvidenceSolid -or [string]$script:llpMaterialReady.materialPath -eq 'high-fidelity') -and
                [string]$script:llpMaterialReady.materialState -eq 'live' -and
                ($llpEvidenceSolid -or [uint64]$script:llpMaterialReady.materialPresentedSceneGeneration -ge [uint64]$script:llpMaterialReady.materialSceneGeneration)
        } 5000 'Material evidence did not present the exact Flow query.'
        $llpEvidenceFocusGeneration = [uint64]$llpMaterialReady.materialSceneGeneration
        Send-LlpKey $llpWindow 0x28
        Wait-LlpCondition {
            $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
            if ($null -eq $script:llpMaterialReady) { return $false }
            return [string]$script:llpMaterialReady.focus -eq 'results' -and
                [uint64]$script:llpMaterialReady.materialSceneGeneration -gt $llpEvidenceFocusGeneration -and
                ($llpEvidenceSolid -or [string]$script:llpMaterialReady.materialPath -eq 'high-fidelity') -and
                [string]$script:llpMaterialReady.materialState -eq 'live' -and
                ($llpEvidenceSolid -or [uint64]$script:llpMaterialReady.materialPresentedSceneGeneration -ge [uint64]$script:llpMaterialReady.materialSceneGeneration)
        } 5000 'Material evidence did not present the exact focused-result state.'
        if ($EvidenceFocusTarget -eq 'auxiliary') {
            $llpEvidenceAuxiliaryGeneration = [uint64]$llpMaterialReady.materialSceneGeneration
            Send-LlpKey $llpWindow 0x09
            Wait-LlpCondition {
                $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                if ($null -eq $script:llpMaterialReady) { return $false }
                return [string]$script:llpMaterialReady.focus -eq 'auxiliary' -and
                    [uint64]$script:llpMaterialReady.materialSceneGeneration -gt $llpEvidenceAuxiliaryGeneration -and
                    [string]$script:llpMaterialReady.materialPath -eq 'high-fidelity' -and
                    [string]$script:llpMaterialReady.materialState -eq 'live' -and
                    [bool]$script:llpMaterialReady.materialAuxiliaryRendered -and
                    [bool]$script:llpMaterialReady.materialAuxiliaryFocused -and
                    [uint64]$script:llpMaterialReady.materialAuxiliarySceneGeneration -eq [uint64]$script:llpMaterialReady.materialSceneGeneration -and
                    [uint64]$script:llpMaterialReady.materialPresentedSceneGeneration -eq [uint64]$script:llpMaterialReady.materialSceneGeneration
            } 5000 'Actual Tab input did not commit auxiliary focus without a focused result.'
        }
        Assert-LlpEvidenceFocusState $llpMaterialReady $EvidenceFocusTarget
        Write-Output "METRIC SpotlightEvidenceState query='$([string]$llpMaterialReady.searchValue)' focus=$([string]$llpMaterialReady.focus) filtered=$([int]$llpMaterialReady.filteredCount) scene=$([uint64]$llpMaterialReady.materialSceneGeneration)"
        if (-not $llpEvidenceSolid) {
            Assert-Equal 1 ([int]$llpMaterialReady.materialDirectLayerHitMaskAlpha) 'High-fidelity composition must preserve its minimal real-input underlay, not an all-zero layered bitmap.'
            foreach ($llpHitRegionName in @('search', 'result', 'auxiliary')) {
                $llpHitRegion = if ($llpHitRegionName -eq 'result') { $llpMaterialReady.firstHit } else { $llpMaterialReady.scene.$llpHitRegionName }
                Assert-True ($null -ne $llpHitRegion) "Actual $llpHitRegionName hit geometry is absent."
                $llpHitScreenX = [int]$llpWindowRect.Left + [int][Math]::Floor(([double]$llpHitRegion.left + [double]$llpHitRegion.right) / 2)
                $llpHitScreenY = [int]$llpWindowRect.Top + [int][Math]::Floor(([double]$llpHitRegion.top + [double]$llpHitRegion.bottom) / 2)
                $llpRegionOwner = [LightLaunchpadSpotlightProbeNative]::PointOwners($llpHitScreenX, $llpHitScreenY)
                Write-Output "METRIC SpotlightEvidenceInputHit region=$llpHitRegionName point=$llpHitScreenX,$llpHitScreenY rootHwnd=$($llpRegionOwner.rootHwnd) rootPid=$($llpRegionOwner.rootOwner.pid)"
                Assert-Equal ($llpWindow.ToInt64()) ([long]$llpRegionOwner.rootHwnd) "Actual $llpHitRegionName input passes through the visible glass."
                Assert-Equal ([uint32]$llpProcess.Id) ([uint32]$llpRegionOwner.rootOwner.pid) "Actual $llpHitRegionName input belongs to a different process."
            }
            if ($EvidenceBackgroundWindow -ne 0) {
                foreach ($llpOutsideHitPoint in @(
                    @([int]$llpWindowRect.Left, [int]$llpWindowRect.Top),
                    @(([int]$llpWindowRect.Right - 1), [int]$llpWindowRect.Top),
                    @([int]$llpWindowRect.Left, ([int]$llpWindowRect.Bottom - 1)),
                    @(([int]$llpWindowRect.Right - 1), ([int]$llpWindowRect.Bottom - 1)))) {
                    $llpOutsideOwner = [LightLaunchpadSpotlightProbeNative]::PointOwners($llpOutsideHitPoint[0], $llpOutsideHitPoint[1])
                    Write-Output "METRIC SpotlightEvidenceOutsideHit point=$($llpOutsideHitPoint[0]),$($llpOutsideHitPoint[1]) rootHwnd=$($llpOutsideOwner.rootHwnd)"
                    Assert-Equal ([long]$EvidenceBackgroundWindow) ([long]$llpOutsideOwner.rootHwnd) 'The transparent rounded corner no longer passes through to the exact owned background.'
                }
            }
        }
        if ($EvidenceInteraction -ne 'neutral') {
            $llpLightFramesBefore = [uint64]$llpMaterialReady.materialPresentedFrames
            $llpLightInsetPx = [int][Math]::Round(46.0 * [int]$llpMaterialReady.effectiveDpi / 96.0)
            $llpLightX = $llpLightInsetPx
            $llpLightY = $llpLightInsetPx
            if ($EvidenceInteraction -eq 'bottom-right') {
                $llpLightX = $llpWindowRect.Right - $llpWindowRect.Left - $llpLightInsetPx
                $llpLightY = $llpWindowRect.Bottom - $llpWindowRect.Top - [int][Math]::Round(96.0 * [int]$llpMaterialReady.effectiveDpi / 96.0)
            }
            # Keep optical pointer comparisons off every interactive surface.
            # All result tiles are clipped to the actual contentClip rectangle.
            foreach ($llpLightRegionName in @('search', 'contentClip', 'auxiliary')) {
                $llpLightRegion = $llpMaterialReady.scene.$llpLightRegionName
                Assert-True ($null -ne $llpLightRegion) "Actual $llpLightRegionName geometry was omitted before optical pointer input."
                Assert-True (-not ($llpLightX -ge [int]$llpLightRegion.left -and $llpLightX -lt [int]$llpLightRegion.right -and $llpLightY -ge [int]$llpLightRegion.top -and $llpLightY -lt [int]$llpLightRegion.bottom)) "Optical pointer input intersected actual $llpLightRegionName geometry."
            }
            if ($null -ne $llpMaterialReady.firstHit) {
                $llpLightRegion = $llpMaterialReady.firstHit
                Assert-True (-not ($llpLightX -ge [int]$llpLightRegion.left -and $llpLightX -lt [int]$llpLightRegion.right -and $llpLightY -ge [int]$llpLightRegion.top -and $llpLightY -lt [int]$llpLightRegion.bottom)) 'Optical pointer input intersected the actual focused tile.'
            }
            Assert-Equal ([uint32]$llpProcess.Id) ([LightLaunchpadSpotlightProbeNative]::WindowProcessId($llpWindow)) 'Optical pointer HWND no longer belongs to the exact probe process.'
            $llpPointerWindowRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpPointerWindowRect)) 'Could not inspect the owned HWND before physical optical input.'
            foreach ($llpEdge in @('left', 'top', 'right', 'bottom')) {
                Assert-Equal ([int]$llpWindowRect.$llpEdge) ([int]$llpPointerWindowRect.$llpEdge) 'Optical input HWND moved away from the exact physical fixture rectangle.'
            }
            Assert-True ($llpLightX -ge 0 -and $llpLightX -lt ($llpWindowRect.Right - $llpWindowRect.Left) -and $llpLightY -ge 0 -and $llpLightY -lt ($llpWindowRect.Bottom - $llpWindowRect.Top)) 'Optical input is outside the owned HWND.'
            $llpPhysicalCursorX = [int]$llpWindowRect.Left + $llpLightX
            $llpPhysicalCursorY = [int]$llpWindowRect.Top + $llpLightY
            $llpPointerOwner = [LightLaunchpadSpotlightProbeNative]::PointOwners($llpPhysicalCursorX, $llpPhysicalCursorY)
            Write-Output "METRIC SpotlightEvidencePhysicalPointOwner requestedHwnd=$($llpWindow.ToInt64()) requestedPid=$($llpProcess.Id) pointOwners=$($llpPointerOwner | ConvertTo-Json -Depth 8 -Compress)"
            Assert-Equal ($llpWindow.ToInt64()) ([long]$llpPointerOwner.rootHwnd) 'Physical optical input point is not owned by the exact probe HWND.'
            $llpBeforePhysicalCursor = [LightLaunchpadSpotlightProbeNative+POINT]::new()
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetCursorPos([ref]$llpBeforePhysicalCursor)) 'Could not preserve the original cursor before optical input.'
            $llpEvidenceOriginalCursor = $llpBeforePhysicalCursor
            # WM_MOUSEMOVE alone can immediately receive WM_MOUSELEAVE when
            # the physical cursor remains outside TrackMouseEvent's HWND.
            Assert-True ([LightLaunchpadSpotlightProbeNative]::SetCursorPos($llpPhysicalCursorX, $llpPhysicalCursorY)) 'Could not place the physical optical cursor inside the owned HWND.'
            $llpObservedPhysicalCursor = [LightLaunchpadSpotlightProbeNative+POINT]::new()
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetCursorPos([ref]$llpObservedPhysicalCursor)) 'Could not read back the physical optical cursor.'
            Assert-Equal $llpPhysicalCursorX ([int]$llpObservedPhysicalCursor.X) 'Physical optical cursor X did not reach the requested point.'
            Assert-Equal $llpPhysicalCursorY ([int]$llpObservedPhysicalCursor.Y) 'Physical optical cursor Y did not reach the requested point.'
            Write-Output "METRIC SpotlightEvidencePhysicalCursor original=$($llpEvidenceOriginalCursor.X),$($llpEvidenceOriginalCursor.Y) requested=$llpPhysicalCursorX,$llpPhysicalCursorY observed=$($llpObservedPhysicalCursor.X),$($llpObservedPhysicalCursor.Y) ownedHwnd=$($llpWindow.ToInt64())"
            Write-Output "METRIC SpotlightEvidenceInteraction interaction=$EvidenceInteraction point=$llpLightX,$llpLightY effectiveDpi=$([int]$llpMaterialReady.effectiveDpi) outsideSearchContentAuxiliary=True"
            $llpLightCoordinates = [IntPtr]::new(($llpLightY -shl 16) -bor ($llpLightX -band 0xFFFF))
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0200, [UIntPtr]::Zero, $llpLightCoordinates)
            if (-not $llpEvidenceSolid -and $EvidencePolicy -ne 'reduced-motion') {
                # Let physical movement's queued input reach a presented frame
                # before DOWN; a late no-button MOVE could otherwise clear held.
                Wait-LlpCondition {
                    $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                    if ($null -eq $script:llpMaterialReady) { return $false }
                    return [uint64]$script:llpMaterialReady.materialPresentedFrames -gt $llpLightFramesBefore
                } 5000 'Actual physical pointer input did not produce another presented material frame before press.'
            }
            if ($EvidenceInteraction -eq 'pressed') {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0201, [UIntPtr]::new([uint64]1), $llpLightCoordinates)
                if (-not $llpEvidenceSolid -and $EvidencePolicy -ne 'reduced-motion') {
                    # Observe real Host/timeline input via acknowledged read-only
                    # snapshots; no repaint/scene submission between samples.
                    Wait-LlpCondition {
                        $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                        if ($null -eq $script:llpMaterialReady) { return $false }
                        $script:llpPressIntermediate = [double]$script:llpMaterialReady.motionOpticalPress
                        return $script:llpPressIntermediate -gt 0 -and $script:llpPressIntermediate -lt 1
                    } 1000 'Optical press never published a continuous intermediate Host value.'
                    Wait-LlpCondition {
                        $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                        if ($null -eq $script:llpMaterialReady) { return $false }
                        return [double]$script:llpMaterialReady.motionOpticalPress -eq 1 -and -not [bool]$script:llpMaterialReady.motionActive
                    } 1000 'Held optical press did not settle without an active motion timer.'
                    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0202, [UIntPtr]::Zero, $llpLightCoordinates)
                    Wait-LlpCondition {
                        $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                        if ($null -eq $script:llpMaterialReady) { return $false }
                        $script:llpReleaseIntermediate = [double]$script:llpMaterialReady.motionOpticalPress
                        return $script:llpReleaseIntermediate -gt 0 -and $script:llpReleaseIntermediate -lt 1
                    } 1000 'Optical release never published a continuous intermediate Host value.'
                    Wait-LlpCondition {
                        $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                        if ($null -eq $script:llpMaterialReady) { return $false }
                        return [double]$script:llpMaterialReady.motionOpticalPress -eq 0 -and -not [bool]$script:llpMaterialReady.motionActive
                    } 1000 'Released optical press retained strength or active motion.'
                    Write-Output "PASS SpotlightEvidence_OpticalPressAndReleaseContinuous pressIntermediate=$script:llpPressIntermediate releaseIntermediate=$script:llpReleaseIntermediate heldIdle=True releasedIdle=True"
                    # Re-press the same noninteractive point for the requested
                    # settled pressed PNG; the existing barrier below observes it.
                    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0201, [UIntPtr]::new([uint64]1), $llpLightCoordinates)
                }
            }
        }
        try {
            Wait-LlpCondition {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                if ($null -eq $script:llpMaterialReady) { return $false }
                # The last sampled frame may still be the released idle frame
                # until the re-press receives its first 16ms tick. Require the
                # requested strength, not an obsolete motionActive=false alone.
                $llpOpticalPressSettled = $EvidenceInteraction -ne 'pressed' -or $llpEvidenceSolid -or
                    [double]$script:llpMaterialReady.motionOpticalPress -eq $(if ($EvidencePolicy -eq 'reduced-motion') { 0.0 } else { 1.0 })
                return -not [bool]$script:llpMaterialReady.motionActive -and
                    [double]$script:llpMaterialReady.motionOpacity -ge 0.999 -and $llpOpticalPressSettled
            } 5000 'Evidence query, focus, and interaction motion did not settle before freezing.'
        }
        catch { Write-LlpEvidenceBarrierFailure 0; throw }
        if ($EvidenceInteraction -eq 'pressed' -and -not $llpEvidenceSolid) {
            Assert-Equal $(if ($EvidencePolicy -eq 'reduced-motion') { 0.0 } else { 1.0 }) ([double]$llpMaterialReady.motionOpticalPress) 'Settled optical press violates the actual motion policy.'
        }
        # The existing refresh message submits a new immutable scene. Observe
        # its fixed generation without submitting another on every poll.
        $llpSettledSceneGeneration = [uint64]$llpMaterialReady.materialSceneGeneration
        if (-not $llpEvidenceSolid) {
            try {
                Wait-LlpCondition {
                    $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                    if ($null -eq $script:llpMaterialReady) { return $false }
                    return [uint64]$script:llpMaterialReady.materialPresentedSceneGeneration -ge $llpSettledSceneGeneration
                } 5000 'The final settled evidence scene was not actually presented before freezing.'
            }
            catch { Write-LlpEvidenceBarrierFailure $llpSettledSceneGeneration; throw }
        }
        [void][LightLaunchpadSpotlightProbeNative]::UpdateWindow($llpWindow)
        Wait-LlpCondition {
            $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
            return $null -ne $script:llpMaterialReady
        } 3000 'Updated Spotlight evidence did not publish an acknowledged ready snapshot before freezing.'
        if ($null -ne $llpOffsetTargetRect) {
            Assert-Equal ([uint32]$llpProcess.Id) ([LightLaunchpadSpotlightProbeNative]::WindowProcessId($llpWindow)) 'The offset evidence HWND no longer belongs to the exact process.'
            $llpOffsetFinalRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpOffsetFinalRect)) 'Could not inspect the offset HWND before evidence freeze.'
            foreach ($llpEdge in @('left', 'top', 'right', 'bottom')) {
                Assert-Equal ([int]$llpOffsetTargetRect.$llpEdge) ([int]$llpOffsetFinalRect.$llpEdge) 'The actual evidence HWND left its explicit physical target.'
                Assert-Equal ([int]$llpOffsetFinalRect.$llpEdge) ([int]$llpMaterialReady.windowRect.$llpEdge) 'Actual-ready geometry did not match the moved full HWND.'
            }
            if ($llpOffsetRequiredActivation -ne 0) {
                Assert-Equal $llpOffsetRequiredActivation ([uint64]$llpMaterialReady.materialRequestedActivation) 'The explicit offset evidence changed activation before freeze.'
                Assert-Equal $llpOffsetRequiredActivation ([uint64]$llpMaterialReady.materialCommittedActivation) 'The explicit offset activation was not actually committed before freeze.'
            }
        }
        Assert-LlpEvidenceFocusState $llpMaterialReady $EvidenceFocusTarget
        # Exercise the actual owned HWND writer while its old destination is
        # held open, then verify that the acknowledged snapshot is observational.
        $llpSnapshotBefore = $llpMaterialReady
        $llpSnapshotForegroundBefore = [LightLaunchpadSpotlightProbeNative]::GetForegroundWindow()
        $llpHeldReadyReader = Open-LlpReadyStateReader $llpReadyPath
        $llpSnapshotObservation = [pscustomobject]@{ attempts = 0 }
        try {
            Wait-LlpCondition {
                $llpSnapshotObservation.attempts += 1
                $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                if ($llpSnapshotObservation.attempts -eq 1) {
                    Assert-True ($null -eq $script:llpMaterialReady) 'A blocked ready publication was acknowledged as a fresh snapshot.'
                    $llpHeldReadyReader.Dispose()
                    return $false
                }
                return $null -ne $script:llpMaterialReady
            } 3000 'Closing the owned destination reader did not permit an acknowledged native snapshot.'
        }
        finally { $llpHeldReadyReader.Dispose() }
        Assert-True ($llpSnapshotObservation.attempts -ge 2) 'The acknowledged-snapshot observation did not exercise its denied first attempt.'
        foreach ($llpSnapshotField in @('materialSceneGeneration', 'materialRequestedActivation', 'materialCommittedActivation', 'focus', 'searchValue', 'windowVisible')) {
            Assert-Equal $llpSnapshotBefore.$llpSnapshotField $llpMaterialReady.$llpSnapshotField "Diagnostic snapshots changed $llpSnapshotField."
        }
        foreach ($llpEdge in @('left', 'top', 'right', 'bottom')) {
            Assert-Equal $llpSnapshotBefore.windowRect.$llpEdge $llpMaterialReady.windowRect.$llpEdge 'Diagnostic snapshots moved the owned HWND.'
        }
        Assert-Equal $llpSnapshotForegroundBefore ([LightLaunchpadSpotlightProbeNative]::GetForegroundWindow()) 'Diagnostic snapshots changed actual foreground ownership.'
        Assert-LlpEvidenceFocusState $llpMaterialReady $EvidenceFocusTarget
        Write-Output 'PASS SpotlightEvidence_DevelopmentSnapshotDoesNotSubmitOrActivate heldDestinationAcknowledged=False closedDestinationAcknowledged=True'
        $llpMaterialReady | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'presented-ready.json') -Encoding UTF8
        if ($llpEvidenceSolid) {
            $llpAffinity = [uint32]0
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowDisplayAffinity($llpWindow, [ref]$llpAffinity)) 'Could not inspect solid-policy capture affinity.'
            Assert-Equal 0 $llpAffinity 'Solid policy unexpectedly retained normal live capture exclusion.'
            $llpMaterialReady | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'frozen-ready.json') -Encoding UTF8
            [void](Save-LlpScreenEvidence $llpWindow $llpInitialScreenPath $llpMaterialReady.materialOwnershipProbeBounds)
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
            if (-not $llpProcess.WaitForExit(10000)) { throw 'Solid-policy evidence probe did not exit.' }
            Assert-Equal 0 $llpProcess.ExitCode 'Solid-policy evidence probe exit code mismatch.'
            Write-Output 'PASS SpotlightFlow_SolidPolicyEvidence'
            return
        }
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::new([uint64]4), [IntPtr]::Zero)
        try {
            Wait-LlpCondition {
                $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                if ($null -eq $script:llpMaterialReady) { return $false }
                return $null -ne $script:llpMaterialReady.PSObject.Properties['materialEvidenceBaselineCaptured'] -and
                    [bool]$script:llpMaterialReady.materialEvidenceBaselineCaptured
            } 10000 'Spotlight did not snapshot and pause on its last committed desktop evidence.'
        }
        catch { Write-LlpEvidenceBarrierFailure $llpSettledSceneGeneration 'committed-desktop-snapshot'; throw }
        $llpEvidenceBaseline = $llpMaterialReady
        Assert-True (-not [string]::IsNullOrWhiteSpace([string]$llpEvidenceBaseline.materialEvidenceBaselineDesktopHash)) 'Spotlight committed desktop evidence did not publish a stable GPU texture hash.'
        Assert-True ([uint64]$llpEvidenceBaseline.materialEvidenceBaselineFrameIdentity -gt 0) 'Spotlight committed desktop evidence did not publish the last presented frame identity.'
        Assert-True ([uint64]$llpEvidenceBaseline.materialEvidenceBaselineSceneGeneration -gt 0) 'Spotlight committed desktop evidence did not publish the last presented scene generation.'
        $llpCandidateForegroundBefore = [LightLaunchpadSpotlightProbeNative]::GetForegroundWindow()
        $llpCandidateVisibleBefore = [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)
        Assert-Equal $llpWindow $llpCandidateForegroundBefore 'Spotlight lost actual foreground ownership before the candidate delta.'
        Assert-True $llpCandidateVisibleBefore 'Spotlight was not actually visible before the candidate delta.'
        $llpEvidenceCandidateBounds = Get-LlpEvidenceCandidateBounds $llpEvidenceBaseline.windowRect
        $llpEvidenceCandidateWindow = [LightLaunchpadSpotlightProbeNative]::CreateAuxiliaryWindow(
            ([int]$llpEvidenceCandidateBounds.left),
            ([int]$llpEvidenceCandidateBounds.top),
            ([int]$llpEvidenceCandidateBounds.width),
            ([int]$llpEvidenceCandidateBounds.height),
            $false)
        Assert-True ($llpEvidenceCandidateWindow -ne [IntPtr]::Zero) 'Could not create the real DISPLAY1 Spotlight candidate delta.'
        try {
            Assert-True ([LightLaunchpadSpotlightProbeNative]::SetWindowPos($llpEvidenceCandidateWindow, [IntPtr]::new(-1), 0, 0, 0, 0, 0x0013)) 'Could not place the contained candidate delta above the excluded Spotlight without activation.'
            $llpCandidateForegroundAfter = [LightLaunchpadSpotlightProbeNative]::GetForegroundWindow()
            $llpCandidateVisibleAfter = [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)
            Write-Output "METRIC SpotlightEvidenceCandidateWindow foregroundBefore=$llpCandidateForegroundBefore foregroundAfter=$llpCandidateForegroundAfter visibleBefore=$llpCandidateVisibleBefore visibleAfter=$llpCandidateVisibleAfter noActivate=True"
            [ordered]@{
                foregroundBefore = $llpCandidateForegroundBefore.ToInt64(); foregroundAfter = $llpCandidateForegroundAfter.ToInt64()
                visibleBefore = $llpCandidateVisibleBefore; visibleAfter = $llpCandidateVisibleAfter
                candidateWindow = $llpEvidenceCandidateWindow.ToInt64(); noActivate = $true
                candidateBounds = $llpEvidenceCandidateBounds; topmost = $true
            } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'candidate-window-state.json') -Encoding UTF8
            Assert-Equal $llpCandidateForegroundBefore $llpCandidateForegroundAfter 'The intentionally unpresented candidate stole Spotlight foreground ownership.'
            Assert-True $llpCandidateVisibleAfter 'The intentionally unpresented candidate hid Spotlight.'
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::new([uint64]5), [IntPtr]::Zero)
            Wait-LlpCondition {
                $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
                if ($null -eq $script:llpMaterialReady) { return $false }
                return $null -ne $script:llpMaterialReady.PSObject.Properties['materialEvidenceCandidateCaptured'] -and
                    [bool]$script:llpMaterialReady.materialEvidenceCandidateCaptured
            } 10000 'Spotlight did not acquire the intentionally unpresented real desktop candidate.'
            $llpEvidenceCandidate = $llpMaterialReady
            Assert-True ([string]$llpEvidenceCandidate.materialEvidenceCandidateDesktopHash -ne [string]$llpEvidenceBaseline.materialEvidenceBaselineDesktopHash) 'Spotlight candidate desktop pixels did not differ from the committed desktop pixels.'
            Assert-True ([uint64]$llpEvidenceCandidate.materialEvidenceCandidateFrameIdentity -ne [uint64]$llpEvidenceBaseline.materialEvidenceBaselineFrameIdentity) 'Spotlight candidate frame identity did not differ from the committed frame identity.'
            Assert-Equal ([uint64]$llpEvidenceBaseline.materialPresentedFrames) ([uint64]$llpEvidenceCandidate.materialPresentedFrames) 'Spotlight intentionally unpresented candidate advanced the presentation count.'
        }
        finally {
            [void][LightLaunchpadSpotlightProbeNative]::DestroyWindow($llpEvidenceCandidateWindow)
        }
        if ($EvidenceBackgroundWindow -ne 0) {
            Assert-True ([LightLaunchpadSpotlightProbeNative]::SetWindowPos($llpEvidenceBackground, $llpWindow, 0, 0, 0, 0, 0x0013)) 'Could not restore the evidence background behind Spotlight before the freeze commit.'
            Assert-True ([LightLaunchpadSpotlightProbeNative]::UpdateWindow($llpEvidenceBackground)) 'Could not repaint the evidence background behind Spotlight before the freeze commit.'
        }
        [void][LightLaunchpadSpotlightProbeNative]::DwmFlush()
        if ($null -ne $llpEvidenceOriginalCursor) {
            $llpFreezePhysicalCursor = [LightLaunchpadSpotlightProbeNative+POINT]::new()
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetCursorPos([ref]$llpFreezePhysicalCursor)) 'Could not observe the physical optical cursor before native freeze.'
            Assert-Equal $llpPhysicalCursorX ([int]$llpFreezePhysicalCursor.X) 'Physical optical cursor X changed before native freeze.'
            Assert-Equal $llpPhysicalCursorY ([int]$llpFreezePhysicalCursor.Y) 'Physical optical cursor Y changed before native freeze.'
            Write-Output "METRIC SpotlightEvidencePhysicalCursorBeforeFreeze observed=$($llpFreezePhysicalCursor.X),$($llpFreezePhysicalCursor.Y)"
        }
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::new([uint64]2), [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
            if ($null -eq $script:llpMaterialReady) { return $false }
            return [string]$script:llpMaterialReady.materialPath -eq 'high-fidelity' -and [string]$script:llpMaterialReady.materialState -eq 'frozen-evidence'
        } 10000 'Spotlight did not freeze its committed DComp frame for compositor-level ownership evidence.'
        Assert-Equal $true ([bool]$llpMaterialReady.materialEvidenceFreezeCommitSucceeded) 'Spotlight evidence freeze did not publish a successful real DComp commit.'
        Assert-Equal ([string]$llpEvidenceBaseline.materialEvidenceBaselineDesktopHash) ([string]$llpMaterialReady.materialEvidenceFreezeDesktopHash) 'Spotlight evidence freeze did not use the exact last committed desktop texture.'
        Assert-Equal ([uint64]$llpEvidenceBaseline.materialEvidenceBaselineFrameIdentity) ([uint64]$llpMaterialReady.materialEvidenceFreezeFrameIdentity) 'Spotlight evidence freeze did not use the exact last presented desktop frame.'
        Assert-Equal ([uint64]$llpEvidenceBaseline.materialEvidenceBaselineSceneGeneration) ([uint64]$llpMaterialReady.materialEvidenceFreezeSceneGeneration) 'Spotlight evidence freeze did not use the exact last presented scene.'
        Assert-Equal ([uint64]$llpEvidenceCandidate.materialPresentedFrames + 1) ([uint64]$llpMaterialReady.materialPresentedFrames) 'Spotlight evidence freeze did not commit exactly one final redraw.'
        if ($EvidenceBackgroundWindow -ne 0) {
            Assert-True ([LightLaunchpadSpotlightProbeNative]::SetWindowPos($llpEvidenceBackground, $llpWindow, 0, 0, 0, 0, 0x0013)) 'Could not restore the evidence background directly behind frozen Spotlight.'
            Assert-True ([LightLaunchpadSpotlightProbeNative]::UpdateWindow($llpEvidenceBackground)) 'Could not repaint the evidence background directly behind frozen Spotlight.'
            [void][LightLaunchpadSpotlightProbeNative]::DwmFlush()
            $llpEvidenceDc = [LightLaunchpadSpotlightProbeNative]::GetDC([IntPtr]::Zero)
            try {
                $llpEvidenceFrozenPixel = [LightLaunchpadSpotlightProbeNative]::GetPixel($llpEvidenceDc, $llpWindowRect.Left, $llpWindowRect.Top)
            }
            finally { if ($llpEvidenceDc -ne [IntPtr]::Zero) { [void][LightLaunchpadSpotlightProbeNative]::ReleaseDC([IntPtr]::Zero, $llpEvidenceDc) } }
            Write-Output "METRIC SpotlightEvidenceBackgroundFrozen pixel=$llpEvidenceFrozenPixel"
        }
        # A concurrent parent reader may briefly deny atomic ready publication.
        # Observe a fresh ACK within the existing snapshot bound; never replay
        # freeze/rebuild actions or accept a stale file as their replacement.
        Wait-LlpCondition {
            $script:llpMaterialReady = Get-LlpReadyState -SnapshotOnly
            return $null -ne $script:llpMaterialReady
        } 3000 'The frozen evidence read did not obtain an acknowledged terminal snapshot.'
        Assert-Equal 'frozen-evidence' ([string]$llpMaterialReady.materialState) 'The frozen evidence snapshot was not captured at the terminal compositor state.'
        Assert-LlpEvidenceFocusState $llpMaterialReady $EvidenceFocusTarget
        $llpFrozenReadyPath = Join-Path $llpEvidenceRoot 'frozen-ready.json'
        $llpMaterialReady | ConvertTo-Json -Depth 12 | Set-Content -LiteralPath $llpFrozenReadyPath -Encoding UTF8
        $llpInitialMarkerPixels = Save-LlpScreenEvidence $llpWindow $llpInitialScreenPath $llpMaterialReady.materialOwnershipProbeBounds
        Assert-Equal 0 $llpInitialMarkerPixels 'The committed DComp frame still exposed the fallback-only ownership signature on the real desktop.'
        Assert-Equal $true ([bool]$llpMaterialReady.materialDirectLayerTransparent) 'The high-fidelity handoff did not make the layered HWND bottom pixels transparent.'
        $llpFrozenEvidence = $llpMaterialReady
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::new([uint64]3), [IntPtr]::Zero)
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpTerminalEvidence = Get-LlpReadyState -SnapshotOnly
            return $null -ne $script:llpTerminalEvidence
        } 3000 'The terminal rebuild probe did not obtain an acknowledged snapshot.'
        Assert-Equal 'frozen-evidence' ([string]$llpTerminalEvidence.materialState) 'A rebuild request resumed terminal Spotlight evidence.'
        Assert-Equal ([uint64]$llpFrozenEvidence.materialPresentedFrames) ([uint64]$llpTerminalEvidence.materialPresentedFrames) 'Terminal Spotlight evidence presented another frame.'
        Assert-Equal ([string]$llpFrozenEvidence.materialEvidenceFreezeDesktopHash) ([string]$llpTerminalEvidence.materialEvidenceFreezeDesktopHash) 'Terminal Spotlight evidence changed its committed desktop proof.'
        Assert-Equal $true ([bool]$llpTerminalEvidence.materialDirectLayerTransparent) 'A rebuild request restored opaque fallback over terminal Spotlight evidence.'
        Write-Output "METRIC SpotlightOwnership state=$([string]$llpTerminalEvidence.materialState) directTransparent=$([bool]$llpTerminalEvidence.materialDirectLayerTransparent) markerPixels=$llpInitialMarkerPixels baselineHash=$([string]$llpEvidenceBaseline.materialEvidenceBaselineDesktopHash) candidateHash=$([string]$llpEvidenceCandidate.materialEvidenceCandidateDesktopHash) freezeHash=$([string]$llpFrozenEvidence.materialEvidenceFreezeDesktopHash) baselineFrame=$([uint64]$llpEvidenceBaseline.materialEvidenceBaselineFrameIdentity) candidateFrame=$([uint64]$llpEvidenceCandidate.materialEvidenceCandidateFrameIdentity) scene=$([uint64]$llpFrozenEvidence.materialEvidenceFreezeSceneGeneration) presentedBefore=$([uint64]$llpEvidenceCandidate.materialPresentedFrames) presentedAfter=$([uint64]$llpFrozenEvidence.materialPresentedFrames) screenshot='$llpInitialScreenPath' terminal=true"
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        if (-not $llpProcess.WaitForExit(10000)) { throw 'Terminal ownership-evidence probe did not exit.' }
        Assert-Equal 0 $llpProcess.ExitCode 'Terminal ownership-evidence probe exit code mismatch.'
        Write-Output 'PASS SpotlightFlow_HighFidelityEvidenceFreezeIsTerminal'
        return
    }
    if ($MaterialFailure -ne 'None') {
        $llpInitialScreenPath = Join-Path $llpEvidenceRoot '00-fallback-ownership.png'
        $llpInitialMarkerPixels = Save-LlpScreenEvidence $llpWindow $llpInitialScreenPath $llpMaterialReady.materialOwnershipProbeBounds
        Assert-True ($null -ne $llpMaterialReady.PSObject.Properties['spotlightFallbackRegionHeaderCount']) 'Fallback diagnostics did not report the actually painted region-header count.'
        Assert-True ($null -ne $llpMaterialReady.PSObject.Properties['spotlightFallbackFavoriteBadgeCount']) 'Fallback diagnostics did not report the actually painted favorite-badge count.'
        Assert-True ($null -ne $llpMaterialReady.PSObject.Properties['spotlightFallbackPresentedItemStableIds']) 'Fallback diagnostics did not report the actually painted immutable item identities.'
        Assert-Equal 0 ([int]$llpMaterialReady.spotlightFallbackRegionHeaderCount) 'Spotlight fallback leaked Launchpad region headers.'
        Assert-Equal 0 ([int]$llpMaterialReady.spotlightFallbackFavoriteBadgeCount) 'Spotlight fallback leaked Launchpad-only favorite badges.'
        $llpFallbackIds = @($llpMaterialReady.spotlightFallbackPresentedItemStableIds)
        $llpFallbackTitles = @($llpMaterialReady.spotlightFallbackPresentedItemTitles)
        $llpFallbackBounds = @($llpMaterialReady.spotlightFallbackPresentedItemBounds)
        $llpFallbackIconTops = @($llpMaterialReady.spotlightFallbackPresentedItemIconTops)
        $llpFallbackTitleTops = @($llpMaterialReady.spotlightFallbackPresentedItemTitleTops)
        Assert-True ($llpFallbackIds.Count -gt 1) 'Spotlight fallback did not paint the full visible immutable item payload.'
        Assert-Equal $llpFallbackIds.Count $llpFallbackTitles.Count 'Spotlight fallback identity/title evidence count mismatch.'
        Assert-Equal $llpFallbackIds.Count $llpFallbackBounds.Count 'Spotlight fallback identity/bounds evidence count mismatch.'
        Assert-Equal $llpFallbackIds.Count $llpFallbackIconTops.Count 'Spotlight fallback identity/icon-layout evidence count mismatch.'
        Assert-Equal $llpFallbackIds.Count $llpFallbackTitleTops.Count 'Spotlight fallback identity/title-layout evidence count mismatch.'
        Assert-Equal $llpFallbackIds.Count @($llpFallbackIds | Sort-Object -Unique).Count 'Spotlight fallback painted duplicate immutable identities.'
        for ($llpFallbackIndex = 0; $llpFallbackIndex -lt $llpFallbackBounds.Count; $llpFallbackIndex++) {
            $llpFallbackBoundsValue = $llpFallbackBounds[$llpFallbackIndex]
            Assert-True (-not [string]::IsNullOrWhiteSpace([string]$llpFallbackTitles[$llpFallbackIndex])) 'Spotlight fallback painted an item without its label.'
            Assert-Equal ([int]$llpFallbackBoundsValue.top + 8) ([int]$llpFallbackIconTops[$llpFallbackIndex]) 'Spotlight fallback icon top diverged from the DComp item formula.'
            Assert-Equal ([int]$llpFallbackBoundsValue.bottom - [Math]::Max(36, [int]$llpMaterialReady.scene.tileFontPx * 2)) ([int]$llpFallbackTitleTops[$llpFallbackIndex]) 'Spotlight fallback title top diverged from the DComp item formula.'
            Assert-True (
                [int]$llpFallbackBoundsValue.left -ge [int]$llpMaterialReady.scene.contentClip.left -and
                [int]$llpFallbackBoundsValue.top -ge [int]$llpMaterialReady.scene.contentClip.top -and
                [int]$llpFallbackBoundsValue.right -le [int]$llpMaterialReady.scene.contentClip.right -and
                [int]$llpFallbackBoundsValue.bottom -le [int]$llpMaterialReady.scene.contentClip.bottom -and
                [int]$llpFallbackBoundsValue.right -gt [int]$llpFallbackBoundsValue.left -and
                [int]$llpFallbackBoundsValue.bottom -gt [int]$llpFallbackBoundsValue.top
            ) 'Spotlight fallback painted an item outside the Spotlight content clip.'
            for ($llpOtherIndex = $llpFallbackIndex + 1; $llpOtherIndex -lt $llpFallbackBounds.Count; $llpOtherIndex++) {
                $llpOtherBounds = $llpFallbackBounds[$llpOtherIndex]
                $llpOverlaps = [int]$llpFallbackBoundsValue.left -lt [int]$llpOtherBounds.right -and
                    [int]$llpFallbackBoundsValue.right -gt [int]$llpOtherBounds.left -and
                    [int]$llpFallbackBoundsValue.top -lt [int]$llpOtherBounds.bottom -and
                    [int]$llpFallbackBoundsValue.bottom -gt [int]$llpOtherBounds.top
                Assert-True (-not $llpOverlaps) 'Spotlight fallback painted overlapping item bounds.'
            }
        }
        Assert-True ($llpInitialMarkerPixels -ge 240) 'Forced fallback did not retain its fallback-only ownership signature on the real desktop.'
        Assert-Equal $false ([bool]$llpMaterialReady.materialDirectLayerTransparent) 'Forced fallback unexpectedly discarded its layered HWND pixels.'
        Write-Output "METRIC SpotlightOwnership state=$([string]$llpMaterialReady.materialState) directTransparent=$([bool]$llpMaterialReady.materialDirectLayerTransparent) markerPixels=$llpInitialMarkerPixels screenshot='$llpInitialScreenPath'"
    }
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1004), [IntPtr]::Zero)
    $llpSettingsWindow = [IntPtr]::Zero
    Wait-LlpCondition { $script:llpSettingsWindow = [LightLaunchpadSpotlightProbeNative]::FindOtherVisibleWindowForProcess([uint32]$llpProcess.Id, $llpWindow); $script:llpSettingsWindow -ne [IntPtr]::Zero } 5000 'Visible Spotlight did not open Settings for immediate geometry changes.'
    $llpGeometrySettingsPath = Join-Path $llpDataDirectory 'settings.json'
    $llpOriginalGeometrySettings = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpGeometrySettingsPath | ConvertFrom-Json
    $llpGeometryDiagnosticsControl = [LightLaunchpadSpotlightProbeNative]::GetDlgItem($llpSettingsWindow, 3015)
    $llpGeometryInitialHotkeyStatus = ([LightLaunchpadSpotlightProbeNative]::ControlText($llpGeometryDiagnosticsControl) -split '\r?\n' | Where-Object { $_.StartsWith('Hotkey: ') })
    Write-Output "METRIC SpotlightSettingsHotkey before='$llpGeometryInitialHotkeyStatus'"
    $llpGeometryDisplayMode = [LightLaunchpadSpotlightProbeNative]::GetDlgItem($llpSettingsWindow, 3004)
    Assert-Equal 1 ([int64][LightLaunchpadSpotlightProbeNative]::SendMessage($llpGeometryDisplayMode, 0x0147, [UIntPtr]::Zero, [IntPtr]::Zero)) 'Newly opened Settings did not retain the persisted Spotlight mode selection.'
    $llpGeometryCategory = [LightLaunchpadSpotlightProbeNative]::GetDlgItem($llpSettingsWindow, 3030)
    Assert-True ($llpGeometryCategory -ne [IntPtr]::Zero) 'Immediate Spotlight geometry changes require the real Settings category control.'
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpGeometryCategory, 0x0186, [UIntPtr]::new([uint64]2), [IntPtr]::Zero)
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0111, [UIntPtr]::new([uint64](3030 -bor (1 -shl 16))), $llpGeometryCategory)
    $llpGeometryWorkArea = [LightLaunchpadSpotlightProbeNative]::MonitorWorkArea($llpWindow)
    foreach ($llpGeometryStep in @(
        @{ Name = 'changed'; Width = 520; Height = 420 },
        @{ Name = 'restored'; Width = [int]$llpOriginalGeometrySettings.SpotlightWidth; Height = [int]$llpOriginalGeometrySettings.SpotlightHeight }
    )) {
        foreach ($llpGeometryField in @(
            @{ Id = 3006; Property = 'SpotlightWidth'; Value = $llpGeometryStep.Width },
            @{ Id = 3007; Property = 'SpotlightHeight'; Value = $llpGeometryStep.Height }
        )) {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $llpGeometryBefore = Get-LlpReadyState
            $llpGeometryPriorActivation = [uint64]$llpGeometryBefore.materialRequestedActivation
            $llpGeometryPriorRebuilds = [uint64]$llpGeometryBefore.materialDeviceRebuilds
            $llpGeometryControl = [LightLaunchpadSpotlightProbeNative]::GetDlgItem($llpSettingsWindow, $llpGeometryField.Id)
            Assert-True ($llpGeometryControl -ne [IntPtr]::Zero -and [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpGeometryControl)) 'The immediate geometry edit was not visible on Appearance.'
            Assert-True ([LightLaunchpadSpotlightProbeNative]::SetControlText($llpGeometryControl, [string]$llpGeometryField.Value)) 'Could not edit the real Spotlight dimension control.'
            Assert-Equal ([string]$llpGeometryField.Value) ([LightLaunchpadSpotlightProbeNative]::ControlText($llpGeometryControl)) 'The real Spotlight dimension control did not receive the numeric draft.'
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0111, [UIntPtr]::new([uint64]($llpGeometryField.Id -bor (0x0200 -shl 16))), $llpGeometryControl)
            $llpGeometrySaved = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpGeometrySettingsPath | ConvertFrom-Json
            Assert-Equal ([int]$llpGeometryField.Value) ([int]$llpGeometrySaved.($llpGeometryField.Property)) 'Dimension blur did not persist immediately without Apply.'
            Assert-Equal ([string]$llpOriginalGeometrySettings.DisplayMode) ([string]$llpGeometrySaved.DisplayMode) 'An unrelated Spotlight dimension blur changed the persisted display mode.'
            Assert-True ([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)) 'Changing a Spotlight dimension hid the visible launcher.'
            try {
                Wait-LlpCondition {
                    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
                    $script:llpGeometryReady = Get-LlpReadyState
                    if ($null -eq $script:llpGeometryReady -or [uint64]$script:llpGeometryReady.materialRequestedActivation -le $llpGeometryPriorActivation) { return $false }
                    if ($MaterialFailure -eq 'None') {
                        return [string]$script:llpGeometryReady.materialPath -eq 'high-fidelity' -and
                            [string]$script:llpGeometryReady.materialState -eq 'live' -and
                            [uint64]$script:llpGeometryReady.materialCommittedActivation -eq [uint64]$script:llpGeometryReady.materialRequestedActivation -and
                            [uint64]$script:llpGeometryReady.materialPresentedSceneGeneration -ge [uint64]$script:llpGeometryReady.materialRequestedSceneGeneration -and
                            [int]$script:llpGeometryReady.materialAuxiliaryBounds.right -eq [int]$script:llpGeometryReady.scene.auxiliary.right -and
                            [int]$script:llpGeometryReady.materialAuxiliaryBounds.bottom -eq [int]$script:llpGeometryReady.scene.auxiliary.bottom
                    }
                    return [string]$script:llpGeometryReady.materialPath -eq 'fallback' -and
                        [string]$script:llpGeometryReady.materialState -eq 'fallback' -and
                        [string]$script:llpGeometryReady.materialFailure -eq 'ForcedForTest' -and
                        [uint64]$script:llpGeometryReady.materialDeviceRebuilds -gt $llpGeometryPriorRebuilds
                } 10000 'Visible Spotlight dimension change retained an old renderer activation or stale scene bounds.'
            }
            catch {
                Write-Output ('METRIC SpotlightSettingsGeometryFailure field=' + $llpGeometryField.Property + ' ready=' + ($llpGeometryReady | Select-Object materialRequestedActivation, materialCommittedActivation, materialRequestedSceneGeneration, materialPresentedSceneGeneration, materialDeviceRebuilds, materialPath, materialState, materialFailure, materialAuxiliaryBounds, scene, effectiveDpi, windowRect | ConvertTo-Json -Depth 8 -Compress))
                throw
            }
            $llpGeometryDpi = [int]$llpGeometryReady.effectiveDpi
            $llpGeometryExpectedWidth = [Math]::Min([int][Math]::Floor(([int]$llpGeometrySaved.SpotlightWidth * $llpGeometryDpi + 48) / 96.0), $llpGeometryWorkArea.Right - $llpGeometryWorkArea.Left)
            $llpGeometryExpectedHeight = [Math]::Min([int][Math]::Floor(([int]$llpGeometrySaved.SpotlightHeight * $llpGeometryDpi + 48) / 96.0), $llpGeometryWorkArea.Bottom - $llpGeometryWorkArea.Top)
            $llpGeometryExpectedLeft = $llpGeometryWorkArea.Left + [int][Math]::Floor(($llpGeometryWorkArea.Right - $llpGeometryWorkArea.Left - $llpGeometryExpectedWidth) / 2.0)
            $llpGeometryExpectedTop = $llpGeometryWorkArea.Top + [int][Math]::Floor(($llpGeometryWorkArea.Bottom - $llpGeometryWorkArea.Top - $llpGeometryExpectedHeight) / 2.0)
            $llpGeometryRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
            Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpGeometryRect)) 'Could not inspect the resized visible Spotlight window.'
            Assert-Equal $llpGeometryExpectedWidth ($llpGeometryRect.Right - $llpGeometryRect.Left) 'Immediate Spotlight width did not match the configured DIP size bounded to the monitor work area.'
            Assert-Equal $llpGeometryExpectedHeight ($llpGeometryRect.Bottom - $llpGeometryRect.Top) 'Immediate Spotlight height did not match the configured DIP size bounded to the monitor work area.'
            Assert-Equal $llpGeometryExpectedLeft $llpGeometryRect.Left 'Immediate Spotlight resize did not recenter horizontally on the monitor work area.'
            Assert-Equal $llpGeometryExpectedTop $llpGeometryRect.Top 'Immediate Spotlight resize did not recenter vertically on the monitor work area.'
            Assert-True ($llpGeometryRect.Left -ge $llpGeometryWorkArea.Left -and $llpGeometryRect.Top -ge $llpGeometryWorkArea.Top -and $llpGeometryRect.Right -le $llpGeometryWorkArea.Right -and $llpGeometryRect.Bottom -le $llpGeometryWorkArea.Bottom) 'Immediate Spotlight resize escaped the selected monitor work area.'
            Assert-Equal $llpGeometryExpectedWidth ([int]$llpGeometryReady.windowRect.right - [int]$llpGeometryReady.windowRect.left) 'Ready diagnostics retained an old Spotlight width.'
            Assert-Equal $llpGeometryExpectedHeight ([int]$llpGeometryReady.windowRect.bottom - [int]$llpGeometryReady.windowRect.top) 'Ready diagnostics retained an old Spotlight height.'
            Write-Output "METRIC SpotlightSettingsGeometry step=$($llpGeometryStep.Name) field=$($llpGeometryField.Property) configured=$($llpGeometryField.Value) dpi=$llpGeometryDpi size=${llpGeometryExpectedWidth}x${llpGeometryExpectedHeight} path=$([string]$llpGeometryReady.materialPath) activation=$([uint64]$llpGeometryReady.materialRequestedActivation) committed=$([uint64]$llpGeometryReady.materialCommittedActivation) rebuilds=$([uint64]$llpGeometryReady.materialDeviceRebuilds)"
        }
    }
    Assert-True ([LightLaunchpadSpotlightProbeNative]::ControlText($llpGeometryDiagnosticsControl).Contains('Hotkey: registered: ' + [string]$llpOriginalGeometrySettings.Hotkey)) 'The real geometry Settings transaction did not register its configured hotkey.'
    $llpSettingsRegisteredHotkey = $true
    Write-Output "METRIC SpotlightSettingsHotkey registered=True hotkey='$([string]$llpOriginalGeometrySettings.Hotkey)' reopenRoute=WindowsAlt9"
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpGeometryCategory, 0x0186, [UIntPtr]::Zero, [IntPtr]::Zero)
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0111, [UIntPtr]::new([uint64](3030 -bor (1 -shl 16))), $llpGeometryCategory)
    $llpMaterialReady = $llpGeometryReady
    if ($MaterialFailure -ne 'None') {
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindow($llpSettingsWindow) } 3000 'Fallback Settings did not close after restoring dimensions.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        Write-Output ('METRIC SpotlightSettingsClose ready=' + ((Get-LlpReadyState) | Select-Object windowVisible, motionActive, motionTargetVisible, motionOpacity, displayMode, materialPath, materialState, foregroundWindow, foregroundProcessId | ConvertTo-Json -Depth 4 -Compress))
        Assert-Equal ([string]$llpOriginalGeometrySettings.Hotkey) ([string](Get-Content -Raw -Encoding UTF8 -LiteralPath $llpGeometrySettingsPath | ConvertFrom-Json).Hotkey) 'Closing geometry Settings changed the configured hotkey.'
    }
    Write-Output "PASS SpotlightSettings_VisibleDimensionsPersistAndRebuildImmediately path=$([string]$llpMaterialReady.materialPath)"
    $llpModeTransitionOpenOffset = 0
    if ($MaterialFailure -eq 'None') {
        $llpTransitionActivation = [uint64]$llpMaterialReady.materialRequestedActivation
        $llpTransitionSceneGeneration = [uint64]$llpMaterialReady.materialSceneGeneration

        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1004), [IntPtr]::Zero)
        $llpSettingsWindow = [IntPtr]::Zero
        Wait-LlpCondition { $script:llpSettingsWindow = [LightLaunchpadSpotlightProbeNative]::FindOtherVisibleWindowForProcess([uint32]$llpProcess.Id, $llpWindow); $script:llpSettingsWindow -ne [IntPtr]::Zero } 5000 'Visible Spotlight did not open the real Settings window for a mode transition.'
        $llpSettingsRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpSettingsWindow, [ref]$llpSettingsRect)) 'Could not inspect the real Settings transaction window.'
        Assert-True (
            $llpSettingsRect.Left -ge [int]$llpMonitorReady.monitorBounds.left -and
            $llpSettingsRect.Top -ge [int]$llpMonitorReady.monitorBounds.top -and
            $llpSettingsRect.Right -le [int]$llpMonitorReady.monitorBounds.right -and
            $llpSettingsRect.Bottom -le [int]$llpMonitorReady.monitorBounds.bottom
        ) 'The visible Settings transaction window escaped DISPLAY1.'
        $llpDisplayModeCombo = [LightLaunchpadSpotlightProbeNative]::GetDlgItem($llpSettingsWindow, 3004)
        Assert-True ($llpDisplayModeCombo -ne [IntPtr]::Zero) 'Could not discover the Settings DisplayMode control.'
        Assert-Equal 0 ([int64][LightLaunchpadSpotlightProbeNative]::SendMessage($llpDisplayModeCombo, 0x014E, [UIntPtr]::new([uint64]0), [IntPtr]::Zero)) 'Could not select Launchpad in the real Settings combo.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0111, [UIntPtr]::new([uint64]3012), [IntPtr]::Zero)
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpSettingsAfterLaunchpadApply = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $llpDataDirectory 'settings.json') | ConvertFrom-Json
        $llpReadyAfterLaunchpadApply = Get-LlpReadyState
        $llpLaunchpadStyle = [int64][LightLaunchpadSpotlightProbeNative]::GetWindowLongPtr($llpWindow, -20)
        $llpLaunchpadTransitionScreenPath = Join-Path $llpEvidenceRoot '03-launchpad-settings-transition.png'
        Save-LlpMonitorEvidence $llpLaunchpadTransitionScreenPath $llpReadyAfterLaunchpadApply.monitorBounds
        Assert-Equal 0 ($llpLaunchpadStyle -band 0x00080000) 'Visible Spotlight-to-Launchpad Settings apply retained WS_EX_LAYERED.'
        Assert-Equal 'Alt+9' ([string]$llpSettingsAfterLaunchpadApply.Hotkey) 'The real Settings transaction did not persist its isolated Alt+9 hotkey.'
        Assert-Equal $false ([bool]$llpReadyAfterLaunchpadApply.launchpadModeTransitionLayeredAfterApply) 'The in-process mode-transition boundary retained the per-pixel Spotlight surface.'
        Assert-Equal $true ([bool]$llpReadyAfterLaunchpadApply.launchpadModeTransitionPaintedBeforeApplyReturn) 'Visible Spotlight-to-Launchpad Settings apply returned before current Launchpad pixels were painted.'
        Assert-True (@('stopping', 'hidden') -contains [string]$llpReadyAfterLaunchpadApply.materialState) 'The renderer was not transitioning or Hidden at the immediate Launchpad frame boundary.'
        Write-Output "METRIC SpotlightSettingsApply persistedMode=$([string]$llpSettingsAfterLaunchpadApply.DisplayMode) persistedHotkey=$([string]$llpSettingsAfterLaunchpadApply.Hotkey) readyMode=$([string]$llpReadyAfterLaunchpadApply.displayMode) materialState=$([string]$llpReadyAfterLaunchpadApply.materialState) materialPath=$([string]$llpReadyAfterLaunchpadApply.materialPath) layered=$([bool]($llpLaunchpadStyle -band 0x00080000)) paintedBeforeReturn=$([bool]$llpReadyAfterLaunchpadApply.launchpadModeTransitionPaintedBeforeApplyReturn) screenshot='$llpLaunchpadTransitionScreenPath'"
        Wait-LlpCondition {
            [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
            $script:llpLaunchpadTransition = Get-LlpReadyState
            $null -ne $script:llpLaunchpadTransition -and
                [string]$script:llpLaunchpadTransition.displayMode -eq 'Launchpad' -and
                [string]$script:llpLaunchpadTransition.materialState -eq 'hidden'
        } 5000 'Visible Spotlight-to-Launchpad Settings apply did not tear the renderer down to Hidden.'
        $llpLaunchpadRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpWindow, [ref]$llpLaunchpadRect)) 'Could not inspect Launchpad after the visible Settings transition.'
        Assert-True (
            $llpLaunchpadRect.Left -ge [int]$llpLaunchpadTransition.monitorBounds.left -and
            $llpLaunchpadRect.Top -ge [int]$llpLaunchpadTransition.monitorBounds.top -and
            $llpLaunchpadRect.Right -le [int]$llpLaunchpadTransition.monitorBounds.right -and
            $llpLaunchpadRect.Bottom -le [int]$llpLaunchpadTransition.monitorBounds.bottom
        ) 'The transitioned Launchpad window escaped DISPLAY1.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindow($llpSettingsWindow) } 3000 'The Launchpad transition Settings window did not close.'

        [LightLaunchpadSpotlightProbeNative]::PressAlt9()
        Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) } 3000 'The isolated Alt+9 Settings registration did not trigger and hide Launchpad through Windows.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x804B, [UIntPtr]::Zero, [IntPtr]::Zero)
        $llpHiddenLaunchpadTransition = Get-LlpReadyState
        Assert-Equal 'hidden' ([string]$llpHiddenLaunchpadTransition.materialState) 'Hiding transitioned Launchpad restarted or retained material capture.'

        [LightLaunchpadSpotlightProbeNative]::PressAlt9()
        Wait-LlpCondition { [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) } 3000 'The isolated Alt+9 Settings registration did not trigger and reopen Launchpad through Windows.'
        $llpModeTransitionOpenOffset = 1
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1004), [IntPtr]::Zero)
        $llpSettingsWindow = [IntPtr]::Zero
        Wait-LlpCondition { $script:llpSettingsWindow = [LightLaunchpadSpotlightProbeNative]::FindOtherVisibleWindowForProcess([uint32]$llpProcess.Id, $llpWindow); $script:llpSettingsWindow -ne [IntPtr]::Zero } 5000 'Visible Launchpad did not open Settings for the reverse mode transition.'
        $llpSettingsRect = [LightLaunchpadSpotlightProbeNative+RECT]::new()
        Assert-True ([LightLaunchpadSpotlightProbeNative]::GetWindowRect($llpSettingsWindow, [ref]$llpSettingsRect)) 'Could not inspect the reverse Settings transaction window.'
        Assert-True (
            $llpSettingsRect.Left -ge [int]$llpMonitorReady.monitorBounds.left -and
            $llpSettingsRect.Top -ge [int]$llpMonitorReady.monitorBounds.top -and
            $llpSettingsRect.Right -le [int]$llpMonitorReady.monitorBounds.right -and
            $llpSettingsRect.Bottom -le [int]$llpMonitorReady.monitorBounds.bottom
        ) 'The reverse Settings transaction window escaped DISPLAY1.'
        $llpDisplayModeCombo = [LightLaunchpadSpotlightProbeNative]::GetDlgItem($llpSettingsWindow, 3004)
        Assert-Equal 1 ([int64][LightLaunchpadSpotlightProbeNative]::SendMessage($llpDisplayModeCombo, 0x014E, [UIntPtr]::new([uint64]1), [IntPtr]::Zero)) 'Could not select Spotlight in the real Settings combo.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0111, [UIntPtr]::new([uint64]3012), [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpSpotlightTransition = Get-LlpReadyState
            $null -ne $script:llpSpotlightTransition -and
                [string]$script:llpSpotlightTransition.displayMode -eq 'Spotlight' -and
                [string]$script:llpSpotlightTransition.materialPath -eq 'high-fidelity' -and
                [string]$script:llpSpotlightTransition.materialState -eq 'live' -and
                [uint64]$script:llpSpotlightTransition.materialRequestedActivation -gt $llpTransitionActivation -and
                [uint64]$script:llpSpotlightTransition.materialCommittedActivation -eq [uint64]$script:llpSpotlightTransition.materialRequestedActivation -and
                [uint64]$script:llpSpotlightTransition.materialSceneGeneration -gt $llpTransitionSceneGeneration -and
                [uint64]$script:llpSpotlightTransition.materialPresentedSceneGeneration -ge [uint64]$script:llpSpotlightTransition.materialRequestedSceneGeneration
        } 10000 'Visible Launchpad-to-Spotlight Settings apply did not start and commit a current high-fidelity activation.'
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
        Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindow($llpSettingsWindow) } 3000 'The Spotlight transition Settings window did not close.'
        Write-Output "METRIC SpotlightSettingsModeTransition monitor=$([string]$llpSpotlightTransition.monitorDevice) launchpadState=$([string]$llpLaunchpadTransition.materialState) hiddenState=$([string]$llpHiddenLaunchpadTransition.materialState) spotlightPath=$([string]$llpSpotlightTransition.materialPath) activation=$([uint64]$llpSpotlightTransition.materialRequestedActivation) presentedGeneration=$([uint64]$llpSpotlightTransition.materialPresentedSceneGeneration)"
    }
    $llpCatalogLaunchOffset = 0
    if ($MaterialFailure -eq 'None') {
        $llpExpectedSeedStableId = [LightLaunchpadSpotlightProbeNative]::StableItemId($llpRefreshSeedPath)
        $llpExpectedAddedStableId = [LightLaunchpadSpotlightProbeNative]::StableItemId($llpRefreshAddedPath)
        $llpExpectedRenamedStableId = [LightLaunchpadSpotlightProbeNative]::StableItemId($llpRefreshRenamedPath)
        $llpCatalogGeneration = [uint64]$llpMaterialReady.catalogGeneration
        $llpPresentedCatalogGeneration = [uint64]$llpMaterialReady.materialAuxiliarySceneGeneration
        Copy-Item -LiteralPath $llpTarget -Destination $llpRefreshAddedPath
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1002), [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpRefreshState = Get-LlpReadyState
            $null -ne $script:llpRefreshState -and [uint64]$script:llpRefreshState.catalogGeneration -gt $llpCatalogGeneration
        } 10000 'Empty-query catalog add did not publish from the Shell STA.'
        Wait-LlpCondition {
            $script:llpRefreshState = Get-LlpReadyState
            $null -ne $script:llpRefreshState -and
                [uint64]$script:llpRefreshState.materialAuxiliarySceneGeneration -gt $llpPresentedCatalogGeneration -and
                [string]@($script:llpRefreshState.materialPresentedItemStableIds)[0] -eq $llpExpectedAddedStableId
        } 10000 'Empty-query catalog add did not present an advanced immutable material scene with the added identity.'
        Assert-Equal $llpExpectedAddedStableId ([string]@($llpRefreshState.materialPresentedItemStableIds)[0]) 'Catalog add presented the wrong first immutable stable ID.'
        Assert-Equal $llpRefreshAddedPath ([string]@($llpRefreshState.materialPresentedItemSourcePaths)[0]) 'Catalog add presented the wrong first immutable source path.'

        $llpCatalogGeneration = [uint64]$llpRefreshState.catalogGeneration
        $llpPresentedCatalogGeneration = [uint64]$llpRefreshState.materialAuxiliarySceneGeneration
        Move-Item -LiteralPath $llpRefreshAddedPath -Destination $llpRefreshRenamedPath
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1002), [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpRefreshState = Get-LlpReadyState
            $null -ne $script:llpRefreshState -and
                [uint64]$script:llpRefreshState.catalogGeneration -gt $llpCatalogGeneration -and
                [uint64]$script:llpRefreshState.materialAuxiliarySceneGeneration -gt $llpPresentedCatalogGeneration -and
                [string]@($script:llpRefreshState.materialPresentedItemStableIds)[0] -eq $llpExpectedRenamedStableId
        } 10000 'Empty-query catalog rename did not publish and present a new immutable scene.'
        Assert-Equal $llpExpectedRenamedStableId ([string]@($llpRefreshState.materialPresentedItemStableIds)[0]) 'Catalog rename presented the wrong first immutable stable ID.'
        Assert-Equal $llpRefreshRenamedPath ([string]@($llpRefreshState.materialPresentedItemSourcePaths)[0]) 'Catalog rename presented the wrong first immutable source path.'
        Assert-True (-not (@($llpRefreshState.materialPresentedItemStableIds) -contains $llpExpectedAddedStableId)) 'Catalog rename retained the removed stable ID in the presented immutable scene.'

        $llpCatalogGeneration = [uint64]$llpRefreshState.catalogGeneration
        $llpPresentedCatalogGeneration = [uint64]$llpRefreshState.materialAuxiliarySceneGeneration
        $llpRefreshRemovedPath = [System.IO.Path]::GetFullPath((Join-Path $llpTempRoot 'Refresh Renamed.removed'))
        $llpTempBoundaryForRefresh = [System.IO.Path]::GetFullPath($llpTempRoot).TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar
        Assert-True ($llpRefreshRenamedPath.StartsWith($llpTempBoundaryForRefresh, [System.StringComparison]::OrdinalIgnoreCase)) 'Catalog rename fixture escaped the isolated test root.'
        Assert-True ($llpRefreshRemovedPath.StartsWith($llpTempBoundaryForRefresh, [System.StringComparison]::OrdinalIgnoreCase)) 'Catalog removal quarantine escaped the isolated test root.'
        $llpRefreshRenamedItem = Get-Item -LiteralPath $llpRefreshRenamedPath -Force
        Assert-True (-not $llpRefreshRenamedItem.PSIsContainer -and ($llpRefreshRenamedItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Refusing to move a non-file or reparse-point catalog fixture.'
        Move-Item -LiteralPath $llpRefreshRenamedPath -Destination $llpRefreshRemovedPath
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1002), [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpRefreshState = Get-LlpReadyState
            $null -ne $script:llpRefreshState -and
                [uint64]$script:llpRefreshState.catalogGeneration -gt $llpCatalogGeneration -and
                [uint64]$script:llpRefreshState.materialAuxiliarySceneGeneration -gt $llpPresentedCatalogGeneration -and
                [string]@($script:llpRefreshState.materialPresentedItemStableIds)[0] -eq $llpExpectedSeedStableId
        } 10000 'Empty-query catalog removal did not publish and present a new immutable scene.'
        Assert-True (-not (@($llpRefreshState.materialPresentedItemStableIds) -contains $llpExpectedRenamedStableId)) 'Catalog removal retained the deleted stable ID in the presented immutable scene.'

        $llpCatalogGeneration = [uint64]$llpRefreshState.catalogGeneration
        $llpPresentedCatalogGeneration = [uint64]$llpRefreshState.materialAuxiliarySceneGeneration
        Move-Item -LiteralPath $llpRefreshRemovedPath -Destination $llpRefreshRenamedPath
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1002), [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpRefreshState = Get-LlpReadyState
            $null -ne $script:llpRefreshState -and
                [uint64]$script:llpRefreshState.catalogGeneration -gt $llpCatalogGeneration -and
                [uint64]$script:llpRefreshState.materialAuxiliarySceneGeneration -gt $llpPresentedCatalogGeneration -and
                [string]@($script:llpRefreshState.materialPresentedItemStableIds)[0] -eq $llpExpectedRenamedStableId
        } 10000 'Restored empty-query fixture did not publish and present a new immutable scene.'
        Assert-Equal $llpExpectedRenamedStableId ([string]@($llpRefreshState.materialPresentedItemStableIds)[0]) 'Restored catalog fixture did not become the first displayed immutable item.'
        Assert-Equal $llpRefreshRenamedPath ([string]@($llpRefreshState.materialPresentedItemSourcePaths)[0]) 'Restored catalog fixture source identity did not match the displayed item.'
        Wait-LlpCondition { Test-LlpFileReadyForLaunch $llpRefreshRenamedPath } 10000 'Restored executable remained locked and was not ready for the real Shell launch.'
        Send-LlpKey $llpWindow 0x0D
        Wait-LlpCondition { (Get-LlpMarkerNames).Count -ge 1 } 10000 'Enter did not launch the first item displayed after catalog refresh.'
        Wait-LlpMarkerProcessesExited 'catalog-refresh Enter launch'
        $llpMarkerNames = @(Get-LlpMarkerNames)
        Assert-Equal 'Refresh Renamed.exe' $llpMarkerNames[0] 'Enter launch did not agree with the first immutable item displayed after catalog refresh.'
        Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) } 3000 'Spotlight did not hide after the catalog-refresh launch.'
        Show-LlpWithConfiguredHotkey $llpWindow
        Assert-Equal '' $llpValue.Current.Value 'Catalog-refresh reopen did not keep the empty query.'
        $llpCatalogLaunchOffset = 1
        Wait-LlpCondition {
            $script:llpMaterialReady = Get-LlpReadyState
            [string]$script:llpMaterialReady.materialState -eq 'live' -and [bool]$script:llpMaterialReady.materialDirectLayerTransparent
        } 10000 'Catalog-refresh reopen did not return to the live high-fidelity renderer.'
    }
    if ($MaterialFailure -eq 'None') {
        Wait-LlpCondition {
            $script:llpInitialAuxiliary = Get-LlpReadyState
            $null -ne $script:llpInitialAuxiliary -and
                [bool]$script:llpInitialAuxiliary.materialAuxiliaryRendered -and
                [uint64]$script:llpInitialAuxiliary.materialAuxiliarySceneGeneration -gt 0
        } 3000 'High-fidelity Spotlight did not present the immutable auxiliary control.'
        Assert-Equal '...' ([string]$llpInitialAuxiliary.materialAuxiliaryText) 'High-fidelity auxiliary label mismatch.'
        Assert-Equal $false ([bool]$llpInitialAuxiliary.materialAuxiliaryFocused) 'Auxiliary control was focused on initial open.'
        Assert-Equal ([int]$llpInitialAuxiliary.scene.auxiliary.left) ([int]$llpInitialAuxiliary.materialAuxiliaryBounds.left) 'Auxiliary presented left bound mismatch.'
        Assert-Equal ([int]$llpInitialAuxiliary.scene.auxiliary.top) ([int]$llpInitialAuxiliary.materialAuxiliaryBounds.top) 'Auxiliary presented top bound mismatch.'
        Assert-Equal ([int]$llpInitialAuxiliary.scene.auxiliary.right) ([int]$llpInitialAuxiliary.materialAuxiliaryBounds.right) 'Auxiliary presented right bound mismatch.'
        Assert-Equal ([int]$llpInitialAuxiliary.scene.auxiliary.bottom) ([int]$llpInitialAuxiliary.materialAuxiliaryBounds.bottom) 'Auxiliary presented bottom bound mismatch.'
    }
    $llpInitialMaterialGeneration = [uint64](Get-LlpReadyState).materialSceneGeneration
    Send-LlpText $llpWindow 'Beta'
    Assert-Equal 'Beta' $llpValue.Current.Value 'First canonical path did not enter its query.'
    Wait-LlpCondition {
        $script:llpMaterialAfterSearch = Get-LlpReadyState
        $null -ne $script:llpMaterialAfterSearch -and [uint64]$script:llpMaterialAfterSearch.materialSceneGeneration -gt $llpInitialMaterialGeneration
    } 3000 'Typing did not advance the immutable material scene generation.'
    $llpSearchMaterialGeneration = [uint64]$llpMaterialAfterSearch.materialSceneGeneration
    Send-LlpKey $llpWindow 0x0D
    Wait-LlpCondition { (Get-LlpMarkerNames).Count -ge (1 + $llpCatalogLaunchOffset) } 10000 'Search Enter did not launch the first exact result.'
    Wait-LlpMarkerProcessesExited 'search Enter launch'
    $llpMarkerNames = @(Get-LlpMarkerNames)
    Assert-Equal 'Beta.exe' $llpMarkerNames[$llpCatalogLaunchOffset] 'Search Enter launched the wrong result.'
    Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow) } 3000 'Spotlight did not hide after the first launch.'

    Show-LlpWithConfiguredHotkey $llpWindow
    Assert-Equal '' $llpValue.Current.Value 'Second Alt+D did not reset the search query.'
    if ($MaterialFailure -eq 'None') {
        $llpPriorActivation = [uint64]$llpMaterialReady.materialRequestedActivation
        Wait-LlpCondition {
            $script:llpMaterialReady = Get-LlpReadyState
            return [string]$script:llpMaterialReady.materialState -eq 'live' -and
                [uint64]$script:llpMaterialReady.materialRequestedActivation -gt $llpPriorActivation -and
                [uint64]$script:llpMaterialReady.materialCommittedActivation -eq [uint64]$script:llpMaterialReady.materialRequestedActivation -and
                [uint64]$script:llpMaterialReady.materialPresentedSceneGeneration -ge [uint64]$script:llpMaterialReady.materialRequestedSceneGeneration -and
                [bool]$script:llpMaterialReady.materialDirectLayerTransparent
        } 10000 'Reopened Spotlight cleared its fallback before the current activation and immutable scene committed.'
    }
    if (-not [string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
        Save-LlpWindowEvidence $llpWindow (Join-Path $llpEvidenceRoot '00-empty-search.png')
    }
    Send-LlpText $llpWindow 'Flow'
    Wait-LlpCondition {
        $script:llpMaterialBeforeNavigation = Get-LlpReadyState
        $null -ne $script:llpMaterialBeforeNavigation -and [uint64]$script:llpMaterialBeforeNavigation.materialSceneGeneration -gt $llpSearchMaterialGeneration
    } 3000 'Second-query submission did not advance the immutable material scene generation.'
    $llpBeforeDownGeneration = [uint64]$llpMaterialBeforeNavigation.materialSceneGeneration
    if (-not [string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
        Save-LlpWindowEvidence $llpWindow (Join-Path $llpEvidenceRoot '01-search-focus.png')
    }
    Write-LlpNavigationDiagnostic 'before-down'
    Send-LlpKey $llpWindow 0x28
    Write-LlpNavigationDiagnostic 'after-down'
    Assert-Equal $false $llpElement.Current.HasKeyboardFocus 'Down did not move focus from search into results.'
    try {
        Wait-LlpCondition {
            $script:llpMaterialAfterDown = Get-LlpReadyState
            $null -ne $script:llpMaterialAfterDown -and [uint64]$script:llpMaterialAfterDown.materialSceneGeneration -gt $llpBeforeDownGeneration
        } 3000 'Down did not advance the immutable material scene generation.'
    }
    catch {
        Write-LlpNavigationDiagnostic 'down-generation-timeout'
        throw
    }
    $llpAfterDownGeneration = [uint64]$llpMaterialAfterDown.materialSceneGeneration
    if (-not [string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
        Save-LlpWindowEvidence $llpWindow (Join-Path $llpEvidenceRoot '02-result-focus.png')
    }
    Write-LlpNavigationDiagnostic 'before-right'
    Send-LlpKey $llpWindow 0x27
    Write-LlpNavigationDiagnostic 'after-right'
    Wait-LlpCondition {
        $script:llpMaterialAfterRight = Get-LlpReadyState
        $null -ne $script:llpMaterialAfterRight -and [uint64]$script:llpMaterialAfterRight.materialSceneGeneration -gt $llpAfterDownGeneration
    } 3000 'Right did not advance the immutable material scene generation.'
    Send-LlpKey $llpWindow 0x0D
    Wait-LlpCondition { (Get-LlpMarkerNames).Count -ge (2 + $llpCatalogLaunchOffset) } 10000 'Result navigation Enter did not launch.'
    Wait-LlpMarkerProcessesExited 'result-navigation Enter launch'
    $llpMarkerNames = @(Get-LlpMarkerNames)
    Assert-True ($llpMarkerNames[1 + $llpCatalogLaunchOffset] -in @('Flow Alpha.exe', 'Flow Beta.exe')) 'Down/Right/Enter launched a result outside the Flow query.'

    $llpLatestReady = Get-LlpReadyState
    $llpCatalogGeneration = [uint64]$llpLatestReady.catalogGeneration
    Show-LlpWithConfiguredHotkey $llpWindow
    Wait-LlpCondition {
        $script:llpRefreshState = Get-LlpReadyState
        $null -ne $script:llpRefreshState -and [uint64]$script:llpRefreshState.catalogGeneration -gt $llpCatalogGeneration
    } 10000 'Catalog refresh associated with the focus-preservation open did not publish.'
    $llpCatalogGeneration = [uint64]$llpRefreshState.catalogGeneration
    Send-LlpText $llpWindow 'Flow'
    Send-LlpKey $llpWindow 0x28
    $llpAddedFlowPath = [System.IO.Path]::GetFullPath((Join-Path $llpLaunchpad 'Flow A.exe'))
    Copy-Item -LiteralPath $llpTarget -Destination $llpAddedFlowPath
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1002), [IntPtr]::Zero)
    $llpRefreshState = $null
    Wait-LlpCondition {
        $script:llpRefreshState = Get-LlpReadyState
        $null -ne $script:llpRefreshState -and [uint64]$script:llpRefreshState.catalogGeneration -gt $llpCatalogGeneration
    } 10000 'Catalog refresh after result insertion did not publish.'
    $llpCatalogGeneration = [uint64]$llpRefreshState.catalogGeneration
    Assert-Equal 'results' ([string]$llpRefreshState.focus) 'Result focus was not retained across insertion refresh.'
    Assert-Equal 'Flow Beta.exe' ([System.IO.Path]::GetFileName([string]$llpRefreshState.focusedResultPath)) 'Refresh did not preserve the focused stable result.'

    $llpFlowBetaPath = [System.IO.Path]::GetFullPath((Join-Path $llpLaunchpad 'Flow Beta.exe'))
    $llpRemovedFlowBetaPath = [System.IO.Path]::GetFullPath((Join-Path $llpTempRoot 'Flow Beta.removed'))
    $llpLaunchpadBoundary = [System.IO.Path]::GetFullPath($llpLaunchpad).TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar
    $llpTempBoundary = [System.IO.Path]::GetFullPath($llpTempRoot).TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar
    Assert-True ($llpFlowBetaPath.StartsWith($llpLaunchpadBoundary, [System.StringComparison]::OrdinalIgnoreCase)) 'Focused refresh fixture escaped the isolated Launchpad directory.'
    Assert-True ($llpRemovedFlowBetaPath.StartsWith($llpTempBoundary, [System.StringComparison]::OrdinalIgnoreCase)) 'Refresh quarantine path escaped the isolated test directory.'
    $llpFlowBetaItem = Get-Item -LiteralPath $llpFlowBetaPath -Force
    Assert-True (-not $llpFlowBetaItem.PSIsContainer) 'Focused refresh fixture was not a file.'
    Assert-True (($llpFlowBetaItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Refusing to move a reparse-point refresh fixture.'
    Move-Item -LiteralPath $llpFlowBetaPath -Destination $llpRemovedFlowBetaPath
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0111, [UIntPtr]::new([uint64]1002), [IntPtr]::Zero)
    Wait-LlpCondition {
        $script:llpRefreshState = Get-LlpReadyState
        $null -ne $script:llpRefreshState -and [uint64]$script:llpRefreshState.catalogGeneration -gt $llpCatalogGeneration
    } 10000 'Catalog refresh after focused-result removal did not publish.'
    Assert-Equal 'results' ([string]$llpRefreshState.focus) 'Missing focused result unexpectedly changed focus ownership.'
    Assert-Equal '' ([string]$llpRefreshState.focusedResultPath) 'Missing stable result was silently substituted with another launch target.'
    Send-LlpKey $llpWindow 0x0D
    Start-Sleep -Milliseconds 300
    Assert-Equal (2 + $llpCatalogLaunchOffset) (@(Get-LlpMarkerNames).Count) 'Enter after focused-result removal launched an unintended replacement.'
    Send-LlpKey $llpWindow 0x1B
    Send-LlpKey $llpWindow 0x1B
    Send-LlpKey $llpWindow 0x1B

    Show-LlpWithConfiguredHotkey $llpWindow
    Send-LlpText $llpWindow 'Flow'
    Send-LlpKey $llpWindow 0x28
    Send-LlpKey $llpWindow 0x1B
    Assert-Equal $true $llpElement.Current.HasKeyboardFocus 'Esc from results did not return focus to search.'
    Assert-Equal 'Flow' $llpValue.Current.Value 'Esc from results unexpectedly changed the query.'
    Send-LlpKey $llpWindow 0x1B
    Assert-Equal '' $llpValue.Current.Value 'Second Esc did not clear the query.'
    Assert-True ([LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)) 'Clearing the query closed Spotlight too early.'
    Send-LlpKey $llpWindow 0x1B
    Wait-LlpCondition {
        -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)
    } 3000 'Third Esc did not close empty Spotlight after the close motion completed.'

    Show-LlpWithConfiguredHotkey $llpWindow
    Send-LlpText $llpWindow 'Flow'
    Send-LlpKey $llpWindow 0x28
    Send-LlpText $llpWindow 'X'
    Assert-Equal $true $llpElement.Current.HasKeyboardFocus 'Printable input from results did not return to search.'
    Assert-Equal 'FlowX' $llpValue.Current.Value 'Printable input from results was lost.'
    Send-LlpKey $llpWindow 0x1B
    Send-LlpKey $llpWindow 0x1B

    Show-LlpWithConfiguredHotkey $llpWindow
    $llpTabQuery = if ($MaterialFailure -eq 'None') { 'Scroll' } else { 'Flow' }
    Send-LlpText $llpWindow $llpTabQuery
    if ($MaterialFailure -eq 'None') {
        Wait-LlpCondition {
            $script:llpBeforeWheel = Get-LlpReadyState
            $null -ne $script:llpBeforeWheel -and
                [string]$script:llpBeforeWheel.materialPath -eq 'high-fidelity' -and
                [int]$script:llpBeforeWheel.hitCount -gt 0
        } 3000 'High-fidelity Spotlight did not publish pre-wheel visible geometry.'
        $llpBeforeWheelGeneration = [uint64]$llpBeforeWheel.materialSceneGeneration
        $llpBeforeWheelTop = [int]$llpBeforeWheel.firstHit.top
        $llpWheelDownWParam = [Convert]::ToUInt64('FF880000', 16)
        [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x020A, [UIntPtr]::new($llpWheelDownWParam), [IntPtr]::Zero)
        Wait-LlpCondition {
            $script:llpAfterWheel = Get-LlpReadyState
            $null -ne $script:llpAfterWheel -and
                [uint64]$script:llpAfterWheel.materialSceneGeneration -gt $llpBeforeWheelGeneration -and
                [int]$script:llpAfterWheel.firstHit.top -ne $llpBeforeWheelTop
        } 3000 'Wheel scrolling did not submit advanced high-fidelity scene geometry.'
        Assert-Equal $true $llpElement.Current.HasKeyboardFocus 'Wheel scrolling stole search keyboard focus.'
        Assert-Equal 'Scroll' $llpValue.Current.Value 'Wheel scrolling changed the search query.'
    }
    Send-LlpKey $llpWindow 0x09
    Assert-Equal $false $llpElement.Current.HasKeyboardFocus 'Tab did not move from search to results.'
    $llpAuxiliaryBeforeFocusGeneration = if ($MaterialFailure -eq 'None') { [uint64](Get-LlpReadyState).materialAuxiliarySceneGeneration } else { 0 }
    Send-LlpKey $llpWindow 0x09
    Assert-Equal $false $llpElement.Current.HasKeyboardFocus 'Tab did not retain non-search focus on the auxiliary control.'
    if ($MaterialFailure -eq 'None') {
        Wait-LlpCondition {
            $script:llpFocusedAuxiliary = Get-LlpReadyState
            $null -ne $script:llpFocusedAuxiliary -and
                [bool]$script:llpFocusedAuxiliary.materialAuxiliaryRendered -and
                [bool]$script:llpFocusedAuxiliary.materialAuxiliaryFocused -and
                [uint64]$script:llpFocusedAuxiliary.materialAuxiliarySceneGeneration -gt $llpAuxiliaryBeforeFocusGeneration
        } 3000 'High-fidelity Spotlight did not present the focused auxiliary control state.'
    }
    if (-not [string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
        Save-LlpWindowEvidence $llpWindow (Join-Path $llpEvidenceRoot '03-auxiliary-focus.png')
    }
    $llpFocusedAuxiliaryGeneration = if ($MaterialFailure -eq 'None') { [uint64]$llpFocusedAuxiliary.materialAuxiliarySceneGeneration } else { 0 }
    Send-LlpKey $llpWindow 0x09
    Assert-Equal $true $llpElement.Current.HasKeyboardFocus 'Tab did not wrap from auxiliary control to search.'
    if ($MaterialFailure -eq 'None') {
        Wait-LlpCondition {
            $script:llpUnfocusedAuxiliary = Get-LlpReadyState
            $null -ne $script:llpUnfocusedAuxiliary -and
                [bool]$script:llpUnfocusedAuxiliary.materialAuxiliaryRendered -and
                -not [bool]$script:llpUnfocusedAuxiliary.materialAuxiliaryFocused -and
                [uint64]$script:llpUnfocusedAuxiliary.materialAuxiliarySceneGeneration -gt $llpFocusedAuxiliaryGeneration
        } 3000 'High-fidelity Spotlight did not present the unfocused auxiliary control state after focus wrap.'
    }
    Send-LlpKey $llpWindow 0x1B
    Send-LlpKey $llpWindow 0x1B

    Show-LlpWithConfiguredHotkey $llpWindow
    Send-LlpText $llpWindow 'Flow'
    Send-LlpKey $llpWindow 0x09
    Send-LlpKey $llpWindow 0x09
    Send-LlpKey $llpWindow 0x0D
    Wait-LlpCondition {
        -not [LightLaunchpadSpotlightProbeNative]::IsWindowVisible($llpWindow)
    } 3000 'Enter on the auxiliary control did not hide Spotlight after the close motion completed.'
    $llpSettingsWindow = [IntPtr]::Zero
    Wait-LlpCondition { $script:llpSettingsWindow = [LightLaunchpadSpotlightProbeNative]::FindOtherVisibleWindowForProcess([uint32]$llpProcess.Id, $llpWindow); $script:llpSettingsWindow -ne [IntPtr]::Zero } 5000 'Enter on the auxiliary control did not open Settings.'
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpSettingsWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
    Wait-LlpCondition { -not [LightLaunchpadSpotlightProbeNative]::IsWindow($llpSettingsWindow) } 3000 'The auxiliary Settings window did not close.'

    Wait-LlpCondition { (Get-LlpMarkerNames).Count -eq (2 + $llpCatalogLaunchOffset) } 3000 'Unexpected extra launch occurred during focus-state tests.'
    Start-Sleep -Milliseconds 200
    [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
    if (-not $llpProcess.WaitForExit(10000)) { throw 'Spotlight flow probe did not exit.' }
    Assert-Equal 0 $llpProcess.ExitCode 'Spotlight flow probe exit code mismatch.'
    $llpProbe = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpProbePath | ConvertFrom-Json
    Assert-Equal 'Alt+9' ([string]$llpProbe.configuredHotkey) 'The isolated real hotkey setting changed after its Settings transaction.'
    Assert-Equal (7 + $llpCatalogLaunchOffset + $llpModeTransitionOpenOffset) ([int]$llpProbe.hotkeyMessages) 'Not all configured hotkey messages opened the requested surface.'
    Assert-Equal (7 + $llpCatalogLaunchOffset + $llpModeTransitionOpenOffset) ([int]$llpProbe.searchFocusedOnOpen) 'Spotlight did not open with search as the sole focus every time.'
    Assert-True (@($llpProbe.selectedIndexOnOpen | Where-Object { [int]$_ -ne -1 }).Count -eq 0) 'Spotlight painted a result as selected on open.'
    Assert-Equal (1 + $llpCatalogLaunchOffset) ([int]$llpProbe.searchEnterLaunches) 'Search Enter launch count mismatch.'
    Assert-Equal 1 ([int]$llpProbe.resultEnterLaunches) 'Focused-result Enter launch count mismatch.'
    Assert-Equal (2 + $llpCatalogLaunchOffset) ([int]$llpProbe.successfulLaunches) 'Shell broker successful-launch count mismatch.'
    if ($MaterialFailure -eq 'None') {
        Assert-Equal 'high-fidelity' ([string]$llpProbe.materialPath) 'Normal Spotlight host did not finish on the high-fidelity material path.'
        Assert-True ([uint64]$llpProbe.materialPresentedFrames -gt 0) 'Normal Spotlight host did not present a composed material frame.'
    }
    else {
        Assert-Equal 'fallback' ([string]$llpProbe.materialPath) 'Forced initialization failure did not retain the single material fallback.'
        Assert-Equal 'ForcedForTest' ([string]$llpProbe.materialFailure) 'Forced initialization failure did not retain its stable reason.'
    }
    Assert-True ([uint64]$llpProbe.materialSceneGeneration -ge [uint64]$llpMaterialAfterRight.materialSceneGeneration) 'Final Spotlight probe lost the latest immutable material scene generation.'
    $llpFocusedNames = @($llpProbe.focusedResultPaths | ForEach-Object { [System.IO.Path]::GetFileName([string]$_) })
    Assert-True ($llpFocusedNames.Count -ge 2) 'The real EXE did not report both Down and Right result-focus states.'
    Assert-Equal 'Flow Beta.exe' $llpFocusedNames[0] 'Down did not focus the first ranked Flow result.'
    Assert-Equal 'Flow Alpha.exe' $llpFocusedNames[1] 'Right did not advance to the second ranked Flow result.'
    Assert-Equal 'Flow Alpha.exe' $llpMarkerNames[1 + $llpCatalogLaunchOffset] 'Enter did not launch the result focused by Right.'
    $llpReadySamples = @($llpProbe.inputReadyMs | ForEach-Object { [int64]$_ } | Sort-Object)
    $llpP95 = $llpReadySamples[[Math]::Min($llpReadySamples.Count - 1, [Math]::Floor($llpReadySamples.Count * 0.95))]
    Write-Output "METRIC SpotlightFlow inputReadySamplesMs=$($llpReadySamples -join ',')"
    Assert-True ($llpP95 -le 180) "Hotkey-to-input-ready P95 exceeded 180 ms: $llpP95 ms."
    Write-Output "METRIC SpotlightFlow hotkeyToInputReadyP95Ms=$llpP95 launches=$([int]$llpProbe.successfulLaunches) opens=$([int]$llpProbe.hotkeyMessages) materialFailure=$MaterialFailure materialPath=$([string]$llpProbe.materialPath) materialSceneGeneration=$([uint64]$llpProbe.materialSceneGeneration) materialPresentedFrames=$([uint64]$llpProbe.materialPresentedFrames)"
    Write-Output 'PASS SpotlightFlow_AltDSearchEnterAndResultNavigationLaunchExactTargets'
}
finally {
    $llpSamplerCleanupError = $null
    try {
        if ($llpVisibleMemorySampler) {
            try { $llpVisibleMemorySampler.Dispose() }
            catch { $llpSamplerCleanupError = $_ }
        }
    }
    finally {
        try {
            if ($llpProcess -and -not $llpProcess.HasExited) {
                Stop-Process -Id $llpProcess.Id -Force
                $llpProcess.WaitForExit()
            }
            if ($llpDisplayBackgroundProcess -and -not $llpDisplayBackgroundProcess.HasExited) {
                [void][LightLaunchpadSpotlightProbeNative]::SendMessage($llpDisplayBackgroundWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
                if (-not $llpDisplayBackgroundProcess.WaitForExit(3000)) {
                    Stop-Process -Id $llpDisplayBackgroundProcess.Id -Force
                    $llpDisplayBackgroundProcess.WaitForExit()
                }
            }
            Wait-LlpIsolatedProbeProcessesExited -AnyWithinTempRoot -Stage 'SpotlightFlow final cleanup'
            $llpResolvedTemp = [System.IO.Path]::GetFullPath($llpTempRoot)
            $llpExpectedTempRoot = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath())
            if ($llpResolvedTemp.StartsWith($llpExpectedTempRoot, [System.StringComparison]::OrdinalIgnoreCase) -and (Test-Path -LiteralPath $llpResolvedTemp)) {
                $llpTempItem = Get-Item -LiteralPath $llpResolvedTemp -Force
                if (($llpTempItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) { throw "Refusing to clean reparse-point test output $llpResolvedTemp." }
                Remove-Item -LiteralPath $llpResolvedTemp -Recurse -Force
            }
        }
        catch {
            if ($llpSamplerCleanupError) {
                Write-Warning "Owned probe cleanup also failed: $($_.Exception.Message)"
                throw $llpSamplerCleanupError
            }
            throw
        }
        finally {
            if ($null -ne $llpEvidenceOriginalCursor) {
                Assert-True ([LightLaunchpadSpotlightProbeNative]::SetCursorPos($llpEvidenceOriginalCursor.X, $llpEvidenceOriginalCursor.Y)) 'Could not restore the original optical-evidence cursor.'
                $llpRestoredEvidenceCursor = [LightLaunchpadSpotlightProbeNative+POINT]::new()
                Assert-True ([LightLaunchpadSpotlightProbeNative]::GetCursorPos([ref]$llpRestoredEvidenceCursor)) 'Could not read back the restored optical-evidence cursor.'
                Assert-Equal ([int]$llpEvidenceOriginalCursor.X) ([int]$llpRestoredEvidenceCursor.X) 'Original optical-evidence cursor X was not restored.'
                Assert-Equal ([int]$llpEvidenceOriginalCursor.Y) ([int]$llpRestoredEvidenceCursor.Y) 'Original optical-evidence cursor Y was not restored.'
                Write-Output "METRIC SpotlightEvidencePhysicalCursorRestored observed=$($llpRestoredEvidenceCursor.X),$($llpRestoredEvidenceCursor.Y)"
            }
        }
    }
    if ($llpSamplerCleanupError) { throw $llpSamplerCleanupError }
}
