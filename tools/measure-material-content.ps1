[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)][string]$ActualPngPath,
    [Parameter(Mandatory = $true)][string]$ActualDiagnosticsPath,
    [Parameter(Mandatory = $true)][string]$CoverageManifestPath,
    [Parameter(Mandatory = $true)][string]$NativeSourceManifestPath,
    [Parameter(Mandatory = $true)][string]$OutputPath
)
$ErrorActionPreference = 'Stop'
Add-Type -TypeDefinition @'
using System;
using System.Collections.Generic;
using System.Drawing;
using System.Drawing.Imaging;
using System.Runtime.InteropServices;
public static class LlpMaterialContentPixels {
    private static byte[] Read(Bitmap bitmap) {
        var bits = bitmap.LockBits(new Rectangle(0, 0, bitmap.Width, bitmap.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        try {
            if (bits.Stride != bitmap.Width * 4) throw new InvalidOperationException("Unsupported bitmap stride.");
            var pixels = new byte[checked(bits.Stride * bitmap.Height)];
            Marshal.Copy(bits.Scan0, pixels, 0, pixels.Length);
            return pixels;
        } finally { bitmap.UnlockBits(bits); }
    }
    private static void Bounds(Bitmap bitmap, int left, int top, int right, int bottom) {
        if (left < 0 || top < 0 || right > bitmap.Width || bottom > bitmap.Height || right <= left || bottom <= top) throw new InvalidOperationException("Invalid physical sample bounds.");
    }
    private static double Channel(byte value) {
        double s = value / 255.0;
        return s <= 0.04045 ? s / 12.92 : Math.Pow((s + 0.055) / 1.055, 2.4);
    }
    private static double Luminance(byte[] pixels, int p) { return Channel(pixels[p + 2]) * .2126 + Channel(pixels[p + 1]) * .7152 + Channel(pixels[p]) * .0722; }
    private static bool Core(byte[] p, int i) { return p[i + 3] >= 254 && p[i] >= 254 && p[i + 1] >= 254 && p[i + 2] >= 254; }
    // A thin antialiased production halo need not be fully opaque. Coverage
    // selects its protective pixels; contrast always uses actual composite RGB.
    private static bool Halo(byte[] p, int i) { return p[i + 3] >= 191 && p[i] <= 1 && p[i + 1] <= 1 && p[i + 2] <= 1; }
    private static bool TransparentRing(byte[] pixels, int width, int left, int top, int right, int bottom, int x, int y) {
        if (pixels[(y * width + x) * 4 + 3] > 1) return false;
        for (int dy = -1; dy <= 1; ++dy) for (int dx = -1; dx <= 1; ++dx) {
            int sx = x + dx, sy = y + dy;
            if (sx >= left && sx < right && sy >= top && sy < bottom && pixels[(sy * width + sx) * 4 + 3] > 1) return true;
        }
        return false;
    }
    private static void Worst(ref double minimum, ref int core, ref int neighbor, double ratio, int corePixel, int neighborPixel) {
        if (ratio < minimum) { minimum = ratio; core = corePixel; neighbor = neighborPixel; }
    }
    public static Dictionary<string, double> Region(Bitmap actual, Bitmap coverage, int left, int top, int right, int bottom, int red, int green, int blue, double adjacencyRadiusPixels, string contrastMode) {
        if (contrastMode != "halo" && contrastMode != "transparent-neighbor") throw new InvalidOperationException("Unknown actual content contrast mode.");
        bool transparentNeighbor = contrastMode == "transparent-neighbor";
        if (actual.Width != coverage.Width || actual.Height != coverage.Height) throw new InvalidOperationException("Coverage and actual viewport differ.");
        Bounds(actual, left, top, right, bottom);
        if (red < 0 || red > 255 || green < 0 || green > 255 || blue < 0 || blue > 255 || adjacencyRadiusPixels <= 0 || adjacencyRadiusPixels > 12) throw new InvalidOperationException("Invalid declared foreground or adjacency geometry.");
        byte[] a = Read(actual), c = Read(coverage);
        int coreCount = 0, haloCount = 0, pairCount = 0, pairedCore = 0, unpairedCore = 0, unpairedHalo = 0, wrongCore = 0, maximumDelta = 0;
        double minimumContrast = double.MaxValue;
        int worstCore = -1, worstNeighbor = -1;
        int reach = (int)Math.Ceiling(adjacencyRadiusPixels + 3.0);
        for (int y = top; y < bottom; ++y) for (int x = left; x < right; ++x) {
            int p = (y * actual.Width + x) * 4;
            if (Core(c, p)) {
                ++coreCount;
                int delta = Math.Max(Math.Abs(a[p + 2] - red), Math.Max(Math.Abs(a[p + 1] - green), Math.Abs(a[p] - blue)));
                maximumDelta = Math.Max(maximumDelta, delta);
                if (delta > 4) ++wrongCore;
                int adjacent = -1, adjacentDistance = int.MaxValue;
                double nearestContrast = double.MaxValue;
                int nearestWorstNeighbor = -1;
                for (int dy = -reach; dy <= reach; ++dy) for (int dx = -reach; dx <= reach; ++dx) {
                    int sx = x + dx, sy = y + dy, distance = dx * dx + dy * dy;
                    if (sx < left || sx >= right || sy < top || sy >= bottom || distance > reach * reach || (transparentNeighbor ? distance > adjacentDistance : distance >= adjacentDistance)) continue;
                    int q = (sy * actual.Width + sx) * 4;
                    if (transparentNeighbor ? TransparentRing(c, actual.Width, left, top, right, bottom, sx, sy) : Halo(c, q)) {
                        if (distance < adjacentDistance) nearestContrast = double.MaxValue;
                        double bg = Luminance(a, q), fg = Luminance(a, p);
                        double ratio = (Math.Max(bg, fg) + .05) / (Math.Min(bg, fg) + .05);
                        if (ratio < nearestContrast) { nearestContrast = ratio; nearestWorstNeighbor = q; }
                        adjacent = q; adjacentDistance = distance;
                    }
                }
                if (adjacent < 0) ++unpairedCore;
                else {
                    double background = Luminance(a, adjacent), coreForeground = Luminance(a, p);
                    Worst(ref minimumContrast, ref worstCore, ref worstNeighbor, transparentNeighbor ? nearestContrast : (Math.Max(background, coreForeground) + .05) / (Math.Min(background, coreForeground) + .05), p, transparentNeighbor ? nearestWorstNeighbor : adjacent);
                    ++pairedCore;
                }
            }
            if (transparentNeighbor ? !TransparentRing(c, actual.Width, left, top, right, bottom, x, y) : !Halo(c, p)) continue;
            int nearest = -1, nearestDistance = int.MaxValue;
            double nearestCoreContrast = double.MaxValue;
            int nearestWorstCore = -1;
            for (int dy = -reach; dy <= reach; ++dy) for (int dx = -reach; dx <= reach; ++dx) {
                int sx = x + dx, sy = y + dy, distance = dx * dx + dy * dy;
                if (sx < left || sx >= right || sy < top || sy >= bottom || distance > reach * reach || (transparentNeighbor ? distance > nearestDistance : distance >= nearestDistance)) continue;
                int q = (sy * actual.Width + sx) * 4;
                if (Core(c, q)) {
                    if (distance < nearestDistance) nearestCoreContrast = double.MaxValue;
                    double bg = Luminance(a, p), fg = Luminance(a, q);
                    double ratio = (Math.Max(bg, fg) + .05) / (Math.Min(bg, fg) + .05);
                    if (ratio < nearestCoreContrast) { nearestCoreContrast = ratio; nearestWorstCore = q; }
                    nearest = q; nearestDistance = distance;
                }
            }
            // Every immediate coverage contour sample is checked; distant
            // wallpaper and favorable-neighbor selection are not substitutes.
            if (nearest < 0) { ++haloCount; ++unpairedHalo; continue; }
            ++haloCount;
            double halo = Luminance(a, p), foreground = Luminance(a, nearest);
            Worst(ref minimumContrast, ref worstCore, ref worstNeighbor, transparentNeighbor ? nearestCoreContrast : (Math.Max(halo, foreground) + .05) / (Math.Min(halo, foreground) + .05), transparentNeighbor ? nearestWorstCore : nearest, p);
            ++pairCount;
        }
        return new Dictionary<string, double> {
            { "coreSampleCount", coreCount }, { "haloSampleCount", haloCount }, { "pairedHaloSamples", pairCount }, { "unpairedHaloSamples", unpairedHalo },
            { "pairedCoreSamples", pairedCore }, { "unpairedCoreAdjacencySamples", unpairedCore },
            { "unmatchedForegroundCorePixels", wrongCore }, { "maximumCoreDelta255", maximumDelta },
            { "minimumActualCoreHaloContrast", pairCount == 0 ? 0 : minimumContrast },
            { "worstCoreX", worstCore < 0 ? -1 : worstCore / 4 % actual.Width }, { "worstCoreY", worstCore < 0 ? -1 : worstCore / 4 / actual.Width },
            { "worstNeighborX", worstNeighbor < 0 ? -1 : worstNeighbor / 4 % actual.Width }, { "worstNeighborY", worstNeighbor < 0 ? -1 : worstNeighbor / 4 / actual.Width },
            { "worstCoreRed", worstCore < 0 ? -1 : a[worstCore + 2] }, { "worstCoreGreen", worstCore < 0 ? -1 : a[worstCore + 1] }, { "worstCoreBlue", worstCore < 0 ? -1 : a[worstCore] },
            { "worstNeighborRed", worstNeighbor < 0 ? -1 : a[worstNeighbor + 2] }, { "worstNeighborGreen", worstNeighbor < 0 ? -1 : a[worstNeighbor + 1] }, { "worstNeighborBlue", worstNeighbor < 0 ? -1 : a[worstNeighbor] }
        };
    }
    private static bool Close(byte[] a, int p, byte[] t, int q) { return Math.Abs(a[p] - t[q]) <= 4 && Math.Abs(a[p + 1] - t[q + 1]) <= 4 && Math.Abs(a[p + 2] - t[q + 2]) <= 4; }
    private static bool Blue(byte[] t, int p) { return t[p + 3] >= 254 && t[p] > 100 && t[p] > t[p + 2] + 40 && t[p] > t[p + 1] + 20; }
    private static double Scale(HashSet<int> mask, int width, int referenceWidth, int referenceHeight) {
        if (mask.Count == 0) return 100;
        int left = width, right = -1, top = int.MaxValue, bottom = -1;
        foreach (int point in mask) { int x = point % width, y = point / width; left = Math.Min(left, x); right = Math.Max(right, x); top = Math.Min(top, y); bottom = Math.Max(bottom, y); }
        return Math.Max(Math.Abs(right - left + 1 - referenceWidth) / (double)referenceWidth, Math.Abs(bottom - top + 1 - referenceHeight) / (double)referenceHeight) * 100;
    }
    public static Dictionary<string, double> Icon(Bitmap actual, Bitmap template, int iconLeft, int iconTop, int tileLeft, int tileTop, int tileRight, int tileBottom) {
        Bounds(actual, iconLeft, iconTop, iconLeft + template.Width, iconTop + template.Height);
        Bounds(actual, tileLeft, tileTop, tileRight, tileBottom);
        byte[] a = Read(actual), t = Read(template);
        var opaque = new List<int>(); var referenceBlue = new HashSet<int>(); var palette = new List<int>(); var paletteRgb = new HashSet<int>();
        int blueLeft = template.Width, blueRight = -1, blueTop = template.Height, blueBottom = -1;
        for (int y = 0; y < template.Height; ++y) for (int x = 0; x < template.Width; ++x) {
            int point = y * template.Width + x, p = point * 4;
            if (t[p + 3] < 254) continue;
            opaque.Add(point);
            if (!Blue(t, p)) continue;
            referenceBlue.Add(point);
            if (paletteRgb.Add((t[p + 2] << 16) | (t[p + 1] << 8) | t[p])) palette.Add(p);
            blueLeft = Math.Min(blueLeft, x); blueRight = Math.Max(blueRight, x); blueTop = Math.Min(blueTop, y); blueBottom = Math.Max(blueBottom, y);
        }
        if (opaque.Count < 128 || referenceBlue.Count < 32) throw new InvalidOperationException("Independent fixture lacks opaque carrier/blue coverage.");
        var observedBlue = new HashSet<int>(); int wrongOpaque = 0;
        foreach (int point in opaque) {
            int p = ((iconTop + point / template.Width) * actual.Width + iconLeft + point % template.Width) * 4;
            if (!Close(a, p, t, point * 4)) ++wrongOpaque;
            foreach (int color in palette) if (Close(a, p, t, color)) { observedBlue.Add(point); break; }
        }
        int unmatched = 0;
        foreach (int point in referenceBlue) if (!observedBlue.Contains(point)) ++unmatched;
        foreach (int point in observedBlue) if (!referenceBlue.Contains(point)) ++unmatched;
        var anchors = new List<int>(); int stride = Math.Max(1, referenceBlue.Count / 20), counter = 0;
        foreach (int point in referenceBlue) if (counter++ % stride == 0) anchors.Add(point);
        var extraBlue = new HashSet<int>(); int copies = 0;
        // Whole-template color/shape ownership rejects background blue regions.
        // Partial candidates still compare all visible opaque carrier pixels.
        int minimumDuplicateBlue = (int)Math.Floor(referenceBlue.Count * .05) + 1;
        for (int top = tileTop - template.Height + 1; top < tileBottom; ++top) for (int left = tileLeft - template.Width + 1; left < tileRight; ++left) {
            if (left == iconLeft && top == iconTop) continue;
            int visibleAnchors = 0; bool anchorsMatch = true;
            foreach (int point in anchors) {
                int x = left + point % template.Width, y = top + point / template.Width;
                if (x < tileLeft || x >= tileRight || y < tileTop || y >= tileBottom) continue;
                ++visibleAnchors;
                if (!Close(a, (y * actual.Width + x) * 4, t, point * 4)) { anchorsMatch = false; break; }
            }
            if (!anchorsMatch || visibleAnchors < 1) continue;
            int seen = 0, wrong = 0, seenBlue = 0;
            foreach (int point in opaque) {
                int x = left + point % template.Width, y = top + point / template.Width;
                if (x < tileLeft || x >= tileRight || y < tileTop || y >= tileBottom) continue;
                ++seen;
                if (referenceBlue.Contains(point)) ++seenBlue;
                if (!Close(a, (y * actual.Width + x) * 4, t, point * 4)) ++wrong;
            }
            if (seenBlue < minimumDuplicateBlue || seen - seenBlue < 8 || wrong > Math.Max(1, seen / 1000)) continue;
            ++copies;
            foreach (int point in referenceBlue) {
                int x = left + point % template.Width, y = top + point / template.Width;
                if (x < tileLeft || x >= tileRight || y < tileTop || y >= tileBottom) continue;
                int nominalX = x - iconLeft, nominalY = y - iconTop;
                if (nominalX >= 0 && nominalX < template.Width && nominalY >= 0 && nominalY < template.Height && referenceBlue.Contains(nominalY * template.Width + nominalX)) continue;
                extraBlue.Add(y * actual.Width + x);
            }
        }
        return new Dictionary<string, double> {
            { "independentOpaquePixels", opaque.Count }, { "independentBluePixels", referenceBlue.Count }, { "observedBluePixels", observedBlue.Count },
            { "opaqueTemplateMismatchRatio", wrongOpaque / (double)opaque.Count },
            { "duplicatedComponentRatio", Math.Max(unmatched / (2.0 * referenceBlue.Count), extraBlue.Count / (double)referenceBlue.Count) },
            { "focusedTileScaleDeltaPercent", Scale(observedBlue, template.Width, blueRight - blueLeft + 1, blueBottom - blueTop + 1) },
            { "additionalVisibleTemplateCopies", copies }, { "additionalVisibleBluePixels", extraBlue.Count }
        };
    }
}
'@ -ReferencedAssemblies System.Drawing

function Get-LlpContentStyle([object]$Capture) {
    $llpRaster = $Capture.contentRaster
    foreach ($llpField in @('textHaloRadiusDip', 'textHaloRadiusPx', 'focusRimWidthDip', 'focusHaloWidthDip', 'focusRimWidthPx', 'focusHaloWidthPx', 'focusRasterOffsetPx')) {
        if ($null -eq $llpRaster -or $null -eq $llpRaster.PSObject.Properties[$llpField]) { throw "Actual capture omitted shared raster style $llpField." }
        $llpValue = [double]$llpRaster.$llpField
        if ([double]::IsNaN($llpValue) -or [double]::IsInfinity($llpValue) -or $llpValue -lt 0 -or $llpValue -gt 24) { throw "Invalid actual shared raster style $llpField." }
    }
    if ([int]$Capture.effectiveDpi -le 0 -or [double]$llpRaster.textHaloRadiusDip -le 0 -or [double]$llpRaster.focusRimWidthPx -le 0 -or [double]$llpRaster.focusHaloWidthPx -le [double]$llpRaster.focusRimWidthPx) { throw 'Invalid actual DPI or physical focus widths.' }
    $llpNominalTextRadius = [double]$llpRaster.textHaloRadiusDip * [int]$Capture.effectiveDpi / 96.0
    $llpExpectedTextRadius = if ([bool]$Capture.solidSurface) { 0.0 } else { $llpNominalTextRadius }
    if ([double]$llpRaster.textHaloRadiusPx -ne $llpExpectedTextRadius) { throw 'Actual text radius does not match the submitted solid/glass style and DPI.' }
    $llpFocusRadius = ([double]$llpRaster.focusHaloWidthPx - [double]$llpRaster.focusRimWidthPx) / 2.0
    return [ordered]@{ textHaloRadiusPixels = $llpExpectedTextRadius; focusHaloRadiusPixels = if ([bool]$Capture.solidSurface) { 0.0 } else { $llpFocusRadius }; textAdjacencyRadiusPixels = $llpNominalTextRadius; focusAdjacencyRadiusPixels = $llpFocusRadius; focusHalfStrokePixels = [double]$llpRaster.focusHaloWidthPx / 2.0; focusRasterOffsetPixels = [double]$llpRaster.focusRasterOffsetPx }
}

function Assert-LlpContentStyle([object]$Capture, [object]$CompiledStyle) {
    [void](Get-LlpContentStyle $Capture)
    if ($null -eq $CompiledStyle -or $null -eq $CompiledStyle.PSObject.Properties['effectiveDpi'] -or [int]$CompiledStyle.effectiveDpi -ne [int]$Capture.effectiveDpi) { throw 'Compiled production style does not identify the actual DPI.' }
    foreach ($llpField in @('textHaloRadiusDip', 'textHaloRadiusPx', 'focusRimWidthDip', 'focusHaloWidthDip', 'focusRimWidthPx', 'focusHaloWidthPx', 'focusRasterOffsetPx')) {
        if ($null -eq $CompiledStyle.PSObject.Properties[$llpField] -or [double]$CompiledStyle.$llpField -ne [double]$Capture.contentRaster.$llpField) { throw "Compiled production constant/resolver differs from actual submitted $llpField." }
    }
}

function Assert-LlpContentPresentation([object]$Capture, [object]$ExportedPresentation = $null) {
    Assert-LlpAuxiliaryPresentation $Capture
    if ([bool]$Capture.solidSurface) { return }
    $llpInk = $Capture.contentPresentation
    if ($null -eq $llpInk -or $llpInk.valid -isnot [bool] -or -not $llpInk.valid -or [uint64]$llpInk.revision -eq 0) { throw 'Glass content omitted actual committed ink presentation.' }
    if ([uint64]$llpInk.sceneGeneration -ne [uint64]$Capture.sceneGeneration -or [uint64]$llpInk.sceneGeneration -ne [uint64]$Capture.presentedSceneGeneration -or [uint64]$llpInk.desktopFrameIdentity -eq 0 -or [uint64]$llpInk.desktopFrameIdentity -ne [uint64]$Capture.freezeFrameIdentity -or [uint64]$llpInk.desktopFrameIdentity -ne [uint64]$Capture.presentedDesktopFrameIdentity) { throw 'Glass ink is not bound to the actual captured committed scene/desktop frame.' }
    if ($llpInk.luminanceValid -isnot [bool] -or [uint64]$llpInk.luminanceFrameIdentity -gt [uint64]$llpInk.desktopFrameIdentity -or ($llpInk.luminanceValid -and [uint64]$llpInk.luminanceFrameIdentity -eq 0)) { throw 'Committed ink used missing or future luminance sample authority.' }
    if (@($llpInk.captions).Count -ne 2) { throw 'Committed ink does not own both actual Flow fixture captions.' }
    $llpCaptionOffset = [int]$Capture.focusedTile.right - [int]$Capture.focusedTile.left + [int]$Capture.scene.gapPx
    for ($llpIndex = 0; $llpIndex -lt 2; ++$llpIndex) {
        foreach ($llpSide in @('left', 'top', 'right', 'bottom')) {
            $llpExpected = [int]$Capture.focusedTile.$llpSide + $(if ($llpIndex -eq 1 -and $llpSide -in @('left', 'right')) { $llpCaptionOffset } else { 0 })
            if ([int]$llpInk.captions[$llpIndex].bounds.$llpSide -ne $llpExpected) { throw 'Committed caption ink is attached to different scene items/bounds.' }
        }
    }
    foreach ($llpSide in @('left', 'top', 'right', 'bottom')) { if ($null -eq $llpInk.PSObject.Properties['auxiliaryBounds'] -or [int]$llpInk.auxiliaryBounds.$llpSide -ne [int]$Capture.auxiliaryPresentation.bounds.$llpSide) { throw 'Committed auxiliary ink bounds differ from actual presented auxiliary.' } }
    if ($null -eq $llpInk.PSObject.Properties['auxiliaryLabel'] -or [string]$llpInk.auxiliaryLabel -cne [string]$Capture.auxiliaryPresentation.text -or $null -eq $llpInk.PSObject.Properties['auxiliaryFocused'] -or $llpInk.auxiliaryFocused -isnot [bool] -or $llpInk.auxiliaryFocused -ne $Capture.auxiliaryPresentation.focused) { throw 'Committed auxiliary ink label/focus differs from actual presented auxiliary.' }
    foreach ($llpAuxInkName in @('auxiliaryText', 'auxiliaryRim')) { if ($null -eq $llpInk.PSObject.Properties[$llpAuxInkName] -or $null -eq $llpInk.$llpAuxInkName) { throw "Committed glass ink omitted $llpAuxInkName." } }
    foreach ($llpRegionInk in @($llpInk.search, $llpInk.focusRim, $llpInk.captions[0].ink, $llpInk.captions[1].ink, $llpInk.auxiliaryText, $llpInk.auxiliaryRim)) {
        if ($llpRegionInk.haloEnabled -isnot [bool] -or (-not $llpRegionInk.haloEnabled -and -not $llpInk.luminanceValid)) { throw 'Unprotected glass ink lacks valid committed luminance selection authority.' }
        foreach ($llpChannel in @('red', 'green', 'blue')) {
            if ($null -eq $llpRegionInk.foreground -or $null -eq $llpRegionInk.foreground.PSObject.Properties[$llpChannel]) { throw 'Committed ink omitted a foreground channel.' }
            $llpValue = [double]$llpRegionInk.foreground.$llpChannel
            if ([double]::IsNaN($llpValue) -or [double]::IsInfinity($llpValue) -or $llpValue -lt 0 -or $llpValue -gt 255 -or $llpValue -ne [Math]::Floor($llpValue)) { throw 'Invalid actual committed ink foreground.' }
        }
    }
    if ($PSBoundParameters.ContainsKey('ExportedPresentation') -and $null -eq $ExportedPresentation) { throw 'Exporter omitted actual committed ink presentation.' }
    if ($null -ne $ExportedPresentation) {
        foreach ($llpField in @('valid', 'revision', 'sceneGeneration', 'desktopFrameIdentity', 'luminanceFrameIdentity', 'luminanceValid', 'auxiliaryLabel', 'auxiliaryFocused')) { if ($null -eq $ExportedPresentation.PSObject.Properties[$llpField] -or $llpInk.$llpField -cne $ExportedPresentation.$llpField) { throw "Exporter ink authority differs from actual committed $llpField." } }
        foreach ($llpSide in @('left', 'top', 'right', 'bottom')) { if ($null -eq $ExportedPresentation.PSObject.Properties['auxiliaryBounds'] -or $llpInk.auxiliaryBounds.$llpSide -ne $ExportedPresentation.auxiliaryBounds.$llpSide) { throw 'Exporter moved committed auxiliary ownership.' } }
        $llpActualRegions = @($llpInk.search, $llpInk.focusRim, $llpInk.captions[0].ink, $llpInk.captions[1].ink, $llpInk.auxiliaryText, $llpInk.auxiliaryRim)
        $llpExportedRegions = @($ExportedPresentation.search, $ExportedPresentation.focusRim, $ExportedPresentation.captions[0].ink, $ExportedPresentation.captions[1].ink, $ExportedPresentation.auxiliaryText, $ExportedPresentation.auxiliaryRim)
        for ($llpIndex = 0; $llpIndex -lt $llpActualRegions.Count; ++$llpIndex) {
            if ($llpActualRegions[$llpIndex].haloEnabled -ne $llpExportedRegions[$llpIndex].haloEnabled) { throw 'Exporter changed the actual committed halo selection.' }
            foreach ($llpChannel in @('red', 'green', 'blue')) { if ($llpActualRegions[$llpIndex].foreground.$llpChannel -ne $llpExportedRegions[$llpIndex].foreground.$llpChannel) { throw 'Exporter changed the actual committed ink foreground.' } }
        }
        if (@($ExportedPresentation.captions).Count -ne 2) { throw 'Exporter changed committed caption ownership.' }
        for ($llpIndex = 0; $llpIndex -lt 2; ++$llpIndex) { foreach ($llpSide in @('left', 'top', 'right', 'bottom')) { if ($llpInk.captions[$llpIndex].bounds.$llpSide -ne $ExportedPresentation.captions[$llpIndex].bounds.$llpSide) { throw 'Exporter moved committed caption ownership.' } } }
    }
}

function Assert-LlpContentFocus([object]$Capture) {
    if ($null -eq $Capture.PSObject.Properties['focus'] -or [string]$Capture.focus -cnotin @('results', 'auxiliary')) { throw 'Actual capture omitted the supported host keyboard focus.' }
    if ($null -eq $Capture.PSObject.Properties['resultKeyboardFocused'] -or $Capture.resultKeyboardFocused -isnot [bool] -or $Capture.resultKeyboardFocused -ne ([string]$Capture.focus -ceq 'results')) { throw 'Actual capture misstates result keyboard focus.' }
    if ($null -ne $Capture.PSObject.Properties['evidenceFocusTarget']) {
        if ([string]$Capture.evidenceFocusTarget -cne [string]$Capture.focus) { throw 'Actual host focus differs from the requested evidence target.' }
    } elseif ([string]$Capture.focus -ceq 'auxiliary') { throw 'Actual auxiliary focus omitted its explicit requested target.' }
    if ($null -eq $Capture.PSObject.Properties['auxiliaryPresentation'] -or $null -eq $Capture.auxiliaryPresentation -or $null -eq $Capture.auxiliaryPresentation.PSObject.Properties['focused'] -or $Capture.auxiliaryPresentation.focused -isnot [bool] -or $Capture.auxiliaryPresentation.focused -ne ([string]$Capture.focus -ceq 'auxiliary')) { throw 'Actual capture invents simultaneous result/auxiliary keyboard focus or omits auxiliary focus.' }
    if ([string]$Capture.focus -ceq 'auxiliary' -and [bool]$Capture.solidSurface) { throw 'Actual host solid auxiliary focus coverage is unavailable.' }
}

function Assert-LlpAuxiliaryPresentation([object]$Capture, [object]$ExportedAuxiliary = $null) {
    Assert-LlpContentFocus $Capture
    if ($null -eq $Capture.PSObject.Properties['auxiliaryPresentation'] -or $null -eq $Capture.auxiliaryPresentation) { throw 'Actual capture omitted auxiliary presentation authority.' }
    $llpAux = $Capture.auxiliaryPresentation
    foreach ($llpField in @('source', 'bounds', 'text', 'focused')) { if ($null -eq $llpAux.PSObject.Properties[$llpField]) { throw "Actual auxiliary presentation omitted $llpField." } }
    if ($llpAux.focused -isnot [bool] -or $llpAux.text -isnot [string] -or [string]::IsNullOrEmpty($llpAux.text)) { throw 'Actual auxiliary text/focus is not a valid captured value.' }
    foreach ($llpSide in @('left', 'top', 'right', 'bottom')) { if ($null -eq $llpAux.bounds.PSObject.Properties[$llpSide] -or [int]$llpAux.bounds.$llpSide -ne [int]$Capture.scene.auxiliary.$llpSide) { throw 'Actual auxiliary presentation bounds differ from scene geometry.' } }
    if ([int]$llpAux.bounds.right -le [int]$llpAux.bounds.left -or [int]$llpAux.bounds.bottom -le [int]$llpAux.bounds.top) { throw 'Actual auxiliary presentation bounds are empty.' }
    if ([bool]$Capture.solidSurface) {
        if ([string]$llpAux.source -ne 'submitted-host-state-not-pixel-proof') { throw 'Solid auxiliary presentation has no explicit host state authority.' }
    } elseif ([string]$llpAux.source -ne 'committed-backend-auxiliary-not-pixel-proof' -or $null -eq $llpAux.PSObject.Properties['rendered'] -or $llpAux.rendered -isnot [bool] -or -not $llpAux.rendered -or $null -eq $llpAux.PSObject.Properties['sceneGeneration'] -or [uint64]$llpAux.sceneGeneration -ne [uint64]$Capture.sceneGeneration -or [uint64]$llpAux.sceneGeneration -ne [uint64]$Capture.presentedSceneGeneration) { throw 'Glass auxiliary is not bound to actual rendered scene authority.' }
    if ($PSBoundParameters.ContainsKey('ExportedAuxiliary')) {
        if ($null -eq $ExportedAuxiliary) { throw 'Exporter omitted actual auxiliary presentation.' }
        $llpFields = @('source', 'text', 'focused')
        if (-not [bool]$Capture.solidSurface) { $llpFields += @('rendered', 'sceneGeneration') }
        foreach ($llpField in $llpFields) { if ($null -eq $ExportedAuxiliary.PSObject.Properties[$llpField] -or $llpAux.$llpField -cne $ExportedAuxiliary.$llpField) { throw "Exporter changed actual auxiliary $llpField." } }
        foreach ($llpSide in @('left', 'top', 'right', 'bottom')) { if ($null -eq $ExportedAuxiliary.PSObject.Properties['bounds'] -or $llpAux.bounds.$llpSide -ne $ExportedAuxiliary.bounds.$llpSide) { throw 'Exporter moved actual auxiliary bounds.' } }
    }
}

function Get-LlpContentRegionInk([object]$Capture) {
    $llpResult = [ordered]@{}
    if ([bool]$Capture.solidSurface) {
        foreach ($llpName in @('search', 'focused-title', 'unfocused-title', 'focus-rim')) { $llpResult[$llpName] = [ordered]@{ foreground = if ($llpName -eq 'focus-rim') { $Capture.contentPalette.focusRim } else { $Capture.contentPalette.text }; haloEnabled = $false; contrastMode = 'transparent-neighbor'; authority = 'explicit-host-solid-policy-not-glass-selection' } }
        Assert-LlpAuxiliaryPresentation $Capture
    } else {
        Assert-LlpContentPresentation $Capture
        $llpInk = $Capture.contentPresentation
        $llpRegions = [ordered]@{ search = $llpInk.search }
        if ([string]$Capture.focus -ceq 'results') {
            $llpRegions['focused-title'] = $llpInk.captions[0].ink; $llpRegions['unfocused-title'] = $llpInk.captions[1].ink; $llpRegions['focus-rim'] = $llpInk.focusRim
        } else {
            $llpRegions['first-title'] = $llpInk.captions[0].ink; $llpRegions['second-title'] = $llpInk.captions[1].ink; $llpRegions['auxiliary-focus-rim'] = $llpInk.auxiliaryRim
        }
        $llpRegions['auxiliary-text'] = $llpInk.auxiliaryText
        foreach ($llpName in $llpRegions.Keys) { $llpRegionInk = $llpRegions[$llpName]; $llpResult[$llpName] = [ordered]@{ foreground = $llpRegionInk.foreground; haloEnabled = [bool]$llpRegionInk.haloEnabled; contrastMode = if ($llpRegionInk.haloEnabled) { 'halo' } else { 'transparent-neighbor' }; authority = 'actual-committed-scene-desktop-and-nonfuture-luminance-sample' } }
    }
    return $llpResult
}

function Get-LlpContentGeometry([object]$Capture) {
    Assert-LlpAuxiliaryPresentation $Capture
    $llpStyle = Get-LlpContentStyle $Capture
    $llpHalo = [int][Math]::Ceiling($llpStyle.textHaloRadiusPixels)
    $llpClip = $Capture.scene.contentClip
    $llpFocused = $Capture.focusedTile
    $llpNeighborOffset = ([int]$llpFocused.right - [int]$llpFocused.left) + [int]$Capture.scene.gapPx
    $llpGeometry = [ordered]@{ regions = [ordered]@{}; icons = [ordered]@{}; style = $llpStyle }
    $llpGeometry.regions.search = [ordered]@{ left = [int]$Capture.scene.searchText.left; top = [int]$Capture.scene.searchText.top; right = [int]$Capture.scene.searchText.right; bottom = [int]$Capture.scene.searchText.bottom }
    $llpTileNames = if ([string]$Capture.focus -ceq 'results') { @('focused', 'unfocused') } else { @('first', 'second') }
    for ($llpTileIndex = 0; $llpTileIndex -lt 2; ++$llpTileIndex) {
        $llpName = $llpTileNames[$llpTileIndex]
        $llpOffset = if ($llpTileIndex -eq 0) { 0 } else { $llpNeighborOffset }
        $llpTile = [ordered]@{ left = [int]$llpFocused.left + $llpOffset; top = [int]$llpFocused.top; right = [int]$llpFocused.right + $llpOffset; bottom = [int]$llpFocused.bottom }
        $llpGeometry.regions[($llpName + '-title')] = [ordered]@{
            left = [Math]::Max([int]$llpClip.left, $llpTile.left - $llpHalo)
            top = [Math]::Max([int]$llpClip.top, $llpTile.bottom - [Math]::Max(36, [int]$Capture.scene.tileFontPx * 2) - $llpHalo)
            right = [Math]::Min([int]$llpClip.right, $llpTile.right + $llpHalo)
            bottom = [Math]::Min([int]$llpClip.bottom, $llpTile.bottom + $llpHalo)
        }
        $llpSize = [int]$Capture.contentRaster.iconSizePx
        $llpIconLeft = $llpTile.left + [Math]::Max(0, [int][Math]::Floor(($llpTile.right - $llpTile.left - $llpSize) / 2.0))
        $llpGeometry.icons[($llpName + '-icon')] = [ordered]@{ tileBounds = $llpTile; iconBounds = [ordered]@{ left = $llpIconLeft; top = $llpTile.top + 8; right = $llpIconLeft + $llpSize; bottom = $llpTile.top + 8 + $llpSize } }
    }
    if ([string]$Capture.focus -ceq 'results') { $llpGeometry.regions['focus-rim'] = [ordered]@{
        left = [Math]::Max([int]$llpClip.left, [int][Math]::Floor([int]$llpFocused.left + $llpStyle.focusRasterOffsetPixels - $llpStyle.focusHalfStrokePixels))
        top = [Math]::Max([int]$llpClip.top, [int][Math]::Floor([int]$llpFocused.top + $llpStyle.focusRasterOffsetPixels - $llpStyle.focusHalfStrokePixels))
        right = [Math]::Min([int]$llpClip.right, [int][Math]::Ceiling([int]$llpFocused.right + $llpStyle.focusRasterOffsetPixels + $llpStyle.focusHalfStrokePixels))
        bottom = [Math]::Min([int]$llpClip.bottom, [int][Math]::Ceiling([int]$llpFocused.bottom + $llpStyle.focusRasterOffsetPixels + $llpStyle.focusHalfStrokePixels))
    } }
    # Host solid auxiliary paint is a different production path, not covered by
    # the material renderer ABI. Do not manufacture an equivalent glyph mask.
    if ([bool]$Capture.solidSurface) { return $llpGeometry }
    $llpAux = $Capture.auxiliaryPresentation.bounds
    $llpWidth = [int]$Capture.viewport.right - [int]$Capture.viewport.left
    $llpHeight = [int]$Capture.viewport.bottom - [int]$Capture.viewport.top
    $llpGeometry.regions['auxiliary-text'] = [ordered]@{ left = [Math]::Max(0, [int]$llpAux.left - $llpHalo); top = [Math]::Max(0, [int]$llpAux.top - $llpHalo); right = [Math]::Min($llpWidth, [int]$llpAux.right + $llpHalo); bottom = [Math]::Min($llpHeight, [int]$llpAux.bottom + $llpHalo) }
    if ($Capture.auxiliaryPresentation.focused) { $llpGeometry.regions['auxiliary-focus-rim'] = [ordered]@{
        left = [Math]::Max(0, [int][Math]::Floor([int]$llpAux.left + $llpStyle.focusRasterOffsetPixels - $llpStyle.focusHalfStrokePixels))
        top = [Math]::Max(0, [int][Math]::Floor([int]$llpAux.top + $llpStyle.focusRasterOffsetPixels - $llpStyle.focusHalfStrokePixels))
        right = [Math]::Min($llpWidth, [int][Math]::Ceiling([int]$llpAux.right + $llpStyle.focusRasterOffsetPixels + $llpStyle.focusHalfStrokePixels))
        bottom = [Math]::Min($llpHeight, [int][Math]::Ceiling([int]$llpAux.bottom + $llpStyle.focusRasterOffsetPixels + $llpStyle.focusHalfStrokePixels))
    } }
    return $llpGeometry
}

function Assert-LlpContentSources([object]$Gold, [object]$Manifest, [object]$Capture) {
    if ([int]$Gold.schemaVersion -ne 1 -or [string]$Gold.executableSha256 -ine [string]$Capture.executableSha256 -or [string]$Gold.buildIdentity -ne [string]$Capture.buildIdentity) { throw 'Fresh-build source manifest does not identify the actual captured executable/build.' }
    $llpSourcePaths = @('MaterialRenderer.cpp', 'MaterialRenderer.h', 'GlassOptics.hlsl', 'GlassOpticsShader.h', 'GlassOptics.cpp', 'GlassOptics.h', 'BackdropCaptureRegion.h', 'PhysicalCaptureRegion.h', 'BlurPlan.h') | ForEach-Object { 'src/LightLaunchpad.NativeUi/' + $_ }
    foreach ($llpSourceSet in @(@($Gold.sources), @($Manifest.productionSources))) {
        if ($llpSourceSet.Count -ne $llpSourcePaths.Count) { throw 'Production coverage/build source set has missing or additional keys.' }
        foreach ($llpSourcePath in $llpSourcePaths) {
            $llpMatches = @($llpSourceSet | Where-Object path -ceq $llpSourcePath)
            if ($llpMatches.Count -ne 1 -or [string]$llpMatches[0].sha256 -notmatch '^[a-fA-F0-9]{64}$') { throw 'Production coverage/build source set has a duplicate, missing, or malformed source identity.' }
        }
    }
    foreach ($llpSourcePath in $llpSourcePaths) {
        $llpGoldHash = [string]($Gold.sources | Where-Object path -ceq $llpSourcePath).sha256
        $llpProducerHash = [string]($Manifest.productionSources | Where-Object path -ceq $llpSourcePath).sha256
        if ($llpGoldHash -ine $llpProducerHash) { throw "Production coverage was compiled from different source bytes: $llpSourcePath." }
    }
}

$llpActual = Get-Content -LiteralPath $ActualDiagnosticsPath -Raw -Encoding UTF8 | ConvertFrom-Json
$llpManifestFile = (Resolve-Path -LiteralPath $CoverageManifestPath).ProviderPath
$llpCoverageRoot = Split-Path -Parent $llpManifestFile
$llpManifest = Get-Content -LiteralPath $llpManifestFile -Raw -Encoding UTF8 | ConvertFrom-Json
if ([string]$llpActual.executableSha256 -notmatch '^[a-fA-F0-9]{64}$' -or [string]$llpManifest.nativeUiExecutableSha256 -notmatch '^[a-fA-F0-9]{64}$' -or [string]$llpActual.executableSha256 -ine [string]$llpManifest.nativeUiExecutableSha256) { throw 'Production coverage must identify the same exact NativeUi executable SHA256 as the actual composed PNG.' }
if ([int]$llpManifest.effectiveDpi -ne [int]$llpActual.effectiveDpi -or ($llpManifest.scene | ConvertTo-Json -Depth 8 -Compress) -ne ($llpActual.scene | ConvertTo-Json -Depth 8 -Compress)) { throw 'Production coverage does not match actual DPI/scene geometry.' }
if ($null -eq $llpActual.contentPalette) { throw 'Actual capture omitted its submitted content palette; diagnostics alone are not pixel proof.' }
if ($null -eq $llpActual.contentRaster -or [int]$llpActual.contentRaster.iconSizePx -le 0) { throw 'Actual capture omitted its submitted icon raster size.' }
if ([int]$llpManifest.schemaVersion -ne 1) { throw 'Unsupported production coverage manifest schema.' }
$llpGold = Get-Content -LiteralPath $NativeSourceManifestPath -Raw -Encoding UTF8 | ConvertFrom-Json
Assert-LlpContentSources $llpGold $llpManifest $llpActual
Assert-LlpContentStyle $llpActual $llpManifest.compiledStyle
Assert-LlpContentPresentation $llpActual $llpManifest.contentPresentation
Assert-LlpAuxiliaryPresentation $llpActual $llpManifest.auxiliaryPresentation
$llpActualInk = Get-LlpContentRegionInk $llpActual
if ([string]$llpActual.query -cne 'Flow' -or [string]$llpManifest.content.query -cne 'Flow' -or [string]$llpManifest.content.focus -cne [string]$llpActual.focus -or $llpManifest.content.resultKeyboardFocused -isnot [bool] -or $llpManifest.content.resultKeyboardFocused -ne $llpActual.resultKeyboardFocused) { throw 'Production coverage does not own the actual fixed Flow query/host keyboard focus.' }
$llpTitleFields = if ([string]$llpActual.focus -ceq 'results') { @('focusedTitle', 'unfocusedTitle') } else { @('firstTitle', 'secondTitle') }
if ([string]$llpManifest.content.($llpTitleFields[0]) -cne 'Flow Beta' -or [string]$llpManifest.content.($llpTitleFields[1]) -cne 'Flow Alpha') { throw 'Production coverage changed the actual first/second Flow fixture labels.' }
if ($null -eq $llpActual.searchPresentation -or $null -eq $llpManifest.searchPresentation -or ($llpActual.searchPresentation | ConvertTo-Json -Depth 4 -Compress) -ne ($llpManifest.searchPresentation | ConvertTo-Json -Depth 4 -Compress)) { throw 'Production coverage does not match the actual submitted search/caret/selection/IME presentation.' }
if ([bool]$llpManifest.solidSurface -ne [bool]$llpActual.solidSurface) { throw 'Production coverage and actual capture use different solid/glass styles.' }
$llpExpectedGeometry = Get-LlpContentGeometry $llpActual
$llpBitmap = [Drawing.Bitmap]::new((Resolve-Path -LiteralPath $ActualPngPath).ProviderPath)
$llpMeasurements = [Collections.Generic.List[object]]::new()
$llpErrors = [Collections.Generic.List[string]]::new()
try {
    if ($llpBitmap.Width -ne [int]$llpManifest.viewport.width -or $llpBitmap.Height -ne [int]$llpManifest.viewport.height -or $llpBitmap.Width -ne ([int]$llpActual.viewport.right - [int]$llpActual.viewport.left) -or $llpBitmap.Height -ne ([int]$llpActual.viewport.bottom - [int]$llpActual.viewport.top)) { throw 'Actual PNG, capture, and production coverage physical viewports differ.' }
    if (@($llpManifest.regions).Count -ne $llpActualInk.Count) { throw 'Production coverage does not contain exactly the actual required content regions.' }
    foreach ($llpRequiredRegion in $llpActualInk.Keys) {
        if (@($llpManifest.regions | Where-Object name -eq $llpRequiredRegion).Count -ne 1) { throw "Coverage must contain exactly one $llpRequiredRegion region." }
    }
    foreach ($llpRegion in $llpManifest.regions) {
        $llpExpectedKind = if ($llpRegion.name -in @('focus-rim', 'auxiliary-focus-rim')) { 'focus' } else { 'glyph' }
        $llpExpectedSlot = switch ($llpRegion.name) { 'auxiliary-text' { 'auxiliaryText' }; 'auxiliary-focus-rim' { 'auxiliaryRim' }; 'focus-rim' { 'focusRim' }; default { 'text' } }
        if ($llpRegion.kind -ne $llpExpectedKind -or $llpRegion.foregroundSlot -ne $llpExpectedSlot) { throw 'Content coverage kind/foreground does not match its actual production layer.' }
        foreach ($llpSide in @('left', 'top', 'right', 'bottom')) {
            if ([int]$llpRegion.bounds.$llpSide -ne [int]$llpExpectedGeometry.regions.([string]$llpRegion.name).$llpSide) { throw "Coverage bounds omit or move actual $($llpRegion.name) pixels." }
        }
        $llpCommittedRegion = $llpActualInk.([string]$llpRegion.name)
        if ([string]$llpRegion.contrastMode -ne [string]$llpCommittedRegion.contrastMode -or [bool]$llpRegion.haloEnabled -ne [bool]$llpCommittedRegion.haloEnabled) { throw 'Coverage contrast mode differs from the actual rendered ink style.' }
        $llpDeclaredHaloRadius = if (-not $llpCommittedRegion.haloEnabled) { 0.0 } elseif ($llpExpectedKind -eq 'focus') { $llpExpectedGeometry.style.focusHaloRadiusPixels } else { $llpExpectedGeometry.style.textHaloRadiusPixels }
        if ([Math]::Abs([double]$llpRegion.haloRadiusPixels - $llpDeclaredHaloRadius) -gt .001) { throw 'Coverage halo geometry differs from the actual production style.' }
        $llpForeground = $llpCommittedRegion.foreground
        if ($null -eq $llpForeground) { throw "No actual committed foreground for $($llpRegion.name)." }
        $llpCoverage = [Drawing.Bitmap]::new((Join-Path $llpCoverageRoot ([string]$llpRegion.coveragePng)))
        $llpAdjacencyRadius = if ($llpExpectedKind -eq 'focus') { $llpExpectedGeometry.style.focusAdjacencyRadiusPixels } else { $llpExpectedGeometry.style.textAdjacencyRadiusPixels }
        try { $llpPixels = [LlpMaterialContentPixels]::Region($llpBitmap, $llpCoverage, [int]$llpRegion.bounds.left, [int]$llpRegion.bounds.top, [int]$llpRegion.bounds.right, [int]$llpRegion.bounds.bottom, [int]$llpForeground.red, [int]$llpForeground.green, [int]$llpForeground.blue, $llpAdjacencyRadius, [string]$llpCommittedRegion.contrastMode) }
        finally { $llpCoverage.Dispose() }
        $llpMinimum = if ($llpRegion.kind -eq 'glyph') { 4.5 } else { 3.0 }
        $llpMeasurements.Add([ordered]@{ name = [string]$llpRegion.name; kind = [string]$llpRegion.kind; requiredContrast = $llpMinimum; contrastMode = $llpCommittedRegion.contrastMode; inkAuthority = $llpCommittedRegion.authority; foreground = $llpForeground; adjacency = if ($llpCommittedRegion.contrastMode -eq 'transparent-neighbor') { 'all-actual-nearest-transparent-coverage-contour-samples' } else { 'actual-composite-RGB-at-high-coverage-halo-pixels-alpha-at-least-191' }; pixels = $llpPixels })
        if ($llpPixels['coreSampleCount'] -lt 8 -or $llpPixels['pairedHaloSamples'] -lt 8 -or $llpPixels['unpairedHaloSamples'] -gt 0 -or $llpPixels['unpairedCoreAdjacencySamples'] -gt 0 -or $llpPixels['unmatchedForegroundCorePixels'] -gt 0 -or $llpPixels['minimumActualCoreHaloContrast'] -lt $llpMinimum) { $llpErrors.Add("$($llpRegion.name) failed actual foreground/core-halo contrast.") }
    }
    if (@($llpManifest.fixtureIcon.placements).Count -ne 2) { throw 'Independent fixture requires exactly two actual first/second icon placements.' }
    foreach ($llpIconName in $llpExpectedGeometry.icons.Keys) { if (@($llpManifest.fixtureIcon.placements | Where-Object name -eq $llpIconName).Count -ne 1) { throw 'Independent fixture icon naming invents a focused result or changes actual fixture ownership.' } }
    $llpIcon = [Drawing.Bitmap]::new((Join-Path $llpCoverageRoot ([string]$llpManifest.fixtureIcon.templatePng)))
    try {
        if ($llpIcon.Width -ne [int]$llpActual.contentRaster.iconSizePx -or $llpIcon.Height -ne [int]$llpActual.contentRaster.iconSizePx) { throw 'Independent fixture raster dimensions do not match the actual submitted icon size.' }
        foreach ($llpPlacement in $llpManifest.fixtureIcon.placements) {
            foreach ($llpRectangle in @('iconBounds', 'tileBounds')) { foreach ($llpSide in @('left', 'top', 'right', 'bottom')) {
                if ([int]$llpPlacement.$llpRectangle.$llpSide -ne [int]$llpExpectedGeometry.icons.([string]$llpPlacement.name).$llpRectangle.$llpSide) { throw 'Independent fixture placement differs from actual production icon geometry.' }
            } }
            $llpPixels = [LlpMaterialContentPixels]::Icon($llpBitmap, $llpIcon, [int]$llpPlacement.iconBounds.left, [int]$llpPlacement.iconBounds.top, [int]$llpPlacement.tileBounds.left, [int]$llpPlacement.tileBounds.top, [int]$llpPlacement.tileBounds.right, [int]$llpPlacement.tileBounds.bottom)
            $llpMeasurements.Add([ordered]@{ name = [string]$llpPlacement.name; kind = 'independent-fixture-icon'; pixels = $llpPixels })
            if ($llpPixels['observedBluePixels'] -eq 0 -or $llpPixels['opaqueTemplateMismatchRatio'] -gt .05 -or $llpPixels['duplicatedComponentRatio'] -gt .05 -or $llpPixels['focusedTileScaleDeltaPercent'] -gt .5) { $llpErrors.Add("$($llpPlacement.name) failed independent opaque fixture ownership/duplicate/scale checks.") }
        }
    } finally { $llpIcon.Dispose() }
} finally { $llpBitmap.Dispose() }
$llpReport = [ordered]@{ schemaVersion = 1; accepted = $llpErrors.Count -eq 0; source = 'actual composed PNG pixels against independently exported same-production coverage and fixture RGBA'; executableSha256 = [string]$llpActual.executableSha256; buildIdentity = [string]$llpActual.buildIdentity; effectiveDpi = [int]$llpActual.effectiveDpi; productionSources = @($llpManifest.productionSources); compiledStyle = $llpManifest.compiledStyle; contentPresentation = $llpActual.contentPresentation; measurements = $llpMeasurements.ToArray(); failures = $llpErrors.ToArray() }
$llpReport.auxiliaryPresentation = $llpActual.auxiliaryPresentation
$llpReport.focus = [string]$llpActual.focus
$llpReport.evidenceFocusTarget = [string]$llpActual.evidenceFocusTarget
$llpReport.resultKeyboardFocused = [bool]$llpActual.resultKeyboardFocused
$llpReport.auxiliaryCoverageScope = if ([bool]$llpActual.solidSurface) { 'unavailable-actual-host-solid-auxiliary-paint-not-exported' } elseif ($llpActual.auxiliaryPresentation.focused) { 'actual-auxiliary-glyph-and-focused-rim' } else { 'actual-auxiliary-glyph-unfocused-optical-border-not-focus-indicator' }
$llpOutputFile = [IO.Path]::GetFullPath($OutputPath)
if (Test-Path -LiteralPath $llpOutputFile) {
    $llpOutputItem = Get-Item -LiteralPath $llpOutputFile
    if ($llpOutputItem.PSIsContainer -or ($llpOutputItem.Attributes -band [IO.FileAttributes]::ReparsePoint)) { throw 'Content report target is not an ordinary file.' }
}
$llpReport | ConvertTo-Json -Depth 10 | Set-Content -LiteralPath $llpOutputFile -Encoding UTF8
if ($llpErrors.Count -gt 0) { throw ($llpErrors -join ' ') }
'PASS MaterialContent_ActualGlyphHaloRimAndIndependentFixture'
