# Host (PC) tests for the STM32 firmware logic.
#
# Nothing here lists individual source files: add a .c under App/*/Src, BSP/*/Src or
# Core/Src/sx_*.c and it is picked up automatically; add an Inc/ folder and it is added
# to the include path automatically.
#
# The only list to maintain is $hwDependent: files that need the real STM32 HAL (or mbedTLS /
# generated CubeMX headers). They cannot run on a PC, so they are only syntax-checked against
# the declaration mocks in tests/mock_hal.
#
# Compiler: uses 'gcc' from PATH, or set $env:SX_GCC (e.g. E:\msys64\ucrt64\bin\gcc.exe).
$ErrorActionPreference = 'Stop'

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$stm32Dir  = (Resolve-Path (Join-Path $scriptDir '..')).Path
$repoRoot  = (Resolve-Path (Join-Path $stm32Dir '../..')).Path
$buildDir  = Join-Path $scriptDir '.build'
$mock      = Join-Path $scriptDir 'mock_hal'
$gcc       = if ($env:SX_GCC) { $env:SX_GCC } else { 'gcc' }
$python    = if ($env:SX_PYTHON) { $env:SX_PYTHON } else { 'python' }
if (-not (Get-Command $gcc -ErrorAction SilentlyContinue)) {
    throw "Compiler '$gcc' not found. Add it to PATH or set `$env:SX_GCC to the full path of gcc.exe."
}
New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$hwDependent = @(
    'sx_stm32_adapter.c', 'sx_at24c256_hal.c', 'sx_platform_port_at24c256.c',
    'sx_platform_port_template.c', 'sx_crypto_mbedtls.c', 'sx_runtime.c'
)

# Test fixture must precede application include directories so host tests never
# compile against a generated real-device key header.
$includes = @(
    "-I$(Join-Path $scriptDir 'key_provisioning_test')",
    "-I$(Join-Path $scriptDir 'mbedtls_test')",
    "-I$(Join-Path $repoRoot 'protocol/c')"
)
foreach ($top in 'Core', 'App', 'BSP') {
    Get-ChildItem -Path (Join-Path $stm32Dir $top) -Directory -Recurse -Filter 'Inc' |
        Sort-Object FullName | ForEach-Object { $includes += "-I$($_.FullName)" }
}

$all = @()
foreach ($top in 'App', 'BSP') {
    $all += Get-ChildItem -Path (Join-Path $stm32Dir $top) -File -Recurse -Filter '*.c' |
        Where-Object { $_.DirectoryName -match '[\\/]Src([\\/]|$)' }
}
$all += Get-ChildItem -Path (Join-Path $stm32Dir 'Core/Src') -File -Filter 'sx_*.c'
$all = $all | Sort-Object FullName
$portable = @($all | Where-Object { $hwDependent -notcontains $_.Name } | ForEach-Object { $_.FullName })
$hwOnly   = @($all | Where-Object { $hwDependent -contains $_.Name }    | ForEach-Object { $_.FullName })
$flags = @('-std=c11', '-Wall', '-Wextra', '-Werror', '-pedantic')

Write-Host "Portable sources: $($portable.Count)   HAL-dependent (syntax only): $($hwOnly.Count)"

# The firmware keeps a project-local copy of the protocol header; it must match the shared one.
$h1 = (Get-FileHash (Join-Path $repoRoot 'protocol/c/sentinel_x_protocol_v1.h')).Hash
$h2 = (Get-FileHash (Join-Path $stm32Dir 'protocol/c/sentinel_x_protocol_v1.h')).Hash
if ($h1 -ne $h2) { throw 'protocol header copies differ: protocol/c vs firmware/stm32/protocol/c' }

# Every tests/test_*.c is its own program linked with all portable sources.
foreach ($t in Get-ChildItem -Path $scriptDir -File -Filter 'test_*.c') {
    $exe = Join-Path $buildDir "$($t.BaseName).exe"
    & $gcc @flags @includes @portable $t.FullName -o $exe
    if ($LASTEXITCODE -ne 0) { throw "$($t.Name) build failed: $LASTEXITCODE" }
    & $exe
    if ($LASTEXITCODE -ne 0) { throw "$($t.Name) failed: $LASTEXITCODE" }
}

# Syntax-only: declaration mocks emulate nothing (no peripherals, no crypto).
foreach ($hw in $hwOnly) {
    & $gcc @flags -fsyntax-only "-I$mock" @includes $hw
    if ($LASTEXITCODE -ne 0) { throw "syntax check failed: $hw" }
}

& $python (Join-Path $scriptDir 'test_hmac_vector.py')
if ($LASTEXITCODE -ne 0) { throw "HMAC vector test failed: $LASTEXITCODE" }

Write-Host 'All STM32 host checks passed.' -ForegroundColor Green
