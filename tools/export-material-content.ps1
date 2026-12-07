[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$OutputDirectory,
    [Parameter(Mandatory = $true)][string]$NativeSourceManifestPath,
    [string]$ActualDiagnosticsPath = '',
    [string]$ProducerDirectory = '',
    [switch]$BuildOnly
)
$ErrorActionPreference = 'Stop'
$llpRepo = Split-Path -Parent $PSScriptRoot
$llpOutput = [IO.Path]::GetFullPath($OutputDirectory)
$llpGold = Get-Content -LiteralPath $NativeSourceManifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
$llpTokens = $null; $llpErrors = $null
$llpMeasureTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'measure-material-content.ps1'), [ref]$llpTokens, [ref]$llpErrors)
if ($llpErrors.Count) { throw ($llpErrors | Out-String) }
foreach ($llpFunctionName in @('Get-LlpContentStyle', 'Assert-LlpContentStyle', 'Assert-LlpContentFocus', 'Assert-LlpAuxiliaryPresentation', 'Assert-LlpContentPresentation', 'Get-LlpContentRegionInk', 'Get-LlpContentGeometry', 'Assert-LlpContentSources')) {
    $llpFunction = $llpMeasureTree.FindAll({ param($llpNode) $llpNode -is [Management.Automation.Language.FunctionDefinitionAst] -and $llpNode.Name -eq $llpFunctionName }, $true) | Select-Object -First 1
    if ($null -eq $llpFunction) { throw "Missing actual acceptance helper $llpFunctionName." }
    . ([scriptblock]::Create($llpFunction.Extent.Text))
}
function Get-LlpCompiledSources {
    return @('MaterialRenderer.cpp', 'MaterialRenderer.h', 'GlassOptics.hlsl', 'GlassOpticsShader.h', 'GlassOptics.cpp', 'GlassOptics.h', 'BackdropCaptureRegion.h', 'PhysicalCaptureRegion.h', 'BlurPlan.h') | ForEach-Object {
        $llpPath = 'src/LightLaunchpad.NativeUi/' + $_
        [pscustomobject]@{ path = $llpPath; sha256 = (Get-FileHash -LiteralPath (Join-Path $llpRepo $llpPath) -Algorithm SHA256).Hash }
    }
}
function Get-LlpProducerInputs {
    return @('tests/LightLaunchpad.NativeUi.Tests/MaterialContentExporter.cpp', 'tests/LightLaunchpad.NativeUi.Tests/LaunchProbeTarget.cpp', 'src/LightLaunchpad.NativeUi/ShellBroker.cpp', 'src/LightLaunchpad.NativeUi/AdaptiveEnvironment.cpp', 'src/LightLaunchpad.NativeUi/SceneGeometry.cpp', 'src/LightLaunchpad.NativeUi/Persistence.cpp', 'src/LightLaunchpad.NativeUi/Catalog.cpp', 'src/LightLaunchpad.NativeUi/SearchIndex.cpp') | ForEach-Object {
        [pscustomobject]@{ path = $_; sha256 = (Get-FileHash -LiteralPath (Join-Path $llpRepo $_) -Algorithm SHA256).Hash }
    }
}
function Assert-LlpOrdinaryDirectory([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path -PathType Container)) { [void](New-Item -ItemType Directory -Path $Path) }
    $llpItem = Get-Item -LiteralPath $Path -Force
    if (-not $llpItem.PSIsContainer -or ($llpItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Refusing exporter output through a non-ordinary directory.' }
}
function ConvertTo-LlpNativeOutputArgument([string]$OutputFile) {
    $llpAbsoluteOutput = [IO.Path]::GetFullPath($OutputFile)
    if ([IO.Path]::GetPathRoot($llpAbsoluteOutput) -ine [IO.Path]::GetPathRoot($llpRepo)) { throw 'Native compiler output cannot be expressed relative to the repository across volumes.' }
    $llpBaseUri = [Uri]::new($llpRepo.TrimEnd([IO.Path]::DirectorySeparatorChar) + [IO.Path]::DirectorySeparatorChar)
    $llpOutputUri = [Uri]::new($llpAbsoluteOutput)
    $llpRelativeUri = $llpBaseUri.MakeRelativeUri($llpOutputUri)
    if ($llpRelativeUri.IsAbsoluteUri) { throw 'Native compiler output could not be made repository-relative.' }
    return [Uri]::UnescapeDataString($llpRelativeUri.ToString()).Replace('/', [IO.Path]::DirectorySeparatorChar)
}
Assert-LlpOrdinaryDirectory $llpOutput
if ([string]::IsNullOrWhiteSpace($ProducerDirectory)) {
    $llpProducerRoot = $llpOutput
    foreach ($llpName in @('MaterialContentExporter.exe', 'LaunchProbeTarget.exe', 'producer.json')) {
        if (Test-Path -LiteralPath (Join-Path $llpProducerRoot $llpName)) { throw 'Compile the content producer in a fresh directory; existing outputs are not overwritten.' }
    }
    $llpBeforeSources = @(Get-LlpCompiledSources)
    $llpBeforeInputs = @(Get-LlpProducerInputs)
    Assert-LlpContentSources $llpGold ([pscustomobject]@{ productionSources = $llpBeforeSources }) $llpGold
    $llpBuildTokens = $null; $llpBuildErrors = $null
    $llpBuildTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'build-native-ui.ps1'), [ref]$llpBuildTokens, [ref]$llpBuildErrors)
    if ($llpBuildErrors.Count) { throw ($llpBuildErrors | Out-String) }
    $llpToolchainFunction = $llpBuildTree.FindAll({ param($llpNode) $llpNode -is [Management.Automation.Language.FunctionDefinitionAst] -and $llpNode.Name -eq 'Resolve-NativeToolchain' }, $true) | Select-Object -First 1
    . ([scriptblock]::Create($llpToolchainFunction.Extent.Text))
    $llpCompiler = (Resolve-NativeToolchain).Gpp
    $llpDriver = Join-Path $llpProducerRoot 'MaterialContentExporter.exe'
    $llpFixture = Join-Path $llpProducerRoot 'LaunchProbeTarget.exe'
    $llpDriverArgument = ConvertTo-LlpNativeOutputArgument $llpDriver
    $llpFixtureArgument = ConvertTo-LlpNativeOutputArgument $llpFixture
    Push-Location $llpRepo
    try {
        & $llpCompiler 'tests\LightLaunchpad.NativeUi.Tests\MaterialContentExporter.cpp' 'src\LightLaunchpad.NativeUi\MaterialRenderer.cpp' 'src\LightLaunchpad.NativeUi\GlassOptics.cpp' 'src\LightLaunchpad.NativeUi\AdaptiveEnvironment.cpp' 'src\LightLaunchpad.NativeUi\SceneGeometry.cpp' 'src\LightLaunchpad.NativeUi\Persistence.cpp' 'src\LightLaunchpad.NativeUi\Catalog.cpp' 'src\LightLaunchpad.NativeUi\SearchIndex.cpp' '-I' 'src\LightLaunchpad.NativeUi' '-I' 'src\third_party' '-DLLP_MATERIAL_TESTING' '-std=c++17' '-finput-charset=UTF-8' '-fexec-charset=UTF-8' '-municode' '-static' '-static-libgcc' '-static-libstdc++' '-O2' '-ffunction-sections' '-fdata-sections' '-Wl,--gc-sections' '-s' '-lshell32' '-lshlwapi' '-lcomctl32' '-luser32' '-lgdi32' '-ldwmapi' '-ld2d1' '-ldwrite' '-ld3d11' '-ldxgi' '-ldcomp' '-lole32' '-loleaut32' '-luuid' '-ladvapi32' '-o' $llpDriverArgument
        if ($LASTEXITCODE -ne 0) { throw "Actual content exporter native compilation failed: $LASTEXITCODE." }
        & $llpCompiler 'tests\LightLaunchpad.NativeUi.Tests\LaunchProbeTarget.cpp' '-std=c++17' '-municode' '-mwindows' '-static' '-static-libgcc' '-static-libstdc++' '-O2' '-s' '-o' $llpFixtureArgument
        if ($LASTEXITCODE -ne 0) { throw "Independent no-resource fixture compilation failed: $LASTEXITCODE." }
    } finally { Pop-Location }
    $llpAfterSources = @(Get-LlpCompiledSources)
    $llpAfterInputs = @(Get-LlpProducerInputs)
    if (($llpBeforeSources | ConvertTo-Json -Compress) -ne ($llpAfterSources | ConvertTo-Json -Compress) -or ($llpBeforeInputs | ConvertTo-Json -Compress) -ne ($llpAfterInputs | ConvertTo-Json -Compress)) { throw 'Source bytes changed during producer compilation; retaining failed outputs without a valid producer manifest.' }
    $llpProducer = [ordered]@{ schemaVersion = 1; productionSources = $llpBeforeSources; producerInputs = $llpBeforeInputs; executableSha256 = (Get-FileHash -LiteralPath $llpDriver -Algorithm SHA256).Hash; fixtureExeSha256 = (Get-FileHash -LiteralPath $llpFixture -Algorithm SHA256).Hash; compiler = $llpCompiler }
    $llpProducer | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $llpProducerRoot 'producer.json') -Encoding UTF8
} else {
    if ($BuildOnly) { throw 'BuildOnly cannot reuse an existing producer.' }
    $llpProducerRoot = (Resolve-Path -LiteralPath $ProducerDirectory).ProviderPath
    $llpProducer = Get-Content -LiteralPath (Join-Path $llpProducerRoot 'producer.json') -Raw -Encoding UTF8 | ConvertFrom-Json
    $llpDriver = Join-Path $llpProducerRoot 'MaterialContentExporter.exe'
    $llpFixture = Join-Path $llpProducerRoot 'LaunchProbeTarget.exe'
}
if ($BuildOnly) { Write-Output "PASS MaterialContentProducer_CompiledOnly directory=$llpProducerRoot"; return }
if ([string]::IsNullOrWhiteSpace($ActualDiagnosticsPath)) { throw 'ActualDiagnosticsPath is mandatory for actual renderer export.' }
$llpActualPath = (Resolve-Path -LiteralPath $ActualDiagnosticsPath).ProviderPath
$llpActual = Get-Content -LiteralPath $llpActualPath -Raw -Encoding UTF8 | ConvertFrom-Json
Assert-LlpContentSources $llpGold $llpProducer $llpActual
Assert-LlpContentPresentation $llpActual
foreach ($llpFile in @($llpDriver, $llpFixture)) {
    $llpFileItem = Get-Item -LiteralPath $llpFile -Force
    if ($llpFileItem.PSIsContainer -or ($llpFileItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Producer executable/fixture must be an ordinary file.' }
}
if ((Get-FileHash -LiteralPath $llpDriver -Algorithm SHA256).Hash -ine [string]$llpProducer.executableSha256 -or (Get-FileHash -LiteralPath $llpFixture -Algorithm SHA256).Hash -ine [string]$llpProducer.fixtureExeSha256) { throw 'Producer executable or independent fixture changed after compilation.' }
foreach ($llpName in @('content.bgra', 'overlay.bgra', 'fixture-icon.bgra', 'native-export.json', 'content.png', 'overlay.png', 'fixture-icon.png', 'manifest.json')) {
    if (Test-Path -LiteralPath (Join-Path $llpOutput $llpName)) { throw 'Actual coverage export requires a fresh output directory; retained outputs are not overwritten.' }
}
$llpStdout = Join-Path $llpOutput 'producer.stdout.log'
$llpStderr = Join-Path $llpOutput 'producer.stderr.log'
$llpArguments = @($llpActualPath, $llpOutput, $llpFixture) | ForEach-Object { '"' + $_.Replace('"', '\"') + '"' }
$llpProcess = Start-Process -FilePath $llpDriver -ArgumentList $llpArguments -WindowStyle Hidden -PassThru -RedirectStandardOutput $llpStdout -RedirectStandardError $llpStderr
try {
    # Cache the owned native handle before the process can exit. WinPS5's
    # redirected Start-Process wrapper otherwise may expose a null ExitCode.
    $llpOwnedHandle = $llpProcess.Handle
    if ($llpOwnedHandle -eq [IntPtr]::Zero) { throw 'Actual content exporter did not yield a valid owned process handle.' }
    if (-not $llpProcess.WaitForExit(30000)) { throw 'Actual DrawContent/DrawOverlay exporter exceeded 30 seconds.' }
    $llpProcess.WaitForExit()
    $llpProcess.Refresh()
    $llpExitCode = $llpProcess.ExitCode
    if ($null -eq $llpExitCode) { throw 'Actual content exporter completed without an observable exit code; retained output is not a passing export.' }
    if ($llpExitCode -ne 0) { throw "Actual renderer exporter failed exit=$llpExitCode`: $(Get-Content -LiteralPath $llpStderr -Raw)" }
} finally { if (-not $llpProcess.HasExited) { Stop-Process -Id $llpProcess.Id -Force; $llpProcess.WaitForExit() }; $llpProcess.Dispose() }
$llpNativeExport = Get-Content -LiteralPath (Join-Path $llpOutput 'native-export.json') -Raw -Encoding UTF8 | ConvertFrom-Json
Assert-LlpContentStyle $llpActual $llpNativeExport.compiledStyle
Assert-LlpContentPresentation $llpActual $llpNativeExport.contentPresentation
Assert-LlpAuxiliaryPresentation $llpActual $llpNativeExport.auxiliaryPresentation
if ([string]$llpNativeExport.focus -cne [string]$llpActual.focus -or $llpNativeExport.resultKeyboardFocused -isnot [bool] -or $llpNativeExport.resultKeyboardFocused -ne $llpActual.resultKeyboardFocused) { throw 'Native coverage fabricated result focus rather than preserving the actual host focus target.' }
if ([int]$llpNativeExport.width -ne ([int]$llpActual.viewport.right - [int]$llpActual.viewport.left) -or [int]$llpNativeExport.height -ne ([int]$llpActual.viewport.bottom - [int]$llpActual.viewport.top) -or [int]$llpNativeExport.iconSizePx -ne [int]$llpActual.contentRaster.iconSizePx) { throw 'Actual native coverage export dimensions differ from the submitted scene.' }
Add-Type -TypeDefinition @'
using System;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
public static class LlpMaterialPremultipliedPng {
    public static void Save(string input, string output, int width, int height) {
        byte[] pixels = File.ReadAllBytes(input);
        if (width <= 0 || height <= 0 || pixels.Length != checked(width * height * 4)) throw new InvalidOperationException("Native BGRA viewport byte count mismatch.");
        for (int p = 0; p < pixels.Length; p += 4) {
            int alpha = pixels[p + 3];
            for (int c = 0; c < 3; ++c) pixels[p + c] = alpha == 0 ? (byte)0 : (byte)Math.Min(255, (pixels[p + c] * 255 + alpha / 2) / alpha);
        }
        using (var bitmap = new Bitmap(width, height, PixelFormat.Format32bppArgb)) {
            var bits = bitmap.LockBits(new Rectangle(0, 0, width, height), ImageLockMode.WriteOnly, PixelFormat.Format32bppArgb);
            try { if (bits.Stride != width * 4) throw new InvalidOperationException("Unsupported PNG encoder stride."); Marshal.Copy(pixels, 0, bits.Scan0, pixels.Length); }
            finally { bitmap.UnlockBits(bits); }
            bitmap.Save(output, ImageFormat.Png);
        }
    }
}
'@ -ReferencedAssemblies System.Drawing
$llpWidth = [int]$llpActual.viewport.right - [int]$llpActual.viewport.left
$llpHeight = [int]$llpActual.viewport.bottom - [int]$llpActual.viewport.top
$llpIconSize = [int]$llpActual.contentRaster.iconSizePx
foreach ($llpLayer in @('content', 'overlay', 'fixture-icon')) {
    $llpLayerWidth = if ($llpLayer -eq 'fixture-icon') { $llpIconSize } else { $llpWidth }
    $llpLayerHeight = if ($llpLayer -eq 'fixture-icon') { $llpIconSize } else { $llpHeight }
    [LlpMaterialPremultipliedPng]::Save((Join-Path $llpOutput ($llpLayer + '.bgra')), (Join-Path $llpOutput ($llpLayer + '.png')), $llpLayerWidth, $llpLayerHeight)
}
$llpGeometry = Get-LlpContentGeometry $llpActual
$llpActualInk = Get-LlpContentRegionInk $llpActual
$llpRegions = foreach ($llpName in $llpActualInk.Keys) {
    $llpIsFocus = $llpName -in @('focus-rim', 'auxiliary-focus-rim')
    $llpInk = $llpActualInk[$llpName]
    [ordered]@{ name = $llpName; kind = if ($llpIsFocus) { 'focus' } else { 'glyph' }; foregroundSlot = switch ($llpName) { 'auxiliary-text' { 'auxiliaryText' }; 'auxiliary-focus-rim' { 'auxiliaryRim' }; 'focus-rim' { 'focusRim' }; default { 'text' } }; coveragePng = if ($llpIsFocus) { 'overlay.png' } else { 'content.png' }; bounds = $llpGeometry.regions[$llpName]; contrastMode = $llpInk.contrastMode; haloEnabled = $llpInk.haloEnabled; haloRadiusPixels = if (-not $llpInk.haloEnabled) { 0.0 } elseif ($llpIsFocus) { $llpGeometry.style.focusHaloRadiusPixels } else { $llpGeometry.style.textHaloRadiusPixels } }
}
$llpPlacements = foreach ($llpName in $llpGeometry.icons.Keys) { [ordered]@{ name = $llpName; iconBounds = $llpGeometry.icons[$llpName].iconBounds; tileBounds = $llpGeometry.icons[$llpName].tileBounds } }
$llpContent = [ordered]@{ query = 'Flow'; focus = [string]$llpActual.focus; resultKeyboardFocused = [bool]$llpActual.resultKeyboardFocused }
if ([string]$llpActual.focus -ceq 'results') { $llpContent.focusedTitle = 'Flow Beta'; $llpContent.unfocusedTitle = 'Flow Alpha' } else { $llpContent.firstTitle = 'Flow Beta'; $llpContent.secondTitle = 'Flow Alpha' }
$llpManifest = [ordered]@{ schemaVersion = 1; nativeUiExecutableSha256 = [string]$llpActual.executableSha256; productionSources = @($llpProducer.productionSources); producerExecutableSha256 = [string]$llpProducer.executableSha256; producerInputs = @($llpProducer.producerInputs); effectiveDpi = [int]$llpActual.effectiveDpi; compiledStyle = $llpNativeExport.compiledStyle; contentPresentation = $llpNativeExport.contentPresentation; viewport = [ordered]@{ width = $llpWidth; height = $llpHeight }; scene = $llpActual.scene; searchPresentation = $llpActual.searchPresentation; solidSurface = [bool]$llpActual.solidSurface; content = $llpContent; regions = @($llpRegions); fixtureIcon = [ordered]@{ templatePng = 'fixture-icon.png'; source = 'independent-no-resource-LaunchProbeTarget.exe-through-production-ShellBroker-LoadItemIcon-and-RasterizeIcon'; fixtureExeSha256 = [string]$llpProducer.fixtureExeSha256; placements = @($llpPlacements) } }
$llpManifest.auxiliaryPresentation = $llpNativeExport.auxiliaryPresentation
$llpManifest.auxiliaryCoverageScope = if ([bool]$llpActual.solidSurface) { 'unavailable-actual-host-solid-auxiliary-paint-not-exported' } elseif ($llpActual.auxiliaryPresentation.focused) { 'actual-auxiliary-glyph-and-focused-rim' } else { 'actual-auxiliary-glyph-unfocused-optical-border-not-focus-indicator' }
$llpManifest | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath (Join-Path $llpOutput 'manifest.json') -Encoding UTF8
Write-Output "PASS MaterialContent_ActualProductionExport manifest=$(Join-Path $llpOutput 'manifest.json')"
