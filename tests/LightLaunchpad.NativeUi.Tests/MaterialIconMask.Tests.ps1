param([string]$ActualEvidenceDirectory = '')
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$llpRepoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpCaptureScript = Join-Path $llpRepoRoot 'tools\capture-material-evidence.ps1'
$llpTokens = $null
$llpParseErrors = $null
$llpTree = [Management.Automation.Language.Parser]::ParseFile($llpCaptureScript, [ref]$llpTokens, [ref]$llpParseErrors)
if ($llpParseErrors.Count) { throw ($llpParseErrors | Out-String) }
foreach ($llpFunctionName in @('Get-LlpIconMask', 'Get-LlpIconComparison')) {
    $llpFunction = $llpTree.FindAll({ param($llpNode) $llpNode -is [Management.Automation.Language.FunctionDefinitionAst] -and $llpNode.Name -eq $llpFunctionName }, $true) | Select-Object -First 1
    if ($null -eq $llpFunction) { throw "Missing the actual capture analysis function $llpFunctionName." }
    . ([scriptblock]::Create($llpFunction.Extent.Text))
}
function Test-LlpIconAcceptance([object]$Metrics) {
    return $Metrics.focusedPixelCount -gt 0 -and $Metrics.neighborPixelCount -gt 0 -and $Metrics.ambiguousBoundaryComponents -eq 0 -and $Metrics.duplicatedComponentRatio -le 0.05 -and $Metrics.focusedTileScaleDeltaPercent -le 0.5
}
function Draw-LlpFixtureIcon([Drawing.Bitmap]$Bitmap, [int]$TileLeft, [int]$Shift, [int]$BlueWidth, [int]$DuplicateOffset) {
    $llpOffsets = if ($DuplicateOffset -gt 0) { @(0, $DuplicateOffset) } else { @($Shift) }
    $llpGraphics = [Drawing.Graphics]::FromImage($Bitmap)
    try { foreach ($llpOffset in $llpOffsets) { $llpGraphics.FillRectangle([Drawing.Brushes]::White, $TileLeft + 53 + $llpOffset, 18, 86, 64) } }
    finally { $llpGraphics.Dispose() }
    foreach ($llpOffset in $llpOffsets) {
        for ($llpY = 0; $llpY -lt 46; ++$llpY) {
            $llpBlue = [Drawing.Color]::FromArgb(5 + [int][Math]::Floor($llpY / 4.0), 95 + $llpY, 180 + $llpY)
            for ($llpX = 0; $llpX -lt $BlueWidth; ++$llpX) { $Bitmap.SetPixel($TileLeft + 79 + $llpOffset + $llpX, 26 + $llpY, $llpBlue) }
        }
    }
}
function Measure-LlpFixture([Drawing.Color]$NeighborBackground, [string]$Mutation) {
    $llpBitmap = [Drawing.Bitmap]::new(408, 192)
    $llpGraphics = [Drawing.Graphics]::FromImage($llpBitmap)
    $llpBackgroundBrush = [Drawing.SolidBrush]::new($NeighborBackground)
    try {
        $llpGraphics.Clear([Drawing.Color]::FromArgb(60, 60, 60))
        $llpGraphics.FillRectangle($llpBackgroundBrush, 216, 0, 192, 192)
    }
    finally { $llpGraphics.Dispose(); $llpBackgroundBrush.Dispose() }
    try {
        if ($Mutation -ne 'missing') { Draw-LlpFixtureIcon $llpBitmap 0 $(if ($Mutation -eq 'shifted') { 3 } else { 0 }) $(if ($Mutation -eq 'scaled') { 35 } else { 34 }) $(if ($Mutation -eq 'duplicate') { 14 } elseif ($Mutation -eq 'boundary-duplicate') { 49 } else { 0 }) }
        Draw-LlpFixtureIcon $llpBitmap 216 0 34 0
        return Get-LlpIconComparison $llpBitmap 0 0 192 24 144
    }
    finally { $llpBitmap.Dispose() }
}
foreach ($llpBackground in @([Drawing.Color]::FromArgb(60, 60, 60), [Drawing.Color]::FromArgb(235, 238, 244), [Drawing.Color]::FromArgb(18, 120, 210), [Drawing.Color]::FromArgb(5, 95, 180))) {
    $llpSame = Measure-LlpFixture $llpBackground 'same'
    if (-not (Test-LlpIconAcceptance $llpSame)) { throw "Identical opaque icons on different backgrounds failed: $($llpSame | ConvertTo-Json -Compress)." }
}
foreach ($llpMutation in @('shifted', 'duplicate', 'boundary-duplicate', 'scaled', 'missing')) {
    $llpChanged = Measure-LlpFixture ([Drawing.Color]::FromArgb(235, 238, 244)) $llpMutation
    if (Test-LlpIconAcceptance $llpChanged) { throw "The actual $llpMutation bitmap mutation escaped the unchanged icon thresholds." }
    Write-Output "METRIC MaterialIconMask mutation=$llpMutation measurements=$($llpChanged | ConvertTo-Json -Compress)"
}
if (-not [string]::IsNullOrWhiteSpace($ActualEvidenceDirectory)) {
    $llpActualRoot = (Resolve-Path -LiteralPath $ActualEvidenceDirectory).ProviderPath
    $llpActual = Get-Content -LiteralPath (Join-Path $llpActualRoot 'light-flat.diagnostics.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $llpActualBitmap = [Drawing.Bitmap]::new((Join-Path $llpActualRoot 'light-flat.png'))
    try { $llpActualMetrics = Get-LlpIconComparison $llpActualBitmap ([int]$llpActual.focusedTile.left) ([int]$llpActual.focusedTile.top) ([int]$llpActual.focusedTile.right - [int]$llpActual.focusedTile.left) ([int]$llpActual.scene.gapPx) ([int]$llpActual.effectiveDpi) }
    finally { $llpActualBitmap.Dispose() }
    if (-not (Test-LlpIconAcceptance $llpActualMetrics)) { throw "Retained composed PNG icon measurements failed: $($llpActualMetrics | ConvertTo-Json -Compress)." }
    Write-Output "METRIC MaterialIconMask retainedPng=$($llpActualMetrics | ConvertTo-Json -Compress) retainedAcceptanceUnchanged=$($llpActual.pixelAcceptancePassed)"
}
'PASS MaterialIconMask_BackgroundIndependenceAndMutationRejection'
