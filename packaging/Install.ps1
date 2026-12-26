[CmdletBinding()]
param(
    [switch]$SkipSettings
)

$ErrorActionPreference = "Stop"
$sourceRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$installRoot = Join-Path $env:LOCALAPPDATA "Programs\CryoPlayer"
$exePath = Join-Path $installRoot "CryoPlayer.exe"
$iconPath = Join-Path $installRoot "CryoPlayer-Mono.ico"
$progId = "CryoPlayer.Media"
$audioTypes = @(
    ".mp3", ".wav", ".flac", ".aac", ".m4a", ".wma",
    ".ogg", ".oga", ".opus", ".ape", ".ac3",
    ".aif", ".aiff", ".aifc"
)
$openWithTypes = @(".mp4", ".m4v", ".mkv", ".mov", ".mka")

$source = [System.IO.Path]::GetFullPath($sourceRoot).TrimEnd("\")
$destination = [System.IO.Path]::GetFullPath($installRoot).TrimEnd("\")
if ($source -ine $destination -and
    -not (Test-Path -LiteralPath (Join-Path $sourceRoot "CryoPlayer.exe"))) {
    throw "CryoPlayer.exe was not found next to Install.ps1. Build or unpack a complete release package first."
}

New-Item -ItemType Directory -Path $installRoot -Force | Out-Null

if ($source -ine $destination) {
    Get-ChildItem -LiteralPath $sourceRoot -File -Force | ForEach-Object {
        Copy-Item -LiteralPath $_.FullName -Destination $installRoot -Recurse -Force
    }
    foreach ($directoryName in @("build-info", "licenses")) {
        $directory = Join-Path $sourceRoot $directoryName
        if (Test-Path -LiteralPath $directory -PathType Container) {
            Copy-Item -LiteralPath $directory -Destination $installRoot -Recurse -Force
        }
    }
}

$sourceIcon = @(
    (Join-Path $sourceRoot "CryoPlayer-Mono.ico"),
    (Join-Path $sourceRoot "resources\app.ico")
) |
    Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
    Select-Object -First 1
if ($null -eq $sourceIcon) {
    throw "CryoPlayer icon was not found in the release package."
}
Copy-Item -LiteralPath $sourceIcon -Destination $iconPath -Force

function Set-DefaultValue {
    param([string]$Path, [string]$Value)
    if (-not (Test-Path -LiteralPath $Path)) {
        New-Item -Path $Path -Force | Out-Null
    }
    Set-Item -LiteralPath $Path -Value $Value
}

function Set-StringValue {
    param([string]$Path, [string]$Name, [string]$Value)
    if (-not (Test-Path -LiteralPath $Path)) {
        New-Item -Path $Path -Force | Out-Null
    }
    New-ItemProperty -LiteralPath $Path -Name $Name -Value $Value -PropertyType String -Force | Out-Null
}

$classes = "HKCU:\Software\Classes"
$applicationKey = Join-Path $classes "Applications\CryoPlayer.exe"
$openCommand = "`"$exePath`" `"%1`""

Set-DefaultValue "$classes\$progId" "Cryo Player"
Set-StringValue "$classes\$progId" "FriendlyTypeName" "Cryo Player media"
Set-DefaultValue "$classes\$progId\DefaultIcon" "$iconPath,0"
Set-DefaultValue "$classes\$progId\shell\open\command" $openCommand

Set-DefaultValue $applicationKey "Cryo Player"
Set-StringValue $applicationKey "FriendlyAppName" "Cryo Player"
Set-StringValue $applicationKey "ApplicationName" "Cryo Player"
Set-StringValue $applicationKey "ApplicationCompany" "CryoPlayer"
Set-DefaultValue "$applicationKey\DefaultIcon" "$iconPath,0"
Set-DefaultValue "$applicationKey\shell\open\command" $openCommand
Set-StringValue "$applicationKey\SupportedTypes" ".mp3" ""

foreach ($extension in @($audioTypes + $openWithTypes)) {
    Set-StringValue "$classes\$extension\OpenWithProgids" $progId ""
    Set-StringValue "$applicationKey\SupportedTypes" $extension ""
}

$capabilities = "HKCU:\Software\CryoPlayer\Capabilities"
Set-StringValue $capabilities "ApplicationName" "Cryo Player"
Set-StringValue $capabilities "ApplicationDescription" "Minimal native audio player"
foreach ($extension in $audioTypes) {
    Set-StringValue "$capabilities\FileAssociations" $extension $progId
}
Set-StringValue "HKCU:\Software\RegisteredApplications" "CryoPlayer" "Software\CryoPlayer\Capabilities"

$appPaths = "HKCU:\Software\Microsoft\Windows\CurrentVersion\App Paths\CryoPlayer.exe"
Set-DefaultValue $appPaths $exePath
Set-StringValue $appPaths "Path" $installRoot

$uninstallKey = "HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\CryoPlayer"
$uninstallCommand = "powershell.exe -NoProfile -ExecutionPolicy Bypass -File `"$installRoot\Uninstall.ps1`""
Set-StringValue $uninstallKey "DisplayName" "Cryo Player"
Set-StringValue $uninstallKey "DisplayVersion" "0.2.0"
Set-StringValue $uninstallKey "Publisher" "CryoPlayer"
Set-StringValue $uninstallKey "InstallLocation" $installRoot
Set-StringValue $uninstallKey "UninstallString" $uninstallCommand
New-ItemProperty -LiteralPath $uninstallKey -Name "NoModify" -Value 1 -PropertyType DWord -Force | Out-Null
New-ItemProperty -LiteralPath $uninstallKey -Name "NoRepair" -Value 1 -PropertyType DWord -Force | Out-Null

if (-not ("CryoShellNotify" -as [type])) {
    Add-Type @"
using System;
using System.Runtime.InteropServices;
public static class CryoShellNotify {
    [DllImport("shell32.dll")]
    public static extern void SHChangeNotify(uint eventId, uint flags, IntPtr item1, IntPtr item2);
}
"@
}
[CryoShellNotify]::SHChangeNotify(0x08000000, 0x0000, [IntPtr]::Zero, [IntPtr]::Zero)

Write-Host "CryoPlayer installed to $installRoot"
Write-Host "To make it the default for an extension: Properties > Open with > Choose another app > CryoPlayer > Always."

if (-not $SkipSettings) {
    try {
        Start-Process "ms-settings:defaultapps?registeredAppUser=CryoPlayer"
    } catch {
        Start-Process "ms-settings:defaultapps"
    }
}
