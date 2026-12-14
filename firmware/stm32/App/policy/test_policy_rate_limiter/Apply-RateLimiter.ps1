[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectRoot
)

$ErrorActionPreference = 'Stop'
$ProjectRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
$PayloadRoot = $PSScriptRoot

$payloadFiles = @(
    @{ Source = '..\Inc\sx_rate_limiter.h'; Destination = 'App/policy/Inc/sx_rate_limiter.h' },
    @{ Source = '..\Src\sx_rate_limiter.c'; Destination = 'App/policy/Src/sx_rate_limiter.c' },
    @{ Source = 'test_rate_limiter.c'; Destination = 'tests/test_rate_limiter.c' }
)
foreach ($file in $payloadFiles) {
    $source = Join-Path -Path $PayloadRoot -ChildPath $file.Source
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) {
        throw "Patch payload file is missing: $source"
    }
}

$platformPath = Join-Path $ProjectRoot 'firmware/stm32/App/storage/Src/sx_platform_port_at24c256.c'
$platformHeaderPath = Join-Path $ProjectRoot 'firmware/stm32/App/storage/Inc/sx_platform_port_at24c256.h'
$runtimePath = Join-Path $ProjectRoot 'firmware/stm32/App/system/Src/sx_runtime.c'
$cprojectPath = Join-Path $ProjectRoot 'firmware/stm32/.cproject'
foreach ($target in @($platformPath, $platformHeaderPath, $runtimePath, $cprojectPath)) {
    if (-not (Test-Path -LiteralPath $target -PathType Leaf)) {
        throw "Expected project file was not found: $target"
    }
}

$platform = [System.IO.File]::ReadAllText($platformPath)
$platformHeader = [System.IO.File]::ReadAllText($platformHeaderPath)
$runtime = [System.IO.File]::ReadAllText($runtimePath)
$cproject = [System.IO.File]::ReadAllText($cprojectPath)

# If the integration edits are already present, finish installing any missing
# payload files instead of failing the original-baseline checks below.
$integratedCallbackPattern = '(?s)bool SX_Platform_AT24C256_RateLimitAllow\(void \*context, uint32_t now_ms,\s*uint16_t max_commands_per_second\)\s*\{\s*\(void\)context;\s*return sx_rate_limiter_allow\(&sx_rate_limiter, now_ms,\s*max_commands_per_second\);\s*\}'
$policyIncludeCount = [regex]::Matches($cproject, '(?m)value="\.\./App/policy/Inc"').Count
$alreadyIntegrated = ([regex]::IsMatch($platform, $integratedCallbackPattern) -and
    $platform.Contains('#include "sx_rate_limiter.h"') -and
    $platform.Contains('static sx_rate_limiter_t sx_rate_limiter;') -and
    $platform.Contains('sx_rate_limiter_init(&sx_rate_limiter);') -and
    $platformHeader.Contains('/* Bind EEPROM-backed sequence/policy stores; device-key retrieval remains deny-by-default. */') -and
    $runtime.Contains('Rate limiting now uses an in-memory token bucket.') -and
    $policyIncludeCount -eq 2)
if ($alreadyIntegrated) {
    $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    foreach ($file in $payloadFiles) {
        $source = Join-Path -Path $PayloadRoot -ChildPath $file.Source
        $destination = Join-Path (Join-Path $ProjectRoot 'firmware/stm32') $file.Destination
        $destinationDirectory = Split-Path -Parent $destination
        New-Item -ItemType Directory -Force -Path $destinationDirectory | Out-Null
        if ([System.IO.Path]::GetFullPath($source) -ne [System.IO.Path]::GetFullPath($destination)) {
            if (Test-Path -LiteralPath $destination -PathType Leaf) {
                Copy-Item -LiteralPath $destination -Destination ($destination + '.backup-rate-limiter-' + $stamp) -Force
            }
            Copy-Item -LiteralPath $source -Destination $destination -Force
        }
    }
    Write-Host 'Rate limiter integration was already applied; payload files are present.' -ForegroundColor Green
    exit 0
}

# Validate the expected baseline before writing anything. This prevents applying
# the patch over a materially different local version without review.
$includeAnchor = '#include "sx_persistence_at24c256.h"'
if ([regex]::Matches($platform, [regex]::Escape($includeAnchor)).Count -ne 1) {
    throw 'Unexpected sx_platform_port_at24c256.c: include anchor count is not 1.'
}
$storageAnchor = 'static bool sx_storage_initialized;'
if ([regex]::Matches($platform, [regex]::Escape($storageAnchor)).Count -ne 1) {
    throw 'Unexpected sx_platform_port_at24c256.c: storage state anchor count is not 1.'
}
$stubPattern = '(?s)static bool sx_rate_limit_not_configured\(void \*context, uint32_t now_ms,\s*uint16_t max_commands_per_second\)\s*\{.*?\r?\n\}'
if ([regex]::Matches($platform, $stubPattern).Count -ne 1) {
    throw 'Expected deny-by-default rate-limit stub was not found exactly once. No files changed.'
}
$callbackPattern = '(?s)bool SX_Platform_AT24C256_RateLimitAllow\(void \*context, uint32_t now_ms,\s*uint16_t max_commands_per_second\)\s*\{\s*return sx_rate_limit_not_configured\(context, now_ms,\s*max_commands_per_second\);\s*\}'
if ([regex]::Matches($platform, $callbackPattern).Count -ne 1) {
    throw 'Expected platform rate-limit callback was not found exactly once. No files changed.'
}
if ([regex]::Matches($platformHeader, [regex]::Escape('/* Bind EEPROM-backed inbound sequence/policy stores; key and rate-limit remain deny-by-default. */')).Count -ne 1) {
    throw 'Unexpected platform header comment. No files changed.'
}
if ([regex]::Matches($runtime, [regex]::Escape('The current v0.2 platform deliberately denies key retrieval and rate limiting.')).Count -ne 1) {
    throw 'Unexpected runtime comment. No files changed.'
}
$cprojectPattern = '(?m)^([ \t]*)<listOptionValue builtIn="false" value="\.\./App/storage/Inc"\s*/>\r?$'
if ([regex]::Matches($cproject, $cprojectPattern).Count -ne 2) {
    throw 'Expected two App/storage/Inc include-path entries (Debug and Release). No files changed.'
}

# Apply all text transformations in memory first.
$includeReplacement = $includeAnchor + "`r`n" + '#include "sx_rate_limiter.h"'
$platform = $platform.Replace($includeAnchor, $includeReplacement)
$platform = $platform.Replace($storageAnchor, $storageAnchor + "`r`nstatic sx_rate_limiter_t sx_rate_limiter;")
$platform = [regex]::Replace($platform, $stubPattern, '')
$initPattern = '(bool SX_Platform_AT24C256_Init\(I2C_HandleTypeDef \*i2c, uint8_t address_7bit\)\s*\{)'
if ([regex]::Matches($platform, $initPattern).Count -ne 1) {
    throw 'Could not locate platform init function exactly once. No files changed.'
}
$platform = [regex]::Replace($platform, $initPattern, '$1' + "`r`n    sx_rate_limiter_init(&sx_rate_limiter);")
$newCallback = @'
bool SX_Platform_AT24C256_RateLimitAllow(void *context, uint32_t now_ms,
                                         uint16_t max_commands_per_second)
{
    (void)context;
    return sx_rate_limiter_allow(&sx_rate_limiter, now_ms,
                                 max_commands_per_second);
}
'@
$platform = [regex]::Replace($platform, $callbackPattern, $newCallback.TrimEnd())

$oldHeaderComment = '/* Bind EEPROM-backed inbound sequence/policy stores; key and rate-limit remain deny-by-default. */'
$newHeaderComment = '/* Bind EEPROM-backed sequence/policy stores; device-key retrieval remains deny-by-default. */'
$platformHeader = $platformHeader.Replace($oldHeaderComment, $newHeaderComment)
$runtimeCommentPattern = '(?s)    /\*\s*\r?\n     \* The current v0\.2 platform deliberately denies key retrieval and rate limiting\.\s*\r?\n     \* Thus this runtime can bring up storage/UART but cannot authorize actuator commands\.\s*\r?\n     \*/'
if ([regex]::Matches($runtime, $runtimeCommentPattern).Count -ne 1) {
    throw 'Could not locate expected runtime comment block exactly once. No files changed.'
}
$newRuntimeComment = @'
    /*
     * Device-key retrieval remains deny-by-default until commissioning/key storage
     * is implemented. Rate limiting now uses an in-memory token bucket. Commands
     * still cannot be authorized without a provisioned device key and valid policy.
     */
'@
$runtime = [regex]::Replace($runtime, $runtimeCommentPattern, $newRuntimeComment.TrimEnd())
$cprojectReplacement = '$0' + "`r`n" + '$1<listOptionValue builtIn="false" value="../App/policy/Inc"/>'
$cproject = [regex]::Replace($cproject, $cprojectPattern, $cprojectReplacement)

# Back up every existing file before applying changes.
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
foreach ($target in @($platformPath, $platformHeaderPath, $runtimePath, $cprojectPath)) {
    Copy-Item -LiteralPath $target -Destination ($target + '.backup-rate-limiter-' + $stamp) -Force
}

# Copy the new module and regression test.
foreach ($file in $payloadFiles) {
    $destination = Join-Path (Join-Path $ProjectRoot 'firmware/stm32') $file.Destination
    $destinationDirectory = Split-Path -Parent $destination
    New-Item -ItemType Directory -Force -Path $destinationDirectory | Out-Null
    Copy-Item -LiteralPath (Join-Path -Path $PayloadRoot -ChildPath $file.Source) -Destination $destination -Force
}

$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllText($platformPath, $platform, $utf8NoBom)
[System.IO.File]::WriteAllText($platformHeaderPath, $platformHeader, $utf8NoBom)
[System.IO.File]::WriteAllText($runtimePath, $runtime, $utf8NoBom)
[System.IO.File]::WriteAllText($cprojectPath, $cproject, $utf8NoBom)

Write-Host 'Rate limiter module integrated.' -ForegroundColor Green
Write-Host 'Updated: App/policy, platform callback, runtime comment, Debug/Release include paths.'
Write-Host "Backups created with suffix: .backup-rate-limiter-$stamp"
Write-Host 'Next: run firmware/stm32/tests/run_host_tests.ps1, then Clean + Build Sentinel-X.'
Write-Host 'The output/actuator code and protocol contracts were not changed.'
