$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/installerPaths.c -Iinc -o build/installerPaths.test.exe -luser32 -lshell32 -lshlwapi -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Installer path test build failed.' }
    & ./build/installerPaths.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Installer path tests failed.' }
    & gcc tests/coreEfficiency.c src/Installer.c src/Updater.c src/Settings.c src/Tracker.c src/InputShare.c -Iinc `
        -o build/coreEfficiency.test.exe -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Core efficiency test build failed.' }
    & ./build/coreEfficiency.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Core efficiency tests failed.' }
} finally {
    Pop-Location
}
