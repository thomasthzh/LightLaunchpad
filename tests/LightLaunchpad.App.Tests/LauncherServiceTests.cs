using System.IO;
using LightLaunchpad.App.Services;
using LightLaunchpad.Core.Shortcuts;

namespace LightLaunchpad.App.Tests;

public sealed class LauncherServiceTests
{
    public static void ResolveLaunchUrl_AllowsHttpHttpsAndSupportedGameLauncherTargets()
    {
        var cases = new[]
        {
            ("http://example.com", "http://example.com/"),
            ("https://example.com/docs", "https://example.com/docs"),
            ("HTTPS://EXAMPLE.COM", "https://example.com/"),
            ("steam://rungameid/4027870", "steam://rungameid/4027870"),
            ("com.epicgames.launcher://apps/fn%3A4fe75bbc%3AFortnite?action=launch&silent=true", "com.epicgames.launcher://apps/fn%3A4fe75bbc%3AFortnite?action=launch&silent=true"),
            ("uplay://launch/5059/0", "uplay://launch/5059/0"),
            ("ms-xbox://game/?productId=9NBLGGH4NNS1", "ms-xbox://game/?productId=9NBLGGH4NNS1"),
            ("ms-windows-store://pdp/?productid=9WZDNCRFJ3TJ", "ms-windows-store://pdp/?productid=9WZDNCRFJ3TJ")
        };

        foreach (var (rawUrl, expectedUrl) in cases)
        {
            var item = new LaunchItem("Test", @"C:\Launchpad\Test.url", rawUrl, LaunchItemKind.Url);
            var resolved = LauncherService.ResolveLaunchUrl(item);
            TestAssert.Equal(expectedUrl, resolved);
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
            "javascript:alert(1)",
            "https://user:pass@example.com",
            "steam://openurl/https://evil.invalid",
            "steam://run/570//--evil-arg"
        };

        foreach (var target in unsafeTargets)
        {
            var item = new LaunchItem("Unsafe", safeUrlFile, target, LaunchItemKind.Url);
            var threwNonUnsupported = false;
            try
            {
                _ = LauncherService.ResolveLaunchUrl(item);
            }
            catch (UnsupportedUrlSchemeException)
            {
                threwNonUnsupported = false;
            }
            catch (InvalidOperationException)
            {
                threwNonUnsupported = true;
            }

            TestAssert.True(threwNonUnsupported);
        }
    }

    public static void ResolveLaunchUrl_DistinguishesUnsupportedProtocolFromUnsafeShortcut()
    {
        var tempDir = CreateTempDirectory();
        var customUrlFile = Path.Combine(tempDir, "Discord.url");
        File.WriteAllText(customUrlFile, """
            [InternetShortcut]
            URL=discord://channels/123/456
            """);

        var item = new LaunchItem("Discord", customUrlFile, TargetPath: null, LaunchItemKind.Url);

        UnsupportedUrlSchemeException? caught = null;
        try
        {
            _ = LauncherService.ResolveLaunchUrl(item);
        }
        catch (UnsupportedUrlSchemeException ex)
        {
            caught = ex;
        }

        TestAssert.True(caught is not null);
        TestAssert.Equal("discord", caught!.Scheme);
        TestAssert.Equal("discord://channels/123/456", caught.CanonicalUrl);

        var allowed = LauncherService.ResolveLaunchUrl(item, new[] { "discord" });
        TestAssert.Equal("discord://channels/123/456", allowed);
    }

    public static void ResolveLaunchUrl_BlocksUrlFileWhenUrlWasRejectedAsUnsafeOrSourcePathIsUnsafe()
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

        var uncSourceItem = new LaunchItem("Unc", @"\\attacker.invalid\share\evil.url", TargetPath: null, LaunchItemKind.Url);
        var uncThrew = false;
        try
        {
            _ = LauncherService.ResolveLaunchUrl(uncSourceItem);
        }
        catch (InvalidOperationException)
        {
            uncThrew = true;
        }

        TestAssert.True(uncThrew);
    }

    private static string CreateTempDirectory()
    {
        var path = Path.Combine(Path.GetTempPath(), "LightLaunchpad.App.Tests", Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(path);
        return path;
    }
}
