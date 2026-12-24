$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/dashboard.c src/Installer.c src/Updater.c src/Settings.c src/Transparency.c src/Tracker.c src/InputShare.c -Iinc `
        -o build/dashboard.test.exe -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 `
        -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Dashboard test build failed.' }
    & ./build/dashboard.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Dashboard checks failed.' }
} finally {
    Pop-Location
}
