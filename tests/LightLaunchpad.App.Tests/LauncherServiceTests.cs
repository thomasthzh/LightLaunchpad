using System.IO;
using LightLaunchpad.App.Services;
using LightLaunchpad.Core.Shortcuts;

namespace LightLaunchpad.App.Tests;

public sealed class LauncherServiceTests
{
    public static void ResolveLaunchUrl_AllowsHttpHttpsAndSteamTargets()
    {
        var validUrls = new[]
        {
            "http://example.com",
            "https://example.com/docs",
            "HTTPS://EXAMPLE.COM",
            "steam://rungameid/4027870"
        };

        foreach (var url in validUrls)
        {
            var item = new LaunchItem("Test", @"C:\Launchpad\Test.url", url, LaunchItemKind.Url);
            var resolved = LauncherService.ResolveLaunchUrl(item);
            TestAssert.Equal(url, resolved);
        }
    }

    public static void ResolveLaunchUrl_BlocksUnsafeTargetAndDoesNotFallbackToSourcePath()
    {
        var tempDir = CreateTempDirectory();
        var safeUrlFile = Path.Combine(tempDir, "Safe.url");
        File.WriteAllText(safeUrlFile, """
            [InternetShortcut]
            URL=https://example.com
            """);

        var unsafeTargets = new[]
        {
            "file:///C:/Windows/System32/cmd.exe",
            @"\\attacker.invalid\share\payload.exe",
            @"C:\Windows\System32\cmd.exe",
            "ms-msdt:/id/PCWDiagnostic",
            "javascript:alert(1)"
        };

        foreach (var target in unsafeTargets)
        {
            var item = new LaunchItem("Unsafe", safeUrlFile, target, LaunchItemKind.Url);
            var threw = false;
            try
            {
                _ = LauncherService.ResolveLaunchUrl(item);
            }
            catch (InvalidOperationException)
            {
                threw = true;
            }

            TestAssert.True(threw);
        }
    }

    public static void ResolveLaunchUrl_BlocksUrlFileWhenUrlWasRejectedAsUnsafe()
    {
        var tempDir = CreateTempDirectory();
        var unsafeUrlFile = Path.Combine(tempDir, "Unsafe.url");
        File.WriteAllText(unsafeUrlFile, """
            [InternetShortcut]
            URL=file:///C:/Windows/System32/calc.exe
            """);

        var item = new LaunchItem("Unsafe", unsafeUrlFile, TargetPath: null, LaunchItemKind.Url);
        var threw = false;
        try
        {
            _ = LauncherService.ResolveLaunchUrl(item);
        }
        catch (InvalidOperationException)
        {
            threw = true;
        }

        TestAssert.True(threw);
    }

    private static string CreateTempDirectory()
    {
        var path = Path.Combine(Path.GetTempPath(), "LightLaunchpad.App.Tests", Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(path);
        return path;
    }
}
