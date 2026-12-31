$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$TestBuildDir = Join-Path $RepoRoot 'build\tests'

$QtPrefix = $null
foreach ($candidate in @($env:AURAPIN_QT_PREFIX, $env:QT_ROOT_DIR, $env:QT_PREFIX)) {
    if (-not [string]::IsNullOrWhiteSpace($candidate)) {
        $QtPrefix = $candidate.Trim().TrimEnd('\', '/')
        break
    }
}
if (-not $QtPrefix) {
    $mocCmd = Get-Command moc.exe -ErrorAction SilentlyContinue
    if ($mocCmd) {
        $QtPrefix = Split-Path -Parent (Split-Path -Parent $mocCmd.Source)
    } else {
        $QtPrefix = 'E:\tools\Qt\6.9.3\msvc2022_64'
    }
}
Write-Host "==> Using Qt prefix: $QtPrefix"
if (-not (Test-Path (Join-Path $QtPrefix 'bin\moc.exe'))) {
    throw "Qt moc.exe not found under '$QtPrefix'. Set AURAPIN_QT_PREFIX or QT_ROOT_DIR."
}

$MsvcSetup = if ($env:AURAPIN_MSVC_SETUP) { $env:AURAPIN_MSVC_SETUP } else { 'E:\tools\msvc\setup_x64.bat' }

if (-not (Get-Command cl.exe -ErrorAction SilentlyContinue)) {
    if (Test-Path $MsvcSetup) {
        $envLines = & cmd.exe /d /s /c "call `"$MsvcSetup`" >nul && set"
        if ($LASTEXITCODE -ne 0) {
            throw "Failed to load $MsvcSetup (exit $LASTEXITCODE)"
        }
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
    } else {
        throw "MSVC compiler (cl.exe) not found. Set AURAPIN_MSVC_SETUP or run inside ilammy/msvc-dev-cmd / VS Developer shell."
    }
}

$extraPaths = @("$QtPrefix\bin", $env:AURAPIN_CMAKE_BIN, 'E:\tools\cmake\bin') | Where-Object { $_ -and (Test-Path $_) }
if ($extraPaths.Count -gt 0) {
    $env:PATH = (($extraPaths -join ';') + ';' + $env:PATH)
}
if (-not $env:AURAPIN_OCR_DIR -and (Test-Path 'E:\tools\RapidOCR-json\RapidOCR-json.exe')) {
    $env:AURAPIN_OCR_DIR = 'E:\tools\RapidOCR-json'
}

New-Item -ItemType Directory -Force -Path $TestBuildDir | Out-Null

function Run-QTestSuite($name, $exePath) {
    Write-Host "==> Running $name..."
    $reportFile = Join-Path $TestBuildDir "$name.report.txt"
    if (Test-Path $reportFile) { Remove-Item $reportFile -Force }
    & $exePath -v1 -o "$reportFile,txt"
    $rc = $LASTEXITCODE
    if (Test-Path $reportFile) {
        Get-Content $reportFile
    }
    if ($rc -ne 0) {
        throw "$name failed with exit code $rc"
    }
}

# 1. TestSmartRegionDetector
Write-Host '==> Building test_smart_region_detector.exe...'
& "$QtPrefix\bin\moc.exe" `
    (Join-Path $RepoRoot 'tests\test_smart_region_detector.cpp') `
    -o (Join-Path $TestBuildDir 'test_smart_region_detector.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$smartExe = Join-Path $TestBuildDir 'test_smart_region_detector.exe'
$smartArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_smart_region_detector.cpp'),
    (Join-Path $RepoRoot 'src\utils\smartregiondetector.cpp'),
    "/Fe:$smartExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Test.lib',
    'dwmapi.lib', 'ole32.lib', 'oleaut32.lib', 'user32.lib', 'gdi32.lib'
)
& cl.exe @smartArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 2. TestClipboardPin
Write-Host '==> Building test_clipboard_pin.exe...'
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'tests\test_clipboard_pin.cpp') -o (Join-Path $TestBuildDir 'test_clipboard_pin.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'src\tools\pin\colorpinwidget.h') -o (Join-Path $TestBuildDir 'moc_colorpinwidget.cpp')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'src\tools\pin\filepinwidget.h') -o (Join-Path $TestBuildDir 'moc_filepinwidget.cpp')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'src\tools\pin\textpinwidget.h') -o (Join-Path $TestBuildDir 'moc_textpinwidget.cpp')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$pinExe = Join-Path $TestBuildDir 'test_clipboard_pin.exe'
$pinArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_WIDGETS_LIB', '/DAURAPIN_PIN_TEST_ONLY',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtWidgets",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_clipboard_pin.cpp'),
    (Join-Path $RepoRoot 'src\tools\pin\clipboardpinmanager.cpp'),
    (Join-Path $RepoRoot 'src\tools\pin\colorpinwidget.cpp'),
    (Join-Path $RepoRoot 'src\tools\pin\filepinwidget.cpp'),
    (Join-Path $RepoRoot 'src\tools\pin\textpinwidget.cpp'),
    (Join-Path $RepoRoot 'src\utils\liquidglasstheme.cpp'),
    (Join-Path $TestBuildDir 'moc_colorpinwidget.cpp'),
    (Join-Path $TestBuildDir 'moc_filepinwidget.cpp'),
    (Join-Path $TestBuildDir 'moc_textpinwidget.cpp'),
    "/Fe:$pinExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Widgets.lib', 'Qt6Test.lib',
    'user32.lib', 'dwmapi.lib', 'wtsapi32.lib'
)
& cl.exe @pinArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 3. TestOcrFormatter
Write-Host '==> Building test_ocr_formatter.exe...'
& "$QtPrefix\bin\moc.exe" `
    (Join-Path $RepoRoot 'tests\test_ocr_formatter.cpp') `
    -o (Join-Path $TestBuildDir 'test_ocr_formatter.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$ocrExe = Join-Path $TestBuildDir 'test_ocr_formatter.exe'
$ocrArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_ocr_formatter.cpp'),
    (Join-Path $RepoRoot 'src\ocr\ocrformatter.cpp'),
    "/Fe:$ocrExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Test.lib'
)
& cl.exe @ocrArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 4. TestLiquidGlass
Write-Host '==> Building test_liquid_glass.exe...'
& "$QtPrefix\bin\moc.exe" `
    (Join-Path $RepoRoot 'tests\test_liquid_glass.cpp') `
    -o (Join-Path $TestBuildDir 'test_liquid_glass.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$glassExe = Join-Path $TestBuildDir 'test_liquid_glass.exe'
$glassArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_WIDGETS_LIB',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtWidgets",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_liquid_glass.cpp'),
    (Join-Path $RepoRoot 'src\utils\liquidglasstheme.cpp'),
    "/Fe:$glassExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Widgets.lib', 'Qt6Test.lib',
    'user32.lib', 'dwmapi.lib', 'wtsapi32.lib'
)
& cl.exe @glassArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 5. TestImageStitcher
Write-Host '==> Building test_image_stitcher.exe...'
& "$QtPrefix\bin\moc.exe" `
    (Join-Path $RepoRoot 'tests\test_image_stitcher.cpp') `
    -o (Join-Path $TestBuildDir 'test_image_stitcher.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$stitchExe = Join-Path $TestBuildDir 'test_image_stitcher.exe'
$stitchArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_GUI_LIB',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_image_stitcher.cpp'),
    (Join-Path $RepoRoot 'src\longcapture\imagestitcher.cpp'),
    "/Fe:$stitchExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Test.lib'
)
& cl.exe @stitchArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 6. TestScreenRecorder
Write-Host '==> Building test_screen_recorder.exe...'
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'tests\test_screen_recorder.cpp') -o (Join-Path $TestBuildDir 'test_screen_recorder.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'src\recording\screenrecorder.h') -o (Join-Path $TestBuildDir 'moc_screenrecorder.cpp')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$recExe = Join-Path $TestBuildDir 'test_screen_recorder.exe'
$recArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_GUI_LIB',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_screen_recorder.cpp'),
    (Join-Path $RepoRoot 'src\recording\screenrecorder.cpp'),
    (Join-Path $RepoRoot 'src\recording\nativegifencoder.cpp'),
    (Join-Path $TestBuildDir 'moc_screenrecorder.cpp'),
    "/Fe:$recExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Test.lib',
    'mfplat.lib', 'mfreadwrite.lib', 'mfuuid.lib', 'ole32.lib', 'user32.lib', 'gdi32.lib'
)
& cl.exe @recArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 7. TestGlobalHotkey
Write-Host '==> Building test_global_hotkey.exe...'
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'tests\test_global_hotkey.cpp') -o (Join-Path $TestBuildDir 'test_global_hotkey.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'src\core\globalshortcutfilter.h') -o (Join-Path $TestBuildDir 'moc_globalshortcutfilter.cpp')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$hkExe = Join-Path $TestBuildDir 'test_global_hotkey.exe'
$hkArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_WIDGETS_LIB', '/DAURAPIN_HOTKEY_TEST_ONLY',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtWidgets",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_global_hotkey.cpp'),
    (Join-Path $RepoRoot 'src\core\globalshortcutfilter.cpp'),
    (Join-Path $RepoRoot 'src\utils\liquidglasstheme.cpp'),
    (Join-Path $TestBuildDir 'moc_globalshortcutfilter.cpp'),
    "/Fe:$hkExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Widgets.lib', 'Qt6Test.lib',
    'user32.lib', 'dwmapi.lib', 'wtsapi32.lib'
)
& cl.exe @hkArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 8. TestShortcutMatcher
Write-Host '==> Building test_shortcut_matcher.exe...'
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'tests\test_shortcut_matcher.cpp') -o (Join-Path $TestBuildDir 'test_shortcut_matcher.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$smExe = Join-Path $TestBuildDir 'test_shortcut_matcher.exe'
$smArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_GUI_LIB',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_shortcut_matcher.cpp'),
    (Join-Path $RepoRoot 'src\utils\shortcutmatcher.cpp'),
    "/Fe:$smExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Test.lib'
)
& cl.exe @smArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 9. TestBeautifyRenderer
Write-Host '==> Building test_beautify_renderer.exe...'
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'tests\test_beautify_renderer.cpp') -o (Join-Path $TestBuildDir 'test_beautify_renderer.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$bfExe = Join-Path $TestBuildDir 'test_beautify_renderer.exe'
$bfArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_GUI_LIB',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_beautify_renderer.cpp'),
    (Join-Path $RepoRoot 'src\beautify\beautifyrenderer.cpp'),
    "/Fe:$bfExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Test.lib'
)
& cl.exe @bfArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 10. TestMemoryAndCache
Write-Host '==> Building test_memory_and_cache.exe...'
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'tests\test_memory_and_cache.cpp') -o (Join-Path $TestBuildDir 'test_memory_and_cache.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'src\ocr\rapidocrengine.h') -o (Join-Path $TestBuildDir 'moc_rapidocrengine.cpp')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$memExe = Join-Path $TestBuildDir 'test_memory_and_cache.exe'
$memArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_GUI_LIB',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_memory_and_cache.cpp'),
    (Join-Path $RepoRoot 'src\utils\memorytrimmer.cpp'),
    (Join-Path $RepoRoot 'src\utils\smartregiondetector.cpp'),
    (Join-Path $RepoRoot 'src\ocr\rapidocrengine.cpp'),
    (Join-Path $RepoRoot 'src\ocr\ocrformatter.cpp'),
    (Join-Path $TestBuildDir 'moc_rapidocrengine.cpp'),
    "/Fe:$memExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Test.lib',
    'dwmapi.lib', 'ole32.lib', 'oleaut32.lib', 'psapi.lib', 'user32.lib', 'gdi32.lib'
)
& cl.exe @memArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# 11. TestLanTransfer
Write-Host '==> Building test_lan_transfer.exe...'
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'tests\test_lan_transfer.cpp') -o (Join-Path $TestBuildDir 'test_lan_transfer.moc')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& "$QtPrefix\bin\moc.exe" (Join-Path $RepoRoot 'src\lanshare\lanshareservice.h') -o (Join-Path $TestBuildDir 'moc_lanshareservice.cpp')
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

$lanExe = Join-Path $TestBuildDir 'test_lan_transfer.exe'
$lanArgs = @(
    '/nologo', '/EHsc', '/std:c++20', '/Zc:__cplusplus', '/permissive-', '/O2', '/MD', '/utf-8',
    '/DQT_WIDGETS_LIB', '/DQT_NETWORK_LIB',
    "/I$RepoRoot\src",
    "/I$TestBuildDir",
    "/I$QtPrefix\include",
    "/I$QtPrefix\include\QtCore",
    "/I$QtPrefix\include\QtGui",
    "/I$QtPrefix\include\QtWidgets",
    "/I$QtPrefix\include\QtNetwork",
    "/I$QtPrefix\include\QtTest",
    (Join-Path $RepoRoot 'tests\test_lan_transfer.cpp'),
    (Join-Path $RepoRoot 'src\lanshare\lancrypto.cpp'),
    (Join-Path $RepoRoot 'src\lanshare\lanprotocol.cpp'),
    (Join-Path $RepoRoot 'src\lanshare\lanshareconfig.cpp'),
    (Join-Path $RepoRoot 'src\lanshare\lanshareservice.cpp'),
    (Join-Path $RepoRoot 'src\utils\liquidglasstheme.cpp'),
    (Join-Path $TestBuildDir 'moc_lanshareservice.cpp'),
    "/Fe:$lanExe",
    "/Fo:$TestBuildDir\\",
    '/link',
    "/LIBPATH:$QtPrefix\lib",
    'Qt6Core.lib', 'Qt6Gui.lib', 'Qt6Widgets.lib', 'Qt6Network.lib', 'Qt6Test.lib',
    'bcrypt.lib', 'user32.lib', 'dwmapi.lib'
)
& cl.exe @lanArgs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Run-QTestSuite 'test_smart_region_detector' $smartExe
Run-QTestSuite 'test_clipboard_pin' $pinExe
Run-QTestSuite 'test_ocr_formatter' $ocrExe
Run-QTestSuite 'test_liquid_glass' $glassExe
Run-QTestSuite 'test_image_stitcher' $stitchExe
Run-QTestSuite 'test_screen_recorder' $recExe
Run-QTestSuite 'test_global_hotkey' $hkExe
Run-QTestSuite 'test_shortcut_matcher' $smExe
Run-QTestSuite 'test_beautify_renderer' $bfExe
Run-QTestSuite 'test_memory_and_cache' $memExe
Run-QTestSuite 'test_lan_transfer' $lanExe
Write-Host '==> All test suites passed!'
