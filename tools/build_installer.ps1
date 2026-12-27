[CmdletBinding()]
param(
    [string]$ReleaseDir = "outputs\CryoPlayer-0.2.0-win64",
    [string]$OutputDir = "outputs",
    [string]$Version = "0.2.0",
    [string]$ISCC = ""
)

$ErrorActionPreference = "Stop"
$repoRoot = [System.IO.Path]::GetFullPath(
    (Join-Path $PSScriptRoot "..")
).TrimEnd("\")

function Resolve-FullPath {
    param([string]$Path)
    if ([System.IO.Path]::IsPathRooted($Path)) {
        return [System.IO.Path]::GetFullPath($Path).TrimEnd("\")
    }
    return [System.IO.Path]::GetFullPath(
        (Join-Path $repoRoot $Path)
    ).TrimEnd("\")
}

$releaseRoot = Resolve-FullPath $ReleaseDir
$outputRoot = Resolve-FullPath $OutputDir
if (-not (Test-Path -LiteralPath (Join-Path $releaseRoot "CryoPlayer.exe"))) {
    throw "Release directory is incomplete: $releaseRoot"
}

if ([string]::IsNullOrWhiteSpace($ISCC)) {
    $candidates = @(
        (Join-Path $repoRoot "work\InnoSetup\ISCC.exe"),
        "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
        "C:\Program Files\Inno Setup 6\ISCC.exe"
    )
    $ISCC = $candidates |
        Where-Object { Test-Path -LiteralPath $_ -PathType Leaf } |
        Select-Object -First 1
}
if ([string]::IsNullOrWhiteSpace($ISCC) -or
    -not (Test-Path -LiteralPath $ISCC -PathType Leaf)) {
    throw "ISCC.exe was not found. Install Inno Setup 6 or pass -ISCC."
}

New-Item -ItemType Directory -Path $outputRoot -Force | Out-Null
$script = Join-Path $repoRoot "packaging\CryoPlayer.iss"
$sourceArg = $releaseRoot.Replace("\", "/")
$outputArg = $outputRoot.Replace("\", "/")

& $ISCC `
    "/DAppVersion=$Version" `
    "/DSourceDir=$sourceArg" `
    "/DOutputDir=$outputArg" `
    $script
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

$installer = Join-Path $outputRoot "CryoPlayer-$Version-win64-Setup.exe"
if (-not (Test-Path -LiteralPath $installer -PathType Leaf)) {
    throw "Installer output was not created: $installer"
}
Get-Item -LiteralPath $installer |
    Select-Object FullName, Length, LastWriteTime
