<#
.SYNOPSIS
    Collect Qt / MinGW runtime libraries for the Release executable.
.PARAMETER QtDir
    Qt installation directory (contains bin\windeployqt.exe). Defaults to QT_DIR,
    or is inferred from qmake on PATH.
.PARAMETER MingwDir
    MinGW installation directory (contains bin\libgcc_s_seh-1.dll). Defaults to
    MINGW_DIR and is only used as a fallback when windeployqt fails.
#>
param(
    [string]$QtDir = $env:QT_DIR,
    [string]$MingwDir = $env:MINGW_DIR
)

$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot

if (-not $QtDir) {
    $qmake = Get-Command qmake -ErrorAction SilentlyContinue
    if ($qmake) {
        $QtDir = (& $qmake.Source -query QT_INSTALL_PREFIX)
    }
}
if (-not $QtDir) {
    throw 'Qt not found: set QT_DIR or add qmake to PATH.'
}
$QtDir = $QtDir.Trim()

$sourceCandidates = @(
    (Join-Path $projectRoot 'build\bin\ModbusConfigTool.exe'),
    (Join-Path $projectRoot 'bin\ModbusConfigTool.exe')
)
$sourceExe = $sourceCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $sourceExe) {
    throw "Release executable not found. Build the project first: $($sourceCandidates -join ' or ')"
}

$destination = Join-Path $projectRoot 'dist\ModbusConfigTool'
New-Item -ItemType Directory -Force -Path $destination | Out-Null
Copy-Item -LiteralPath $sourceExe -Destination $destination -Force

$deployTool = Join-Path $QtDir 'bin\windeployqt.exe'
if (-not (Test-Path -LiteralPath $deployTool)) {
    throw "windeployqt not found: $deployTool"
}

& $deployTool --release --compiler-runtime (Join-Path $destination 'ModbusConfigTool.exe')
if ($LASTEXITCODE -ne 0) {
    Write-Warning 'windeployqt failed; copying runtime libraries manually.'
    $qtLibraries = @(
        'Qt5Core.dll',
        'Qt5Gui.dll',
        'Qt5Network.dll',
        'Qt5SerialBus.dll',
        'Qt5SerialPort.dll',
        'Qt5Widgets.dll'
    )
    foreach ($library in $qtLibraries) {
        Copy-Item -LiteralPath (Join-Path $QtDir "bin\$library") `
            -Destination $destination -Force
    }

    if ($MingwDir) {
        foreach ($library in @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')) {
            Copy-Item -LiteralPath (Join-Path $MingwDir "bin\$library") `
                -Destination $destination -Force
        }
    }

    $platformDirectory = Join-Path $destination 'platforms'
    New-Item -ItemType Directory -Force -Path $platformDirectory | Out-Null
    Copy-Item -LiteralPath (Join-Path $QtDir 'plugins\platforms\qwindows.dll') `
        -Destination $platformDirectory -Force
}

Write-Output "Package created: $destination"
