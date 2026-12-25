param([switch]$IncludeGui)

$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
try {
    $checks = @(
        'runUpdaterBuffer.ps1', 'runSettingsSupport.ps1', 'runSupportLifecycle.ps1',
        'runTrackerLifecycle.ps1', 'runInstallerLifecycle.ps1', 'runShellHosts.ps1', 'runInputShare.ps1', 'runInputShareGroup.ps1', 'runClipboardShare.ps1', 'runAudioShare.ps1', 'runMediaShare.ps1', 'runUpdateLifecycle.ps1'
    )
    foreach ($check in $checks) {
        $scriptPath = Join-Path $PSScriptRoot $check
        if (!(Test-Path -LiteralPath $scriptPath)) {
            Write-Output "Not present: $check"
            continue
        }
        Write-Output "Running $check"
        & powershell -NoProfile -ExecutionPolicy Bypass -File $scriptPath
        if ($LASTEXITCODE -ne 0) { throw "Failed: $check" }
    }
    if ($IncludeGui) {
        if (![Environment]::UserInteractive) { throw 'GUI tests requested without an interactive Windows session.' }
        foreach ($check in @('runCoreEfficiency.ps1', 'runGameProtection.ps1', 'runDashboard.ps1', 'runShareUi.ps1', 'runShellMenu.ps1', 'runShellTap.ps1', 'runTrayPopup.ps1')) {
            Write-Output "Running interactive $check"
            & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot $check)
            if ($LASTEXITCODE -ne 0) { throw "Failed: $check" }
        }
    } else {
        Write-Output 'Interactive GUI tests were not run. Use -IncludeGui in an interactive Windows desktop session.'
    }
} finally {
    Pop-Location
}
