param(
    [string]$Version = "",
    [ValidatePattern('^\d+\.\d+\.\d+$')]
    [string]$ProductVersion = "1.11.0",
    [string]$OutputRoot = "release",
    [ValidateSet('win-x64')][string]$Runtime = "win-x64",
    [switch]$Development
)

$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot

if (-not [string]::IsNullOrWhiteSpace($Version)) {
    $legacyVersion = $Version.Trim().TrimStart('V', 'v')
    if ($legacyVersion -match '^\d+\.\d+$') {
        $legacyVersion += '.0'
    }
    if ($legacyVersion -notmatch '^\d+\.\d+\.\d+$') {
        throw "Version '$Version' is not a semantic product version."
    }
    $ProductVersion = $legacyVersion
}

$buildCommit = ((& git -C $repoRoot rev-parse --short=12 HEAD) -join '').Trim()
if ($LASTEXITCODE -ne 0 -or [string]::IsNullOrWhiteSpace($buildCommit)) {
    throw 'Unable to resolve the package build commit.'
}
$status = ((& git -C $repoRoot status --short --untracked-files=all) -join [Environment]::NewLine).Trim()
if ($LASTEXITCODE -ne 0) {
    throw 'Unable to determine whether the package source is dirty.'
}
$isDirty = -not [string]::IsNullOrWhiteSpace($status)
if ($isDirty -and -not $Development) {
    throw 'Refusing to create a stable package from a dirty repository. Re-run with -Development for an explicitly labeled development package.'
}
if (-not $Development) {
    # Fail closed until LLP-016 binds all acceptance evidence to the Stable
    # candidate (including actual IME, workload/pixel mutation proofs and memory).
    # There is deliberately no override that converts a candidate into a release.
    throw 'Stable packaging is disabled until LLP-016 candidate-bound production acceptance is complete. Use -Development only for a labeled test candidate.'
}

$buildChannel = if ($Development) { 'Development' } else { 'Stable' }
$Version = if ($Development) {
    "$ProductVersion-dev+$buildCommit" + $(if ($isDirty) { '.dirty' } else { '' })
}
else {
    $ProductVersion
}

$releaseRoot = if ([System.IO.Path]::IsPathRooted($OutputRoot)) { $OutputRoot } else { Join-Path $repoRoot $OutputRoot }
$packageName = "LightLaunchpad-nativeui-$Runtime-$Version"
$packageRoot = Join-Path $releaseRoot $packageName
$zipPath = Join-Path $releaseRoot "$packageName.zip"

$releaseRootFull = [System.IO.Path]::GetFullPath($releaseRoot)
$packageRootFull = [System.IO.Path]::GetFullPath($packageRoot)
if (-not $packageRootFull.StartsWith($releaseRootFull + [System.IO.Path]::DirectorySeparatorChar, [System.StringComparison]::OrdinalIgnoreCase)) {
    throw "Package output must stay under the release directory."
}

if ((Test-Path -LiteralPath $packageRootFull) -or (Test-Path -LiteralPath $zipPath)) {
    throw 'Package output already exists. Choose a fresh -OutputRoot; existing candidates will not be deleted or overwritten.'
}
$gateEvidence = Join-Path $releaseRootFull ($packageName + '-gates')
$gateSuite = 'Unit'
# A Development ZIP is a labeled test candidate, never a release-gate bypass.
# Stable packaging is fail-closed above while candidate-bound gates are incomplete.
& (Join-Path $PSScriptRoot 'test-native-ui.ps1') -Suite $gateSuite -EvidenceDirectory $gateEvidence

& (Join-Path $PSScriptRoot "build-native-ui.ps1") `
    -OutputDirectory $packageRoot `
    -ProductVersion $ProductVersion `
    -BuildCommit $buildCommit `
    -BuildChannel $buildChannel
$executablePath = Join-Path $packageRootFull 'LightLaunchpad.NativeUi.exe'
& (Join-Path $PSScriptRoot 'test-native-package.ps1') -ExecutablePath $executablePath -ProductVersion $ProductVersion -BuildCommit $buildCommit -BuildChannel $buildChannel -EvidenceDirectory $gateEvidence
$candidateZip = Join-Path $releaseRootFull ($packageName + '.candidate.zip')
if (Test-Path -LiteralPath $candidateZip) { throw 'A previous candidate ZIP exists; choose a fresh output root.' }
Compress-Archive -LiteralPath $executablePath -DestinationPath $candidateZip
& (Join-Path $PSScriptRoot 'test-native-package.ps1') -ExecutablePath $executablePath -ProductVersion $ProductVersion -BuildCommit $buildCommit -BuildChannel $buildChannel -ZipPath $candidateZip -EvidenceDirectory $gateEvidence
Move-Item -LiteralPath $candidateZip -Destination $zipPath

[pscustomobject]@{
    PackageDirectory = $packageRoot
    Zip = $zipPath
    NativeUi = Join-Path $packageRoot "LightLaunchpad.NativeUi.exe"
    Version = $Version
    Commit = $buildCommit
    Channel = $buildChannel.ToLowerInvariant()
    GateSuite = $gateSuite
    GateEvidence = $gateEvidence
}
