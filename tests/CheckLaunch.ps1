# Check the packaged Windows app's real tray/restore path in an isolated profile.
# Run on an interactive desktop. Only the test process started here is closed.
param([string]$Exe = "$PSScriptRoot\..\dist\LimitTimer\LimitTimer.exe")
$ErrorActionPreference = 'Stop'
# Use an absolute path so a different build cannot be picked up from PATH.
$file = (Resolve-Path -LiteralPath $Exe).Path
# Save the caller's environment before testing without the Qt development kit.
$oldPath = $env:PATH
$oldPlatform = $env:QT_QPA_PLATFORM

# Wait for the top-level window, independent of the EXE's exit status.
function Wait-LimitTimerWindow([Diagnostics.Process]$Process, [bool]$Visible) {
    $deadline = [DateTime]::UtcNow.AddSeconds(5)
    do {
        $Process.Refresh()
        if ($Process.HasExited) { throw 'The isolated monitor exited unexpectedly.' }
        $present = $Process.MainWindowHandle -ne [IntPtr]::Zero -and $Process.MainWindowTitle -eq 'Limit Timer'
        if ($present -eq $Visible) { return }
        Start-Sleep -Milliseconds 80
    } while ([DateTime]::UtcNow -lt $deadline)
    throw "The main window did not reach the expected visibility ($Visible)."
}

# Launch just as a manual EXE click would, using the test profile.
function Invoke-LimitTimerManualLaunch([Diagnostics.Process]$Process) {
    $manual = Start-Process -FilePath $file -ArgumentList '--test-profile' -WindowStyle Normal -PassThru
    if (!$manual.WaitForExit(5500) -or $manual.ExitCode -ne 0) {
        throw 'The second process failed to hand off its request.'
    }
    Wait-LimitTimerWindow $Process $true
}

# Only retain the process created by this test.
$monitor = $null
try {
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_QPA_PLATFORM = 'windows'
    $monitor = Start-Process -FilePath $file -ArgumentList '--test-profile','--tray' -WindowStyle Hidden -PassThru
    Start-Sleep -Milliseconds 1400
    Wait-LimitTimerWindow $monitor $false
    Write-Output 'The isolated tray instance started silently.'
    Invoke-LimitTimerManualLaunch $monitor
    Write-Output 'A manual launch made its main window visible.'
    if (!$monitor.CloseMainWindow()) { throw 'Could not request a close to tray.' }
    Wait-LimitTimerWindow $monitor $false
    Invoke-LimitTimerManualLaunch $monitor
    Write-Output 'Opening the EXE again after closing to tray restored the same window.'
} finally {
    $env:PATH = $oldPath
    $env:QT_QPA_PLATFORM = $oldPlatform
    if ($monitor -and !$monitor.HasExited) {
        $monitor.Kill()
        $null = $monitor.WaitForExit(3000)
    }
    if ($monitor) { $monitor.Dispose() }
}
