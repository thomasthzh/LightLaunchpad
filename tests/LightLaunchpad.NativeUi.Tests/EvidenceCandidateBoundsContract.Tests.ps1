# CPU-only geometry and actual invocation contracts. No HWND, native build,
# capture, GPU, or performance operation is executed.
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$llpCandidateSourcePath = Join-Path $PSScriptRoot 'SpotlightFlowBehavior.Tests.ps1'
$llpCandidateTokens = $null; $llpCandidateErrors = $null
$llpCandidateTree = [Management.Automation.Language.Parser]::ParseFile($llpCandidateSourcePath, [ref]$llpCandidateTokens, [ref]$llpCandidateErrors)
if ($llpCandidateErrors.Count) { throw ($llpCandidateErrors | Out-String) }
function Assert-LlpCandidateContract([bool]$Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
function Test-LlpCandidateContained($Inner, $Outer) {
    $Inner.left -ge $Outer.left -and $Inner.top -ge $Outer.top -and
        $Inner.right -le $Outer.right -and $Inner.bottom -le $Outer.bottom -and
        $Inner.right -gt $Inner.left -and $Inner.bottom -gt $Inner.top
}

# The retained failing96 fixture is disjoint from both the actual window and
# its physical capture ROI; merely changing the GPU hash gate is not a fix.
$llpOldCandidate = [pscustomobject]@{ left = 48; top = 48; right = 288; bottom = 208 }
$llpActual96Window = [pscustomobject]@{ left = 790; top = 404; right = 1770; bottom = 1124 }
$llpActual96Copy = [pscustomobject]@{ left = 630; top = 246; right = 1930; bottom = 1282 }
Assert-LlpCandidateContract ($llpOldCandidate.right -le $llpActual96Window.left -and $llpOldCandidate.bottom -le $llpActual96Window.top -and $llpOldCandidate.right -le $llpActual96Copy.left -and $llpOldCandidate.bottom -le $llpActual96Copy.top) 'The old fixed-coordinate negative control no longer reproduces the observed disjoint placement.'
Write-Output 'PASS EvidenceCandidateBounds_Old96FixedPlacementIsDisjoint scope=CPU-retained-negative-control'

$llpCandidateCreate = @($llpCandidateTree.FindAll({ param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and $n.Left.Extent.Text -eq '$llpEvidenceCandidateWindow' -and $n.Right.Extent.Text.Contains('::CreateAuxiliaryWindow(') }, $true))
Assert-LlpCandidateContract ($llpCandidateCreate.Count -eq 1) 'The evidence candidate window creation is missing or ambiguous.'
$llpCandidateNativeCall = @($llpCandidateCreate[0].FindAll({ param($n) $n -is [Management.Automation.Language.InvokeMemberExpressionAst] -and $n.Member.Extent.Text -eq 'CreateAuxiliaryWindow' }, $true))
Assert-LlpCandidateContract ($llpCandidateNativeCall.Count -eq 1 -and $llpCandidateNativeCall[0].Arguments.Count -eq 5) 'The actual candidate must retain its nonactivating five-argument creation route.'
$llpCandidateHelper = @($llpCandidateTree.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq 'Get-LlpEvidenceCandidateBounds' }, $true))
$llpCandidatePlacement = @($llpCandidateTree.FindAll({ param($n) $n -is [Management.Automation.Language.AssignmentStatementAst] -and $n.Left.Extent.Text -eq '$llpEvidenceCandidateBounds' }, $true))
if ($llpCandidateHelper.Count -eq 1) { . ([scriptblock]::Create($llpCandidateHelper[0].Extent.Text)) }
$llpCandidateCases = @(
    @{ name = 'actual96'; edges = @(790, 404, 1770, 1124); expected = @(1160, 684, 240, 160) },
    @{ name = 'actual144'; edges = @(545, 224, 2015, 1304); expected = @(1160, 684, 240, 160) },
    @{ name = 'actual192'; edges = @(300, 44, 2260, 1484); expected = @(1160, 684, 240, 160) },
    @{ name = 'negative-monitor-origin'; edges = @(-1770, -700, -790, 20); expected = @(-1400, -420, 240, 160) },
    @{ name = 'small-positive'; edges = @(10, 20, 130, 100); expected = @(10, 20, 120, 80) },
    @{ name = 'one-pixel'; edges = @(-5, -7, -4, -6); expected = @(-5, -7, 1, 1) },
    @{ name = 'odd-dimensions'; edges = @(105, 207, 1086, 928); expected = @(475, 487, 240, 160) }
)
foreach ($llpCandidateCase in $llpCandidateCases) {
    $llpFixtureWindow = [pscustomobject]@{ left = $llpCandidateCase.edges[0]; top = $llpCandidateCase.edges[1]; right = $llpCandidateCase.edges[2]; bottom = $llpCandidateCase.edges[3] }
    $llpEvidenceBaseline = [pscustomobject]@{ windowRect = $llpFixtureWindow; monitorBounds = [pscustomobject]@{ left = 0; top = 0; right = 2560; bottom = 1600 } }
    if ($llpCandidatePlacement.Count -eq 1) { . ([scriptblock]::Create($llpCandidatePlacement[0].Extent.Text)) }
    # Evaluate the actual four geometry arguments, not a duplicate placement
    # formula and not the P/Invoke which would create a real window.
    $llpActualCandidateArguments = @($llpCandidateNativeCall[0].Arguments | ForEach-Object { & ([scriptblock]::Create($_.Extent.Text)) })
    $llpActualCandidateRect = [pscustomobject]@{ left = $llpActualCandidateArguments[0]; top = $llpActualCandidateArguments[1]; right = $llpActualCandidateArguments[0] + $llpActualCandidateArguments[2]; bottom = $llpActualCandidateArguments[1] + $llpActualCandidateArguments[3] }
    Assert-LlpCandidateContract (Test-LlpCandidateContained $llpActualCandidateRect $llpFixtureWindow) "The actual evidence candidate creation arguments escape the owned window: $($llpCandidateCase.name)."
    Assert-LlpCandidateContract (($llpActualCandidateArguments[0..3] -join ',') -eq ($llpCandidateCase.expected -join ',')) "The centered/clamped candidate differs from independent literals: $($llpCandidateCase.name)."
    Assert-LlpCandidateContract (-not $llpActualCandidateArguments[4]) 'The candidate must not activate itself.'
    if ($llpCandidateCase.name -eq 'actual96') { Assert-LlpCandidateContract (Test-LlpCandidateContained $llpActualCandidateRect $llpActual96Copy) 'The actual96 candidate misses its physical copy ROI.' }
}
Assert-LlpCandidateContract ($llpCandidateHelper.Count -eq 1 -and $llpCandidatePlacement.Count -eq 1 -and $llpCandidatePlacement[0].Right.Extent.Text -eq 'Get-LlpEvidenceCandidateBounds $llpEvidenceBaseline.windowRect') 'The real creation route must derive its geometry from the current committed window rectangle.'
Write-Output "PASS EvidenceCandidateBounds_ActualCreationContainedAndCentered cases=$($llpCandidateCases.Count) scope=CPU-actual-AST-arguments"

foreach ($llpInvalidCandidateEdges in @(@(0, 0, 0, 160), @(0, 0, 240, 0), @(10, 20, 9, 180), @(10, 20, 250, 19))) {
    $llpInvalidCandidateRect = [pscustomobject]@{ left = $llpInvalidCandidateEdges[0]; top = $llpInvalidCandidateEdges[1]; right = $llpInvalidCandidateEdges[2]; bottom = $llpInvalidCandidateEdges[3] }
    $llpInvalidCandidateRejected = $false
    try { Get-LlpEvidenceCandidateBounds $llpInvalidCandidateRect | Out-Null }
    catch { if ($_.Exception.Message -notlike '*positive window rectangle*') { throw }; $llpInvalidCandidateRejected = $true }
    Assert-LlpCandidateContract $llpInvalidCandidateRejected 'A zero or reversed window rectangle admitted a candidate.'
}
$llpCandidateHelperActions = @($llpCandidateHelper[0].FindAll({ param($n) $n -is [Management.Automation.Language.CommandAst] }, $true))
Assert-LlpCandidateContract ($llpCandidateHelperActions.Count -eq 0 -and -not $llpCandidateHelper[0].Extent.Text.Contains('LightLaunchpadSpotlightProbeNative')) 'The pure placement helper acquired a process, file, GUI, or IPC action.'
Write-Output 'PASS EvidenceCandidateBounds_InvalidWindowsRejected scope=CPU-pure-geometry'

$llpCandidateSource = Get-Content -Raw -LiteralPath $llpCandidateSourcePath
foreach ($llpUnchangedGate in @(
    '[string]$llpEvidenceCandidate.materialEvidenceCandidateDesktopHash -ne [string]$llpEvidenceBaseline.materialEvidenceBaselineDesktopHash',
    '[uint64]$llpEvidenceCandidate.materialEvidenceCandidateFrameIdentity -ne [uint64]$llpEvidenceBaseline.materialEvidenceBaselineFrameIdentity',
    'Assert-Equal ([uint64]$llpEvidenceBaseline.materialPresentedFrames) ([uint64]$llpEvidenceCandidate.materialPresentedFrames)',
    'Assert-Equal $llpCandidateForegroundBefore $llpCandidateForegroundAfter',
    'Assert-True $llpCandidateVisibleAfter',
    'Assert-Equal ([string]$llpEvidenceBaseline.materialEvidenceBaselineDesktopHash) ([string]$llpMaterialReady.materialEvidenceFreezeDesktopHash)',
    'Assert-Equal ([uint64]$llpEvidenceBaseline.materialEvidenceBaselineFrameIdentity) ([uint64]$llpMaterialReady.materialEvidenceFreezeFrameIdentity)',
    'Assert-Equal ([uint64]$llpEvidenceBaseline.materialEvidenceBaselineSceneGeneration) ([uint64]$llpMaterialReady.materialEvidenceFreezeSceneGeneration)',
    'Assert-Equal ([uint64]$llpEvidenceCandidate.materialPresentedFrames + 1) ([uint64]$llpMaterialReady.materialPresentedFrames)'
)) { Assert-LlpCandidateContract ($llpCandidateSource.Contains($llpUnchangedGate)) "An existing real-capture/presentation/foreground/freeze gate changed: $llpUnchangedGate" }
$llpCandidateTry = $llpCandidateCreate[0].Parent.Statements | Where-Object { $_ -is [Management.Automation.Language.TryStatementAst] -and $_.Body.Extent.Text.Contains('candidate-window-state.json') }
Assert-LlpCandidateContract (@($llpCandidateTry).Count -eq 1 -and $llpCandidateTry.Finally.Extent.Text.Contains('::DestroyWindow($llpEvidenceCandidateWindow)')) 'The temporary candidate lost unconditional destruction before freeze.'
Assert-LlpCandidateContract ($llpCandidateTry.Body.Extent.Text.Contains('::SetWindowPos($llpEvidenceCandidateWindow, [IntPtr]::new(-1), 0, 0, 0, 0, 0x0013)')) 'The real contained delta must be TOPMOST without move/resize/activation.'
Assert-LlpCandidateContract ($llpCandidateTry.Body.Extent.Text.Contains('candidateBounds = $llpEvidenceCandidateBounds')) 'The selected physical candidate rectangle is missing from evidence.'
Write-Output 'PASS EvidenceCandidateBounds_UnchangedActualCaptureAndCleanupGates scope=CPU-source-contract-not-GUI-evidence'
