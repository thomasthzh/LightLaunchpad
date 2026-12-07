#Requires -Version 5.1
<#
.SYNOPSIS
Build and run full-source versus physical-ROI actual GPU equivalence checks.
.DESCRIPTION
Links the production optical effect and embedded shader directly. CompileOnly
does not create a GPU device or run the executable. Normal execution is serial
and uses hardware D3D11; no HWND, desktop capture, global input or WARP fallback.
#>
[CmdletBinding()]
param([switch]$CompileOnly)

$ErrorActionPreference = 'Stop'
$llpRepo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpTempParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$llpLeaf = 'lightlaunchpad-physical-capture-' + [Guid]::NewGuid().ToString('N')
$llpRoot = [IO.Path]::GetFullPath((Join-Path $llpTempParent $llpLeaf))
$llpExe = Join-Path $llpRoot 'PhysicalCaptureGpu.Tests.exe'
$llpCreated = $false
if ($llpRoot -match '[^\x00-\x7F]' -or [IO.Path]::GetDirectoryName($llpRoot) -ne $llpTempParent -or
    $llpLeaf -notmatch '^lightlaunchpad-physical-capture-[0-9a-f]{32}$') { throw 'Unexpected physical-capture temporary path.' }
$llpParentItem = Get-Item -LiteralPath $llpTempParent -Force
if (-not $llpParentItem.PSIsContainer -or ($llpParentItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
    throw 'Physical-capture temporary parent must be an ordinary directory.'
}
if (Test-Path -LiteralPath $llpRoot) { throw 'Physical-capture temporary directory already exists.' }
try {
    $llpCompiler = (Get-Command 'g++.exe' -CommandType Application -ErrorAction Stop | Select-Object -First 1).Source
    New-Item -ItemType Directory -Path $llpRoot -ErrorAction Stop | Out-Null
    $llpCreated = $true
    Push-Location -LiteralPath $llpRepo
    try {
        & $llpCompiler 'tests\LightLaunchpad.NativeUi.Tests\PhysicalCaptureGpu.Tests.cpp' `
            'src\LightLaunchpad.NativeUi\GlassOptics.cpp' -I 'src\LightLaunchpad.NativeUi' `
            -std=c++17 -O2 -finput-charset=UTF-8 -fexec-charset=UTF-8 `
            -static -static-libgcc -static-libstdc++ -ld3d11 -ldxgi -ld2d1 -lole32 -luuid -o $llpExe
        if ($LASTEXITCODE -ne 0) { throw "Physical-capture GPU compilation failed: $LASTEXITCODE." }
    } finally { Pop-Location }
    if ($CompileOnly) { Write-Output 'PASS PhysicalCaptureGpu_CompileOnly noGPUExecution=true'; return }
    & $llpExe
    if ($LASTEXITCODE -ne 0) { throw "Physical-capture GPU contracts failed: $LASTEXITCODE." }
} finally {
    if ($llpCreated) {
        $llpResolved = [IO.Path]::GetFullPath($llpRoot)
        if ($llpResolved -ne (Join-Path $llpTempParent $llpLeaf) -or
            [IO.Path]::GetDirectoryName($llpResolved) -ne $llpTempParent) { throw 'Changed physical-capture cleanup target.' }
        $llpItem = Get-Item -LiteralPath $llpResolved -Force
        if (-not $llpItem.PSIsContainer -or ($llpItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) {
            throw 'Refusing physical-capture cleanup through a non-directory or reparse point.'
        }
        $llpEntries = @(Get-ChildItem -LiteralPath $llpResolved -Force)
        if ($llpEntries.Count -gt 1) { throw 'Unexpected physical-capture cleanup entries; preserved.' }
        foreach ($llpEntry in $llpEntries) {
            if ($llpEntry.FullName -ne $llpExe -or $llpEntry.PSIsContainer -or
                ($llpEntry.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Unexpected physical-capture cleanup file; preserved.' }
        }
        foreach ($llpEntry in $llpEntries) { Remove-Item -LiteralPath $llpEntry.FullName -Force -ErrorAction Stop }
        [IO.Directory]::Delete($llpResolved, $false)
    }
}
