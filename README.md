<p align="center">
  <img src="resources/icons/limit-timer.png" alt="Limit Timer icon" width="160">
</p>

<h1 align="center">Limit Timer</h1>

<p align="center">
  A little more awareness for the time you spend in Windows apps.
  <br>
  Built with C++17 and Qt 6 Widgets.
</p>

<p align="center">
  <a href="#getting-started">Get started</a> ·
  <a href="#how-limits-work">How limits work</a> ·
  <a href="#build-and-test">Build from source</a>
</p>

## Features

- **Per-app limits** for automatically detected Windows applications.
- **Flexible schedules** for every day, selected weekdays, or custom dates.
- **Quick search** across all applications and your configured limits.
- **Reminders** with a desktop notification and a popup with your chosen image.
- **Background tracking** through the system tray, with optional Windows startup.

## How limits work

At zero, Limit Timer warns you and leaves the current session open. **Save your work. While the limit is exhausted, Limit Timer force-closes new launches and alerts you again.** A forced close can discard unsaved changes.

## Getting started

Build the app using the instructions below, then open `dist\LimitTimer\LimitTimer.exe`. If using a packaged ZIP, extract the whole folder to a permanent location first. Keep the DLLs and plug-in folders beside the executable. You do not need a Qt SDK to run the packaged build.

1. In **All**, click an app card or **Set timer**. Windows app discovery can take several seconds. Press **Ctrl+F** and type any part of an app's name to filter the list. The search stays active when you switch between **All** and **Điều chỉnh**. Click the clear button or press **Esc** in the search bar to reset it.
2. Adjust hours, minutes and seconds with the arrows, mouse wheel or keyboard. The supported daily duration is one second through 23 hours, 59 minutes and 59 seconds.
3. Choose **mỗi ngày** for every day, **mỗi tuần** for a repeating selection of weekdays, or **tùy chọn** for individual calendar dates. T2 through T7 mean Monday through Saturday. CN means Sunday. Click a highlighted date again to clear it.
4. Click **Save**. Each selected day starts with its own allowance at local midnight. **Cancel** leaves the previous rule unchanged.
5. Open **Điều chỉnh** to review or edit saved timers. The larger time shows what remains today. The smaller value shows the saved limit. A pencil opens the editor. Right-click a card and choose **Remove limit** to delete the rule.
6. Use the picture button in the upper right to select a PNG, JPEG or BMP for reminders. The app keeps a local copy. Without a valid picture the reminder displays text. The application icon uses the supplied black and white illustration independently.

## Background operation

The first normal launch enables **Start with Windows** for the current account. Launching the app again opens the existing window. Closing the window keeps tracking active. Click the tray icon to reopen, or right-click it for startup preferences and **Exit**. Exit stops monitoring until the next launch. To uninstall, turn off **Start with Windows**, exit via the tray and remove the extracted folder.

The sign-in entry is the `LimitTimer` value under `HKCU\Software\Microsoft\Windows\CurrentVersion\Run`. It runs the quoted executable path with `--tray`. If you move the release, launch it once from the new location. Windows can delay sign-in startup. Measurement begins when the monitor starts.

- The timer includes minimized, background and locked-screen time while Windows is awake. Sleep and hibernation are excluded. An alert due while locked waits for unlock.
- An app with several windows or processes uses one second per second. Different apps can use their allowances at the same time. Some programs keep an instance running after their last window closes.
- The tracker checks about every 250 ms. Windows process creation times let it count the part of the first interval after launch. Runs that start and finish between checks can still be missed.
- For launcher shortcuts such as Silver Palace, the timer follows matching launcher and game client names inside the same installation folder. Overlapping processes count once. A launcher left running in the background still counts. Games installed elsewhere or using unrelated filenames may need their own entry.
- **All** uses Windows app registrations. Both tabs hide entries without a reliable executable or packaged app ID. If an app disappears from the list, its saved limit stays on disk and returns when Windows detects the same app again. Reopen the window to refresh the list.
- Windows may hide tray notifications. The separate popup still appears. Reopening an app triggers enforcement even while the initial warning is open. Repeated attempts can share one waiting popup.
- Launches are allowed again at local midnight, on days outside the schedule, when you remove the rule, or when you increase the limit above today's usage. Editing keeps usage already counted.
- Enforcement requires Limit Timer to be running. It checks new processes in your Windows session. Apps already running at monitor startup, windows opened in an existing process, very short launches and protected programs may stay open. If Windows refuses a close request, the popup asks you to close the app manually.

## Data

The app stores settings and current totals in `%LOCALAPPDATA%\LimitTimer\LimitTimer\state.json` and the chosen picture as `popup.png` beside it. Changed usage is saved every 15 seconds, on edits and reminders, and at normal exit. A crash may lose the most recent unsaved interval. When a saved file is unreadable, the app stops and identifies it rather than overwriting it. Back it up before correcting it or starting with an empty profile. Startup preference metadata is stored by QSettings for this Windows account.

## Build and test

The release was built with the 64-bit Qt 6.8.3 MinGW kit, matching MinGW 13.1, CMake 3.30.4 and Ninja. Use the matching compiler and runtime from Qt. A different Windows C runtime can cause crashes even if compilation succeeds.

The project-local kit can be prepared with the optional `aqtinstall` CLI, or supply paths to an existing Qt installation. Run these commands from the project root in PowerShell.

```powershell
aqt install-qt windows desktop 6.8.3 win64_mingw -O .qt --archives qtbase qttools qttranslations
aqt install-tool windows desktop tools_mingw1310 qt.tools.win64_mingw1310 -O .qt
.\scripts\build.ps1 -Package
```

To use an existing kit, run the following with the correct paths for your installation.

```powershell
.\scripts\build.ps1 -QtRoot C:\Qt\6.8.3\mingw_64 -CompilerRoot C:\Qt\Tools\mingw1310_64 -Package
```

The script builds the executable, runs CTest and uses `windeployqt` to prepare `dist\LimitTimer` and `dist\LimitTimer-Windows-x64.zip`. Exit the running application before replacing the release. Use a fresh CMake build directory when changing compilers.

Run `.\scripts\build.ps1 -WindowsTests` from an unlocked Windows desktop to include shell discovery and a real two-second countdown. Default tests render offscreen. They use synthetic application names and isolated temporary state. For manual checks, `LimitTimer.exe --test-profile` uses a separate profile and skips sign-in registration.

## Project structure

The single executable contains the controller and instance lock in `src/app`, Windows discovery and startup in `src/windows`, rules in `src/timer`, local JSON persistence in `src/storage`, Qt widgets in `src/ui`, and pop-up and tray handling in `src/notifications`. The icon and stylesheet are bundled from `resources`. See `tests/README.md` for additional checks.
