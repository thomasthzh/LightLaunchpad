$ErrorActionPreference = 'Stop'
$llpRepo = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '../..'))
$llpParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
$llpName = 'lightlaunchpad-ink-tests-' + [Guid]::NewGuid().ToString('N')
$llpRoot = Join-Path $llpParent $llpName
$llpExe = Join-Path $llpRoot 'InkSelection.Tests.exe'
try {
    New-Item -ItemType Directory -Path $llpRoot | Out-Null
    Push-Location $llpRepo
    try {
        & g++ 'tests/LightLaunchpad.NativeUi.Tests/InkSelection.Tests.cpp' `
            'src/LightLaunchpad.NativeUi/MaterialRenderer.cpp' 'src/LightLaunchpad.NativeUi/GlassOptics.cpp' `
            'src/LightLaunchpad.NativeUi/AdaptiveEnvironment.cpp' -I 'src/LightLaunchpad.NativeUi' `
            -DLLP_MATERIAL_TESTING=1 -std=c++17 -static -static-libgcc -static-libstdc++ -O2 `
            -ld3d11 -ldxgi -ldcomp -ld2d1 -ldwrite -lgdi32 -luser32 -lole32 -luuid -o $llpExe
        if ($LASTEXITCODE -ne 0) { throw 'Ink selection regression compilation failed.' }
    } finally { Pop-Location }
    & $llpExe
    if ($LASTEXITCODE -ne 0) { throw 'Actual CPU ink selector regressions failed.' }
} finally {
    if (Test-Path -LiteralPath $llpRoot) {
        $llpItem = Get-Item -LiteralPath $llpRoot -Force
        if (-not $llpItem.PSIsContainer -or $llpItem.Name -cne $llpName -or
            (Split-Path -Parent $llpItem.FullName).TrimEnd('\') -cne $llpParent -or
            ($llpItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Unexpected ink test cleanup root.' }
        $llpChildren = @(Get-ChildItem -LiteralPath $llpRoot -Force)
        if ($llpChildren.Count -gt 1) { throw 'Unexpected ink test cleanup count.' }
        foreach ($llpChild in $llpChildren) {
            if ($llpChild.PSIsContainer -or $llpChild.FullName -cne $llpExe -or
                ($llpChild.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Unexpected ink test cleanup file.' }
            Remove-Item -LiteralPath $llpChild.FullName
        }
        Remove-Item -LiteralPath $llpItem.FullName
    }
}
