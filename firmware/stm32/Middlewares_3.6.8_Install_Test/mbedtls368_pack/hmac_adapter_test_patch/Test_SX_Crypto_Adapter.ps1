[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectRoot,
    [string]$Gcc = 'gcc'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
$Stm32Root = Join-Path $ProjectRoot 'firmware/stm32'
$MbedRoot = Join-Path $Stm32Root 'Middlewares/mbedtls'
$PackageRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$TestSource = Join-Path $PackageRoot 'test_sx_crypto_adapter.c'
$AdapterSource = Join-Path $Stm32Root 'App/security/Src/sx_crypto_mbedtls.c'
$AdapterInclude = Join-Path $Stm32Root 'App/security/Inc'
$BuildRoot = Join-Path $env:TEMP 'SENTINEL-X-SX-Crypto-Adapter-Test'
$Exe = Join-Path $BuildRoot 'test_sx_crypto_adapter.exe'
$ConfigShim = Join-Path $BuildRoot 'mbedtls_test_config.h'

$Required = @(
    (Join-Path $MbedRoot 'include/mbedtls/md.h'),
    (Join-Path $MbedRoot 'include/mbedtls/version.h'),
    (Join-Path $MbedRoot 'include/mbedtls/sx_mbedtls_config.h'),
    (Join-Path $MbedRoot 'library/md.c'),
    (Join-Path $MbedRoot 'library/sha256.c'),
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_md.c'),
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_sha256.c'),
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_platform.c'),
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_platform_util.c'),
    (Join-Path $AdapterInclude 'sx_crypto_mbedtls.h'),
    $AdapterSource,
    $TestSource
)

foreach ($File in $Required) {
    if (-not (Test-Path -LiteralPath $File -PathType Leaf)) {
        throw "Required file not found: $File"
    }
}

if (-not (Get-Command $Gcc -ErrorAction SilentlyContinue)) {
    throw "GCC '$Gcc' not found. Add MinGW/MSYS2 GCC to PATH or pass -Gcc with its full path."
}

New-Item -ItemType Directory -Force -Path $BuildRoot | Out-Null

# A forced-include shim avoids fragile shell/XML quoting of MBEDTLS_CONFIG_FILE.
@'
#ifndef MBEDTLS_CONFIG_FILE
#define MBEDTLS_CONFIG_FILE "mbedtls/sx_mbedtls_config.h"
#endif
'@ | Set-Content -LiteralPath $ConfigShim -Encoding Ascii

$Wrappers = @(
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_md.c'),
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_sha256.c'),
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_platform.c'),
    (Join-Path $MbedRoot 'STM32/sx_mbedtls_platform_util.c')
)

$Arguments = @(
    '-std=c11', '-Wall', '-Wextra',
    "-I$(Join-Path $MbedRoot 'include')",
    "-I$(Join-Path $MbedRoot 'library')",
    "-I$AdapterInclude",
    '-include', $ConfigShim,
    $AdapterSource,
    $TestSource
) + $Wrappers + @('-o', $Exe)

Write-Host 'Building real SENTINEL-X HMAC adapter test with Mbed TLS 3.6.8...'
& $Gcc @Arguments
if ($LASTEXITCODE -ne 0) {
    throw "GCC compile failed with exit code $LASTEXITCODE"
}

Write-Host 'Running HMAC adapter tests...'
& $Exe
if ($LASTEXITCODE -ne 0) {
    throw "SENTINEL-X HMAC adapter test failed with exit code $LASTEXITCODE"
}
