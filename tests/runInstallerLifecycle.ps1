$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/installerLifecycle.c -Iinc -o build/installerLifecycle.test.exe -luser32 -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Installer lifecycle test build failed.' }
    & ./build/installerLifecycle.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Installer lifecycle checks failed.' }
} finally {
    Pop-Location
}
