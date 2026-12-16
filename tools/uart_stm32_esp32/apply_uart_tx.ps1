[CmdletBinding()]
param(
    [string]$RepoRoot
)

$ErrorActionPreference = 'Stop'

$packageRoot = $PSScriptRoot
$repoRoot = $null

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'Git was not found in PATH. Install Git for Windows first.'
}

if ([string]::IsNullOrWhiteSpace($RepoRoot)) {
    $repoRoot = (Resolve-Path -LiteralPath $packageRoot).Path
    while (-not (Test-Path -LiteralPath (Join-Path $repoRoot '.git'))) {
        $parent = Split-Path -Parent $repoRoot
        if ([string]::IsNullOrWhiteSpace($parent) -or $parent -eq $repoRoot) {
            throw "Could not find a Git repository above: $packageRoot"
        }
        $repoRoot = $parent
    }
} else {
    $repoRoot = (Resolve-Path -LiteralPath $RepoRoot).Path
}

function Invoke-GitText {
    param([string[]]$GitArgs)
    $output = & git -C $repoRoot @GitArgs
    if ($LASTEXITCODE -ne 0) {
        throw "Git command failed: git $($GitArgs -join ' ')"
    }
    return ($output | Out-String).Trim()
}

$topLevel = Invoke-GitText -GitArgs @('rev-parse', '--show-toplevel')
$repoRoot = (Resolve-Path -LiteralPath $topLevel).Path

$branch = Invoke-GitText -GitArgs @('branch', '--show-current')
if ($branch -ne 'develop') {
    throw "Expected branch 'develop', found '$branch'. Switch to develop and retry."
}

# Exact Git blob IDs from the source baseline used to prepare this package.
# The script stops rather than overwriting a locally modified or newer file.
$expectedBase = [ordered]@{
    'firmware/stm32/Core/Inc/sx_uart_frame.h' = '40641d7bb310f746a1130ca62b3f38c9a9aedb8d'
    'firmware/stm32/Core/Src/sx_uart_frame.c' = 'eecea12ecf458024997eb6e6299f051421ed0816'
    'firmware/stm32/BSP/nucleo-f411re/Inc/sx_stm32_adapter.h' = 'bc1d29e9f74d4d6383913856e331b215ed3b8f53'
    'firmware/stm32/BSP/nucleo-f411re/Src/sx_stm32_adapter.c' = '47a2c5447eccb56aa4c26e5c813fbee81d860371'
    'firmware/stm32/App/system/Inc/sx_runtime.h' = '6c3f75a96e33c445fbb1d695e6d88c81a8be9100'
    'firmware/stm32/App/system/Src/sx_runtime.c' = '5eaba3fdff95166413d98d57036bd8ebab631c9b'
    'firmware/stm32/Core/Src/main.c' = 'b84e61da55e3e6d7aaebf07cf6a2cbfcfdc59965'
    'firmware/stm32/tests/mock_hal/main.h' = '18883f5c6da32fba0dd453635f36a1dafe7d6f70'
}

$copyFiles = @(
    'firmware/stm32/Core/Inc/sx_uart_frame.h',
    'firmware/stm32/Core/Src/sx_uart_frame.c',
    'firmware/stm32/BSP/nucleo-f411re/Inc/sx_stm32_adapter.h',
    'firmware/stm32/BSP/nucleo-f411re/Src/sx_stm32_adapter.c',
    'firmware/stm32/App/system/Inc/sx_runtime.h',
    'firmware/stm32/App/system/Src/sx_runtime.c',
    'firmware/stm32/App/communication/Inc/sx_uart_tx_queue.h',
    'firmware/stm32/App/communication/Src/sx_uart_tx_queue.c',
    'firmware/stm32/App/communication/Inc/sx_message_id.h',
    'firmware/stm32/App/communication/Src/sx_message_id.c',
    'firmware/stm32/tests/test_uart_frame_encode.c',
    'firmware/stm32/tests/test_uart_tx_queue.c',
    'firmware/stm32/tests/test_message_id.c'
)

$checksumPath = Join-Path $packageRoot 'SHA256SUMS.txt'
if (-not (Test-Path -LiteralPath $checksumPath -PathType Leaf)) {
    throw "Package checksum manifest is missing: $checksumPath"
}
$packageHashes = @{}
foreach ($line in Get-Content -LiteralPath $checksumPath) {
    if ($line -match '^([0-9a-fA-F]{64})\s+\S+/(firmware/.+)$') {
        $packageHashes[$matches[2].Replace('/', '\')] = $matches[1].ToUpperInvariant()
    }
}

$payloadAlreadyInstalled = $true
foreach ($relative in $copyFiles) {
    $relativeWindows = $relative -replace '/', '\'
    $expectedHash = $packageHashes[$relativeWindows]
    if ([string]::IsNullOrWhiteSpace($expectedHash)) {
        throw "No package checksum is recorded for $relative"
    }
    $destination = Join-Path $repoRoot $relativeWindows
    if (-not (Test-Path -LiteralPath $destination -PathType Leaf) -or
        (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $expectedHash) {
        $payloadAlreadyInstalled = $false
    }

    $source = Join-Path $packageRoot $relativeWindows
    if (Test-Path -LiteralPath $source -PathType Leaf) {
        if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne $expectedHash) {
            throw "Package file checksum mismatch: $relative"
        }
    } elseif (-not $payloadAlreadyInstalled -and
              (-not (Test-Path -LiteralPath $destination -PathType Leaf) -or
               (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne $expectedHash)) {
        throw "Package source file is missing and target does not match the package: $relative"
    }
}

if ($payloadAlreadyInstalled) {
    Write-Host 'Package source files already match the recorded SHA-256 manifest; checking remaining hooks...'
} else {
    Write-Host 'Checking the SENTINEL-X source baseline...'
    foreach ($entry in $expectedBase.GetEnumerator()) {
        $relative = $entry.Key
        $fullPath = Join-Path $repoRoot ($relative -replace '/', '\')
        if (-not (Test-Path -LiteralPath $fullPath -PathType Leaf)) {
            throw "Required source file is missing: $relative"
        }
        $actual = & git -C $repoRoot hash-object "--path=$relative" $fullPath
        if ($LASTEXITCODE -ne 0) {
            throw "Could not calculate Git blob hash for $relative"
        }
        $actual = ($actual | Out-String).Trim().ToLowerInvariant()
        if ($actual -ne $entry.Value) {
            throw "Source mismatch at $relative. Expected $($entry.Value), found $actual. Do not force this package onto a different source revision."
        }
    }
}

# Prepare the two small edits in memory before touching the repository.
$mainRelative = 'firmware/stm32/Core/Src/main.c'
$mainPath = Join-Path $repoRoot ($mainRelative -replace '/', '\')
$mainText = [System.IO.File]::ReadAllText($mainPath)
$newline = if ($mainText.Contains("`r`n")) { "`r`n" } else { "`n" }
$rxMain = [regex]::new('void HAL_UART_RxCpltCallback\(UART_HandleTypeDef \*huart\)\r?\n\{\r?\n[ \t]*SX_STM32_UartRxCompleteCallback\(huart\);\r?\n\}\r?\n')
if ($rxMain.Matches($mainText).Count -ne 1) {
    throw 'Could not find exactly one expected HAL_UART_RxCpltCallback block in main.c.'
}
$txCallback = @(
    'void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)',
    '{',
    '  SX_STM32_UartTxCompleteCallback(huart);',
    '}',
    ''
) -join $newline
$txCallbackPattern = [regex]::new('void HAL_UART_TxCpltCallback\(UART_HandleTypeDef \*huart\)\r?\n\{\r?\n[ \t]*SX_STM32_UartTxCompleteCallback\(huart\);\r?\n\}\r?\n')
$txCallbackCount = $txCallbackPattern.Matches($mainText).Count
if ($txCallbackCount -gt 1) {
    throw 'main.c already contains multiple HAL_UART_TxCpltCallback blocks. Remove duplicates before retrying.'
} elseif ($txCallbackCount -eq 1) {
    $mainNew = $mainText
} else {
    $mainNew = $rxMain.Replace($mainText, [System.Text.RegularExpressions.MatchEvaluator]{
        param($match)
        return $match.Value + $newline + $txCallback
    }, 1)
}

$mockRelative = 'firmware/stm32/tests/mock_hal/main.h'
$mockPath = Join-Path $repoRoot ($mockRelative -replace '/', '\')
$mockText = [System.IO.File]::ReadAllText($mockPath)
$rxMock = [regex]::new('(?m)^HAL_StatusTypeDef HAL_UART_Receive_IT\(UART_HandleTypeDef \*h, uint8_t \*data, uint16_t size\);\r?$')
if ($rxMock.Matches($mockText).Count -ne 1) {
    throw 'Could not find exactly one expected HAL_UART_Receive_IT declaration in tests/mock_hal/main.h.'
}
$txPrototype = 'HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *h, uint8_t *data, uint16_t size);'
$mockNew = $rxMock.Replace($mockText, [System.Text.RegularExpressions.MatchEvaluator]{
    param($match)
    return $match.Value + $newline + $txPrototype
}, 1)

# New test/source paths may already exist only if they are byte-identical.
$newFiles = @(
    'firmware/stm32/App/communication/Inc/sx_uart_tx_queue.h',
    'firmware/stm32/App/communication/Src/sx_uart_tx_queue.c',
    'firmware/stm32/App/communication/Inc/sx_message_id.h',
    'firmware/stm32/App/communication/Src/sx_message_id.c',
    'firmware/stm32/tests/test_uart_frame_encode.c',
    'firmware/stm32/tests/test_uart_tx_queue.c',
    'firmware/stm32/tests/test_message_id.c'
)
foreach ($relative in $newFiles) {
    $destination = Join-Path $repoRoot ($relative -replace '/', '\')
    if (Test-Path -LiteralPath $destination -PathType Leaf) {
        $source = Join-Path $packageRoot ($relative -replace '/', '\')
        if (Test-Path -LiteralPath $source -PathType Leaf) {
            $sourceHash = (Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash
        } else {
            $sourceHash = $packageHashes[($relative -replace '/', '\')]
        }
        $existingHash = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash
        if ($sourceHash -ne $existingHash) {
            throw "A different local file already exists at $relative. Resolve it manually; no files were changed."
        }
    }
}

$allTargets = @($copyFiles + $mainRelative + $mockRelative | Select-Object -Unique)
$backupRoot = Join-Path $env:TEMP ('SENTINELX_GD7C_backup_' + (Get-Date -Format 'yyyyMMdd_HHmmss_fff'))
$createdFiles = [System.Collections.Generic.List[string]]::new()
$backedUpFiles = [System.Collections.Generic.List[string]]::new()

try {
    foreach ($relative in $allTargets) {
        $destination = Join-Path $repoRoot ($relative -replace '/', '\')
        if (Test-Path -LiteralPath $destination -PathType Leaf) {
            $backupPath = Join-Path $backupRoot ($relative -replace '/', '\')
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $backupPath) | Out-Null
            Copy-Item -LiteralPath $destination -Destination $backupPath -Force
            $backedUpFiles.Add($relative)
        } else {
            $createdFiles.Add($relative)
        }
    }

    foreach ($relative in $copyFiles) {
        $source = Join-Path $packageRoot ($relative -replace '/', '\')
        $destination = Join-Path $repoRoot ($relative -replace '/', '\')
        if (Test-Path -LiteralPath $source -PathType Leaf) {
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null
            Copy-Item -LiteralPath $source -Destination $destination -Force
        } elseif ((Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash -ne
                  $packageHashes[($relative -replace '/', '\')]) {
            throw "No source payload is available to install $relative"
        }
    }
    [System.IO.File]::WriteAllText($mainPath, $mainNew, [System.Text.UTF8Encoding]::new($false))
    [System.IO.File]::WriteAllText($mockPath, $mockNew, [System.Text.UTF8Encoding]::new($false))

    Write-Host 'GĐ7C source files installed successfully.' -ForegroundColor Green
    Write-Host "Backup of replaced files: $backupRoot"
    Write-Host 'No Device Key or provisioning secret was generated or modified.'
}
catch {
    Write-Warning 'Installation failed. Restoring the original files...'
    foreach ($relative in $backedUpFiles) {
        $backupPath = Join-Path $backupRoot ($relative -replace '/', '\')
        $destination = Join-Path $repoRoot ($relative -replace '/', '\')
        if (Test-Path -LiteralPath $backupPath -PathType Leaf) {
            New-Item -ItemType Directory -Force -Path (Split-Path -Parent $destination) | Out-Null
            Copy-Item -LiteralPath $backupPath -Destination $destination -Force
        }
    }
    foreach ($relative in $createdFiles) {
        $destination = Join-Path $repoRoot ($relative -replace '/', '\')
        if (Test-Path -LiteralPath $destination -PathType Leaf) {
            Remove-Item -LiteralPath $destination -Force
        }
    }
    throw
}
