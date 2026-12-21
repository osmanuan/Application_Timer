# Build, run the Qt tests and package the Windows release.
# The defaults use a project-local Qt kit without changing the system PATH.
param(
    [string]$QtRoot = "$PSScriptRoot\..\.qt\6.8.3\mingw_64",
    [string]$CompilerRoot = "$PSScriptRoot\..\.qt\Tools\mingw1310_64",
    [switch]$Package,
    [switch]$WindowsTests
)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath "$PSScriptRoot\..").Path
$qt = (Resolve-Path -LiteralPath $QtRoot).Path
$compiler = (Resolve-Path -LiteralPath $CompilerRoot).Path
$oldPath = $env:PATH
$oldCheck = $env:LIMIT_TIMER_CATALOG_TEST
$oldPlatform = $env:QT_QPA_PLATFORM
$build = Join-Path $project 'build'
$release = Join-Path $project 'dist\LimitTimer'

# Stop immediately on a nonzero native tool exit code.
function Invoke-LimitTimerTool {
    param([string]$Tool, [string[]]$Arguments)
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed with exit code $LASTEXITCODE." }
}
try {
    $env:PATH = "$compiler\bin;$qt\bin;$oldPath"
    $argsCmake = @('-S',$project,'-B',$build,'-G','Ninja','-DCMAKE_BUILD_TYPE=Release',
                   "-DCMAKE_PREFIX_PATH=$qt",'-DBUILD_TESTING=ON')
    Invoke-LimitTimerTool 'cmake' $argsCmake
    Invoke-LimitTimerTool 'cmake' @('--build',$build,'--parallel','4')
    $env:QT_QPA_PLATFORM = 'offscreen'
    if ($WindowsTests) { $env:LIMIT_TIMER_CATALOG_TEST = '1' }
    Invoke-LimitTimerTool 'ctest' @('--test-dir',$build,'--output-on-failure')
    if ($Package) {
        New-Item -Path $release -ItemType Directory -Force | Out-Null
        Copy-Item -LiteralPath "$build\LimitTimer.exe" -Destination $release -Force
        Invoke-LimitTimerTool "$qt\bin\windeployqt.exe" @('--release','--no-translations',
            '--no-opengl-sw','--no-system-d3d-compiler','--no-system-dxc-compiler',
            '--no-compiler-runtime',"$release\LimitTimer.exe")
        foreach ($runtime in 'libstdc++-6.dll','libgcc_s_seh-1.dll','libwinpthread-1.dll') {
            Copy-Item -LiteralPath "$compiler\bin\$runtime" -Destination $release -Force
        }
        Copy-Item -LiteralPath "$project\README.md" -Destination $release -Force
        Compress-Archive -LiteralPath $release -DestinationPath "$project\dist\LimitTimer-Windows-x64.zip" -Force
        Write-Output "Ready: $release\LimitTimer.exe"
    }
} finally {
    $env:PATH = $oldPath
    $env:LIMIT_TIMER_CATALOG_TEST = $oldCheck
    $env:QT_QPA_PLATFORM = $oldPlatform
}
