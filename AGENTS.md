# LightLaunchpad — Agent & Automation Guidelines

## Platform & CI Gate
- This is a **Windows-only** desktop launcher (`net8.0-windows` WPF + Win32/Direct2D NativeUi).
- Linux `-p:EnableWindowsTargeting=true` compilation is **never** sufficient verification for path, URI/protocol, Shell, DPAPI, or WPF behavior.
- Every PR must pass `.github/workflows/ci.yml` (`windows-latest` running `LightLaunchpad.Core.Tests` and `LightLaunchpad.App.Tests`).

## Required Verification Commands (Windows)
```powershell
dotnet restore LightLaunchpad.sln
dotnet run --no-restore --configuration Release --project tests\LightLaunchpad.Core.Tests\LightLaunchpad.Core.Tests.csproj
dotnet run --no-restore --configuration Release --project tests\LightLaunchpad.App.Tests\LightLaunchpad.App.Tests.csproj
```

## Disjoint Loop Domains (Do Not Collide Across Parallel PRs)
- **Shortcut / URI / Settings Core**: `src/LightLaunchpad.Core/`, `tests/LightLaunchpad.Core.Tests/`
- **WPF App Services**: `src/LightLaunchpad.App/Services/`, `tests/LightLaunchpad.App.Tests/`
- **NativeUi (Win32/Direct2D)**: `src/LightLaunchpad.NativeUi/`, `tests/LightLaunchpad.NativeUi.Tests/`
- Do not open parallel PRs that both edit `InternetShortcutFile.cs` or `LauncherService.cs`.

## Product & Security Contracts
- Game launcher `.url` protocols (`http`, `https`, `steam`, `com.epicgames.launcher`, `uplay`, `ms-xbox`, `ms-windows-store`) must remain supported with per-scheme action/argument validation; unknown non-dangerous custom protocols require explicit user confirmation or `AppSettings.AllowedUrlSchemes`.
- Always validate local paths against UNC/device prefixes, NTFS ADS (`:`), trailing dots/spaces, reserved Windows device names, mapped network drives, and reparse point targets before reading or probing files.
