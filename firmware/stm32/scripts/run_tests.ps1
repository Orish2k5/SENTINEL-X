# Single entry point for all host-side tests in the repository.
# Each component keeps its own tests next to its code; add a line to $runners when a new
# component (esp32, edge, pc-app) gets a runnable test script.
# Compiler: gcc from PATH, or set $env:SX_GCC (e.g. E:\msys64\ucrt64\bin\gcc.exe).
$ErrorActionPreference = 'Stop'
$repoRoot = (Resolve-Path (Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) '../..')).Path
$python = if ($env:SX_PYTHON) { $env:SX_PYTHON } else { 'python' }

$runners = @(
    'firmware/stm32/tests/run_host_tests.ps1',
    'tools/scripts/verify_vectors.py'
)

foreach ($runner in $runners) {
    Write-Host "=== $runner" -ForegroundColor Cyan
    $path = Join-Path $repoRoot $runner
    if ($runner.EndsWith('.py')) { & $python $path } else { & $path }
    if ($LASTEXITCODE -ne 0) { throw "$runner failed: $LASTEXITCODE" }
}
Write-Host 'ALL TESTS PASSED' -ForegroundColor Green
