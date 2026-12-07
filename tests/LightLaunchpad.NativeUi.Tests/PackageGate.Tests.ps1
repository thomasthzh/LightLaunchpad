#Requires -Version 5.1
[CmdletBinding()]
param([string]$ExecutablePath = '', [string]$EvidenceDirectory = '')

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpValidator = Join-Path $llpRepoRoot 'tools\test-native-package.ps1'
if ([string]::IsNullOrWhiteSpace($ExecutablePath)) {
    $ExecutablePath = Join-Path $llpRepoRoot 'artifacts\native-ui-llp015-dev\LightLaunchpad.NativeUi.exe'
}
$llpExecutable = (Resolve-Path -LiteralPath $ExecutablePath).ProviderPath
$llpVersion = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($llpExecutable).ProductVersion
$llpVersionMatch = [regex]::Match($llpVersion, '^(\d+\.\d+\.\d+)-dev\+([A-Za-z0-9._-]+?)(?:\.dirty)?$')
if (-not $llpVersionMatch.Success) { throw 'Package gate regression tests require an isolated Development EXE.' }
$llpProductVersion = $llpVersionMatch.Groups[1].Value
$llpBuildCommit = $llpVersionMatch.Groups[2].Value
$llpTempParent = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath())
$llpTempRoot = Join-Path $llpTempParent ('lightlaunchpad-package-gate-tests-' + [System.Guid]::NewGuid().ToString('N'))
$llpEvidenceRoot = if ([string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
    Join-Path $llpRepoRoot 'artifacts\native-ui-llp016-package-gate'
} else { [System.IO.Path]::GetFullPath($EvidenceDirectory) }

function Invoke-LlpPackageCheck {
    param([string]$Name, [string]$Exe, [string]$Version = $llpProductVersion, [string]$Zip = '', [string]$ExpectedFailure = '')
    $llpArguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', $llpValidator,
        '-ExecutablePath', $Exe, '-ProductVersion', $Version, '-BuildCommit', $llpBuildCommit,
        '-BuildChannel', 'Development', '-EvidenceDirectory', (Join-Path $llpEvidenceRoot $Name))
    if ($Zip) { $llpArguments += @('-ZipPath', $Zip) }
    $llpPriorPreference = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    try { $llpOutput = @(& powershell.exe @llpArguments 2>&1); $llpExit = $LASTEXITCODE }
    finally { $ErrorActionPreference = $llpPriorPreference }
    $llpText = ($llpOutput | ForEach-Object { [string]$_ }) -join [Environment]::NewLine
    $llpText | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot ($Name + '.log')) -Encoding UTF8
    if ($ExpectedFailure) {
        if ($llpExit -eq 0 -or -not $llpText.Contains($ExpectedFailure)) {
            throw "Package gate did not reject $Name with '$ExpectedFailure': exit=$llpExit $llpText"
        }
    } elseif ($llpExit -ne 0 -or -not $llpText.Contains('PASS NativePackage_Validated')) {
        throw "Package gate positive check failed: exit=$llpExit $llpText"
    }
    Write-Output "PASS PackageGate_$Name"
}

try {
    New-Item -ItemType Directory -Path $llpTempRoot | Out-Null
    New-Item -ItemType Directory -Force -Path $llpEvidenceRoot | Out-Null
    if ((Get-Item -LiteralPath $llpEvidenceRoot -Force).Attributes -band [System.IO.FileAttributes]::ReparsePoint) {
        throw 'Package regression evidence must not be a reparse point.'
    }
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    $llpGoodZip = Join-Path $llpTempRoot 'single-exe.zip'
    $llpArchive = [System.IO.Compression.ZipFile]::Open($llpGoodZip, [System.IO.Compression.ZipArchiveMode]::Create)
    try { [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($llpArchive, $llpExecutable, 'LightLaunchpad.NativeUi.exe') }
    finally { $llpArchive.Dispose() }
    Invoke-LlpPackageCheck -Name 'ValidSingleExe' -Exe $llpExecutable -Zip $llpGoodZip

    $llpWrongArchitecture = Join-Path $llpTempRoot 'wrong-architecture.exe'
    $llpBytes = [System.IO.File]::ReadAllBytes($llpExecutable)
    $llpPeOffset = [System.BitConverter]::ToInt32($llpBytes, 0x3c)
    $llpBytes[$llpPeOffset + 4] = 0x4c
    $llpBytes[$llpPeOffset + 5] = 0x01
    [System.IO.File]::WriteAllBytes($llpWrongArchitecture, $llpBytes)
    Invoke-LlpPackageCheck -Name 'RejectsWrongArchitecture' -Exe $llpWrongArchitecture -ExpectedFailure 'PE architecture'
    Invoke-LlpPackageCheck -Name 'RejectsWrongVersion' -Exe $llpExecutable -Version '9.99.99' -ExpectedFailure 'version resource'

    $llpMissingIcon = Join-Path $llpTempRoot 'missing-icon.exe'
    $llpBytes = [System.IO.File]::ReadAllBytes($llpExecutable)
    $llpUnicode = [System.Text.Encoding]::Unicode.GetString($llpBytes)
    $llpIconNameOffset = $llpUnicode.LastIndexOf('IDI_APP', [System.StringComparison]::Ordinal)
    if ($llpIconNameOffset -lt 0) { throw 'Real candidate omitted the IDI_APP resource mutation fixture.' }
    $llpBytes[$llpIconNameOffset * 2] = [byte][char]'X'
    [System.IO.File]::WriteAllBytes($llpMissingIcon, $llpBytes)
    Invoke-LlpPackageCheck -Name 'RejectsMissingEmbeddedIcon' -Exe $llpMissingIcon -ExpectedFailure '14:IDI_APP'

    $llpWrongManifest = Join-Path $llpTempRoot 'wrong-manifest.exe'
    $llpBytes = [System.IO.File]::ReadAllBytes($llpExecutable)
    $llpManifestOffset = [System.Text.Encoding]::ASCII.GetString($llpBytes).LastIndexOf('PerMonitorV2', [System.StringComparison]::Ordinal)
    if ($llpManifestOffset -lt 0) { throw 'Real candidate omitted the PerMonitorV2 manifest mutation fixture.' }
    [System.Text.Encoding]::ASCII.GetBytes('SystemAware_').CopyTo($llpBytes, $llpManifestOffset)
    [System.IO.File]::WriteAllBytes($llpWrongManifest, $llpBytes)
    Invoke-LlpPackageCheck -Name 'RejectsWrongEmbeddedManifest' -Exe $llpWrongManifest -ExpectedFailure 'Embedded manifest must declare PerMonitorV2'

    $llpExternalImport = Join-Path $llpTempRoot 'external-import.exe'
    $llpBytes = [System.IO.File]::ReadAllBytes($llpExecutable)
    $llpAscii = [System.Text.Encoding]::ASCII.GetString($llpBytes)
    $llpImportOffset = $llpAscii.IndexOf('KERNEL32.dll', [System.StringComparison]::Ordinal)
    if ($llpImportOffset -lt 0) { throw 'Real candidate omitted the KERNEL32 import mutation fixture.' }
    [System.Text.Encoding]::ASCII.GetBytes('libgcc_s.dll').CopyTo($llpBytes, $llpImportOffset)
    [System.IO.File]::WriteAllBytes($llpExternalImport, $llpBytes)
    Invoke-LlpPackageCheck -Name 'RejectsExternalRuntime' -Exe $llpExternalImport -ExpectedFailure 'external runtime'

    $llpExtraZip = Join-Path $llpTempRoot 'extra-entry.zip'
    Copy-Item -LiteralPath $llpGoodZip -Destination $llpExtraZip
    $llpArchive = [System.IO.Compression.ZipFile]::Open($llpExtraZip, [System.IO.Compression.ZipArchiveMode]::Update)
    try { [void]$llpArchive.CreateEntry('Assets/LightLaunchpad.ico') }
    finally { $llpArchive.Dispose() }
    Invoke-LlpPackageCheck -Name 'RejectsExtraZipEntry' -Exe $llpExecutable -Zip $llpExtraZip -ExpectedFailure 'ZIP must contain exactly'

    $llpMismatchZip = Join-Path $llpTempRoot 'mismatch.zip'
    $llpArchive = [System.IO.Compression.ZipFile]::Open($llpMismatchZip, [System.IO.Compression.ZipArchiveMode]::Create)
    try { [void][System.IO.Compression.ZipFileExtensions]::CreateEntryFromFile($llpArchive, $llpWrongArchitecture, 'LightLaunchpad.NativeUi.exe') }
    finally { $llpArchive.Dispose() }
    Invoke-LlpPackageCheck -Name 'RejectsZipByteMismatch' -Exe $llpExecutable -Zip $llpMismatchZip -ExpectedFailure 'ZIP executable hash'
}
finally {
    if (Test-Path -LiteralPath $llpTempRoot) {
        $llpResolvedTemp = (Get-Item -LiteralPath $llpTempRoot -Force).FullName
        if ($llpResolvedTemp -ne $llpTempRoot -or -not $llpResolvedTemp.StartsWith($llpTempParent.TrimEnd('\') + '\lightlaunchpad-package-gate-tests-', [System.StringComparison]::OrdinalIgnoreCase)) {
            throw 'Package regression cleanup escaped the exact temporary test root.'
        }
        $llpCleanupItems = @((Get-Item -LiteralPath $llpTempRoot -Force)) + @(Get-ChildItem -LiteralPath $llpTempRoot -Force)
        if (@($llpCleanupItems | Where-Object { ($_.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0 }).Count -ne 0 -or @($llpCleanupItems | Select-Object -Skip 1 | Where-Object PSIsContainer).Count -ne 0) {
            throw 'Package regression cleanup found an unexpected link or directory.'
        }
        Remove-Item -LiteralPath $llpTempRoot -Recurse -Force
    }
}
