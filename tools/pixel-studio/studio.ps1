# Runs the pixel studio with the RD Flow 64 venv's Python.  .\tools\pixel-studio\studio.ps1 <command> [args]
# MORGANA_RDFLOW_DIR overrides where the RD Flow checkout lives (default artgen/rd/rd-flow-64, see setup.ps1).
$ErrorActionPreference = 'Stop'
$studio = $PSScriptRoot
$repo = Resolve-Path (Join-Path $studio '..\..')
$rd = if ($env:MORGANA_RDFLOW_DIR) { $env:MORGANA_RDFLOW_DIR } else { Join-Path $repo 'artgen\rd\rd-flow-64' }
$py = Join-Path $rd '.venv\Scripts\python.exe'
if (-not (Test-Path $py)) {
    Write-Error "No RD Flow venv at $py. Run tools\pixel-studio\setup.ps1 first (or set MORGANA_RDFLOW_DIR)."
}
$env:PYTHONPATH = $studio + [IO.Path]::PathSeparator + $env:PYTHONPATH
$env:PYTHONIOENCODING = 'utf-8'
& $py -m pixelstudio @args
exit $LASTEXITCODE
