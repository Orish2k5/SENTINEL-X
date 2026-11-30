[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$RepositoryPath
)

$ErrorActionPreference = 'Stop'
$packageRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$repoPath = (Resolve-Path -LiteralPath $RepositoryPath).Path
$gitRoot = (& git -C $repoPath rev-parse --show-toplevel 2>$null)
if ($LASTEXITCODE -ne 0) { throw 'RepositoryPath is not a Git worktree.' }
$gitRoot = (Resolve-Path -LiteralPath ($gitRoot -join '')).Path
if ($gitRoot -ne $repoPath) { throw "Pass the repository root. Git root is: $gitRoot" }
$branch = (& git -C $repoPath branch --show-current).Trim()
if ($branch -eq 'main') { throw 'Refusing to apply on main. Create a feature branch from develop first.' }
if ($branch -eq 'develop') { Write-Warning 'You are on develop. Recommended: create a feature branch first.' }

$src = Join-Path $packageRoot 'firmware/stm32'
$dst = Join-Path $repoPath 'firmware/stm32'
$required = @(
    'Core/Inc/sx_app_core.h',
    'Core/Inc/sx_board_config.h',
    'Core/Inc/sx_platform_port_at24c256.h',
    'Core/Inc/sx_stm32_adapter.h',
    'Core/Src/sx_app_core.c',
    'Core/Src/sx_platform_port_at24c256.c',
    'Core/Src/sx_stm32_adapter.c'
)
foreach ($relative in $required) {
    if (-not (Test-Path -LiteralPath (Join-Path $dst $relative) -PathType Leaf)) {
        throw "STM32 Core v0.2 prerequisite missing: $relative. Apply v0.2 before this add-on."
    }
}
New-Item -ItemType Directory -Force -Path (Join-Path $dst 'Core/Inc'), (Join-Path $dst 'Core/Src'), (Join-Path $dst 'examples'), (Join-Path $dst 'docs') | Out-Null
Copy-Item (Join-Path $src 'Core/Inc/sx_runtime.h') (Join-Path $dst 'Core/Inc') -Force
Copy-Item (Join-Path $src 'Core/Src/sx_runtime.c') (Join-Path $dst 'Core/Src') -Force
Copy-Item (Join-Path $src 'examples/CUBEIDE_MAIN_INSERTS.md') (Join-Path $dst 'examples') -Force
Get-ChildItem (Join-Path $src 'docs') -Filter '*.md' -File | Copy-Item -Destination (Join-Path $dst 'docs') -Force
& git -C $repoPath status --short -- firmware/stm32
Write-Host 'CubeIDE bring-up add-on copied. No .ioc or generated CubeMX files were modified.' -ForegroundColor Green
