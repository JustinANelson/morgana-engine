$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$clientDir = Split-Path -Parent $scriptDir
$repoRoot  = Split-Path -Parent $clientDir
$androidDir = Join-Path $clientDir "android"

if (-not $env:ANDROID_HOME -and -not $env:ANDROID_SDK_ROOT) {
    $defaultSdk = Join-Path $env:LOCALAPPDATA "Android\Sdk"
    if (Test-Path $defaultSdk) {
        $env:ANDROID_HOME = $defaultSdk
        $env:ANDROID_SDK_ROOT = $defaultSdk
    } else {
        throw "ANDROID_HOME is not set and $defaultSdk was not found."
    }
}

$cmakeBin = "C:\Users\jnels\tools\cmake\bin"
if ((Test-Path $cmakeBin) -and ($env:PATH -notlike "*$cmakeBin*")) {
    $env:PATH = "$cmakeBin;$env:PATH"
}

$gradlew = Join-Path $repoRoot "gradlew.bat"
& $gradlew -p $androidDir assembleDebug
if ($LASTEXITCODE -ne 0) {
    throw "Android APK build failed."
}

$apk = Join-Path $androidDir "app\build\outputs\apk\debug\app-debug.apk"
if (-not (Test-Path $apk)) {
    throw "Expected APK not found at $apk"
}
$sizeMb = [math]::Round((Get-Item $apk).Length / 1MB, 2)
Write-Host "Built Android Debug APK: $apk ($sizeMb MB)"
