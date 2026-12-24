using System.Diagnostics;
using System.IO;
using System.Windows;
using LightLaunchpad.Core.Shortcuts;

namespace LightLaunchpad.App.Services;

public sealed class LauncherService
{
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

    public static string ResolveLaunchUrl(LaunchItem item)
    {
        if (!string.IsNullOrWhiteSpace(item.TargetPath))
        {
            if (InternetShortcutFile.TryValidateUrl(item.TargetPath, out var validatedTarget))
            {
                return validatedTarget;
            }

            throw new InvalidOperationException(
                "Blocked unsafe or unsupported URL target. Only http, https, and steam URLs are allowed.");
        }

        if (!string.IsNullOrWhiteSpace(item.SourcePath) && File.Exists(item.SourcePath))
        {
            var info = InternetShortcutFile.Read(item.SourcePath);
            if (InternetShortcutFile.TryValidateUrl(info.Url, out var validatedFromFile))
            {
                return validatedFromFile;
            }
        }

        throw new InvalidOperationException(
            "Blocked unsafe or unsupported URL shortcut. Only http, https, and steam URLs are allowed.");
    }

    private static void LaunchUrl(LaunchItem item)
    {
        var url = ResolveLaunchUrl(item);

        Process.Start(new ProcessStartInfo
        {
            FileName = url,
            UseShellExecute = true
        });
    }
}
