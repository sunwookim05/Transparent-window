param(
    [string]$OutputPath = 'SystemTransparency.exe'
)

$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    $resourceObject = 'build/app_res.build.o'
    # Attached to the Windows 11 shell processes; app.rc embeds it below.
    & gcc src/ShellTap.c -shared -Iinc -O2 -s -o build/ShellTap.dll -static-libgcc `
        -lole32 -loleaut32 -luuid -luser32 -lruntimeobject -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Shell module build failed.' }
    & windres res/app.rc -O coff -o $resourceObject
    if ($LASTEXITCODE -ne 0) { throw 'Resource build failed.' }

    # These are the complete executable dependencies. The standalone utility
    # modules remain available in src but are not used by the tray application.
    $sources = @(
        'src/main.c', 'src/App.c', 'src/Installer.c', 'src/Updater.c',
        'src/Settings.c', 'src/Transparency.c', 'src/Tracker.c', 'src/InputShare.c'
    )
    & gcc @sources $resourceObject -Iinc -o $OutputPath -mwindows `
        -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 `
        -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Application build failed.' }
} finally {
    Pop-Location
}
