[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$BuildDir,

    [Parameter(Mandatory = $true)]
    [string]$FFmpegBinDir,

    [Parameter(Mandatory = $true)]
    [string]$UCRT64BinDir,

    [string]$OutputDir = "outputs\CryoPlayer-0.2.0-win64",

    [switch]$Force,
    [switch]$Zip
)

$ErrorActionPreference = "Stop"
$repoRoot = [System.IO.Path]::GetFullPath(
    (Join-Path $PSScriptRoot "..")
).TrimEnd("\")

function Resolve-InputDirectory {
    param([string]$Path, [string]$Label)
    if (-not (Test-Path -LiteralPath $Path -PathType Container)) {
        throw "$Label directory does not exist: $Path"
    }
    return (Resolve-Path -LiteralPath $Path).Path
}

$buildRoot = Resolve-InputDirectory $BuildDir "Build"
$ffmpegRoot = Resolve-InputDirectory $FFmpegBinDir "FFmpeg runtime"
$ucrtRoot = Resolve-InputDirectory $UCRT64BinDir "UCRT64 runtime"
$outputPath = if ([System.IO.Path]::IsPathRooted($OutputDir)) {
    [System.IO.Path]::GetFullPath($OutputDir)
} else {
    [System.IO.Path]::GetFullPath((Join-Path $repoRoot $OutputDir))
}
$outputPath = $outputPath.TrimEnd("\")

if ($outputPath -ieq $repoRoot -or
    $outputPath -ieq $buildRoot -or
    $outputPath -ieq $ffmpegRoot -or
    $outputPath -ieq $ucrtRoot) {
    throw "Refusing to use an input directory as the release output directory."
}
if (Test-Path -LiteralPath $outputPath) {
    if (-not $Force) {
        throw "Release directory already exists: $outputPath. Pass -Force to replace it."
    }
    Remove-Item -LiteralPath $outputPath -Recurse -Force
}

New-Item -ItemType Directory -Path $outputPath -Force | Out-Null

function Copy-RequiredFile {
    param([string]$Source, [string]$DestinationName)
    if (-not (Test-Path -LiteralPath $Source -PathType Leaf)) {
        throw "Required file is missing: $Source"
    }
    Copy-Item -LiteralPath $Source -Destination (Join-Path $outputPath $DestinationName) -Force
}

function Find-RuntimeFile {
    param([string]$Directory, [string]$Pattern)
    $found = @(Get-ChildItem -LiteralPath $Directory -Filter $Pattern -File)
    if ($found.Count -ne 1) {
        throw "Expected exactly one file matching '$Pattern' in $Directory, found $($found.Count)."
    }
    return $found[0].FullName
}

Copy-RequiredFile (Join-Path $buildRoot "CryoPlayer.exe") "CryoPlayer.exe"
Copy-RequiredFile (Join-Path $buildRoot "CryoEngine.dll") "CryoEngine.dll"
Copy-RequiredFile (Join-Path $repoRoot "resources\app.ico") "CryoPlayer-Mono.ico"
Copy-RequiredFile (Join-Path $repoRoot "LICENSE") "LICENSE"
Copy-RequiredFile (Join-Path $repoRoot "packaging\Install.ps1") "Install.ps1"
Copy-RequiredFile (Join-Path $repoRoot "packaging\Uninstall.ps1") "Uninstall.ps1"
Copy-RequiredFile (Join-Path $repoRoot "packaging\THIRD_PARTY_NOTICES.md") "THIRD_PARTY_NOTICES.md"
Copy-RequiredFile (Join-Path $repoRoot "README.md") "README.md"

foreach ($pattern in @(
    "avcodec-*.dll",
    "avformat-*.dll",
    "avutil-*.dll",
    "swresample-*.dll"
)) {
    $runtime = Find-RuntimeFile $ffmpegRoot $pattern
    Copy-Item -LiteralPath $runtime -Destination $outputPath -Force
}
Copy-RequiredFile (Join-Path $ucrtRoot "libwinpthread-1.dll") "libwinpthread-1.dll"

$licensesTarget = Join-Path $outputPath "licenses"
New-Item -ItemType Directory -Path $licensesTarget -Force | Out-Null
Copy-RequiredFile (
    Join-Path $repoRoot "packaging\licenses\COPYING.LGPLv2.1"
) (Join-Path "licenses" "COPYING.LGPLv2.1")

$buildInfoTarget = Join-Path $outputPath "build-info"
New-Item -ItemType Directory -Path $buildInfoTarget -Force | Out-Null
Copy-RequiredFile (
    Join-Path $repoRoot "tools\build_minimal_ffmpeg.sh"
) (Join-Path "build-info" "build_minimal_ffmpeg.sh")

$docsSource = Join-Path $repoRoot "docs"
if (Test-Path -LiteralPath $docsSource -PathType Container) {
    Copy-Item -LiteralPath $docsSource -Destination (Join-Path $outputPath "docs") -Recurse -Force
}

Write-Host "Release directory created: $outputPath"
Get-ChildItem -LiteralPath $outputPath -File |
    Sort-Object Name |
    ForEach-Object { Write-Host ("  {0} ({1:N0} bytes)" -f $_.Name, $_.Length) }

if ($Zip) {
    $archivePath = "$outputPath.zip"
    Compress-Archive -Path $outputPath -DestinationPath $archivePath -CompressionLevel Optimal -Force
    Write-Host "Archive created: $archivePath"
}
