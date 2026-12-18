param(
    [string]$Version = '',
    [switch]$SkipTests,
    [switch]$Commit,
    [switch]$Tag
)

$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$VersionFile = Join-Path $RepoRoot 'VERSION'

if (-not (Test-Path $VersionFile)) {
    throw "Missing VERSION file: $VersionFile"
}

if ([string]::IsNullOrWhiteSpace($Version)) {
    $Version = (Get-Content -Path $VersionFile -Raw).Trim()
} else {
    $Version = $Version.Trim()
    if ($Version -notmatch '^\d+\.\d+\.\d+$') {
        throw "Invalid version '$Version'; expected SemVer X.Y.Z"
    }
    Set-Content -Path $VersionFile -Value $Version -Encoding UTF8 -NoNewline
    Add-Content -Path $VersionFile -Value "" -Encoding UTF8
    Write-Host "==> Updated VERSION to $Version"
}

Write-Host "==> Preparing release for AuraPin v$Version..."

if (-not $SkipTests) {
    $testScript = Join-Path $PSScriptRoot 'run-tests.ps1'
    & $testScript
    if ($LASTEXITCODE -ne 0) {
        throw "Unit tests failed (exit $LASTEXITCODE)"
    }
}

$installerScript = Join-Path $PSScriptRoot 'build-installer.ps1'
& $installerScript -Reconfigure
if ($LASTEXITCODE -ne 0) {
    throw "Installer build failed (exit $LASTEXITCODE)"
}

$setupExe = Join-Path $RepoRoot ("release\AuraPin-Setup-{0}.exe" -f $Version)
$sumFile = Join-Path $RepoRoot 'release\SHA256SUMS.txt'
if (-not (Test-Path $setupExe)) {
    throw "Missing release installer: $setupExe"
}

if ($Commit) {
    Write-Host "==> Creating git release commit for v$Version..."
    git -C $RepoRoot add -A
    if ($LASTEXITCODE -ne 0) { throw "git add failed" }
    git -C $RepoRoot commit -m ("chore(release): release v{0}" -f $Version)
    if ($LASTEXITCODE -ne 0) { throw "git commit failed" }
}

if ($Tag) {
    Write-Host "==> Creating annotated git tag v$Version..."
    git -C $RepoRoot tag -a ("v{0}" -f $Version) -m ("AuraPin v{0}" -f $Version)
    if ($LASTEXITCODE -ne 0) { throw "git tag failed" }
}

Write-Host "==> Release v$Version artifacts verified:"
Write-Host ("    Installer : {0}" -f $setupExe)
if (Test-Path $sumFile) {
    Write-Host ("    Checksums : {0}" -f $sumFile)
}
