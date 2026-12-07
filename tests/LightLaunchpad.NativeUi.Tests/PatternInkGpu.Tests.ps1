#Requires -Version 5.1
<#
.SYNOPSIS
Build and run the actual GPU pattern-ink regression suite.
.DESCRIPTION
Uses the native MaterialRenderer test seam for all four pattern phases and
uniform controls in an isolated ASCII temporary directory. Cleanup removes
only the exact owned executable and empty directory.
#>
[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpSystemTemp = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\')
$llpTempLeaf = 'lightlaunchpad-pattern-ink-' + [System.Guid]::NewGuid().ToString('N')
$llpTempRoot = [System.IO.Path]::GetFullPath((Join-Path $llpSystemTemp $llpTempLeaf))
$llpTestExe = Join-Path $llpTempRoot 'PatternInkGpu.Tests.exe'
$llpCreatedTemp = $false

if ($llpTempRoot -match '[^\x00-\x7F]' -or
    [System.IO.Path]::GetDirectoryName($llpTempRoot) -ne $llpSystemTemp -or
    $llpTempLeaf -notmatch '^lightlaunchpad-pattern-ink-[0-9a-f]{32}$') {
    throw 'Pattern-ink tests require an ASCII, direct-child temporary directory.'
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
        & $llpGpp `
            'tests\LightLaunchpad.NativeUi.Tests\PatternInkGpu.Tests.cpp' `
            'src\LightLaunchpad.NativeUi\MaterialRenderer.cpp' `
            'src\LightLaunchpad.NativeUi\GlassOptics.cpp' `
            'src\LightLaunchpad.NativeUi\AdaptiveEnvironment.cpp' `
            'src\LightLaunchpad.NativeUi\SceneGeometry.cpp' `
            -I 'src\LightLaunchpad.NativeUi' `
            -DLLP_MATERIAL_TESTING=1 `
            -std=c++17 `
            -finput-charset=UTF-8 `
            -fexec-charset=UTF-8 `
            -static `
            -static-libgcc `
            -static-libstdc++ `
            -O2 `
            -ld3d11 `
            -ldxgi `
            -ldcomp `
            -ld2d1 `
            -ldwrite `
            -lgdi32 `
            -luser32 `
            -lole32 `
            -luuid `
            -o $llpTestExe
        if ($LASTEXITCODE -ne 0) { throw "Pattern-ink GPU test compilation failed with exit code $LASTEXITCODE." }
    }
    finally {
        Pop-Location
    }

    & $llpTestExe
    if ($LASTEXITCODE -ne 0) { throw "Pattern-ink GPU tests failed with exit code $LASTEXITCODE." }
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
        if ($llpOwnedEntries.Count -gt 1) {
            throw "Unexpected temporary entries preserved in $llpResolvedTemp."
        }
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
