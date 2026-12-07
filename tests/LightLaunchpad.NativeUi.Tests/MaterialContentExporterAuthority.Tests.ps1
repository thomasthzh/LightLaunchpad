#Requires -Version 5.1
<#
.SYNOPSIS
Checks the real content exporter's glass authority and host-solid refusal.
.DESCRIPTION
Runs the supplied compiled producer against unchanged actual HWND diagnostics.
Every invocation uses a fresh output directory. This is not solid visual
acceptance: host Direct2D/GDI coverage is not implemented by the material ABI.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][ValidateNotNullOrEmpty()][string]$ProducerDirectory,
    [Parameter(Mandatory = $true)][ValidateNotNullOrEmpty()][string]$OpaqueDiagnosticsPath,
    [Parameter(Mandatory = $true)][ValidateNotNullOrEmpty()][string]$HighContrastDiagnosticsPath,
    [Parameter(Mandatory = $true)][ValidateNotNullOrEmpty()][string]$NormalDiagnosticsPath,
    [Parameter(Mandatory = $true)][ValidateNotNullOrEmpty()][string]$EvidenceDirectory
)
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest

function Resolve-LlpAuthorityFile([string]$Path) {
    $llpItem = Get-Item -LiteralPath $Path -Force
    if ($llpItem.PSIsContainer -or ($llpItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
        throw "Authority input must be an ordinary file: $Path."
    }
    return $llpItem.FullName
}

$llpProducerRoot = (Resolve-Path -LiteralPath $ProducerDirectory).ProviderPath
$llpProducerItem = Get-Item -LiteralPath $llpProducerRoot -Force
if (-not $llpProducerItem.PSIsContainer -or ($llpProducerItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'ProducerDirectory must be an ordinary directory.'
}
$llpExporterPath = Resolve-LlpAuthorityFile (Join-Path $llpProducerRoot 'MaterialContentExporter.exe')
$llpFixturePath = Resolve-LlpAuthorityFile (Join-Path $llpProducerRoot 'LaunchProbeTarget.exe')
$llpExporterSha = (Get-FileHash -LiteralPath $llpExporterPath -Algorithm SHA256).Hash
$llpEvidenceRoot = [IO.Path]::GetFullPath($EvidenceDirectory)
if (Test-Path -LiteralPath $llpEvidenceRoot) { throw 'Authority regression requires a fresh evidence directory.' }
$llpEvidenceParent = Get-Item -LiteralPath (Split-Path -Parent $llpEvidenceRoot) -Force
if (-not $llpEvidenceParent.PSIsContainer -or ($llpEvidenceParent.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Authority evidence parent must be an existing ordinary directory.'
}
[void](New-Item -ItemType Directory -Path $llpEvidenceRoot)

$llpCases = @(
    [pscustomobject]@{ name = 'opaque'; path = $OpaqueDiagnosticsPath; solid = $true; highContrast = $false },
    [pscustomobject]@{ name = 'high-contrast'; path = $HighContrastDiagnosticsPath; solid = $true; highContrast = $true },
    [pscustomobject]@{ name = 'normal'; path = $NormalDiagnosticsPath; solid = $false; highContrast = $false }
)
$llpResults = [Collections.Generic.List[object]]::new()
$llpFailures = [Collections.Generic.List[string]]::new()
foreach ($llpCase in $llpCases) {
    $llpDiagnosticsPath = Resolve-LlpAuthorityFile $llpCase.path
    $llpCapture = Get-Content -LiteralPath $llpDiagnosticsPath -Raw -Encoding UTF8 | ConvertFrom-Json
    if ($llpCapture.solidSurface -isnot [bool] -or $llpCapture.highContrast -isnot [bool] -or
        $llpCapture.solidSurface -ne $llpCase.solid -or $llpCapture.highContrast -ne $llpCase.highContrast -or
        [string]$llpCapture.query -cne 'Flow' -or [string]$llpCapture.executableSha256 -notmatch '^[A-Fa-f0-9]{64}$') {
        throw "The $($llpCase.name) fixture is not unchanged actual diagnostics for its stated policy."
    }
    $llpCaseDirectory = Join-Path $llpEvidenceRoot $llpCase.name
    [void](New-Item -ItemType Directory -Path $llpCaseDirectory)
    $llpStdoutPath = Join-Path $llpCaseDirectory 'stdout.log'
    $llpStderrPath = Join-Path $llpCaseDirectory 'stderr.log'
    $llpArguments = @($llpDiagnosticsPath, $llpCaseDirectory, $llpFixturePath) | ForEach-Object { '"' + $_.Replace('"', '\"') + '"' }
    $llpProcess = Start-Process -FilePath $llpExporterPath -ArgumentList $llpArguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $llpStdoutPath -RedirectStandardError $llpStderrPath
    try {
        # Keep the owned handle while a fast refusal exits (also on WinPS 5.1).
        $llpOwnedHandle = $llpProcess.Handle
        if ($llpOwnedHandle -eq [IntPtr]::Zero) { throw 'Exporter did not expose its owned process handle.' }
        if (-not $llpProcess.WaitForExit(30000)) { throw 'Actual content exporter exceeded 30 seconds.' }
        $llpProcess.WaitForExit()
        $llpProcess.Refresh()
        $llpExitCode = $llpProcess.ExitCode
        if ($null -eq $llpExitCode) { throw 'Actual exporter exit code is unavailable.' }
    } finally {
        if (-not $llpProcess.HasExited) { Stop-Process -Id $llpProcess.Id -Force; $llpProcess.WaitForExit() }
        $llpProcess.Dispose()
    }
    $llpStderr = [IO.File]::ReadAllText($llpStderrPath)
    $llpPixelOutputs = @(Get-ChildItem -LiteralPath $llpCaseDirectory -File | Where-Object { $_.Extension -eq '.bgra' })
    $llpMetadataPath = Join-Path $llpCaseDirectory 'native-export.json'
    if ($llpCase.solid) {
        $llpAccepted = $llpExitCode -ne 0 -and $llpStderr.Contains('HostSolidCoverageUnavailable') -and
            $llpPixelOutputs.Count -eq 0 -and -not (Test-Path -LiteralPath $llpMetadataPath)
        if (-not $llpAccepted) {
            $llpFailures.Add("$($llpCase.name) must refuse HostSolidCoverageUnavailable before writing coverage; exit=$llpExitCode bgra=$($llpPixelOutputs.Count).")
        }
    } else {
        $llpWidth = [int]$llpCapture.viewport.right - [int]$llpCapture.viewport.left
        $llpHeight = [int]$llpCapture.viewport.bottom - [int]$llpCapture.viewport.top
        $llpIconSize = [int]$llpCapture.contentRaster.iconSizePx
        if ($llpWidth -le 0 -or $llpHeight -le 0 -or $llpIconSize -le 0) { throw 'Actual normal fixture has invalid physical dimensions.' }
        $llpAccepted = $llpExitCode -eq 0 -and -not $llpStderr.Contains('HostSolidCoverageUnavailable') -and
            $llpPixelOutputs.Count -eq 3 -and (Test-Path -LiteralPath $llpMetadataPath -PathType Leaf)
        foreach ($llpOutput in @(
            @{ name = 'content.bgra'; bytes = [long]$llpWidth * $llpHeight * 4 },
            @{ name = 'overlay.bgra'; bytes = [long]$llpWidth * $llpHeight * 4 },
            @{ name = 'fixture-icon.bgra'; bytes = [long]$llpIconSize * $llpIconSize * 4 }
        )) {
            $llpOutputPath = Join-Path $llpCaseDirectory $llpOutput.name
            if (-not (Test-Path -LiteralPath $llpOutputPath -PathType Leaf) -or (Get-Item -LiteralPath $llpOutputPath).Length -ne $llpOutput.bytes) { $llpAccepted = $false }
        }
        if ($llpAccepted) {
            $llpNativeExport = Get-Content -LiteralPath $llpMetadataPath -Raw -Encoding UTF8 | ConvertFrom-Json
            $llpAccepted = [int]$llpNativeExport.width -eq $llpWidth -and [int]$llpNativeExport.height -eq $llpHeight -and
                $llpNativeExport.contentAbi -ceq 'LLP_MaterialRenderSceneContentPixelsWithInk' -and
                $llpNativeExport.overlayAbi -ceq 'LLP_MaterialRenderSceneOverlayPixelsWithInk'
        }
        if (-not $llpAccepted) { $llpFailures.Add("Normal glass authority must still export complete actual material content; exit=$llpExitCode bgra=$($llpPixelOutputs.Count).") }
    }
    $llpResults.Add([ordered]@{
        name = $llpCase.name; accepted = $llpAccepted; exitCode = $llpExitCode
        diagnosticsPath = $llpDiagnosticsPath; diagnosticsSha256 = (Get-FileHash -LiteralPath $llpDiagnosticsPath -Algorithm SHA256).Hash
        actualNativeUiSha256 = $llpCapture.executableSha256; bgraCount = $llpPixelOutputs.Count
        errorMarkerObserved = $llpStderr.Contains('HostSolidCoverageUnavailable')
    })
    Write-Output "$(if ($llpAccepted) { 'PASS' } else { 'FAIL' }) MaterialContentExporterAuthority_$($llpCase.name) exit=$llpExitCode bgra=$($llpPixelOutputs.Count)"
}
[ordered]@{ exporterPath = $llpExporterPath; exporterSha256 = $llpExporterSha; cases = $llpResults.ToArray(); failures = $llpFailures.ToArray(); accepted = $llpFailures.Count -eq 0 } |
    ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'authority-results.json') -Encoding UTF8
if ($llpFailures.Count -gt 0) { throw ($llpFailures -join ' ') }
Write-Output 'PASS MaterialContentExporterAuthority_ActualExeRejectsBothHostSolidPoliciesAndPreservesGlass cases=3'
