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

Run `./tools/captureDashboard.ps1` to build the production dashboard preview and capture English/Korean dashboard and PC-sharing views with Win32 PrintWindow. The preview keeps transparency edits in memory, does not install or update the app, and does not install input hooks. Start with PC sharing disabled; the helper refuses to start if sharing is already enabled. The script restores the previous foreground window and exits the helper after capture. The helper has a two-minute automatic exit.

The PC-sharing screenshots show the actual disconnected configuration screen. They do not claim a connection to a second physical PC.
