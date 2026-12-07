#Requires -Version 5.1
<#
.SYNOPSIS
Build and run the pure CPU physical-capture dependency tests.
.DESCRIPTION
Uses an isolated ASCII temporary directory. No renderer, GUI or GPU is created.
Cleanup removes only the exact owned executable and empty directory.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpSystemTemp = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\')
$llpTempLeaf = 'lightlaunchpad-physical-capture-' + [System.Guid]::NewGuid().ToString('N')
$llpTempRoot = [System.IO.Path]::GetFullPath((Join-Path $llpSystemTemp $llpTempLeaf))
$llpTestExe = Join-Path $llpTempRoot 'PhysicalCaptureRegion.Tests.exe'
$llpCreatedTemp = $false

if ($llpTempRoot -match '[^\x00-\x7F]' -or
    [System.IO.Path]::GetDirectoryName($llpTempRoot) -ne $llpSystemTemp -or
    $llpTempLeaf -notmatch '^lightlaunchpad-physical-capture-[0-9a-f]{32}$') {
    throw 'Physical-capture tests require an ASCII, direct-child temporary directory.'
}
$llpTempParent = Get-Item -LiteralPath $llpSystemTemp -Force
if (-not $llpTempParent.PSIsContainer -or
    ($llpTempParent.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
    throw "Refusing unexpected temporary root $llpSystemTemp."
}
if (Test-Path -LiteralPath $llpTempRoot) { throw "Temporary directory already exists: $llpTempRoot" }

try {
    $llpGpp = (Get-Command 'g++.exe' -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    New-Item -ItemType Directory -Path $llpTempRoot -ErrorAction Stop | Out-Null
    $llpCreatedTemp = $true
    Push-Location -LiteralPath $llpRepoRoot
    try {
        & $llpGpp 'tests\LightLaunchpad.NativeUi.Tests\PhysicalCaptureRegion.Tests.cpp' `
            -I 'src\LightLaunchpad.NativeUi' -std=c++17 -O2 -Wall -Wextra -Werror `
            -static -static-libgcc -static-libstdc++ -o $llpTestExe
        if ($LASTEXITCODE -ne 0) { throw "Physical-capture CPU test compilation failed with exit code $LASTEXITCODE." }
    }
    finally {
        Pop-Location
    }

    & $llpTestExe
    if ($LASTEXITCODE -ne 0) { throw "Physical-capture CPU tests failed with exit code $LASTEXITCODE." }
}
finally {
    if ($llpCreatedTemp) {
        $llpResolvedTemp = [System.IO.Path]::GetFullPath($llpTempRoot)
        if ($llpResolvedTemp -ne (Join-Path $llpSystemTemp $llpTempLeaf) -or
            [System.IO.Path]::GetDirectoryName($llpResolvedTemp) -ne $llpSystemTemp) {
            throw "Refusing changed cleanup target $llpResolvedTemp."
        }
        $llpTempItem = Get-Item -LiteralPath $llpResolvedTemp -Force
        if (-not $llpTempItem.PSIsContainer -or
            ($llpTempItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "Refusing non-directory or reparse-point cleanup target $llpResolvedTemp."
        }
        $llpOwnedEntries = @(Get-ChildItem -LiteralPath $llpResolvedTemp -Force)
        if ($llpOwnedEntries.Count -gt 1) { throw "Unexpected temporary entries preserved in $llpResolvedTemp." }
        foreach ($llpOwnedEntry in $llpOwnedEntries) {
            if ($llpOwnedEntry.FullName -ne $llpTestExe -or $llpOwnedEntry.PSIsContainer -or
                ($llpOwnedEntry.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Unexpected temporary entry preserved: $($llpOwnedEntry.FullName)"
            }
        }
        foreach ($llpOwnedEntry in $llpOwnedEntries) {
            Remove-Item -LiteralPath $llpOwnedEntry.FullName -Force -ErrorAction Stop
        }
        # Non-recursive deletion fails if anything appeared after enumeration.
        [System.IO.Directory]::Delete($llpResolvedTemp, $false)
    }
}
