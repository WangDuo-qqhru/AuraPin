param(
    [switch]$Reconfigure,
    [switch]$BundleAllOcrModels
)

$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RepoRoot 'build'
$DistDir = Join-Path $RepoRoot 'dist'

$QtPrefix = $null
foreach ($candidate in @($env:AURAPIN_QT_PREFIX, $env:QT_ROOT_DIR, $env:QT_PREFIX)) {
    if (-not [string]::IsNullOrWhiteSpace($candidate)) {
        $QtPrefix = $candidate.Trim().TrimEnd('\', '/')
        break
    }
}
if (-not $QtPrefix) {
    $qmakeCmd = Get-Command qmake.exe -ErrorAction SilentlyContinue
    if (-not $qmakeCmd) { $qmakeCmd = Get-Command windeployqt.exe -ErrorAction SilentlyContinue }
    if ($qmakeCmd) {
        $QtPrefix = Split-Path -Parent (Split-Path -Parent $qmakeCmd.Source)
    } else {
        $QtPrefix = 'E:\tools\Qt\6.9.3\msvc2022_64'
    }
}
Write-Host "==> Using Qt prefix: $QtPrefix"

$MsvcSetup = if ($env:AURAPIN_MSVC_SETUP) { $env:AURAPIN_MSVC_SETUP } else { 'E:\tools\msvc\setup_x64.bat' }

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    if (Test-Path $MsvcSetup) {
        Write-Host '==> Loading MSVC + Win11 SDK environment...'
        $envLines = & cmd.exe /d /s /c "call `"$MsvcSetup`" >nul && set"
        if ($LASTEXITCODE -ne 0) {
            throw "Failed to load $MsvcSetup (exit $LASTEXITCODE)"
        }
        foreach ($line in $envLines) {
            $idx = $line.IndexOf('=')
            if ($idx -gt 0) {
                $name = $line.Substring(0, $idx)
                $val = $line.Substring($idx + 1)
                [System.Environment]::SetEnvironmentVariable($name, $val, 'Process')
            }
        }
    } else {
        throw "MSVC compiler (cl.exe) not found. Set AURAPIN_MSVC_SETUP or run inside ilammy/msvc-dev-cmd / VS Developer shell."
    }
}

$extraPaths = @(
    $env:AURAPIN_CMAKE_BIN,
    $env:AURAPIN_NINJA_BIN,
    'E:\tools\cmake\bin',
    'E:\tools\ninja',
    "$QtPrefix\bin"
) | Where-Object { $_ -and (Test-Path $_) }
if ($extraPaths.Count -gt 0) {
    $env:PATH = (($extraPaths -join ';') + ';' + $env:PATH)
}

$cacheFile = Join-Path $BuildDir 'CMakeCache.txt'
if ($Reconfigure -or -not (Test-Path $cacheFile)) {
    Write-Host '==> Configuring CMake (Release / Ninja)...'
    if (Test-Path $cacheFile) {
        Remove-Item $cacheFile -Force
    }
    $cmakeArgs = @(
        '-S', $RepoRoot,
        '-B', $BuildDir,
        '-G', 'Ninja',
        '-DCMAKE_BUILD_TYPE=Release',
        "-DCMAKE_PREFIX_PATH=$QtPrefix",
        '-DCMAKE_POLICY_VERSION_MINIMUM=3.5',
        '-DDISABLE_UPDATE_CHECKER=ON',
        '-DENABLE_IMGUR=OFF',
        '-DENABLE_OPENSSL=OFF'
    )
    & cmake @cmakeArgs
    if ($LASTEXITCODE -ne 0) {
        throw "CMake configure failed (exit $LASTEXITCODE)"
    }
}

Write-Host '==> Building Release targets...'
& cmake --build $BuildDir --config Release
if ($LASTEXITCODE -ne 0) {
    throw "CMake build failed (exit $LASTEXITCODE)"
}

Write-Host '==> Deploying standalone package to dist/...'
$runningDistProcs = Get-Process -ErrorAction SilentlyContinue | Where-Object {
    $_.Path -and $_.Path.StartsWith($DistDir, [System.StringComparison]::OrdinalIgnoreCase)
}
if ($runningDistProcs) {
    Write-Host "==> Stopping running dist processes before refresh: $($runningDistProcs.ProcessName -join ', ')"
    $runningDistProcs | Stop-Process -Force
    Start-Sleep -Milliseconds 400
}
if (Test-Path $DistDir) {
    Remove-Item $DistDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $DistDir | Out-Null

$flameshotExe = Join-Path $BuildDir 'src\AuraPin.exe'
$flameshotCliExe = Join-Path $BuildDir 'src\AuraPin-cli.exe'
if (-not (Test-Path $flameshotExe)) {
    throw "Build output missing: $flameshotExe"
}
Copy-Item $flameshotExe $DistDir -Force
if (Test-Path $flameshotCliExe) {
    Copy-Item $flameshotCliExe $DistDir -Force
}

$windeployStuff = Join-Path $BuildDir 'windeployqt_stuff'
if (Test-Path $windeployStuff) {
    Copy-Item "$windeployStuff\*" $DistDir -Recurse -Force
} else {
    & "$QtPrefix\bin\windeployqt.exe" --release --no-translations --compiler-runtime --no-system-d3d-compiler --no-opengl-sw --no-quick-import --dir $DistDir (Join-Path $DistDir 'AuraPin.exe')
    if ($LASTEXITCODE -ne 0) {
        throw "windeployqt failed (exit $LASTEXITCODE)"
    }
}

# 瘦身清理：移除 Qt Widgets 桌面应用用不到的软件 OpenGL/D3D 编译器、网络探针与冷门格式插件
foreach ($unusedDll in @('opengl32sw.dll', 'dxcompiler.dll', 'dxil.dll')) {
    $p = Join-Path $DistDir $unusedDll
    if (Test-Path $p) {
        Remove-Item $p -Force
    }
}
foreach ($unusedDir in @('tls', 'networkinformation', 'generic')) {
    $p = Join-Path $DistDir $unusedDir
    if (Test-Path $p) {
        Remove-Item $p -Recurse -Force
    }
}
$imgFmtDir = Join-Path $DistDir 'imageformats'
if (Test-Path $imgFmtDir) {
    $keepImgDlls = @('qgif.dll', 'qico.dll', 'qjpeg.dll', 'qsvg.dll', 'qwebp.dll')
    Get-ChildItem $imgFmtDir -Filter '*.dll' | Where-Object { $keepImgDlls -notcontains $_.Name } | Remove-Item -Force
}

$srcTranslations = Join-Path $BuildDir 'src\translations'
$distTranslations = Join-Path $DistDir 'translations'
if ((Test-Path $srcTranslations) -and -not (Test-Path $distTranslations)) {
    Copy-Item $srcTranslations $distTranslations -Recurse -Force
}
if (Test-Path $distTranslations) {
    Get-ChildItem $distTranslations -Filter '*.qm' | Where-Object {
        $_.Name -notmatch '_(zh_CN|en)\.qm$'
    } | Remove-Item -Force
}

foreach ($legalDoc in @('LICENSE', 'NOTICE', 'THIRD_PARTY_LICENSES.md')) {
    $docSrc = Join-Path $RepoRoot $legalDoc
    if (Test-Path $docSrc) {
        Copy-Item $docSrc (Join-Path $DistDir $legalDoc) -Force
    }
}

$ocrSource = if ($env:AURAPIN_OCR_DIR) { $env:AURAPIN_OCR_DIR } else { 'E:\tools\RapidOCR-json' }
$distOcr = Join-Path $DistDir 'ocr'
if ((Test-Path $ocrSource) -and (Test-Path (Join-Path $ocrSource 'RapidOCR-json.exe'))) {
    if ($BundleAllOcrModels) {
        Write-Host '==> Bundling full RapidOCR-json models into dist/ocr/...'
        New-Item -ItemType Directory -Force -Path $distOcr | Out-Null
        Copy-Item "$ocrSource\*" $distOcr -Recurse -Force
    } else {
        Write-Host '==> Bundling slim PP-OCRv4 (ZH/EN) RapidOCR-json into dist/ocr/...'
        $distModels = Join-Path $distOcr 'models'
        New-Item -ItemType Directory -Force -Path $distModels | Out-Null
        Copy-Item (Join-Path $ocrSource 'RapidOCR-json.exe') $distOcr -Force
        foreach ($modelFile in @(
            'ch_PP-OCRv4_det_infer.onnx',
            'ch_ppocr_mobile_v2.0_cls_infer.onnx',
            'rec_ch_PP-OCRv4_infer.onnx',
            'dict_chinese.txt'
        )) {
            $mSrc = Join-Path $ocrSource ("models\" + $modelFile)
            if (Test-Path $mSrc) {
                Copy-Item $mSrc $distModels -Force
            }
        }
        $slimCfg = @(
            '简体中文(V4)',
            'ch_PP-OCRv4_det_infer.onnx',
            'ch_ppocr_mobile_v2.0_cls_infer.onnx',
            'rec_ch_PP-OCRv4_infer.onnx',
            'dict_chinese.txt'
        ) -join "`n"
        Set-Content -Path (Join-Path $distModels 'configs.txt') -Value $slimCfg -Encoding UTF8
    }
}

Write-Host "==> Build & deploy complete: $DistDir"
