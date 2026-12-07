using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Imaging;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

// Test-side screen sampling only. No injected renderer state or production API.
public static class LightLaunchpadDisplayExperienceProbe
{
    [StructLayout(LayoutKind.Sequential)]
    private struct Rect { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll")]
    private static extern uint GetWindowThreadProcessId(IntPtr window, out uint processId);
    [DllImport("user32.dll")]
    private static extern bool GetWindowRect(IntPtr window, out Rect rectangle);
    [DllImport("user32.dll")]
    private static extern bool IsWindowVisible(IntPtr window);
    [DllImport("user32.dll")]
    private static extern bool GetWindowDisplayAffinity(IntPtr window, out uint affinity);
    [DllImport("user32.dll")]
    private static extern IntPtr GetDC(IntPtr window);
    [DllImport("user32.dll")]
    private static extern int ReleaseDC(IntPtr window, IntPtr dc);
    [DllImport("user32.dll", CharSet = CharSet.Unicode)]
    private static extern IntPtr SendMessage(IntPtr window, uint message, UIntPtr wParam, IntPtr lParam);
    [DllImport("gdi32.dll")]
    private static extern bool BitBlt(IntPtr destination, int x, int y, int width, int height, IntPtr source, int sourceX, int sourceY, uint operation);
    [DllImport("dwmapi.dll")]
    private static extern int DwmFlush();

    public sealed class Frame
    {
        public double ElapsedMilliseconds;
        public bool WindowVisible;
        public double DistanceFromHidden;
        public double NormalizedDistance;
    }
    public sealed class Sequence
    {
        public string Measurement = "Real composed desktop BitBlt on a constant interior glass ROI; no PrintWindow, freeze, or ownership flag. Sampling is not a performance benchmark.";
        public double CloseHandlerMilliseconds;
        public uint SamplingDisplayAffinity;
        public double OpenToHiddenPixelDistance;
        public Frame[] Frames;
        public int IntermediateVisibleFrames;
        public double IntermediateRange;
        public int MiddleFrameIndex;
        public string BeforeImage, MiddleImage, AfterImage;
    }

    private static Bitmap Capture(IntPtr screen, int x, int y, int width, int height)
    {
        var bitmap = new Bitmap(width, height, PixelFormat.Format32bppArgb);
        try
        {
            using (var graphics = Graphics.FromImage(bitmap))
            {
                IntPtr destination = graphics.GetHdc();
                try
                {
                    if (!BitBlt(destination, 0, 0, width, height, screen, x, y, 0x40CC0020))
                        throw new InvalidOperationException("Real desktop ROI capture failed.");
                }
                finally { graphics.ReleaseHdc(destination); }
            }
            return bitmap;
        }
        catch { bitmap.Dispose(); throw; }
    }

    private static byte[] Pixels(Bitmap bitmap)
    {
        var data = bitmap.LockBits(new Rectangle(0, 0, bitmap.Width, bitmap.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
        try
        {
            var pixels = new byte[bitmap.Width * bitmap.Height * 4];
            for (int y = 0; y < bitmap.Height; ++y)
                Marshal.Copy(IntPtr.Add(data.Scan0, y * data.Stride), pixels, y * bitmap.Width * 4, bitmap.Width * 4);
            return pixels;
        }
        finally { bitmap.UnlockBits(data); }
    }

    private static double Distance(byte[] left, byte[] right)
    {
        long total = 0;
        for (int index = 0; index < left.Length; index += 4)
            for (int channel = 0; channel < 3; ++channel)
                total += Math.Abs((int)left[index + channel] - right[index + channel]);
        return total / (double)(left.Length / 4 * 3);
    }

    public static Sequence CaptureClose(IntPtr window, uint expectedProcessId, int x, int y, int width, int height, string evidenceDirectory)
    {
        uint actualProcessId;
        uint samplingAffinity;
        Rect rectangle;
        GetWindowThreadProcessId(window, out actualProcessId);
        if (actualProcessId != expectedProcessId || !IsWindowVisible(window) || !GetWindowRect(window, out rectangle))
            throw new InvalidOperationException("The close sequence requires the exact owned, visible probe HWND.");
        if (!GetWindowDisplayAffinity(window, out samplingAffinity))
            throw new InvalidOperationException("Cannot inspect the owned HWND capture affinity before sampling.");
        if (width < 8 || height < 8 || width > 256 || height > 256 || x < rectangle.Left || y < rectangle.Top || x + width > rectangle.Right || y + height > rectangle.Bottom)
            throw new ArgumentOutOfRangeException("ROI", "Screen ROI must remain inside the owned probe window.");

        var images = new List<Bitmap>();
        var frames = new List<Frame>();
        IntPtr screen = GetDC(IntPtr.Zero);
        if (screen == IntPtr.Zero) throw new InvalidOperationException("Cannot acquire the real desktop DC.");
        try
        {
            if (DwmFlush() != 0) throw new InvalidOperationException("DwmFlush failed before the close sequence.");
            images.Add(Capture(screen, x, y, width, height));
            frames.Add(new Frame { ElapsedMilliseconds = 0.0, WindowVisible = true });
            var timer = Stopwatch.StartNew();
            SendMessage(window, 0x0312, new UIntPtr(0x4C55u), IntPtr.Zero);
            var result = new Sequence { CloseHandlerMilliseconds = timer.Elapsed.TotalMilliseconds, SamplingDisplayAffinity = samplingAffinity };
            while (timer.ElapsedMilliseconds < 300)
            {
                if (DwmFlush() != 0) throw new InvalidOperationException("DwmFlush failed during close sampling.");
                images.Add(Capture(screen, x, y, width, height));
                frames.Add(new Frame { ElapsedMilliseconds = timer.Elapsed.TotalMilliseconds, WindowVisible = IsWindowVisible(window) });
                if (frames.Count > 120) throw new InvalidOperationException("Close sequence sampling exceeded its bound.");
                // External DwmFlush is not a session-wide presentation fence or
                // guaranteed pacing source. Bound this test-side sampling loop.
                Thread.Sleep(4);
            }
            if (IsWindowVisible(window)) throw new InvalidOperationException("Close animation did not hide the owned probe within 300 ms.");
            byte[] hidden = Pixels(images[images.Count - 1]);
            result.OpenToHiddenPixelDistance = Distance(Pixels(images[0]), hidden);
            int middle = 0;
            double middleError = double.MaxValue;
            double minimum = 1.0, maximum = 0.0;
            for (int index = 0; index < images.Count; ++index)
            {
                frames[index].DistanceFromHidden = Distance(Pixels(images[index]), hidden);
                frames[index].NormalizedDistance = frames[index].DistanceFromHidden / Math.Max(0.001, result.OpenToHiddenPixelDistance);
                double normalized = frames[index].NormalizedDistance;
                if (index > 0 && frames[index].WindowVisible && normalized >= 0.10 && normalized <= 0.90)
                {
                    ++result.IntermediateVisibleFrames;
                    minimum = Math.Min(minimum, normalized);
                    maximum = Math.Max(maximum, normalized);
                }
                if (Math.Abs(normalized - 0.5) < middleError)
                {
                    middleError = Math.Abs(normalized - 0.5);
                    middle = index;
                }
            }
            result.IntermediateRange = result.IntermediateVisibleFrames > 0 ? maximum - minimum : 0.0;
            result.MiddleFrameIndex = middle;
            result.Frames = frames.ToArray();
            result.BeforeImage = Path.Combine(evidenceDirectory, "display-close-before.png");
            result.MiddleImage = Path.Combine(evidenceDirectory, "display-close-middle.png");
            result.AfterImage = Path.Combine(evidenceDirectory, "display-close-after.png");
            images[0].Save(result.BeforeImage, ImageFormat.Png);
            images[middle].Save(result.MiddleImage, ImageFormat.Png);
            images[images.Count - 1].Save(result.AfterImage, ImageFormat.Png);
            return result;
        }
        finally
        {
            ReleaseDC(IntPtr.Zero, screen);
            foreach (var bitmap in images) bitmap.Dispose();
        }
    }
}
