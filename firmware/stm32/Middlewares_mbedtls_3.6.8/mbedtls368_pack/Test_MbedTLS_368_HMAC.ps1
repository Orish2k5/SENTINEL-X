[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectRoot,
    [string]$Gcc = 'gcc'
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
$MbedRoot = Join-Path $ProjectRoot 'firmware/stm32/Middlewares/mbedtls'
$PackageRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$TestSource = Join-Path $PackageRoot 'Tests/test_mbedtls_368_hmac.c'
$BuildRoot = Join-Path $env:TEMP 'SENTINEL-X-MbedTLS-HMAC-Test'
$Exe = Join-Path $BuildRoot 'test_mbedtls_368_hmac.exe'

foreach ($Required in @(
    (Join-Path $MbedRoot 'include/mbedtls/md.h'),
    (Join-Path $MbedRoot 'include/mbedtls/sx_mbedtls_config.h'),
    (Join-Path $MbedRoot 'library/md.c'),
    (Join-Path $MbedRoot 'library/sha256.c'),
    (Join-Path $TestSource '')
)) {
    if (-not (Test-Path -LiteralPath $Required -PathType Leaf)) {
        throw "Required file not found: $Required. Run Install-MbedTLS-3.6.8.ps1 first."
    }
}

if (-not (Get-Command $Gcc -ErrorAction SilentlyContinue)) {
    throw "GCC '$Gcc' not found. Add MinGW/MSYS2 GCC to PATH or pass -Gcc with its full path."
}
New-Item -ItemType Directory -Force -Path $BuildRoot | Out-Null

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
    $TestSource
) + $Wrappers + @('-o', $Exe)

& $Gcc @Arguments
if ($LASTEXITCODE -ne 0) {
    throw "GCC compile failed with exit code $LASTEXITCODE"
}
& $Exe
if ($LASTEXITCODE -ne 0) {
    throw "Mbed TLS HMAC known-answer test failed with exit code $LASTEXITCODE"
}
