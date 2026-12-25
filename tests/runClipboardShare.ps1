param([ValidateRange(0,20)][int]$LargeFileGiB=0)
$ErrorActionPreference='Stop'
$previousFixture=$env:SYSTEMTRANSPARENCY_TEST_FIXTURE
$largeFixture=$null
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & gcc tests/clipboardShare.c -Iinc -o build/clipboardShare.test.exe -luser32 -lshell32 -lole32 -luuid -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard sharing test build failed.' }
    if ($LargeFileGiB) {
        $tempRoot=[IO.Path]::GetFullPath([IO.Path]::GetTempPath()).TrimEnd('\')
        $largeFixture=Join-Path $tempRoot ('Transparency.Clipboard.Large.'+[Guid]::NewGuid().ToString('N'))
        $drive=New-Object IO.DriveInfo([IO.Path]::GetPathRoot($largeFixture))
        if ($drive.AvailableFreeSpace -lt ($LargeFileGiB+4)*1GB) { throw 'Not enough free space for the full-size destination plus 4 GiB headroom.' }
        $env:SYSTEMTRANSPARENCY_TEST_FIXTURE=$largeFixture
        & ./build/clipboardShare.test.exe $LargeFileGiB
    } else { & ./build/clipboardShare.test.exe }
    if ($LASTEXITCODE -ne 0) { throw 'Clipboard sharing checks failed.' }
} finally {
    $env:SYSTEMTRANSPARENCY_TEST_FIXTURE=$previousFixture
    if ($largeFixture -and (Test-Path -LiteralPath $largeFixture)) {
        $resolved=[IO.Path]::GetFullPath($largeFixture)
        if ([IO.Path]::GetDirectoryName($resolved) -cne $tempRoot -or [IO.Path]::GetFileName($resolved) -notmatch '^Transparency\.Clipboard\.Large\.[a-f0-9]{32}$') { throw 'Unexpected temporary fixture path; cleanup stopped.' }
        Remove-Item -LiteralPath $resolved -Recurse -Force
    }
    Pop-Location
}
