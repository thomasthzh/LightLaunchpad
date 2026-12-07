param([switch]$Benchmark, [string]$EvidenceDirectory = '')

$ErrorActionPreference = 'Stop'
$llpRepoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$llpName = 'lightlaunchpad-alpha-tests-' + [Guid]::NewGuid().ToString('N')
$llpRoot = Join-Path $llpParent $llpName
$llpExe = Join-Path $llpRoot 'SpotlightAlpha.Tests.exe'
$llpOutput = ''
if ($EvidenceDirectory) {
    $llpOutput = [IO.Path]::GetFullPath((Join-Path $llpRepoRoot $EvidenceDirectory))
    if (Test-Path -LiteralPath $llpOutput) { throw 'Use a fresh SpotlightAlpha evidence directory.' }
}
try {
    New-Item -ItemType Directory -Path $llpRoot | Out-Null
    $llpCompiler = @(where.exe g++) | Select-Object -First 1
    if (-not $llpCompiler) { throw 'g++ was not found.' }
    Push-Location $llpRepoRoot
    try {
        & $llpCompiler 'tests\LightLaunchpad.NativeUi.Tests\SpotlightAlpha.Tests.cpp' `
            'src\LightLaunchpad.NativeUi\SpotlightAlpha.cpp' -I 'src\LightLaunchpad.NativeUi' `
            -std=c++17 -static -static-libgcc -static-libstdc++ -Os -o $llpExe
        if ($LASTEXITCODE -ne 0) { throw 'SpotlightAlpha compilation failed.' }
    }
    finally { Pop-Location }
    if ($Benchmark) { & $llpExe (Join-Path $llpRoot 'benchmark.json') }
    else { & $llpExe }
    if ($LASTEXITCODE -ne 0) { throw 'SpotlightAlpha production tests failed.' }
    if ($llpOutput) {
        New-Item -ItemType Directory -Path $llpOutput | Out-Null
        Copy-Item -LiteralPath $llpExe -Destination $llpOutput
        if (Test-Path -LiteralPath (Join-Path $llpRoot 'benchmark.json')) {
            Copy-Item -LiteralPath (Join-Path $llpRoot 'benchmark.json') -Destination $llpOutput
        }
        Get-FileHash -LiteralPath $llpExe -Algorithm SHA256 | Format-List Path,Hash
    }
}
finally {
    if (Test-Path -LiteralPath $llpRoot) {
        $llpItem = Get-Item -LiteralPath $llpRoot -Force
        if ((Split-Path -Parent $llpItem.FullName).TrimEnd('\') -ne $llpParent -or
            $llpItem.Name -ne $llpName -or
            ($llpItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
            throw 'Refusing unexpected alpha-test cleanup target.'
        }
        foreach ($llpChild in @(Get-ChildItem -LiteralPath $llpRoot -Force)) {
            if ($llpChild.PSIsContainer -or ($llpChild.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0 -or
                $llpChild.Name -notin @('SpotlightAlpha.Tests.exe','benchmark.json')) {
                throw 'Refusing unexpected alpha-test cleanup child.'
            }
        }
        Remove-Item -LiteralPath $llpRoot -Recurse -Force
    }
}
