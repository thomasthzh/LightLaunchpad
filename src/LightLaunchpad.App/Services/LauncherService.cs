using System.Diagnostics;
using System.IO;
using System.Windows;
using LightLaunchpad.Core.Shortcuts;

namespace LightLaunchpad.App.Services;

public sealed class UnsupportedUrlSchemeException : InvalidOperationException
{
    public UnsupportedUrlSchemeException(string scheme, string canonicalUrl, string message)
        : base(message)
    {
        Scheme = scheme;
        CanonicalUrl = canonicalUrl;
    }

    public string Scheme { get; }

    public string CanonicalUrl { get; }
}

public sealed class LauncherService
{
    private IReadOnlyCollection<string>? _additionalAllowedUrlSchemes;

    public LauncherService(IReadOnlyCollection<string>? additionalAllowedUrlSchemes = null)
    {
        _additionalAllowedUrlSchemes = additionalAllowedUrlSchemes;
    }

    public void UpdateAllowedUrlSchemes(IReadOnlyCollection<string>? additionalAllowedUrlSchemes)
    {
        _additionalAllowedUrlSchemes = additionalAllowedUrlSchemes;
    }

    public void Launch(LaunchItem item)
    {
        try
        {
            switch (item.Kind)
            {
                case LaunchItemKind.Executable:
                    LaunchExecutable(item);
                    break;
                case LaunchItemKind.Shortcut:
                    LaunchShortcut(item);
                    break;
                case LaunchItemKind.Url:
                    LaunchUrl(item);
                    break;
            }
        }
        catch (Exception ex)
        {
            System.Windows.MessageBox.Show(
                $"Could not launch {item.DisplayName}.\n\n{ex.Message}",
                "LightLaunchpad",
                MessageBoxButton.OK,
                MessageBoxImage.Warning);
        }
    }

    private static void LaunchExecutable(LaunchItem item)
    {
        var dir = Path.GetDirectoryName(item.SourcePath);
        Process.Start(new ProcessStartInfo
        {
            FileName = item.SourcePath,
            WorkingDirectory = dir ?? string.Empty,
            UseShellExecute = true
        });
    }

    private static void LaunchShortcut(LaunchItem item)
    {
        var target = item.TargetPath;

        if (!string.IsNullOrWhiteSpace(target) && File.Exists(target))
        {
            var dir = Path.GetDirectoryName(target);
            Process.Start(new ProcessStartInfo
            {
                FileName = target,
                WorkingDirectory = dir ?? string.Empty,
                UseShellExecute = true
            });
            return;
        }

        if (!string.IsNullOrWhiteSpace(target))
        {
            Process.Start(new ProcessStartInfo
            {
                FileName = target,
                UseShellExecute = true
            });
            return;
        }

        Process.Start(new ProcessStartInfo
        {
            FileName = item.SourcePath,
            UseShellExecute = true
        });
    }

    public static string ResolveLaunchUrl(
        LaunchItem item,
        IReadOnlyCollection<string>? additionalAllowedSchemes = null)
    {
        if (!string.IsNullOrWhiteSpace(item.TargetPath))
        {
            var targetResult = InternetShortcutFile.ValidateUrl(item.TargetPath, additionalAllowedSchemes);
            return ThrowOrReturnValidatedUrl(targetResult);
        }

        if (!string.IsNullOrWhiteSpace(item.SourcePath))
        {
            if (!InternetShortcutFile.TryValidateSourcePath(item.SourcePath, out var validatedSourcePath)
                || !InternetShortcutFile.IsSafeLocalFileOrDirectory(validatedSourcePath))
            {
                throw new InvalidOperationException(
                    "Invalid shortcut: the .url shortcut path is not a safe local file path.");
            }

            if (File.Exists(validatedSourcePath))
            {
                var readResult = InternetShortcutFile.ReadWithDetails(validatedSourcePath, additionalAllowedSchemes);
                return ThrowOrReturnValidatedUrl(readResult.UrlValidation);
            }
        }

        throw new InvalidOperationException(
            "Invalid shortcut: the .url shortcut is missing or does not contain a URL.");
    }

    private static string ThrowOrReturnValidatedUrl(UrlValidationResult result)
    {
        if (result.IsValid)
        {
            return result.ValidatedUrl!;
        }

        if (result.Status == UrlValidationStatus.UnsupportedScheme
            && !string.IsNullOrWhiteSpace(result.Scheme)
            && !string.IsNullOrWhiteSpace(result.ValidatedUrl))
        {
            throw new UnsupportedUrlSchemeException(
                result.Scheme,
                result.ValidatedUrl,
                $"Unsupported protocol '{result.Scheme}:'. Add '{result.Scheme}' to AllowedUrlSchemes in settings.json or confirm launching it explicitly.");
        }

        if (result.Status == UrlValidationStatus.Missing)
        {
            throw new InvalidOperationException(
                "Invalid shortcut: the .url shortcut does not contain a URL.");
        }

        throw new InvalidOperationException(
            $"Invalid or unsafe URL shortcut blocked. {result.Reason ?? "The URL failed security validation."}");
    }

    private void LaunchUrl(LaunchItem item)
    {
        string url;
        try
        {
            url = ResolveLaunchUrl(item, _additionalAllowedUrlSchemes);
        }
        catch (UnsupportedUrlSchemeException ex)
        {
            var decision = System.Windows.MessageBox.Show(
                $"The shortcut \"{item.DisplayName}\" uses an unlisted protocol \"{ex.Scheme}:\".\n\n" +
                $"Target:\n{ex.CanonicalUrl}\n\n" +
                "Do you want to launch this protocol anyway?\n" +
                $"(To allow it without prompting, add \"{ex.Scheme}\" to AllowedUrlSchemes in settings.json.)",
                "LightLaunchpad - Confirm Protocol",
                MessageBoxButton.YesNo,
                MessageBoxImage.Warning,
                MessageBoxResult.No);

            if (decision != MessageBoxResult.Yes)
            {
                return;
            }

            url = ex.CanonicalUrl;
        }

        Process.Start(new ProcessStartInfo
        {
            FileName = url,
            UseShellExecute = true
        });
    }
}
