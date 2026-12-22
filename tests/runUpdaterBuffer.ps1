$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/updaterBuffer.c -Iinc -o build/updaterBuffer.test.exe -lwinhttp -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Updater buffer test build failed.' }
    & ./build/updaterBuffer.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Updater buffer checks failed.' }
} finally {
    Pop-Location
}
