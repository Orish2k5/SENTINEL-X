$ErrorActionPreference = 'Stop'

$packageDir = $PSScriptRoot
$repoRoot = (Resolve-Path (Join-Path $packageDir '../..')).Path
$patchFile = Join-Path $packageDir 'key_provider_integration.patch'

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'Git was not found in PATH. Install Git for Windows or run git apply manually.'
}
if (-not (Test-Path (Join-Path $repoRoot '.git'))) {
    throw "Could not find a Git repository at: $repoRoot"
}

Write-Host 'Checking integration patch...'
& git -C $repoRoot apply --check $patchFile
if ($LASTEXITCODE -ne 0) {
    throw 'Patch check failed. Do not force it; inspect your local changes and branch version.'
}

Write-Host 'Applying integration patch...'
& git -C $repoRoot apply $patchFile
if ($LASTEXITCODE -ne 0) {
    throw 'Patch application failed.'
}

Write-Host 'Integration patch applied successfully.' -ForegroundColor Green
