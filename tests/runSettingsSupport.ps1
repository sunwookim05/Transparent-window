$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    if (!(Test-Path -LiteralPath build)) { New-Item -ItemType Directory -Path build | Out-Null }
    & gcc tests/settingsValidation.c -Iinc -o build/settingsValidation.test.exe -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Settings validation test build failed.' }
    & ./build/settingsValidation.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Settings validation checks failed.' }
    & gcc tests/supportOutput.c src/System.c -Iinc -o build/supportOutput.test.exe -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Support output test build failed.' }
    & ./build/supportOutput.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Support output checks failed.' }
} finally {
    Pop-Location
}
