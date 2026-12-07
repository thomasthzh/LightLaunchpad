param(
    [switch]$Benchmark,
    [string]$EvidenceDirectory = ''
)

$ErrorActionPreference = 'Stop'
$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpTempParent = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\')
$llpTempName = 'lightlaunchpad-backdrop-blur-tests-' + [System.Guid]::NewGuid().ToString('N')
$llpTempRoot = Join-Path $llpTempParent $llpTempName
$llpOutputRoot = $llpTempRoot
$llpRetainOutput = -not [string]::IsNullOrWhiteSpace($EvidenceDirectory)
if ($llpRetainOutput) {
    $llpOutputRoot = [System.IO.Path]::GetFullPath((Join-Path $llpRepoRoot $EvidenceDirectory))
    if (Test-Path -LiteralPath $llpOutputRoot) { throw 'Use a fresh BackdropBlur evidence directory.' }
}
$llpTestExe = Join-Path $llpTempRoot 'LightLaunchpad.BackdropBlur.Tests.exe'

try {
    New-Item -ItemType Directory -Path $llpTempRoot | Out-Null
    if ($llpRetainOutput) { New-Item -ItemType Directory -Path $llpOutputRoot | Out-Null }
    $llpGpp = $null
    foreach ($llpCompiler in @(where.exe g++)) {
        $llpImport = ((& $llpCompiler '-print-file-name=libuiautomationcore.a') -join '').Trim()
        if ($LASTEXITCODE -eq 0 -and [System.IO.Path]::IsPathRooted($llpImport) -and
            (Test-Path -LiteralPath $llpImport -PathType Leaf)) {
            $llpGpp = $llpCompiler
            break
        }
    }
    if (-not $llpGpp) { throw 'The NativeUi MinGW-w64 toolchain was not found.' }
    $llpTarget = ((& $llpGpp -dumpmachine) -join '').Trim()
    if ($LASTEXITCODE -ne 0 -or $llpTarget -ne 'x86_64-w64-mingw32') { throw 'BackdropBlur requires the NativeUi x64 compiler.' }

    Push-Location $llpRepoRoot
    try {
        & $llpGpp 'tests\LightLaunchpad.NativeUi.Tests\BackdropBlur.Tests.cpp' -I 'src\LightLaunchpad.NativeUi' `
            -std=c++17 -static -static-libgcc -static-libstdc++ -Os -o $llpTestExe
        if ($LASTEXITCODE -ne 0) { throw "BackdropBlur compilation failed with exit code $LASTEXITCODE." }
    }
    finally { Pop-Location }

    if ($llpRetainOutput) {
        Copy-Item -LiteralPath $llpTestExe -Destination $llpOutputRoot
        [PSCustomObject]@{
            compiler = $llpGpp
            compilerVersion = ((& $llpGpp --version | Select-Object -First 1) -join '')
            target = $llpTarget
            optimization = '-Os'
            executableSha256 = (Get-FileHash -LiteralPath $llpTestExe -Algorithm SHA256).Hash
            sourceIdentity = @('src/LightLaunchpad.NativeUi/BackdropBlur.h',
                'src/LightLaunchpad.NativeUi/BackdropBlur.cpp',
                'tests/LightLaunchpad.NativeUi.Tests/BackdropBlur.Tests.cpp') | ForEach-Object {
                    [PSCustomObject]@{ path = $_; sha256 = (Get-FileHash -LiteralPath (Join-Path $llpRepoRoot $_) -Algorithm SHA256).Hash }
                }
        } | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $llpOutputRoot 'identity.json') -Encoding UTF8
    }
    if ($Benchmark) { & $llpTestExe (Join-Path $llpTempRoot 'benchmark.json') }
    else { & $llpTestExe }
    $llpTestExitCode = $LASTEXITCODE
    if ($llpRetainOutput -and (Test-Path -LiteralPath (Join-Path $llpTempRoot 'benchmark.json'))) {
        Copy-Item -LiteralPath (Join-Path $llpTempRoot 'benchmark.json') -Destination $llpOutputRoot
    }
    if ($llpTestExitCode -ne 0) { throw "BackdropBlur tests failed with exit code $llpTestExitCode." }
    if ($llpRetainOutput) { Write-Output "Retained BackdropBlur evidence: $llpOutputRoot" }
}
finally {
    if (Test-Path -LiteralPath $llpTempRoot) {
        $llpRootItem = Get-Item -LiteralPath $llpTempRoot -Force
        if ((Split-Path -Parent $llpRootItem.FullName).TrimEnd('\') -ne $llpTempParent -or
            $llpRootItem.Name -ne $llpTempName -or
            ($llpRootItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw "Refusing to clean unexpected test output $($llpRootItem.FullName)."
        }
        $llpChildren = @(Get-ChildItem -LiteralPath $llpTempRoot -Force)
        foreach ($llpChild in $llpChildren) {
            if ($llpChild.PSIsContainer -or
                ($llpChild.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0 -or
                $llpChild.Name -notin @('LightLaunchpad.BackdropBlur.Tests.exe', 'benchmark.json')) {
                throw "Refusing to clean unexpected test child $($llpChild.FullName)."
            }
        }
        Remove-Item -LiteralPath $llpTempRoot -Recurse -Force
    }
}
