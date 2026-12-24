$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    & gcc tests/shareUi.c src/Installer.c src/Updater.c src/Settings.c src/Transparency.c src/Tracker.c -Iinc `
        -o build/shareUi.test.exe -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 `
        -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Sharing UI test build failed.' }
    & ./build/shareUi.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Sharing UI tests failed.' }
} finally { Pop-Location }
