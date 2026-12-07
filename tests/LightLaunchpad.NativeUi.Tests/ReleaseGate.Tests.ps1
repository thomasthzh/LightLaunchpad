param()

$ErrorActionPreference = 'Stop'
$llpRepo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpTemp = Join-Path ([IO.Path]::GetTempPath()) ('llp-release-gate-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $llpTemp | Out-Null

function Invoke-Gate {
    param([string]$Script, [string[]]$Arguments, [bool]$ShouldPass, [string]$Name)
    $llpLog = Join-Path $llpTemp ($Name + '.log')
    $llpArguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $Script) + $Arguments
    $llpArgumentLine = ($llpArguments | ForEach-Object { '"' + $_.Replace('"', '\"') + '"' }) -join ' '
    $llpErrorLog = Join-Path $llpTemp ($Name + '.stderr.log')
    $llpProcess = Start-Process -FilePath powershell.exe -ArgumentList $llpArgumentLine -WindowStyle Hidden -Wait -PassThru -RedirectStandardOutput $llpLog -RedirectStandardError $llpErrorLog
    $llpExit = $llpProcess.ExitCode
    if (($llpExit -eq 0) -ne $ShouldPass) {
        Get-Content -LiteralPath $llpLog, $llpErrorLog | Write-Output
        throw "$Name returned unexpected exit code $llpExit."
    }
    Write-Output "PASS ReleaseGate_$Name"
}

try {
    $llpChecker = Join-Path $llpRepo 'tools\test-release-performance.ps1'
    if (-not (Test-Path -LiteralPath $llpChecker -PathType Leaf)) { throw 'Release performance gate does not exist.' }
    $llpValid = @{
        warmOpenCount = 30; interactionFrameCount = 600; focusChangeCount = 20
        hotkeyToInputReadyP95Ms = 100; interactionFrameP95Ms = 10; focusFeedbackP95Ms = 30
        hiddenCpuPercent = 0; hiddenPrivateBytes = 15MB; coldHiddenPrivateBytes = 10MB
        initialHiddenPrivateBytes = 12MB; warmHiddenPrivateMaxBytes = 15MB
        warmHiddenPrivateBytes = @((1..30) | ForEach-Object { 15MB }); visiblePrivateBytes = 80MB
        hiddenObservationMilliseconds = 2000; executableSha256 = ('a' * 64)
        buildIdentity = 'development:spotlightflowtest'; output = '\\.\DISPLAY1'; adapter = 'fixture-adapter'
        rendererEvidenceMode = $false
        hiddenPresentedFramesBefore = 10; hiddenPresentedFramesAfter = 10
        hiddenAcquiredFramesBefore = 20; hiddenAcquiredFramesAfter = 20
    }
    $llpJson = Join-Path $llpTemp 'performance.json'
    function Write-Performance { param($Value) [IO.File]::WriteAllText($llpJson, ($Value | ConvertTo-Json -Depth 6)) }
    Write-Performance $llpValid
    Invoke-Gate $llpChecker @('-EvidencePath', $llpJson) $true 'ExactAbsoluteBudget'
    foreach ($llpCase in @(
        @{ name = 'AbsoluteMemoryNotGrowth'; field = 'hiddenPrivateBytes'; value = 128MB },
        @{ name = 'WarmMemory'; field = 'warmHiddenPrivateMaxBytes'; value = 16MB },
        @{ name = 'MissingMemory'; field = 'hiddenPrivateBytes'; value = $null },
        @{ name = 'ZeroColdMemory'; field = 'coldHiddenPrivateBytes'; value = 0 },
        @{ name = 'ShortIdleObservation'; field = 'hiddenObservationMilliseconds'; value = 1000 },
        @{ name = 'IncompleteWarmSamples'; field = 'warmHiddenPrivateBytes'; value = @(15MB) },
        @{ name = 'WrongExecutableIdentity'; field = 'executableSha256'; value = '' },
        @{ name = 'EvidenceModeIsNotProductionLifecycle'; field = 'rendererEvidenceMode'; value = $true },
        @{ name = 'MissingFrameTime'; field = 'interactionFrameP95Ms'; value = $null },
        @{ name = 'NonfiniteTime'; field = 'focusFeedbackP95Ms'; value = 'NaN' },
        @{ name = 'SlowInput'; field = 'hotkeyToInputReadyP95Ms'; value = 181 },
        @{ name = 'SlowFrame'; field = 'interactionFrameP95Ms'; value = 16.8 },
        @{ name = 'HiddenCapture'; field = 'hiddenAcquiredFramesAfter'; value = 21 }
    )) {
        $llpBad = $llpValid.Clone()
        $llpBad[$llpCase.field] = $llpCase.value
        Write-Performance $llpBad
        Invoke-Gate $llpChecker @('-EvidencePath', $llpJson) $false $llpCase.name
    }

    # Execute the real runner in a tiny repository fixture. A failed child must
    # abort execution, preserve its exit code in evidence, and never run later tests.
    $llpFixture = Join-Path $llpTemp 'fixture'
    $llpFixtureTools = Join-Path $llpFixture 'tools'
    $llpFixtureTests = Join-Path $llpFixture 'tests\LightLaunchpad.NativeUi.Tests'
    New-Item -ItemType Directory -Path $llpFixtureTools, $llpFixtureTests | Out-Null
    Copy-Item -LiteralPath (Join-Path $llpRepo 'tools\test-native-ui.ps1') -Destination $llpFixtureTools
    foreach ($llpName in @('AdaptiveEnvironment', 'BackdropBlur', 'SpotlightAlpha', 'InteractionState', 'MaterialRenderer', 'MotionTimeline', 'OrganizationState', 'SceneGeometry', 'SearchIndex', 'TextInput', 'HistoryPersistence')) {
        [IO.File]::WriteAllText((Join-Path $llpFixtureTests ($llpName + '.Tests.ps1')), 'exit 0')
    }
    $llpSentinel = Join-Path $llpTemp 'should-not-run.txt'
    [IO.File]::WriteAllText((Join-Path $llpFixtureTests 'InteractionState.Tests.ps1'), 'exit 23')
    [IO.File]::WriteAllText((Join-Path $llpFixtureTests 'MaterialRenderer.Tests.ps1'), "[IO.File]::WriteAllText('$llpSentinel', 'ran')")
    & git -C $llpFixture init -q
    if ($LASTEXITCODE -ne 0) { throw 'Cannot initialize runner fixture.' }
    $llpEvidence = Join-Path $llpTemp 'runner-evidence'
    Invoke-Gate (Join-Path $llpFixtureTools 'test-native-ui.ps1') @('-Suite', 'Unit', '-EvidenceDirectory', $llpEvidence) $false 'ChildFailureStopsRunner'
    if (Test-Path -LiteralPath $llpSentinel) { throw 'Runner continued after a failing child.' }
    $llpReport = Get-Content -LiteralPath (Join-Path $llpEvidence 'results.json') -Raw | ConvertFrom-Json
    if ($llpReport.passed -or @($llpReport.tests).Count -ne 3 -or $llpReport.tests[2].exitCode -ne 23) {
        throw 'Runner did not record the failing child accurately.'
    }
    Copy-Item -LiteralPath (Join-Path $llpRepo 'tools\package-release.ps1') -Destination $llpFixtureTools
    [IO.File]::WriteAllText((Join-Path $llpFixtureTools 'build-native-ui.ps1'), "[IO.File]::WriteAllText('$llpSentinel', 'built')")
    & git -C $llpFixture config core.autocrlf false
    & git -C $llpFixture add --all
    & git -C $llpFixture -c user.name='LightLaunchpad Tests' -c user.email='tests@lightlaunchpad.local' commit -q -m 'isolated gate contract fixture'
    if ($LASTEXITCODE -ne 0) { throw 'Cannot create clean package gate fixture.' }
    $llpStableOutput = Join-Path $llpTemp 'stable-package'
    Invoke-Gate (Join-Path $llpFixtureTools 'package-release.ps1') @('-OutputRoot', $llpStableOutput) $false 'IncompleteStableReleaseIsBlocked'
    $llpStableError = Get-Content -LiteralPath (Join-Path $llpTemp 'IncompleteStableReleaseIsBlocked.stderr.log') -Raw
    if ($llpStableError -notmatch 'Stable packaging is disabled until LLP-016') { throw 'Clean Stable package did not fail at the intended incomplete-acceptance gate.' }
    if ((Test-Path -LiteralPath $llpStableOutput) -or (Test-Path -LiteralPath $llpSentinel)) { throw 'Blocked Stable packaging ran tests/build or wrote output.' }
    $llpDevOutput = Join-Path $llpTemp 'development-package'
    Invoke-Gate (Join-Path $llpFixtureTools 'package-release.ps1') @('-Development', '-OutputRoot', $llpDevOutput) $false 'FailedTestPreventsPackageBuild'
    if ((Test-Path -LiteralPath $llpSentinel) -or @(Get-ChildItem -LiteralPath $llpDevOutput -Filter '*.zip' -Recurse -ErrorAction SilentlyContinue).Count) {
        throw 'Packaging built or zipped after a failing production test.'
    }
    # This fixture proves runner mechanics only, not NativeUi acceptance. The
    # optional AppHost argument list is null when Explorer restart is not chosen.
    foreach ($llpName in @('InteractionState', 'MaterialRenderer', 'ExecutableIdentity', 'AppHost', 'Persistence', 'CatalogShellBroker', 'SettingsTransactions', 'TextInputBehavior', 'LaunchpadFlowBehavior', 'OrganizationShellBehavior', 'AdaptiveWindowBehavior', 'SettingsPagesBehavior', 'PackageGate', 'ReleaseGate', 'MaterialRendererBehavior', 'SpotlightFlowBehavior')) {
        [IO.File]::WriteAllText((Join-Path $llpFixtureTests ($llpName + '.Tests.ps1')), 'exit 0')
    }
    $llpOptionalEvidence = Join-Path $llpTemp 'optional-arguments-evidence'
    Invoke-Gate (Join-Path $llpFixtureTools 'test-native-ui.ps1') @('-Suite', 'Behavior', '-EvidenceDirectory', $llpOptionalEvidence) $true 'RunnerHandlesEmptyOptionalArguments'
    $llpOptionalReport = Get-Content -LiteralPath (Join-Path $llpOptionalEvidence 'results.json') -Raw | ConvertFrom-Json
    if (-not $llpOptionalReport.passed -or $llpOptionalReport.releaseApproval -or @($llpOptionalReport.tests).Count -ne 30) {
        throw 'Fixture runner did not record its complete partial suite without release approval.'
    }
}
finally {
    $llpResolved = (Get-Item -LiteralPath $llpTemp -Force).FullName
    $llpParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
    if ([IO.Path]::GetDirectoryName($llpResolved) -ne $llpParent -or (Get-Item -LiteralPath $llpResolved -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw 'Unsafe release gate fixture cleanup target.'
    }
    $llpLinks = @(Get-ChildItem -LiteralPath $llpResolved -Force -Recurse | Where-Object { $_.Attributes -band [IO.FileAttributes]::ReparsePoint })
    if ($llpLinks.Count) { throw 'Refusing to traverse a reparse-point fixture.' }
    Remove-Item -LiteralPath $llpResolved -Recurse -Force
}
