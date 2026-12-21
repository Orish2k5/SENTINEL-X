param(
    [Parameter(Mandatory = $true)]
    [string]$RepoRoot
)

$ErrorActionPreference = "Stop"
$repo = (Resolve-Path $RepoRoot).Path
$packageRoot = Split-Path -Parent $PSScriptRoot
$sourceEsp = Join-Path $packageRoot "firmware/esp32"
$targetEsp = Join-Path $repo "firmware/esp32"
$targetComponent = Join-Path $targetEsp "components/uart_bridge"

if (-not (Test-Path $targetEsp)) {
    throw "Target firmware/esp32 not found. This installer expects the existing SENTINEL-X repository layout."
}
if (-not (Test-Path (Join-Path $targetComponent "src/sx_uart_frame.c")) -or
    -not (Test-Path (Join-Path $targetComponent "src/sx_bridge_core.c"))) {
    throw "GĐ8A core files are missing. Integrate and test GĐ8A before GĐ8B."
}

# Copy only GĐ8B additions/known generated project files; leave all other modules untouched.
$relativeFiles = @(
    "components/uart_bridge/include/sx_uart_board_config.h",
    "components/uart_bridge/include/sx_uart_driver.h",
    "components/uart_bridge/src/sx_uart_board_config.c",
    "components/uart_bridge/src/sx_uart_driver_espidf.c",
    "components/uart_bridge/Kconfig.projbuild",
    "components/uart_bridge/CMakeLists.txt",
    "main/CMakeLists.txt",
    "main/app_main.c",
    "sdkconfig.defaults",
    "tests/test_gd8b_board_config.c",
    "tests/run_host_tests.ps1",
    "tests/run_host_tests.sh"
)
foreach ($rel in $relativeFiles) {
    $src = Join-Path $sourceEsp $rel
    $dst = Join-Path $targetEsp $rel
    $dstDir = Split-Path -Parent $dst
    New-Item -ItemType Directory -Force -Path $dstDir | Out-Null
    if (Test-Path $dst) {
        $backup = "$dst.gd8b.bak"
        if (-not (Test-Path $backup)) { Copy-Item $dst $backup }
    }
    Copy-Item $src $dst -Force
}

# The IDF project-level CMakeLists.txt is newly introduced by GĐ8B.
$projectCmake = Join-Path $targetEsp "CMakeLists.txt"
if (Test-Path $projectCmake) {
    $backup = "$projectCmake.gd8b.bak"
    if (-not (Test-Path $backup)) { Copy-Item $projectCmake $backup }
}
Copy-Item (Join-Path $sourceEsp "CMakeLists.txt") $projectCmake -Force

Write-Host "GĐ8B ESP32 UART driver integrated. Existing files were backed up as *.gd8b.bak where applicable." -ForegroundColor Green
Write-Host "Next: install ESP-IDF v5.5.7, run host tests, then idf.py set-target esp32s3 and idf.py build." -ForegroundColor Cyan
