<#
.SYNOPSIS
    收集 Release 可执行文件的 Qt / MinGW 运行库，生成 dist\ModbusConfigTool。
.PARAMETER QtDir
    Qt 安装目录（包含 bin\windeployqt.exe）。默认读取 QT_DIR，未设置时从 PATH 中的 qmake 推断。
.PARAMETER MingwDir
    MinGW 安装目录（包含 bin\libgcc_s_seh-1.dll）。默认读取 MINGW_DIR，仅在 windeployqt 失败时用于回退复制。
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
    throw '未找到 Qt：请设置 QT_DIR 环境变量，或将 qmake 加入 PATH。'
}
$QtDir = $QtDir.Trim()

$sourceCandidates = @(
    (Join-Path $projectRoot 'build\bin\ModbusConfigTool.exe'),
    (Join-Path $projectRoot 'bin\ModbusConfigTool.exe')
)
$sourceExe = $sourceCandidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if (-not $sourceExe) {
    throw "未找到 Release 可执行文件，请先完成构建：$($sourceCandidates -join ' 或 ')"
}

$destination = Join-Path $projectRoot 'dist\ModbusConfigTool'
New-Item -ItemType Directory -Force -Path $destination | Out-Null
Copy-Item -LiteralPath $sourceExe -Destination $destination -Force

$deployTool = Join-Path $QtDir 'bin\windeployqt.exe'
if (-not (Test-Path -LiteralPath $deployTool)) {
    throw "未找到 windeployqt：$deployTool"
}

& $deployTool --release --compiler-runtime (Join-Path $destination 'ModbusConfigTool.exe')
if ($LASTEXITCODE -ne 0) {
    Write-Warning 'windeployqt 执行失败，尝试手动复制运行库。'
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
