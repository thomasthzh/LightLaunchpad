param(
    [string]$FxcPath = 'C:\Program Files (x86)\Windows Kits\10\bin\10.0.26100.0\x64\fxc.exe',
    [string]$IncludeDirectory = 'C:\Program Files (x86)\Windows Kits\10\Include\10.0.26100.0\um'
)

# Optional developer regeneration only; production builds consume the embedded
# header and do not require the Windows SDK or a runtime shader compiler.
$ErrorActionPreference = 'Stop'
$llpCompiler = (Resolve-Path -LiteralPath $FxcPath -ErrorAction Stop).ProviderPath
$llpInclude = (Resolve-Path -LiteralPath $IncludeDirectory -ErrorAction Stop).ProviderPath
if (-not (Test-Path -LiteralPath $llpCompiler -PathType Leaf) -or
    -not (Test-Path -LiteralPath (Join-Path $llpInclude 'd2d1effecthelpers.hlsli') -PathType Leaf)) {
    throw 'FXC and the Direct2D effect helper header are required to regenerate the shader.'
}
$llpRepoRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
Push-Location $llpRepoRoot
try {
    $llpGeneratedDirectory = Join-Path (Join-Path $llpRepoRoot 'artifacts\shader-generation') ([Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force -Path $llpGeneratedDirectory | Out-Null
    $llpOpticalHeader = Join-Path $llpGeneratedDirectory 'optical.h'
    $llpKawaseHeader = Join-Path $llpGeneratedDirectory 'kawase.h'
    & $llpCompiler /nologo /T ps_4_0 /E main /D D2D_FULL_SHADER /D D2D_ENTRY=main `
        /I $llpInclude /Qstrip_reflect /Qstrip_debug /Vn GlassOpticsShader `
        /Fh $llpOpticalHeader 'src\LightLaunchpad.NativeUi\GlassOptics.hlsl'
    if ($LASTEXITCODE -ne 0) { throw 'Glass shader compilation failed.' }
    & $llpCompiler /nologo /T ps_4_0 /E main /D D2D_FULL_SHADER /D D2D_ENTRY=main /D LLP_KAWASE_PASS=1 `
        /I $llpInclude /Qstrip_reflect /Qstrip_debug /Vn GlassKawaseShader `
        /Fh $llpKawaseHeader 'src\LightLaunchpad.NativeUi\GlassOptics.hlsl'
    if ($LASTEXITCODE -ne 0) { throw 'Linear-light blur shader compilation failed.' }
    # Mechanical generated output only; no runtime shader compiler is shipped.
    [IO.File]::WriteAllText((Join-Path $llpRepoRoot 'src\LightLaunchpad.NativeUi\GlassOpticsShader.h'),
        [IO.File]::ReadAllText($llpOpticalHeader) + [Environment]::NewLine + [IO.File]::ReadAllText($llpKawaseHeader))
    Get-FileHash -LiteralPath 'src\LightLaunchpad.NativeUi\GlassOptics.hlsl','src\LightLaunchpad.NativeUi\GlassOpticsShader.h' -Algorithm SHA256
}
finally { Pop-Location }
