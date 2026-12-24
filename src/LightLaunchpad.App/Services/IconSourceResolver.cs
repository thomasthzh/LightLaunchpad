using System.IO;
using LightLaunchpad.Core.Shortcuts;

namespace LightLaunchpad.App.Services;

public static class IconSourceResolver
{
    public static IReadOnlyList<string> ResolveIconSources(
        string sourcePath,
        string? targetPath,
        LaunchItemKind kind)
    {
        var sources = new List<string>();

        if (!InternetShortcutFile.TryValidateSourcePath(sourcePath, out var validatedSourcePath)
            || !InternetShortcutFile.IsSafeLocalFileOrDirectory(validatedSourcePath))
        {
            return sources;
        }

        if (kind == LaunchItemKind.Url)
        {
            var info = InternetShortcutFile.Read(validatedSourcePath);
            AddIfUsablePath(sources, info.IconFile);
            AddIfUsablePath(sources, validatedSourcePath, requireExists: false);
            return sources;
        }

        if (kind == LaunchItemKind.Shortcut)
        {
            AddIfUsablePath(sources, targetPath);
            AddIfUsablePath(sources, validatedSourcePath, requireExists: false);
            return sources;
        }

        AddIfUsablePath(sources, validatedSourcePath, requireExists: false);
        return sources;
    }

    private static void AddIfUsablePath(ICollection<string> sources, string? path, bool requireExists = true)
    {
        if (!InternetShortcutFile.TryValidateLocalPath(path, out var cleaned))
        {
            return;
        }

        if (!InternetShortcutFile.IsSafeLocalFileOrDirectory(cleaned))
        {
            return;
        }

        if (requireExists && !File.Exists(cleaned) && !Directory.Exists(cleaned))
        {
            return;
        }

        if (!sources.Contains(cleaned, StringComparer.OrdinalIgnoreCase))
        {
            sources.Add(cleaned);
        }
    }
}
