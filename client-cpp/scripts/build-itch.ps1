param(
    [string]$GameDir = (Resolve-Path (Join-Path $PSScriptRoot "..\..\..\Trevena\game")).Path,
    [string]$EmsdkDir = "C:\Users\jnels\tools\emsdk"
)

$ErrorActionPreference = "Stop"
$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$BuildDir = Join-Path $ProjectRoot "build-web"
$DistDir = Join-Path $ProjectRoot "dist\itch"
$ZipPath = Join-Path $ProjectRoot "dist\trevena-web-itch.zip"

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

Copy-Item (Join-Path $ProjectRoot "web\index.html") (Join-Path $DistDir "index.html")
Copy-Item (Join-Path $BuildDir "morgana_client.js") (Join-Path $DistDir "morgana_client.js")
Copy-Item (Join-Path $BuildDir "morgana_client.wasm") (Join-Path $DistDir "morgana_client.wasm")
Copy-Item (Join-Path $BuildDir "morgana_client.data") (Join-Path $DistDir "morgana_client.data")

if (Test-Path $ZipPath) { Remove-Item -Force $ZipPath }
Compress-Archive -Path (Join-Path $DistDir "*") -DestinationPath $ZipPath

$zipMb = [math]::Round((Get-Item $ZipPath).Length / 1MB, 2)
Write-Host "Created itch.io package: $ZipPath ($zipMb MB)"
