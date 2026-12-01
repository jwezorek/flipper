$ErrorActionPreference = 'Stop'

$buildDir = Join-Path $PSScriptRoot 'out/build/x64-Release'
$installDir = Join-Path $PSScriptRoot 'out/install/x64-Release'
$app = Join-Path $buildDir 'flipper.exe'
$cache = Join-Path $buildDir 'CMakeCache.txt'
if (!(Test-Path -LiteralPath $app -PathType Leaf) -or !(Test-Path -LiteralPath $cache -PathType Leaf)) {
    throw 'Build flipper with the x64-Release preset before running deploy.ps1.'
}

# Use the Qt kit that CMake selected for this build.
$qtEntry = Select-String -LiteralPath $cache -Pattern '^Qt6_DIR:PATH=(.+)$'
if (!$qtEntry) {
    throw "Could not find Qt6_DIR in $cache."
}
$qtPackageDir = $qtEntry.Matches[0].Groups[1].Value
$deployTool = Join-Path $qtPackageDir '../../../bin/windeployqt.exe'
if (!(Test-Path -LiteralPath $deployTool -PathType Leaf)) {
    throw "Could not find windeployqt.exe for the Qt kit at $qtPackageDir."
}

New-Item -ItemType Directory -Path $installDir -Force | Out-Null
$installedApp = Join-Path $installDir 'flipper.exe'
Copy-Item -LiteralPath $app -Destination $installedApp -Force

# Help windeployqt find the VC++ redistributable outside a developer shell.
$previousVcDir = $env:VCINSTALLDIR
try {
    $vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
    if (!$previousVcDir -and (Test-Path -LiteralPath $vswhere)) {
        $vsDir = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
        if ($vsDir) {
            $env:VCINSTALLDIR = Join-Path $vsDir 'VC'
        }
    }
    # Flipper paints its widgets directly and loads its levels from embedded JSON.
    $deployOptions = @(
        '--release'
        '--skip-plugin-types', 'generic,iconengines,imageformats,networkinformation,tls'
        '--no-translations'
        '--no-opengl-sw'
        '--no-system-d3d-compiler'
        '--no-system-dxc-compiler'
    )
    & $deployTool @deployOptions $installedApp
    if ($LASTEXITCODE -ne 0) {
        throw "windeployqt failed with exit code $LASTEXITCODE."
    }
} finally {
    $env:VCINSTALLDIR = $previousVcDir
}
Write-Output "Deployed Flipper to $installDir"
