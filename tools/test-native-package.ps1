#Requires -Version 5.1
<#
.SYNOPSIS
Validates a built NativeUi executable and optional single-file release ZIP.
.DESCRIPTION
Checks actual PE headers, embedded identity, imports, isolated bounded diagnostics,
and ZIP byte identity. Does not build, install, register startup, or open the UI.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$ExecutablePath,
    [Parameter(Mandatory = $true)][ValidatePattern('^\d+\.\d+\.\d+$')][string]$ProductVersion,
    [Parameter(Mandatory = $true)][ValidatePattern('^[A-Za-z0-9._-]+$')][string]$BuildCommit,
    [Parameter(Mandatory = $true)][ValidateSet('Development', 'Stable')][string]$BuildChannel,
    [string]$ZipPath = '',
    [string]$EvidenceDirectory = ''
)

$ErrorActionPreference = 'Stop'
Set-StrictMode -Version Latest
function Assert-LlpPackage([bool]$Condition, [string]$Message) { if (-not $Condition) { throw $Message } }
$llpExecutable = (Resolve-Path -LiteralPath $ExecutablePath).ProviderPath
Assert-LlpPackage (Test-Path -LiteralPath $llpExecutable -PathType Leaf) 'Package executable must be a file.'
$llpBytes = [System.IO.File]::ReadAllBytes($llpExecutable)
Assert-LlpPackage ($llpBytes.Length -ge 64 -and $llpBytes[0] -eq 0x4d -and $llpBytes[1] -eq 0x5a) 'Invalid DOS/PE executable header.'
$llpPeOffset = [System.BitConverter]::ToInt32($llpBytes, 0x3c)
Assert-LlpPackage ($llpPeOffset -ge 64 -and $llpPeOffset -le $llpBytes.Length - 26) 'Invalid PE header offset.'
Assert-LlpPackage ([System.BitConverter]::ToUInt32($llpBytes, $llpPeOffset) -eq 0x00004550) 'Invalid PE signature.'
Assert-LlpPackage ([System.BitConverter]::ToUInt16($llpBytes, $llpPeOffset + 4) -eq 0x8664 -and [System.BitConverter]::ToUInt16($llpBytes, $llpPeOffset + 24) -eq 0x020b) 'PE architecture must be x64/PE32+.'
$llpVersion = [System.Diagnostics.FileVersionInfo]::GetVersionInfo($llpExecutable)
$llpExpectedProduct = if ($BuildChannel -eq 'Development') { "$ProductVersion-dev+$BuildCommit" } else { $ProductVersion }
$llpVersionMatches = $llpVersion.ProductVersion -ceq $llpExpectedProduct -or ($BuildChannel -eq 'Development' -and $llpVersion.ProductVersion -ceq "$llpExpectedProduct.dirty")
Assert-LlpPackage ($llpVersion.FileVersion -ceq "$ProductVersion.0" -and $llpVersionMatches) "Embedded version resource mismatch: expected $llpExpectedProduct, got $($llpVersion.ProductVersion)."
Assert-LlpPackage ($llpVersion.ProductName -ceq 'LightLaunchpad' -and $llpVersion.OriginalFilename -ceq 'LightLaunchpad.NativeUi.exe') 'Embedded product identity resource mismatch.'
if (-not ('LightLaunchpad.PackageResources' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.ComponentModel;
using System.Runtime.InteropServices;
namespace LightLaunchpad {
    public static class PackageResources {
        [DllImport("kernel32.dll", CharSet=CharSet.Unicode, SetLastError=true)]
        private static extern IntPtr LoadLibraryExW(string path, IntPtr file, uint flags);
        [DllImport("kernel32.dll", SetLastError=true)]
        private static extern IntPtr FindResourceW(IntPtr module, IntPtr name, IntPtr type);
        [DllImport("kernel32.dll", SetLastError=true)]
        private static extern IntPtr LoadResource(IntPtr module, IntPtr resource);
        [DllImport("kernel32.dll", SetLastError=true)]
        private static extern IntPtr LockResource(IntPtr data);
        [DllImport("kernel32.dll", SetLastError=true)]
        private static extern uint SizeofResource(IntPtr module, IntPtr resource);
        [DllImport("kernel32.dll")] private static extern bool FreeLibrary(IntPtr module);
        public static byte[] Read(string path, string name, int id, int type) {
            IntPtr module = LoadLibraryExW(path, IntPtr.Zero, 2);
            if (module == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error(), "Cannot load package resources as data.");
            IntPtr namedId = String.IsNullOrEmpty(name) ? IntPtr.Zero : Marshal.StringToHGlobalUni(name);
            try {
                IntPtr resource = FindResourceW(module, namedId == IntPtr.Zero ? new IntPtr(id) : namedId, new IntPtr(type));
                if (resource == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error(), "Missing embedded resource " + type + ":" + (String.IsNullOrEmpty(name) ? id.ToString() : name) + ".");
                uint size = SizeofResource(module, resource);
                IntPtr loaded = LoadResource(module, resource);
                IntPtr data = LockResource(loaded);
                if (size == 0 || loaded == IntPtr.Zero || data == IntPtr.Zero) throw new Win32Exception(Marshal.GetLastWin32Error(), "Empty or invalid package resource.");
                byte[] bytes = new byte[size];
                Marshal.Copy(data, bytes, 0, checked((int)size));
                return bytes;
            } finally {
                if (namedId != IntPtr.Zero) Marshal.FreeHGlobal(namedId);
                FreeLibrary(module);
            }
        }
    }
}
'@
}
$llpIcon = [LightLaunchpad.PackageResources]::Read($llpExecutable, 'IDI_APP', 0, 14)
Assert-LlpPackage ($llpIcon.Length -ge 6 -and [System.BitConverter]::ToUInt16($llpIcon, 0) -eq 0 -and [System.BitConverter]::ToUInt16($llpIcon, 2) -eq 1) 'Embedded icon group is invalid.'
$llpIconCount = [System.BitConverter]::ToUInt16($llpIcon, 4)
Assert-LlpPackage ($llpIconCount -gt 0 -and $llpIcon.Length -eq 6 + 14 * $llpIconCount) 'Embedded icon group has no complete images.'
for ($llpIconIndex = 0; $llpIconIndex -lt $llpIconCount; ++$llpIconIndex) {
    $llpIconOffset = 6 + 14 * $llpIconIndex
    $llpImageId = [System.BitConverter]::ToUInt16($llpIcon, $llpIconOffset + 12)
    $llpImage = [LightLaunchpad.PackageResources]::Read($llpExecutable, $null, $llpImageId, 3)
    Assert-LlpPackage ($llpImage.Length -eq [System.BitConverter]::ToUInt32($llpIcon, $llpIconOffset + 8)) 'Embedded icon image size does not match its group.'
}
$llpManifestBytes = [LightLaunchpad.PackageResources]::Read($llpExecutable, $null, 1, 24)
$llpManifest = [xml][System.Text.Encoding]::UTF8.GetString($llpManifestBytes).Trim([char]0xfeff, [char]0)
$llpDpiNode = $llpManifest.SelectSingleNode("//*[local-name()='dpiAwareness' and namespace-uri()='http://schemas.microsoft.com/SMI/2016/WindowsSettings']")
Assert-LlpPackage ($null -ne $llpDpiNode -and $llpDpiNode.InnerText.Split(',')[0].Trim() -ceq 'PerMonitorV2') 'Embedded manifest must declare PerMonitorV2 DPI awareness.'

$llpObjdump = (Get-Command objdump.exe -ErrorAction Stop).Source
# Some Windows binutils builds use a narrow argv encoding. Keep the already
# resolved candidate directory in the Unicode-aware shell, passing only its
# filename to objdump; the identity checks still use the exact absolute path.
Push-Location -LiteralPath (Split-Path -Parent $llpExecutable)
try {
    $llpImportText = ((& $llpObjdump -p (Split-Path -Leaf $llpExecutable) 2>&1) | ForEach-Object { [string]$_ }) -join [Environment]::NewLine
    Assert-LlpPackage ($LASTEXITCODE -eq 0) 'objdump failed to read executable imports.'
}
finally { Pop-Location }
$llpImports = @([regex]::Matches($llpImportText, '(?im)^\s*DLL Name:\s*(\S+)\s*$') | ForEach-Object { $_.Groups[1].Value })
Assert-LlpPackage ($llpImports.Count -gt 0) 'Executable import table was empty or unreadable.'
foreach ($llpImport in $llpImports) {
    Assert-LlpPackage ($llpImport -notmatch '^(libwinpthread|libgcc|libstdc\+\+|libssp|libgomp).*\.dll$') "Package has an external runtime dependency: $llpImport."
    Assert-LlpPackage ($llpImport -match '^(api-ms-win-|ext-ms-win-)' -or (Test-Path -LiteralPath (Join-Path ([Environment]::SystemDirectory) $llpImport) -PathType Leaf)) "Package has a non-system external dependency: $llpImport."
}
$llpExecutableHash = (Get-FileHash -LiteralPath $llpExecutable -Algorithm SHA256).Hash.ToLowerInvariant()
$llpZipHash = ''
if (-not [string]::IsNullOrWhiteSpace($ZipPath)) {
    $llpZip = (Resolve-Path -LiteralPath $ZipPath).ProviderPath
    Add-Type -AssemblyName System.IO.Compression, System.IO.Compression.FileSystem
    $llpArchive = [System.IO.Compression.ZipFile]::OpenRead($llpZip)
    try {
        Assert-LlpPackage ($llpArchive.Entries.Count -eq 1 -and $llpArchive.Entries[0].FullName -ceq 'LightLaunchpad.NativeUi.exe') 'ZIP must contain exactly one entry named LightLaunchpad.NativeUi.exe.'
        $llpEntry = $llpArchive.Entries[0].Open()
        $llpHasher = [System.Security.Cryptography.SHA256]::Create()
        try { $llpEntryHash = ([System.BitConverter]::ToString($llpHasher.ComputeHash($llpEntry))).Replace('-', '').ToLowerInvariant() }
        finally { $llpHasher.Dispose(); $llpEntry.Dispose() }
        Assert-LlpPackage ($llpEntryHash -ceq $llpExecutableHash) 'ZIP executable hash does not match the validated candidate.'
    } finally { $llpArchive.Dispose() }
    $llpZipHash = (Get-FileHash -LiteralPath $llpZip -Algorithm SHA256).Hash.ToLowerInvariant()
}

$llpTempParent = [System.IO.Path]::GetFullPath([System.IO.Path]::GetTempPath())
$llpTempRoot = Join-Path $llpTempParent ('lightlaunchpad-package-validation-' + [System.Guid]::NewGuid().ToString('N'))
$llpDiagnosticPath = Join-Path $llpTempRoot 'diagnostics.json'
$llpProcess = $null
try {
    New-Item -ItemType Directory -Path $llpTempRoot | Out-Null
    $llpStart = [System.Diagnostics.ProcessStartInfo]::new()
    $llpStart.FileName = $llpExecutable
    $llpStart.Arguments = '--diagnostics-file "' + $llpDiagnosticPath + '"'
    $llpStart.WorkingDirectory = $llpTempRoot
    $llpStart.UseShellExecute = $false
    $llpStart.CreateNoWindow = $true
    foreach ($llpEnvironment in @('APPDATA', 'LOCALAPPDATA', 'USERPROFILE')) {
        $llpIsolatedDirectory = Join-Path $llpTempRoot $llpEnvironment.ToLowerInvariant()
        New-Item -ItemType Directory -Path $llpIsolatedDirectory | Out-Null
        $llpStart.EnvironmentVariables[$llpEnvironment] = $llpIsolatedDirectory
    }
    $llpProcess = [System.Diagnostics.Process]::Start($llpStart)
    Assert-LlpPackage ($llpProcess.WaitForExit(10000)) 'Isolated diagnostics startup exceeded ten seconds.'
    Assert-LlpPackage ($llpProcess.ExitCode -eq 0 -and (Test-Path -LiteralPath $llpDiagnosticPath -PathType Leaf)) 'Isolated diagnostics startup failed to produce its JSON.'
    $llpDiagnostics = Get-Content -LiteralPath $llpDiagnosticPath -Raw -Encoding UTF8 | ConvertFrom-Json
    $llpChannel = $BuildChannel.ToLowerInvariant()
    Assert-LlpPackage ($llpDiagnostics.productName -ceq 'LightLaunchpad' -and $llpDiagnostics.version -ceq $llpVersion.ProductVersion -and $llpDiagnostics.commit -ceq $BuildCommit -and $llpDiagnostics.channel -ceq $llpChannel -and $llpDiagnostics.buildId -ceq "${llpChannel}:$BuildCommit") 'Isolated diagnostics build identity does not match the embedded candidate.'
    Assert-LlpPackage ([string]::Equals([System.IO.Path]::GetFullPath([string]$llpDiagnostics.executablePath), $llpExecutable, [System.StringComparison]::OrdinalIgnoreCase)) 'Isolated diagnostics reported a different executable path.'
    $llpEvidence = [ordered]@{
        schemaVersion = 1
        executablePath = $llpExecutable
        executableSha256 = $llpExecutableHash
        architecture = 'x64/PE32+'
        fileVersion = $llpVersion.FileVersion
        productVersion = $llpVersion.ProductVersion
        commit = $BuildCommit
        channel = $llpChannel
        embeddedIconImages = $llpIconCount
        manifestDpiAwareness = $llpDpiNode.InnerText
        imports = $llpImports
        zipSha256 = $llpZipHash
        diagnosticsExitCode = $llpProcess.ExitCode
        diagnostics = $llpDiagnostics
    }
    if (-not [string]::IsNullOrWhiteSpace($EvidenceDirectory)) {
        $llpEvidenceRoot = [System.IO.Path]::GetFullPath($EvidenceDirectory)
        New-Item -ItemType Directory -Force -Path $llpEvidenceRoot | Out-Null
        Assert-LlpPackage (((Get-Item -LiteralPath $llpEvidenceRoot -Force).Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Package validation evidence must not be a reparse point.'
        $llpEvidence | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath (Join-Path $llpEvidenceRoot 'package-validation.json') -Encoding UTF8
    }
    Write-Output "METRIC NativePackage sha256=$llpExecutableHash version=$($llpVersion.ProductVersion) channel=$llpChannel imports=$($llpImports.Count) zipChecked=$(-not [string]::IsNullOrWhiteSpace($ZipPath))"
    Write-Output 'PASS NativePackage_Validated'
}
finally {
    if ($llpProcess -and -not $llpProcess.HasExited) { $llpProcess.Kill(); $llpProcess.WaitForExit() }
    if ($llpProcess) { $llpProcess.Dispose() }
    if (Test-Path -LiteralPath $llpTempRoot) {
        $llpResolvedTemp = (Get-Item -LiteralPath $llpTempRoot -Force).FullName
        Assert-LlpPackage ($llpResolvedTemp -eq $llpTempRoot -and $llpResolvedTemp.StartsWith($llpTempParent.TrimEnd('\') + '\lightlaunchpad-package-validation-', [System.StringComparison]::OrdinalIgnoreCase)) 'Package validation cleanup escaped its exact temporary root.'
        $llpDirectories = [System.Collections.Generic.Queue[string]]::new()
        $llpDirectories.Enqueue($llpTempRoot)
        while ($llpDirectories.Count -gt 0) {
            $llpDirectory = $llpDirectories.Dequeue()
            $llpItems = @((Get-Item -LiteralPath $llpDirectory -Force)) + @(Get-ChildItem -LiteralPath $llpDirectory -Force)
            foreach ($llpItem in $llpItems) {
                Assert-LlpPackage (($llpItem.Attributes -band [System.IO.FileAttributes]::ReparsePoint) -eq 0) 'Package validation cleanup found an unexpected reparse point.'
                if ($llpItem.PSIsContainer -and $llpItem.FullName -ne $llpDirectory) { $llpDirectories.Enqueue($llpItem.FullName) }
            }
        }
        Remove-Item -LiteralPath $llpTempRoot -Recurse -Force
    }
}
