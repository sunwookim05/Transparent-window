# System Transparency

[English](https://github.com/sunwookim05/Transparent-window/blob/main/README.md) | [Korean](https://github.com/sunwookim05/Transparent-window/blob/main/translations/ko.md)

System Transparency is a lightweight Windows tray utility for adjustable transparency and sharing a keyboard, mouse, text clipboard, files, folders and system audio across up to four PCs on the same local network.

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
- Keyboard and mouse sharing across **up to four PCs total** on the same local IPv4 network:
  - enter the other computer's name; no secret key to type or copy
  - approve the first request on the other PC; subsequent connections remember the approved identity
  - save a **four-in-a-row or 2×2 layout on each PC**, then drag the four tiles to match your setup
  - cross a screen edge to control the adjacent connected PC, including vertical movement in 2×2
  - adjust outgoing mouse sensitivity from **25–300%**, enable automatic reconnection, and see each connection's status
  - toggle screen-edge switching with `Ctrl + Alt + Win` or its dashboard checkbox; turning it off returns control locally while keeping the connection
  - record a different screen-edge shortcut from either the dashboard or the right-click Hotkeys menu
  - emergency return with `Ctrl + Alt + F12` or the dashboard's **Return to this PC** button
  - automatic encrypted transport and release of held keys/buttons when a connection closes.
- Text clipboard and file/folder copying over approved PC-sharing connections, with separate text/file switches for each PC. Files stream when pasted, with current-file progress, cancellation and retry by pasting again.
- Select a main PC to hear the other connected PCs' system audio through its default speakers or headphones. Audio is opt-in at both ends, with a separate switch and receiving volume for each PC.
- Mirror a sharing PC's Windows media session into the main PC's Quick Settings media card: title, artist, album art, playback state and available timeline, with play/pause/previous/next routed back to that PC. Media information has its own per-PC switch.
- Automatic Explorer transparency for supported Windows Explorer and shell windows.
- Automatic game protection, enabled by default: recognized games are excluded from automatic and shortcut-driven window transparency, using local Windows and launcher installation records without a list of individual game titles.
- Manual transparency controls with configurable hotkeys:
  - default `Ctrl + Middle Click`: apply the selected preset to the active window.
  - default `Win + Middle Click`: restore the active window to full opacity.
  - default `Ctrl + Win + Mouse Wheel`: adjust the active window opacity step by step.
- Dark owner-drawn tray menu with compact popup panels for common settings.
- Optional popup/context menu transparency, enabled by default.
- The settings window, tray menu and submenus follow the selected Explorer opacity, including live changes made from either interface.
- Tray menu opacity is applied when the menu opens; hovering or clicking is not required.
- English and Korean UI language support.
- Explorer/window alpha presets:
  - `Solid`: 255
  - `Soft`: 200
  - `Glass`: 150
  - `Ghost`: 80
  - `Custom Alpha`: **60–255**, one alpha unit per step; 60 is most transparent and 255 is opaque.
- Custom Alpha submenu with:
  - dark UI
  - vertical draggable slider
  - live alpha display and immediate saving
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

- Open `Setting > Preset > Custom Alpha` to adjust the vertical slider inside the submenu. Drag upward toward **255** for less transparency or downward toward **60** for more. Explorer and the settings window update immediately. Up/Down adjust by one alpha step; Home selects 255 and End selects 60.
- Open `Setting > Hotkeys` and click a shortcut combination directly inside the submenu to record, then hold modifier keys and middle-click (Apply/Restore) or scroll (Adjust). Recordings save immediately. Duplicate Apply/Restore combinations are rejected. Click the combination again or press Escape to cancel recording.
- The context menu stays open while adjusting the slider and recording shortcuts. Click outside to dismiss the menu. Escape cancels recording first, then returns through the menu levels. No separate settings windows open.
- Submenus prefer a consistent leftward cascade with a slight upward offset. Placement stays within the clicked monitor, and diagonal pointer travel preserves the submenu briefly instead of switching neighboring rows.

- `Setting > Explorer Auto Transparency`: enable or disable automatic transparency for supported Explorer windows.
- `Setting > Popup Menu Transparency`: enable or disable best-effort transparency for popup/context menus.
- `Setting > Automatically protect games`: keep recognized games out of window transparency changes. The same switch is available in the dashboard's **Settings** tab.
- `Setting > Run at Startup`: enable or disable the startup scheduled task.
- `Setting > Hotkeys`: record shortcut modifier keys inside the submenu.
- `Setting > Language`: choose System default, English, or Korean.
- `Setting > Preset`: choose the transparency level used by automatic mode and the apply-preset shortcut.
- `Setting > Preset > Custom Alpha`: choose Explorer/window alpha from **60 to 255**.
- `Setting > System Backgrounds > [area]`: open **Taskbar**, **Hidden Tray Icons**, **Start / Search**, **Notifications / Calendar**, **Quick Settings**, or **Media Card**. Each submenu has **Enable Transparency**, five presets (**Clear** 100%, **Ghost** 69%, **Glass** 41%, **Soft** 22%, **Solid** 0%), and **Custom Alpha** (0–100%). Selecting a value enables only that area. Turning it off restores the Windows appearance and remembers its value.
- For example, set **Taskbar → Clear**, **Quick Settings → Solid**, and **Media Card → Ghost** to give each its own appearance.
- `Setting > Uninstall`: remove the installed executable, startup task, app registry settings, and bundled certificate registration.
- `Check for Updates`: manually check the latest GitHub Release.
- `Open Log`: open the updater log file.

Release history: [all versions](docs/releases/README.md).

## Automatic game protection

Game protection is on by default. It reads local Windows game registrations and installed-game metadata from Steam, Epic, GOG, Ubisoft, Blizzard, Riot, and supported publishers' Windows uninstall records. Games with their own launchers can be recognized through these records too; no individual game names or NVIDIA hardware are required. Recognition is based on metadata and executable paths, so unsupported or unregistered games can be missed, and incorrect install records can misclassify an app.

Recognized game windows skip automatic Explorer/popup transparency and the Apply, Restore and Adjust opacity shortcuts. Those mouse inputs continue to the game. If this app already changed a newly recognized window, it restores the original recorded opacity, layered style and color key. Shared Java and other runtime executables also require a supported game-rendering window class, so a registered runtime does not exclude every app that uses it.

Only recognized games are protected: an ordinary browser, video player or other app remains eligible when fullscreen. The background worker refreshes local metadata every 30 seconds and watches Windows game-registration changes; mouse input does not rescan installations. No code is loaded into game processes. This does not guarantee compatibility with every game or anti-cheat system.

![Game protection in the compact right-click menu](docs/images/1.4.0/game-menu-en.png)

See [1.4.0 release notes](docs/releases/1.4.0.md) for detection sources, validation and limitations.

## Dashboard and PC sharing

The compact settings window has no standard Windows title bar. Drag its top bar to move, resize from an edge, and close with **×** or Escape to keep the tray app running. **Transparency** controls Explorer's shared window preset and six independent shell backgrounds; **Settings** contains automatic modes, startup, language, and shortcut recording. Explorer/window controls show exact **alpha 60–255** in both interfaces: **60 most transparent, 255 opaque**. Each integer is selectable. System backgrounds use **0% opaque → 100% clear**.

The settings window itself uses the same opacity as Explorer. Moving the slider or choosing a preset in either interface updates the window, enabled Explorer targets, and open tray menu immediately. Existing saved alpha values are retained.

![Exact Explorer alpha and independent background values](docs/images/1.3.1/dashboard-values-en.png)
![General settings, game protection and shortcuts](docs/images/1.4.0/settings-en.png)
![Four-in-a-row PC layout and clipboard switches](docs/images/1.5.0/clipboard-sharing-en.png)
![2×2 PC layout](docs/images/1.5.0/pc-grid-en.png)

1. Update **every sharing PC to 1.3.2 or later** for the connection fixes. Versions 1.3.0–1.3.1 could close a successful outgoing TCP connection before starting TLS. The four-PC protocol is incompatible with 1.2.x. Use a private network profile on the same local network.
2. Left-click each tray icon, open **PC sharing**, and enable sharing.
3. Select a remote tile, enter the other PC's **computer name**, and click **Connect**. Repeat for up to three remote PCs. Review the requesting name/address and click **Allow sharing** on each receiving PC once; there is no secret key to enter.
4. Choose **Four in a row** or **2×2** and drag the tiles, including this PC, into position. A focused tile also supports **Ctrl + arrow keys**. Layout and positions are saved separately on each PC. Configure the peers you want to control from each source PC; layouts are not automatically copied to other machines.
5. Cross an edge toward the next connected tile to control it. In 2×2, top/bottom edges work too. Cross back or press **Ctrl + Alt + F12** to return. Only one source can control a receiving PC at a time.
6. Set **Mouse sensitivity** between **25% and 300%** on the sending PC. Raw Input movement retains fractional counts at low sensitivity, and received movement accumulates in order.
7. **Automatically reconnect** retries the original outgoing connections with a bounded delay. Each connection retries independently. **Disconnect** pauses outgoing retries for the selected PC until you click Connect, re-enable sharing, or restart. Turning automatic reconnection off keeps established connections open.
8. Use the tiles for per-PC status and retry countdowns. The tray tooltip shows connected computers out of four and the active PC.
9. Press **Ctrl + Alt + Win** to toggle screen-edge switching, or use **Screen edges**. Disabling returns control locally and keeps connections open. The choice is saved per PC; both sides must allow screen edges for takeover.

To change the shortcut, click **Record screen-edge shortcut** in PC sharing, or open **right-click → Setting → Hotkeys** and click the same recording row. Press the desired combination, then release all keys to save. Use at least two modifiers alone, or modifiers plus a regular key, such as `Ctrl + Shift + K`. Escape or clicking again cancels. The menu stays open while recording, and both interfaces display the same saved combination. The right-click Setting menu also has a **Screen-edge switching** toggle and **PC sharing settings** shortcut.

![Right-click shortcut controls](docs/images/1.2.3/shortcut-menu-en.png)
![Recording a screen-edge shortcut inside the menu](docs/images/1.2.3/shortcut-recording-en.png)

**Remove** clears the selected PC tile; **Forget approvals** clears saved peer approvals on this PC and ends its connections. Sharing covers the signed-in desktop, with this PC plus three configured peers. The lock screen/UAC secure desktop and IPv6-only networks are outside this version's scope.

The app creates its device identity automatically with Windows cryptography and remembers approved peer certificates. When sharing is enabled it adds a TCP 49433 firewall rule restricted to the application, **private networks**, and **LocalSubnet**. Disabling sharing closes its listener and removes that rule. No network listener or identity is created while sharing has never been enabled.

Validation uses the production TCP connection routine and real Windows TLS with recorded input injection: first incoming approval, simultaneous two-PC Connect, control in either direction, three simultaneous peers, row/grid handovers, held-key cleanup, competing controllers, per-link reconnects and capacity limits. Private-desktop UI tests cover layout dragging, sensitivity, automatic approval-window opening, shortcut recording, and shared Explorer/settings-window opacity. The layout screenshots show saved offline example names, not physical connections. Four physical PCs still need confirmation; see [1.3.2 notes](docs/releases/1.3.2.md).

## Clipboard, files and folders

Update both PCs to **1.5.0 or later**. In **PC sharing**, select the other PC's tile and set **Share text** and **Share files and folders** separately. Both default to on; the corresponding switch must be on at both ends of an approved connection. The same controls are in **right-click → Setting → Clipboard sharing → [PC]**. Changing one PC does not change the others. Older PCs retain keyboard/mouse sharing and show an upgrade hint for the clipboard feature.

Copy text normally, then paste it on a connected PC. To copy ordinary files or folders, use **Ctrl+C** in Explorer and **Ctrl+V** in the destination folder on the other PC. Directory structure and empty files/folders are retained. Windows handles destination selection and file-name conflict prompts. Cross-PC file operations always copy, including a source selection made with Cut.

Only file descriptors are shared on Copy. Windows reads file contents through virtual clipboard streams when a destination requests them, normally during Paste. The app shows current-file percentage and measured speed; Explorer provides its own overall folder-copy progress. Cancel from the dashboard, the peer's right-click submenu, or the Windows copy dialog. Paste again to retry; there is no persistent partial-transfer resume. The source app, connection and both file-sharing switches must remain available.

Clipboard updates start with new copies after sharing is enabled; the existing clipboard is not broadcast at startup. Received content is marked to prevent feedback loops. Content marked `ExcludeClipboardContentFromMonitorProcessing` is skipped. File traffic uses the same approved encrypted TCP connection on port 49433, with input packets prioritized. No extra port or file-staging cache is created.

This version supports plain Unicode text up to **1 MiB**, and file offers containing up to **4,096 entries**, including directories, with each relative item path shorter than **260 UTF-16 characters**. File sizes and stream offsets are 64-bit. Reparse points such as symbolic links, junctions and cloud placeholders are rejected. Rich text, images, clipboard history, virtual attachments without file-system paths, and automatic clipboard relaying through another PC are outside this version's scope. If a source file changes or an offer expires after subsequent copies, copy it again.

**20 GB files and uncompressed folders:** the 4,096 limit counts files/directories, not bytes. File contents stream in bounded chunks without buffering the entire file in memory. A folder containing a **20 GiB file (21,474,836,480 bytes)** is covered by the optional full-transfer check below; 20 GiB is a tested size, not a new file-size cap. Keep both apps and the source file available during copying, and allow enough space on the receiving PC. Interrupted copies are retried by pasting again.

![Text enabled and files disabled only for the selected PC](docs/images/1.5.0/clipboard-profile-en.png)
![The same per-PC options in the right-click menu](docs/images/1.5.0/clipboard-menu-en.png)

These are native controls with offline example peers. Validation uses four local production managers with real Windows TLS and a private clipboard, including Windows Shell folder copying, concurrent streams in both directions, cancellation/retry, revocation and sparse-file reads beyond 4 GiB. Physical two-PC clipboard/file copying still needs confirmation. See [1.5.0 notes](docs/releases/1.5.0.md).

## Hear other PCs on a main PC

Update participating PCs to **1.6.0 or later**. In **PC sharing**:

1. On the computer where you want to listen, set **Main PC → This PC**. The main-PC choice is saved and synchronized over approved connections; it can also be changed from another PC.
2. Connect each sub PC directly to that main PC. On the main PC, select each sub PC's tile and enable **Share audio**. On each sub PC, select the main PC's tile and enable **Share audio** there too.
3. On the main PC, adjust each selected sub PC's volume from **0–100%**. Zero mutes that stream; other PCs retain their own values. Use **None** to clear the main-PC selection, or turn off an individual audio switch.

Audio defaults to **off**, with no main PC selected. **Right-click → Setting → Share audio** provides the same main-PC selector and per-PC switches, plus Mute / 25 / 50 / 75 / 100% presets. The dashboard keeps the existing minimal frame and follows Explorer's opacity. Choosing a main PC does not change who controls the mouse or automatically create connections.

![Main PC with a selected sub PC at 75%](docs/images/1.6.0/audio-main-en.png)
![A sub PC selects the listening PC](docs/images/1.6.0/audio-sub-en.png)
![Mute one PC independently](docs/images/1.6.0/audio-muted-en.png)
![Main-PC selection in the right-click menu](docs/images/1.6.0/main-menu-en.png)
![Per-PC audio controls in the right-click menu](docs/images/1.6.0/audio-menu-en.png)

Uses standard [Windows WASAPI loopback](https://learn.microsoft.com/en-us/windows/win32/coreaudio/loopback-recording) to send the sub PC's default multimedia output to the main PC's default multimedia output. Microphones are excluded, and the sub PC's local speaker settings are retained. Up to three sub-PC streams are mixed on the main PC; the main does not capture or send its own output back. Default-device changes and recoverable device errors are retried automatically. Protected content, exclusive output and device-specific routing can limit what loopback provides.

Audio uses the existing approved TLS connection on TCP 49433. Input has priority, then bounded audio frames, then file fragments. The wire format is uncompressed 48 kHz stereo PCM16, approximately **1.54 Mbit/s per active sub PC** before transport overhead. Bounded buffering drops stale audio instead of accumulating a long delay; network and device buffering still add latency, so this is not a zero-latency gaming-audio link.

These are native configuration captures with offline example PCs. Four-manager tests use real Windows TLS and memory-only sample buffers; native WASAPI initialization was checked without starting capture or playback. Physical two-PC listening still needs confirmation. See [1.6.0 notes](docs/releases/1.6.0.md).

## Media information in Quick Settings

For this feature, update both PCs to **1.7.1 or later**. With the main PC and audio sharing configured, leave **Media info** enabled for the other PC at both ends. It defaults to on alongside the existing audio permission; audio itself still defaults to off. The same switch is in **right-click → Setting → Share audio → [PC]**. Turning off Media info keeps the audio stream available.

On Windows 11, open the main PC's **Quick Settings (Win+A)** to see the shared session's title, artist, album art, playback state and timeline when the source provides them. The artist line includes the source PC's name. Each of up to three connected sources has a separate Windows media session; Windows chooses the visible card and provides session switching. Play, Pause, Previous and Next are enabled only when the source player supports them and are sent back to that source. Muting its receiving volume keeps the card; disabling sharing, closing the source session or changing the main removes the corresponding card.

![Per-PC audio and media-information switches](docs/images/1.7.0/media-sharing-en.png)
![Media information disabled while audio stays enabled](docs/images/1.7.0/media-disabled-en.png)
![Equivalent right-click media-information switch](docs/images/1.7.0/media-menu-en.png)
![A paused fixture published to Windows Quick Settings](docs/images/1.7.0/quick-media-en.png)

The source must expose its current session through [Windows Global System Media Transport Controls](https://learn.microsoft.com/en-us/uwp/api/windows.media.control.globalsystemmediatransportcontrolssessionmanager). This API requires Windows 10 1809 or later; Quick Settings placement is controlled by Windows. Apps that do not provide media information continue sharing audio. Each PC contributes the session Windows currently selects, rather than every tab or player at once. No website scraping, media-file download or local-player key injection is used. Thumbnail streams are bounded to 512 KiB and 2,048×2,048 pixels; unsupported artwork is omitted while text remains available.

Screenshots use offline example peers and fabricated paused metadata; no music is played. Native Windows tests verify three published sessions, title/artist/album/artwork/timeline, and all four media commands over real TLS to memory-only source fixtures. Physical two-PC media mirroring still needs confirmation. See [1.7.1 notes](docs/releases/1.7.1.md).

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

![Window alpha slider, 60–255](docs/images/1.3.1/window-alpha-en.png)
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

For a full large-file clipboard check, run `./tests/runClipboardShare.ps1 -LargeFileGiB 20` on Windows. It transfers a folder containing a 20 GiB file through the production TLS and Windows Shell virtual-file path, then compares every destination byte. The source fixture is sparse with known data near the start, 4 GiB, 16 GiB and end; the whole logical file is streamed. The destination uses real disk space, so the runner requires the requested size plus 4 GiB free and removes its unique temporary folder afterward. The default test retains a small fixture. Both modes use a private window station and clipboard, with no contact to physical peers.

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
