[CmdletBinding()]
param(
    [switch]$KeepFiles
)

$ErrorActionPreference = "Stop"
$installRoot = Join-Path $env:LOCALAPPDATA "Programs\CryoPlayer"
$progId = "CryoPlayer.Media"
$extensions = @(
    ".mp3", ".wav", ".flac", ".aac", ".m4a", ".wma", ".ogg",
    ".oga", ".opus", ".ape", ".ac3", ".aif", ".aiff", ".aifc", ".mp4",
    ".m4v", ".mkv", ".mov", ".mka"
)

$registryPaths = @(
    "HKCU:\Software\Classes\$progId",
    "HKCU:\Software\Classes\Applications\CryoPlayer.exe",
    "HKCU:\Software\CryoPlayer",
    "HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\CryoPlayer.exe",
    "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\CryoPlayer"
)
foreach ($path in $registryPaths) {
    if (Test-Path -LiteralPath $path) {
        Remove-Item -LiteralPath $path -Recurse -Force
    }
}

foreach ($extension in $extensions) {
    $openWith = "HKCU:\Software\Classes\$extension\OpenWithProgids"
    if (Test-Path -LiteralPath $openWith) {
        Remove-ItemProperty -LiteralPath $openWith -Name $progId -ErrorAction SilentlyContinue
    }
}
Remove-ItemProperty -LiteralPath "HKCU:\Software\RegisteredApplications" -Name "CryoPlayer" -ErrorAction SilentlyContinue

if (-not $KeepFiles) {
    $expected = [System.IO.Path]::GetFullPath(
        (Join-Path $env:LOCALAPPDATA "Programs\CryoPlayer")
    ).TrimEnd("\")
    $actual = [System.IO.Path]::GetFullPath($installRoot).TrimEnd("\")
    if ($actual -ieq $expected -and (Test-Path -LiteralPath $actual)) {
        Remove-Item -LiteralPath $actual -Recurse -Force -ErrorAction SilentlyContinue
    }
}

Write-Host "CryoPlayer associations were removed. Windows may retain a default-app confirmation until refreshed."
