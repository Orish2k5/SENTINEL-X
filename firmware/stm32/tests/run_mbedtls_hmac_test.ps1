
$ErrorActionPreference = 'Stop'

$testDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$stm32Dir = (Resolve-Path (Join-Path $testDir '..')).Path

$mbedtlsDir = Join-Path $stm32Dir 'Middlewares/mbedtls'
$buildDir = Join-Path $testDir '.build'

$gcc = if ($env:SX_GCC) { $env:SX_GCC } else { 'gcc' }

if (-not (Get-Command $gcc -ErrorAction SilentlyContinue)) {
    throw "GCC '$gcc' not found. Add GCC to PATH or set SX_GCC."
}

New-Item -ItemType Directory -Force -Path $buildDir | Out-Null

$cryptoSource = Join-Path $stm32Dir `
    'App/security/Src/sx_crypto_mbedtls.c'

$mbedtlsSources = @(
    (Join-Path $mbedtlsDir 'STM32/sx_mbedtls_md.c'),
    (Join-Path $mbedtlsDir 'STM32/sx_mbedtls_sha256.c'),
    (Join-Path $mbedtlsDir 'STM32/sx_mbedtls_platform.c'),
    (Join-Path $mbedtlsDir 'STM32/sx_mbedtls_platform_util.c')
)

$testSource = Join-Path $testDir 'mbedtls_test/mbedtls_hmac_api_test.c'
$testConfig = Join-Path $testDir 'mbedtls_test/mbedtls_test_config.h'

$includeFlags = @(
    "-I$(Join-Path $stm32Dir 'App/security/Inc')",
    "-I$(Join-Path $mbedtlsDir 'include')",
    "-I$(Join-Path $mbedtlsDir 'library')"
)

$requiredFiles = @(
    $cryptoSource,
    $testSource,
    $testConfig
) + $mbedtlsSources

foreach ($file in $requiredFiles) {
    if (-not (Test-Path $file)) {
        throw "Required source file not found: $file"
    }
}

$exe = Join-Path $buildDir 'mbedtls_hmac_api_test.exe'

$compilerFlags = @(
    '-std=c11',
    '-Wall',
    '-Wextra'
)

Write-Host "Building Mbed TLS HMAC API test..."

& $gcc @compilerFlags `
    -include $testConfig `
    @includeFlags `
    $cryptoSource `
    @mbedtlsSources `
    $testSource `
    -o $exe

if ($LASTEXITCODE -ne 0) {
    throw "HMAC test compilation failed."
}

Write-Host "`nRunning HMAC API tests..."
& $exe

if ($LASTEXITCODE -ne 0) {
    throw "HMAC API tests failed."
}

Write-Host "`nAll Mbed TLS HMAC API tests passed." `
    -ForegroundColor Green
