param(
    [string]$GameDir = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..\Trevena\game")).Path,
    [string]$EmsdkDir = "C:\Users\jnels\tools\emsdk"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$BuildDir = Join-Path $ProjectRoot "build-web"
$DistDir = Join-Path $ProjectRoot "dist\itch"
$GameSlug = (Split-Path (Split-Path $GameDir -Parent) -Leaf).ToLowerInvariant() -replace '[^a-z0-9_-]', ''
if ([string]::IsNullOrWhiteSpace($GameSlug)) { $GameSlug = "game" }
$ZipPath = Join-Path $ProjectRoot "dist\$GameSlug-web-itch.zip"

if (-not (Test-Path $EmsdkDir)) {
    throw "Emscripten SDK not found at $EmsdkDir"
}

$env:Path = "C:\Users\jnels\tools\cmake\bin;C:\Users\jnels\tools\mingw64\bin;$EmsdkDir;$EmsdkDir\upstream\emscripten;$EmsdkDir\node\24.19.0_64bit\bin;$EmsdkDir\python\3.13.3_64bit;" + $env:Path
$env:EMSDK = $EmsdkDir

Write-Host "Configuring Emscripten build..."
& "$EmsdkDir\upstream\emscripten\emcmake.exe" cmake -S $ProjectRoot -B $BuildDir -G Ninja -DCMAKE_BUILD_TYPE=Release "-DMORGANA_GAME_DIR=$GameDir"
if ($LASTEXITCODE -ne 0) { throw "emcmake cmake configure failed" }

Write-Host "Building morgana_client (WebAssembly)..."
cmake --build $BuildDir --target morgana_client
if ($LASTEXITCODE -ne 0) { throw "cmake --build failed" }

if (Test-Path $DistDir) { Remove-Item -Recurse -Force $DistDir }
New-Item -ItemType Directory -Path $DistDir | Out-Null

# The sign-in page carries the bundled game's name (game.json "name") instead of the engine's.
$gameName = "Morgana Realms"
$uiSkin = "classic"
try {
    $gameCfg = Get-Content -Raw (Join-Path $GameDir "game.json") | ConvertFrom-Json
    if ($gameCfg.name) { $gameName = $gameCfg.name }
    if ($gameCfg.ui -and $gameCfg.ui.skin) { $uiSkin = [string]$gameCfg.ui.skin }
} catch {}
$html = Get-Content -Raw -Encoding UTF8 (Join-Path $ProjectRoot "web\index.html")
$html = $html.Replace("<title>Morgana Realms</title>", "<title>$gameName</title>")
$html = $html.Replace("<h1>Morgana Realms</h1>", "<h1>$gameName</h1>")
$html = $html.Replace('<p class="subtitle">C++ / SDL3 WebAssembly Client</p>', '<p class="subtitle">Sign in. A new name makes a new account.</p>')
if ($uiSkin -eq "terminal") {
    $html = $html.Replace("<body>", '<body class="skin-terminal">')
}
[System.IO.File]::WriteAllText((Join-Path $DistDir "index.html"), $html, (New-Object System.Text.UTF8Encoding $false))
Copy-Item (Join-Path $BuildDir "morgana_client.js") (Join-Path $DistDir "morgana_client.js")
Copy-Item (Join-Path $BuildDir "morgana_client.wasm") (Join-Path $DistDir "morgana_client.wasm")
Copy-Item (Join-Path $BuildDir "morgana_client.data") (Join-Path $DistDir "morgana_client.data")

if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path (Join-Path $DistDir "*") -DestinationPath $ZipPath

$zipMb = [math]::Round((Get-Item $ZipPath).Length / 1MB, 2)
Write-Host "Created itch.io package: $ZipPath ($zipMb MB)"
