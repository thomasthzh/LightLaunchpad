param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$llpTokens = $null; $llpErrors = $null
$llpTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot '..\..\tools\capture-material-evidence.ps1'), [ref]$llpTokens, [ref]$llpErrors)
if ($llpErrors.Count) { throw ($llpErrors | Out-String) }
$llpFlowTokens = $null; $llpFlowErrors = $null
$llpFlowTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'SpotlightFlowBehavior.Tests.ps1'), [ref]$llpFlowTokens, [ref]$llpFlowErrors)
if ($llpFlowErrors.Count) { throw ($llpFlowErrors | Out-String) }
foreach ($llpName in @('Assert-True', 'Get-LlpEvidenceWindowOffsetRect', 'Assert-LlpEvidenceFocusState')) {
    $llpHelper = $llpFlowTree.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $llpName }, $true) | Select-Object -First 1
    if ($null -eq $llpHelper) { throw "Missing actual offset helper $llpName." }
    . ([scriptblock]::Create($llpHelper.Extent.Text))
}
$llpAuxFocusReady = [pscustomobject]@{ focus = 'auxiliary'; solidSurface = $false; focusedResultPath = 'Flow Beta.exe'; materialAuxiliaryRendered = $true; materialAuxiliaryFocused = $true; materialAuxiliarySceneGeneration = 19; materialSceneGeneration = 19; materialPresentedSceneGeneration = 19; auxiliaryPresentation = [pscustomobject]@{ focused = $true } }
Assert-LlpEvidenceFocusState $llpAuxFocusReady 'auxiliary'
foreach ($llpReadyFocusMutation in @('results', 'submitted-aux-not-focused', 'uncommitted-aux', 'stale-aux-scene', 'stale-presented-scene', 'aux-not-focused')) {
    $llpChangedReadyFocus = $llpAuxFocusReady | ConvertTo-Json -Depth 5 | ConvertFrom-Json
    if ($llpReadyFocusMutation -eq 'results') { $llpChangedReadyFocus.focus = 'results' }
    if ($llpReadyFocusMutation -eq 'submitted-aux-not-focused') { $llpChangedReadyFocus.auxiliaryPresentation.focused = $false }
    if ($llpReadyFocusMutation -eq 'uncommitted-aux') { $llpChangedReadyFocus.materialAuxiliaryRendered = $false }
    if ($llpReadyFocusMutation -eq 'stale-aux-scene') { $llpChangedReadyFocus.materialAuxiliarySceneGeneration = 18 }
    if ($llpReadyFocusMutation -eq 'stale-presented-scene') { $llpChangedReadyFocus.materialPresentedSceneGeneration = 18 }
    if ($llpReadyFocusMutation -eq 'aux-not-focused') { $llpChangedReadyFocus.materialAuxiliaryFocused = $false }
    $llpRejected = $false
    try { Assert-LlpEvidenceFocusState $llpChangedReadyFocus 'auxiliary' } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw "Auxiliary ready guard accepted $llpReadyFocusMutation actual focus authority." }
}
$llpOffsetRect = [pscustomobject]@{ left = 545; top = 224; right = 2015; bottom = 1304 }
$llpOffsetMonitor = [pscustomobject]@{ left = 0; top = 0; right = 2560; bottom = 1600 }
$llpMoved = Get-LlpEvidenceWindowOffsetRect $llpOffsetRect $llpOffsetMonitor -128 -128
if ($llpMoved.left -ne 417 -or $llpMoved.top -ne 96 -or $llpMoved.right -ne 1887 -or $llpMoved.bottom -ne 1176) { throw 'Offset geometry altered size or did not use physical coordinates.' }
foreach ($llpInvalidOffsets in @(@(-546, 0), @(0, -225), @(546, 0), @(0, 297), @(8193, 0))) {
    $llpRejected = $false
    try { $null = Get-LlpEvidenceWindowOffsetRect $llpOffsetRect $llpOffsetMonitor $llpInvalidOffsets[0] $llpInvalidOffsets[1] } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw 'Invalid or out-of-DISPLAY1 offset was accepted.' }
}
$llpForwarding = @($llpTree.FindAll({ param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and $n.Left.Extent.Text -in @('$llpFlowArguments', '$llpChildArguments') -and $n.Right.Extent.Text.Contains("'-EvidenceDpi'") }, $true))
if ($llpForwarding.Count -ne 3 -or @($llpForwarding | Where-Object { -not $_.Right.Extent.Text.Contains("'-EvidenceWindowOffsetX'") -or -not $_.Right.Extent.Text.Contains("'-EvidenceWindowOffsetY'") -or -not $_.Right.Extent.Text.Contains("'-EvidenceFocusTarget'") }).Count -gt 0) { throw 'Controlled, supplemental, or parent offset/focus forwarding was omitted.' }
if (-not $llpFlowTree.Extent.Text.Contains("`$PSBoundParameters.ContainsKey('EvidenceFocusTarget')") -or -not $llpFlowTree.Extent.Text.Contains('Send-LlpKey $llpWindow 0x09') -or -not $llpFlowTree.Extent.Text.Contains('Assert-LlpEvidenceFocusState $llpMaterialReady $EvidenceFocusTarget')) { throw 'Auxiliary evidence does not use its restricted real Tab route and actual ready-state guard.' }
if (-not $llpFlowTree.Extent.Text.Contains("`$PSBoundParameters.ContainsKey('EvidenceWindowOffsetX')") -or -not $llpFlowTree.Extent.Text.Contains("`$PSBoundParameters.ContainsKey('EvidenceWindowOffsetY')")) { throw 'Offset parameters are not explicitly restricted to EvidenceOnly.' }
$llpOffsetGuard = $llpFlowTree.FindAll({ param($n) $n -is [Management.Automation.Language.IfStatementAst] -and $n.Extent.Text.Contains("`$PSBoundParameters.ContainsKey('EvidenceWindowOffsetX')") }, $true) | Select-Object -First 1
$llpGuardBlock = [scriptblock]::Create('param([switch]$EvidenceOnly, [int]$EvidenceWindowOffsetX, [int]$EvidenceWindowOffsetY)' + [Environment]::NewLine + $llpOffsetGuard.Extent.Text)
foreach ($llpAxis in @('EvidenceWindowOffsetX', 'EvidenceWindowOffsetY')) {
    $llpGuardArguments = @{ $llpAxis = 0 }
    $llpRejected = $false
    try { & $llpGuardBlock @llpGuardArguments } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw 'Explicit offset parameter was accepted outside EvidenceOnly, even at zero.' }
    $llpGuardArguments.EvidenceOnly = $true
    & $llpGuardBlock @llpGuardArguments
}
$llpPresentedRead = $llpTree.FindAll({ param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and $n.Left.Extent.Text -eq '$llpReadySnapshot' -and $n.Right.Extent.Text.Contains('Get-Content') -and $n.Right.Extent.Text.Contains('$llpPresentedReadyPath') }, $true) | Select-Object -First 1
if ($null -eq $llpPresentedRead) { throw 'Missing actual presented-scene read.' }
for ($llpParent = $llpPresentedRead.Parent; $null -ne $llpParent; $llpParent = $llpParent.Parent) {
    if ($llpParent -is [Management.Automation.Language.IfStatementAst] -and @($llpParent.Clauses | Where-Object { $_.Item1.Extent.Text -match '\$llpControlled' }).Count -gt 0) { throw 'Supplemental evidence skips actual presented-scene read.' }
}
if (-not $llpTree.Extent.Text.Contains('[uint64]$llpReadySnapshot.materialSceneGeneration -eq [uint64]$llpFrozenReadySnapshot.materialEvidenceFreezeSceneGeneration')) { throw 'Actual presented scene lost its freeze-generation binding.' }
foreach ($llpName in @('Get-LlpTruePixelAnalysis', 'Get-LlpLegacySearchSamplingModel', 'Assert-LlpEvidenceResumeOffset', 'Assert-LlpEvidenceResumeFocus', 'Assert-LlpEvidenceResumeContent', 'Get-LlpCapturedAuxiliaryPresentation')) {
    $llpHelper = $llpTree.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $llpName }, $true) | Select-Object -First 1
    if ($null -eq $llpHelper) { throw "Missing actual metadata helper $llpName." }
    . ([scriptblock]::Create($llpHelper.Extent.Text))
}
$llpSavedOffset = [pscustomobject]@{ evidenceWindowOffset = [pscustomobject]@{ xPx = -128; yPx = -128 } }
Assert-LlpEvidenceResumeOffset $llpSavedOffset -128 -128
Assert-LlpEvidenceResumeOffset ([pscustomobject]@{}) 0 0
foreach ($llpResumeInput in @(@($llpSavedOffset, 0, 0), @([pscustomobject]@{}, -128, -128))) {
    $llpRejected = $false
    try { Assert-LlpEvidenceResumeOffset $llpResumeInput[0] $llpResumeInput[1] $llpResumeInput[2] } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw 'Resume reused prior offset PNG under a different requested fixture position.' }
}
$llpActualAuxReady = [pscustomobject]@{ materialAuxiliaryRendered = $true; materialAuxiliarySceneGeneration = 19; materialAuxiliaryBounds = [pscustomobject]@{ left = 80; top = 50; right = 90; bottom = 60 }; materialAuxiliaryText = 'actual'; materialAuxiliaryFocused = $true }
$llpCapturedAux = Get-LlpCapturedAuxiliaryPresentation $llpActualAuxReady $false
if ($llpCapturedAux.text -cne 'actual' -or -not $llpCapturedAux.focused -or $llpCapturedAux.sceneGeneration -ne 19 -or $llpCapturedAux.bounds.left -ne 80) { throw 'Capture fabricated auxiliary text/focus/geometry instead of preserving actual committed fields.' }
$llpActualAuxReady.PSObject.Properties.Remove('materialAuxiliaryText')
if ($null -ne (Get-LlpCapturedAuxiliaryPresentation $llpActualAuxReady $false)) { throw 'Capture supplied a default auxiliary label for missing actual authority.' }
$llpOldAccepted = [pscustomobject]@{ executableSha256 = 'a' * 64; focus = 'results'; solidSurface = $false; contentAcceptance = [pscustomobject]@{ accepted = $true; report = [pscustomobject]@{ accepted = $true; measurements = @() } } }
foreach ($llpResumeCase in @(@(('b' * 64), $false), @(('a' * 64), $true))) {
    $llpRejected = $false
    try { Assert-LlpEvidenceResumeContent $llpOldAccepted $llpResumeCase[0] $llpResumeCase[1] } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw 'Resume accepted a different executable or historical glass proof without mandatory auxiliary coverage.' }
}
$llpOldAccepted.contentAcceptance.report | Add-Member -NotePropertyMembers @{ auxiliaryCoverageScope = 'actual-auxiliary-glyph-unfocused-optical-border-not-focus-indicator'; auxiliaryPresentation = [pscustomobject]@{ focused = $false } }
$llpOldAccepted.contentAcceptance.report.measurements = @('search', 'focused-title', 'unfocused-title', 'focus-rim', 'auxiliary-text') | ForEach-Object { [pscustomobject]@{ name = $_; kind = if ($_ -eq 'focus-rim') { 'focus' } else { 'glyph' } } }
Assert-LlpEvidenceResumeContent $llpOldAccepted ('a' * 64) $true
$llpAuxResume = $llpOldAccepted | ConvertTo-Json -Depth 8 | ConvertFrom-Json
$llpAuxResume.focus = 'auxiliary'
$llpAuxResume | Add-Member -NotePropertyMembers @{ evidenceFocusTarget = 'auxiliary'; resultKeyboardFocused = $false }
$llpAuxResume.contentAcceptance.report | Add-Member -NotePropertyMembers @{ focus = 'auxiliary'; evidenceFocusTarget = 'auxiliary'; resultKeyboardFocused = $false }
$llpAuxResume.contentAcceptance.report.auxiliaryPresentation.focused = $true
$llpAuxResume.contentAcceptance.report.auxiliaryCoverageScope = 'actual-auxiliary-glyph-and-focused-rim'
$llpAuxResume.contentAcceptance.report.measurements = @('search', 'first-title', 'second-title', 'auxiliary-text', 'auxiliary-focus-rim') | ForEach-Object { [pscustomobject]@{ name = $_; kind = if ($_ -eq 'auxiliary-focus-rim') { 'focus' } else { 'glyph' } } }
Assert-LlpEvidenceResumeContent $llpAuxResume ('a' * 64) $true 'auxiliary'
foreach ($llpFocusResumeMutation in @('different-request', 'legacy-results-requested-aux', 'missing-actual-focus', 'simultaneous-focus', 'missing-requested-target', 'missing-report-focus', 'wrong-report-target', 'six-regions', 'wrong-focus-kind')) {
    $llpChangedFocusResume = $llpAuxResume | ConvertTo-Json -Depth 8 | ConvertFrom-Json
    $llpRequestedTarget = 'auxiliary'
    if ($llpFocusResumeMutation -eq 'different-request') { $llpRequestedTarget = 'results' }
    if ($llpFocusResumeMutation -eq 'legacy-results-requested-aux') { $llpChangedFocusResume = $llpOldAccepted }
    if ($llpFocusResumeMutation -eq 'missing-actual-focus') { $llpChangedFocusResume.PSObject.Properties.Remove('focus') }
    if ($llpFocusResumeMutation -eq 'simultaneous-focus') { $llpChangedFocusResume.resultKeyboardFocused = $true }
    if ($llpFocusResumeMutation -eq 'missing-requested-target') { $llpChangedFocusResume.PSObject.Properties.Remove('evidenceFocusTarget') }
    if ($llpFocusResumeMutation -eq 'missing-report-focus') { $llpChangedFocusResume.contentAcceptance.report.PSObject.Properties.Remove('focus') }
    if ($llpFocusResumeMutation -eq 'wrong-report-target') { $llpChangedFocusResume.contentAcceptance.report.evidenceFocusTarget = 'results' }
    if ($llpFocusResumeMutation -eq 'six-regions') { $llpChangedFocusResume.contentAcceptance.report.measurements += [pscustomobject]@{ name = 'focus-rim'; kind = 'focus' } }
    if ($llpFocusResumeMutation -eq 'wrong-focus-kind') { ($llpChangedFocusResume.contentAcceptance.report.measurements | Where-Object name -eq 'auxiliary-focus-rim').kind = 'glyph' }
    $llpRejected = $false
    try { Assert-LlpEvidenceResumeContent $llpChangedFocusResume ('a' * 64) $true $llpRequestedTarget } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw "Resume accepted $llpFocusResumeMutation actual focus coverage." }
}
$llpImpossibleResults = $llpOldAccepted | ConvertTo-Json -Depth 8 | ConvertFrom-Json
$llpImpossibleResults.contentAcceptance.report.auxiliaryPresentation.focused = $true
$llpImpossibleResults.contentAcceptance.report.measurements += [pscustomobject]@{ name = 'auxiliary-focus-rim'; kind = 'focus' }
$llpRejected = $false
try { Assert-LlpEvidenceResumeContent $llpImpossibleResults ('a' * 64) $true } catch { $llpRejected = $true }
if (-not $llpRejected) { throw 'Resume accepted impossible simultaneous result/auxiliary keyboard focus.' }
$llpWrongKind = $llpOldAccepted | ConvertTo-Json -Depth 6 | ConvertFrom-Json
($llpWrongKind.contentAcceptance.report.measurements | Where-Object name -eq 'search').kind = 'focus'
$llpRejected = $false
try { Assert-LlpEvidenceResumeContent $llpWrongKind ('a' * 64) $true } catch { $llpRejected = $true }
if (-not $llpRejected) { throw 'Resume accepted search misclassified as a lower-threshold focus region.' }
($llpWrongKind.contentAcceptance.report.measurements | Where-Object name -eq 'search').kind = 'glyph'
Assert-LlpEvidenceResumeContent $llpWrongKind ('a' * 64) $true
$llpSolidResume = $llpOldAccepted | ConvertTo-Json -Depth 6 | ConvertFrom-Json
$llpSolidResume.solidSurface = $true
$llpSolidResume.contentAcceptance.report.auxiliaryCoverageScope = 'unavailable-actual-host-solid-auxiliary-paint-not-exported'
$llpRejected = $false
try { Assert-LlpEvidenceResumeContent $llpSolidResume ('a' * 64) $true } catch { $llpRejected = $true }
if (-not $llpRejected) { throw 'Solid resume accepted fabricated fifth auxiliary renderer-coverage region.' }
$llpSolidResume.contentAcceptance.report.measurements = @($llpSolidResume.contentAcceptance.report.measurements | Where-Object name -ne 'auxiliary-text')
Assert-LlpEvidenceResumeContent $llpSolidResume ('a' * 64) $true
$llpLegacy = [pscustomobject]@{ width = 100; height = 80; outsideRoundedBoundaryMaxDelta255 = 1; searchCenterTranslationDip = .25; maximumEdgeDisplacementDip = 999; edgeSampleVectors = @([pscustomobject]@{ displacementDip = 999 }); duplicatedComponentRatio = .9; focusedTileScaleDeltaPercent = 90; textContrastMinimum = 1; focusBoundaryTargetMinimum = 1 }
$llpActual = [pscustomobject]@{ measurements = @([pscustomobject]@{ name = 'search'; kind = 'glyph'; pixels = [pscustomobject]@{ minimumActualCoreHaloContrast = 6 } }, [pscustomobject]@{ name = 'focused-title'; kind = 'glyph'; pixels = [pscustomobject]@{ minimumActualCoreHaloContrast = 7 } }, [pscustomobject]@{ name = 'unfocused-title'; kind = 'glyph'; pixels = [pscustomobject]@{ minimumActualCoreHaloContrast = 8 } }, [pscustomobject]@{ name = 'focus-rim'; kind = 'focus'; pixels = [pscustomobject]@{ minimumActualCoreHaloContrast = 4 } }, [pscustomobject]@{ name = 'focused-icon'; kind = 'independent-fixture-icon'; pixels = [pscustomobject]@{ duplicatedComponentRatio = .01; focusedTileScaleDeltaPercent = .2 } }, [pscustomobject]@{ name = 'unfocused-icon'; kind = 'independent-fixture-icon'; pixels = [pscustomobject]@{ duplicatedComponentRatio = 0; focusedTileScaleDeltaPercent = 0 } }) }
$llpMeasured = Get-LlpTruePixelAnalysis $llpLegacy $llpActual $true
$llpRoundtrip = $llpMeasured | ConvertTo-Json -Depth 8 | ConvertFrom-Json
foreach ($llpOldField in @('searchCenterTranslationDip', 'edgeSampleVectors', 'maximumEdgeDisplacementDip')) { if ($null -ne $llpRoundtrip.PSObject.Properties[$llpOldField]) { throw 'Synthetic search model leaked into current true pixel analysis.' } }
if ($llpRoundtrip.textContrastMinimum -ne 6 -or $llpRoundtrip.focusBoundaryTargetMinimum -ne 4 -or $llpRoundtrip.duplicatedComponentRatio -ne .01 -or $llpRoundtrip.focusedTileScaleDeltaPercent -ne .2 -or $llpRoundtrip.outsideRoundedBoundaryMaxDelta255 -ne 1) { throw 'Metadata isolation changed a real measured gate.' }
$llpSupplemental = Get-LlpTruePixelAnalysis $llpLegacy $llpActual $false
if ($null -ne $llpSupplemental.outsideRoundedBoundaryMaxDelta255 -or $llpSupplemental.measurementSources.boundary -ne 'unavailable-supplemental-desktop-no-controlled-background') { throw 'Supplemental boundary placeholder was presented as measured pixels.' }
$llpManifestMap = $llpTree.FindAll({ param($n) $n -is [Management.Automation.Language.HashtableAst] -and $n.Extent.Text.Contains('baselineFrameIdentity = [uint64]$llpDiagnostics.baselineFrameIdentity') -and $n.Extent.Text.Contains('contentAcceptance =') }, $true) | Select-Object -First 1
if ($null -eq $llpManifestMap) { throw 'Missing actual manifest entry mapping.' }
foreach ($llpTrueContent in @($false, $true)) {
    $llpCase = 'metadata-fixture'
    $llpDiagnostics = [pscustomobject]@{ controlled = $true; monitorDevice = '\\.\DISPLAY1'; effectiveDpi = 144; viewport = [pscustomobject]@{ left = 0; top = 0; right = 100; bottom = 80 }; rendererPath = 'high-fidelity'; nativeUiPid = 1; executableSha256 = 'a' * 64; buildIdentity = 'development:fixture'; baselineFrameIdentity = 1; candidateFrameIdentity = 2; png = 'fixture.png'; pixelAnalysis = if ($llpTrueContent) { $llpRoundtrip } else { $llpLegacy } }
    if ($llpTrueContent) { $llpDiagnostics | Add-Member -NotePropertyName legacyPixelAnalysis -NotePropertyValue $llpLegacy }
    $llpDiagnostics | Add-Member -NotePropertyMembers @{ focus = 'results'; evidenceFocusTarget = 'results' }
    $llpDiagnostics | Add-Member -NotePropertyName evidenceWindowOffset -NotePropertyValue ([pscustomobject]@{ xPx = -128; yPx = -128; scope = 'explicit-owned-HWND-test-fixture-not-centered-layout' })
    $llpEntry = & ([scriptblock]::Create('[ordered]' + $llpManifestMap.Extent.Text))
    $llpEntry = $llpEntry | ConvertTo-Json -Depth 10 | ConvertFrom-Json
    if ($null -ne $llpEntry.PSObject.Properties['maximumEdgeDisplacementDip'] -or $llpEntry.legacySearchSamplingModel.source -ne 'synthetic-legacy-search-sampling-formula-not-pixel-optics' -or $llpEntry.legacySearchSamplingModel.maximumEdgeDisplacementDip -ne 999 -or $llpEntry.legacySearchSamplingModel.limitation -notmatch 'not.*refraction') { throw 'Manifest represented legacy synthetic displacement as measured optics.' }
    if ($llpEntry.evidenceWindowOffset.xPx -ne -128 -or $llpEntry.evidenceWindowOffset.yPx -ne -128 -or $llpEntry.evidenceWindowOffset.scope -ne 'explicit-owned-HWND-test-fixture-not-centered-layout') { throw 'Manifest lost explicit offset fixture provenance.' }
    if ($llpEntry.evidenceFocusTarget -cne 'results' -or $llpEntry.focus -cne 'results' -or $llpEntry.resultKeyboardFocused -isnot [bool] -or -not $llpEntry.resultKeyboardFocused) { throw 'Manifest lost actual requested/result keyboard focus binding.' }
    $llpDiagnostics.controlled = $false
    $llpEntry = & ([scriptblock]::Create('[ordered]' + $llpManifestMap.Extent.Text))
    if ($null -ne $llpEntry.outsideRoundedBoundaryMaxDelta255) { throw 'Manifest represented unavailable supplemental boundary as zero measured error.' }
}
'PASS MaterialEvidenceMetadata_ActualMapping_StrictModeRoundtripOnly'
