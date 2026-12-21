# Limit Timer verification

## Release validation

The Windows 10 x64 release used Qt 6.8.3 and MinGW 13.1. All twelve timing and storage cases and thirteen widget and Windows integration cases passed. These counts exclude Qt's setup and cleanup functions.

- Checked the editor, calendar, cards and popup using offscreen rendering at 100% and 150% scale. At 125% scale, verified upright Windows icons and a filtered catalog containing 107 desktop apps and 25 packaged apps. All 132 had icons. The 48 entries without a unique tracking target were excluded.
- Two-second rules for a direct executable and a game client produced an initial offscreen warning. Reopening the game fixture before dismissing the warning closed the new process and queued a second popup. Windows tray notification presentation depends on the user's settings and was not checked visually.
- Restoring an expired rule left the existing test process alone, terminated two subsequent launches and spared a same-name executable in another directory. Tests also cover stale process IDs, extending a limit, day changes and saved alerts.
- Temporary processes reproduce the Silver Palace launcher, client and Win64 shipping paths. The test checks process handoffs, overlapping instances, the last client exiting, and exclusion of a helper and a second install. It does not launch the actual game.
- Verified that the packaged executable started in the tray with the compiler and SDK absent from PATH. The sign-in command matched the release executable and a second tray launch exited successfully. All 18 archived files matched the release folder byte for byte.
- An actual Windows sign-out and sign-in, physical lock or sleep, a second monitor, and a separate clean machine remain manual checks. Clock and sleep behavior was tested with simulated time.

## Automated checks

After packaging, run `.\tests\CheckLaunch.ps1` on a Windows desktop with the test profile closed. It starts the executable with the Windows hidden-window hint, opens it manually, closes it to the tray and opens it again. The check requires the same process to have a visible main window on both manual launches. A successful second process exit alone does not pass the test.

Run `.\scripts\build.ps1` in PowerShell. CTest runs both test executables with a separate test profile. The Windows integration checks are opt-in. Run `.\scripts\build.ps1 -WindowsTests` from an unlocked desktop to include them.

- `TimerTests.cpp` checks independent concurrent apps, a fresh budget on selected weekdays, midnight, sleep, clock changes, calendar dates across years, editing, removal, checkpoint recovery, broken files, failed writes and full-path process matching.
- `WidgetTests.cpp` checks keyboard and mouse actions, weekly and custom schedules, draft cancellation, card spacing, name search across both tabs, the image and text reminders and duplicate launches.
- The Windows integration checks count Shell entries without recording app names. A two-second rule for the test executable exercises the monitoring worker, reminder queue, offscreen popup, dismissal and saved state. These checks do not change the sign-in entry.

For layout checks set `$env:LIMIT_TIMER_PREVIEWS = '1'` and run the widget tests from a build directory with `$env:QT_QPA_PLATFORM = 'offscreen'`. Repeat with `$env:QT_SCALE_FACTOR = '1.5'`. The output uses fictional example programs. Offscreen testing does not confirm that Windows displays a desktop notification.

## Manual checks on Windows

Use `LimitTimer.exe --test-profile` for isolated data with no startup registration. Use the normal executable only for the sign-in checks.

1. On **All**, set a short timer on a known desktop app. Open two windows, minimize both, then close the last process. Confirm time passes once per second and stops when the last matching process exits. Repeat with a packaged app. Check that the icons are upright and neither tab displays unmatched entries.
2. Click the pencil in **Điều chỉnh**, change the value, then cancel. Reopen to check the old value. Select weekdays and custom dates across months, save, exit through the tray and reopen. Verify the same remaining time, choices and dates.
3. Choose a picture from the top right. Let two applications reach their limits at the same time. Expect each to receive one reminder, with one popup visible at a time. Dismissing either must leave the application open. Disable Windows notifications and verify the popup still appears.
4. Move the timed app to a second monitor with a different display scale. Check that the popup is centered there. Test a minimized app with the primary display as the fallback.
5. Lock the PC during a countdown and wait for expiry. The reminder should appear after unlocking. During sleep the countdown should pause. An overnight session should get a new allowance only if the new date is selected.
6. Start the normal release. Close the window, reopen from the tray, and launch the executable again. Only one monitor should be active. Confirm that signing out and back in starts it quietly. Use the tray to turn off startup and verify the app stays off at the next sign-in.
7. After extracting the release ZIP, start the app without the SDK or compiler on the search path. Check the executable icon, the tray icon, Vietnamese labels and PNG/JPEG/BMP loading.
