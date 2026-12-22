param(
    [string]$OutputPath = 'SystemTransparency.exe'
)

$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    $resourceObject = 'build/app_res.build.o'
    & windres res/app.rc -O coff -o $resourceObject
    if ($LASTEXITCODE -ne 0) { throw 'Resource build failed.' }

    # These are the complete executable dependencies. The standalone utility
    # modules remain available in src but are not used by the tray application.
    $sources = @(
        'src/main.c', 'src/App.c', 'src/Installer.c', 'src/Updater.c',
        'src/Settings.c', 'src/Transparency.c', 'src/Tracker.c'
    )
    & gcc @sources $resourceObject -Iinc -o $OutputPath -mwindows `
        -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -Wall -Wextra
    if ($LASTEXITCODE -ne 0) { throw 'Application build failed.' }
} finally {
    Pop-Location
}
