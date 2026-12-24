$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/shellHosts.c src/Installer.c src/Updater.c src/Settings.c src/Transparency.c src/Tracker.c src/InputShare.c -Iinc `
        -o build/shellHosts.test.exe -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Shell process test build failed.' }
    & ./build/shellHosts.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Shell process checks failed.' }
} finally {
    Pop-Location
}
