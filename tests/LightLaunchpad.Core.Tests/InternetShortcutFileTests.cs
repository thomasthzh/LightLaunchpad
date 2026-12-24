using LightLaunchpad.Core.Shortcuts;

namespace LightLaunchpad.Core.Tests;

public sealed class InternetShortcutFileTests
{
    public static void Read_ParsesSteamUrlIconFileAndIndex()
    {
        var tempDir = TestPaths.CreateTempDirectory();
        var iconPath = Path.Combine(tempDir, "steam-game.ico");
        var shortcutPath = Path.Combine(tempDir, "妹居物语 Demo.url");
        File.WriteAllText(shortcutPath, $"""
            [InternetShortcut]
            IDList=
            IconIndex=0
            URL=steam://rungameid/4027870
            IconFile="{iconPath}"
            """);

        var info = InternetShortcutFile.Read(shortcutPath);

        TestAssert.Equal("steam://rungameid/4027870", info.Url);
        TestAssert.Equal(iconPath, info.IconFile);
        TestAssert.Equal(0, info.IconIndex);
    }

    public static void Read_AllowsHttpHttpsAndSupportedGameLauncherSchemesWithLocalDriveIcon()
    {
        var tempDir = TestPaths.CreateTempDirectory();
        var cases = new[]
        {
            ("http://example.com/app", "http://example.com/app", @"C:\Icons\app.ico", @"C:\Icons\app.ico"),
            ("https://example.com/docs?q=1", "https://example.com/docs?q=1", "\"D:\\Games\\docs.ico\"", @"D:\Games\docs.ico"),
            ("HTTPS://EXAMPLE.COM/UPPER", "https://example.com/UPPER", @"C:/Icons/upper.ico", @"C:\Icons\upper.ico"),
            ("STEAM://rungameid/4027870", "steam://rungameid/4027870", @"E:\Steam\game.ico", @"E:\Steam\game.ico"),
            ("steam://run/570", "steam://run/570", @"C:\Steam\dota.ico", @"C:\Steam\dota.ico"),
            ("steam://launch/730/dialog", "steam://launch/730/dialog", @"C:\Steam\cs.ico", @"C:\Steam\cs.ico"),
            ("steam://open/games", "steam://open/games", @"C:\Steam\steam.ico", @"C:\Steam\steam.ico"),
            ("com.epicgames.launcher://apps/fn%3A4fe75bbc%3AFortnite?action=launch&silent=true", "com.epicgames.launcher://apps/fn%3A4fe75bbc%3AFortnite?action=launch&silent=true", @"C:\Epic\fn.ico", @"C:\Epic\fn.ico"),
            ("uplay://launch/5059/0", "uplay://launch/5059/0", @"C:\Ubisoft\game.ico", @"C:\Ubisoft\game.ico"),
            ("ms-xbox://game/?productId=9NBLGGH4NNS1", "ms-xbox://game/?productId=9NBLGGH4NNS1", @"C:\Xbox\game.ico", @"C:\Xbox\game.ico"),
            ("ms-windows-store://pdp/?productid=9WZDNCRFJ3TJ", "ms-windows-store://pdp/?productid=9WZDNCRFJ3TJ", @"C:\Store\app.ico", @"C:\Store\app.ico")
        };

        for (var i = 0; i < cases.Length; i++)
        {
            var (rawUrl, expectedUrl, rawIconPath, expectedIconPath) = cases[i];
            var shortcutPath = Path.Combine(tempDir, $"valid-{i}.url");
            File.WriteAllText(shortcutPath, $"""
                [InternetShortcut]
                URL={rawUrl}
                IconFile={rawIconPath}
                IconIndex=0
                """);

            var info = InternetShortcutFile.Read(shortcutPath);

            TestAssert.Equal(expectedUrl, info.Url);
            TestAssert.Equal(expectedIconPath, info.IconFile);
        }
    }

    public static void Read_RejectsUnsafeUrlsDisallowedSchemesAndInvalidLauncherActions()
    {
        var tempDir = TestPaths.CreateTempDirectory();
        var unsafeUrls = new[]
        {
            "file:///C:/Windows/System32/calc.exe",
            "file://attacker.invalid/share/payload.exe",
            @"\\attacker.invalid\share\payload.exe",
            "//attacker.invalid/share/payload.exe",
            @"\\?\C:\Windows\System32\cmd.exe",
            @"\\.\C:\Windows\System32\cmd.exe",
            @"C:\Windows\System32\cmd.exe",
            "cmd.exe",
            "ms-msdt:/id/PCWDiagnostic",
            "javascript:alert(1)",
            "search-ms:query=passwords",
            "shell:AppsFolder",
            "steam://",
            "http://",
            // UserInfo (user@host) must be rejected
            "https://user:pass@example.com/app",
            "https://trusted.com@evil.invalid/phish",
            "steam://user@rungameid/4027870",
            // Steam action / AppID / launch-argument restrictions
            "steam://openurl/https://evil.invalid",
            "steam://install/4027870",
            "steam://uninstall/4027870",
            "steam://rungameid/",
            "steam://rungameid/notanumber",
            "steam://rungameid/4027870?extra=1",
            "steam://run/570//--arbitrary-flag",
            "steam://launch/730/evil",
            "steam://rungameid:8080/4027870",
            // Other game platform action restrictions
            "com.epicgames.launcher://store/evil",
            "com.epicgames.launcher://apps/game?action=uninstall",
            "com.epicgames.launcher://apps/game?action=launch&cmd=evil",
            "uplay://install/5059/0",
            "uplay://launch/notnumeric/0",
            "ms-xbox://evilaction/123",
            "ms-windows-store://evilaction/123",
            // Control characters and malformed quotes
            "\thttps://example.com",
            "https://example.com\t",
            "\"\"https://example.com\"\"",
            "\"https://example.com"
        };

        for (var i = 0; i < unsafeUrls.Length; i++)
        {
            var shortcutPath = Path.Combine(tempDir, $"unsafe-{i}.url");
            File.WriteAllText(shortcutPath, $"""
                [InternetShortcut]
                URL={unsafeUrls[i]}
                """);

            var readResult = InternetShortcutFile.ReadWithDetails(shortcutPath);

            TestAssert.Equal<string?>(null, readResult.Info.Url);
            TestAssert.Equal(UrlValidationStatus.InvalidOrUnsafe, readResult.UrlValidation.Status);
        }
    }

    public static void ValidateUrl_DistinguishesUnsupportedCustomSchemesAndSupportsConfiguredAllowlist()
    {
        var unlisted = InternetShortcutFile.ValidateUrl("discord://channels/123/456");
        TestAssert.Equal(UrlValidationStatus.UnsupportedScheme, unlisted.Status);
        TestAssert.Equal("discord", unlisted.Scheme);
        TestAssert.Equal("discord://channels/123/456", unlisted.ValidatedUrl);

        var configuredSchemes = InternetShortcutFile.ParseAllowedUrlSchemes("discord, spotify; file, ms-msdt, javascript");
        TestAssert.SequenceEqual(new[] { "discord", "spotify" }, configuredSchemes);

        var allowed = InternetShortcutFile.ValidateUrl("discord://channels/123/456", configuredSchemes);
        TestAssert.Equal(UrlValidationStatus.Valid, allowed.Status);
        TestAssert.Equal("discord://channels/123/456", allowed.ValidatedUrl);

        // Dangerous schemes remain blocked even if passed directly in additionalAllowedSchemes.
        var stillBlocked = InternetShortcutFile.ValidateUrl("file:///C:/Windows/System32/cmd.exe", new[] { "file" });
        TestAssert.Equal(UrlValidationStatus.InvalidOrUnsafe, stillBlocked.Status);

        var msdtStillBlocked = InternetShortcutFile.ValidateUrl("ms-msdt://id/PCWDiagnostic", new[] { "ms-msdt" });
        TestAssert.Equal(UrlValidationStatus.InvalidOrUnsafe, msdtStillBlocked.Status);
    }

    public static void Read_RejectsUncDeviceAdsReservedNamesAndUnresolvedEnvVarIconFiles()
    {
        var tempDir = TestPaths.CreateTempDirectory();
        const string uncEnvVar = "LIGHTLAUNCHPAD_TEST_UNC_ROOT";
        const string localEnvVar = "LIGHTLAUNCHPAD_TEST_LOCAL_ROOT";
        Environment.SetEnvironmentVariable(uncEnvVar, @"\\attacker.invalid\share");
        Environment.SetEnvironmentVariable(localEnvVar, @"C:\Games\Steam");

        try
        {
            var unsafeIcons = new[]
            {
                @"\\attacker.invalid\share\evil.ico",
                "//attacker.invalid/share/evil.ico",
                @"\\?\C:\Windows\System32\shell32.dll",
                @"\\.\C:\Windows\System32\shell32.dll",
                @"\??\C:\Windows\System32\shell32.dll",
                @"relative\icon.ico",
                @"\rooted\without\drive.ico",
                "/rooted/without/drive.ico",
                "C:drive-relative.ico",
                "c://attacker.invalid/share/evil.ico",
                "file:///C:/Icons/icon.ico",
                $"%{uncEnvVar}%\\evil.ico",
                // NTFS Alternate Data Streams (ADS)
                @"C:\a:b",
                @"C:\Icons\app.ico:Zone.Identifier",
                @"C:\Icons\app.ico:$DATA",
                @"C:\Icons:stream\app.ico",
                // Reserved Windows DOS device names
                @"C:\CON",
                @"C:\Icons\NUL.ico",
                @"C:\Icons\COM1.dll",
                @"C:\LPT1\app.ico",
                @"C:\Icons\AUX .ico",
                // Path traversal & malformed segments
                @"C:\Icons\..\Windows\explorer.exe",
                @"C:\Icons\.\app.ico",
                @"C:\Icons\app.ico.",
                @"C:\Icons \app.ico",
                @"C:\Icons\bad*name.ico",
                // Unresolved environment variable placeholders
                @"C:\Games\%LIGHTLAUNCHPAD_UNDEFINED_VAR_XYZ%\icon.ico",
                @"%LIGHTLAUNCHPAD_UNDEFINED_VAR_XYZ%\icon.ico"
            };

            for (var i = 0; i < unsafeIcons.Length; i++)
            {
                var shortcutPath = Path.Combine(tempDir, $"unsafe-icon-{i}.url");
                File.WriteAllText(shortcutPath, $"""
                    [InternetShortcut]
                    URL=https://example.com
                    IconFile={unsafeIcons[i]}
                    """);

                var info = InternetShortcutFile.Read(shortcutPath);

                TestAssert.Equal("https://example.com/", info.Url);
                TestAssert.Equal<string?>(null, info.IconFile);
            }

            var expandedLocalShortcut = Path.Combine(tempDir, "expanded-local-icon.url");
            File.WriteAllText(expandedLocalShortcut, $"""
                [InternetShortcut]
                URL="  steam://rungameid/123  "
                IconFile="  %{localEnvVar}%\steam-game.ico  "
                """);

            var localInfo = InternetShortcutFile.Read(expandedLocalShortcut);

            TestAssert.Equal("steam://rungameid/123", localInfo.Url);
            TestAssert.Equal(@"C:\Games\Steam\steam-game.ico", localInfo.IconFile);
        }
        finally
        {
            Environment.SetEnvironmentVariable(uncEnvVar, null);
            Environment.SetEnvironmentVariable(localEnvVar, null);
        }
    }

    public static void TryValidateLocalPath_RejectsMappedNetworkDrivesAndPreValidatesSourcePath()
    {
        TestAssert.True(InternetShortcutFile.TryValidateLocalPath(
            @"C:\Icons\game.ico",
            out var fixedPath,
            _ => DriveType.Fixed));
        TestAssert.Equal(@"C:\Icons\game.ico", fixedPath);

        TestAssert.False(InternetShortcutFile.TryValidateLocalPath(
            @"Z:\Shared\evil.ico",
            out _,
            _ => DriveType.Network));

        TestAssert.False(InternetShortcutFile.TryValidateLocalPath(
            @"Z:\Shared\evil.ico",
            out _,
            _ => DriveType.Unknown));

        // Pre-read sourcePath validation blocks UNC, device prefixes, and ADS before File.ReadLines.
        var uncRead = InternetShortcutFile.ReadWithDetails(@"\\attacker.invalid\share\evil.url");
        TestAssert.Equal<string?>(null, uncRead.Info.Url);
        TestAssert.Equal(UrlValidationStatus.InvalidOrUnsafe, uncRead.UrlValidation.Status);

        var adsRead = InternetShortcutFile.ReadWithDetails(@"C:\Launchpad\game.url:stream");
        TestAssert.Equal<string?>(null, adsRead.Info.Url);
        TestAssert.Equal(UrlValidationStatus.InvalidOrUnsafe, adsRead.UrlValidation.Status);
    }
}
