$ErrorActionPreference = 'Stop'

$testDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$packageRoot = (Resolve-Path (Join-Path $testDir '..\..\..')).Path
$component = Join-Path $packageRoot 'firmware\esp32\components\uart_bridge'
$output = Join-Path $testDir 'test_uart_bridge_core.exe'
$compiler = Get-Command gcc -ErrorAction SilentlyContinue
if (-not $compiler) {
    throw 'GCC was not found. Install MinGW-w64/MSYS2 GCC or run run_host_tests.sh in a GCC environment.'
}

& $compiler.Source -std=c11 -Wall -Wextra -Werror -pedantic `
    "-I$(Join-Path $component 'Inc')" `
    (Join-Path $component 'Src\sx_uart_frame.c') `
    (Join-Path $component 'Src\sx_bridge_core.c') `
    (Join-Path $testDir 'test_uart_bridge_core.c') `
    -o $output
if ($LASTEXITCODE -ne 0) { throw 'Host test compilation failed.' }

& $output
$testExit = $LASTEXITCODE
Remove-Item $output -Force -ErrorAction SilentlyContinue
if ($testExit -ne 0) { throw "Host tests failed with exit code $testExit." }
