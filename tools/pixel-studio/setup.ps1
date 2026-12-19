# One-time setup of RD Flow 64 for the pixel studio (Windows). Downloads: the rd-flow-64 code from GitHub, PyTorch
# (about 2.5 GB with CUDA) and, on first use, the model weights from Hugging Face (about 6.8 GB).
# The weights are under the RD Flow 64 Model License: non-commercial model, images owned by you, no training on them.
param(
    [ValidateSet('cu128', 'cu126', 'cpu')] [string] $Torch = 'cu128'
)
$ErrorActionPreference = 'Stop'
$repo = Resolve-Path (Join-Path $PSScriptRoot '..\..')
$rd = if ($env:MORGANA_RDFLOW_DIR) { $env:MORGANA_RDFLOW_DIR } else { Join-Path $repo 'artgen\rd\rd-flow-64' }
if (-not (Test-Path $rd)) {
    git clone https://github.com/Retro-Diffusion/rd-flow-64 $rd
}
$py = Join-Path $rd '.venv\Scripts\python.exe'
if (-not (Test-Path $py)) {
    python -m venv (Join-Path $rd '.venv')
}
if ($Torch -eq 'cpu') { & $py -m pip install torch } else { & $py -m pip install torch --index-url "https://download.pytorch.org/whl/$Torch" }
& $py -m pip install -r (Join-Path $rd 'requirements.txt')
& $py -c "import torch; print('torch', torch.__version__, 'cuda', torch.cuda.is_available())"
Write-Host "Done. Start the studio with: .\tools\pixel-studio\studio.ps1 serve"
