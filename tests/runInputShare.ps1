$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/inputShare.c -Iinc -o build/inputShare.test.exe -luser32 -lshell32 -lole32 -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Input sharing test build failed.' }
    & ./build/inputShare.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Input sharing tests failed.' }
} finally {
    Pop-Location
}
