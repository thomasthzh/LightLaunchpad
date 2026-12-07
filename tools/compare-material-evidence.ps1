param(
    [Parameter(Mandatory = $true)][string]$ReferenceDirectory,
    [Parameter(Mandatory = $true)][string]$CandidateDirectory,
    [ValidateSet('light-flat', 'dark-flat', 'text-grid', 'vertical-lines')][string]$CaseName = 'light-flat',
    [switch]$RequireDynamicHighlight,
    [string]$OutputPath = ''
)
$ErrorActionPreference = 'Stop'
$llpReferencePath = [IO.Path]::GetFullPath($ReferenceDirectory)
$llpCandidatePath = [IO.Path]::GetFullPath($CandidateDirectory)
$llpReference = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $llpReferencePath "$CaseName.diagnostics.json") | ConvertFrom-Json
$llpCandidate = Get-Content -Raw -Encoding UTF8 -LiteralPath (Join-Path $llpCandidatePath "$CaseName.diagnostics.json") | ConvertFrom-Json
foreach ($llpField in @('background', 'effectiveDpi', 'query', 'focus')) {
    if ($llpReference.$llpField -ne $llpCandidate.$llpField) { throw "Pixel comparison requires matching $llpField." }
}
if (($llpReference.scene | ConvertTo-Json -Depth 8 -Compress) -ne ($llpCandidate.scene | ConvertTo-Json -Depth 8 -Compress)) { throw 'Pixel comparison requires matching content geometry.' }
if (($llpReference.viewport | ConvertTo-Json -Compress) -ne ($llpCandidate.viewport | ConvertTo-Json -Compress)) { throw 'Pixel comparison requires matching physical viewport.' }
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class LlpMaterialPixelComparison {
    private static byte[] Read(Bitmap bitmap) {
        var locked = bitmap.LockBits(new Rectangle(0, 0, bitmap.Width, bitmap.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        try {
            if (locked.Stride != bitmap.Width * 4) throw new InvalidOperationException("Unsupported comparison bitmap stride.");
            var bytes = new byte[checked(locked.Stride * bitmap.Height)];
            Marshal.Copy(locked.Scan0, bytes, 0, bytes.Length);
            return bytes;
        }
        finally { bitmap.UnlockBits(locked); }
    }
    public static Dictionary<string, double> Measure(string referencePath, string candidatePath, int dpi, int left, int top, int right, int bottom) {
        using (var reference = new Bitmap(referencePath))
        using (var candidate = new Bitmap(candidatePath)) {
            int width = reference.Width, height = reference.Height;
            if (candidate.Width != width || candidate.Height != height) throw new InvalidOperationException("Pixel comparison bounds differ.");
            if (left < 0 || top < 0 || right > width || bottom > height || right <= left || bottom <= top) throw new InvalidOperationException("Content comparison bounds are invalid.");
            var a = Read(reference); var b = Read(candidate);
            int inset = Math.Max(1, (int)Math.Round(3.0 * dpi / 96.0));
            int band = Math.Max(inset + 1, (int)Math.Round(20.0 * dpi / 96.0));
            int radius = Math.Max(band + 1, (int)Math.Round(34.0 * dpi / 96.0));
            double edgeAbs = 0, contentAbs = 0, topLeftSigned = 0, bottomRightSigned = 0;
            int edgeCount = 0, contentCount = 0, topLeftCount = 0, bottomRightCount = 0;
            for (int y = 0; y < height; y += 2)
            for (int x = 0; x < width; x += 2) {
                bool topEdge = x >= radius && x < width - radius && y >= inset && y < band;
                bool bottomEdge = x >= radius && x < width - radius && y >= height - band && y < height - inset;
                bool leftEdge = y >= radius && y < height - radius && x >= inset && x < band;
                bool rightEdge = y >= radius && y < height - radius && x >= width - band && x < width - inset;
                bool edge = topEdge || bottomEdge || leftEdge || rightEdge;
                bool content = x >= left && x < right && y >= top && y < bottom;
                if (!edge && !content) continue;
                int p = (y * width + x) * 4;
                double db = b[p] - a[p], dg = b[p + 1] - a[p + 1], dr = b[p + 2] - a[p + 2];
                double absolute = (Math.Abs(db) + Math.Abs(dg) + Math.Abs(dr)) / 3.0;
                double signed = dr * 0.2126 + dg * 0.7152 + db * 0.0722;
                if (edge) { edgeAbs += absolute; ++edgeCount; }
                if (content) { contentAbs += absolute; ++contentCount; }
                if ((topEdge && x < width / 2) || (leftEdge && y < height / 2)) { topLeftSigned += signed; ++topLeftCount; }
                if ((bottomEdge && x >= width / 2) || (rightEdge && y >= height / 2)) { bottomRightSigned += signed; ++bottomRightCount; }
            }
            if (edgeCount == 0 || contentCount == 0 || topLeftCount == 0 || bottomRightCount == 0) throw new InvalidOperationException("Pixel comparison regions are empty.");
            return new Dictionary<string, double> {
                { "width", width }, { "height", height }, { "edgeSampleCount", edgeCount }, { "contentSampleCount", contentCount },
                { "edgeMeanAbsoluteDelta255", edgeAbs / edgeCount }, { "contentMeanAbsoluteDelta255", contentAbs / contentCount },
                { "topLeftSignedLuminanceDelta255", topLeftSigned / topLeftCount }, { "bottomRightSignedLuminanceDelta255", bottomRightSigned / bottomRightCount }
            };
        }
    }
}
'@ -ReferencedAssemblies System.Drawing
$llpClip = $llpReference.scene.contentClip
$llpPixels = [LlpMaterialPixelComparison]::Measure((Join-Path $llpReferencePath "$CaseName.png"), (Join-Path $llpCandidatePath "$CaseName.png"), [int]$llpReference.effectiveDpi, [int]$llpClip.left, [int]$llpClip.top, [int]$llpClip.right, [int]$llpClip.bottom)
if ($llpPixels['width'] -ne ([int]$llpReference.viewport.right - [int]$llpReference.viewport.left) -or $llpPixels['height'] -ne ([int]$llpReference.viewport.bottom - [int]$llpReference.viewport.top)) { throw 'Pixel comparison PNG does not match its actual physical viewport.' }
if ($RequireDynamicHighlight) {
    if ($CaseName -notin @('light-flat', 'dark-flat') -or -not [bool]$llpReference.controlled -or -not [bool]$llpCandidate.controlled) { throw 'Dynamic-highlight proof requires matching controlled flat backgrounds.' }
    if ([string]$llpReference.executableSha256 -notmatch '^[a-fA-F0-9]{64}$' -or [string]$llpCandidate.executableSha256 -notmatch '^[a-fA-F0-9]{64}$') { throw 'Dynamic-highlight proof requires an exact SHA256 for each executable.' }
    if ([string]$llpReference.executableSha256 -ine [string]$llpCandidate.executableSha256 -or [string]$llpReference.policy -ne 'normal' -or [string]$llpCandidate.policy -ne 'normal') { throw 'Dynamic-highlight proof requires the same executable and normal optical policy.' }
    if ([string]$llpReference.interaction -ne 'top-left' -or [string]$llpCandidate.interaction -ne 'bottom-right') { throw 'Dynamic-highlight proof requires top-left then bottom-right actual input captures.' }
    if ($llpPixels['edgeMeanAbsoluteDelta255'] -lt 1.0 -or $llpPixels['topLeftSignedLuminanceDelta255'] -gt -0.3 -or $llpPixels['bottomRightSignedLuminanceDelta255'] -lt 0.3) { throw 'Missing pixel-measured dynamic highlight: opposite pointer inputs did not move visible edge-light energy.' }
}
$llpReport = [ordered]@{
    background = $CaseName; effectiveDpi = [int]$llpReference.effectiveDpi
    referenceExecutableSha256 = [string]$llpReference.executableSha256; candidateExecutableSha256 = [string]$llpCandidate.executableSha256
    referenceInteraction = [string]$llpReference.interaction; candidateInteraction = [string]$llpCandidate.interaction
    source = 'actual composed PNG pixels; two-pixel sampling; no shader constants or readiness optical diagnostics used'
    limitation = 'edge-light response comparison, not a proof of refraction mapping, glyph identity, or animation cadence'
    pixels = $llpPixels
}
$llpJson = $llpReport | ConvertTo-Json -Depth 6
if (-not [string]::IsNullOrWhiteSpace($OutputPath)) { [IO.File]::WriteAllText([IO.Path]::GetFullPath($OutputPath), $llpJson, [Text.UTF8Encoding]::new($false)) }
Write-Output $llpJson
if ($RequireDynamicHighlight) { Write-Output 'PASS MaterialPixelComparison_DynamicHighlight' }
else { Write-Output 'PASS MaterialPixelComparison_PixelsMeasured' }
