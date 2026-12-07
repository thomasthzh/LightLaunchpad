param([Parameter(Mandatory = $true)][string]$EvidenceDirectory)

$ErrorActionPreference = 'Stop'
$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpEvidenceRoot = [System.IO.Path]::GetFullPath($EvidenceDirectory)
if (Test-Path -LiteralPath $llpEvidenceRoot) { throw "Use a fresh evidence directory: $llpEvidenceRoot" }
New-Item -ItemType Directory -Path $llpEvidenceRoot | Out-Null
$llpCompiler = @(where.exe g++ | Select-Object -First 1)
if ($llpCompiler.Count -ne 1) { throw 'g++ was not found.' }
$llpSource = Join-Path $PSScriptRoot 'MaterialEvidenceBackgroundActivation.Tests.cpp'
$llpExecutable = Join-Path $llpEvidenceRoot 'MaterialEvidenceBackgroundActivation.Tests.exe'
Push-Location $llpEvidenceRoot
try {
    & $llpCompiler[0] $llpSource -std=c++20 -O2 -static -static-libgcc -static-libstdc++ -lgdi32 -luser32 -lshell32 -o 'MaterialEvidenceBackgroundActivation.Tests.exe'
    if ($LASTEXITCODE -ne 0) { throw "Background activation test compilation failed: $LASTEXITCODE" }
}
finally { Pop-Location }
& $llpExecutable 2>&1 | Tee-Object -FilePath (Join-Path $llpEvidenceRoot 'test.log')
$llpTestExitCode = $LASTEXITCODE
[ordered]@{
    scope = 'Actual helper WindowProcedure on a hidden HWND plus two controlled offscreen HWNDs for passive Z-order; no foreground activation, GPU, or system-setting changes'
    executable = $llpExecutable
    helperSourceSha256 = (Get-FileHash -LiteralPath (Join-Path $PSScriptRoot 'MaterialEvidenceBackground.cpp') -Algorithm SHA256).Hash
    testSourceSha256 = (Get-FileHash -LiteralPath $llpSource -Algorithm SHA256).Hash
    exitCode = $llpTestExitCode
} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'result.json') -Encoding UTF8
if ($llpTestExitCode -ne 0) { throw "Background activation regression failed: $llpTestExitCode" }
