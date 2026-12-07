param([Parameter(Mandatory = $true)][string]$EvidencePath)

$ErrorActionPreference = 'Stop'
$llpEvidence = Get-Content -LiteralPath $EvidencePath -Raw -Encoding UTF8 | ConvertFrom-Json
if ($llpEvidence.rendererEvidenceMode -isnot [bool] -or $llpEvidence.rendererEvidenceMode) {
    throw 'Release performance must use the production renderer lifecycle, not ownership/freeze evidence mode.'
}
function Read-Metric {
    param([string]$Name)
    $llpProperty = $llpEvidence.PSObject.Properties[$Name]
    if ($null -eq $llpProperty -or $null -eq $llpProperty.Value -or $llpProperty.Value -is [bool]) {
        throw "Performance evidence is missing numeric $Name."
    }
    $llpNumber = 0.0
    if (-not [double]::TryParse([string]$llpProperty.Value, [Globalization.NumberStyles]::Float, [Globalization.CultureInfo]::InvariantCulture, [ref]$llpNumber) -or
        [double]::IsNaN($llpNumber) -or [double]::IsInfinity($llpNumber) -or $llpNumber -lt 0) {
        throw "Performance evidence contains invalid $Name."
    }
    return $llpNumber
}
foreach ($llpCount in @{ warmOpenCount = 30; interactionFrameCount = 600; focusChangeCount = 20 }.GetEnumerator()) {
    if ((Read-Metric $llpCount.Key) -lt $llpCount.Value) { throw "Insufficient $($llpCount.Key) samples." }
}
if ((Read-Metric 'hiddenObservationMilliseconds') -lt 2000) { throw 'Hidden idle observation must last at least two seconds.' }
if ([string]$llpEvidence.executableSha256 -notmatch '^[a-fA-F0-9]{64}$' -or
    [string]$llpEvidence.buildIdentity -cne 'development:spotlightflowtest' -or
    [string]$llpEvidence.output -cne '\\.\DISPLAY1' -or [string]::IsNullOrWhiteSpace([string]$llpEvidence.adapter)) {
    throw 'Performance evidence omitted the measured executable/build/adapter/output identity.'
}
foreach ($llpBudget in @{
    hotkeyToInputReadyP95Ms = 180; interactionFrameP95Ms = 16.7
    focusFeedbackP95Ms = 50; hiddenCpuPercent = 1
    hiddenPrivateBytes = 15MB; coldHiddenPrivateBytes = 15MB
    initialHiddenPrivateBytes = 15MB; warmHiddenPrivateMaxBytes = 15MB
}.GetEnumerator()) {
    $llpMeasured = Read-Metric $llpBudget.Key
    if (($llpBudget.Key -like '*Private*Bytes' -and $llpMeasured -le 0) -or $llpMeasured -gt $llpBudget.Value) {
        throw "Release budget exceeded: $($llpBudget.Key)=$llpMeasured; limit=$($llpBudget.Value). Private Bytes are absolute ownership, not growth or Working Set."
    }
}
if ($null -eq $llpEvidence.warmHiddenPrivateBytes -or @($llpEvidence.warmHiddenPrivateBytes).Count -lt (Read-Metric 'warmOpenCount')) {
    throw 'Performance evidence omitted warm hidden Private Bytes samples.'
}
if ([double](($llpEvidence.warmHiddenPrivateBytes | Measure-Object -Maximum).Maximum) -ne (Read-Metric 'warmHiddenPrivateMaxBytes')) {
    throw 'Warm hidden maximum does not match its recorded samples.'
}
foreach ($llpSample in @($llpEvidence.warmHiddenPrivateBytes)) {
    if ($null -eq $llpSample -or $llpSample -is [bool] -or [double]$llpSample -le 0 -or
        [double]::IsNaN([double]$llpSample) -or [double]::IsInfinity([double]$llpSample) -or [double]$llpSample -gt 15MB) {
        throw 'A warm hidden absolute Private Bytes sample exceeds the release budget or is invalid.'
    }
}
foreach ($llpCounter in @('hiddenPresentedFrames', 'hiddenAcquiredFrames')) {
    if ((Read-Metric ($llpCounter + 'Before')) -ne (Read-Metric ($llpCounter + 'After'))) {
        throw "Hidden renderer advanced $llpCounter."
    }
}
$llpVisibleBytes = Read-Metric 'visiblePrivateBytes'
if ($llpVisibleBytes -le 0 -or (Read-Metric 'hiddenPrivateBytes') -le 0) { throw 'Private Bytes must be measured, not zero-filled.' }
Write-Output "PASS ReleasePerformance_AbsolutePrivateBytesAndLatency visiblePrivateBytes=$llpVisibleBytes"
