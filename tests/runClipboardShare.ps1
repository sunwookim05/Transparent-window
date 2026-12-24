$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/clipboardShare.c -Iinc -o build/clipboardShare.test.exe -luser32 -lshell32 -lole32 -luuid -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard sharing test build failed.' }
    & ./build/clipboardShare.test.exe
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard sharing checks failed.' }
} finally { Pop-Location }
