#Requires -Version 5.1
<#
.SYNOPSIS
LightLaunchpad 2.0 unified first-class production build script (zero prepare-host.ps1, zero ImGui).
#>
[CmdletBinding()]
param(
    [string]$ProductVersion = "2.0.0",
    [string]$OutputDirectory = "release/native-ui",
    [string]$BuildCommit = "",
    [ValidateSet('Development', 'Stable')]
    [string]$BuildChannel = "Stable",
    [switch]$Rebuild,
    [switch]$InstallAndLaunch
)

$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot
$nativeRoot = Join-Path $repoRoot 'src/LightLaunchpad.NativeUi'
$renderRoot = Join-Path $nativeRoot 'render'
$thirdPartyRoot = Join-Path $repoRoot 'src/third_party'
$liquidVendorRoot = Join-Path $thirdPartyRoot 'liquiddx11'

# Auto-discover Windows SDK directory containing Presentation.h
$sdkBase = 'C:/Program Files (x86)/Windows Kits/10/Include'
$presentationSdk = $null
if (Test-Path $sdkBase) {
    $candidates = Get-ChildItem $sdkBase -Directory | Sort-Object Name -Descending
    foreach ($dir in $candidates) {
        $um = Join-Path $dir.FullName 'um'
        if (Test-Path (Join-Path $um 'Presentation.h')) {
            $presentationSdk = $um.Replace('\', '/')
            break
        }
    }
}
if (-not $presentationSdk) { throw 'Windows SDK Presentation.h not found under Windows Kits/10/Include.' }

# Locate MinGW-w64 g++ / windres
$wingetMingw = Join-Path $env:LOCALAPPDATA 'Microsoft/WinGet/Packages/BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe/mingw64'
$altMingw = 'Z:/Users/thoma/AppData/Local/Microsoft/WinGet/Packages/BrechtSanders.WinLibs.POSIX.UCRT_Microsoft.Winget.Source_8wekyb3d8bbwe/mingw64'
if (Test-Path "$wingetMingw/bin/g++.exe") {
    $mingw = $wingetMingw.Replace('\', '/')
    $env:PATH = "$mingw/bin;$env:PATH"
    $gpp = "$mingw/bin/g++.exe"
    $windres = "$mingw/bin/windres.exe"
} elseif (Test-Path "$altMingw/bin/g++.exe") {
    $mingw = $altMingw
    $env:PATH = "$mingw/bin;$env:PATH"
    $gpp = "$mingw/bin/g++.exe"
    $windres = "$mingw/bin/windres.exe"
} else {
    $gpp = (Get-Command g++.exe -ErrorAction Stop).Source
    $windres = Join-Path (Split-Path -Parent $gpp) 'windres.exe'
    $mingw = (Split-Path -Parent (Split-Path -Parent $gpp)).Replace('\', '/')
}

$gccLib = (Get-ChildItem "$mingw/lib/gcc/x86_64-w64-mingw32" -Directory -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
$linkPaths = @('-fno-use-linker-plugin', "-B$mingw/bin/")
if ($gccLib) {
    $linkPaths += "-B$($gccLib.Replace('\','/'))/"
    $linkPaths += "-L$($gccLib.Replace('\','/'))"
}
$linkPaths += "-B$mingw/x86_64-w64-mingw32/lib/"
$linkPaths += "-L$mingw/lib"
$linkPaths += "-L$mingw/x86_64-w64-mingw32/lib"

# Repo-isolated build cache directory under %TEMP%
$sha = [System.Security.Cryptography.SHA256]::Create()
$repoHash = ([BitConverter]::ToString($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($repoRoot.ToLowerInvariant()))) -replace '-', '').Substring(0, 10)
$buildRoot = Join-Path ([IO.Path]::GetTempPath()) ("LLP-v2-cache-" + $repoHash)
New-Item -ItemType Directory -Force -Path $buildRoot | Out-Null

$parts = $ProductVersion.Split('.')
$commit = if (-not [string]::IsNullOrWhiteSpace($BuildCommit)) { $BuildCommit } else { ((git -C $repoRoot rev-parse --short=12 HEAD 2>$null) -join '').Trim() }
if ([string]::IsNullOrWhiteSpace($commit)) { $commit = 'local' }
$channelLower = $BuildChannel.ToLowerInvariant()
$buildVerStr = if ($BuildChannel -eq 'Development') { "$ProductVersion-dev+$commit" } else { $ProductVersion }
$singletonName = if ($BuildChannel -eq 'Development') { "Local\\LightLaunchpad.NativeUi.SingleInstance.development.$commit" } else { "Local\\LightLaunchpad.NativeUi.SingleInstance.stable" }
$winClassName = if ($BuildChannel -eq 'Development') { "LightLaunchpadNativeUiWindow.development.$commit" } else { "LightLaunchpadNativeUiWindow.stable" }

$identityPath = Join-Path $buildRoot 'LightLaunchpad.BuildIdentity.generated.h'
$identity = @"
#pragma once
#define LLP_VERSION_MAJOR $($parts[0])
#define LLP_VERSION_MINOR $($parts[1])
#define LLP_VERSION_PATCH $($parts[2])
#define LLP_VERSION_BUILD 0
#define LLP_FILE_VERSION_COMMA $($parts[0]),$($parts[1]),$($parts[2]),0
#define LLP_FILE_VERSION_STRING "$ProductVersion.0"
#define LLP_BUILD_VERSION_STRING "$buildVerStr"
#define LLP_BUILD_VERSION_WIDE L"$buildVerStr"
#define LLP_BUILD_COMMIT_STRING "$commit"
#define LLP_BUILD_COMMIT_WIDE L"$commit"
#define LLP_BUILD_CHANNEL_STRING "$channelLower"
#define LLP_BUILD_CHANNEL_WIDE L"$channelLower"
#define LLP_SINGLETON_NAME_WIDE L"$singletonName"
#define LLP_WINDOW_CLASS_NAME_WIDE L"$winClassName"
"@
if (-not (Test-Path $identityPath) -or ([IO.File]::ReadAllText($identityPath) -cne $identity)) {
    [IO.File]::WriteAllText($identityPath, $identity, [Text.UTF8Encoding]::new($false))
}

$common = @(
    '-std=c++17','-DNDEBUG','-DUNICODE','-D_UNICODE','-finput-charset=UTF-8','-fexec-charset=UTF-8','-Os',
    '-ffunction-sections','-fdata-sections','-pthread',
    '-I', $buildRoot, '-I', $nativeRoot, '-I', $renderRoot,
    '-I', $thirdPartyRoot, '-I', $liquidVendorRoot, '-I', (Join-Path $liquidVendorRoot 'glass')
)

$units = [Collections.Generic.List[object]]::new()
foreach ($name in @(
    'LightLaunchpad.NativeUi','AdaptiveEnvironment','Catalog','EverythingBridge','HistoryPersistence',
    'ClipboardHistory','ClipboardOverlay','Hotwords','InputStats','QuickTools','SettingsStudio',
    'InteractionState','MotionTimeline','OrganizationState','Persistence','SceneGeometry',
    'SearchAccessibility','SearchIndex','ShellBroker','SpotlightAlpha','TextInput'
)) {
    $units.Add([PSCustomObject]@{ Src = (Join-Path $nativeRoot ($name + '.cpp')); Name = $name; Extra = @() })
}
$units.Add([PSCustomObject]@{ Src = (Join-Path $nativeRoot 'core/CommandRegistry.cpp'); Name = 'CommandRegistry'; Extra = @() })
foreach ($vname in @('VaultCrypto','VaultStore','BrowserDomainResolver','AutoTyper','VaultUiAndMonitor')) {
    $units.Add([PSCustomObject]@{ Src = (Join-Path $nativeRoot ("features/vault/" + $vname + ".cpp")); Name = $vname; Extra = @() })
}
$units.Add([PSCustomObject]@{ Src = (Join-Path $renderRoot 'DynamicPill.cpp'); Name = 'DynamicPill'; Extra = @() })
$units.Add([PSCustomObject]@{ Src = (Join-Path $renderRoot 'MaterialHostUtilities.cpp'); Name = 'MaterialHostUtilities'; Extra = @() })
$units.Add([PSCustomObject]@{ Src = (Join-Path $renderRoot 'InkCompositor.cpp'); Name = 'InkCompositor'; Extra = @() })
$units.Add([PSCustomObject]@{ Src = (Join-Path $renderRoot 'CompositionPresenter.cpp'); Name = 'CompositionPresenter'; Extra = @('-idirafter', $presentationSdk) })
$units.Add([PSCustomObject]@{ Src = (Join-Path $renderRoot 'LiquidMaterialRenderer.cpp'); Name = 'LiquidMaterialRenderer'; Extra = @() })
foreach ($name in @('backdrop','glass')) {
    $units.Add([PSCustomObject]@{ Src = (Join-Path $liquidVendorRoot ('glass/' + $name + '.cpp')); Name = ('glass_' + $name); Extra = @() })
}

function Test-DepFileNeedsRebuild([string]$DepFile, [DateTime]$ObjTimeUtc) {
    if (-not (Test-Path $DepFile)) { return $true }
    $raw = [IO.File]::ReadAllText($DepFile) -replace "\\\r?\n", " "
    $colon = $raw.IndexOf(': ')
    if ($colon -lt 0) { return $true }
    $rhs = $raw.Substring($colon + 2).Trim()
    # Split on unescaped whitespace while preserving escaped spaces ("\ ")
    $tokens = [regex]::Split($rhs, '(?<!\\)\s+')
    foreach ($tok in $tokens) {
        if ([string]::IsNullOrWhiteSpace($tok)) { continue }
        $hdr = $tok.Replace('\ ', ' ')
        if ((Test-Path -LiteralPath $hdr) -and ((Get-Item -LiteralPath $hdr).LastWriteTimeUtc -gt $ObjTimeUtc)) {
            return $true
        }
    }
    return $false
}

$objects = [Collections.Generic.List[string]]::new()
$compiledCount = 0
foreach ($u in $units) {
    $obj = Join-Path $buildRoot ($u.Name + '.o')
    $dep = Join-Path $buildRoot ($u.Name + '.d')
    $needsCompile = $Rebuild -or (-not (Test-Path $obj)) -or ((Get-Item $u.Src).LastWriteTimeUtc -gt (Get-Item $obj).LastWriteTimeUtc)
    if (-not $needsCompile) {
        $needsCompile = Test-DepFileNeedsRebuild $dep (Get-Item $obj).LastWriteTimeUtc
    }
    if ($needsCompile) {
        Write-Host ("  [CC] {0}" -f $u.Name)
        $extraArgs = $u.Extra
        & $gpp @common @extraArgs -MMD -MF $dep -c $u.Src -o $obj
        if ($LASTEXITCODE -ne 0) { throw "Compilation failed: $($u.Name)" }
        $compiledCount++
    }
    $objects.Add($obj)
}

# Resource incremental dependency tracking (.rc, Version.h, BuildIdentity, .manifest, .ico)
$resObj = Join-Path $buildRoot 'NativeUi.res.o'
$resInputs = @(
    (Join-Path $nativeRoot 'LightLaunchpad.NativeUi.rc'),
    (Join-Path $nativeRoot 'LightLaunchpad.Version.h'),
    (Join-Path $nativeRoot 'LightLaunchpad.NativeUi.manifest'),
    $identityPath
) + @(Get-ChildItem (Join-Path $nativeRoot 'Assets') -Filter '*.ico' -ErrorAction SilentlyContinue | ForEach-Object { $_.FullName })
$resNeedsCompile = $Rebuild -or (-not (Test-Path $resObj))
if (-not $resNeedsCompile) {
    $resTime = (Get-Item $resObj).LastWriteTimeUtc
    foreach ($ri in $resInputs) {
        if ((Test-Path -LiteralPath $ri) -and ((Get-Item -LiteralPath $ri).LastWriteTimeUtc -gt $resTime)) {
            $resNeedsCompile = $true; break
        }
    }
}
if ($resNeedsCompile) {
    Write-Host "  [RC] LightLaunchpad.NativeUi.rc"
    Push-Location $repoRoot
    try {
        & $windres 'src/LightLaunchpad.NativeUi/LightLaunchpad.NativeUi.rc' -I $buildRoot -I 'src/LightLaunchpad.NativeUi' -O coff -o $resObj
        if ($LASTEXITCODE -ne 0) { throw "windres failed" }
    } finally { Pop-Location }
}
$objects.Add($resObj)

$tmpExe = Join-Path $buildRoot 'LightLaunchpad.NativeUi.exe'
Write-Host ("Linking {0} objects ({1} recompiled)..." -f $objects.Count, $compiledCount)
& $gpp @objects @linkPaths -municode -mwindows -static -static-libgcc -static-libstdc++ -pthread '-Wl,--gc-sections' -s `
    -lshell32 -lshlwapi -lcomctl32 -lcomdlg32 -luser32 -lgdi32 -lmsimg32 -ldwmapi -ld2d1 -ldwrite `
    -ld3d11 -ldxgi -ldxguid -ldcomp -ld3dcompiler -lmincore -limm32 -lole32 -loleaut32 -luiautomationcore -luxtheme -ladvapi32 -luuid -lwinmm -lwindowscodecs -lbcrypt -lcrypt32 -lwtsapi32 `
    -o $tmpExe
if ($LASTEXITCODE -ne 0) { throw "Linking failed" }

$outDir = if ([IO.Path]::IsPathRooted($OutputDirectory)) { $OutputDirectory } else { Join-Path $repoRoot $OutputDirectory }
New-Item -ItemType Directory -Force -Path $outDir | Out-Null
$outExe = Join-Path $outDir 'LightLaunchpad.NativeUi.exe'
Copy-Item $tmpExe $outExe -Force

$fi = Get-Item $outExe
Write-Host ("Built {0}: {1:N0} bytes ({2:N2} MB)" -f $fi.Name, $fi.Length, ($fi.Length / 1MB))

if ($InstallAndLaunch) {
    $installDir = Join-Path $env:LOCALAPPDATA 'Programs/LightLaunchpad'
    $installExe = Join-Path $installDir 'LightLaunchpad.NativeUi.exe'
    Get-Process -Name 'LightLaunchpad.NativeUi' -ErrorAction SilentlyContinue | Stop-Process -Force
    Start-Sleep -Milliseconds 300
    New-Item -ItemType Directory -Force -Path $installDir | Out-Null
    Copy-Item $outExe $installExe -Force
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $installExe
    $psi.UseShellExecute = $true
    [System.Diagnostics.Process]::Start($psi) | Out-Null
    Start-Sleep -Milliseconds 1500
    $proc = Get-Process -Name 'LightLaunchpad.NativeUi' -ErrorAction SilentlyContinue | Select-Object -First 1
    if ($proc) {
        Write-Host ("Installed & running (silent tray) PID={0}, PrivateMemory={1:N2} MiB" -f $proc.Id, ($proc.PrivateMemorySize64 / 1MB))
    }
}
