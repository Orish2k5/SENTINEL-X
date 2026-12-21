$ErrorActionPreference = "Stop"
$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoRoot = (Resolve-Path (Join-Path $scriptDir "../../..")).Path
$component = Join-Path $repoRoot "firmware/esp32/components/uart_bridge"
$gcc = Get-Command gcc -ErrorAction SilentlyContinue
if (-not $gcc) { throw "gcc not found in PATH. Install MinGW-w64/MSYS2 GCC or run run_host_tests.sh in a GCC environment." }

$outA = Join-Path $scriptDir "test_uart_bridge_core.exe"
& $gcc.Source -std=c11 -Wall -Wextra -Werror -pedantic `
    -I (Join-Path $component "Inc") `
    (Join-Path $component "Src/sx_uart_frame.c") `
    (Join-Path $component "Src/sx_bridge_core.c") `
    (Join-Path $scriptDir "test_uart_bridge_core.c") `
    -o $outA
if ($LASTEXITCODE -ne 0) { throw "GĐ8A host-test compilation failed." }
& $outA
if ($LASTEXITCODE -ne 0) { throw "GĐ8A host tests failed." }
Remove-Item $outA -Force

$outB = Join-Path $scriptDir "test_gd8b_board_config.exe"
& $gcc.Source -std=c11 -Wall -Wextra -Werror -pedantic `
    -I (Join-Path $component "Inc") `
    (Join-Path $component "Src/sx_uart_board_config.c") `
    (Join-Path $scriptDir "test_board_config.c") `
    -o $outB
if ($LASTEXITCODE -ne 0) { throw "Host-test compilation failed." }
& $outB
if ($LASTEXITCODE -ne 0) { throw "Host tests failed." }
Remove-Item $outB -Force
