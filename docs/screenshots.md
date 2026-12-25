# Capturing the examples

`tools/captureExamples.c` uses the production tray menu and embedded ShellTap module against the actual Windows shell. Its temporary background window provides a visible grid. It keeps all preview settings in memory and does not install the app, check for updates, change saved settings, or play audio. It publishes paused media metadata so Windows can show a media card; an existing session may be shown instead.

Run on an interactive Windows 11 desktop. Close popup menus before starting and leave the keyboard/mouse idle while it captures. The helper temporarily closes the installed tray app normally, then the script restores that app and the previous foreground window in a `finally` block. The helper also exits automatically after five minutes.

```powershell
./build.ps1 -OutputPath build/SystemTransparency-1.1.19.exe
gcc tools/captureExamples.c build/app_res.build.o src/Installer.c src/Updater.c src/Settings.c src/Transparency.c src/Tracker.c src/InputShare.c -Iinc -o build/captureExamples.exe -mwindows -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 -lruntimeobject -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra
./tools/captureExamples.ps1
```

The checked-in framing targets a 2560×1440 desktop with a bottom taskbar. Adjust the capture rectangles for a different resolution or taskbar layout. Review every image before publishing, especially Start, notifications, and media metadata, which may contain personal content.

The PNGs are screen captures, not mockups. Each before/after pair uses the same crop. Media examples include visual metadata only, with no audio recording.

## Dashboard captures

Run `./tools/captureDashboard.ps1 -OutputDirectory docs/images/1.6.0` to build the production preview and capture sixteen English/Korean views: transparency with defaults, transparency with six example values, general settings, PC sharing, four-in-a-row and 2×2 layouts, the shortcut menu, and recording. The custom settings window uses the shared Glass opacity, with a temporary neutral grid behind it so the window's own transparency is visible. The shortcut menu uses Solid for readability. The script captures the visible native windows from the screen.

The preview keeps edits in memory, uses a separate temporary sharing configuration, does not install/update the app, and installs no input hooks. Example values are 100%, 69%, 41%, 22%, 0% and 50%, backed by the existing stored alpha values. Existing user settings and sharing connections remain in place. The script restores the previous foreground window and exits the helper and grid after capture; the helper has a two-minute automatic exit.

The PC-sharing layout screenshots use three generic offline computer names and 125% mouse sensitivity, saved only under the preview's temporary registry key and removed on exit. Sharing stays disabled; no peer is contacted. These are the actual configuration controls and do not claim connections to physical PCs.

For the Explorer alpha change, run `./tools/captureDashboard.ps1 -AlphaOnly -OutputDirectory docs/images/1.3.1`. This captures six English/Korean views: default transparency controls, independent shell values, and the production right-click window-alpha slider. Explorer shows its exact alpha of 150, with limits 60 and 255. Shell rows retain percentage values. The popup is captured over the temporary grid while the dashboard is hidden, so background applications do not appear through it.

For automatic game protection, run `./tools/captureDashboard.ps1 -GamesOnly -OutputDirectory docs/images/1.4.0`. This captures four English/Korean views: Settings with game protection enabled, and a compact excerpt built from the three production Explorer/popup/game-protection menu rows. The menu is captured over the neutral grid while the dashboard is hidden. The preview does not scan games or launch them; these images document the actual configuration controls, not game-session compatibility.

For clipboard sharing, run `./tools/captureDashboard.ps1 -ClipboardOnly -OutputDirectory docs/images/1.5.0`. This captures eight English/Korean views: the row layout with both sharing switches enabled, a different PC with only text enabled, its production clipboard-menu rows, and the grid layout. The helper disables clipboard integration and networking, and keeps profiles under its temporary registry key. These are native controls with offline examples; they do not depict a physical file transfer. Clipboard integration tests use a separate window station with its own clipboard and temporary fixture files.

For main-PC audio sharing, run `./tools/captureDashboard.ps1 -AudioOnly -OutputDirectory docs/images/1.6.0`. This captures ten English/Korean views: main selection with a peer at 75%, a sub-PC main selection, that peer at 0%, and the main-selector and peer-audio menu rows. The helper disables audio endpoints, clipboard integration and networking. Its temporary profiles do not alter installed settings or start capture/playback. These native configuration captures show offline peers; they do not claim a physical listening test. Audio integration tests use real TLS and memory-only numeric PCM buffers; the optional `build/audioShare.test.exe --probe` initializes native WASAPI endpoints without starting them or accessing audio samples.

For remote media information, run `./tools/captureDashboard.ps1 -MediaOnly -OutputDirectory docs/images/1.7.0` for six English/Korean configuration views: Media info on, Media info off while audio stays on, and the peer's right-click menu. Run `./tools/captureMediaCard.ps1 -OutputDirectory docs/images/1.7.0` to build those six views and capture two additional native Windows Quick Settings cards using fabricated paused titles and a geometric placeholder image. The source-PC name is an offline example. No audio samples are captured or played, no physical peer is contacted, and installed settings remain unchanged.

The native-card helper opens/closes Win+A and restores foreground focus. Its default `-CardRect @(2200,850,350,180)` is a previously inspected crop for this 2560×1440 setup; adjust the rectangle for the Windows layout and review both images before publishing. The native panel retains the installed Windows display language. `tests/runMediaShare.ps1 -Native` separately checks real Windows registration, title/artist/album/artwork/timeline and all four transport events against synthetic peers without playing or controlling real music.
