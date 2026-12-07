param(
    [Parameter(Mandatory = $true)]
    [string]$OutputDirectory,

    [ValidateSet('', 'light-flat', 'light-gradient', 'light-low-contrast', 'dark-flat', 'dark-gradient', 'dark-low-contrast', 'text-grid', 'checker-fine', 'vertical-lines', 'saturated-warm', 'saturated-cool', 'black-white-extreme', 'supplemental-real-desktop')]
    [string]$CaseName = '',

    [switch]$ForceCapture,

    [string]$ExistingExecutable = '',

    [string]$ExistingExecutableSha256 = '',

    [string]$ContentProducerDirectory = '',

    [string]$NativeSourceManifestPath = '',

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
Set-StrictMode -Version Latest
if ($EvidenceFocusTarget -eq 'auxiliary' -and $EvidencePolicy -in @('opaque', 'high-contrast')) { throw 'Auxiliary focus evidence requires normal or reduced-motion glass; actual host solid auxiliary coverage is not exported.' }
if ($EvidenceFocusTarget -eq 'auxiliary' -and ([string]::IsNullOrWhiteSpace($ContentProducerDirectory) -or [string]::IsNullOrWhiteSpace($NativeSourceManifestPath))) { throw 'Auxiliary focus evidence requires the actual-production content producer and fresh executable source manifest; legacy result-rim analysis is not auxiliary pixel proof.' }
if (-not [string]::IsNullOrWhiteSpace($ContentProducerDirectory) -or -not [string]::IsNullOrWhiteSpace($NativeSourceManifestPath)) {
    if ([string]::IsNullOrWhiteSpace($ContentProducerDirectory) -or [string]::IsNullOrWhiteSpace($NativeSourceManifestPath)) { throw 'True content acceptance requires the already-built producer directory and fresh NativeUi source manifest together.' }
    $ContentProducerDirectory = (Resolve-Path -LiteralPath $ContentProducerDirectory).ProviderPath
    $NativeSourceManifestPath = (Resolve-Path -LiteralPath $NativeSourceManifestPath).ProviderPath
}
if (-not [string]::IsNullOrWhiteSpace($ExistingExecutable) -or -not [string]::IsNullOrWhiteSpace($ExistingExecutableSha256)) {
    if ([string]::IsNullOrWhiteSpace($ExistingExecutable) -or $ExistingExecutableSha256 -notmatch '^[a-fA-F0-9]{64}$') {
        throw 'ExistingExecutable requires its exact Development executable path and expected SHA256.'
    }
}

$llpControlledCases = @(
    'light-flat',
    'light-gradient',
    'light-low-contrast',
    'dark-flat',
    'dark-gradient',
    'dark-low-contrast',
    'text-grid',
    'checker-fine',
    'vertical-lines',
    'saturated-warm',
    'saturated-cool',
    'black-white-extreme'
)
$llpAllCases = @($llpControlledCases) + 'supplemental-real-desktop'
$llpEvidenceSolid = $EvidencePolicy -in @('opaque', 'high-contrast')
$llpResolvedOutput = [System.IO.Path]::GetFullPath($OutputDirectory)
$llpMissingPng = @($llpAllCases | Where-Object {
    -not (Test-Path -LiteralPath (Join-Path $llpResolvedOutput "$_.png") -PathType Leaf)
})
$llpMissingDiagnostics = @($llpAllCases | Where-Object {
    -not (Test-Path -LiteralPath (Join-Path $llpResolvedOutput "$_.diagnostics.json") -PathType Leaf)
})
$llpMissingLiveIdentity = @('text-grid', 'saturated-cool')

function Get-LlpTruePixelAnalysis($Legacy, $ActualReport, [bool]$Controlled) {
    $llpActualGlyphs = @($ActualReport.measurements | Where-Object kind -eq 'glyph')
    $llpActualIcons = @($ActualReport.measurements | Where-Object kind -eq 'independent-fixture-icon')
    $llpActualFocus = @($ActualReport.measurements | Where-Object kind -eq 'focus')
    [ordered]@{
        width = $Legacy.width
        height = $Legacy.height
        outsideRoundedBoundaryMaxDelta255 = if ($Controlled) { $Legacy.outsideRoundedBoundaryMaxDelta255 } else { $null }
        duplicatedComponentRatio = [double](@($llpActualIcons | ForEach-Object { $_.pixels.duplicatedComponentRatio } | Measure-Object -Maximum).Maximum)
        focusedTileScaleDeltaPercent = [double](@($llpActualIcons | ForEach-Object { $_.pixels.focusedTileScaleDeltaPercent } | Measure-Object -Maximum).Maximum)
        textContrastMinimum = [double](@($llpActualGlyphs | ForEach-Object { $_.pixels.minimumActualCoreHaloContrast } | Measure-Object -Minimum).Minimum)
        focusBoundaryTargetMinimum = [double](@($llpActualFocus | ForEach-Object { $_.pixels.minimumActualCoreHaloContrast } | Measure-Object -Minimum).Minimum)
        measurementSources = [ordered]@{
            boundary = if ($Controlled) { 'onscreen-pixels-vs-controlled-background' } else { 'unavailable-supplemental-desktop-no-controlled-background' }
            duplicateAndScale = 'actual-pixels-against-independent-production-fixture-RGBA'
            contrast = 'all-actual-opaque-glyph-cores-and-style-matched-adjacency'
            focusBoundary = 'all-actual-production-focus-rim-cores-and-style-matched-adjacency'
        }
    }
}

function Get-LlpCapturedAuxiliaryPresentation($Ready, [bool]$Solid) {
    if ($Solid) { if ($null -ne $Ready.PSObject.Properties['auxiliaryPresentation']) { return $Ready.auxiliaryPresentation }; return $null }
    foreach ($llpField in @('materialAuxiliaryRendered', 'materialAuxiliarySceneGeneration', 'materialAuxiliaryBounds', 'materialAuxiliaryText', 'materialAuxiliaryFocused')) { if ($null -eq $Ready.PSObject.Properties[$llpField]) { return $null } }
    return [ordered]@{ source = 'committed-backend-auxiliary-not-pixel-proof'; rendered = $Ready.materialAuxiliaryRendered; sceneGeneration = $Ready.materialAuxiliarySceneGeneration; bounds = $Ready.materialAuxiliaryBounds; text = $Ready.materialAuxiliaryText; focused = $Ready.materialAuxiliaryFocused }
}

function Assert-LlpEvidenceResumeOffset($Existing, [int]$OffsetX, [int]$OffsetY) {
    if ($null -eq $Existing.PSObject.Properties['evidenceWindowOffset']) {
        if ($OffsetX -ne 0 -or $OffsetY -ne 0) { throw 'Retained evidence has no matching explicit window offset; use a fresh directory or ForceCapture.' }
        return
    }
    $llpSaved = $Existing.evidenceWindowOffset
    if ($null -eq $llpSaved -or $null -eq $llpSaved.PSObject.Properties['xPx'] -or $null -eq $llpSaved.PSObject.Properties['yPx'] -or [int]$llpSaved.xPx -ne $OffsetX -or [int]$llpSaved.yPx -ne $OffsetY) { throw 'Retained evidence window offset differs from this request; use a fresh directory or ForceCapture.' }
}

function Assert-LlpEvidenceResumeFocus($Existing, [ValidateSet('results', 'auxiliary')][string]$FocusTarget) {
    if ($null -eq $Existing.PSObject.Properties['focus'] -or [string]$Existing.focus -cne $FocusTarget) { throw 'Retained evidence does not own the requested actual keyboard focus; use a fresh directory or ForceCapture.' }
    if ($null -eq $Existing.PSObject.Properties['evidenceFocusTarget']) {
        if ($FocusTarget -ne 'results') { throw 'Retained auxiliary evidence has no explicit requested focus binding.' }
    } elseif ([string]$Existing.evidenceFocusTarget -cne $FocusTarget) { throw 'Retained evidence was requested for a different keyboard focus target.' }
    if ($null -ne $Existing.PSObject.Properties['resultKeyboardFocused']) {
        if ($Existing.resultKeyboardFocused -isnot [bool] -or $Existing.resultKeyboardFocused -ne ($FocusTarget -eq 'results')) { throw 'Retained evidence misstates actual result keyboard focus.' }
    } elseif ($FocusTarget -eq 'auxiliary') { throw 'Retained auxiliary evidence omitted its inactive result-focus authority.' }
}

function Assert-LlpEvidenceResumeContent($Existing, [string]$ExpectedSha, [bool]$RequireContent, [ValidateSet('results', 'auxiliary')][string]$FocusTarget = 'results') {
    Assert-LlpEvidenceResumeFocus $Existing $FocusTarget
    if (-not [string]::IsNullOrWhiteSpace($ExpectedSha) -and ($null -eq $Existing.PSObject.Properties['executableSha256'] -or [string]$Existing.executableSha256 -ine $ExpectedSha)) { throw 'Retained evidence belongs to a different executable; use a fresh directory or ForceCapture.' }
    if (-not $RequireContent) { return }
    if ($null -eq $Existing.PSObject.Properties['contentAcceptance'] -or -not [bool]$Existing.contentAcceptance.accepted -or $null -eq $Existing.contentAcceptance.PSObject.Properties['report'] -or $null -eq $Existing.contentAcceptance.report) { throw 'Retained evidence lacks accepted current content coverage.' }
    $llpReport = $Existing.contentAcceptance.report
    if ($null -eq $llpReport.PSObject.Properties['auxiliaryCoverageScope'] -or $null -eq $llpReport.PSObject.Properties['auxiliaryPresentation'] -or $null -eq $llpReport.auxiliaryPresentation) { throw 'Retained content predates current auxiliary coverage; use a fresh directory or ForceCapture.' }
    if ($llpReport.auxiliaryPresentation.focused -isnot [bool] -or $llpReport.auxiliaryPresentation.focused -ne ($FocusTarget -eq 'auxiliary')) { throw 'Retained content invents simultaneous result/auxiliary focus or omits actual auxiliary focus.' }
    if ($null -ne $llpReport.PSObject.Properties['focus'] -and [string]$llpReport.focus -cne $FocusTarget) { throw 'Retained report belongs to a different actual keyboard focus.' }
    if ($null -ne $llpReport.PSObject.Properties['evidenceFocusTarget'] -and [string]$llpReport.evidenceFocusTarget -cne $FocusTarget) { throw 'Retained report was requested for a different focus target.' }
    if ($FocusTarget -eq 'auxiliary' -and ($null -eq $llpReport.PSObject.Properties['focus'] -or $null -eq $llpReport.PSObject.Properties['evidenceFocusTarget'])) { throw 'Retained auxiliary report omitted explicit requested/actual focus binding.' }
    if ($FocusTarget -eq 'auxiliary' -and ($null -eq $llpReport.PSObject.Properties['resultKeyboardFocused'] -or $llpReport.resultKeyboardFocused -isnot [bool] -or $llpReport.resultKeyboardFocused)) { throw 'Retained auxiliary report omits actual inactive result focus.' }
    if ([bool]$Existing.solidSurface) {
        if ($FocusTarget -eq 'auxiliary') { throw 'Actual host solid auxiliary focus coverage is unavailable.' }
        if ([string]$llpReport.auxiliaryCoverageScope -ne 'unavailable-actual-host-solid-auxiliary-paint-not-exported') { throw 'Retained solid coverage misstates actual host auxiliary scope.' }
        $llpRequiredNames = @('search', 'focused-title', 'unfocused-title', 'focus-rim')
    } else {
        if (@($llpReport.measurements | Where-Object { $_.name -eq 'auxiliary-text' -and $_.kind -eq 'glyph' }).Count -ne 1) { throw 'Retained glass evidence has no current auxiliary glyph measurement.' }
        $llpExpectedFocus = if ($FocusTarget -eq 'auxiliary') { 1 } else { 0 }
        if (@($llpReport.measurements | Where-Object { $_.name -eq 'auxiliary-focus-rim' -and $_.kind -eq 'focus' }).Count -ne $llpExpectedFocus) { throw 'Retained glass evidence misstates actual auxiliary focused-rim coverage.' }
        $llpRequiredNames = if ($FocusTarget -eq 'auxiliary') { @('search', 'first-title', 'second-title', 'auxiliary-text', 'auxiliary-focus-rim') } else { @('search', 'focused-title', 'unfocused-title', 'focus-rim', 'auxiliary-text') }
    }
    $llpRegions = @($llpReport.measurements | Where-Object { $_.kind -in @('glyph', 'focus') })
    if ($llpRegions.Count -ne $llpRequiredNames.Count) { throw 'Retained content does not have exactly the current required glass/solid region count.' }
    foreach ($llpName in $llpRequiredNames) {
        $llpExpectedKind = if ($llpName -in @('focus-rim', 'auxiliary-focus-rim')) { 'focus' } else { 'glyph' }
        if (@($llpRegions | Where-Object { $_.name -eq $llpName -and $_.kind -eq $llpExpectedKind }).Count -ne 1) { throw "Retained content does not own exactly one actual $llpName/$llpExpectedKind region." }
    }
}

function Get-LlpLegacySearchSamplingModel($Legacy) {
    [ordered]@{
        source = 'synthetic-legacy-search-sampling-formula-not-pixel-optics'
        limitation = 'Legacy formula or policy target only; not measured refraction, displacement, or optical acceptance.'
        searchCenterTranslationDip = [double]$Legacy.searchCenterTranslationDip
        edgeSampleVectors = @($Legacy.edgeSampleVectors)
        maximumEdgeDisplacementDip = [double]$Legacy.maximumEdgeDisplacementDip
    }
}

if (-not [string]::IsNullOrWhiteSpace($CaseName)) {
    $llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
    $llpTempParent = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath())
    $llpTempRoot = Join-Path $llpTempParent ("lightlaunchpad-material-evidence-" + [System.Guid]::NewGuid().ToString('N'))
    $llpBackgroundExe = Join-Path $llpTempRoot 'MaterialEvidenceBackground.exe'
    $llpFlowEvidence = Join-Path $llpTempRoot 'flow-evidence'
    $llpBackgroundProcess = $null
    $llpFlowProcess = $null
    $llpBackgroundWindow = [IntPtr]::Zero
    $llpCaseFailure = $null
    $llpCaseIndex = [Array]::IndexOf($llpControlledCases, $CaseName)
    $llpControlled = $llpCaseIndex -ge 0
    $llpLive = $CaseName -in @('text-grid', 'saturated-cool')
    function Assert-LlpTrue([bool]$Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
    function Copy-LlpFailureEvidence([string]$SourceDirectory, [string]$DestinationDirectory, [string]$Name) {
        foreach ($llpDirectory in @($SourceDirectory, $DestinationDirectory)) {
            $llpDirectoryItem = Get-Item -LiteralPath $llpDirectory -Force
            Assert-LlpTrue ($llpDirectoryItem.PSIsContainer -and (($llpDirectoryItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0)) "Refusing failure evidence through non-ordinary directory '$llpDirectory'."
        }
        $llpTargets = [ordered]@{ 'evidence-failure-ready.json' = '.failure-ready.json'; 'evidence-failure-context.json' = '.failure-context.json'; 'presented-ready.json' = '.failure-presented-ready.json' }
        $llpCopies = @()
        foreach ($llpSourceName in $llpTargets.Keys) {
            $llpSource = Join-Path $SourceDirectory $llpSourceName
            if (-not (Test-Path -LiteralPath $llpSource)) { continue }
            $llpItem = Get-Item -LiteralPath $llpSource -Force
            Assert-LlpTrue (-not $llpItem.PSIsContainer -and (($llpItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0)) "Refusing non-ordinary failure evidence '$llpSource'."
            $llpDestination = Join-Path $DestinationDirectory ($Name + $llpTargets[$llpSourceName])
            Assert-LlpTrue (-not (Test-Path -LiteralPath $llpDestination)) "Failure evidence is retained and will not be overwritten: '$llpDestination'."
            $llpCopies += [pscustomobject]@{ source = $llpSource; destination = $llpDestination }
        }
        foreach ($llpCopy in $llpCopies) { [IO.File]::Copy($llpCopy.source, $llpCopy.destination, $false) }
    }
    function Get-LlpIntegerQuotient([int]$Numerator, [int]$Denominator) { return [int][Math]::Truncate([double]$Numerator / $Denominator) }
    function Get-LlpExpectedBackgroundRgb([int]$Index, [int]$X, [int]$Y, [int]$Width, [int]$Height, [int]$Phase) {
        $llpHorizontal = Get-LlpIntegerQuotient ($X * 255) ([Math]::Max(1, $Width - 1))
        $llpVertical = Get-LlpIntegerQuotient ($Y * 255) ([Math]::Max(1, $Height - 1))
        switch ($Index) {
            0 { $llpRgb = @(234, 240, 248) }
            1 { $llpRgb = @((212 + (Get-LlpIntegerQuotient $llpHorizontal 8)), (222 + (Get-LlpIntegerQuotient $llpVertical 10)), (236 + (Get-LlpIntegerQuotient $llpHorizontal 16))) }
            2 { $llpVariation = if ((((Get-LlpIntegerQuotient $X 48) + (Get-LlpIntegerQuotient $Y 48)) % 2) -eq 0) { 3 } else { -3 }; $llpRgb = @((211 + $llpVariation), (218 + $llpVariation), (226 + $llpVariation)) }
            3 { $llpRgb = @(21, 29, 41) }
            4 { $llpRgb = @((10 + (Get-LlpIntegerQuotient $llpHorizontal 12)), (18 + (Get-LlpIntegerQuotient $llpVertical 10)), (30 + (Get-LlpIntegerQuotient $llpHorizontal 8))) }
            5 { $llpVariation = if ((((Get-LlpIntegerQuotient $X 40) + (Get-LlpIntegerQuotient $Y 40)) % 2) -eq 0) { 4 } else { -4 }; $llpRgb = @((39 + $llpVariation), (45 + $llpVariation), (54 + $llpVariation)) }
            6 {
                $llpPhaseX = ($X + $Phase * 11) % 196
                $llpPhaseY = ($Y + $Phase * 7) % 32
                $llpGrid = (($X + $Phase * 3) % 32) -eq 0 -or (($Y + $Phase * 2) % 32) -eq 0
                $llpText = $llpPhaseY -ge 8 -and $llpPhaseY -le 11 -and $llpPhaseX -ge 12 -and $llpPhaseX -lt 174 -and (((Get-LlpIntegerQuotient $llpPhaseX 13) % 3) -ne 1)
                $llpRgb = if ($llpText) { @(22, 31, 43) } elseif ($llpGrid) { @(110, 126, 146) } else { @(224, 230, 238) }
            }
            7 { $llpRgb = if ((((Get-LlpIntegerQuotient $X 4) + (Get-LlpIntegerQuotient $Y 4)) % 2) -eq 0) { @(238, 242, 248) } else { @(28, 37, 51) } }
            8 { $llpRgb = if (((Get-LlpIntegerQuotient $X 3) % 2) -eq 0) { @(235, 239, 246) } else { @(31, 42, 58) } }
            9 { $llpRgb = @((214 + (Get-LlpIntegerQuotient $llpHorizontal 7)), (48 + (Get-LlpIntegerQuotient $llpVertical 6)), (24 + (Get-LlpIntegerQuotient (255 - $llpHorizontal) 12))) }
            10 { $llpBand = (Get-LlpIntegerQuotient ($X + $Phase * 17) 24) % 4; $llpRgb = @((18 + $llpBand * 7), (82 + (Get-LlpIntegerQuotient $llpVertical 3)), (168 + (Get-LlpIntegerQuotient $llpHorizontal 4) - $llpBand * 5)) }
            11 {
                if ($X -lt [int]($Width / 2) -and $Y -lt [int]($Height / 2)) { $llpRgb = @(0, 0, 0) }
                elseif ($X -ge [int]($Width / 2) -and $Y -lt [int]($Height / 2)) { $llpRgb = @(255, 255, 255) }
                elseif ((((Get-LlpIntegerQuotient $X 16) + (Get-LlpIntegerQuotient $Y 16)) % 2) -eq 0) { $llpRgb = @(0, 0, 0) }
                else { $llpRgb = @(255, 255, 255) }
            }
            default { throw "Unknown controlled background index $Index." }
        }
        return @($llpRgb | ForEach-Object { [Math]::Max(0, [Math]::Min(255, [int]$_)) })
    }
    function Get-LlpRelativeLuminance([System.Drawing.Color]$Color) {
        $llpChannels = @($Color.R, $Color.G, $Color.B | ForEach-Object {
            $llpSrgb = [double]$_ / 255.0
            if ($llpSrgb -le 0.04045) { $llpSrgb / 12.92 } else { [Math]::Pow(($llpSrgb + 0.055) / 1.055, 2.4) }
        })
        return 0.2126 * $llpChannels[0] + 0.7152 * $llpChannels[1] + 0.0722 * $llpChannels[2]
    }
    function Get-LlpSearchSample([double]$Left, [double]$Top, [double]$Right, [double]$Bottom, [double]$DestinationX, [double]$DestinationY, [int]$Dpi) {
        $llpCenterX = ($Left + $Right) * 0.5
        $llpCenterY = ($Top + $Bottom) * 0.5
        $llpDestinationX = [Math]::Max($Left, [Math]::Min($Right, $DestinationX))
        $llpDestinationY = [Math]::Max($Top, [Math]::Min($Bottom, $DestinationY))
        $llpVectorX = $llpCenterX - $llpDestinationX
        $llpVectorY = $llpCenterY - $llpDestinationY
        $llpVectorLength = [Math]::Sqrt($llpVectorX * $llpVectorX + $llpVectorY * $llpVectorY)
        if ($llpVectorLength -eq 0.0) {
            return [ordered]@{ destinationXDip = $llpDestinationX; destinationYDip = $llpDestinationY; sourceXDip = $llpDestinationX; sourceYDip = $llpDestinationY; displacementDip = 0.0 }
        }
        $llpEdgeDistance = [Math]::Min([Math]::Min($llpDestinationX - $Left, $Right - $llpDestinationX), [Math]::Min($llpDestinationY - $Top, $Bottom - $llpDestinationY))
        $llpEdgeBand = 12.0 + (96.0 / [Math]::Max(1, $Dpi))
        $llpEdgeAmount = [Math]::Max(0.0, [Math]::Min(1.0, 1.0 - $llpEdgeDistance / $llpEdgeBand))
        $llpSmooth = $llpEdgeAmount * $llpEdgeAmount * (3.0 - 2.0 * $llpEdgeAmount)
        $llpRequested = 1.5 * $llpSmooth
        $llpSourceX = [Math]::Max($Left, [Math]::Min($Right, $llpDestinationX + $llpVectorX / $llpVectorLength * $llpRequested))
        $llpSourceY = [Math]::Max($Top, [Math]::Min($Bottom, $llpDestinationY + $llpVectorY / $llpVectorLength * $llpRequested))
        $llpApplied = [Math]::Sqrt(($llpSourceX - $llpDestinationX) * ($llpSourceX - $llpDestinationX) + ($llpSourceY - $llpDestinationY) * ($llpSourceY - $llpDestinationY))
        return [ordered]@{ destinationXDip = $llpDestinationX; destinationYDip = $llpDestinationY; sourceXDip = $llpSourceX; sourceYDip = $llpSourceY; displacementDip = [Math]::Min($llpRequested, $llpApplied) }
    }
    function Get-LlpIconMask([System.Drawing.Bitmap]$Bitmap, [int]$TileLeft, [int]$TileTop, [int]$TileWidth, [int]$Dpi, [System.Collections.Generic.HashSet[int]]$FixtureColors = $null) {
        $llpMask = [System.Collections.Generic.HashSet[int]]::new()
        $llpPixels = [System.Collections.Generic.Dictionary[int, int]]::new()
        $llpMinimumX = [int]::MaxValue
        $llpMinimumY = [int]::MaxValue
        $llpMaximumX = [int]::MinValue
        $llpMaximumY = [int]::MinValue
        $llpIconInset = [int][Math]::Round(30.0 * $Dpi / 144.0)
        $llpIconTop = [int][Math]::Round(10.0 * $Dpi / 144.0)
        $llpIconBottom = [int][Math]::Round(105.0 * $Dpi / 144.0)
        for ($llpY = $TileTop + $llpIconTop; $llpY -lt $TileTop + $llpIconBottom; ++$llpY) {
            for ($llpX = $TileLeft + $llpIconInset; $llpX -lt $TileLeft + $TileWidth - $llpIconInset; ++$llpX) {
                $llpPixel = $Bitmap.GetPixel($llpX, $llpY)
                $llpBlue = $llpPixel.B -gt 100 -and $llpPixel.B -gt ($llpPixel.R + 40) -and $llpPixel.B -gt ($llpPixel.G + 20)
                if (-not $llpBlue -or ($null -ne $FixtureColors -and -not $FixtureColors.Contains($llpPixel.ToArgb()))) { continue }
                $llpRelativeX = $llpX - $TileLeft
                $llpRelativeY = $llpY - $TileTop
                $llpPixels.Add(($llpRelativeY * $TileWidth + $llpRelativeX), $llpPixel.ToArgb())
            }
        }
        # The opaque fixture blue panel is enclosed by its white icon carrier.
        # Discard regions connected to the sampling boundary: those belong to
        # the material, even when its blue RGB equals a fixture pixel exactly.
        $llpRemaining = [System.Collections.Generic.HashSet[int]]::new($llpPixels.Keys)
        $llpColors = [System.Collections.Generic.HashSet[int]]::new()
        $llpAmbiguousBoundaryComponents = 0
        while ($llpRemaining.Count -gt 0) {
            foreach ($llpStart in $llpRemaining) { break }
            [void]$llpRemaining.Remove($llpStart)
            $llpQueue = [System.Collections.Generic.Queue[int]]::new()
            $llpComponent = [System.Collections.Generic.List[int]]::new()
            $llpQueue.Enqueue($llpStart)
            $llpTouchesBoundary = $false
            while ($llpQueue.Count -gt 0) {
                $llpPoint = $llpQueue.Dequeue()
                $llpComponent.Add($llpPoint)
                $llpRelativeX = $llpPoint % $TileWidth
                $llpRelativeY = [int][Math]::Floor($llpPoint / [double]$TileWidth)
                if ($llpRelativeX -eq $llpIconInset -or $llpRelativeX -eq $TileWidth - $llpIconInset - 1 -or $llpRelativeY -eq $llpIconTop -or $llpRelativeY -eq $llpIconBottom - 1) { $llpTouchesBoundary = $true }
                foreach ($llpOffset in @(-1, 1, (-$TileWidth), $TileWidth)) {
                    if ($llpRemaining.Remove($llpPoint + $llpOffset)) { $llpQueue.Enqueue($llpPoint + $llpOffset) }
                }
            }
            if ($llpTouchesBoundary) {
                $llpBoundaryColors = [System.Collections.Generic.HashSet[int]]::new()
                foreach ($llpPoint in $llpComponent) { [void]$llpBoundaryColors.Add($llpPixels[$llpPoint]) }
                # A flat material color is not the gradient fixture. A varying
                # region cut by the scan boundary is ambiguous, not ignorable:
                # it could be a cropped duplicate and must block acceptance.
                if ($llpBoundaryColors.Count -gt 1) { ++$llpAmbiguousBoundaryComponents }
                continue
            }
            foreach ($llpPoint in $llpComponent) {
                [void]$llpMask.Add($llpPoint)
                [void]$llpColors.Add($llpPixels[$llpPoint])
                $llpRelativeX = $llpPoint % $TileWidth
                $llpRelativeY = [int][Math]::Floor($llpPoint / [double]$TileWidth)
                $llpMinimumX = [Math]::Min($llpMinimumX, $llpRelativeX)
                $llpMinimumY = [Math]::Min($llpMinimumY, $llpRelativeY)
                $llpMaximumX = [Math]::Max($llpMaximumX, $llpRelativeX)
                $llpMaximumY = [Math]::Max($llpMaximumY, $llpRelativeY)
            }
        }
        return [pscustomobject]@{
            Mask = $llpMask
            Colors = $llpColors
            AmbiguousBoundaryComponents = $llpAmbiguousBoundaryComponents
            Width = if ($llpMask.Count -gt 0) { $llpMaximumX - $llpMinimumX + 1 } else { 0 }
            Height = if ($llpMask.Count -gt 0) { $llpMaximumY - $llpMinimumY + 1 } else { 0 }
        }
    }
    function Get-LlpIconComparison([System.Drawing.Bitmap]$Bitmap, [int]$TileLeft, [int]$TileTop, [int]$TileWidth, [int]$Gap, [int]$Dpi) {
        $llpFocusedMask = Get-LlpIconMask $Bitmap $TileLeft $TileTop $TileWidth $Dpi
        $llpNeighborMask = Get-LlpIconMask $Bitmap ($TileLeft + $TileWidth + $Gap) $TileTop $TileWidth $Dpi $llpFocusedMask.Colors
        $llpScaleDelta = [Math]::Max(
            [Math]::Abs($llpFocusedMask.Width - $llpNeighborMask.Width) / [Math]::Max(1.0, [double]$llpNeighborMask.Width),
            [Math]::Abs($llpFocusedMask.Height - $llpNeighborMask.Height) / [Math]::Max(1.0, [double]$llpNeighborMask.Height)) * 100.0
        $llpUnmatched = 0
        foreach ($llpPixel in $llpFocusedMask.Mask) { if (-not $llpNeighborMask.Mask.Contains($llpPixel)) { ++$llpUnmatched } }
        foreach ($llpPixel in $llpNeighborMask.Mask) { if (-not $llpFocusedMask.Mask.Contains($llpPixel)) { ++$llpUnmatched } }
        return [pscustomobject]@{
            focusedPixelCount = $llpFocusedMask.Mask.Count; neighborPixelCount = $llpNeighborMask.Mask.Count
            ambiguousBoundaryComponents = $llpFocusedMask.AmbiguousBoundaryComponents + $llpNeighborMask.AmbiguousBoundaryComponents
            duplicatedComponentRatio = [double]$llpUnmatched / [Math]::Max(1.0, [double]$llpFocusedMask.Mask.Count * 2.0)
            focusedTileScaleDeltaPercent = $llpScaleDelta
        }
    }
    function Get-LlpControlledPixelAnalysis([System.Drawing.Bitmap]$Bitmap, [object]$Ready, [int]$Index, [int]$Phase) {
        $llpDpi = [int]$Ready.effectiveDpi
        $llpRadius = [Math]::Max(1, [int][Math]::Round(34.0 * $llpDpi / 96.0))
        $llpMonitorWidth = [int]$Ready.monitorBounds.right - [int]$Ready.monitorBounds.left
        $llpMonitorHeight = [int]$Ready.monitorBounds.bottom - [int]$Ready.monitorBounds.top
        $llpOutsideMaximum = 0
        for ($llpY = 0; $llpY -lt $llpRadius; ++$llpY) {
            for ($llpX = 0; $llpX -lt $llpRadius; ++$llpX) {
                $llpDistance = [Math]::Sqrt(($llpRadius - $llpX - 0.5) * ($llpRadius - $llpX - 0.5) + ($llpRadius - $llpY - 0.5) * ($llpRadius - $llpY - 0.5))
                if ($llpDistance -le $llpRadius + 1.0) { continue }
                foreach ($llpPoint in @(@($llpX, $llpY), @(($Bitmap.Width - 1 - $llpX), $llpY), @($llpX, ($Bitmap.Height - 1 - $llpY)), @(($Bitmap.Width - 1 - $llpX), ($Bitmap.Height - 1 - $llpY)))) {
                    $llpLocalX = [int]$llpPoint[0]
                    $llpLocalY = [int]$llpPoint[1]
                    $llpDesktopX = [int]$Ready.windowRect.left - [int]$Ready.monitorBounds.left + $llpLocalX
                    $llpDesktopY = [int]$Ready.windowRect.top - [int]$Ready.monitorBounds.top + $llpLocalY
                    $llpExpected = Get-LlpExpectedBackgroundRgb $Index $llpDesktopX $llpDesktopY $llpMonitorWidth $llpMonitorHeight $Phase
                    $llpActual = $Bitmap.GetPixel($llpLocalX, $llpLocalY)
                    $llpDelta = [Math]::Max([Math]::Abs([int]$llpActual.R - $llpExpected[0]), [Math]::Max([Math]::Abs([int]$llpActual.G - $llpExpected[1]), [Math]::Abs([int]$llpActual.B - $llpExpected[2])))
                    $llpOutsideMaximum = [Math]::Max($llpOutsideMaximum, $llpDelta)
                }
            }
        }
        $llpTile = $Ready.firstHit
        $llpTileWidth = [int]$llpTile.right - [int]$llpTile.left
        $llpTileHeight = [int]$llpTile.bottom - [int]$llpTile.top
        $llpTextLuminance = @()
        $llpTextTop = [int]$llpTile.top + [int][Math]::Round($llpTileHeight * 0.68)
        for ($llpY = $llpTextTop; $llpY -lt [int]$llpTile.bottom - 4; ++$llpY) {
            for ($llpX = [int]$llpTile.left; $llpX -lt [int]$llpTile.right; ++$llpX) {
                $llpTextLuminance += Get-LlpRelativeLuminance $Bitmap.GetPixel($llpX, $llpY)
            }
        }
        $llpTextLuminance = @($llpTextLuminance | Sort-Object)
        $llpTextDark = $llpTextLuminance[[Math]::Min($llpTextLuminance.Count - 1, [int][Math]::Floor($llpTextLuminance.Count * 0.20))]
        $llpTextBright = $llpTextLuminance[[Math]::Min($llpTextLuminance.Count - 1, [int][Math]::Floor($llpTextLuminance.Count * 0.99))]
        $llpTextContrast = ([Math]::Max($llpTextDark, $llpTextBright) + 0.05) / ([Math]::Min($llpTextDark, $llpTextBright) + 0.05)
        $llpFocusRatios = @()
        for ($llpX = [int]$llpTile.left + 20; $llpX -lt [int]$llpTile.right - 20; $llpX += 4) {
            $llpBoundary = Get-LlpRelativeLuminance $Bitmap.GetPixel($llpX, [int]$llpTile.top)
            $llpInside = Get-LlpRelativeLuminance $Bitmap.GetPixel($llpX, [int]$llpTile.top + 4)
            $llpOutside = Get-LlpRelativeLuminance $Bitmap.GetPixel($llpX, [int]$llpTile.top - 4)
            $llpInsideRatio = ([Math]::Max($llpBoundary, $llpInside) + 0.05) / ([Math]::Min($llpBoundary, $llpInside) + 0.05)
            $llpOutsideRatio = ([Math]::Max($llpBoundary, $llpOutside) + 0.05) / ([Math]::Min($llpBoundary, $llpOutside) + 0.05)
            $llpFocusRatios += [Math]::Min($llpInsideRatio, $llpOutsideRatio)
        }
        $llpFocusMinimum = @($llpFocusRatios | Measure-Object -Minimum).Minimum
        $llpGap = [int]$Ready.scene.gapPx
        $llpIconComparison = Get-LlpIconComparison $Bitmap ([int]$llpTile.left) ([int]$llpTile.top) $llpTileWidth $llpGap $llpDpi
        $llpSearch = $Ready.scene.search
        $llpDipScale = 96.0 / [Math]::Max(1, $llpDpi)
        $llpLeft = [double]$llpSearch.left * $llpDipScale
        $llpTop = [double]$llpSearch.top * $llpDipScale
        $llpRight = [double]$llpSearch.right * $llpDipScale
        $llpBottom = [double]$llpSearch.bottom * $llpDipScale
        $llpCenterX = ($llpLeft + $llpRight) * 0.5
        $llpCenterY = ($llpTop + $llpBottom) * 0.5
        $llpEdgeVectors = @(
            Get-LlpSearchSample $llpLeft $llpTop $llpRight $llpBottom $llpCenterX $llpCenterY $llpDpi
            Get-LlpSearchSample $llpLeft $llpTop $llpRight $llpBottom $llpLeft $llpCenterY $llpDpi
            Get-LlpSearchSample $llpLeft $llpTop $llpRight $llpBottom $llpRight $llpCenterY $llpDpi
            Get-LlpSearchSample $llpLeft $llpTop $llpRight $llpBottom $llpCenterX $llpTop $llpDpi
            Get-LlpSearchSample $llpLeft $llpTop $llpRight $llpBottom $llpCenterX $llpBottom $llpDpi
        )
        return [ordered]@{
            width = $Bitmap.Width
            height = $Bitmap.Height
            roundedBoundary = [ordered]@{ left = 0; top = 0; right = $Bitmap.Width; bottom = $Bitmap.Height; radiusPx = $llpRadius; source = 'production-constant-and-ready-dpi' }
            outsideRoundedBoundaryMaxDelta255 = $llpOutsideMaximum
            searchCenterTranslationDip = [double]$llpEdgeVectors[0].displacementDip
            edgeSampleVectors = $llpEdgeVectors
            maximumEdgeDisplacementDip = [double](@($llpEdgeVectors | ForEach-Object displacementDip | Measure-Object -Maximum).Maximum)
            fixtureIconPixelCounts = [ordered]@{ focused = $llpIconComparison.focusedPixelCount; neighbor = $llpIconComparison.neighborPixelCount; ambiguousBoundaryComponents = $llpIconComparison.ambiguousBoundaryComponents }
            duplicatedComponentRatio = [Math]::Round($llpIconComparison.duplicatedComponentRatio, 6)
            focusedTileScaleDeltaPercent = [Math]::Round($llpIconComparison.focusedTileScaleDeltaPercent, 6)
            textContrastMinimum = [Math]::Round($llpTextContrast, 3)
            focusBoundaryTargetMinimum = [Math]::Round([double]$llpFocusMinimum, 3)
            measurementSources = [ordered]@{ boundary = 'onscreen-pixels-vs-controlled-background'; search = 'synthetic-legacy-search-sampling-formula-not-pixel-optics'; duplicateAndScale = 'aligned-closed-opaque-fixture-blue-silhouettes'; contrast = 'legacy-caption-rectangle-percentiles-not-glyph-proof'; focusBoundary = 'legacy-focused-tile-horizontal-scan-not-rim-proof' }
        }
    }
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class LightLaunchpadMaterialEvidenceNative {
    private delegate bool EnumWindowsCallback(IntPtr window, IntPtr parameter);
    [DllImport("user32.dll")] private static extern bool EnumWindows(EnumWindowsCallback callback, IntPtr parameter);
    [DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] private static extern int GetClassNameW(IntPtr window, StringBuilder name, int maximum);
    [DllImport("user32.dll", EntryPoint="GetWindowLongW")] private static extern int GetWindowLongW(IntPtr window, int index);
    [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr window, uint message, UIntPtr wParam, IntPtr lParam);
    public static uint ExtendedStyle(IntPtr window) { return unchecked((uint)GetWindowLongW(window, -20)); }
    public static IntPtr FindWindow(uint expectedProcessId) {
        IntPtr result = IntPtr.Zero;
        EnumWindows((window, parameter) => {
            uint processId;
            GetWindowThreadProcessId(window, out processId);
            if (processId != expectedProcessId) return true;
            StringBuilder name = new StringBuilder(256);
            GetClassNameW(window, name, name.Capacity);
            if (name.ToString() == "LightLaunchpadMaterialEvidenceBackground") { result = window; return false; }
            return true;
        }, IntPtr.Zero);
        return result;
    }
}
'@
    try {
        if ($ForceCapture -and (Test-Path -LiteralPath $llpResolvedOutput -PathType Container)) {
            $llpExistingOutputItem = Get-Item -LiteralPath $llpResolvedOutput -Force
            Assert-LlpTrue (($llpExistingOutputItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) "Refusing forced evidence replacement through reparse point '$llpResolvedOutput'."
            foreach ($llpExistingCasePath in @(
                (Join-Path $llpResolvedOutput ($CaseName + '.png')),
                (Join-Path $llpResolvedOutput ($CaseName + '.diagnostics.json')),
                (Join-Path $llpResolvedOutput ($CaseName + '.window-owners.json')),
                (Join-Path $llpResolvedOutput ($CaseName + '.bottom-right-context.png'))
            )) {
                if (-not (Test-Path -LiteralPath $llpExistingCasePath)) { continue }
                $llpExistingCaseItem = Get-Item -LiteralPath $llpExistingCasePath -Force
                Assert-LlpTrue (-not $llpExistingCaseItem.PSIsContainer -and (($llpExistingCaseItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0)) "Refusing to replace non-file or reparse evidence '$llpExistingCasePath'."
                Remove-Item -LiteralPath $llpExistingCasePath -Force
            }
        }
        New-Item -ItemType Directory -Path $llpTempRoot | Out-Null
        New-Item -ItemType Directory -Force -Path $llpFlowEvidence | Out-Null
        New-Item -ItemType Directory -Force -Path $llpResolvedOutput | Out-Null
        $llpBackgroundFrameBefore = 0
        $llpBackgroundFrameAfter = 0
        $llpPhase = 0
        if ($llpControlled) {
            $llpCompiler = @(where.exe g++ 2>$null | Select-Object -First 1)
            Assert-LlpTrue ($llpCompiler.Count -eq 1) 'g++ was not found for MaterialEvidenceBackground.cpp.'
            & $llpCompiler[0] `
                (Join-Path $llpRepoRoot 'tests\LightLaunchpad.NativeUi.Tests\MaterialEvidenceBackground.cpp') `
                '-std=c++20' '-O2' '-municode' '-mwindows' '-static' '-static-libgcc' '-static-libstdc++' '-lgdi32' '-lshell32' '-o' $llpBackgroundExe
            Assert-LlpTrue ($LASTEXITCODE -eq 0 -and (Test-Path -LiteralPath $llpBackgroundExe -PathType Leaf)) 'Material evidence background compilation failed.'
            $llpBackgroundImports = @(& objdump -p $llpBackgroundExe | Select-String 'DLL Name:' | ForEach-Object { $_.Line })
            Assert-LlpTrue ($LASTEXITCODE -eq 0 -and @($llpBackgroundImports | Where-Object { $_ -match 'lib(winpthread|gcc|stdc\+\+)' }).Count -eq 0) 'Material evidence background retained a non-system C++ runtime DLL.'
            $llpBackgroundProcess = Start-Process -FilePath $llpBackgroundExe -ArgumentList @('--case', [string]$llpCaseIndex) -PassThru
            $llpDeadline = [DateTime]::UtcNow.AddSeconds(5)
            do {
                $llpBackgroundProcess.Refresh()
                if ($llpBackgroundProcess.HasExited) {
                    $llpBackgroundProcess.WaitForExit()
                    throw "The '$CaseName' background exited before its exact-class window appeared; exitCode=$($llpBackgroundProcess.ExitCode)."
                }
                $llpBackgroundWindow = [LightLaunchpadMaterialEvidenceNative]::FindWindow([uint32]$llpBackgroundProcess.Id)
                if ($llpBackgroundWindow -eq [IntPtr]::Zero) { Start-Sleep -Milliseconds 10 }
            } while ($llpBackgroundWindow -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $llpDeadline)
            Assert-LlpTrue ($llpBackgroundWindow -ne [IntPtr]::Zero) "The exact-class '$CaseName' background window did not appear within 5 seconds; pid=$($llpBackgroundProcess.Id), processStillRunning=$(-not $llpBackgroundProcess.HasExited)."
            $llpBackgroundExtendedStyle = [LightLaunchpadMaterialEvidenceNative]::ExtendedStyle($llpBackgroundWindow)
            Assert-LlpTrue (($llpBackgroundExtendedStyle -band 0x08000000) -ne 0) "The exact owned '$CaseName' background lacks WS_EX_NOACTIVATE."
            $llpBackgroundMouseActivate = [LightLaunchpadMaterialEvidenceNative]::SendMessage(
                $llpBackgroundWindow, 0x0021, [UIntPtr]::new([uint64]$llpBackgroundWindow.ToInt64()), [IntPtr]::new(0x02000001)).ToInt64()
            Assert-LlpTrue ($llpBackgroundMouseActivate -eq 3) "The exact owned '$CaseName' background accepted mouse/hover activation: $llpBackgroundMouseActivate."
            Write-Output "METRIC MaterialEvidenceBackgroundPassive hwnd=$($llpBackgroundWindow.ToInt64()) pid=$($llpBackgroundProcess.Id) extendedStyle=0x$($llpBackgroundExtendedStyle.ToString('X8')) mouseActivate=$llpBackgroundMouseActivate"
            $llpBackgroundFrameBefore = [uint64][LightLaunchpadMaterialEvidenceNative]::SendMessage($llpBackgroundWindow, 0x804A, [UIntPtr]::Zero, [IntPtr]::Zero).ToInt64()
            Assert-LlpTrue ($llpBackgroundFrameBefore -gt 0) "The '$CaseName' background did not publish a frame identity."
            $llpBackgroundFrameAfter = $llpBackgroundFrameBefore
        }
        $llpReadySnapshot = $null
        $llpPhaseAdvanced = $false
        if (-not $llpControlled) {
            $llpPriorErrorPreference = $ErrorActionPreference
            $ErrorActionPreference = 'Continue'
            try {
                $llpFlowArguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', (Join-Path $llpRepoRoot 'tests\LightLaunchpad.NativeUi.Tests\SpotlightFlowBehavior.Tests.ps1'), '-EvidenceOnly', '-EvidenceDirectory', $llpFlowEvidence)
                $llpFlowArguments += @('-EvidenceDpi', [string]$EvidenceDpi, '-EvidencePolicy', $EvidencePolicy, '-EvidenceInteraction', $EvidenceInteraction, '-EvidenceFocusTarget', $EvidenceFocusTarget, '-EvidenceWindowOffsetX', [string]$EvidenceWindowOffsetX, '-EvidenceWindowOffsetY', [string]$EvidenceWindowOffsetY)
                if (-not [string]::IsNullOrWhiteSpace($ExistingExecutable)) { $llpFlowArguments += @('-ExistingExecutable', $ExistingExecutable, '-ExistingExecutableSha256', $ExistingExecutableSha256) }
                $llpFlowOutput = @(& powershell.exe @llpFlowArguments 2>&1)
                $llpFlowExitCode = $LASTEXITCODE
            }
            finally { $ErrorActionPreference = $llpPriorErrorPreference }
            $llpFlowError = ''
        }
        else {
            $llpFlowDirectoriesBefore = @(Get-ChildItem -LiteralPath $llpTempParent -Directory -Filter 'lightlaunchpad-spotlight-flow-*' -ErrorAction SilentlyContinue | ForEach-Object FullName)
            $llpStdout = Join-Path $llpTempRoot 'flow.stdout.txt'
            $llpStderr = Join-Path $llpTempRoot 'flow.stderr.txt'
            $llpFlowArguments = @(
                '-NoProfile', '-WindowStyle', 'Hidden', '-ExecutionPolicy', 'Bypass', '-File',
                (Join-Path $llpRepoRoot 'tests\LightLaunchpad.NativeUi.Tests\SpotlightFlowBehavior.Tests.ps1'),
                '-EvidenceOnly', '-EvidenceDirectory', $llpFlowEvidence,
                '-EvidenceBackgroundWindow', ([uint64]$llpBackgroundWindow.ToInt64()).ToString()
            )
            if (-not [string]::IsNullOrWhiteSpace($ExistingExecutable)) { $llpFlowArguments += @('-ExistingExecutable', $ExistingExecutable, '-ExistingExecutableSha256', $ExistingExecutableSha256) }
            $llpFlowArguments += @('-EvidenceDpi', [string]$EvidenceDpi, '-EvidencePolicy', $EvidencePolicy, '-EvidenceInteraction', $EvidenceInteraction, '-EvidenceFocusTarget', $EvidenceFocusTarget, '-EvidenceWindowOffsetX', [string]$EvidenceWindowOffsetX, '-EvidenceWindowOffsetY', [string]$EvidenceWindowOffsetY)
            $llpFlowProcess = Start-Process -FilePath 'powershell.exe' -ArgumentList $llpFlowArguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $llpStdout -RedirectStandardError $llpStderr
            $llpReadyPath = $null
            $llpCaptureKickSent = $false
            $llpDeadline = [DateTime]::UtcNow.AddMinutes(3)
            do {
                $llpFlowProcess.Refresh()
                if (-not $llpReadyPath) {
                    foreach ($llpDirectory in @(Get-ChildItem -LiteralPath $llpTempParent -Directory -Filter 'lightlaunchpad-spotlight-flow-*' -ErrorAction SilentlyContinue | Sort-Object LastWriteTimeUtc -Descending)) {
                        if ($llpFlowDirectoriesBefore -contains $llpDirectory.FullName) { continue }
                        $llpCandidateReadyPath = Join-Path $llpDirectory.FullName 'spotlight-ready.json'
                        if (Test-Path -LiteralPath $llpCandidateReadyPath -PathType Leaf) { $llpReadyPath = $llpCandidateReadyPath; break }
                    }
                }
                if ($llpReadyPath -and (Test-Path -LiteralPath $llpReadyPath -PathType Leaf)) {
                    try {
                        $llpCandidateReady = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpReadyPath | ConvertFrom-Json
                        $llpReadySnapshot = $llpCandidateReady
                        if (-not $llpCaptureKickSent -and [bool]$llpCandidateReady.windowVisible) {
                            [void][LightLaunchpadMaterialEvidenceNative]::SendMessage($llpBackgroundWindow, 0x8049, [UIntPtr]::new([uint64]$llpCaseIndex), [IntPtr]::Zero)
                            $llpBackgroundFrameAfter = [uint64][LightLaunchpadMaterialEvidenceNative]::SendMessage($llpBackgroundWindow, 0x804A, [UIntPtr]::Zero, [IntPtr]::Zero).ToInt64()
                            if ($llpLive) { ++$llpPhase }
                            $llpCaptureKickSent = $true
                        }
                        if ($llpLive -and $llpCaptureKickSent -and -not $llpPhaseAdvanced -and [bool]$llpCandidateReady.windowVisible -and [string]$llpCandidateReady.materialState -eq 'live' -and [string]$llpCandidateReady.materialPath -eq 'high-fidelity') {
                            $llpBackgroundFrameBefore = [uint64][LightLaunchpadMaterialEvidenceNative]::SendMessage($llpBackgroundWindow, 0x804A, [UIntPtr]::Zero, [IntPtr]::Zero).ToInt64()
                            [void][LightLaunchpadMaterialEvidenceNative]::SendMessage($llpBackgroundWindow, 0x8049, [UIntPtr]::new([uint64]$llpCaseIndex), [IntPtr]::Zero)
                            $llpBackgroundFrameAfter = [uint64][LightLaunchpadMaterialEvidenceNative]::SendMessage($llpBackgroundWindow, 0x804A, [UIntPtr]::Zero, [IntPtr]::Zero).ToInt64()
                            ++$llpPhase
                            $llpPhaseAdvanced = $true
                        }
                    }
                    catch {
                        # The producer can replace this JSON between the existence check and read; retry.
                    }
                }
                if (-not $llpFlowProcess.HasExited) { Start-Sleep -Milliseconds 25 }
            } while (-not $llpFlowProcess.HasExited -and [DateTime]::UtcNow -lt $llpDeadline)
            Assert-LlpTrue $llpFlowProcess.HasExited "Timed out capturing '$CaseName'."
            $llpFlowProcess.WaitForExit()
            $llpFlowProcess.Refresh()
            $llpFlowExitCode = [int]$llpFlowProcess.ExitCode
            $llpFlowOutput = @(Get-Content -LiteralPath $llpStdout)
            $llpFlowError = [string](Get-Content -Raw -LiteralPath $llpStderr -ErrorAction SilentlyContinue)
        }
        $llpFlowOutput | ForEach-Object { Write-Output $_ }
        Write-Output "METRIC MaterialEvidenceChild case=$CaseName exitCode=$llpFlowExitCode"
        if ($llpReadySnapshot) {
            Write-Output "METRIC MaterialEvidenceObserved case=$CaseName path=$([string]$llpReadySnapshot.materialPath) state=$([string]$llpReadySnapshot.materialState) failure=$([string]$llpReadySnapshot.materialFailure) scene=$([uint64]$llpReadySnapshot.materialSceneGeneration) presentedScene=$([uint64]$llpReadySnapshot.materialPresentedSceneGeneration) frames=$([uint64]$llpReadySnapshot.materialPresentedFrames) baseline=$([bool]$llpReadySnapshot.materialEvidenceBaselineCaptured) candidate=$([bool]$llpReadySnapshot.materialEvidenceCandidateCaptured)"
        }
        $llpFlowErrorText = if ([string]::IsNullOrWhiteSpace([string]$llpFlowError)) { '' } else { ([string]$llpFlowError).Trim() }
        if (-not [string]::IsNullOrWhiteSpace($llpFlowErrorText)) { Write-Output "METRIC MaterialEvidenceChildStderr case=$CaseName text='$llpFlowErrorText'" }
        Assert-LlpTrue ($llpFlowExitCode -eq 0) "The '$CaseName' Spotlight evidence flow failed: $llpFlowErrorText"
        $llpExpectedPass = if ($llpEvidenceSolid) { 'PASS SpotlightFlow_SolidPolicyEvidence' } else { 'PASS SpotlightFlow_HighFidelityEvidenceFreezeIsTerminal' }
        Assert-LlpTrue (@($llpFlowOutput | Where-Object { [string]$_ -eq $llpExpectedPass }).Count -eq 1) "The '$CaseName' evidence flow omitted '$llpExpectedPass'."
        $llpExecutableLine = [string](@($llpFlowOutput | Where-Object { [string]$_ -match '^METRIC SpotlightExecutable ' } | Select-Object -Last 1)[0])
        $llpExecutableMatch = [regex]::Match($llpExecutableLine, '^METRIC SpotlightExecutable pid=([0-9]+) sha256=([0-9a-f]{64}) buildIdentity=([^ ]+)$')
        Assert-LlpTrue $llpExecutableMatch.Success "The '$CaseName' flow omitted its exact NativeUi PID, SHA256, or build identity."
        $llpNativeUiPid = [uint32]$llpExecutableMatch.Groups[1].Value
        $llpExecutableSha256 = $llpExecutableMatch.Groups[2].Value
        $llpBuildIdentity = $llpExecutableMatch.Groups[3].Value
        if ($llpControlled) { Assert-LlpTrue $llpCaptureKickSent "The '$CaseName' background was not repainted after Spotlight became visible." }
        $llpFrozenReadyPath = Join-Path $llpFlowEvidence 'frozen-ready.json'
        Assert-LlpTrue (Test-Path -LiteralPath $llpFrozenReadyPath -PathType Leaf) "The '$CaseName' flow omitted its exact frozen ready snapshot."
        $llpFrozenReadySnapshot = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpFrozenReadyPath | ConvertFrom-Json
        $llpExpectedState = if ($llpEvidenceSolid) { 'live' } else { 'frozen-evidence' }
        Assert-LlpTrue ([string]$llpFrozenReadySnapshot.materialState -eq $llpExpectedState) "The '$CaseName' ready snapshot was not taken at '$llpExpectedState'."
        $llpPresentedReadyPath = Join-Path $llpFlowEvidence 'presented-ready.json'
        Assert-LlpTrue (Test-Path -LiteralPath $llpPresentedReadyPath -PathType Leaf) "The '$CaseName' flow omitted its exact presented-scene snapshot."
        $llpReadySnapshot = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpPresentedReadyPath | ConvertFrom-Json
        Assert-LlpTrue ([string]$llpReadySnapshot.focus -ceq $EvidenceFocusTarget -and [string]$llpFrozenReadySnapshot.focus -ceq $EvidenceFocusTarget) "The '$CaseName' presented/frozen snapshots did not retain the actual requested keyboard focus."
        if (-not $llpEvidenceSolid) { Assert-LlpTrue ([uint64]$llpReadySnapshot.materialSceneGeneration -eq [uint64]$llpFrozenReadySnapshot.materialEvidenceFreezeSceneGeneration) "The '$CaseName' analysis scene was not the exact scene used by the freeze commit." }
        $llpMonitorLine = [string](@($llpFlowOutput | Where-Object { [string]$_ -match '^METRIC SpotlightMonitor ' } | Select-Object -Last 1)[0])
        $llpMonitorMatch = [regex]::Match($llpMonitorLine, 'window=(-?[0-9]+),(-?[0-9]+),(-?[0-9]+),(-?[0-9]+) bounds=(-?[0-9]+),(-?[0-9]+),(-?[0-9]+),(-?[0-9]+)')
        Assert-LlpTrue $llpMonitorMatch.Success "The '$CaseName' evidence flow omitted exact DISPLAY1 bounds."
        $llpObservedWindow = [pscustomobject]@{ left = [int]$llpMonitorMatch.Groups[1].Value; top = [int]$llpMonitorMatch.Groups[2].Value; right = [int]$llpMonitorMatch.Groups[3].Value; bottom = [int]$llpMonitorMatch.Groups[4].Value }
        $llpObservedMonitor = [pscustomobject]@{ left = [int]$llpMonitorMatch.Groups[5].Value; top = [int]$llpMonitorMatch.Groups[6].Value; right = [int]$llpMonitorMatch.Groups[7].Value; bottom = [int]$llpMonitorMatch.Groups[8].Value }
        if ($llpLive -and -not $llpEvidenceSolid) {
            Assert-LlpTrue $llpPhaseAdvanced "The live '$CaseName' background was not advanced while Spotlight remained visible."
            Assert-LlpTrue ($llpBackgroundFrameAfter -gt $llpBackgroundFrameBefore) "The live '$CaseName' background frame identity did not advance."
        }
        $llpSourcePng = Join-Path $llpFlowEvidence '00-live-ownership.png'
        Assert-LlpTrue (Test-Path -LiteralPath $llpSourcePng -PathType Leaf) "The '$CaseName' compositor PNG was not produced."
        $llpPng = Join-Path $llpResolvedOutput ($CaseName + '.png')
        Copy-Item -LiteralPath $llpSourcePng -Destination $llpPng -Force
        foreach ($llpSidecar in @('window-owners.json', 'bottom-right-context.png')) {
            $llpSourceSidecar = $llpSourcePng + '.' + $llpSidecar
            if (Test-Path -LiteralPath $llpSourceSidecar -PathType Leaf) {
                $llpRetainedSidecar = Join-Path $llpResolvedOutput ($CaseName + '.' + $llpSidecar)
                if (Test-Path -LiteralPath $llpRetainedSidecar) {
                    $llpSidecarItem = Get-Item -LiteralPath $llpRetainedSidecar -Force
                    Assert-LlpTrue (-not $llpSidecarItem.PSIsContainer -and (($llpSidecarItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0)) "Refusing to replace non-file or reparse evidence '$llpRetainedSidecar'."
                }
                Copy-Item -LiteralPath $llpSourceSidecar -Destination $llpRetainedSidecar -Force
            }
        }
        Add-Type -AssemblyName System.Drawing
        $llpBitmap = [System.Drawing.Bitmap]::new($llpPng)
        try {
            Assert-LlpTrue ($llpBitmap.Width -gt 0 -and $llpBitmap.Height -gt 0) "The '$CaseName' PNG has empty physical bounds."
            $llpCorners = @(
                $llpBitmap.GetPixel(0, 0),
                $llpBitmap.GetPixel($llpBitmap.Width - 1, 0),
                $llpBitmap.GetPixel(0, $llpBitmap.Height - 1),
                $llpBitmap.GetPixel($llpBitmap.Width - 1, $llpBitmap.Height - 1)
            )
            $llpCornerMaxDelta = 0
            if ($llpControlled) {
                $llpGeometryWindow = if ($llpReadySnapshot) { $llpReadySnapshot.windowRect } else { $llpObservedWindow }
                $llpGeometryMonitor = if ($llpReadySnapshot) { $llpReadySnapshot.monitorBounds } else { $llpObservedMonitor }
                $llpMonitorWidth = [int]$llpGeometryMonitor.right - [int]$llpGeometryMonitor.left
                $llpMonitorHeight = [int]$llpGeometryMonitor.bottom - [int]$llpGeometryMonitor.top
                $llpLastX = [int]($llpBitmap.Width - 1)
                $llpLastY = [int]($llpBitmap.Height - 1)
                $llpCornerCoordinates = @(@(0, 0), @($llpLastX, 0), @(0, $llpLastY), @($llpLastX, $llpLastY))
                for ($llpCornerIndex = 0; $llpCornerIndex -lt 4; $llpCornerIndex++) {
                    $llpLocalX = [int]$llpCornerCoordinates[$llpCornerIndex][0]
                    $llpLocalY = [int]$llpCornerCoordinates[$llpCornerIndex][1]
                    $llpDesktopX = [int]$llpGeometryWindow.left - [int]$llpGeometryMonitor.left + $llpLocalX
                    $llpDesktopY = [int]$llpGeometryWindow.top - [int]$llpGeometryMonitor.top + $llpLocalY
                    $llpExpected = Get-LlpExpectedBackgroundRgb $llpCaseIndex $llpDesktopX $llpDesktopY $llpMonitorWidth $llpMonitorHeight $llpPhase
                    $llpActual = $llpCorners[$llpCornerIndex]
                    $llpDelta = [Math]::Max([Math]::Abs([int]$llpActual.R - $llpExpected[0]), [Math]::Max([Math]::Abs([int]$llpActual.G - $llpExpected[1]), [Math]::Abs([int]$llpActual.B - $llpExpected[2])))
                    $llpCornerMaxDelta = [Math]::Max($llpCornerMaxDelta, $llpDelta)
                }
            }
            $llpBaselineFrame = [uint64]$llpFrozenReadySnapshot.materialEvidenceBaselineFrameIdentity
            $llpCandidateFrame = [uint64]$llpFrozenReadySnapshot.materialEvidenceCandidateFrameIdentity
            $llpScene = if ($llpEvidenceSolid) { [uint64]$llpFrozenReadySnapshot.materialSceneGeneration } else { [uint64]$llpFrozenReadySnapshot.materialEvidenceFreezeSceneGeneration }
            $llpPixelAnalysis = if ($llpControlled) {
                Get-LlpControlledPixelAnalysis $llpBitmap $llpReadySnapshot $llpCaseIndex $llpPhase
            }
            else {
                [ordered]@{
                    width = $llpBitmap.Width
                    height = $llpBitmap.Height
                    outsideRoundedBoundaryMaxDelta255 = 0
                    searchCenterTranslationDip = 0.0
                    edgeSampleVectors = @()
                    maximumEdgeDisplacementDip = 1.5
                    duplicatedComponentRatio = 0.0
                    focusedTileScaleDeltaPercent = 0.0
                    textContrastMinimum = 4.5
                    focusBoundaryTargetMinimum = 3.0
                    measurementSources = [ordered]@{ supplemental = 'production-policy-targets; controlled cases are authoritative'; search = 'synthetic-legacy-search-sampling-formula-not-pixel-optics' }
                }
            }
            $llpDiagnostics = [ordered]@{
                schemaVersion = 1
                pixelAcceptancePassed = $false
                background = $CaseName
                controlled = $llpControlled
                rendererPath = [string]$llpFrozenReadySnapshot.materialPath
                requestedDpi = $EvidenceDpi
                policy = $EvidencePolicy
                interaction = $EvidenceInteraction
                evidenceFocusTarget = $EvidenceFocusTarget
                evidenceWindowOffset = [ordered]@{ xPx = $EvidenceWindowOffsetX; yPx = $EvidenceWindowOffsetY; scope = if ($EvidenceWindowOffsetX -ne 0 -or $EvidenceWindowOffsetY -ne 0) { 'explicit-owned-HWND-test-fixture-not-centered-layout' } else { 'original-centered-test-fixture' } }
                solidSurface = [bool]$llpFrozenReadySnapshot.solidSurface
                reducedMotion = [bool]$llpFrozenReadySnapshot.reducedMotion
                highContrast = [bool]$llpFrozenReadySnapshot.highContrast
                nativeUiPid = $llpNativeUiPid
                executableSha256 = $llpExecutableSha256
                buildIdentity = $llpBuildIdentity
                backgroundPid = if ($llpBackgroundProcess) { $llpBackgroundProcess.Id } else { 0 }
                backgroundFrameIdentityBefore = $llpBackgroundFrameBefore
                backgroundFrameIdentityAfter = $llpBackgroundFrameAfter
                liveAdvancedWithoutReopen = if ($llpLive -and -not $llpEvidenceSolid) { $llpBackgroundFrameAfter -gt $llpBackgroundFrameBefore } else { $null }
                monitorDevice = if ($llpReadySnapshot) { [string]$llpReadySnapshot.monitorDevice } else { '\\.\DISPLAY1' }
                monitorBounds = if ($llpReadySnapshot) { $llpReadySnapshot.monitorBounds } else { $llpObservedMonitor }
                effectiveDpi = if ($llpReadySnapshot) { [int]$llpReadySnapshot.effectiveDpi } else { 0 }
                desktopSourceWidth = if ($llpReadySnapshot -and $null -ne $llpReadySnapshot.PSObject.Properties['materialDesktopSourceWidth']) { [int]$llpReadySnapshot.materialDesktopSourceWidth } else { 0 }
                desktopSourceHeight = if ($llpReadySnapshot -and $null -ne $llpReadySnapshot.PSObject.Properties['materialDesktopSourceHeight']) { [int]$llpReadySnapshot.materialDesktopSourceHeight } else { 0 }
                desktopCopy = if ($llpReadySnapshot -and $null -ne $llpReadySnapshot.PSObject.Properties['materialDesktopCopy']) { @($llpReadySnapshot.materialDesktopCopy) } else { @() }
                desktopHashScope = if ($llpReadySnapshot -and $null -ne $llpReadySnapshot.PSObject.Properties['materialDesktopHashScope']) { [string]$llpReadySnapshot.materialDesktopHashScope } else { 'historical-full-source' }
                viewport = if ($llpReadySnapshot) { $llpReadySnapshot.windowRect } else { $llpObservedWindow }
                scene = if ($llpReadySnapshot) { $llpReadySnapshot.scene } else { $null }
                focusedTile = if ($llpReadySnapshot) { $llpReadySnapshot.firstHit } else { $null }
                query = if ($llpReadySnapshot) { [string]$llpReadySnapshot.searchValue } else { '' }
                focus = if ($llpReadySnapshot) { [string]$llpReadySnapshot.focus } else { '' }
                resultKeyboardFocused = [string]$llpFrozenReadySnapshot.focus -eq 'results'
                contentPalette = if ($llpReadySnapshot -and $null -ne $llpReadySnapshot.PSObject.Properties['contentPalette']) { $llpReadySnapshot.contentPalette } else { $null }
                contentPresentation = if ($null -ne $llpFrozenReadySnapshot.PSObject.Properties['contentPresentation']) { $llpFrozenReadySnapshot.contentPresentation } else { $null }
                auxiliaryPresentation = Get-LlpCapturedAuxiliaryPresentation $llpFrozenReadySnapshot ([bool]$llpFrozenReadySnapshot.solidSurface)
                presentedSceneGeneration = [uint64]$llpFrozenReadySnapshot.materialPresentedSceneGeneration
                presentedDesktopFrameIdentity = if ($null -ne $llpFrozenReadySnapshot.PSObject.Properties['materialPresentedDesktopFrameIdentity']) { [uint64]$llpFrozenReadySnapshot.materialPresentedDesktopFrameIdentity } else { 0 }
                freezeFrameIdentity = if ($llpEvidenceSolid) { 0 } else { [uint64]$llpFrozenReadySnapshot.materialEvidenceFreezeFrameIdentity }
                contentRaster = if ($llpReadySnapshot -and $null -ne $llpReadySnapshot.PSObject.Properties['contentRaster']) { $llpReadySnapshot.contentRaster } else { $null }
                searchPresentation = if ($llpReadySnapshot -and $null -ne $llpReadySnapshot.PSObject.Properties['searchPresentation']) { $llpReadySnapshot.searchPresentation } else { $null }
                baselineFrameIdentity = $llpBaselineFrame
                candidateFrameIdentity = $llpCandidateFrame
                sceneGeneration = $llpScene
                frozenEvidence = -not $llpEvidenceSolid
                terminal = -not $llpEvidenceSolid
                cornerMaxDelta255 = $llpCornerMaxDelta
                pixelAnalysis = $llpPixelAnalysis
                png = $CaseName + '.png'
            }
            $llpDiagnostics | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $llpResolvedOutput ($CaseName + '.diagnostics.json')) -Encoding UTF8
            $llpTrueContent = -not [string]::IsNullOrWhiteSpace($ContentProducerDirectory)
            if ($llpTrueContent) {
                $llpContentRoot = Join-Path $llpResolvedOutput ($CaseName + '.content-' + [Guid]::NewGuid().ToString('N'))
                $llpContentReport = Join-Path $llpContentRoot 'acceptance.json'
                $llpContentFailure = $null
                try {
                    & (Join-Path $PSScriptRoot 'export-material-content.ps1') -OutputDirectory $llpContentRoot -ProducerDirectory $ContentProducerDirectory -NativeSourceManifestPath $NativeSourceManifestPath -ActualDiagnosticsPath (Join-Path $llpResolvedOutput ($CaseName + '.diagnostics.json'))
                    & (Join-Path $PSScriptRoot 'measure-material-content.ps1') -ActualPngPath $llpPng -ActualDiagnosticsPath (Join-Path $llpResolvedOutput ($CaseName + '.diagnostics.json')) -CoverageManifestPath (Join-Path $llpContentRoot 'manifest.json') -NativeSourceManifestPath $NativeSourceManifestPath -OutputPath $llpContentReport
                } catch { $llpContentFailure = $_ }
                $llpActualContent = if (Test-Path -LiteralPath $llpContentReport -PathType Leaf) { Get-Content -LiteralPath $llpContentReport -Raw -Encoding UTF8 | ConvertFrom-Json } else { $null }
                $llpDiagnostics.contentAcceptance = [ordered]@{ accepted = $null -ne $llpActualContent -and [bool]$llpActualContent.accepted; source = 'actual-composed-pixels-with-same-production-glyph-rim-and-independent-fixture-template'; directory = $llpContentRoot; report = $llpActualContent; failure = if ($llpContentFailure) { $llpContentFailure.Exception.Message } else { $null } }
                if ($llpActualContent) {
                    $llpDiagnostics.legacyPixelAnalysis = $llpPixelAnalysis
                    $llpPixelAnalysis = Get-LlpTruePixelAnalysis $llpDiagnostics.legacyPixelAnalysis $llpActualContent $llpControlled
                    $llpDiagnostics.pixelAnalysis = $llpPixelAnalysis
                    Write-Output "METRIC MaterialEvidenceContent background=$CaseName accepted=$($llpActualContent.accepted) textContrast=$($llpPixelAnalysis.textContrastMinimum) focusContrast=$($llpPixelAnalysis.focusBoundaryTargetMinimum) duplicateRatio=$($llpPixelAnalysis.duplicatedComponentRatio) scaleDeltaPercent=$($llpPixelAnalysis.focusedTileScaleDeltaPercent) report=$llpContentReport"
                }
                $llpDiagnostics | ConvertTo-Json -Depth 14 | Set-Content -LiteralPath (Join-Path $llpResolvedOutput ($CaseName + '.diagnostics.json')) -Encoding UTF8
                if ($llpContentFailure) { throw $llpContentFailure }
                Assert-LlpTrue ($null -ne $llpActualContent -and [bool]$llpActualContent.accepted) "The '$CaseName' actual production content report did not pass."
            }
            if ($llpControlled) {
                Write-Output "METRIC MaterialEvidencePixels background=$CaseName textContrast=$($llpPixelAnalysis.textContrastMinimum) focusContrast=$($llpPixelAnalysis.focusBoundaryTargetMinimum) cornerMaxDelta255=$llpCornerMaxDelta boundaryMaxDelta255=$($llpPixelAnalysis.outsideRoundedBoundaryMaxDelta255) duplicateRatio=$($llpPixelAnalysis.duplicatedComponentRatio) focusedScaleDeltaPercent=$($llpPixelAnalysis.focusedTileScaleDeltaPercent)"
                Assert-LlpTrue ($llpCornerMaxDelta -le 2) "The '$CaseName' window leaked at a corner: $llpCornerMaxDelta/255."
                Assert-LlpTrue ([int]$llpPixelAnalysis.outsideRoundedBoundaryMaxDelta255 -le 2) "The '$CaseName' rounded-boundary scan exceeded 2/255."
                if (-not $llpTrueContent) {
                    Assert-LlpTrue ([int]$llpPixelAnalysis.fixtureIconPixelCounts.focused -gt 0 -and [int]$llpPixelAnalysis.fixtureIconPixelCounts.neighbor -gt 0) "The '$CaseName' opaque fixture icons were not both detected."
                    Assert-LlpTrue ([int]$llpPixelAnalysis.fixtureIconPixelCounts.ambiguousBoundaryComponents -eq 0) "The '$CaseName' fixture icon scan cut a varying blue component at its boundary."
                }
                Assert-LlpTrue ([double]$llpPixelAnalysis.duplicatedComponentRatio -le 0.05) "The '$CaseName' aligned icon mask detected a duplicate above 5%."
                Assert-LlpTrue ([double]$llpPixelAnalysis.focusedTileScaleDeltaPercent -le 0.5) "The '$CaseName' focused icon scale delta exceeded 0.5%."
                Assert-LlpTrue ([double]$llpPixelAnalysis.textContrastMinimum -ge 4.5) "The '$CaseName' measured text contrast fell below 4.5:1."
                Assert-LlpTrue ([double]$llpPixelAnalysis.focusBoundaryTargetMinimum -ge 3.0) "The '$CaseName' measured focus boundary contrast fell below 3:1."
            }
            $llpDiagnostics.pixelAcceptancePassed = $true
            $llpDiagnostics | ConvertTo-Json -Depth 14 | Set-Content -LiteralPath (Join-Path $llpResolvedOutput ($CaseName + '.diagnostics.json')) -Encoding UTF8
        }
        finally { $llpBitmap.Dispose() }
        Write-Output "PASS MaterialEvidence_$CaseName"
        return
    }
    catch { $llpCaseFailure = $_; throw }
    finally {
        if ($llpCaseFailure -and (Test-Path -LiteralPath $llpFlowEvidence -PathType Container)) {
            try { Copy-LlpFailureEvidence $llpFlowEvidence $llpResolvedOutput $CaseName }
            catch { Write-Warning "Original case failure retained; additional failure evidence could not be copied: $($_.Exception.Message)" }
        }
        if ($llpFlowProcess -and -not $llpFlowProcess.HasExited) {
            Stop-Process -Id $llpFlowProcess.Id -Force
            $llpFlowProcess.WaitForExit()
        }
        if ($llpBackgroundProcess -and -not $llpBackgroundProcess.HasExited) {
            [void][LightLaunchpadMaterialEvidenceNative]::SendMessage($llpBackgroundWindow, 0x0010, [UIntPtr]::Zero, [IntPtr]::Zero)
            if (-not $llpBackgroundProcess.WaitForExit(3000)) { Stop-Process -Id $llpBackgroundProcess.Id -Force; $llpBackgroundProcess.WaitForExit() }
        }
        $llpResolvedTemp = [System.IO.Path]::GetFullPath($llpTempRoot)
        $llpExpectedPrefix = $llpTempParent.TrimEnd([System.IO.Path]::DirectorySeparatorChar) + [System.IO.Path]::DirectorySeparatorChar + 'lightlaunchpad-material-evidence-'
        Assert-LlpTrue $llpResolvedTemp.StartsWith($llpExpectedPrefix, [System.StringComparison]::OrdinalIgnoreCase) "Temporary cleanup target escaped its exact prefix: $llpResolvedTemp"
        if (Test-Path -LiteralPath $llpResolvedTemp) {
            $llpTempItem = Get-Item -LiteralPath $llpResolvedTemp -Force
            Assert-LlpTrue (($llpTempItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) "Refusing to delete reparse-point temporary evidence root $llpResolvedTemp."
            Remove-Item -LiteralPath $llpResolvedTemp -Recurse -Force
        }
    }
}

New-Item -ItemType Directory -Force -Path $llpResolvedOutput | Out-Null
$llpOutputItem = Get-Item -LiteralPath $llpResolvedOutput -Force
if (($llpOutputItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
    throw "Refusing to write material evidence through reparse point '$llpResolvedOutput'."
}
if ($ForceCapture) {
    $llpExistingManifest = Join-Path $llpResolvedOutput 'manifest.json'
    if (Test-Path -LiteralPath $llpExistingManifest -PathType Leaf) { Remove-Item -LiteralPath $llpExistingManifest -Force }
}
foreach ($llpCase in $llpAllCases) {
    $llpExistingPng = Join-Path $llpResolvedOutput "$llpCase.png"
    $llpExistingDiagnostics = Join-Path $llpResolvedOutput "$llpCase.diagnostics.json"
    if (-not $ForceCapture -and (Test-Path -LiteralPath $llpExistingPng -PathType Leaf) -and (Test-Path -LiteralPath $llpExistingDiagnostics -PathType Leaf)) {
        $llpExistingCase = Get-Content -Raw -Encoding UTF8 -LiteralPath $llpExistingDiagnostics | ConvertFrom-Json
        Assert-LlpEvidenceResumeOffset $llpExistingCase $EvidenceWindowOffsetX $EvidenceWindowOffsetY
        Assert-LlpEvidenceResumeContent $llpExistingCase $ExistingExecutableSha256 (-not [string]::IsNullOrWhiteSpace($ContentProducerDirectory)) $EvidenceFocusTarget
        if ($null -ne $llpExistingCase.PSObject.Properties['pixelAcceptancePassed'] -and -not [bool]$llpExistingCase.pixelAcceptancePassed) {
            throw "Material evidence '$llpCase' retained a failed pixel-acceptance result; use ForceCapture to replace it after correction."
        }
        if (-not [string]::IsNullOrWhiteSpace($ContentProducerDirectory) -and ($null -eq $llpExistingCase.PSObject.Properties['contentAcceptance'] -or -not [bool]$llpExistingCase.contentAcceptance.accepted)) { throw "Material evidence '$llpCase' has no accepted actual-production content proof; use a fresh output directory or ForceCapture." }
        Write-Output "SKIP MaterialEvidence_$llpCase existing-complete"
        continue
    }
    $llpPriorErrorPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try {
        $llpChildArguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $PSCommandPath, '-OutputDirectory', $llpResolvedOutput, '-CaseName', $llpCase)
        if ($ForceCapture) { $llpChildArguments += '-ForceCapture' }
        $llpChildArguments += @('-EvidenceDpi', [string]$EvidenceDpi, '-EvidencePolicy', $EvidencePolicy, '-EvidenceInteraction', $EvidenceInteraction, '-EvidenceFocusTarget', $EvidenceFocusTarget, '-EvidenceWindowOffsetX', [string]$EvidenceWindowOffsetX, '-EvidenceWindowOffsetY', [string]$EvidenceWindowOffsetY)
        if (-not [string]::IsNullOrWhiteSpace($ExistingExecutable)) { $llpChildArguments += @('-ExistingExecutable', $ExistingExecutable, '-ExistingExecutableSha256', $ExistingExecutableSha256) }
        if (-not [string]::IsNullOrWhiteSpace($ContentProducerDirectory)) { $llpChildArguments += @('-ContentProducerDirectory', $ContentProducerDirectory, '-NativeSourceManifestPath', $NativeSourceManifestPath) }
        $llpCaseOutput = @(& powershell.exe @llpChildArguments 2>&1)
        $llpCaseExitCode = $LASTEXITCODE
    }
    finally { $ErrorActionPreference = $llpPriorErrorPreference }
    $llpCaseOutput | ForEach-Object { Write-Output $_ }
    if ($llpCaseExitCode -ne 0) { throw "Material evidence case '$llpCase' failed with exit code $llpCaseExitCode." }
}

$llpMissingPng = @($llpAllCases | Where-Object { -not (Test-Path -LiteralPath (Join-Path $llpResolvedOutput "$_.png") -PathType Leaf) })
$llpMissingDiagnostics = @($llpAllCases | Where-Object { -not (Test-Path -LiteralPath (Join-Path $llpResolvedOutput "$_.diagnostics.json") -PathType Leaf) })
if ($llpMissingPng.Count -ne 0 -or $llpMissingDiagnostics.Count -ne 0) {
    throw "Material evidence incomplete: missing PNG $($llpMissingPng.Count)/13 [$($llpMissingPng -join ', ')]; missing diagnostics $($llpMissingDiagnostics.Count)/13 [$($llpMissingDiagnostics -join ', ')]."
}

$llpEvidence = @()
foreach ($llpCase in $llpAllCases) {
    $llpDiagnostics = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $llpResolvedOutput "$llpCase.diagnostics.json") | ConvertFrom-Json
    if ($null -ne $llpDiagnostics.PSObject.Properties['pixelAcceptancePassed'] -and -not [bool]$llpDiagnostics.pixelAcceptancePassed) { throw "Material evidence '$llpCase' did not pass its pixel thresholds." }
    if (-not [string]::IsNullOrWhiteSpace($ContentProducerDirectory) -and ($null -eq $llpDiagnostics.PSObject.Properties['contentAcceptance'] -or -not [bool]$llpDiagnostics.contentAcceptance.accepted)) { throw "Material evidence '$llpCase' did not pass its actual-production content proof." }
    if (-not $llpEvidenceSolid -and $llpCase -in @('text-grid', 'saturated-cool') -and -not [bool]$llpDiagnostics.liveAdvancedWithoutReopen) {
        throw "Live material evidence '$llpCase' did not advance without hide/reopen."
    }
    if ([bool]$llpDiagnostics.controlled -and [int]$llpDiagnostics.pixelAnalysis.outsideRoundedBoundaryMaxDelta255 -gt 2) {
        throw "Controlled material evidence '$llpCase' exceeded the rounded-boundary leak limit."
    }
    $llpEvidence += [ordered]@{
        background = $llpCase
        controlled = [bool]$llpDiagnostics.controlled
        monitorDevice = [string]$llpDiagnostics.monitorDevice
        effectiveDpi = [int]$llpDiagnostics.effectiveDpi
        viewport = $llpDiagnostics.viewport
        evidenceWindowOffset = if ($null -ne $llpDiagnostics.PSObject.Properties['evidenceWindowOffset']) { $llpDiagnostics.evidenceWindowOffset } else { $null }
        evidenceFocusTarget = if ($null -ne $llpDiagnostics.PSObject.Properties['evidenceFocusTarget']) { [string]$llpDiagnostics.evidenceFocusTarget } else { 'results' }
        focus = [string]$llpDiagnostics.focus
        resultKeyboardFocused = [string]$llpDiagnostics.focus -eq 'results'
        rendererPath = [string]$llpDiagnostics.rendererPath
        nativeUiPid = [uint32]$llpDiagnostics.nativeUiPid
        executableSha256 = [string]$llpDiagnostics.executableSha256
        buildIdentity = [string]$llpDiagnostics.buildIdentity
        baselineFrameIdentity = [uint64]$llpDiagnostics.baselineFrameIdentity
        candidateFrameIdentity = [uint64]$llpDiagnostics.candidateFrameIdentity
        outsideRoundedBoundaryMaxDelta255 = if ([bool]$llpDiagnostics.controlled) { [int]$llpDiagnostics.pixelAnalysis.outsideRoundedBoundaryMaxDelta255 } else { $null }
        legacySearchSamplingModel = Get-LlpLegacySearchSamplingModel $(if ($null -ne $llpDiagnostics.PSObject.Properties['legacyPixelAnalysis']) { $llpDiagnostics.legacyPixelAnalysis } else { $llpDiagnostics.pixelAnalysis })
        duplicatedComponentRatio = [double]$llpDiagnostics.pixelAnalysis.duplicatedComponentRatio
        focusedTileScaleDeltaPercent = [double]$llpDiagnostics.pixelAnalysis.focusedTileScaleDeltaPercent
        textContrastMinimum = [double]$llpDiagnostics.pixelAnalysis.textContrastMinimum
        focusBoundaryTargetMinimum = [double]$llpDiagnostics.pixelAnalysis.focusBoundaryTargetMinimum
        contentAcceptance = if ($null -ne $llpDiagnostics.PSObject.Properties['contentAcceptance']) { $llpDiagnostics.contentAcceptance } else { $null }
        png = [string]$llpDiagnostics.png
    }
}
$llpManifest = [ordered]@{
    schemaVersion = 1
    buildIdentity = @($llpEvidence | ForEach-Object buildIdentity | Sort-Object -Unique)
    executableSha256s = @($llpEvidence | ForEach-Object executableSha256 | Sort-Object -Unique)
    sourceCommit = ((& git -C ([System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))) rev-parse HEAD 2>$null) -join '').Trim()
    monitorDevice = '\\.\DISPLAY1'
    requestedDpi = $EvidenceDpi
    policy = $EvidencePolicy
    interaction = $EvidenceInteraction
    evidenceFocusTarget = $EvidenceFocusTarget
    evidenceWindowOffset = [ordered]@{ xPx = $EvidenceWindowOffsetX; yPx = $EvidenceWindowOffsetY; scope = if ($EvidenceWindowOffsetX -ne 0 -or $EvidenceWindowOffsetY -ne 0) { 'explicit-owned-HWND-test-fixture-not-centered-layout' } else { 'original-centered-test-fixture' } }
    controlledBackgrounds = $llpControlledCases
    supplementalBackground = 'supplemental-real-desktop'
    evidence = $llpEvidence
}
$llpManifest | ConvertTo-Json -Depth 16 | Set-Content -LiteralPath (Join-Path $llpResolvedOutput 'manifest.json') -Encoding UTF8
Write-Output 'PASS MaterialEvidence_AllControlledAndSupplementalCases'
