# System Transparency

[English](https://github.com/sunwookim05/Transparent-window/blob/main/README.md) | [Korean](https://github.com/sunwookim05/Transparent-window/blob/main/translations/ko.md)

System Transparency is a lightweight Windows tray utility for adjustable transparency and sharing a keyboard and mouse between two PCs on the same local network.

It is written in C with the Win32 API. The app is distributed as a single executable: on first run it can install itself into the user profile, register the required certificate, create a highest-privilege startup task, and keep itself updated from GitHub Releases.

<p align="center">
  <img src="https://img.shields.io/badge/C-100%25-blue?style=flat-square" />
  <img src="https://img.shields.io/badge/Win32-API-blue?style=flat-square&logo=windows" />
  <img src="https://img.shields.io/badge/Platform-Windows%2010%20%2F%2011-blue?style=flat-square" />
  <img src="https://img.shields.io/github/v/release/sunwookim05/Transparent-window?label=release&style=flat-square" />
  <img src="https://img.shields.io/github/license/sunwookim05/Transparent-window?style=flat-square" />
</p>

## Features

- Left-click the tray icon for a minimal custom-frame window with **Transparency**, **PC sharing**, and **Settings** tabs. Its colors match the right-click menu, and the window itself follows Explorer's selected transparency.
- Keyboard and mouse sharing between two PCs on the same local IPv4 network:
  - enter the other computer's name; no secret key to type or copy
  - approve the first request on the other PC; subsequent connections remember the approved identity
  - cross the selected left/right screen edge to control the other PC, and cross back to return
  - toggle screen-edge switching with `Ctrl + Alt + Win` or its dashboard checkbox; turning it off returns control locally while keeping the connection
  - record a different screen-edge shortcut from either the dashboard or the right-click Hotkeys menu
  - emergency return with `Ctrl + Alt + F12` or the dashboard's **Return to this PC** button
  - automatic encrypted transport and release of held keys/buttons when a connection closes.
- Automatic Explorer transparency for supported Windows Explorer and shell windows.
- Manual transparency controls with configurable hotkeys:
  - default `Ctrl + Middle Click`: apply the selected preset to the active window.
  - default `Win + Middle Click`: restore the active window to full opacity.
  - default `Ctrl + Win + Mouse Wheel`: adjust the active window opacity step by step.
- Dark owner-drawn tray menu with compact popup panels for common settings.
- Optional popup/context menu transparency, enabled by default.
- The settings window, tray menu and submenus follow the selected Explorer opacity, including live changes made from either interface.
- Tray menu opacity is applied when the menu opens; hovering or clicking is not required.
- English and Korean UI language support.
- Transparency presets:
  - `Solid`: 0% transparent
  - `Soft`: 22% transparent
  - `Glass`: 41% transparent
  - `Ghost`: 69% transparent
  - `Custom Alpha`: 0–76% for windows.
- Custom Alpha submenu with:
  - dark UI
  - vertical draggable slider
  - live percentage display and immediate saving
  - live updates to enabled Explorer and popup transparency targets.
- Six independent system background controls on Windows 11: taskbar, hidden tray icons, Start/Search, notifications/calendar, quick settings, and the media card.
  - Each has its own switch, presets, and a live 0–100% transparency slider.
  - In the dashboard, turn the area on before adjusting its slider. Off rows show **Default** and retain their saved value. A right-click preset or slider enables only that area.
  - Backgrounds fade while icons, text, album art, and playback buttons remain visible.
  - Clear mode removes the target's XAML shadow as well as its background and border.
  - Existing shared shell settings migrate automatically to the separate controls.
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

Left-click the tray icon to open the dashboard. Right-click it for the existing compact menu.

- Open `Setting > Preset > Custom Alpha` to adjust the vertical slider inside the submenu. Drag upward for less transparency or downward for more. The percentage also updates Explorer and the settings window immediately. Up/Down adjust by one alpha step and Home/End select the endpoints.
- Open `Setting > Hotkeys` and click a shortcut combination directly inside the submenu to record, then hold modifier keys and middle-click (Apply/Restore) or scroll (Adjust). Recordings save immediately. Duplicate Apply/Restore combinations are rejected. Click the combination again or press Escape to cancel recording.
- The context menu stays open while adjusting the slider and recording shortcuts. Click outside to dismiss the menu. Escape cancels recording first, then returns through the menu levels. No separate settings windows open.
- Submenus prefer a consistent leftward cascade with a slight upward offset. Placement stays within the clicked monitor, and diagonal pointer travel preserves the submenu briefly instead of switching neighboring rows.

- `Setting > Explorer Auto Transparency`: enable or disable automatic transparency for supported Explorer windows.
- `Setting > Popup Menu Transparency`: enable or disable best-effort transparency for popup/context menus.
- `Setting > Run at Startup`: enable or disable the startup scheduled task.
- `Setting > Hotkeys`: record shortcut modifier keys inside the submenu.
- `Setting > Language`: choose System default, English, or Korean.
- `Setting > Preset`: choose the transparency level used by automatic mode and the apply-preset shortcut.
- `Setting > Preset > Custom Alpha`: choose a window transparency up to 76%.
- `Setting > System Backgrounds > [area]`: open **Taskbar**, **Hidden Tray Icons**, **Start / Search**, **Notifications / Calendar**, **Quick Settings**, or **Media Card**. Each submenu has **Enable Transparency**, five presets (**Clear** 100%, **Ghost** 69%, **Glass** 41%, **Soft** 22%, **Solid** 0%), and **Custom Alpha** (0–100%). Selecting a value enables only that area. Turning it off restores the Windows appearance and remembers its value.
- For example, set **Taskbar → Clear**, **Quick Settings → Solid**, and **Media Card → Ghost** to give each its own appearance.
- `Setting > Uninstall`: remove the installed executable, startup task, app registry settings, and bundled certificate registration.
- `Check for Updates`: manually check the latest GitHub Release.
- `Open Log`: open the updater log file.

Release history: [all versions](docs/releases/README.md).

## Dashboard and PC sharing

The compact settings window has no standard Windows title bar. Drag its top bar to move, resize from an edge, and close with **×** or Escape to keep the tray app running. **Transparency** controls Explorer's shared window preset and six independent shell backgrounds; **Settings** contains automatic modes, startup, language, and shortcut recording. Both the window and right-click menu show transparency as a percentage: **0% opaque → 100% clear**. Window transparency is capped at 76%.

The settings window itself uses the same opacity as Explorer. Moving the slider or choosing a preset in either interface updates the window, enabled Explorer targets, and open tray menu immediately. Existing saved alpha values are retained.

![Minimal settings with independent values](docs/images/1.2.3/dashboard-values-en.png)
![General settings and shortcuts](docs/images/1.2.3/settings-en.png)
![PC sharing settings](docs/images/1.2.3/pc-sharing-en.png)

1. Run version **1.2.2 or later on both Windows PCs** for the mouse-motion fixes, and use a private network profile on the same local network.
2. Left-click each tray icon, open **PC sharing**, and enable sharing.
3. Enter the other PC's **computer name**, shown as **This PC** in its dashboard, then click **Connect**.
4. On the other PC, review the requesting name/address and click **Allow sharing** once. There is no secret key to enter.
5. Move across the selected screen edge to control the other PC. Cross back or press **Ctrl + Alt + F12** to return. Changing the left/right position reconnects and updates the opposite position on the other PC.
6. Press **Ctrl + Alt + Win** to enable or disable screen-edge switching on this PC, or use **Screen edges** in the dashboard. Disabling returns any active control and keeps the connection open. The choice is saved per PC; both PCs must allow screen edges for takeover.

Version 1.2.2 sends Raw Input device deltas instead of subtracting cursor positions and accumulates received motion in order. Repeated legacy cursor coordinates produce no movement. Update **both PCs** to apply the sending and receiving fixes together.

To change the shortcut, click **Record screen-edge shortcut** in PC sharing, or open **right-click → Setting → Hotkeys** and click the same recording row. Press the desired combination, then release all keys to save. Use at least two modifiers alone, or modifiers plus a regular key, such as `Ctrl + Shift + K`. Escape or clicking again cancels. The menu stays open while recording, and both interfaces display the same saved combination. The right-click Setting menu also has a **Screen-edge switching** toggle and **PC sharing settings** shortcut.

![Right-click shortcut controls](docs/images/1.2.3/shortcut-menu-en.png)
![Recording a screen-edge shortcut inside the menu](docs/images/1.2.3/shortcut-recording-en.png)

Use **Disconnect** to end the current connection or **Forget saved PCs** to require approval again on this PC. The first version shares keyboard/mouse input for the signed-in desktop between two PCs. Clipboard/file transfer, the lock screen/UAC secure desktop, and IPv6-only networks are outside this version's scope.

The app creates its device identity automatically with Windows cryptography and remembers approved peer certificates. When sharing is enabled it adds a TCP 49433 firewall rule restricted to the application, **private networks**, and **LocalSubnet**. Disabling sharing closes its listener and removes that rule. No network listener or identity is created while sharing has never been enabled.

Validation includes real Windows TLS loopback connections, a complete input-sharing session with recorded input injection, Raw Input/no-drift regressions, and the production controls on a private desktop. UI tests cover shared Explorer/settings-window opacity, percentages, disabled rows, saved values, frameless dragging and recording. Physical mouse behavior still needs confirmation on the user's two PCs; see [1.2.3 notes](docs/releases/1.2.3.md).

## Screenshots

Actual Windows 11 captures using the production menu and shell module. The blue grid is a temporary background window that makes transparency visible. Each area was adjusted separately; media screenshots contain visual metadata only.

| Area | Windows appearance | Independently transparent |
| --- | --- | --- |
| Taskbar | ![Taskbar before](docs/images/1.1.19/taskbar-before.png) | ![Taskbar clear](docs/images/1.1.19/taskbar-clear.png) |
| Hidden tray icons | ![Hidden tray icons before](docs/images/1.1.19/hidden-icons-before.png) | ![Icons with a clear popup background](docs/images/1.1.19/hidden-icons-clear.png) |
| Start / Search | ![Start before](docs/images/1.1.19/start-before.png) | ![Start clear with opaque icons and labels](docs/images/1.1.19/start-clear.png) |
| Notifications / Calendar | ![Calendar before](docs/images/1.1.19/notifications-before.png) | ![Calendar clear](docs/images/1.1.19/notifications-clear.png) |
| Quick settings | ![Quick settings before](docs/images/1.1.19/quick-settings-before.png) | ![Quick settings clear](docs/images/1.1.19/quick-settings-clear.png) |
| Media card | ![Media card before](docs/images/1.1.19/quick-settings-before.png) | ![Media card clear](docs/images/1.1.19/media-clear.png) |

**Separate values:** the media card uses Ghost (80) while quick settings stays Solid (255).

<img src="docs/images/1.1.19/media-independent.png" alt="Media card at 80 and quick settings at 255" width="390" />

**Six separate menus and the media card's slider:**

![Independent background controls](docs/images/1.1.19/settings-overview.png)
![Media opacity slider](docs/images/1.1.19/media-slider.png)

<details>
<summary>Window opacity, hotkeys, and language options</summary>

![Window opacity slider](docs/images/1.1.19/window-slider.png)
![Configurable shortcut combinations](docs/images/1.1.19/hotkeys.png)
![Language options](docs/images/1.1.19/language.png)

</details>

See [1.1.19 release notes](docs/releases/1.1.19.md) for changes and validation. To reproduce captures, build the app and run [tools/captureExamples.ps1](tools/captureExamples.ps1) with its native helper; see [the capture guide](docs/screenshots.md).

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
- To fade the system backgrounds, the app loads a small DLL into the Windows shell processes that draw them. The normal look returns when the app exits. After uninstalling, a DLL that is still in use is deleted at the next restart.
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
