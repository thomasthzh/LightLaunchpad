using System.IO;
using LightLaunchpad.App.Services;
using LightLaunchpad.Core.Shortcuts;

namespace LightLaunchpad.App.Tests;

public sealed class IconSourceResolverTests
{
    public static void ResolveIconSources_PrefersSteamUrlIconFile()
    {
        var tempDir = CreateTempDirectory();
        var iconPath = Path.Combine(tempDir, "steam-game.ico");
        var shortcutPath = Path.Combine(tempDir, "卡片魔王：只剩个头！.url");
        File.WriteAllText(iconPath, "");
        File.WriteAllText(shortcutPath, $"""
            [InternetShortcut]
            URL=steam://rungameid/3720420
            IconFile={iconPath}
            IconIndex=0
            """);

        var sources = IconSourceResolver.ResolveIconSources(
            shortcutPath,
            "steam://rungameid/3720420",
            LaunchItemKind.Url);

        TestAssert.SequenceEqual(new[] { iconPath, shortcutPath }, sources);
    }

    public static void ResolveIconSources_FallsBackToUrlFileWhenIconFileIsMissing()
    {
        var tempDir = CreateTempDirectory();
        var shortcutPath = Path.Combine(tempDir, "Steam Game.url");
        File.WriteAllText(shortcutPath, $"""
            [InternetShortcut]
            URL=steam://rungameid/123
            IconFile={Path.Combine(tempDir, "missing.ico")}
            """);

        var sources = IconSourceResolver.ResolveIconSources(
            shortcutPath,
            "steam://rungameid/123",
            LaunchItemKind.Url);

        TestAssert.SequenceEqual(new[] { shortcutPath }, sources);
    }

    public static void ResolveIconSources_RejectsUncDeviceAdsAndReservedIconFilesAndFallsBackToUrlFile()
    {
        var tempDir = CreateTempDirectory();
        var unsafeIconPaths = new[]
        {
            @"\\attacker.invalid\share\evil.ico",
            "//attacker.invalid/share/evil.ico",
            @"\\?\C:\Windows\System32\shell32.dll",
            @"\\.\C:\Windows\System32\shell32.dll",
            @"C:\Icons\app.ico:Zone.Identifier",
            @"C:\Icons\NUL.ico"
        };

        for (var i = 0; i < unsafeIconPaths.Length; i++)
        {
            var shortcutPath = Path.Combine(tempDir, $"unsafe-icon-{i}.url");
            File.WriteAllText(shortcutPath, $"""
                [InternetShortcut]
                URL=https://example.com
                IconFile={unsafeIconPaths[i]}
                """);

            var sources = IconSourceResolver.ResolveIconSources(
                shortcutPath,
                "https://example.com",
                LaunchItemKind.Url);

            TestAssert.SequenceEqual(new[] { shortcutPath }, sources);
        }
    }

    public static void ResolveIconSources_RejectsUnsafeSourcePathBeforeProbing()
    {
        var unsafeSourcePaths = new[]
        {
            @"\\attacker.invalid\share\evil.url",
            @"\\?\C:\Launchpad\evil.url",
            @"C:\Launchpad\evil.url:stream",
            @"C:\Launchpad\CON.url"
        };

        foreach (var sourcePath in unsafeSourcePaths)
        {
            var sources = IconSourceResolver.ResolveIconSources(
                sourcePath,
                "https://example.com",
                LaunchItemKind.Url);

            TestAssert.SequenceEqual(Array.Empty<string>(), sources);
        }
    }

    public static void ResolveIconSources_RejectsUncShortcutTargetAndFallsBackToShortcutFile()
    {
        var tempDir = CreateTempDirectory();
        var shortcutPath = Path.Combine(tempDir, "RemoteApp.lnk");
        File.WriteAllText(shortcutPath, "");

        var sources = IconSourceResolver.ResolveIconSources(
            shortcutPath,
            @"\\attacker.invalid\share\app.exe",
            LaunchItemKind.Shortcut);

        TestAssert.SequenceEqual(new[] { shortcutPath }, sources);
    }

    private static string CreateTempDirectory()
    {
        var path = Path.Combine(Path.GetTempPath(), "LightLaunchpad.App.Tests", Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(path);
        return path;
    }
}
