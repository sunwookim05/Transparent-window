$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/trackerLifecycle.c -Iinc -o build/trackerLifecycle.test.exe -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Tracker lifecycle test build failed.' }
    & ./build/trackerLifecycle.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Tracker lifecycle checks failed.' }
} finally {
    Pop-Location
}
