using System.Diagnostics.CodeAnalysis;

namespace LightLaunchpad.Core.Shortcuts;

public sealed record InternetShortcutInfo(
    string? Url,
    string? IconFile,
    int IconIndex);

public static class InternetShortcutFile
{
    private static readonly HashSet<string> AllowedUrlSchemes = new(StringComparer.OrdinalIgnoreCase)
    {
        "http",
        "https",
        "steam"
    };

    public static InternetShortcutInfo Read(string path)
    {
        string? url = null;
        string? iconFile = null;
        var iconIndex = 0;

        try
        {
            foreach (var line in File.ReadLines(path))
            {
                var separator = line.IndexOf('=');
                if (separator <= 0)
                {
                    continue;
                }

                var key = line[..separator].Trim();
                var value = CleanValue(line[(separator + 1)..]);

                if (key.Equals("URL", StringComparison.OrdinalIgnoreCase))
                {
                    url = TryValidateUrl(value, out var validatedUrl)
                        ? validatedUrl
                        : null;
                    continue;
                }

                if (key.Equals("IconFile", StringComparison.OrdinalIgnoreCase))
                {
                    var expanded = string.IsNullOrWhiteSpace(value)
                        ? null
                        : Environment.ExpandEnvironmentVariables(value);
                    iconFile = TryValidateLocalPath(expanded, out var validatedIconFile)
                        ? validatedIconFile
                        : null;
                    continue;
                }

                if (key.Equals("IconIndex", StringComparison.OrdinalIgnoreCase)
                    && int.TryParse(value, out var parsedIndex))
                {
                    iconIndex = parsedIndex;
                }
            }
        }
        catch
        {
            // Ignore unreadable internet shortcuts and let callers fall back.
        }

        return new InternetShortcutInfo(url, iconFile, iconIndex);
    }

    public static bool TryValidateUrl(string? value, [NotNullWhen(true)] out string? validatedUrl)
    {
        validatedUrl = null;
        if (string.IsNullOrWhiteSpace(value))
        {
            return false;
        }

        var cleaned = CleanValue(value);
        if (string.IsNullOrWhiteSpace(cleaned) || ContainsControlCharacters(cleaned))
        {
            return false;
        }

        if (HasNetworkOrDevicePrefix(cleaned))
        {
            return false;
        }

        if (!Uri.TryCreate(cleaned, UriKind.Absolute, out var uri))
        {
            return false;
        }

        if (uri.IsFile || uri.IsUnc || string.IsNullOrWhiteSpace(uri.Host))
        {
            return false;
        }

        if (!AllowedUrlSchemes.Contains(uri.Scheme))
        {
            return false;
        }

        validatedUrl = cleaned;
        return true;
    }

    public static bool TryValidateLocalPath(string? value, [NotNullWhen(true)] out string? validatedPath)
    {
        validatedPath = null;
        if (string.IsNullOrWhiteSpace(value))
        {
            return false;
        }

        var cleaned = CleanValue(value);
        if (string.IsNullOrWhiteSpace(cleaned) || ContainsControlCharacters(cleaned))
        {
            return false;
        }

        if (HasNetworkOrDevicePrefix(cleaned))
        {
            return false;
        }

        if (!IsLocalDriveRootedPath(cleaned))
        {
            return false;
        }

        validatedPath = cleaned;
        return true;
    }

    private static bool HasNetworkOrDevicePrefix(string value)
    {
        return value.StartsWith(@"\\", StringComparison.Ordinal)
            || value.StartsWith("//", StringComparison.Ordinal)
            || value.StartsWith(@"\??\", StringComparison.Ordinal)
            || value.StartsWith("/??/", StringComparison.Ordinal);
    }

    private static bool IsLocalDriveRootedPath(string value)
    {
        if (value.Length < 3)
        {
            return false;
        }

        if (!char.IsAsciiLetter(value[0]) || value[1] != ':')
        {
            return false;
        }

        if (value[2] != '\\' && value[2] != '/')
        {
            return false;
        }

        // Reject URI-like strings such as "c://server/share".
        if (value.Length >= 4 && value[2] == '/' && value[3] == '/')
        {
            return false;
        }

        return true;
    }

    private static bool ContainsControlCharacters(string value)
    {
        foreach (var ch in value)
        {
            if (char.IsControl(ch))
            {
                return true;
            }
        }

        return false;
    }

    private static string CleanValue(string value)
    {
        return value.Trim().Trim('"');
    }
}
