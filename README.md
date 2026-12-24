# System Transparency

[English](https://github.com/sunwookim05/Transparent-window/blob/main/README.md) | [Korean](https://github.com/sunwookim05/Transparent-window/blob/main/translations/ko.md)

System Transparency is a lightweight Windows tray utility that makes Explorer and selected system windows feel cleaner by applying adjustable transparency in real time.

It is written in C with the Win32 API. The app is distributed as a single executable: on first run it can install itself into the user profile, register the required certificate, create a highest-privilege startup task, and keep itself updated from GitHub Releases.

<p align="center">
  <img src="https://img.shields.io/badge/C-100%25-blue?style=flat-square" />
  <img src="https://img.shields.io/badge/Win32-API-blue?style=flat-square&logo=windows" />
  <img src="https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011-blue?style=flat-square" />
  <img src="https://img.shields.io/github/v/release/sunwookim05/Transparent-window?label=release&style=flat-square" />
  <img src="https://img.shields.io/github/license/sunwookim05/Transparent-window?style=flat-square" />
</p>

## Features

- Automatic Explorer transparency for supported Windows Explorer and shell windows.
- Manual transparency controls with configurable hotkeys:
  - default `Ctrl + Middle Click`: apply the selected preset to the active window.
  - default `Win + Middle Click`: restore the active window to full opacity.
  - default `Ctrl + Win + Mouse Wheel`: adjust the active window opacity step by step.
- Dark owner-drawn tray menu with compact popup panels for common settings.
- Optional popup/context menu transparency, enabled by default.
- The app's own tray menu and submenus follow the selected opacity even when external popup transparency is disabled.
- Tray menu opacity is applied when the menu opens; hovering or clicking is not required.
- English and Korean UI language support.
- Transparency presets:
  - `Solid`: 255
  - `Soft`: 200
  - `Glass`: 150
  - `Ghost`: 80
  - `Custom Alpha`: user-defined value from 60 to 255.
- Custom Alpha submenu with:
  - dark UI
  - vertical draggable slider
  - live alpha value (60–255) and immediate saving
  - live updates to enabled Explorer and popup transparency targets.
- Taskbar, Start menu and notification center transparency on Windows 11:
  - one shared opacity from 0 (completely clear) to 255, separate from the window presets
  - only backgrounds fade; icons and text stay fully opaque
  - also covers Search, the calendar, quick settings and notification banners
  - each of the three areas can be switched on or off.
- Clickable shortcut combinations inside the Hotkeys submenu, with automatic saving and visible recording state.
- Restore tracked windows' original opacity and layered styles on normal application exit.
- Dark uninstall confirmation dialog from the tray settings menu.
- Single-exe first-run setup:
  - copies itself to `%LOCALAPPDATA%\SystemTransparency\SystemTransparency.exe`
  - requests UAC when required
  - registers the bundled certificate
  - creates a Windows scheduled task with highest privileges for startup.
- GitHub Releases based auto update.
- Update log shortcut from the tray menu.

## Installation

1. Download `SystemTransparency.exe` from the latest release.
2. Run it once.
3. Approve the UAC prompt when the app performs first-run setup.
4. After setup, the installed copy starts from:

```text
%LOCALAPPDATA%\SystemTransparency\SystemTransparency.exe
```

The app then runs from the system tray and automatically starts on future logins.

## Usage

Right-click the tray icon to open the menu.

- Open `Setting > Preset > Custom Alpha` to adjust the vertical slider directly inside the submenu. Drag upward for more opacity or downward for more transparency. Changes save immediately; Up/Down adjust by one alpha step and Home/End select the endpoints.
- Open `Setting > Hotkeys` and click a shortcut combination directly inside the submenu to record, then hold modifier keys and middle-click (Apply/Restore) or scroll (Adjust). Recordings save immediately. Duplicate Apply/Restore combinations are rejected. Click the combination again or press Escape to cancel recording.
- The context menu stays open while adjusting the slider and recording shortcuts. Click outside to dismiss the menu. Escape cancels recording first, then returns through the menu levels. No separate settings windows open.
- Submenus prefer a consistent leftward cascade with a slight upward offset. Placement stays within the clicked monitor, and diagonal pointer travel preserves the submenu briefly instead of switching neighboring rows.

- `Setting > Explorer Auto Transparency`: enable or disable automatic transparency for supported Explorer windows.
- `Setting > Popup Menu Transparency`: enable or disable best-effort transparency for popup/context menus.
- `Setting > Run at Startup`: enable or disable the startup scheduled task.
- `Setting > Hotkeys`: record shortcut modifier keys inside the submenu.
- `Setting > Language`: choose System default, English, or Korean.
- `Setting > Preset`: choose the transparency level used by automatic mode and the apply-preset shortcut.
- `Setting > Preset > Custom Alpha`: choose an opacity from 60 to 255 inside the submenu.
- `Setting > Taskbar / Start / Notifications`: switch each area on or off and choose the opacity they share: `Clear` (0), `Ghost` (80), `Glass` (150), `Soft` (200), `Solid` (255), or any value from 0 to 255 with `Custom Alpha`. Choosing an opacity while all three are off turns them all on.
- `Setting > Uninstall`: remove the installed executable, startup task, app registry settings, and bundled certificate registration.
- `Check for Updates`: manually check the latest GitHub Release.
- `Open Log`: open the updater log file.

## Updating

System Transparency checks GitHub Releases and installs a newer `SystemTransparency.exe` when a newer version is available.

The update process is designed for the single-exe distribution model. The running app downloads the release asset, schedules replacement of the installed executable, and restarts into the updated version.

## Build

This project uses GCC/MinGW and the Windows resource compiler.

```powershell
.\build.ps1
```

The script first builds `ShellTap.dll`, which is embedded in the executable. The build links only the application's modules. Standalone utility modules are retained in the repository but excluded from the tray executable. To keep an existing executable, pass `-OutputPath build/SystemTransparency.check.exe`.

## Notes

- Some protected, game, GPU-accelerated, or security-sensitive windows may reject transparency changes.
- The app is optimized for Windows Explorer and common shell windows.
- Popup menu transparency is best effort on Windows 11. Classic Win32 menu windows are handled conservatively so context menus keep opening reliably.
- The tray context menu owns mouse capture and input handling, so editable submenu rows do not dismiss the menu as completed commands.
- To fade the taskbar, Start and notification center, the app loads a small DLL into the Windows shell processes that draw them. The normal look returns when the app exits. After uninstalling, a DLL that is still in use is deleted at the next restart.
- Only the taskbar option is available on Windows 10.
- Similar tools, such as TranslucentTB or the Windhawk Start menu and notification center stylers, change the same backgrounds. Use only one of them for each area.
- Administrator rights are required for first-run setup, certificate registration, and highest-privilege startup registration.

## License

Copyright (c) 2025-2026 Kim Sun Woo (sunwookim05).

MIT License. See [LICENSE](LICENSE).

This project includes source code and structural patterns derived from [Object-Oriented-C-Language](https://github.com/sunwookim05/Object-Oriented-C-Language), licensed under the MIT License.

## Author

- GitHub: [sunwookim05](https://github.com/sunwookim05)
- Repository: [sunwookim05/Transparent-window](https://github.com/sunwookim05/Transparent-window)
