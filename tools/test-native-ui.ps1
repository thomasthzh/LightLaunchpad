param(
    [ValidateSet('Unit', 'Behavior', 'Acceptance')][string]$Suite = 'Unit',
    [string]$EvidenceDirectory = '',
    [switch]$RestartExplorer
)

$ErrorActionPreference = 'Stop'
$llpRepo = Split-Path -Parent $PSScriptRoot
if ($Suite -eq 'Acceptance' -and -not $RestartExplorer) {
    throw 'The acceptance suite restarts Explorer. Explicitly supply -RestartExplorer on an isolated interactive Windows test desktop. Passing this partial suite is not release approval.'
}
if ([string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
    $EvidenceDirectory = Join-Path $llpRepo ('artifacts\native-gates-' + [Guid]::NewGuid().ToString('N'))
}
$llpEvidence = if ([IO.Path]::IsPathRooted($EvidenceDirectory)) { [IO.Path]::GetFullPath($EvidenceDirectory) } else { [IO.Path]::GetFullPath((Join-Path $llpRepo $EvidenceDirectory)) }
if (Test-Path -LiteralPath $llpEvidence) {
    if ((Get-Item -LiteralPath $llpEvidence -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Evidence directory must not be a reparse point.' }
    if (@(Get-ChildItem -LiteralPath $llpEvidence -Force).Count) { throw 'Use an empty evidence directory; previous gate files will not be overwritten.' }
}
New-Item -ItemType Directory -Force -Path $llpEvidence | Out-Null
$llpTests = [Collections.Generic.List[object]]::new()
$llpPassed = $false
$llpStarted = [DateTime]::UtcNow.ToString('o')
$llpTestDirectory = Join-Path $llpRepo 'tests\LightLaunchpad.NativeUi.Tests'

function Invoke-LlpCheck {
    param([string]$Name, [string]$Script, [string[]]$Parameters = @())
    if ($null -eq $Parameters) { $Parameters = @() }
    if (-not (Test-Path -LiteralPath $Script -PathType Leaf)) { throw "Required test is missing: $Script" }
    $llpOutput = Join-Path $llpEvidence ($Name + '.log')
    $llpError = Join-Path $llpEvidence ($Name + '.stderr.log')
    $llpArguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $Script) + $Parameters
    $llpArgumentLine = ($llpArguments | ForEach-Object { '"' + $_.Replace('"', '\"') + '"' }) -join ' '
    Write-Output "RUN $Name"
    $llpTimer = [Diagnostics.Stopwatch]::StartNew()
    $llpChild = Start-Process -FilePath powershell.exe -ArgumentList $llpArgumentLine -WorkingDirectory $llpRepo -WindowStyle Hidden -PassThru -RedirectStandardOutput $llpOutput -RedirectStandardError $llpError
    # Cache the owned process handle before it exits. PowerShell otherwise may
    # return a Process object whose ExitCode remains null after WaitForExit.
    $null = $llpChild.Handle
    if (-not $llpChild.WaitForExit(1800000)) {
        # Terminate only this gate's still-live child tree, never installed LLP.
        & taskkill.exe /PID $llpChild.Id /T /F | Out-Null
        $llpTests.Add([pscustomobject]@{ name = $Name; exitCode = -1; elapsedSeconds = 1800; stdout = $llpOutput; stderr = $llpError })
        throw "Native gate '$Name' exceeded thirty minutes; its owned test process tree was stopped."
    }
    $llpChild.Refresh()
    $llpTests.Add([pscustomobject]@{ name = $Name; exitCode = $llpChild.ExitCode; elapsedSeconds = [Math]::Round($llpTimer.Elapsed.TotalSeconds, 3); stdout = $llpOutput; stderr = $llpError })
    if ($llpChild.ExitCode -ne 0) {
        Get-Content -LiteralPath $llpOutput, $llpError -Tail 18 | Write-Output
        throw "Native gate '$Name' failed with exit code $($llpChild.ExitCode). No subsequent gate or package is allowed."
    }
    Write-Output "PASS $Name"
}

try {
    foreach ($llpName in @('AdaptiveEnvironment', 'BackdropCaptureRegion', 'PhysicalCaptureRegion', 'SpotlightAlpha', 'InteractionState', 'MotionTimeline', 'OrganizationState', 'SceneGeometry', 'SearchIndex', 'TextInput', 'HistoryPersistence', 'SpringSolver', 'CommandRegistry', 'Vault')) {
        Invoke-LlpCheck $llpName (Join-Path $llpTestDirectory ($llpName + '.Tests.ps1'))
    }
    Invoke-LlpCheck 'MaterialEvidenceBackgroundActivation' (Join-Path $llpTestDirectory 'MaterialEvidenceBackgroundActivation.Tests.ps1') @('-EvidenceDirectory', (Join-Path $llpEvidence 'background-activation'))
    if ($Suite -ne 'Unit') {
        foreach ($llpName in @('ReadySnapshotContract', 'SpotlightExistingExecutableContract', 'PostWorkloadMemoryTimelineContract', 'EvidenceCandidateBoundsContract')) {
            Invoke-LlpCheck $llpName (Join-Path $llpTestDirectory ($llpName + '.Tests.ps1'))
        }
        # These tests share desktop focus and global keys. Never parallelize them.
        Invoke-LlpCheck 'ExecutableIdentity' (Join-Path $llpTestDirectory 'ExecutableIdentity.Tests.ps1')
        $llpHostParameters = if ($RestartExplorer) { @('-RestartExplorer') } else { @() }
        Invoke-LlpCheck 'AppHost' (Join-Path $llpTestDirectory 'AppHost.Tests.ps1') $llpHostParameters
        foreach ($llpName in @('Persistence', 'CatalogShellBroker', 'SettingsTransactions')) {
            Invoke-LlpCheck $llpName (Join-Path $llpTestDirectory ($llpName + '.Tests.ps1'))
        }
        Invoke-LlpCheck 'TextInputBehavior' (Join-Path $llpTestDirectory 'TextInputBehavior.Tests.ps1') @('-EvidenceDirectory', (Join-Path $llpEvidence 'text-input'))
        foreach ($llpName in @('LaunchpadFlowBehavior', 'OrganizationShellBehavior')) {
            Invoke-LlpCheck $llpName (Join-Path $llpTestDirectory ($llpName + '.Tests.ps1'))
        }
        Invoke-LlpCheck 'AdaptiveWindowBehavior' (Join-Path $llpTestDirectory 'AdaptiveWindowBehavior.Tests.ps1') @('-EvidenceDirectory', (Join-Path $llpEvidence 'adaptive'))
        $llpSettingsBuild = Join-Path $llpEvidence 'settings-build'
        Invoke-LlpCheck 'SettingsBuild' (Join-Path $PSScriptRoot 'build-native-ui.ps1') @('-OutputDirectory', $llpSettingsBuild, '-BuildCommit', 'settingspagesgate')
        Invoke-LlpCheck 'SettingsPagesBehavior' (Join-Path $llpTestDirectory 'SettingsPagesBehavior.Tests.ps1') @('-ExecutablePath', (Join-Path $llpSettingsBuild 'LightLaunchpad.NativeUi.exe'))
        Invoke-LlpCheck 'PackageFailureContracts' (Join-Path $llpTestDirectory 'PackageGate.Tests.ps1') @('-ExecutablePath', (Join-Path $llpSettingsBuild 'LightLaunchpad.NativeUi.exe'), '-EvidenceDirectory', (Join-Path $llpEvidence 'package-negative'))
        Invoke-LlpCheck 'GateFailureContracts' (Join-Path $llpTestDirectory 'ReleaseGate.Tests.ps1')
        Invoke-LlpCheck 'MaterialLifecycleAndRecovery' (Join-Path $llpTestDirectory 'MaterialRendererBehavior.Tests.ps1') @('-Mode', 'Lifecycle')
        # Host runs both normal and forced-fallback canonical Spotlight flows.
        Invoke-LlpCheck 'MaterialHostAndSpotlightFlows' (Join-Path $llpTestDirectory 'MaterialRendererBehavior.Tests.ps1') @('-Mode', 'Host')
        Invoke-LlpCheck 'HiddenResourcesNormal' (Join-Path $llpTestDirectory 'SpotlightFlowBehavior.Tests.ps1') @('-HiddenResourcesOnly', '-EvidenceDirectory', (Join-Path $llpEvidence 'hidden-normal'))
        Invoke-LlpCheck 'HiddenResourcesFallback' (Join-Path $llpTestDirectory 'SpotlightFlowBehavior.Tests.ps1') @('-HiddenResourcesOnly', '-MaterialFailure', 'initialization', '-EvidenceDirectory', (Join-Path $llpEvidence 'hidden-fallback'))
        Invoke-LlpCheck 'DisplayExperienceNormal' (Join-Path $llpTestDirectory 'SpotlightFlowBehavior.Tests.ps1') @('-DisplayExperienceOnly', '-EvidenceDirectory', (Join-Path $llpEvidence 'display-normal'))
        Invoke-LlpCheck 'DisplayExperienceFallback' (Join-Path $llpTestDirectory 'SpotlightFlowBehavior.Tests.ps1') @('-DisplayExperienceOnly', '-MaterialFailure', 'initialization', '-EvidenceDirectory', (Join-Path $llpEvidence 'display-fallback'))
    }
    if ($Suite -eq 'Acceptance') {
        $llpVisual = Join-Path $llpEvidence 'visual'
        Invoke-LlpCheck 'CaptureMaterialEvidence' (Join-Path $PSScriptRoot 'capture-material-evidence.ps1') @('-OutputDirectory', $llpVisual, '-ForceCapture')
        Invoke-LlpCheck 'MaterialPixels' (Join-Path $llpTestDirectory 'MaterialRendererBehavior.Tests.ps1') @('-Mode', 'Visual', '-EvidenceDirectory', $llpVisual)
        $llpPerformance = Join-Path $llpEvidence 'performance'
        Invoke-LlpCheck 'SpotlightPerformance' (Join-Path $llpTestDirectory 'SpotlightFlowBehavior.Tests.ps1') @('-PerformanceOnly', '-EvidenceDirectory', $llpPerformance)
        Invoke-LlpCheck 'AbsoluteReleasePerformance' (Join-Path $PSScriptRoot 'test-release-performance.ps1') @('-EvidencePath', (Join-Path $llpPerformance 'performance.json'))
    }
    $llpPassed = $true
}
finally {
    [pscustomobject]@{ schemaVersion = 1; suite = $Suite; startedUtc = $llpStarted; finishedUtc = [DateTime]::UtcNow.ToString('o'); passed = $llpPassed; releaseApproval = $false; explorerRestartRequested = $RestartExplorer.IsPresent; tests = @($llpTests.ToArray()) } |
        ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $llpEvidence 'results.json') -Encoding UTF8
}
Write-Output "PASS NativeSuite_$Suite $($llpTests.Count)/$($llpTests.Count) evidence=$llpEvidence"
