[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'
$llpRepo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$llpParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$llpName = 'lightlaunchpad-capture-region-tests-' + [Guid]::NewGuid().ToString('N')
$llpRoot = Join-Path $llpParent $llpName
$llpExe = Join-Path $llpRoot 'BackdropCaptureRegion.Tests.exe'
try {
    New-Item -ItemType Directory -Path $llpRoot | Out-Null
    Push-Location $llpRepo
    try {
        & g++ 'tests/LightLaunchpad.NativeUi.Tests/BackdropCaptureRegion.Tests.cpp' `
            -I 'src/LightLaunchpad.NativeUi' -std=c++17 -Wall -Wextra -Werror -O2 `
            -static -static-libgcc -static-libstdc++ -o $llpExe
        if ($LASTEXITCODE -ne 0) { throw 'Capture region test compilation failed.' }
    } finally { Pop-Location }
    & $llpExe
    if ($LASTEXITCODE -ne 0) { throw 'Capture region CPU contracts failed.' }
} finally {
    if (Test-Path -LiteralPath $llpRoot) {
        $llpItem = Get-Item -LiteralPath $llpRoot -Force
        if (-not $llpItem.PSIsContainer -or $llpItem.Name -cne $llpName -or
            (Split-Path -Parent $llpItem.FullName).TrimEnd('\') -cne $llpParent -or
            ($llpItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Unexpected capture test cleanup root.' }
        $llpChildren = @(Get-ChildItem -LiteralPath $llpRoot -Force)
        if ($llpChildren.Count -gt 1) { throw 'Unexpected capture test cleanup count.' }
        foreach ($llpChild in $llpChildren) {
            if ($llpChild.PSIsContainer -or $llpChild.FullName -cne $llpExe -or
                ($llpChild.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Unexpected capture test cleanup file.' }
            Remove-Item -LiteralPath $llpChild.FullName
        }
        Remove-Item -LiteralPath $llpItem.FullName
    }
}
