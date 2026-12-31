param(
    [switch]$SkipBuild,
    [switch]$Reconfigure,
    [switch]$RegenerateArt
)

$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$DistDir = Join-Path $RepoRoot 'dist'
$ReleaseDir = Join-Path $RepoRoot 'release'
$VersionFile = Join-Path $RepoRoot 'VERSION'
$NsiScript = Join-Path $RepoRoot 'packaging\windows\aurapin-installer.nsi'
$AssetDir = Join-Path $RepoRoot 'packaging\windows\assets'
$WelcomeBmp = Join-Path $AssetDir 'welcome.bmp'
$HeaderBmp = Join-Path $AssetDir 'header.bmp'
$Makensis = if ($env:AURAPIN_MAKENSIS) {
    $env:AURAPIN_MAKENSIS
} elseif (Get-Command makensis.exe -ErrorAction SilentlyContinue) {
    (Get-Command makensis.exe).Source
} else {
    'E:\tools\nsis\makensis.exe'
}

if (-not (Test-Path $VersionFile)) {
    throw "Missing VERSION file: $VersionFile"
}
$AppVersion = (Get-Content -Path $VersionFile -Raw).Trim()
if ($AppVersion -notmatch '^\d+\.\d+\.\d+$') {
    throw "Invalid VERSION format '$AppVersion'; expected X.Y.Z"
}

if (-not (Test-Path $Makensis)) {
    throw "Missing NSIS compiler: $Makensis"
}
if (-not (Test-Path $NsiScript)) {
    throw "Missing NSIS script: $NsiScript"
}

if ($RegenerateArt -or -not (Test-Path $WelcomeBmp) -or -not (Test-Path $HeaderBmp)) {
    Write-Host '==> Generating AuraPin installer Liquid Glass artwork assets...'
    $QtPrefix = if ($env:AURAPIN_QT_PREFIX) { $env:AURAPIN_QT_PREFIX } elseif ($env:QT_PREFIX) { $env:QT_PREFIX } else { 'E:\tools\Qt\6.9.3\msvc2022_64' }
    $MsvcSetup = if ($env:AURAPIN_MSVC_SETUP) { $env:AURAPIN_MSVC_SETUP } else { 'E:\tools\msvc\setup_x64.bat' }
    $ToolsBuild = Join-Path $RepoRoot 'build\tools'
    New-Item -ItemType Directory -Force -Path $ToolsBuild | Out-Null

    if (Test-Path $MsvcSetup) {
        $envLines = cmd /c "`"$MsvcSetup`" >nul && set"
        foreach ($line in $envLines) {
            $idx = $line.IndexOf('=')
            if ($idx -gt 0) {
                [System.Environment]::SetEnvironmentVariable(
                    $line.Substring(0, $idx),
                    $line.Substring($idx + 1),
                    'Process'
                )
            }
        }
    }
    $env:PATH = "$QtPrefix\bin;$env:PATH"

    $artExe = Join-Path $ToolsBuild 'render-installer-art.exe'
    & cl.exe /nologo /EHsc /std:c++20 /Zc:__cplusplus /permissive- /O2 /MD /utf-8 /DQT_GUI_LIB `
        "/I$QtPrefix\include" `
        "/I$QtPrefix\include\QtCore" `
        "/I$QtPrefix\include\QtGui" `
        "/I$QtPrefix\include\QtSvg" `
        (Join-Path $PSScriptRoot 'render-installer-art.cpp') `
        "/Fe:$artExe" `
        "/Fo:$ToolsBuild\\" `
        /link "/LIBPATH:$QtPrefix\lib" Qt6Core.lib Qt6Gui.lib Qt6Svg.lib
    if ($LASTEXITCODE -ne 0) {
        throw "render-installer-art compile failed (exit $LASTEXITCODE)"
    }
    & $artExe $RepoRoot
    if ($LASTEXITCODE -ne 0) {
        throw "render-installer-art failed (exit $LASTEXITCODE)"
    }
}

if (-not $SkipBuild) {
    $buildScript = Join-Path $PSScriptRoot 'build-release.ps1'
    if ($Reconfigure) {
        & $buildScript -Reconfigure
    } else {
        & $buildScript
    }
    if ($LASTEXITCODE -ne 0) {
        throw "Release build failed (exit $LASTEXITCODE)"
    }
}

$mainExe = Join-Path $DistDir 'AuraPin.exe'
if (-not (Test-Path $mainExe)) {
    throw "Missing dist\AuraPin.exe; run build-release.ps1 first"
}

New-Item -ItemType Directory -Force -Path $ReleaseDir | Out-Null

# 扫描 dist/ 生成白名单精准卸载清单，防止卸载时误删用户文件
$NsisBuildDir = Join-Path $RepoRoot 'build\nsis'
New-Item -ItemType Directory -Force -Path $NsisBuildDir | Out-Null
$UninstallManifest = Join-Path $NsisBuildDir 'uninstall-manifest.nsh'
$distRootNorm = [System.IO.Path]::GetFullPath($DistDir).TrimEnd('\', '/')

$manifestLines = [System.Collections.Generic.List[string]]::new()
$manifestLines.Add('; Auto-generated whitelist uninstall manifest for AuraPin')
$distFiles = Get-ChildItem -Path $DistDir -File -Recurse | Sort-Object FullName
foreach ($f in $distFiles) {
    $rel = $f.FullName.Substring($distRootNorm.Length).TrimStart('\', '/')
    $manifestLines.Add(('Delete "$INSTDIR\{0}"' -f $rel))
}
$distDirs = Get-ChildItem -Path $DistDir -Directory -Recurse | Sort-Object -Property @{
    Expression = {
        $rel = $_.FullName.Substring($distRootNorm.Length).TrimStart('\', '/')
        ($rel.Split('\').Count)
    }; Descending = $true
}, @{
    Expression = { $_.FullName.Length }; Descending = $true
}
foreach ($d in $distDirs) {
    $rel = $d.FullName.Substring($distRootNorm.Length).TrimStart('\', '/')
    $manifestLines.Add(('RMDir "$INSTDIR\{0}"' -f $rel))
}
$utf8NoBom = New-Object System.Text.UTF8Encoding($false)
[System.IO.File]::WriteAllLines($UninstallManifest, $manifestLines, $utf8NoBom)
Write-Host ("==> Generated whitelist uninstall manifest ({0} files, {1} subdirs)" -f $distFiles.Count, $distDirs.Count)

Write-Host ("==> Building single-file installer AuraPin-Setup-{0}.exe via NSIS..." -f $AppVersion)
& $Makensis /INPUTCHARSET UTF8 "/DAPP_VERSION=$AppVersion" "/DUNINSTALL_MANIFEST=$UninstallManifest" /V2 $NsiScript
if ($LASTEXITCODE -ne 0) {
    throw "makensis failed (exit $LASTEXITCODE)"
}

$setupExe = Join-Path $ReleaseDir ("AuraPin-Setup-{0}.exe" -f $AppVersion)
if (-not (Test-Path $setupExe)) {
    throw "Expected installer not produced: $setupExe"
}

$info = Get-Item $setupExe
$hash = (Get-FileHash -Path $setupExe -Algorithm SHA256).Hash
$sumFile = Join-Path $ReleaseDir 'SHA256SUMS.txt'
$allInstallers = Get-ChildItem -Path $ReleaseDir -Filter 'AuraPin-Setup-*.exe' | Sort-Object Name
$sumLines = foreach ($item in $allInstallers) {
    $h = (Get-FileHash -Path $item.FullName -Algorithm SHA256).Hash.ToLowerInvariant()
    "{0}  {1}" -f $h, $item.Name
}
$sumLines | Set-Content -Path $sumFile -Encoding ASCII
Write-Host ("==> Installer ready: {0} ({1:N2} MB)" -f $info.FullName, ($info.Length / 1MB))
Write-Host ("==> SHA256: {0}" -f $hash)
Write-Host ("==> Preserved {0} release package(s) in {1}" -f $allInstallers.Count, $ReleaseDir)
