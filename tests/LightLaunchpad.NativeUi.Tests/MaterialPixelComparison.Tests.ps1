$ErrorActionPreference = 'Stop'
$llpRepoRoot = [System.IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$llpFixtureRoot = Join-Path ([System.IO.Path]::GetTempPath()) ('lightlaunchpad-pixel-comparison-' + [Guid]::NewGuid().ToString('N'))
$llpFixtureDirectories = [Collections.Generic.List[string]]::new()
Add-Type -AssemblyName System.Drawing
New-Item -ItemType Directory -Path $llpFixtureRoot | Out-Null

function Save-LlpFixture([string]$Name, [bool]$Highlights, [bool]$Opposite) {
    $llpDirectory = Join-Path $llpFixtureRoot $Name
    New-Item -ItemType Directory -Path $llpDirectory | Out-Null
    $llpFixtureDirectories.Add($llpDirectory)
    $llpBitmap = [Drawing.Bitmap]::new(256, 192)
    $llpGraphics = [Drawing.Graphics]::FromImage($llpBitmap)
    try {
        $llpGraphics.Clear([Drawing.Color]::FromArgb(80, 80, 80))
        if ($Highlights) {
            $llpBright = [Drawing.SolidBrush]::new([Drawing.Color]::FromArgb(180, 180, 180))
            try {
                if ($Opposite) {
                    $llpGraphics.FillRectangle($llpBright, 128, 172, 90, 18)
                    $llpGraphics.FillRectangle($llpBright, 236, 96, 18, 58)
                }
                else {
                    $llpGraphics.FillRectangle($llpBright, 38, 2, 90, 18)
                    $llpGraphics.FillRectangle($llpBright, 2, 38, 18, 58)
                }
            }
            finally { $llpBright.Dispose() }
        }
        $llpBitmap.Save((Join-Path $llpDirectory 'light-flat.png'), [Drawing.Imaging.ImageFormat]::Png)
    }
    finally { $llpGraphics.Dispose(); $llpBitmap.Dispose() }
    $llpMetadata = [ordered]@{
        background = 'light-flat'; controlled = $true; executableSha256 = ('a' * 64); buildIdentity = 'development:fixture'
        effectiveDpi = 96; viewport = @{ left = 0; top = 0; right = 256; bottom = 192 }
        scene = @{ contentClip = @{ left = 48; top = 48; right = 208; bottom = 144 } }
        query = 'Flow'; focus = 'results'; policy = 'normal'; interaction = $(if ($Opposite) { 'bottom-right' } else { 'top-left' })
    }
    [IO.File]::WriteAllText((Join-Path $llpDirectory 'light-flat.diagnostics.json'), ($llpMetadata | ConvertTo-Json -Depth 5), [Text.UTF8Encoding]::new($false))
    return $llpDirectory
}

try {
    $llpReference = Save-LlpFixture 'reference' $false $false
    $llpIdentical = Save-LlpFixture 'identical' $false $true
    $llpScript = Join-Path $llpRepoRoot 'tools\compare-material-evidence.ps1'
    function Invoke-LlpComparison([string]$Reference, [string]$Candidate) {
        $llpPriorError = $ErrorActionPreference
        try {
            $ErrorActionPreference = 'Continue'
            $llpOutput = @(& powershell.exe -NoProfile -ExecutionPolicy Bypass -File $llpScript -ReferenceDirectory $Reference -CandidateDirectory $Candidate -RequireDynamicHighlight 2>&1)
            $llpExit = $LASTEXITCODE
        }
        finally { $ErrorActionPreference = $llpPriorError }
        return [pscustomobject]@{ Exit = $llpExit; Output = ($llpOutput -join [Environment]::NewLine) }
    }
    $llpNoEffect = Invoke-LlpComparison $llpReference $llpIdentical
    if ($llpNoEffect.Exit -eq 0 -or $llpNoEffect.Output -notmatch 'pixel-measured dynamic highlight') { throw 'Identical actual pixels were not rejected as missing highlight response.' }
    $llpLitReference = Save-LlpFixture 'lit-reference' $true $false
    $llpLitCandidate = Save-LlpFixture 'lit-candidate' $true $true
    $llpResponse = Invoke-LlpComparison $llpLitReference $llpLitCandidate
    if ($llpResponse.Exit -ne 0 -or $llpResponse.Output -notmatch 'PASS MaterialPixelComparison_DynamicHighlight') { throw "Opposite edge-light pixels were not recognized: $($llpResponse.Output)" }
    $llpReferenceMetadataPath = Join-Path $llpLitReference 'light-flat.diagnostics.json'
    $llpCandidateMetadataPath = Join-Path $llpLitCandidate 'light-flat.diagnostics.json'
    $llpReferenceMetadata = Get-Content -LiteralPath $llpReferenceMetadataPath -Raw -Encoding UTF8 | ConvertFrom-Json
    $llpCandidateMetadata = Get-Content -LiteralPath $llpCandidateMetadataPath -Raw -Encoding UTF8 | ConvertFrom-Json
    foreach ($llpInvalidHash in @('', 'not-a-sha256')) {
        $llpReferenceMetadata.executableSha256 = $llpInvalidHash
        $llpCandidateMetadata.executableSha256 = $llpInvalidHash
        [IO.File]::WriteAllText($llpReferenceMetadataPath, ($llpReferenceMetadata | ConvertTo-Json -Depth 5), [Text.UTF8Encoding]::new($false))
        [IO.File]::WriteAllText($llpCandidateMetadataPath, ($llpCandidateMetadata | ConvertTo-Json -Depth 5), [Text.UTF8Encoding]::new($false))
        $llpInvalidIdentity = Invoke-LlpComparison $llpLitReference $llpLitCandidate
        if ($llpInvalidIdentity.Exit -eq 0 -or $llpInvalidIdentity.Output -notmatch 'exact SHA256') { throw 'Missing or malformed executable SHA256 was not rejected before claiming dynamic-highlight identity.' }
    }
    $llpReferenceMetadata.executableSha256 = ('a' * 64)
    $llpCandidateMetadata.executableSha256 = ('b' * 64)
    [IO.File]::WriteAllText($llpReferenceMetadataPath, ($llpReferenceMetadata | ConvertTo-Json -Depth 5), [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText($llpCandidateMetadataPath, ($llpCandidateMetadata | ConvertTo-Json -Depth 5), [Text.UTF8Encoding]::new($false))
    $llpDifferentIdentity = Invoke-LlpComparison $llpLitReference $llpLitCandidate
    if ($llpDifferentIdentity.Exit -eq 0 -or $llpDifferentIdentity.Output -notmatch 'same executable') { throw 'Different executable SHA256 values were not rejected.' }
    'PASS MaterialPixelComparison_RejectsIdenticalAndMeasuresOppositeEdges'
}
finally {
    $llpRootItem = Get-Item -LiteralPath $llpFixtureRoot -Force
    $llpExpectedParent = [IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\') + '\lightlaunchpad-pixel-comparison-'
    if (-not $llpRootItem.FullName.StartsWith($llpExpectedParent, [StringComparison]::OrdinalIgnoreCase) -or ($llpRootItem.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw 'Pixel fixture cleanup target changed.' }
    # Validate immediate directory identities before enumerating their children;
    # never traverse an unverified junction during cleanup preflight.
    $llpDirectories = @(Get-ChildItem -LiteralPath $llpFixtureRoot -Force)
    if ($llpDirectories.Count -ne $llpFixtureDirectories.Count) { throw "Pixel fixture directory count changed; preserved $llpFixtureRoot." }
    foreach ($llpDirectory in $llpDirectories) {
        if (-not $llpDirectory.PSIsContainer -or -not $llpFixtureDirectories.Contains($llpDirectory.FullName) -or ($llpDirectory.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw "Pixel fixture directory type or identity changed; preserved $llpFixtureRoot." }
    }
    foreach ($llpDirectory in $llpDirectories) {
        $llpFiles = @(Get-ChildItem -LiteralPath $llpDirectory.FullName -Force)
        if ($llpFiles.Count -ne 2) { throw "Pixel fixture file count changed; preserved $llpFixtureRoot." }
        foreach ($llpFile in $llpFiles) {
            if ($llpFile.PSIsContainer -or $llpFile.Name -notin @('light-flat.png', 'light-flat.diagnostics.json') -or ($llpFile.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { throw "Pixel fixture file type or identity changed; preserved $llpFixtureRoot." }
        }
    }
    Remove-Item -LiteralPath $llpFixtureRoot -Recurse -Force
}
