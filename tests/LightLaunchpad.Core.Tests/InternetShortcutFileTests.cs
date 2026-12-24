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

    public static void Read_AllowsHttpHttpsAndSteamSchemesCaseInsensitivelyWithLocalDriveIcon()
    {
        var tempDir = TestPaths.CreateTempDirectory();
        var cases = new[]
        {
            ("http://example.com/app", @"C:\Icons\app.ico"),
            ("https://example.com/docs?q=1", "\"D:\\Games\\docs.ico\""),
            ("HTTPS://EXAMPLE.COM/UPPER", @"C:/Icons/upper.ico"),
            ("STEAM://rungameid/4027870", @"E:\Steam\game.ico")
        };

        for (var i = 0; i < cases.Length; i++)
        {
            var (url, rawIconPath) = cases[i];
            var shortcutPath = Path.Combine(tempDir, $"valid-{i}.url");
            File.WriteAllText(shortcutPath, $"""
                [InternetShortcut]
                URL={url}
                IconFile={rawIconPath}
                IconIndex=0
                """);

            var info = InternetShortcutFile.Read(shortcutPath);

            TestAssert.Equal(url, info.Url);
            TestAssert.Equal(rawIconPath.Trim('"'), info.IconFile);
        }
    }

    public static void Read_RejectsUnsafeUrlsAndDisallowedSchemes()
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
            "http://"
        };

        for (var i = 0; i < unsafeUrls.Length; i++)
        {
            var shortcutPath = Path.Combine(tempDir, $"unsafe-{i}.url");
            File.WriteAllText(shortcutPath, $"""
                [InternetShortcut]
                URL={unsafeUrls[i]}
                """);

            var info = InternetShortcutFile.Read(shortcutPath);

            TestAssert.Equal<string?>(null, info.Url);
        }
    }

    public static void Read_RejectsUncDeviceAndRelativeIconFilesIncludingExpandedEnvVars()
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
                $"%{uncEnvVar}%\\evil.ico"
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

                TestAssert.Equal("https://example.com", info.Url);
                TestAssert.Equal<string?>(null, info.IconFile);
            }

            var expandedLocalShortcut = Path.Combine(tempDir, "expanded-local-icon.url");
            File.WriteAllText(expandedLocalShortcut, $"""
                [InternetShortcut]
                URL=steam://rungameid/123
                IconFile="%{localEnvVar}%\steam-game.ico"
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
}
