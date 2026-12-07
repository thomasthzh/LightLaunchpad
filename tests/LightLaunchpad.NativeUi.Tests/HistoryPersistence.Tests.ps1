param()

$ErrorActionPreference = 'Stop'

$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpTempParent = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath()).TrimEnd('\')
$llpTempName = 'lightlaunchpad-history-persistence-tests-' + [System.Guid]::NewGuid().ToString('N')
$llpTempRoot = Join-Path $llpTempParent $llpTempName
$llpTestExe = Join-Path $llpTempRoot 'LightLaunchpad.HistoryPersistence.Tests.exe'
$llpDataDirectory = Join-Path $llpTempRoot 'data'

try {
    New-Item -ItemType Directory -Path $llpTempRoot, $llpDataDirectory | Out-Null
    $llpGpp = (where.exe g++ | Select-Object -First 1)
    if (-not $llpGpp) { throw 'g++ was not found.' }

    Push-Location $llpRepoRoot
    try {
        & $llpGpp `
            'tests\LightLaunchpad.NativeUi.Tests\HistoryPersistence.Tests.cpp' `
            'src\LightLaunchpad.NativeUi\HistoryPersistence.cpp' `
            'src\LightLaunchpad.NativeUi\SearchIndex.cpp' `
            'src\LightLaunchpad.NativeUi\ShellBroker.cpp' `
            'src\LightLaunchpad.NativeUi\Catalog.cpp' `
            'src\LightLaunchpad.NativeUi\Persistence.cpp' `
            -I 'src\LightLaunchpad.NativeUi' -I 'src\third_party' `
            -std=c++17 -finput-charset=UTF-8 -fexec-charset=UTF-8 -municode `
            -static -static-libgcc -static-libstdc++ -O2 `
            -lshell32 -lshlwapi -lcomctl32 -luser32 -lgdi32 -lole32 -loleaut32 -luuid `
            -o $llpTestExe
        if ($LASTEXITCODE -ne 0) { throw "HistoryPersistence test compilation failed with exit code $LASTEXITCODE." }
    }
    finally { Pop-Location }

    & $llpTestExe $llpDataDirectory
    if ($LASTEXITCODE -ne 0) { throw "HistoryPersistence production C++ tests failed with exit code $LASTEXITCODE." }
}
finally {
    if (Test-Path -LiteralPath $llpTempRoot) {
        $llpResolvedTemp = (Get-Item -LiteralPath $llpTempRoot -Force).FullName
        if ((Split-Path -Parent $llpResolvedTemp).TrimEnd('\') -ne $llpTempParent -or
            (Split-Path -Leaf $llpResolvedTemp) -ne $llpTempName) {
            throw "Refusing to clean unexpected test directory $llpResolvedTemp."
        }
        $llpCleanupItems = @(Get-Item -LiteralPath $llpResolvedTemp -Force) + @(Get-ChildItem -LiteralPath $llpResolvedTemp -Force)
        foreach ($llpCleanupItem in $llpCleanupItems) {
            if (($llpCleanupItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Refusing to clean reparse-point test output $($llpCleanupItem.FullName)."
            }
            if ($llpCleanupItem.PSIsContainer -and $llpCleanupItem.FullName -ne $llpResolvedTemp -and
                $llpCleanupItem.FullName -ne $llpDataDirectory) {
                throw "Refusing to clean unexpected test child directory $($llpCleanupItem.FullName)."
            }
        }
        foreach ($llpCleanupFile in @(Get-ChildItem -LiteralPath $llpDataDirectory -Force)) {
            if ($llpCleanupFile.PSIsContainer -or
                ($llpCleanupFile.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -ne 0) {
                throw "Refusing to clean unexpected test data child $($llpCleanupFile.FullName)."
            }
        }
        Remove-Item -LiteralPath $llpResolvedTemp -Recurse -Force
    }
}
