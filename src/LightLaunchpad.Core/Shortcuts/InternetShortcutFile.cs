using System.Diagnostics.CodeAnalysis;

namespace LightLaunchpad.Core.Shortcuts;

public enum UrlValidationStatus
{
    Valid,
    Missing,
    UnsupportedScheme,
    InvalidOrUnsafe
}

public sealed record UrlValidationResult(
    UrlValidationStatus Status,
    string? ValidatedUrl,
    string? Scheme,
    string? Reason)
{
    public bool IsValid => Status == UrlValidationStatus.Valid && ValidatedUrl is not null;
}

public sealed record InternetShortcutInfo(
    string? Url,
    string? IconFile,
    int IconIndex);

public sealed record InternetShortcutReadResult(
    InternetShortcutInfo Info,
    UrlValidationResult UrlValidation);

public static class InternetShortcutFile
{
    // Built-in safe schemes: web protocols and supported Windows game/store launchers.
    // Non-web launcher protocols enforce strict host/action and parameter validation below.
    private static readonly HashSet<string> BuiltInAllowedUrlSchemes = new(StringComparer.OrdinalIgnoreCase)
    {
        "http",
        "https",
        "steam",
        "com.epicgames.launcher",
        "uplay",
        "ms-xbox",
        "ms-windows-store"
    };

    // Schemes that are unconditionally blocked even if added to custom configuration,
    // and never eligible for interactive confirmation.
    private static readonly HashSet<string> BlockedDangerousSchemes = new(StringComparer.OrdinalIgnoreCase)
    {
        "file",
        "javascript",
        "vbscript",
        "data",
        "blob",
        "about",
        "ms-msdt",
        "search-ms",
        "shell",
        "ms-cxh",
        "ms-appinstaller",
        "ms-officecmd",
        "ms-word",
        "ms-excel",
        "ms-powerpoint",
        "ms-visio",
        "ms-access",
        "ms-project",
        "ms-publisher",
        "mhtml",
        "mk",
        "res",
        "its",
        "hcp",
        "cmd",
        "powershell",
        "wscript",
        "cscript",
        "mshta"
    };

    private static readonly HashSet<string> AllowedSteamOpenTargets = new(StringComparer.OrdinalIgnoreCase)
    {
        "games",
        "main",
        "bigpicture"
    };

    private static readonly HashSet<string> AllowedXboxHosts = new(StringComparer.OrdinalIgnoreCase)
    {
        "game",
        "home",
        "library",
        "store",
        "gamepass"
    };

    private static readonly HashSet<string> AllowedMicrosoftStoreHosts = new(StringComparer.OrdinalIgnoreCase)
    {
        "pdp",
        "home",
        "navigateto",
        "browse",
        "search",
        "downloadsandupdates",
        "review"
    };

    private static readonly HashSet<string> ReservedWindowsDeviceNames = new(StringComparer.OrdinalIgnoreCase)
    {
        "CON", "PRN", "AUX", "NUL",
        "COM1", "COM2", "COM3", "COM4", "COM5", "COM6", "COM7", "COM8", "COM9",
        "COM¹", "COM²", "COM³",
        "LPT1", "LPT2", "LPT3", "LPT4", "LPT5", "LPT6", "LPT7", "LPT8", "LPT9",
        "LPT¹", "LPT²", "LPT³"
    };

    private static readonly char[] InvalidWindowsPathSegmentChars = ['*', '?', '<', '>', '|', '"', '\0'];

    public static InternetShortcutInfo Read(
        string path,
        IReadOnlyCollection<string>? additionalAllowedSchemes = null)
    {
        return ReadWithDetails(path, additionalAllowedSchemes).Info;
    }

    public static InternetShortcutReadResult ReadWithDetails(
        string path,
        IReadOnlyCollection<string>? additionalAllowedSchemes = null)
    {
        string? url = null;
        string? iconFile = null;
        var iconIndex = 0;
        var urlValidation = new UrlValidationResult(
            UrlValidationStatus.Missing,
            ValidatedUrl: null,
            Scheme: null,
            Reason: "The internet shortcut does not contain a URL entry.");

        if (!TryValidateSourcePath(path, out var validatedSourcePath)
            || !IsSafeLocalFileOrDirectory(validatedSourcePath))
        {
            return new InternetShortcutReadResult(
                new InternetShortcutInfo(null, null, 0),
                new UrlValidationResult(
                    UrlValidationStatus.InvalidOrUnsafe,
                    ValidatedUrl: null,
                    Scheme: null,
                    Reason: "The internet shortcut file path is not a valid local file path."));
        }

        try
        {
            foreach (var line in File.ReadLines(validatedSourcePath))
            {
                var separator = line.IndexOf('=');
                if (separator <= 0)
                {
                    continue;
                }

                var key = line[..separator].Trim();
                var rawValue = line[(separator + 1)..];

                if (key.Equals("URL", StringComparison.OrdinalIgnoreCase))
                {
                    urlValidation = ValidateUrl(rawValue, additionalAllowedSchemes);
                    url = urlValidation.IsValid ? urlValidation.ValidatedUrl : null;
                    continue;
                }

                if (key.Equals("IconFile", StringComparison.OrdinalIgnoreCase))
                {
                    iconFile = TryResolveIconFilePath(rawValue, out var validatedIconFile)
                        ? validatedIconFile
                        : null;
                    continue;
                }

                if (key.Equals("IconIndex", StringComparison.OrdinalIgnoreCase)
                    && TryCleanValue(rawValue, out var cleanedIndex)
                    && int.TryParse(cleanedIndex, out var parsedIndex))
                {
                    iconIndex = parsedIndex;
                }
            }
        }
        catch
        {
            // Ignore unreadable internet shortcuts and let callers fall back.
        }

        return new InternetShortcutReadResult(
            new InternetShortcutInfo(url, iconFile, iconIndex),
            urlValidation);
    }

    public static bool TryValidateUrl(
        string? value,
        [NotNullWhen(true)] out string? validatedUrl,
        IReadOnlyCollection<string>? additionalAllowedSchemes = null)
    {
        var result = ValidateUrl(value, additionalAllowedSchemes);
        if (result.IsValid)
        {
            validatedUrl = result.ValidatedUrl!;
            return true;
        }

        validatedUrl = null;
        return false;
    }

    public static UrlValidationResult ValidateUrl(
        string? value,
        IReadOnlyCollection<string>? additionalAllowedSchemes = null)
    {
        if (string.IsNullOrWhiteSpace(value))
        {
            return new UrlValidationResult(
                UrlValidationStatus.Missing,
                ValidatedUrl: null,
                Scheme: null,
                Reason: "URL is empty.");
        }

        if (!TryCleanValue(value, out var cleaned))
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: null,
                Reason: "URL contains control characters or malformed quotes.");
        }

        if (HasNetworkOrDevicePrefix(cleaned))
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: null,
                Reason: "UNC and device paths are not allowed as URL targets.");
        }

        if (!Uri.TryCreate(cleaned, UriKind.Absolute, out var uri))
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: null,
                Reason: "URL is not a valid absolute URI.");
        }

        if (uri.IsFile || uri.IsUnc)
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: uri.Scheme,
                Reason: "Local file and UNC URIs are not allowed.");
        }

        if (BlockedDangerousSchemes.Contains(uri.Scheme))
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: uri.Scheme,
                Reason: $"URI scheme '{uri.Scheme}' is explicitly blocked for security.");
        }

        if (string.IsNullOrWhiteSpace(uri.Host))
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: uri.Scheme,
                Reason: "URL must specify a non-empty host.");
        }

        if (!string.IsNullOrEmpty(uri.UserInfo))
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: uri.Scheme,
                Reason: "URLs containing userinfo (user@host) are not allowed.");
        }

        var canonicalUrl = uri.AbsoluteUri;
        if (ContainsControlCharacters(canonicalUrl))
        {
            return new UrlValidationResult(
                UrlValidationStatus.InvalidOrUnsafe,
                ValidatedUrl: null,
                Scheme: uri.Scheme,
                Reason: "Canonical URL contains control characters.");
        }

        if (BuiltInAllowedUrlSchemes.Contains(uri.Scheme))
        {
            if (!ValidateBuiltInSchemeRules(uri, out var ruleError))
            {
                return new UrlValidationResult(
                    UrlValidationStatus.InvalidOrUnsafe,
                    ValidatedUrl: null,
                    Scheme: uri.Scheme,
                    Reason: ruleError);
            }

            return new UrlValidationResult(
                UrlValidationStatus.Valid,
                ValidatedUrl: canonicalUrl,
                Scheme: uri.Scheme,
                Reason: null);
        }

        if (IsSchemeInAdditionalAllowlist(uri.Scheme, additionalAllowedSchemes))
        {
            return new UrlValidationResult(
                UrlValidationStatus.Valid,
                ValidatedUrl: canonicalUrl,
                Scheme: uri.Scheme,
                Reason: null);
        }

        return new UrlValidationResult(
            UrlValidationStatus.UnsupportedScheme,
            ValidatedUrl: canonicalUrl,
            Scheme: uri.Scheme,
            Reason: $"Protocol '{uri.Scheme}' is not in the allowed URL protocol list.");
    }

    public static IReadOnlyList<string> ParseAllowedUrlSchemes(string? rawSchemes)
    {
        if (string.IsNullOrWhiteSpace(rawSchemes))
        {
            return Array.Empty<string>();
        }

        var result = new List<string>();
        var seen = new HashSet<string>(StringComparer.OrdinalIgnoreCase);

        foreach (var part in rawSchemes.Split([',', ';', ' ', '\t', '\r', '\n'], StringSplitOptions.RemoveEmptyEntries))
        {
            var normalized = part.Trim().TrimEnd(':').ToLowerInvariant();
            if (!IsValidUriSchemeName(normalized)
                || BlockedDangerousSchemes.Contains(normalized)
                || BuiltInAllowedUrlSchemes.Contains(normalized))
            {
                continue;
            }

            if (seen.Add(normalized))
            {
                result.Add(normalized);
            }
        }

        return result;
    }

    public static string NormalizeAllowedUrlSchemesSetting(string? rawSchemes)
    {
        var parsed = ParseAllowedUrlSchemes(rawSchemes);
        return parsed.Count == 0 ? string.Empty : string.Join(",", parsed);
    }

    public static bool TryValidateLocalPath(
        string? value,
        [NotNullWhen(true)] out string? validatedPath,
        Func<string, DriveType>? driveTypeResolver = null)
    {
        validatedPath = null;
        if (!TryCleanValue(value, out var cleaned))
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

        // Reject NTFS Alternate Data Streams (ADS) and any colon after the drive separator.
        if (cleaned.IndexOf(':', 2) >= 0)
        {
            return false;
        }

        if (!TryNormalizeAndValidateRelativeSegments(cleaned[3..], out var normalizedRemainder))
        {
            return false;
        }

        var driveRoot = $"{cleaned[0]}:\\";
        if (!IsLocalFilesystemDrive(driveRoot, driveTypeResolver))
        {
            return false;
        }

        validatedPath = normalizedRemainder.Length == 0
            ? driveRoot
            : driveRoot + normalizedRemainder;
        return true;
    }

    /// <summary>
    /// Validates a shortcut source file path before reading or probing it.
    /// On Windows, enforces the exact same local-drive, anti-ADS, anti-device-name,
    /// and local drive-type constraints as <see cref="TryValidateLocalPath"/>.
    /// On non-Windows hosts (for cross-platform unit tests), rejects UNC/device prefixes,
    /// ADS colons, traversal segments, reserved device names, and relative paths while
    /// permitting POSIX rooted paths.
    /// </summary>
    public static bool TryValidateSourcePath(
        string? value,
        [NotNullWhen(true)] out string? validatedPath,
        Func<string, DriveType>? driveTypeResolver = null)
    {
        if (TryValidateLocalPath(value, out validatedPath, driveTypeResolver))
        {
            return true;
        }

        validatedPath = null;
        if (OperatingSystem.IsWindows())
        {
            return false;
        }

        if (!TryCleanValue(value, out var cleaned)
            || HasNetworkOrDevicePrefix(cleaned)
            || !cleaned.StartsWith('/')
            || cleaned.Contains(':')
            || cleaned.Contains('\\'))
        {
            return false;
        }

        if (!TryNormalizeAndValidateRelativeSegments(cleaned[1..], out var normalizedRemainder, separator: '/'))
        {
            return false;
        }

        validatedPath = "/" + normalizedRemainder;
        return true;
    }

    /// <summary>
    /// Verifies that an existing file or directory is not a reparse point / symlink
    /// redirecting to a non-local, network, or invalid path.
    /// Trust boundary: drive-type verification blocks mapped network drives before I/O,
    /// and this check blocks file-level reparse points whose resolved targets escape
    /// local drive validation.
    /// </summary>
    public static bool IsSafeLocalFileOrDirectory(
        string validatedPath,
        Func<string, DriveType>? driveTypeResolver = null)
    {
        try
        {
            if (!File.Exists(validatedPath) && !Directory.Exists(validatedPath))
            {
                return true;
            }

            var attributes = File.GetAttributes(validatedPath);
            if ((attributes & FileAttributes.ReparsePoint) == 0)
            {
                return true;
            }

            var isDirectory = (attributes & FileAttributes.Directory) != 0;
            FileSystemInfo? target = isDirectory
                ? Directory.ResolveLinkTarget(validatedPath, returnFinalTarget: true)
                : File.ResolveLinkTarget(validatedPath, returnFinalTarget: true);

            if (target is null)
            {
                return false;
            }

            return TryValidateSourcePath(target.FullName, out _, driveTypeResolver);
        }
        catch
        {
            return false;
        }
    }

    private static bool TryResolveIconFilePath(
        string rawValue,
        [NotNullWhen(true)] out string? validatedIconFile)
    {
        validatedIconFile = null;
        if (!TryCleanValue(rawValue, out var cleaned))
        {
            return false;
        }

        var expanded = Environment.ExpandEnvironmentVariables(cleaned);
        if (ContainsUnresolvedEnvironmentVariable(expanded))
        {
            return false;
        }

        return TryValidateLocalPath(expanded, out validatedIconFile);
    }

    private static bool ValidateBuiltInSchemeRules(Uri uri, out string? error)
    {
        error = null;

        if (uri.Scheme.Equals("http", StringComparison.OrdinalIgnoreCase)
            || uri.Scheme.Equals("https", StringComparison.OrdinalIgnoreCase))
        {
            return true;
        }

        if (uri.Scheme.Equals("steam", StringComparison.OrdinalIgnoreCase))
        {
            return ValidateSteamUri(uri, out error);
        }

        if (uri.Scheme.Equals("com.epicgames.launcher", StringComparison.OrdinalIgnoreCase))
        {
            return ValidateEpicGamesUri(uri, out error);
        }

        if (uri.Scheme.Equals("uplay", StringComparison.OrdinalIgnoreCase))
        {
            return ValidateUplayUri(uri, out error);
        }

        if (uri.Scheme.Equals("ms-xbox", StringComparison.OrdinalIgnoreCase))
        {
            if (!uri.IsDefaultPort || !AllowedXboxHosts.Contains(uri.Host))
            {
                error = $"Unsupported ms-xbox action '{uri.Host}'.";
                return false;
            }

            return true;
        }

        if (uri.Scheme.Equals("ms-windows-store", StringComparison.OrdinalIgnoreCase))
        {
            if (!uri.IsDefaultPort || !AllowedMicrosoftStoreHosts.Contains(uri.Host))
            {
                error = $"Unsupported ms-windows-store action '{uri.Host}'.";
                return false;
            }

            return true;
        }

        return true;
    }

    private static bool ValidateSteamUri(Uri uri, out string? error)
    {
        error = null;

        if (!uri.IsDefaultPort)
        {
            error = "Steam URLs must not specify an explicit port.";
            return false;
        }

        if (!string.IsNullOrEmpty(uri.Query) || !string.IsNullOrEmpty(uri.Fragment))
        {
            error = "Steam URLs must not include query strings or fragments.";
            return false;
        }

        var path = uri.AbsolutePath;
        if (path.Contains("//", StringComparison.Ordinal))
        {
            error = "Steam URLs must not pass raw launch arguments via '//'.";
            return false;
        }

        var trimmedPath = path.Trim('/');
        var segments = trimmedPath.Length == 0
            ? Array.Empty<string>()
            : trimmedPath.Split('/');

        if (uri.Host.Equals("rungameid", StringComparison.OrdinalIgnoreCase)
            || uri.Host.Equals("run", StringComparison.OrdinalIgnoreCase))
        {
            if (segments.Length == 1 && IsValidSteamAppId(segments[0]))
            {
                return true;
            }

            error = $"Steam '{uri.Host}' URL must specify a single numeric AppID with no extra arguments.";
            return false;
        }

        if (uri.Host.Equals("launch", StringComparison.OrdinalIgnoreCase))
        {
            if (segments.Length == 1 && IsValidSteamAppId(segments[0]))
            {
                return true;
            }

            if (segments.Length == 2
                && IsValidSteamAppId(segments[0])
                && segments[1].Equals("dialog", StringComparison.OrdinalIgnoreCase))
            {
                return true;
            }

            error = "Steam 'launch' URL must specify a numeric AppID and optional '/dialog'.";
            return false;
        }

        if (uri.Host.Equals("open", StringComparison.OrdinalIgnoreCase))
        {
            if (segments.Length == 1 && AllowedSteamOpenTargets.Contains(segments[0]))
            {
                return true;
            }

            error = "Steam 'open' URL target is not allowlisted.";
            return false;
        }

        error = $"Steam action '{uri.Host}' is not allowlisted.";
        return false;
    }

    private static bool ValidateEpicGamesUri(Uri uri, out string? error)
    {
        error = null;

        if (!uri.IsDefaultPort
            || !uri.Host.Equals("apps", StringComparison.OrdinalIgnoreCase)
            || !string.IsNullOrEmpty(uri.Fragment))
        {
            error = "Epic Games URL must target the 'apps' action without a port or fragment.";
            return false;
        }

        var trimmedPath = uri.AbsolutePath.Trim('/');
        if (trimmedPath.Length == 0 || trimmedPath.Contains('/'))
        {
            error = "Epic Games URL must specify a single app identifier.";
            return false;
        }

        if (trimmedPath.Contains("..", StringComparison.Ordinal) || !IsSafeIdentifierSegment(trimmedPath))
        {
            error = "Epic Games app identifier contains disallowed characters.";
            return false;
        }

        if (!string.IsNullOrEmpty(uri.Query))
        {
            var query = uri.Query.TrimStart('?');
            foreach (var pair in query.Split('&', StringSplitOptions.RemoveEmptyEntries))
            {
                var eq = pair.IndexOf('=');
                if (eq <= 0)
                {
                    error = "Epic Games URL contains malformed query parameters.";
                    return false;
                }

                var key = pair[..eq];
                var val = pair[(eq + 1)..];
                if (key.Equals("action", StringComparison.OrdinalIgnoreCase))
                {
                    if (!val.Equals("launch", StringComparison.OrdinalIgnoreCase))
                    {
                        error = $"Unsupported Epic Games action '{val}'.";
                        return false;
                    }
                }
                else if (key.Equals("silent", StringComparison.OrdinalIgnoreCase))
                {
                    if (!val.Equals("true", StringComparison.OrdinalIgnoreCase)
                        && !val.Equals("false", StringComparison.OrdinalIgnoreCase))
                    {
                        error = "Invalid Epic Games 'silent' parameter.";
                        return false;
                    }
                }
                else
                {
                    error = $"Unsupported Epic Games query parameter '{key}'.";
                    return false;
                }
            }
        }

        return true;
    }

    private static bool ValidateUplayUri(Uri uri, out string? error)
    {
        error = null;

        if (!uri.IsDefaultPort
            || !uri.Host.Equals("launch", StringComparison.OrdinalIgnoreCase)
            || !string.IsNullOrEmpty(uri.Query)
            || !string.IsNullOrEmpty(uri.Fragment))
        {
            error = "Uplay URL must use the 'launch' action with no port, query, or fragment.";
            return false;
        }

        var trimmedPath = uri.AbsolutePath.Trim('/');
        var segments = trimmedPath.Length == 0
            ? Array.Empty<string>()
            : trimmedPath.Split('/');

        if (segments.Length is < 1 or > 2)
        {
            error = "Uplay launch URL must specify a numeric game ID and optional launch ID.";
            return false;
        }

        foreach (var segment in segments)
        {
            if (!IsAsciiDigits(segment, maxLength: 20))
            {
                error = "Uplay launch URL segments must be numeric.";
                return false;
            }
        }

        return true;
    }

    private static bool IsValidSteamAppId(string value)
    {
        return IsAsciiDigits(value, maxLength: 20);
    }

    private static bool IsAsciiDigits(string value, int maxLength)
    {
        if (value.Length == 0 || value.Length > maxLength)
        {
            return false;
        }

        foreach (var ch in value)
        {
            if (!char.IsAsciiDigit(ch))
            {
                return false;
            }
        }

        return true;
    }

    private static bool IsSafeIdentifierSegment(string value)
    {
        foreach (var ch in value)
        {
            if (char.IsAsciiLetterOrDigit(ch) || ch is '.' or '_' or '-' or '%' or ':')
            {
                continue;
            }

            return false;
        }

        return true;
    }

    private static bool IsSchemeInAdditionalAllowlist(
        string scheme,
        IReadOnlyCollection<string>? additionalAllowedSchemes)
    {
        if (additionalAllowedSchemes is null || additionalAllowedSchemes.Count == 0)
        {
            return false;
        }

        foreach (var candidate in additionalAllowedSchemes)
        {
            if (string.IsNullOrWhiteSpace(candidate))
            {
                continue;
            }

            var normalized = candidate.Trim().TrimEnd(':');
            if (!IsValidUriSchemeName(normalized) || BlockedDangerousSchemes.Contains(normalized))
            {
                continue;
            }

            if (scheme.Equals(normalized, StringComparison.OrdinalIgnoreCase))
            {
                return true;
            }
        }

        return false;
    }

    private static bool IsValidUriSchemeName(string value)
    {
        if (value.Length == 0 || !char.IsAsciiLetter(value[0]))
        {
            return false;
        }

        for (var i = 1; i < value.Length; i++)
        {
            var ch = value[i];
            if (!char.IsAsciiLetterOrDigit(ch) && ch is not ('+' or '-' or '.'))
            {
                return false;
            }
        }

        return true;
    }

    private static bool IsLocalFilesystemDrive(
        string driveRoot,
        Func<string, DriveType>? driveTypeResolver)
    {
        if (driveTypeResolver is not null)
        {
            var resolvedType = driveTypeResolver(driveRoot);
            return IsAllowedLocalDriveType(resolvedType);
        }

        if (!OperatingSystem.IsWindows())
        {
            return true;
        }

        try
        {
            var driveType = new DriveInfo(driveRoot).DriveType;
            return IsAllowedLocalDriveType(driveType);
        }
        catch
        {
            return false;
        }
    }

    private static bool IsAllowedLocalDriveType(DriveType driveType)
    {
        return driveType is DriveType.Fixed or DriveType.Removable or DriveType.Ram or DriveType.CDRom;
    }

    private static bool TryNormalizeAndValidateRelativeSegments(
        string remainder,
        out string normalizedRemainder,
        char separator = '\\')
    {
        normalizedRemainder = string.Empty;
        if (remainder.Length == 0)
        {
            return true;
        }

        var rawSegments = remainder.Split(['\\', '/']);
        var cleanSegments = new List<string>(rawSegments.Length);

        for (var i = 0; i < rawSegments.Length; i++)
        {
            var segment = rawSegments[i];
            if (segment.Length == 0)
            {
                // Allow a single trailing separator (e.g. "C:\Dir\"), reject empty interior segments ("C:\a\\b").
                if (i == rawSegments.Length - 1)
                {
                    continue;
                }

                return false;
            }

            if (segment is "." or "..")
            {
                return false;
            }

            if (segment.IndexOfAny(InvalidWindowsPathSegmentChars) >= 0)
            {
                return false;
            }

            // Windows silently strips trailing spaces/dots on path segments, which can mask device names or extensions.
            if (segment[^1] is ' ' or '.')
            {
                return false;
            }

            if (IsReservedWindowsDeviceName(segment))
            {
                return false;
            }

            cleanSegments.Add(segment);
        }

        normalizedRemainder = string.Join(separator, cleanSegments);
        return true;
    }

    private static bool IsReservedWindowsDeviceName(string segment)
    {
        var trimmed = segment.TrimEnd(' ', '.');
        var dotIndex = trimmed.IndexOf('.');
        var baseName = (dotIndex >= 0 ? trimmed[..dotIndex] : trimmed).TrimEnd(' ');
        return ReservedWindowsDeviceNames.Contains(baseName);
    }

    private static bool ContainsUnresolvedEnvironmentVariable(string value)
    {
        var start = value.IndexOf('%');
        while (start >= 0 && start < value.Length - 1)
        {
            var end = value.IndexOf('%', start + 1);
            if (end < 0)
            {
                return false;
            }

            if (end > start + 1)
            {
                var token = value[(start + 1)..end];
                var looksLikeEnvVar = true;
                foreach (var ch in token)
                {
                    if (ch is '\\' or '/' or ':' or ' ' or '\t')
                    {
                        looksLikeEnvVar = false;
                        break;
                    }
                }

                if (looksLikeEnvVar)
                {
                    return true;
                }
            }

            start = value.IndexOf('%', end + 1);
        }

        return false;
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

    private static bool TryCleanValue(string? value, [NotNullWhen(true)] out string? cleaned)
    {
        cleaned = null;
        if (string.IsNullOrWhiteSpace(value))
        {
            return false;
        }

        // Reject control characters BEFORE any trimming so boundary control chars (\t, \r, \n, \0, etc.) are not masked.
        if (ContainsControlCharacters(value))
        {
            return false;
        }

        var trimmed = value.Trim(' ');
        if (trimmed.Length == 0)
        {
            return false;
        }

        if (trimmed.Length >= 2 && trimmed[0] == '"' && trimmed[^1] == '"')
        {
            trimmed = trimmed[1..^1].Trim(' ');
        }

        // Reject empty results or any unmatched/embedded quotes.
        if (trimmed.Length == 0 || trimmed.Contains('"'))
        {
            return false;
        }

        cleaned = trimmed;
        return true;
    }
}
