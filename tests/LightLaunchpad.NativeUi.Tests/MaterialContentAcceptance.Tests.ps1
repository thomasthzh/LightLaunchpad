param()
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
Add-Type -AssemblyName System.Drawing
$llpAnalysisPath = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\tools\measure-material-content.ps1'))
$llpTokens = $null
$llpParseErrors = $null
$llpTree = [Management.Automation.Language.Parser]::ParseFile($llpAnalysisPath, [ref]$llpTokens, [ref]$llpParseErrors)
if ($llpParseErrors.Count) { throw ($llpParseErrors | Out-String) }
$llpNativeAnalysis = $llpTree.FindAll({ param($llpNode) $llpNode -is [Management.Automation.Language.StringConstantExpressionAst] -and $llpNode.Value.Contains('public static class LlpMaterialContentPixels') }, $true) | Select-Object -First 1
if ($null -eq $llpNativeAnalysis) { throw 'Missing actual composed-pixel analysis implementation.' }
Add-Type -TypeDefinition $llpNativeAnalysis.Value -ReferencedAssemblies System.Drawing
$llpSourceGuard = $llpTree.FindAll({ param($llpNode) $llpNode -is [Management.Automation.Language.FunctionDefinitionAst] -and $llpNode.Name -eq 'Assert-LlpContentSources' }, $true) | Select-Object -First 1
if ($null -eq $llpSourceGuard) { throw 'Missing actual compiled-source provenance guard.' }
. ([scriptblock]::Create($llpSourceGuard.Extent.Text))
foreach ($llpHelperName in @('Get-LlpContentStyle', 'Assert-LlpContentStyle', 'Assert-LlpContentFocus', 'Assert-LlpAuxiliaryPresentation', 'Assert-LlpContentPresentation', 'Get-LlpContentRegionInk', 'Get-LlpContentGeometry')) {
    $llpHelper = $llpTree.FindAll({ param($llpNode) $llpNode -is [Management.Automation.Language.FunctionDefinitionAst] -and $llpNode.Name -eq $llpHelperName }, $true) | Select-Object -First 1
    if ($null -eq $llpHelper) { throw "Missing actual shared-style acceptance helper $llpHelperName." }
    . ([scriptblock]::Create($llpHelper.Extent.Text))
}
$llpInkCapture = [pscustomobject]@{ solidSurface = $false; focus = 'results'; evidenceFocusTarget = 'results'; resultKeyboardFocused = $true; focusedTile = [pscustomobject]@{ left = 100; top = 100; right = 300; bottom = 300 }; scene = [pscustomobject]@{ gapPx = 20 } }
$llpInkCapture | Add-Member -NotePropertyMembers @{ sceneGeneration = 7; presentedSceneGeneration = 7; freezeFrameIdentity = 11; presentedDesktopFrameIdentity = 11; contentPalette = [pscustomobject]@{ text = [pscustomobject]@{ red = 255; green = 255; blue = 255 } } }
$llpBlackInk = [pscustomobject]@{ foreground = [pscustomobject]@{ red = 0; green = 0; blue = 0 }; haloEnabled = $false }
$llpInkEvidence = [pscustomobject]@{ valid = $true; revision = 3; sceneGeneration = 7; desktopFrameIdentity = 11; luminanceFrameIdentity = 9; luminanceValid = $true; search = $llpBlackInk; focusRim = $llpBlackInk; captions = @([pscustomobject]@{ bounds = [pscustomobject]@{ left = 100; top = 100; right = 300; bottom = 300 }; ink = $llpBlackInk }, [pscustomobject]@{ bounds = [pscustomobject]@{ left = 320; top = 100; right = 520; bottom = 300 }; ink = $llpBlackInk }) }
$llpInkCapture | Add-Member -NotePropertyName contentPresentation -NotePropertyValue $llpInkEvidence
$llpAuxBounds = [pscustomobject]@{ left = 700; top = 500; right = 748; bottom = 540 }
$llpInkCapture.scene | Add-Member -NotePropertyName auxiliary -NotePropertyValue $llpAuxBounds
$llpInkCapture | Add-Member -NotePropertyName auxiliaryPresentation -NotePropertyValue ([pscustomobject]@{ source = 'committed-backend-auxiliary-not-pixel-proof'; rendered = $true; sceneGeneration = 7; bounds = $llpAuxBounds; text = '...'; focused = $false })
$llpInkEvidence | Add-Member -NotePropertyMembers @{ auxiliaryText = $llpBlackInk; auxiliaryRim = $llpBlackInk; auxiliaryBounds = $llpAuxBounds; auxiliaryLabel = '...'; auxiliaryFocused = $false }
$llpMissingAux = $llpInkCapture | ConvertTo-Json -Depth 10 | ConvertFrom-Json
$llpMissingAux.contentPresentation.PSObject.Properties.Remove('auxiliaryText')
$llpRejected = $false
try { Assert-LlpContentPresentation $llpMissingAux } catch { $llpRejected = $true }
if (-not $llpRejected) { throw 'Actual committed glass ink accepted missing auxiliary text authority.' }
Assert-LlpContentPresentation $llpInkCapture $llpInkEvidence
$llpCommittedInk = Get-LlpContentRegionInk $llpInkCapture
if ($llpCommittedInk.search.foreground.red -ne 0 -or $llpCommittedInk.search.contrastMode -ne 'transparent-neighbor') { throw 'Submitted white policy replaced actual committed black no-halo ink.' }
if ($llpCommittedInk.Count -ne 5 -or -not $llpCommittedInk.Contains('auxiliary-text') -or $llpCommittedInk.Contains('auxiliary-focus-rim')) { throw 'Unfocused auxiliary does not own exactly a fifth glyph region.' }
$llpAuxFocusCapture = $llpInkCapture | ConvertTo-Json -Depth 10 | ConvertFrom-Json
$llpAuxFocusCapture.focus = 'auxiliary'; $llpAuxFocusCapture.evidenceFocusTarget = 'auxiliary'; $llpAuxFocusCapture.resultKeyboardFocused = $false
$llpAuxFocusCapture.auxiliaryPresentation.focused = $true; $llpAuxFocusCapture.contentPresentation.auxiliaryFocused = $true
$llpAuxFocusInk = Get-LlpContentRegionInk $llpAuxFocusCapture
if ($llpAuxFocusInk.Count -ne 5 -or $llpAuxFocusInk.Contains('focus-rim') -or $llpAuxFocusInk.Contains('focused-title') -or -not $llpAuxFocusInk.Contains('first-title') -or -not $llpAuxFocusInk.Contains('second-title') -or -not $llpAuxFocusInk.Contains('auxiliary-focus-rim')) { throw 'Actual auxiliary focus fabricated result focus or omitted one of its five required regions.' }
foreach ($llpFocusMutation in @('simultaneous-focus', 'missing-aux-focus', 'wrong-requested-focus', 'wrong-result-focus', 'missing-actual-focus', 'solid-auxiliary')) {
    $llpChangedFocus = $llpAuxFocusCapture | ConvertTo-Json -Depth 10 | ConvertFrom-Json
    if ($llpFocusMutation -eq 'simultaneous-focus') { $llpChangedFocus.focus = 'results'; $llpChangedFocus.evidenceFocusTarget = 'results'; $llpChangedFocus.resultKeyboardFocused = $true }
    if ($llpFocusMutation -eq 'missing-aux-focus') { $llpChangedFocus.auxiliaryPresentation.focused = $false }
    if ($llpFocusMutation -eq 'wrong-requested-focus') { $llpChangedFocus.evidenceFocusTarget = 'results' }
    if ($llpFocusMutation -eq 'wrong-result-focus') { $llpChangedFocus.resultKeyboardFocused = $true }
    if ($llpFocusMutation -eq 'missing-actual-focus') { $llpChangedFocus.PSObject.Properties.Remove('focus') }
    if ($llpFocusMutation -eq 'solid-auxiliary') { $llpChangedFocus.solidSurface = $true }
    $llpRejected = $false
    try { Assert-LlpContentFocus $llpChangedFocus } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw "Content accepted $llpFocusMutation host focus authority." }
}
foreach ($llpInkMutation in @('missing', 'invalid', 'revision', 'stale-scene', 'stale-frame', 'future-grid', 'unbound-no-halo', 'missing-channel', 'moved-caption', 'missing-export', 'changed-export-selection', 'missing-auxiliary', 'missing-auxiliary-rim', 'changed-auxiliary-label', 'changed-auxiliary-focus', 'moved-auxiliary', 'stale-auxiliary-scene', 'unrendered-auxiliary', 'changed-export-auxiliary')) {
    $llpChangedCapture = $llpInkCapture | ConvertTo-Json -Depth 10 | ConvertFrom-Json
    $llpExportedInk = $llpInkEvidence | ConvertTo-Json -Depth 10 | ConvertFrom-Json
    if ($llpInkMutation -eq 'missing') { $llpChangedCapture.contentPresentation = $null }
    if ($llpInkMutation -eq 'invalid') { $llpChangedCapture.contentPresentation.valid = $false }
    if ($llpInkMutation -eq 'revision') { $llpChangedCapture.contentPresentation.revision = 0 }
    if ($llpInkMutation -eq 'stale-scene') { $llpChangedCapture.contentPresentation.sceneGeneration = 6 }
    if ($llpInkMutation -eq 'stale-frame') { $llpChangedCapture.contentPresentation.desktopFrameIdentity = 10 }
    if ($llpInkMutation -eq 'future-grid') { $llpChangedCapture.contentPresentation.luminanceFrameIdentity = 12 }
    if ($llpInkMutation -eq 'unbound-no-halo') { $llpChangedCapture.contentPresentation.luminanceValid = $false }
    if ($llpInkMutation -eq 'missing-channel') { $llpChangedCapture.contentPresentation.search.foreground.PSObject.Properties.Remove('blue') }
    if ($llpInkMutation -eq 'moved-caption') { $llpChangedCapture.contentPresentation.captions[1].bounds.left += 1 }
    if ($llpInkMutation -eq 'missing-export') { $llpExportedInk = $null }
    if ($llpInkMutation -eq 'changed-export-selection') { $llpExportedInk.search.haloEnabled = $true }
    if ($llpInkMutation -eq 'missing-auxiliary') { $llpChangedCapture.PSObject.Properties.Remove('auxiliaryPresentation') }
    if ($llpInkMutation -eq 'missing-auxiliary-rim') { $llpChangedCapture.contentPresentation.PSObject.Properties.Remove('auxiliaryRim') }
    if ($llpInkMutation -eq 'changed-auxiliary-label') { $llpChangedCapture.contentPresentation.auxiliaryLabel = 'x' }
    if ($llpInkMutation -eq 'changed-auxiliary-focus') { $llpChangedCapture.contentPresentation.auxiliaryFocused = $true }
    if ($llpInkMutation -eq 'moved-auxiliary') { $llpChangedCapture.contentPresentation.auxiliaryBounds.left += 1 }
    if ($llpInkMutation -eq 'stale-auxiliary-scene') { $llpChangedCapture.auxiliaryPresentation.sceneGeneration = 6 }
    if ($llpInkMutation -eq 'unrendered-auxiliary') { $llpChangedCapture.auxiliaryPresentation.rendered = $false }
    if ($llpInkMutation -eq 'changed-export-auxiliary') { $llpExportedInk.auxiliaryText.haloEnabled = $true }
    $llpRejected = $false
    try { Assert-LlpContentPresentation $llpChangedCapture $llpExportedInk } catch { $llpRejected = $true }
    if (-not $llpRejected) { throw "Actual committed ink guard accepted $llpInkMutation style authority." }
}
$llpConservativeCapture = $llpInkCapture | ConvertTo-Json -Depth 10 | ConvertFrom-Json
$llpConservativeCapture.contentPresentation.luminanceValid = $false
$llpConservativeCapture.contentPresentation.luminanceFrameIdentity = 0
foreach ($llpConservativeInk in @($llpConservativeCapture.contentPresentation.search, $llpConservativeCapture.contentPresentation.focusRim, $llpConservativeCapture.contentPresentation.captions[0].ink, $llpConservativeCapture.contentPresentation.captions[1].ink, $llpConservativeCapture.contentPresentation.auxiliaryText, $llpConservativeCapture.contentPresentation.auxiliaryRim)) { $llpConservativeInk.haloEnabled = $true }
Assert-LlpContentPresentation $llpConservativeCapture $llpConservativeCapture.contentPresentation
foreach ($llpDpi in @(96, 144, 192)) {
    # Independent expected physical alignment, not a call to the native resolver.
    $llpIndex = [array]::IndexOf(@(96, 144, 192), $llpDpi)
    $llpRaster = [pscustomobject]@{ iconSizePx = 56 * $llpDpi / 96; textHaloRadiusDip = .875; textHaloRadiusPx = .875 * $llpDpi / 96; focusRimWidthDip = 1.5; focusHaloWidthDip = 3.0; focusRimWidthPx = @(2, 2, 3)[$llpIndex]; focusHaloWidthPx = @(4, 4, 6)[$llpIndex]; focusRasterOffsetPx = @(0, 0, .5)[$llpIndex] }
    $llpStyleCapture = [pscustomobject]@{ effectiveDpi = $llpDpi; focus = 'results'; evidenceFocusTarget = 'results'; resultKeyboardFocused = $true; solidSurface = $false; contentRaster = $llpRaster; focusedTile = [pscustomobject]@{ left = 100; top = 100; right = 300; bottom = 300 }; scene = [pscustomobject]@{ contentClip = [pscustomobject]@{ left = 0; top = 0; right = 800; bottom = 600 }; searchText = [pscustomobject]@{ left = 30; top = 30; right = 700; bottom = 70 }; gapPx = 20; tileFontPx = 18 } }
    $llpCompiledStyle = $llpRaster | ConvertTo-Json | ConvertFrom-Json
    $llpCompiledStyle | Add-Member -NotePropertyName effectiveDpi -NotePropertyValue $llpDpi
    $llpStyleCapture | Add-Member -NotePropertyMembers @{ sceneGeneration = 7; presentedSceneGeneration = 7; viewport = [pscustomobject]@{ left = 0; top = 0; right = 800; bottom = 600 }; auxiliaryPresentation = ($llpInkCapture.auxiliaryPresentation | ConvertTo-Json -Depth 4 | ConvertFrom-Json) }
    $llpStyleCapture.scene | Add-Member -NotePropertyName auxiliary -NotePropertyValue $llpAuxBounds
    Assert-LlpContentStyle $llpStyleCapture $llpCompiledStyle
    $llpGeometry = Get-LlpContentGeometry $llpStyleCapture
    $llpExpectedFocus = @(@(98, 302), @(98, 302), @(97, 304))[$llpIndex]
    if ($llpGeometry.regions['focus-rim'].left -ne $llpExpectedFocus[0] -or $llpGeometry.regions['focus-rim'].right -ne $llpExpectedFocus[1] -or $llpGeometry.style.textHaloRadiusPixels -ne .875 * $llpDpi / 96 -or $llpGeometry.style.focusAdjacencyRadiusPixels -ne (@(4, 4, 6)[$llpIndex] - @(2, 2, 3)[$llpIndex]) / 2.0) { throw 'Shared-style geometry did not preserve actual physical width and half-pixel alignment.' }
    if ($llpGeometry.regions.Count -ne 5 -or $llpGeometry.regions['auxiliary-text'].left -ne 700 - [Math]::Ceiling(.875 * $llpDpi / 96)) { throw 'Actual auxiliary glyph geometry did not include its full rendered halo extent.' }
    $llpStyleCapture.focus = 'auxiliary'; $llpStyleCapture.evidenceFocusTarget = 'auxiliary'; $llpStyleCapture.resultKeyboardFocused = $false; $llpStyleCapture.auxiliaryPresentation.focused = $true
    $llpFocusedAuxGeometry = Get-LlpContentGeometry $llpStyleCapture
    if ($llpFocusedAuxGeometry.regions.Count -ne 5 -or $llpFocusedAuxGeometry.regions.Contains('focus-rim') -or $llpFocusedAuxGeometry.regions['auxiliary-focus-rim'].left -ne $llpExpectedFocus[0] + 600 -or $llpFocusedAuxGeometry.regions['auxiliary-focus-rim'].right -ne @(750, 750, 752)[$llpIndex] -or -not $llpFocusedAuxGeometry.icons.Contains('first-icon') -or -not $llpFocusedAuxGeometry.icons.Contains('second-icon')) { throw 'Actual auxiliary focus did not replace the inactive result rim using shared physical stroke alignment.' }
    $llpStyleCapture.focus = 'results'; $llpStyleCapture.evidenceFocusTarget = 'results'; $llpStyleCapture.resultKeyboardFocused = $true; $llpStyleCapture.auxiliaryPresentation.focused = $false
    foreach ($llpStyleMutation in @('missing', 'stale-dip', 'stale-width', 'stale-offset', 'stale-dpi', 'not-finite')) {
        $llpChangedStyle = $llpCompiledStyle | ConvertTo-Json | ConvertFrom-Json
        if ($llpStyleMutation -eq 'missing') { $llpChangedStyle.PSObject.Properties.Remove('textHaloRadiusPx') }
        if ($llpStyleMutation -eq 'stale-dip') { $llpChangedStyle.textHaloRadiusDip = 1.5 }
        if ($llpStyleMutation -eq 'stale-width') { $llpChangedStyle.focusRimWidthPx += 1 }
        if ($llpStyleMutation -eq 'stale-offset') { $llpChangedStyle.focusRasterOffsetPx += .5 }
        if ($llpStyleMutation -eq 'stale-dpi') { $llpChangedStyle.effectiveDpi += 1 }
        if ($llpStyleMutation -eq 'not-finite') { $llpChangedStyle.textHaloRadiusDip = [double]::NaN }
        $llpRejected = $false
        try { Assert-LlpContentStyle $llpStyleCapture $llpChangedStyle } catch { $llpRejected = $true }
        if (-not $llpRejected) { throw "Compiled style guard accepted $llpStyleMutation metadata." }
    }
    $llpStyleCapture.solidSurface = $true; $llpRaster.textHaloRadiusPx = 0; $llpCompiledStyle.textHaloRadiusPx = 0
    $llpStyleCapture.auxiliaryPresentation.source = 'submitted-host-state-not-pixel-proof'
    Assert-LlpContentStyle $llpStyleCapture $llpCompiledStyle
    $llpSolidGeometry = Get-LlpContentGeometry $llpStyleCapture
    if ($llpSolidGeometry.style.textHaloRadiusPixels -ne 0 -or $llpSolidGeometry.style.focusHaloRadiusPixels -ne 0 -or $llpSolidGeometry.style.textAdjacencyRadiusPixels -le 0) { throw 'Solid style borrowed glass halo coverage or lost its independent adjacency geometry.' }
    if ($llpSolidGeometry.regions.Count -ne 4) { throw 'Solid mode fabricated material-renderer auxiliary coverage for actual host painting.' }
}
$llpSyntheticSources = @('MaterialRenderer.cpp', 'MaterialRenderer.h', 'GlassOptics.hlsl', 'GlassOpticsShader.h', 'GlassOptics.cpp', 'GlassOptics.h', 'BackdropCaptureRegion.h', 'PhysicalCaptureRegion.h', 'BlurPlan.h') | ForEach-Object { [pscustomobject]@{ path = 'src/LightLaunchpad.NativeUi/' + $_; sha256 = 'a' * 64 } }
$llpCaptureIdentity = [pscustomobject]@{ executableSha256 = 'b' * 64; buildIdentity = 'development:bitmap-test-only' }
$llpGoldIdentity = [pscustomobject]@{ schemaVersion = 1; executableSha256 = 'b' * 64; buildIdentity = 'development:bitmap-test-only'; sources = $llpSyntheticSources }
Assert-LlpContentSources $llpGoldIdentity ([pscustomobject]@{ productionSources = $llpSyntheticSources }) $llpCaptureIdentity
foreach ($llpSourceMutation in @('missing', 'duplicate', 'stale', 'malformed')) {
    $llpChangedSources = @($llpSyntheticSources | ForEach-Object { [pscustomobject]@{ path = $_.path; sha256 = $_.sha256 } })
    if ($llpSourceMutation -eq 'missing') { $llpChangedSources = @($llpChangedSources | Select-Object -Skip 1) }
    if ($llpSourceMutation -eq 'duplicate') { $llpChangedSources[1].path = $llpChangedSources[0].path }
    if ($llpSourceMutation -eq 'stale') { $llpChangedSources[0].sha256 = 'c' * 64 }
    if ($llpSourceMutation -eq 'malformed') { $llpChangedSources[0].sha256 = '' }
    $llpRejected = $false
    try { Assert-LlpContentSources $llpGoldIdentity ([pscustomobject]@{ productionSources = $llpChangedSources }) $llpCaptureIdentity }
    catch { $llpRejected = $true }
    if (-not $llpRejected) { throw "Actual provenance guard accepted $llpSourceMutation compiled-source identity." }
}
function Test-LlpGlyphAcceptance($Pixels, [double]$Minimum) {
    return $Pixels['coreSampleCount'] -ge 8 -and $Pixels['pairedHaloSamples'] -ge 8 -and $Pixels['unpairedHaloSamples'] -eq 0 -and $Pixels['unpairedCoreAdjacencySamples'] -eq 0 -and $Pixels['unmatchedForegroundCorePixels'] -eq 0 -and $Pixels['minimumActualCoreHaloContrast'] -ge $Minimum
}
function Assert-LlpWorstContrastDiagnostic($Pixels) {
    function Get-LlpDiagnosticLuminance([double]$Red, [double]$Green, [double]$Blue) {
        $llpRgb = @($Red, $Green, $Blue) | ForEach-Object { $llpS = $_ / 255.0; if ($llpS -le .04045) { $llpS / 12.92 } else { [Math]::Pow(($llpS + .055) / 1.055, 2.4) } }
        return $llpRgb[0] * .2126 + $llpRgb[1] * .7152 + $llpRgb[2] * .0722
    }
    $llpCore = Get-LlpDiagnosticLuminance $Pixels['worstCoreRed'] $Pixels['worstCoreGreen'] $Pixels['worstCoreBlue']
    $llpNeighbor = Get-LlpDiagnosticLuminance $Pixels['worstNeighborRed'] $Pixels['worstNeighborGreen'] $Pixels['worstNeighborBlue']
    $llpRatio = ([Math]::Max($llpCore, $llpNeighbor) + .05) / ([Math]::Min($llpCore, $llpNeighbor) + .05)
    if ($Pixels['worstCoreX'] -lt 0 -or $Pixels['worstCoreY'] -lt 0 -or $Pixels['worstNeighborX'] -lt 0 -or $Pixels['worstNeighborY'] -lt 0 -or [Math]::Abs($llpRatio - $Pixels['minimumActualCoreHaloContrast']) -gt .000001) { throw 'Worst-pair diagnostic coordinates/RGB do not reproduce the actual measured minimum.' }
}
function Test-LlpIndependentIconAcceptance($Pixels) {
    return $Pixels['observedBluePixels'] -gt 0 -and $Pixels['opaqueTemplateMismatchRatio'] -le .05 -and $Pixels['duplicatedComponentRatio'] -le .05 -and $Pixels['focusedTileScaleDeltaPercent'] -le .5
}
function Get-LlpNoHaloAdjacency([string]$Mutation) {
    $llpActual = [Drawing.Bitmap]::new(64, 40); $llpCoverage = [Drawing.Bitmap]::new(64, 40)
    try {
        $llpWhite = $Mutation -in @('readable-white-on-dark', 'original-white-on-bright')
        $llpForeground = if ($llpWhite) { [Drawing.Color]::White } else { [Drawing.Color]::Black }
        for ($llpY = 0; $llpY -lt 40; ++$llpY) { for ($llpX = 0; $llpX -lt 64; ++$llpX) {
            $llpBackground = if ($Mutation -eq 'readable-white-on-dark') { [Drawing.Color]::FromArgb(21 + $llpX % 5, 29 + $llpY % 5, 41) } else { [Drawing.Color]::FromArgb(234 - $llpX % 5, 240 - $llpY % 5, 248) }
            $llpActual.SetPixel($llpX, $llpY, $llpBackground)
        } }
        $llpCore = [Collections.Generic.HashSet[int]]::new()
        for ($llpY = 10; $llpY -lt 28; ++$llpY) { for ($llpX = 20; $llpX -lt 23; ++$llpX) { [void]$llpCore.Add($llpY * 64 + $llpX) } }
        foreach ($llpY in @(10, 11, 17, 18)) { for ($llpX = 23; $llpX -lt 33; ++$llpX) { [void]$llpCore.Add($llpY * 64 + $llpX) } }
        foreach ($llpPoint in $llpCore) { $llpX = $llpPoint % 64; $llpY = [int][Math]::Floor($llpPoint / 64.0); $llpCoverage.SetPixel($llpX, $llpY, [Drawing.Color]::White); $llpActual.SetPixel($llpX, $llpY, $llpForeground) }
        if ($Mutation -eq 'single-weak-neighbor') { $llpActual.SetPixel(19, 10, [Drawing.Color]::FromArgb(20, 20, 20)) }
        if ($Mutation -eq 'missing-core') { $llpActual.SetPixel(20, 10, [Drawing.Color]::FromArgb(234, 240, 248)) }
        if ($Mutation -eq 'orphan-core') { for ($llpY = 8; $llpY -lt 32; ++$llpY) { for ($llpX = 40; $llpX -lt 60; ++$llpX) { $llpCoverage.SetPixel($llpX, $llpY, [Drawing.Color]::White); $llpActual.SetPixel($llpX, $llpY, $llpForeground) } } }
        $llpRgb = if ($llpWhite) { 255 } else { 0 }
        return [LlpMaterialContentPixels]::Region($llpActual, $llpCoverage, 0, 0, 64, 40, $llpRgb, $llpRgb, $llpRgb, .875, 'transparent-neighbor')
    } finally { $llpActual.Dispose(); $llpCoverage.Dispose() }
}
foreach ($llpMutation in @('readable-black-on-bright', 'readable-white-on-dark', 'original-white-on-bright', 'single-weak-neighbor', 'missing-core', 'orphan-core')) {
    $llpPixels = Get-LlpNoHaloAdjacency $llpMutation
    Assert-LlpWorstContrastDiagnostic $llpPixels
    if ($llpMutation -eq 'single-weak-neighbor' -and ($llpPixels['worstNeighborX'] -ne 19 -or $llpPixels['worstNeighborY'] -ne 10 -or $llpPixels['worstNeighborRed'] -ne 20)) { throw 'Worst transparent-neighbor diagnostic did not identify the independently painted weak sample.' }
    foreach ($llpMinimum in @(4.5, 3.0)) { if ((Test-LlpGlyphAcceptance $llpPixels $llpMinimum) -ne $llpMutation.StartsWith('readable-')) { throw "Actual no-halo contrast mode failed $llpMutation threshold=$llpMinimum." } }
    Write-Output "METRIC MaterialContent noHaloMutation=$llpMutation measurements=$($llpPixels | ConvertTo-Json -Compress)"
}
function Get-LlpSyntheticGlyph([string]$Mutation, [bool]$SolidSurface = $false, [bool]$WhiteHalo = $false) {
    $llpActual = [Drawing.Bitmap]::new(64, 40)
    $llpCoverage = [Drawing.Bitmap]::new(64, 40)
    try {
        for ($llpY = 0; $llpY -lt 40; ++$llpY) { for ($llpX = 0; $llpX -lt 64; ++$llpX) { $llpActual.SetPixel($llpX, $llpY, $(if ($WhiteHalo) { [Drawing.Color]::FromArgb(20 + $llpX % 5, 24 + $llpY % 5, 31) } else { [Drawing.Color]::FromArgb(170 + $llpX, 180 + $llpY, 235) })) } }
        # Independently painted thin F-shaped core and adjacent one-pixel halo.
        $llpCore = [Collections.Generic.HashSet[int]]::new()
        for ($llpY = 10; $llpY -lt 28; ++$llpY) { for ($llpX = 20; $llpX -lt 23; ++$llpX) { [void]$llpCore.Add($llpY * 64 + $llpX) } }
        foreach ($llpY in @(10, 11, 17, 18)) { for ($llpX = 23; $llpX -lt 33; ++$llpX) { [void]$llpCore.Add($llpY * 64 + $llpX) } }
        foreach ($llpPoint in $llpCore) { for ($llpDy = -1; $llpDy -le 1; ++$llpDy) { for ($llpDx = -1; $llpDx -le 1; ++$llpDx) {
            $llpX = $llpPoint % 64 + $llpDx; $llpY = [int][Math]::Floor($llpPoint / 64.0) + $llpDy
            if (-not $llpCore.Contains($llpY * 64 + $llpX)) {
                if (-not $SolidSurface) {
                    $llpTranslucentHalo = $Mutation.StartsWith('translucent-')
                    $llpCoverage.SetPixel($llpX, $llpY, $(if ($llpTranslucentHalo) { [Drawing.Color]::FromArgb(192, 0, 0, 0) } else { [Drawing.Color]::Black }))
                    if ($Mutation -ne 'missing-halo') { $llpActual.SetPixel($llpX, $llpY, $(if ($WhiteHalo -and $llpTranslucentHalo) { [Drawing.Color]::FromArgb(192, 192, 192) } elseif ($WhiteHalo) { [Drawing.Color]::White } elseif ($llpTranslucentHalo) { [Drawing.Color]::FromArgb(63, 63, 63) } else { [Drawing.Color]::Black })) }
                }
            }
        } } }
        foreach ($llpPoint in $llpCore) {
            $llpX = $llpPoint % 64; $llpY = [int][Math]::Floor($llpPoint / 64.0)
            $llpCoverage.SetPixel($llpX, $llpY, [Drawing.Color]::White)
            $llpActual.SetPixel($llpX, $llpY, $(if ($WhiteHalo -or ($SolidSurface -and $Mutation -ne 'solid-low-contrast')) { [Drawing.Color]::Black } else { [Drawing.Color]::White }))
        }
        if ($Mutation -eq 'wrong-core') { $llpActual.SetPixel(20, 10, $(if ($WhiteHalo) { [Drawing.Color]::FromArgb(10, 10, 10) } else { [Drawing.Color]::FromArgb(245, 245, 245) })) }
        if ($Mutation -in @('single-weak-halo', 'translucent-weak-halo')) { $llpActual.SetPixel(19, 10, $(if ($WhiteHalo) { [Drawing.Color]::FromArgb(20, 20, 20) } else { [Drawing.Color]::FromArgb(235, 235, 235) })) }
        if ($Mutation -eq 'unpaired-halo') { $llpCoverage.SetPixel(2, 2, [Drawing.Color]::Black); $llpActual.SetPixel(2, 2, [Drawing.Color]::Black) }
        if ($Mutation -in @('partial-missing-halo', 'translucent-partial-missing-halo')) {
            for ($llpY = 10; $llpY -lt 28; ++$llpY) { for ($llpX = 47; $llpX -lt 50; ++$llpX) { $llpCoverage.SetPixel($llpX, $llpY, [Drawing.Color]::White); $llpActual.SetPixel($llpX, $llpY, $(if ($WhiteHalo) { [Drawing.Color]::Black } else { [Drawing.Color]::White })) } }
        }
        $llpForeground = if ($WhiteHalo -or ($SolidSurface -and $Mutation -ne 'solid-low-contrast')) { 0 } else { 255 }
        return [LlpMaterialContentPixels]::Region($llpActual, $llpCoverage, 0, 0, 64, 40, $llpForeground, $llpForeground, $llpForeground, 1.5, $(if ($SolidSurface) { 'transparent-neighbor' } else { 'halo' }))
    } finally { $llpCoverage.Dispose(); $llpActual.Dispose() }
}
$llpOrphanHalo = Get-LlpSyntheticGlyph 'unpaired-halo'
if ($llpOrphanHalo['haloSampleCount'] -ne $llpOrphanHalo['pairedHaloSamples'] + $llpOrphanHalo['unpairedHaloSamples']) { throw 'Opaque halo coverage was silently skipped rather than exhaustively paired or recorded as unpaired.' }
$llpCorrectGlyph = Get-LlpSyntheticGlyph 'same'
if (-not (Test-LlpGlyphAcceptance $llpCorrectGlyph 4.5)) { throw "Independently painted real glyph+halo bitmap failed: $($llpCorrectGlyph | ConvertTo-Json -Compress)." }
$llpTranslucentGlyph = Get-LlpSyntheticGlyph 'translucent-halo'
if (-not (Test-LlpGlyphAcceptance $llpTranslucentGlyph 4.5) -or $llpTranslucentGlyph['haloSampleCount'] -ne $llpCorrectGlyph['haloSampleCount']) { throw 'Actual high-coverage antialiased black halo with a readable gray composite was skipped.' }
foreach ($llpMutation in @('wrong-core', 'missing-halo', 'single-weak-halo', 'unpaired-halo', 'partial-missing-halo', 'translucent-weak-halo', 'translucent-partial-missing-halo')) {
    $llpPixels = Get-LlpSyntheticGlyph $llpMutation
    Assert-LlpWorstContrastDiagnostic $llpPixels
    if ($llpMutation -eq 'single-weak-halo' -and ($llpPixels['worstNeighborX'] -ne 19 -or $llpPixels['worstNeighborY'] -ne 10 -or $llpPixels['worstNeighborRed'] -ne 235)) { throw 'Worst halo diagnostic did not identify the independently painted weak sample.' }
    if (Test-LlpGlyphAcceptance $llpPixels 4.5) { throw "Actual $llpMutation glyph bitmap escaped complete core/halo acceptance." }
    if ($llpMutation -eq 'unpaired-halo' -and $llpPixels['unpairedHaloSamples'] -ne 1) { throw 'Unpaired opaque halo coverage was silently skipped rather than recorded.' }
    if ($llpMutation -in @('partial-missing-halo', 'translucent-partial-missing-halo') -and ($llpPixels['unpairedCoreAdjacencySamples'] -ne 54 -or $llpPixels['unmatchedForegroundCorePixels'] -ne 0)) { throw 'A second unprotected glyph was not independently rejected while its actual RGB remained correct.' }
    Write-Output "METRIC MaterialContent glyphMutation=$llpMutation measurements=$($llpPixels | ConvertTo-Json -Compress)"
}
# The same adjacent rail samples retain the separate 3:1 focus requirement.
if (-not (Test-LlpGlyphAcceptance $llpCorrectGlyph 3.0) -or (Test-LlpGlyphAcceptance (Get-LlpSyntheticGlyph 'single-weak-halo') 3.0)) { throw 'Actual focus core/neighbor halo contrast gate did not reject a weak rail sample.' }
if (-not (Test-LlpGlyphAcceptance $llpTranslucentGlyph 3.0) -or (Test-LlpGlyphAcceptance (Get-LlpSyntheticGlyph 'translucent-weak-halo') 3.0)) { throw 'High-coverage antialiased focus rail did not retain strict actual composite contrast.' }
Write-Output "METRIC MaterialContent highCoverageAntialiasedHalo=$($llpTranslucentGlyph | ConvertTo-Json -Compress)"
foreach ($llpMutation in @('same', 'translucent-halo', 'wrong-core', 'missing-halo', 'single-weak-halo', 'unpaired-halo', 'partial-missing-halo', 'translucent-weak-halo', 'translucent-partial-missing-halo')) {
    $llpPixels = Get-LlpSyntheticGlyph $llpMutation $false $true
    Assert-LlpWorstContrastDiagnostic $llpPixels
    foreach ($llpMinimum in @(4.5, 3.0)) { if ((Test-LlpGlyphAcceptance $llpPixels $llpMinimum) -ne ($llpMutation -in @('same', 'translucent-halo'))) { throw "Actual white protective halo failed $llpMutation threshold=$llpMinimum." } }
    Write-Output "METRIC MaterialContent whiteHaloMutation=$llpMutation measurements=$($llpPixels | ConvertTo-Json -Compress)"
}
$llpSolidCorrect = Get-LlpSyntheticGlyph 'same' $true
$llpSolidLowContrast = Get-LlpSyntheticGlyph 'solid-low-contrast' $true
foreach ($llpThreshold in @(4.5, 3.0)) {
    if (-not (Test-LlpGlyphAcceptance $llpSolidCorrect $llpThreshold) -or (Test-LlpGlyphAcceptance $llpSolidLowContrast $llpThreshold)) { throw 'Solid surface actual-core/transparent-coverage adjacency did not retain strict contrast.' }
}
Write-Output "METRIC MaterialContent solidAdjacent=$($llpSolidCorrect | ConvertTo-Json -Compress) solidLowContrast=$($llpSolidLowContrast | ConvertTo-Json -Compress)"
$llpTinyActual = [Drawing.Bitmap]::new(24, 16); $llpTinyCoverage = [Drawing.Bitmap]::new(24, 16)
try {
    $llpGraphics = [Drawing.Graphics]::FromImage($llpTinyActual)
    try { $llpGraphics.Clear([Drawing.Color]::White) } finally { $llpGraphics.Dispose() }
    foreach ($llpX in @(6, 12, 18)) { foreach ($llpY in @(7, 8)) { $llpTinyActual.SetPixel($llpX, $llpY, [Drawing.Color]::Black); $llpTinyCoverage.SetPixel($llpX, $llpY, [Drawing.Color]::White) } }
    $llpTinyPixels = [LlpMaterialContentPixels]::Region($llpTinyActual, $llpTinyCoverage, 0, 0, 24, 16, 0, 0, 0, .875, 'transparent-neighbor')
    if ($llpTinyPixels['coreSampleCount'] -ne 6 -or $llpTinyPixels['minimumActualCoreHaloContrast'] -lt 4.5 -or (Test-LlpGlyphAcceptance $llpTinyPixels 4.5)) { throw 'Tiny high-contrast auxiliary fixture waived the unchanged eight-core requirement.' }
    Write-Output "METRIC MaterialContent tinyAuxiliaryRejected=$($llpTinyPixels | ConvertTo-Json -Compress)"
} finally { $llpTinyActual.Dispose(); $llpTinyCoverage.Dispose() }
function New-LlpIndependentIcon {
    $llpTemplate = [Drawing.Bitmap]::new(64, 64)
    $llpGraphics = [Drawing.Graphics]::FromImage($llpTemplate)
    try { $llpGraphics.Clear([Drawing.Color]::Transparent); $llpGraphics.FillRectangle([Drawing.Brushes]::White, 8, 8, 48, 48) }
    finally { $llpGraphics.Dispose() }
    for ($llpY = 16; $llpY -lt 48; ++$llpY) { for ($llpX = 24; $llpX -lt 40; ++$llpX) { $llpTemplate.SetPixel($llpX, $llpY, [Drawing.Color]::FromArgb(8 + [int][Math]::Floor(($llpY - 16) / 4.0), 95 + $llpY, 180 + $llpY)) } }
    return $llpTemplate
}
function Paint-LlpIndependentIcon([Drawing.Bitmap]$Actual, [Drawing.Bitmap]$Template, [int]$Left, [int]$Top, [switch]$ExpandBlue) {
    for ($llpY = 0; $llpY -lt $Template.Height; ++$llpY) { for ($llpX = 0; $llpX -lt $Template.Width; ++$llpX) {
        $llpColor = $Template.GetPixel($llpX, $llpY)
        if ($llpColor.A -eq 0 -or $Left + $llpX -lt 0 -or $Left + $llpX -ge $Actual.Width -or $Top + $llpY -lt 0 -or $Top + $llpY -ge $Actual.Height) { continue }
        $Actual.SetPixel($Left + $llpX, $Top + $llpY, $llpColor)
    } }
    if ($ExpandBlue) { for ($llpY = 16; $llpY -lt 48; ++$llpY) { $Actual.SetPixel($Left + 40, $Top + $llpY, $Template.GetPixel(39, $llpY)) } }
}
function Measure-LlpIndependentIcon([string]$Mutation, [bool]$FixtureColoredRegion) {
    $llpTemplate = New-LlpIndependentIcon
    $llpActual = [Drawing.Bitmap]::new(192, 128)
    try {
        for ($llpY = 0; $llpY -lt 128; ++$llpY) { for ($llpX = 0; $llpX -lt 192; ++$llpX) {
            # Varying saturated blue gradient, deliberately boundary-connected.
            $llpActual.SetPixel($llpX, $llpY, [Drawing.Color]::FromArgb(8 + [int][Math]::Floor($llpY / 16.0), 95 + $llpY % 40, 180 + $llpX % 48))
            if ($FixtureColoredRegion -and $llpX -gt 118) { $llpActual.SetPixel($llpX, $llpY, $llpTemplate.GetPixel(30, 16 + $llpY % 32)) }
        } }
        if ($Mutation -ne 'missing') { Paint-LlpIndependentIcon $llpActual $llpTemplate $(if ($Mutation -eq 'shifted') { 35 } else { 32 }) 24 -ExpandBlue:($Mutation -eq 'scaled') }
        if ($Mutation -eq 'duplicate') { Paint-LlpIndependentIcon $llpActual $llpTemplate 112 24 }
        if ($Mutation -eq 'boundary-duplicate') { Paint-LlpIndependentIcon $llpActual $llpTemplate 165 24 }
        if ($Mutation -eq 'small-boundary-duplicate') { Paint-LlpIndependentIcon $llpActual $llpTemplate 167 24 }
        return [LlpMaterialContentPixels]::Icon($llpActual, $llpTemplate, 32, 24, 0, 0, 192, 128)
    } finally { $llpActual.Dispose(); $llpTemplate.Dispose() }
}
foreach ($llpFixtureColoredRegion in @($false, $true)) {
    $llpSame = Measure-LlpIndependentIcon 'same' $llpFixtureColoredRegion
    if (-not (Test-LlpIndependentIconAcceptance $llpSame)) { throw "Independent icon on varying blue/fixture-colored regions failed: $($llpSame | ConvertTo-Json -Compress)." }
}
foreach ($llpMutation in @('shifted', 'duplicate', 'boundary-duplicate', 'small-boundary-duplicate', 'scaled', 'missing')) {
    $llpPixels = Measure-LlpIndependentIcon $llpMutation $true
    if (Test-LlpIndependentIconAcceptance $llpPixels) { throw "Actual $llpMutation icon bitmap escaped unchanged 5%/0.5% thresholds." }
    Write-Output "METRIC MaterialContent iconMutation=$llpMutation measurements=$($llpPixels | ConvertTo-Json -Compress)"
}
'PASS MaterialContent_IndependentBitmapMutationRejectionOnly'
