param(
    [Parameter(Mandatory=$true)][string]$Python,
    [Parameter(Mandatory=$true)][string]$FFmpegBin,
    [string]$Output = ('build/phase5g/package-' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
)

$ErrorActionPreference = 'Stop'
$repository = Split-Path $PSScriptRoot -Parent
$pythonPath = (Resolve-Path -LiteralPath $Python).Path
$binaryFolder = (Resolve-Path -LiteralPath $FFmpegBin).Path
$outputFolder = [IO.Path]::GetFullPath((Join-Path $repository $Output))
$permitted = [IO.Path]::GetFullPath((Join-Path $repository 'build/phase5g')) + [IO.Path]::DirectorySeparatorChar
if (-not $outputFolder.StartsWith($permitted, [StringComparison]::OrdinalIgnoreCase) -or
    (Test-Path -LiteralPath $outputFolder)) {
    throw 'Choose a new output folder beneath build/phase5g.'
}
$ffmpegPath = Join-Path $binaryFolder 'ffmpeg.exe'
$ffprobePath = Join-Path $binaryFolder 'ffprobe.exe'
$license = Join-Path (Split-Path $binaryFolder -Parent) 'LICENSE'
$readme = Join-Path (Split-Path $binaryFolder -Parent) 'README.txt'
$expected = @{
    $ffmpegPath = 'ED8F66CB877087A96F5BBB40A2944F0E764F2AD8870D5CB647360D912E62BC07'
    $ffprobePath = 'DF0199F606FAA88E9AD192732A7C3987ACFB647663534C297772E17730611A08'
}
foreach ($sourceBinary in $expected.Keys) {
    if ((Get-FileHash -LiteralPath $sourceBinary).Hash -ne $expected[$sourceBinary]) {
        throw "Wrong FFmpeg 9.1 Essentials binary: $sourceBinary"
    }
}
if (-not (Test-Path -LiteralPath $license -PathType Leaf)) { throw 'Missing FFmpeg license.' }
$packageRoot = Split-Path $outputFolder -Parent
New-Item -ItemType Directory -Force -Path $packageRoot | Out-Null
New-Item -ItemType Directory -Path $outputFolder | Out-Null

Push-Location $repository
try {
    $application = 'KiddOS Media Manager'
    $packOptions = @(
        '-m', 'PyInstaller', '--log-level', 'WARN', '--onedir', '--windowed', '--noupx',
        '--noconfirm', '--name', $application, '--specpath', (Join-Path $outputFolder 'spec'),
        '--workpath', (Join-Path $outputFolder 'work'), '--distpath', (Join-Path $outputFolder 'dist'),
        '--add-binary', "$ffmpegPath;ffmpeg", '--add-binary', "$ffprobePath;ffmpeg",
        '--add-data', "$license;ffmpeg", '--add-data', "$readme;ffmpeg", 'desktop/main.py'
    )
    & $pythonPath @packOptions
    if ($LASTEXITCODE) { throw 'PyInstaller failed.' }
    $appFolder = Join-Path (Join-Path $outputFolder 'dist') $application
    $executable = Join-Path $appFolder ($application + '.exe')
    Copy-Item -LiteralPath 'desktop/README.md' -Destination (Join-Path $appFolder 'README.md')
    $notices = Join-Path $appFolder 'notices'
    New-Item -ItemType Directory -Path $notices | Out-Null
    Copy-Item -LiteralPath 'LICENSE' -Destination (Join-Path $notices 'KiddOS.txt')
    $sitePackages = & $pythonPath -c 'import site; print(site.getsitepackages()[-1])'
    if ($LASTEXITCODE) { throw 'Could not resolve the packaging environment.' }
    foreach ($distribution in Get-ChildItem -LiteralPath $sitePackages -Directory -Filter '*.dist-info') {
        $distributionNotices = Join-Path $distribution.FullName 'licenses'
        if (Test-Path -LiteralPath $distributionNotices -PathType Container) {
            Copy-Item -LiteralPath $distributionNotices -Recurse -Destination (Join-Path $notices $distribution.Name)
        }
    }
    $pythonBase = & $pythonPath -c 'import sys; print(sys.base_prefix)'
    $pythonLicense = Join-Path $pythonBase 'LICENSE.txt'
    if (Test-Path -LiteralPath $pythonLicense -PathType Leaf) {
        Copy-Item -LiteralPath $pythonLicense -Destination (Join-Path $notices 'Python.txt')
    }
    foreach ($tool in @('ffmpeg.exe', 'ffprobe.exe')) {
        $bundled = Join-Path $appFolder "_internal/ffmpeg/$tool"
        if ((Get-FileHash -LiteralPath $bundled).Hash -ne $expected[(Join-Path $binaryFolder $tool)]) {
            throw "Packaged $tool checksum mismatch."
        }
        $version = & $bundled -version
        if ($LASTEXITCODE) { throw "Bundled $tool failed." }
        $version | Select-Object -First 1
    }
    $smoke = Join-Path $outputFolder 'smoke-library'
    $smokeArgs = '--smoke --verify-package --library "' + $smoke + '"'
    $result = Start-Process -FilePath $executable -ArgumentList $smokeArgs -WindowStyle Hidden -PassThru
    if (-not $result.WaitForExit(30000)) {
        $result.Kill()
        throw 'Frozen application smoke test timed out.'
    }
    if ($result.ExitCode) { throw 'Frozen application smoke test failed.' }
    Get-FileHash -LiteralPath $executable
    Write-Output $executable
} finally {
    Pop-Location
}
