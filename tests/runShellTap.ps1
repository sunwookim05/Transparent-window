$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc src/ShellTap.c -shared -Iinc -O2 -s -o build/shellTap.test.dll -static-libgcc `
        -lole32 -loleaut32 -luuid -luser32 -lruntimeobject -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Shell module test build failed.' }
    & windres tests/shellTap.rc -O coff -o build/shellTap.test.res.o
    if ($LASTEXITCODE -ne 0) { throw 'Shell test manifest build failed.' }
    & gcc -municode tests/shellTap.c build/shellTap.test.res.o -o build/shellTap.test.exe `
        -lole32 -loleaut32 -luuid -luser32 -lgdi32 -lruntimeobject -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Shell test build failed.' }
    & ./build/shellTap.test.exe build/shellTap.test.dll
    if ($LASTEXITCODE -ne 0) { throw 'Shell background checks failed.' }
} finally {
    Pop-Location
}
