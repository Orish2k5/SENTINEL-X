[CmdletBinding()]
param(
    [Parameter(Mandatory = $true)]
    [string]$ProjectRoot,

    [string]$ArchivePath,

    [switch]$SkipCProjectUpdate
)

$ErrorActionPreference = 'Stop'
$Version = '3.6.8'
$Tag = 'mbedtls-3.6.8'
$ArchiveName = 'mbedtls-3.6.8.tar.bz2'
$ArchiveUrl = 'https://github.com/Mbed-TLS/mbedtls/releases/download/mbedtls-3.6.8/mbedtls-3.6.8.tar.bz2'
$ExpectedSha256 = 'bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b'

$ProjectRoot = (Resolve-Path -LiteralPath $ProjectRoot).Path
$Stm32Root = Join-Path $ProjectRoot 'firmware/stm32'
$CProjectPath = Join-Path $Stm32Root '.cproject'
$TargetRoot = Join-Path $Stm32Root 'Middlewares/mbedtls'

if (-not (Test-Path -LiteralPath $CProjectPath -PathType Leaf)) {
    throw "Cannot find '$CProjectPath'. ProjectRoot must be the SENTINEL-X repository root."
}
if (-not (Test-Path -LiteralPath (Join-Path $Stm32Root 'Sentinel-X.ioc') -PathType Leaf)) {
    throw "Cannot find Sentinel-X.ioc under '$Stm32Root'."
}

$TarCommand = Get-Command 'tar.exe' -ErrorAction SilentlyContinue
if (-not $TarCommand) {
    throw 'tar.exe was not found. Install a Windows tar utility or use Windows 10/11 built-in tar.exe.'
}

$WorkRoot = Join-Path $env:TEMP 'SENTINEL-X-MbedTLS-3.6.8'
$ExtractRoot = Join-Path $WorkRoot 'extract'
New-Item -ItemType Directory -Force -Path $WorkRoot | Out-Null
if (Test-Path -LiteralPath $ExtractRoot) {
    Remove-Item -LiteralPath $ExtractRoot -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $ExtractRoot | Out-Null

if ([string]::IsNullOrWhiteSpace($ArchivePath)) {
    $ArchivePath = Join-Path $WorkRoot $ArchiveName
    Write-Host "Downloading official Mbed TLS $Version release..." -ForegroundColor Cyan
    try {
        Invoke-WebRequest -Uri $ArchiveUrl -OutFile $ArchivePath
    }
    catch {
        throw "Download failed. Download '$ArchiveUrl' manually and rerun with -ArchivePath <file>. Details: $($_.Exception.Message)"
    }
}
else {
    $ArchivePath = (Resolve-Path -LiteralPath $ArchivePath).Path
}

if (-not (Test-Path -LiteralPath $ArchivePath -PathType Leaf)) {
    throw "Archive not found: $ArchivePath"
}

$ActualSha256 = (Get-FileHash -LiteralPath $ArchivePath -Algorithm SHA256).Hash.ToLowerInvariant()
if ($ActualSha256 -ne $ExpectedSha256) {
    throw "SHA-256 mismatch. Expected $ExpectedSha256, got $ActualSha256. The archive will NOT be extracted."
}
Write-Host "SHA-256 verified: $ActualSha256" -ForegroundColor Green

Write-Host 'Extracting official source archive...' -ForegroundColor Cyan
& $TarCommand.Source -xjf $ArchivePath -C $ExtractRoot
if ($LASTEXITCODE -ne 0) {
    throw "tar.exe failed with exit code $LASTEXITCODE"
}

$SourceRoot = Get-ChildItem -LiteralPath $ExtractRoot -Directory -Recurse | Where-Object {
    (Test-Path -LiteralPath (Join-Path $_.FullName 'include/mbedtls/md.h')) -and
    (Test-Path -LiteralPath (Join-Path $_.FullName 'library/md.c')) -and
    (Test-Path -LiteralPath (Join-Path $_.FullName 'library/sha256.c'))
} | Select-Object -First 1 -ExpandProperty FullName

if (-not $SourceRoot) {
    throw 'The extracted archive does not contain the expected Mbed TLS include/ and library/ tree.'
}

if (Test-Path -LiteralPath $TargetRoot) {
    $Stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
    $BackupPath = "$TargetRoot.backup-$Stamp"
    Move-Item -LiteralPath $TargetRoot -Destination $BackupPath
    Write-Host "Existing Mbed TLS folder backed up to: $BackupPath" -ForegroundColor Yellow
}
New-Item -ItemType Directory -Force -Path $TargetRoot | Out-Null
Get-ChildItem -LiteralPath $SourceRoot -Force | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination $TargetRoot -Recurse -Force
}

$PackageRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$PackageStm32 = Join-Path $PackageRoot 'STM32'
$IncludeMbedTls = Join-Path $TargetRoot 'include/mbedtls'
$WrapperTarget = Join-Path $TargetRoot 'STM32'
New-Item -ItemType Directory -Force -Path $IncludeMbedTls | Out-Null
New-Item -ItemType Directory -Force -Path $WrapperTarget | Out-Null
Copy-Item -LiteralPath (Join-Path $PackageStm32 'sx_mbedtls_config.h') -Destination (Join-Path $IncludeMbedTls 'sx_mbedtls_config.h') -Force
Get-ChildItem -LiteralPath $PackageStm32 -Filter '*.c' -File | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination $WrapperTarget -Force
}
Set-Content -LiteralPath (Join-Path $TargetRoot '.sentinelx-version') -Value "Mbed TLS $Version`nTag: $Tag`nSHA256: $ExpectedSha256" -Encoding ASCII

$RequiredFiles = @(
    'include/mbedtls/md.h',
    'include/mbedtls/sha256.h',
    'include/mbedtls/sx_mbedtls_config.h',
    'library/md.c',
    'library/sha256.c',
    'library/platform.c',
    'library/platform_util.c',
    'library/common.h',
    'library/alignment.h',
    'STM32/sx_mbedtls_md.c',
    'STM32/sx_mbedtls_sha256.c',
    'STM32/sx_mbedtls_platform.c',
    'STM32/sx_mbedtls_platform_util.c',
    'LICENSE'
)
$Missing = @($RequiredFiles | Where-Object { -not (Test-Path -LiteralPath (Join-Path $TargetRoot $_) -PathType Leaf) })
if ($Missing.Count -gt 0) {
    throw "Installation verification failed. Missing files: $($Missing -join ', ')"
}

if (-not $SkipCProjectUpdate) {
    $CProjectBackup = "$CProjectPath.backup-$(Get-Date -Format 'yyyyMMdd-HHmmss')"
    Copy-Item -LiteralPath $CProjectPath -Destination $CProjectBackup -Force

    $Xml = New-Object System.Xml.XmlDocument
    $Xml.PreserveWhitespace = $true
    $Xml.Load($CProjectPath)

    $ConfigNodes = $Xml.SelectNodes("//cconfiguration/storageModule[@moduleId='cdtBuildSystem']/configuration")
    if (-not $ConfigNodes -or $ConfigNodes.Count -eq 0) {
        throw 'Could not locate Debug/Release configuration nodes in .cproject. Source has been installed; .cproject was backed up.'
    }

    foreach ($Config in $ConfigNodes) {
        $Compiler = $Config.SelectSingleNode(".//tool[@superClass='com.st.stm32cube.ide.mcu.gnu.managedbuild.tool.c.compiler']")
        if (-not $Compiler) { continue }

        $IncludeOption = $Compiler.SelectSingleNode("./option[@superClass='com.st.stm32cube.ide.mcu.gnu.managedbuild.tool.c.compiler.option.includepaths']")
        if ($IncludeOption) {
            foreach ($IncludePath in @('../Middlewares/mbedtls/include', '../Middlewares/mbedtls/library')) {
                $Found = $false
                foreach ($Item in $IncludeOption.SelectNodes('./listOptionValue')) {
                    if ($Item.GetAttribute('value') -eq $IncludePath) { $Found = $true; break }
                }
                if (-not $Found) {
                    $Node = $Xml.CreateElement('listOptionValue')
                    $Node.SetAttribute('builtIn', 'false')
                    $Node.SetAttribute('value', $IncludePath)
                    [void]$IncludeOption.AppendChild($Node)
                }
            }
        }
        else {
            throw "Include Paths option not found in configuration '$($Config.GetAttribute('name'))'."
        }

        $DefineOption = $Compiler.SelectSingleNode("./option[@superClass='com.st.stm32cube.ide.mcu.gnu.managedbuild.tool.c.compiler.option.definedsymbols']")
        if ($DefineOption) {
            $DefineValue = 'MBEDTLS_CONFIG_FILE=\"mbedtls/sx_mbedtls_config.h\"'
            $FoundDefine = $false
            foreach ($Item in $DefineOption.SelectNodes('./listOptionValue')) {
                if ($Item.GetAttribute('value') -eq $DefineValue) { $FoundDefine = $true; break }
            }
            if (-not $FoundDefine) {
                $Node = $Xml.CreateElement('listOptionValue')
                $Node.SetAttribute('builtIn', 'false')
                $Node.SetAttribute('value', $DefineValue)
                [void]$DefineOption.AppendChild($Node)
            }
        }
        else {
            throw "Defined Symbols option not found in configuration '$($Config.GetAttribute('name'))'."
        }

        $SourceEntries = $Config.SelectSingleNode('./sourceEntries')
        if (-not $SourceEntries) {
            throw "Source Entries not found in configuration '$($Config.GetAttribute('name'))'."
        }
        $SourceName = 'Middlewares/mbedtls/STM32'
        $HasSource = $false
        foreach ($Entry in $SourceEntries.SelectNodes('./entry')) {
            if ($Entry.GetAttribute('name') -eq $SourceName) { $HasSource = $true; break }
        }
        if (-not $HasSource) {
            $Entry = $Xml.CreateElement('entry')
            $Entry.SetAttribute('flags', 'VALUE_WORKSPACE_PATH|RESOLVED')
            $Entry.SetAttribute('kind', 'sourcePath')
            $Entry.SetAttribute('name', $SourceName)
            [void]$SourceEntries.AppendChild($Entry)
        }
    }

    $Settings = New-Object System.Xml.XmlWriterSettings
    $Settings.Encoding = New-Object System.Text.UTF8Encoding($false)
    $Settings.Indent = $true
    $Writer = [System.Xml.XmlWriter]::Create($CProjectPath, $Settings)
    try { $Xml.Save($Writer) } finally { $Writer.Dispose() }
    Write-Host "Updated .cproject; backup: $CProjectBackup" -ForegroundColor Green
}

Write-Host ''
Write-Host "Mbed TLS $Version installed and file-verified at:" -ForegroundColor Green
Write-Host $TargetRoot
Write-Host 'Next: refresh the CubeIDE project, Clean, Build, then run the HMAC test vector.' -ForegroundColor Cyan
Write-Host 'The script does not alter tests/mock_hal/mbedtls/md.h.' -ForegroundColor Gray
