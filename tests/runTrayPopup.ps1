$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    & gcc tests/trayMenuLayout.c -Iinc -o build/trayMenuLayout.test.exe -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Tray menu layout test build failed.' }
    & ./build/trayMenuLayout.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Tray menu layout checks failed.' }
    & gcc tests/trayPopup.c src/Installer.c src/Updater.c src/Settings.c src/Transparency.c src/Tracker.c src/InputShare.c -Iinc -o build/trayPopup.test.exe -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Tray popup test build failed.' }
    & ./build/trayPopup.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Tray popup interaction checks failed.' }
} finally {
    Pop-Location
}
