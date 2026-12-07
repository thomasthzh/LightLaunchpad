param([string]$LegacyReaderChildDirectory = '')
$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
if ($PSVersionTable.PSVersion.Major -ne 5) { throw 'Run this publication regression with Windows PowerShell 5, not another reader implementation.' }
$llpArtifactsRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..\artifacts'))
if ((Get-Item -LiteralPath $llpArtifactsRoot -Force).Attributes -band [IO.FileAttributes]::ReparsePoint) { throw 'Publication fixtures require an ordinary artifacts directory.' }

if (-not [string]::IsNullOrWhiteSpace($LegacyReaderChildDirectory)) {
    $llpChildRoot = (Resolve-Path -LiteralPath $LegacyReaderChildDirectory).ProviderPath
    $llpChildItem = Get-Item -LiteralPath $llpChildRoot -Force
    if (-not $llpChildItem.PSIsContainer -or ($llpChildItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -or
        [IO.Path]::GetDirectoryName($llpChildRoot) -ine $llpArtifactsRoot -or [IO.Path]::GetFileName($llpChildRoot) -notmatch '^ready-publication-[a-f0-9]{32}$') { throw 'Legacy reader child is not inside its exact owned publication fixture.' }
    $llpLegacyReady = Join-Path $llpChildRoot 'legacy-ready.json'
    $llpReaderOpen = Join-Path $llpChildRoot 'legacy-reader-open.txt'
    $llpReaderRelease = Join-Path $llpChildRoot 'legacy-reader-release.txt'
    $llpLegacyHeld = $false
    $llpLegacyLines = @(Get-Content -LiteralPath $llpLegacyReady -Encoding UTF8 -ReadCount 1 | ForEach-Object {
        if (-not $llpLegacyHeld) {
            $llpLegacyHeld = $true
            [IO.File]::WriteAllText($llpReaderOpen, 'WinPS5 Get-Content pipeline holds its first-line reader.', [Text.Encoding]::UTF8)
            $llpReleaseDeadline = [DateTime]::UtcNow.AddSeconds(15)
            while (-not [IO.File]::Exists($llpReaderRelease) -and [DateTime]::UtcNow -lt $llpReleaseDeadline) { Start-Sleep -Milliseconds 10 }
            if (-not [IO.File]::Exists($llpReaderRelease)) { throw 'Owned legacy reader was not released within its bounded fixture timeout.' }
        }
        $_
    })
    [IO.File]::WriteAllText((Join-Path $llpChildRoot 'legacy-reader-output.json'), [string]::Join([Environment]::NewLine, [string[]]$llpLegacyLines), [Text.Encoding]::UTF8)
    Write-Output "PASS LegacyReaderChild WinPSVersion=$($PSVersionTable.PSVersion)"
    return
}

$llpFixtureRoot = Join-Path $llpArtifactsRoot ('ready-publication-' + [Guid]::NewGuid().ToString('N'))
[void](New-Item -ItemType Directory -Path $llpFixtureRoot)
[void](Start-Transcript -LiteralPath (Join-Path $llpFixtureRoot 'publication-test.log'))
Write-Output "METRIC ReadyPublication fixture=$llpFixtureRoot WinPSVersion=$($PSVersionTable.PSVersion)"
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class LlpReadyPublicationNative {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true, EntryPoint = "MoveFileExW")]
    [return: MarshalAs(UnmanagedType.Bool)]
    private static extern bool MoveFileEx(string source, string destination, uint flags);
    public static int[] Replace(string source, string destination) {
        bool succeeded = MoveFileEx(source, destination, 9); // REPLACE_EXISTING | WRITE_THROUGH, exactly production.
        int error = succeeded ? 0 : Marshal.GetLastWin32Error();
        return new int[] { succeeded ? 1 : 0, error };
    }
}
'@

$llpOldJson = "{`n  `"materialPresentedSceneGeneration`": 15`n}"
$llpNewJson = "{`n  `"materialPresentedSceneGeneration`": 16`n}"
$llpLegacyReady = Join-Path $llpFixtureRoot 'legacy-ready.json'
$llpLegacyTemporary = Join-Path $llpFixtureRoot 'legacy-ready.json.tmp'
[IO.File]::WriteAllText($llpLegacyReady, $llpOldJson, [Text.Encoding]::UTF8)
[IO.File]::WriteAllText($llpLegacyTemporary, $llpNewJson, [Text.Encoding]::UTF8)
$llpChildArguments = @('-NoProfile', '-ExecutionPolicy', 'Bypass', '-File', ('"' + $PSCommandPath + '"'), '-LegacyReaderChildDirectory', ('"' + $llpFixtureRoot + '"'))
$llpReaderProcess = Start-Process -FilePath 'powershell.exe' -ArgumentList $llpChildArguments -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $llpFixtureRoot 'legacy-reader.stdout.log') -RedirectStandardError (Join-Path $llpFixtureRoot 'legacy-reader.stderr.log')
try {
    $llpOwnedHandle = $llpReaderProcess.Handle
    if ($llpOwnedHandle -eq [IntPtr]::Zero) { throw 'Owned WinPS5 reader did not expose a process handle.' }
    $llpOpenDeadline = [DateTime]::UtcNow.AddSeconds(10)
    while (-not [IO.File]::Exists((Join-Path $llpFixtureRoot 'legacy-reader-open.txt')) -and -not $llpReaderProcess.HasExited -and [DateTime]::UtcNow -lt $llpOpenDeadline) { Start-Sleep -Milliseconds 10 }
    if (-not [IO.File]::Exists((Join-Path $llpFixtureRoot 'legacy-reader-open.txt'))) { throw 'Actual WinPS5 Get-Content did not reach its held first-line pipeline.' }
    $llpLegacyReplace = [LlpReadyPublicationNative]::Replace($llpLegacyTemporary, $llpLegacyReady)
    Write-Output "METRIC ReadyPublication legacyGetContentReplaceSucceeded=$($llpLegacyReplace[0] -eq 1) win32Error=$($llpLegacyReplace[1]) flags=9 actualWinPS5=True"
    [ordered]@{ source = 'actual-WinPS5-GetContent-ReadCount1-held-first-line-file-publication-only'; winPSVersion = [string]$PSVersionTable.PSVersion; replaceSucceeded = $llpLegacyReplace[0] -eq 1; win32Error = $llpLegacyReplace[1]; moveFileFlags = 9 } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $llpFixtureRoot 'legacy-result.json') -Encoding UTF8
} finally {
    [IO.File]::WriteAllText((Join-Path $llpFixtureRoot 'legacy-reader-release.txt'), 'release', [Text.Encoding]::UTF8)
    if (-not $llpReaderProcess.WaitForExit(10000)) { Stop-Process -Id $llpReaderProcess.Id -Force; $llpReaderProcess.WaitForExit(); throw 'Owned legacy file-reader child did not exit after release.' }
    $llpReaderProcess.WaitForExit()
    $llpReaderProcess.Refresh()
    $llpReaderExit = $llpReaderProcess.ExitCode
    $llpReaderProcess.Dispose()
}
if ($null -eq $llpReaderExit -or $llpReaderExit -ne 0) { throw "Owned WinPS5 file-reader child failed exit=$llpReaderExit." }
if ($llpLegacyReplace[0] -ne 0 -or $llpLegacyReplace[1] -eq 0) { throw 'The held actual WinPS5 Get-Content reader did not reproduce the proposed atomic-replace conflict.' }
if ((Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $llpFixtureRoot 'legacy-reader-output.json') | ConvertFrom-Json).materialPresentedSceneGeneration -ne 15) { throw 'Legacy held reader did not preserve its actual generation-15 file.' }

$llpTokens = $null; $llpErrors = $null
$llpFlowTree = [Management.Automation.Language.Parser]::ParseFile((Join-Path $PSScriptRoot 'SpotlightFlowBehavior.Tests.ps1'), [ref]$llpTokens, [ref]$llpErrors)
if ($llpErrors.Count) { throw ($llpErrors | Out-String) }
foreach ($llpReaderFunction in @('Open-LlpReadyStateReader', 'Get-LlpReadyState')) {
    $llpReaderAst = $llpFlowTree.FindAll({ param($n) $n -is [Management.Automation.Language.FunctionDefinitionAst] -and $n.Name -eq $llpReaderFunction }, $true) | Select-Object -First 1
    if ($null -eq $llpReaderAst) { throw "Current production evidence reader has no $llpReaderFunction; atomic generation-16 publication remains blocked by the reproduced legacy reader." }
    . ([scriptblock]::Create($llpReaderAst.Extent.Text))
}
$llpReadyPath = Join-Path $llpFixtureRoot 'shared-ready.json'
$llpSharedTemporary = Join-Path $llpFixtureRoot 'shared-ready.json.tmp'
[IO.File]::WriteAllText($llpReadyPath, $llpOldJson, [Text.Encoding]::UTF8)
[IO.File]::WriteAllText($llpSharedTemporary, $llpNewJson, [Text.Encoding]::UTF8)
$llpSharedReader = Open-LlpReadyStateReader $llpReadyPath
$llpSharedStream = $llpSharedReader.BaseStream
$llpSharedHandle = $llpSharedStream.SafeFileHandle
try {
    $llpSharedReplace = [LlpReadyPublicationNative]::Replace($llpSharedTemporary, $llpReadyPath)
    Write-Output "METRIC ReadyPublication sharedReaderReplaceSucceeded=$($llpSharedReplace[0] -eq 1) win32Error=$($llpSharedReplace[1]) flags=9"
    $llpOldState = $llpSharedReader.ReadToEnd() | ConvertFrom-Json
    if ($llpOldState.materialPresentedSceneGeneration -ne 15) { throw 'The held shared reader did not own its actual old generation-15 file.' }
} finally { $llpSharedReader.Dispose() }
if (-not $llpSharedHandle.IsClosed -or $llpSharedStream.CanRead) { throw 'Actual ready-state reader disposal did not close its owned underlying file handle.' }
if ($llpSharedReplace[0] -ne 0 -or $llpSharedReplace[1] -eq 0) { throw 'The held ShareDelete negative control did not reproduce classic open-destination replacement rejection.' }
$llpClosedReplace = [LlpReadyPublicationNative]::Replace($llpSharedTemporary, $llpReadyPath)
Write-Output "METRIC ReadyPublication disposedReaderReplaceSucceeded=$($llpClosedReplace[0] -eq 1) win32Error=$($llpClosedReplace[1]) flags=9"
if ($llpClosedReplace[0] -ne 1) { throw 'Production atomic replacement also failed after releasing every owned reader.' }
$llpClosedNewState = Get-LlpReadyState
[ordered]@{ source = 'same-production-MoveFileExW-flags9-held-vs-closed-reader-file-publication-only'; sharedDeleteHeldReplaceSucceeded = $false; heldWin32Error = $llpSharedReplace[1]; disposedReaderReplaceSucceeded = $true; oldOpenHandleSceneGeneration = $llpOldState.materialPresentedSceneGeneration; newReadyPathSceneGeneration = $llpClosedNewState.materialPresentedSceneGeneration } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $llpFixtureRoot 'shared-result.json') -Encoding UTF8
$llpNewState = Get-LlpReadyState
if ($llpNewState.materialPresentedSceneGeneration -ne 16) { throw 'The actual ready-state path did not identify newly published generation 16.' }

# Replace only at the real JSON parser entry; still call the real WinPS5 JSON
# parser. This probes actual Get-LlpReadyState handle lifetime, not a mocked
# JSON return or a claim that MoveFileEx supports held destination handles.
$llpReadyPath = Join-Path $llpFixtureRoot 'parser-ready.json'
$script:llpParserTemporary = Join-Path $llpFixtureRoot 'parser-ready.json.tmp'
[IO.File]::WriteAllText($llpReadyPath, $llpOldJson, [Text.Encoding]::UTF8)
[IO.File]::WriteAllText($script:llpParserTemporary, $llpNewJson, [Text.Encoding]::UTF8)
$script:llpJsonEntryAttemptPending = $true
$script:llpJsonEntryReplace = $null
function ConvertFrom-Json {
    param([Parameter(ValueFromPipeline = $true)][string]$InputObject)
    process {
        if ($script:llpJsonEntryAttemptPending) {
            $script:llpJsonEntryAttemptPending = $false
            $script:llpJsonEntryReplace = [LlpReadyPublicationNative]::Replace($script:llpParserTemporary, $llpReadyPath)
            Write-Host "METRIC ReadyPublication actualGetReadyJsonEntryReplaceSucceeded=$($script:llpJsonEntryReplace[0] -eq 1) win32Error=$($script:llpJsonEntryReplace[1]) flags=9"
        }
        Microsoft.PowerShell.Utility\ConvertFrom-Json -InputObject $InputObject
    }
}
try {
    $llpParserEntryState = Get-LlpReadyState
    [ordered]@{ source = 'actual-Get-LlpReadyState-at-real-WinPS5-JSON-parser-entry-file-publication-only'; replaceSucceeded = $script:llpJsonEntryReplace[0] -eq 1; win32Error = $script:llpJsonEntryReplace[1]; snapshotSceneGeneration = $llpParserEntryState.materialPresentedSceneGeneration; moveFileFlags = 9 } | Microsoft.PowerShell.Utility\ConvertTo-Json | Set-Content -LiteralPath (Join-Path $llpFixtureRoot 'parser-entry-result.json') -Encoding UTF8
    if ($script:llpJsonEntryReplace[0] -ne 1 -or $llpParserEntryState.materialPresentedSceneGeneration -ne 15) { throw 'Actual Get-LlpReadyState held the file reader into JSON parsing and blocked generation-16 publication.' }
    if ((Get-LlpReadyState).materialPresentedSceneGeneration -ne 16) { throw 'The next actual ready-state read did not see generation 16 after publication at the JSON parser seam.' }
} finally { Remove-Item -LiteralPath 'Function:\ConvertFrom-Json' }
$llpExclusiveCheck = [IO.File]::Open($llpReadyPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
$llpExclusiveCheck.Dispose()
[IO.File]::WriteAllText($llpReadyPath, '{invalid-json', [Text.Encoding]::UTF8)
if ($null -ne (Get-LlpReadyState)) { throw 'Malformed actual ready-state JSON was not rejected.' }
$llpExclusiveCheck = [IO.File]::Open($llpReadyPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
$llpExclusiveCheck.Dispose()
$llpReadyPath = Join-Path $llpFixtureRoot 'utf8-bom-ready.json'
$llpExpectedCaption = [string]([char]0x4E2D) + [char]0x6587
$llpBomJson = '{"materialPresentedSceneGeneration":16,"caption":"' + $llpExpectedCaption + '"}'
[IO.File]::WriteAllText($llpReadyPath, $llpBomJson, [Text.UTF8Encoding]::new($true))
$llpBomBytes = [IO.File]::ReadAllBytes($llpReadyPath)
if ($llpBomBytes.Length -lt 3 -or $llpBomBytes[0] -ne 0xEF -or $llpBomBytes[1] -ne 0xBB -or $llpBomBytes[2] -ne 0xBF) { throw 'The Unicode regression did not create an actual UTF8 BOM file.' }
$llpBomState = Get-LlpReadyState
if ($llpBomState.materialPresentedSceneGeneration -ne 16 -or $llpBomState.caption -cne $llpExpectedCaption) { throw 'Actual ready-state reader did not parse UTF8 BOM and Chinese text correctly.' }
$llpExclusiveCheck = [IO.File]::Open($llpReadyPath, [IO.FileMode]::Open, [IO.FileAccess]::Read, [IO.FileShare]::None)
$llpExclusiveCheck.Dispose()
$llpReadyPath = Join-Path $llpFixtureRoot 'never-created-ready.json'
if ($null -ne (Get-LlpReadyState)) { throw 'Missing actual ready-state file did not retain the null contract.' }
[ordered]@{ source = 'actual-WinPS5-GetContent-and-production-ready-reader-file-publication-only-not-native-scene-proof'; winPSVersion = [string]$PSVersionTable.PSVersion; legacyReplaceSucceeded = $false; legacyWin32Error = $llpLegacyReplace[1]; heldSharedDeleteReplaceSucceeded = $false; heldSharedDeleteWin32Error = $llpSharedReplace[1]; disposedReaderReplaceSucceeded = $true; actualGetReadyJsonEntryReplaceSucceeded = $true; oldReadSnapshotSceneGeneration = 15; newReadyPathSceneGeneration = 16; disposedOwnedHandle = $true; malformedReadDisposed = $true; utf8BomChineseReadCorrect = $true; utf8BomReadDisposed = $true; missingReadReturnedNull = $true } | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $llpFixtureRoot 'result.json') -Encoding UTF8
Write-Output "PASS ReadyStatePublication_ActualWinPS5EarlyCloseBeforeJson fixture=$llpFixtureRoot"
[void](Stop-Transcript)
