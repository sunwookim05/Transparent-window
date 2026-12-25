param([switch]$Native,[switch]$ImplicitId)
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/mediaShare.c -Iinc -o build/mediaShare.test.exe -luser32 -lshell32 -lole32 -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Media sharing test build failed.' }
    if ($Native -and $ImplicitId) { & ./build/mediaShare.test.exe --native-implicit }
    elseif ($Native) { & ./build/mediaShare.test.exe --native }
    else { & ./build/mediaShare.test.exe }
    if ($LASTEXITCODE -ne 0) { throw 'Media sharing checks failed.' }
} finally { Pop-Location }
