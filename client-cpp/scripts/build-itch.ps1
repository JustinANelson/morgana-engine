param(
    [string]$GameDir = (Resolve-Path (Join-Path $PSScriptRoot "..\..\games\blank")).Path,
    [string]$EmsdkDir = "C:\Users\jnels\tools\emsdk",
    # The worlds the sign-in page offers (name, host:port, tls); copied next to index.html as servers.json.
    [string]$Servers = (Join-Path $PSScriptRoot "..\web\servers.json")
)

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$BuildDir = Join-Path $ProjectRoot "build-web"
$DistDir = Join-Path $ProjectRoot "dist\itch"
$LeafName = Split-Path $GameDir -Leaf
$RawSlug = if ($LeafName -ieq "game") { Split-Path (Split-Path $GameDir -Parent) -Leaf } else { $LeafName }
$GameSlug = $RawSlug.ToLowerInvariant() -replace '[^a-z0-9_-]', ''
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

# The page is generic: it offers the worlds in servers.json, and the game you connect to sets the title and skin
# (game.json "ui.skin") at runtime. The bundled game (-GameDir) is only what "Play Offline" shows.
Copy-Item (Join-Path $ProjectRoot "web\index.html") (Join-Path $DistDir "index.html")
if (Test-Path $Servers) {
    Get-Content -Raw $Servers | ConvertFrom-Json | Out-Null   # fails the build on a broken list
    Copy-Item $Servers (Join-Path $DistDir "servers.json")
} else {
    Write-Warning "No server list at ${Servers}: the page will only offer 'Other server...'."
}
Copy-Item (Join-Path $BuildDir "morgana_client.js") (Join-Path $DistDir "morgana_client.js")
Copy-Item (Join-Path $BuildDir "morgana_client.wasm") (Join-Path $DistDir "morgana_client.wasm")
Copy-Item (Join-Path $BuildDir "morgana_client.data") (Join-Path $DistDir "morgana_client.data")

if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path (Join-Path $DistDir "*") -DestinationPath $ZipPath

$zipMb = [math]::Round((Get-Item $ZipPath).Length / 1MB, 2)
Write-Host "Created itch.io package: $ZipPath ($zipMb MB)"
