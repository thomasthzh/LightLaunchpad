param(
    [string]$OutputDirectory = "release\native-ui",
    [string]$ProductVersion = "2.0.0",
    [string]$BuildCommit = "",
    [ValidateSet('Development', 'Stable')]
    [string]$BuildChannel = "Development"
)
# Unified V2 build entrypoint forwarding all identity/channel parameters cleanly.
& (Join-Path $PSScriptRoot 'build-v2.ps1') `
    -OutputDirectory $OutputDirectory `
    -ProductVersion $ProductVersion `
    -BuildCommit $BuildCommit `
    -BuildChannel $BuildChannel
