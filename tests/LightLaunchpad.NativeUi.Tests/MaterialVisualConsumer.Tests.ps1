param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$llpTokens = $null; $llpErrors = $null
$llpVisualTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'MaterialRendererBehavior.Tests.ps1'), [ref]$llpTokens, [ref]$llpErrors)
if ($llpErrors.Count) { throw ($llpErrors | Out-String) }
foreach ($llpName in @('Assert-True', 'Assert-Equal', 'Assert-LlpVisualPixelAuthority')) {
    $llpFunction = $llpVisualTree.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $llpName }, $true) | Select-Object -First 1
    if ($null -eq $llpFunction) { throw "Actual Visual consumer has no $llpName aligned to separate synthetic legacy metadata." }
    . ([scriptblock]::Create($llpFunction.Extent.Text))
}
$llpSyntheticSource = 'synthetic-legacy-search-sampling-formula-not-pixel-optics'
$llpLimitation = 'Legacy formula or policy target only; not measured refraction, displacement, or optical acceptance.'
$llpRegions = @('search', 'focused-title', 'unfocused-title', 'focus-rim', 'auxiliary-text') | ForEach-Object {
    $llpIsFocus = $_ -eq 'focus-rim'
    [pscustomobject]@{ name = $_; kind = if ($llpIsFocus) { 'focus' } else { 'glyph' }; requiredContrast = if ($llpIsFocus) { 3.0 } else { 4.5 }; contrastMode = 'transparent-neighbor'; inkAuthority = 'actual-committed-scene-desktop-and-nonfuture-luminance-sample'; adjacency = 'all-actual-nearest-transparent-coverage-contour-samples'; pixels = [pscustomobject]@{ coreSampleCount = 8; pairedHaloSamples = 8; unpairedHaloSamples = 0; unpairedCoreAdjacencySamples = 0; unmatchedForegroundCorePixels = 0; minimumActualCoreHaloContrast = if ($llpIsFocus) { 4.0 } else { 6.0 } } }
}
$llpIcons = @('focused-icon', 'unfocused-icon') | ForEach-Object { [pscustomobject]@{ name = $_; kind = 'independent-fixture-icon'; pixels = [pscustomobject]@{ duplicatedComponentRatio = .01; focusedTileScaleDeltaPercent = .2 } } }
$llpDiagnostics = [pscustomobject]@{
    background = 'cpu-fixture'; executableSha256 = 'a' * 64; buildIdentity = 'development:cpu-fixture'; effectiveDpi = 144; pixelAcceptancePassed = $true
    legacyPixelAnalysis = [pscustomobject]@{ searchCenterTranslationDip = 999; maximumEdgeDisplacementDip = 999; edgeSampleVectors = @([pscustomobject]@{ displacementDip = 999 }); measurementSources = [pscustomobject]@{ search = $llpSyntheticSource } }
    pixelAnalysis = [pscustomobject]@{ duplicatedComponentRatio = .01; focusedTileScaleDeltaPercent = .2; textContrastMinimum = 6; focusBoundaryTargetMinimum = 4; measurementSources = [pscustomobject]@{ duplicateAndScale = 'actual-pixels-against-independent-production-fixture-RGBA'; contrast = 'all-actual-opaque-glyph-cores-and-style-matched-adjacency'; focusBoundary = 'all-actual-production-focus-rim-cores-and-style-matched-adjacency' } }
    contentAcceptance = [pscustomobject]@{ accepted = $true; report = [pscustomobject]@{ accepted = $true; executableSha256 = 'a' * 64; buildIdentity = 'development:cpu-fixture'; effectiveDpi = 144; measurements = @($llpRegions) + @($llpIcons) } }
}
$llpEntry = [pscustomobject]@{ background = 'cpu-fixture'; executableSha256 = 'a' * 64; legacySearchSamplingModel = [pscustomobject]@{ source = $llpSyntheticSource; limitation = $llpLimitation; searchCenterTranslationDip = 999; maximumEdgeDisplacementDip = 999; edgeSampleVectors = @([pscustomobject]@{ displacementDip = 999 }) } }
# Deliberately huge legacy displacement is valid only as isolated synthetic
# metadata. It must never raise or satisfy an actual optical acceptance gate.
Assert-LlpVisualPixelAuthority $llpDiagnostics $llpEntry 'cpu-fixture'
foreach ($llpMutation in @('capture-incomplete', 'capture-missing', 'capture-string', 'legacy-source', 'manifest-source', 'limitation', 'legacy-mismatch', 'synthetic-real-key', 'synthetic-real-source', 'actual-source', 'not-accepted', 'missing-region', 'wrong-kind', 'low-core', 'unpaired-halo', 'unpaired-core', 'wrong-rgb', 'glyph-low-contrast', 'focus-low-contrast', 'dpi', 'exe', 'build')) {
    $llpChanged = $llpDiagnostics | ConvertTo-Json -Depth 12 | ConvertFrom-Json
    $llpChangedEntry = $llpEntry | ConvertTo-Json -Depth 8 | ConvertFrom-Json
    $llpSearch = $llpChanged.contentAcceptance.report.measurements | Where-Object name -eq 'search'
    $llpRim = $llpChanged.contentAcceptance.report.measurements | Where-Object name -eq 'focus-rim'
    switch ($llpMutation) {
        'capture-incomplete' { $llpChanged.pixelAcceptancePassed = $false }
        'capture-missing' { $llpChanged.PSObject.Properties.Remove('pixelAcceptancePassed') }
        'capture-string' { $llpChanged.pixelAcceptancePassed = 'true' }
        'legacy-source' { $llpChanged.legacyPixelAnalysis.measurementSources.search = 'measured-refraction' }
        'manifest-source' { $llpChangedEntry.legacySearchSamplingModel.source = 'measured-refraction' }
        'limitation' { $llpChangedEntry.legacySearchSamplingModel.limitation = 'measured refraction' }
        'legacy-mismatch' { $llpChangedEntry.legacySearchSamplingModel.maximumEdgeDisplacementDip = 1.5 }
        'synthetic-real-key' { $llpChanged.pixelAnalysis | Add-Member -NotePropertyName maximumEdgeDisplacementDip -NotePropertyValue 1.5 }
        'synthetic-real-source' { $llpChanged.pixelAnalysis.measurementSources | Add-Member -NotePropertyName search -NotePropertyValue $llpSyntheticSource }
        'actual-source' { $llpChanged.pixelAnalysis.measurementSources.contrast = 'legacy-caption-rectangle-percentiles-not-glyph-proof' }
        'not-accepted' { $llpChanged.contentAcceptance.report.accepted = $false }
        'missing-region' { $llpChanged.contentAcceptance.report.measurements = @($llpChanged.contentAcceptance.report.measurements | Where-Object name -ne 'auxiliary-text') }
        'wrong-kind' { $llpSearch.kind = 'focus' }
        'low-core' { $llpSearch.pixels.coreSampleCount = 7 }
        'unpaired-halo' { $llpSearch.pixels.unpairedHaloSamples = 1 }
        'unpaired-core' { $llpSearch.pixels.unpairedCoreAdjacencySamples = 1 }
        'wrong-rgb' { $llpSearch.pixels.unmatchedForegroundCorePixels = 1 }
        'glyph-low-contrast' { $llpSearch.pixels.minimumActualCoreHaloContrast = 4.49 }
        'focus-low-contrast' { $llpRim.pixels.minimumActualCoreHaloContrast = 2.99 }
        'dpi' { $llpChanged.contentAcceptance.report.effectiveDpi = 96 }
        'exe' { $llpChanged.contentAcceptance.report.executableSha256 = 'b' * 64 }
        'build' { $llpChanged.contentAcceptance.report.buildIdentity = 'development:other-fixture' }
    }
    $llpRejected = $false
    try { Assert-LlpVisualPixelAuthority $llpChanged $llpChangedEntry 'cpu-fixture' } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw "Visual consumer accepted $llpMutation authority mutation." }
}
Write-Output 'PASS MaterialVisualConsumer_IsolatedLegacyAndActualContent_CPUOnly'
