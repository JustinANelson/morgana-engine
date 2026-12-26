<#
.SYNOPSIS
    Builds Morgana Engine distributables locally and publishes them as a GitHub Release via gh CLI.
.EXAMPLE
    .\release.ps1 -Tag v0.1.0
    .\release.ps1 -Tag v0.2.0-beta.1 -Prerelease
#>
param(
    [Parameter(Mandatory = $true)]
    [string]$Tag,
    [switch]$Prerelease,
    [switch]$SkipCheck,
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

if (-not (Get-Command gh -ErrorAction SilentlyContinue)) {
    Write-Error "GitHub CLI (gh) is required. Install from https://cli.github.com/ and run 'gh auth login'."
    exit 1
}

if (-not $SkipBuild) {
    if ($SkipCheck) {
        Write-Host "Building distributables..." -ForegroundColor Cyan
        & .\morgana.bat distributables
    } else {
        Write-Host "Running check and building distributables..." -ForegroundColor Cyan
        & .\morgana.bat check distributables
    }
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
}

$files = Get-ChildItem -Path 'build\distributables' -File
if ($files.Count -eq 0) {
    Write-Error "No distributable files found in build\distributables\"
    exit 1
}

$notes = @"
## Morgana Engine $Tag

### Downloads
- **``morgana-sdk-*.zip``** — Standalone cross-platform server & content SDK (Windows, macOS, Linux). Requires Java 17+.
- **``morgana-client-windows-x86_64.zip``** — Native C++20 + SDL3 desktop client for Windows (x86_64).
- **``morgana-client-linux-x86_64.tar.gz``** — Native C++20 + SDL3 desktop client for Linux (x86_64).
- **``morgana-client-android-debug.apk``** — Native C++20 + SDL3 Android client APK (debug build).
"@

$exists = $false
$prevEap = $ErrorActionPreference
$ErrorActionPreference = 'Continue'
& gh release view $Tag 2>&1 | Out-Null
if ($LASTEXITCODE -eq 0) { $exists = $true }
$ErrorActionPreference = $prevEap

$paths = $files | ForEach-Object { $_.FullName }
if ($exists) {
    Write-Host "Updating existing GitHub Release $Tag..." -ForegroundColor Cyan
    & gh release upload $Tag @paths --clobber
} else {
    Write-Host "Creating GitHub Release $Tag..." -ForegroundColor Cyan
    $ghArgs = @('release', 'create', $Tag) + $paths + @('--title', "Morgana Engine $Tag", '--notes', $notes)
    if ($Prerelease) { $ghArgs += '--prerelease' }
    & gh @ghArgs
}
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Write-Host "Release $Tag published successfully." -ForegroundColor Green
