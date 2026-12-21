param(
    [Parameter(Mandatory = $true)]
    [string]$RepoRoot
)

$ErrorActionPreference = 'Stop'
$repo = (Resolve-Path $RepoRoot).Path
$packageRoot = Split-Path -Parent $PSScriptRoot
$source = Join-Path $packageRoot 'firmware\esp32\components\uart_bridge'
$destination = Join-Path $repo 'firmware\esp32\components\uart_bridge'
$testsSource = Join-Path $packageRoot 'firmware\esp32\tests'
$testsDestination = Join-Path $repo 'firmware\esp32\tests'

if (-not (Test-Path $source)) { throw "Package source not found: $source" }
New-Item -ItemType Directory -Force -Path $destination | Out-Null

Get-ChildItem -Path $source -Recurse -File | ForEach-Object {
    $relative = $_.FullName.Substring($source.Length).TrimStart('\')
    $target = Join-Path $destination $relative
    $targetDir = Split-Path -Parent $target
    New-Item -ItemType Directory -Force -Path $targetDir | Out-Null
    if (Test-Path $target) {
        $backup = "$target.gd8a.bak"
        Copy-Item -Path $target -Destination $backup -Force
        Write-Host "Backup: $backup"
    }
    Copy-Item -Path $_.FullName -Destination $target -Force
    Write-Host "Installed: $target"
}

if (Test-Path $testsSource) {
    New-Item -ItemType Directory -Force -Path $testsDestination | Out-Null
    Get-ChildItem -Path $testsSource -File | ForEach-Object {
        $target = Join-Path $testsDestination $_.Name
        if (Test-Path $target) {
            $backup = "$target.gd8a.bak"
            Copy-Item -Path $target -Destination $backup -Force
            Write-Host "Backup: $backup"
        }
        Copy-Item -Path $_.FullName -Destination $target -Force
        Write-Host "Installed test: $target"
    }
}

Write-Host 'GĐ8A UART Bridge Core installed. No STM32 files, key files, or .ioc files were modified.'
