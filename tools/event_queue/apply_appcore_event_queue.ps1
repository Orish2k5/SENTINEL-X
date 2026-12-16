$ErrorActionPreference = 'Stop'

$packageDir = $PSScriptRoot
$patchFile = Join-Path $packageDir 'appcore_event_queue.patch'
$repoRoot = (Resolve-Path $packageDir).Path
while (-not (Test-Path -LiteralPath (Join-Path $repoRoot '.git'))) {
    $parent = Split-Path -Parent $repoRoot
    if ([string]::IsNullOrWhiteSpace($parent) -or $parent -eq $repoRoot) {
        throw "Could not find a Git repository above: $packageDir"
    }
    $repoRoot = $parent
}

if (-not (Get-Command git -ErrorAction SilentlyContinue)) {
    throw 'Git was not found in PATH. Install Git for Windows and retry.'
}
if (-not (Test-Path -LiteralPath $patchFile -PathType Leaf)) {
    throw "Patch file was not found: $patchFile"
}

$branch = (& git -C $repoRoot branch --show-current).Trim()
if ($LASTEXITCODE -ne 0) {
    throw 'Could not determine the current Git branch.'
}
if ($branch -ne 'develop') {
    throw "Expected branch 'develop', found '$branch'. Switch to develop before applying this patch."
}

Write-Host 'Checking appcore event queue patch...'
& git -C $repoRoot apply --check $patchFile
if ($LASTEXITCODE -ne 0) {
    throw 'Patch check failed. No files were changed by this script. Inspect your local source/version; do not force the patch.'
}

Write-Host 'Applying appcore event queue patch...'
& git -C $repoRoot apply $patchFile
if ($LASTEXITCODE -ne 0) {
    throw 'Patch application failed. Inspect Git status before retrying.'
}

Write-Host 'Appcore event queue patch applied successfully.' -ForegroundColor Green
