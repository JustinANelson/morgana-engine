param(
    [ValidateSet("changed", "full")]
    [string]$Scope = "changed",
    [switch]$IncludeCpp
)

$ErrorActionPreference = "Continue"

$repoRoot = Resolve-Path (Join-Path $PSScriptRoot "..")
Push-Location $repoRoot

$results = New-Object System.Collections.Generic.List[object]
$failed = $false

function Invoke-Step {
    param(
        [string]$Name,
        [scriptblock]$Action
    )
    Write-Host ""
    Write-Host "=== $Name ===" -ForegroundColor Cyan
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $ok = $true
    try {
        & $Action
        if ($LASTEXITCODE -ne $null -and $LASTEXITCODE -ne 0) {
            $ok = $false
        }
    } catch {
        Write-Host $_ -ForegroundColor Red
        $ok = $false
    }
    $sw.Stop()
    $status = if ($ok) { "PASS" } else { "FAIL" }
    $results.Add([PSCustomObject]@{
        Step = $Name
        Status = $status
        Seconds = [Math]::Round($sw.Elapsed.TotalSeconds, 1)
    })
    if (-not $ok) {
        $script:failed = $true
    }
}

try {
    $changedFiles = @()
    if ($Scope -eq "changed") {
        $porcelain = git status --porcelain 2>$null
        foreach ($line in $porcelain) {
            if ($line.Length -gt 3) {
                $pathPart = $line.Substring(3).Trim()
                if ($pathPart -match " -> (.+)$") {
                    $pathPart = $Matches[1]
                }
                $changedFiles += ($pathPart -replace "\\", "/")
            }
        }
        $diffHead = git diff --name-only HEAD 2>$null
        foreach ($f in $diffHead) {
            if ($f) {
                $changedFiles += ($f.Trim() -replace "\\", "/")
            }
        }
        $changedFiles = $changedFiles | Select-Object -Unique
        Write-Host ("Changed files detected: " + $changedFiles.Count)
    }

    $runAgentCoord = ($Scope -eq "full") -or ($changedFiles | Where-Object { $_ -like "tools/agent-coord/*" -or $_ -like ".agents/*" -or $_ -like ".claude/*" })
    if ($runAgentCoord) {
        Invoke-Step -Name "Node test: tools/agent-coord" -Action {
            & node --test tools/agent-coord/test/coord.test.mjs
        }
    }

    $runMorganaCtl = ($Scope -eq "full") -or ($changedFiles | Where-Object { $_ -like "tools/morgana-ctl/*" })
    if ($runMorganaCtl) {
        Invoke-Step -Name "Node test: tools/morgana-ctl" -Action {
            & node --test tools/morgana-ctl/test/ctl.test.mjs
        }
    }

    $runGameDev = ($Scope -eq "full") -or ($changedFiles | Where-Object { $_ -like "tools/game-dev/*" })
    if ($runGameDev) {
        Invoke-Step -Name "Node test: tools/game-dev" -Action {
            & node --test tools/game-dev/test/game-dev.test.mjs
        }
    }

    $runI18n = ($Scope -eq "full") -or ($changedFiles | Where-Object { $_ -like "tools/i18n/*" -or $_ -like "client-cpp/assets/lang/*" -or $_ -like "client-cpp/src/*" })
    if ($runI18n) {
        Invoke-Step -Name "Node test & audit: tools/i18n" -Action {
            & node --test tools/i18n/extract.test.mjs
            if ($LASTEXITCODE -ne 0) { return }
            & node tools/i18n/extract.mjs --audit
        }
    }

    $runRepoCheck = ($Scope -eq "full") -or ($changedFiles | Where-Object { $_ -like "tools/repo-check/*" -or $_ -like "wiki/*" -or $_ -like "engine-*/*" -or $_ -like "client-cpp/*" -or $_ -like "config/*" })
    if ($runRepoCheck -and (Test-Path "tools/repo-check/repo-guards.mjs")) {
        Invoke-Step -Name "Node test: tools/repo-check" -Action {
            & node --test tools/repo-check/test/repo-check.test.mjs tools/repo-check/test/wiki-tool.test.mjs
            if ($LASTEXITCODE -ne 0) { return }
            & node tools/repo-check/repo-guards.mjs
            if ($LASTEXITCODE -ne 0) { return }
            & node tools/repo-check/wiki-tool.mjs lint
        }
    }

    $runEngineCpp = $IncludeCpp -or ($Scope -eq "full") -or ($changedFiles | Where-Object { $_ -like "engine-*/*" -or $_ -like "tests/cpp/*" -or $_ -eq "CMakeLists.txt" })
    if ($runEngineCpp) {
        if (Test-Path "build/cpp/CTestTestfile.cmake") {
            Invoke-Step -Name "Engine C++ build & ctest" -Action {
                & cmake --build build/cpp --parallel
                if ($LASTEXITCODE -ne 0) { return }
                & ctest --test-dir build/cpp --output-on-failure
            }
        } else {
            Write-Host "build/cpp not configured; skipping engine ctest." -ForegroundColor Yellow
        }
    }

    $runCpp = $IncludeCpp -or ($Scope -eq "full") -or ($changedFiles | Where-Object { $_ -like "client-cpp/*" -or $_ -like "engine-protocol/*" -or $_ -like "engine-domain/*" -or $_ -like "engine-script/*" })
    if ($runCpp) {
        if (Test-Path "client-cpp/build/CTestTestfile.cmake") {
            Invoke-Step -Name "C++ client build & ctest" -Action {
                & cmake --build client-cpp/build --parallel
                if ($LASTEXITCODE -ne 0) { return }
                & ctest --test-dir client-cpp/build --output-on-failure
            }
        } else {
            Write-Host "client-cpp/build not configured; skipping ctest (run cmake -B client-cpp/build -S client-cpp -G Ninja to enable)." -ForegroundColor Yellow
        }
    }

    Write-Host ""
    Write-Host "=== Verification Summary ===" -ForegroundColor Cyan
    if ($results.Count -eq 0) {
        Write-Host "No verification steps triggered."
    } else {
        $results | Format-Table -AutoSize
    }

    if ($failed) {
        exit 1
    }
} finally {
    Pop-Location
}
