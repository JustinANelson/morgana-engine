<#
.SYNOPSIS
    Builds zero-JVM Morgana Engine distributables locally and publishes them as a GitHub Release via gh CLI.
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
    if (-not $SkipCheck) {
        Write-Host "Running C++20 verification and repo guards..." -ForegroundColor Cyan
        & cmake --build build/cpp --parallel
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        & ctest --test-dir build/cpp --output-on-failure
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        & node tools/repo-check/repo-guards.mjs
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
        & node tools/repo-check/wiki-tool.mjs lint
        if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    }
    Write-Host "Packaging zero-JVM native SDK..." -ForegroundColor Cyan
    & node tools/package-native-sdk.mjs --version $Tag --with-client --zip --out "build/distributables/morgana-native-sdk-$Tag"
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
- **``morgana-native-sdk-$Tag.zip``** — Zero-JVM standalone native C++20 server, CLI, client, and starter content SDK (no Java required).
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
