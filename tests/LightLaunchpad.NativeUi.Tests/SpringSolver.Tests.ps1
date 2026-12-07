param()

$ErrorActionPreference = 'Stop'

$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpTempRoot = Join-Path ([System.IO.Path]::GetTempPath()) ("lightlaunchpad-spring-tests-" + [System.Guid]::NewGuid().ToString('N'))
$llpTestExe = Join-Path $llpTempRoot 'LightLaunchpad.SpringSolver.Tests.exe'

try {
    New-Item -ItemType Directory -Force -Path $llpTempRoot | Out-Null
    $wingetMingw = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64'
    $altMingw = 'Z:\Users\thoma\AppData\Local\Microsoft\WinGet\Packages\BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe\mingw64'
    $mingw = if (Test-Path "$wingetMingw\bin\g++.exe") { $wingetMingw } elseif (Test-Path "$altMingw\bin\g++.exe") { $altMingw } else { $null }
    $llpGpp = if ($mingw) { "$mingw\bin\g++.exe" } else { (where.exe g++ | Select-Object -First 1) }
    if (-not $llpGpp) { throw 'g++ was not found.' }

    $linkFlags = @()
    if ($mingw) {
        $m = $mingw.Replace('\', '/')
        $gccLib = (Get-ChildItem "$m/lib/gcc/x86_64-w64-mingw32" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
        $linkFlags += @('-fno-use-linker-plugin', "-B$m/bin/", "-B$m/x86_64-w64-mingw32/lib/", "-L$m/lib", "-L$m/x86_64-w64-mingw32/lib")
        if ($gccLib) { $g = $gccLib.Replace('\', '/'); $linkFlags += @("-B$g/", "-L$g") }
    }

    & $llpGpp `
        (Join-Path $llpRepoRoot 'tests\LightLaunchpad.NativeUi.Tests\SpringSolver.Tests.cpp') `
        -I (Join-Path $llpRepoRoot 'src\LightLaunchpad.NativeUi') `
        -std=c++17 -DUNICODE -D_UNICODE -O2 -static -static-libgcc -static-libstdc++ @linkFlags `
        -o $llpTestExe
    if ($LASTEXITCODE -ne 0) { throw "SpringSolver test compilation failed with exit code $LASTEXITCODE." }

    & $llpTestExe
    if ($LASTEXITCODE -ne 0) { throw "SpringSolver production C++ tests failed with exit code $LASTEXITCODE." }
}
finally {
    if (Test-Path -LiteralPath $llpTempRoot) { Remove-Item -LiteralPath $llpTempRoot -Recurse -Force -ErrorAction SilentlyContinue }
}
