param([string]$OutputDirectory = 'docs/images/1.2.0')
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;
using System.Runtime.InteropServices;
using System.Text;
public static class DashboardCapture {
    public delegate bool WindowProc(IntPtr h,IntPtr l);
    [DllImport("user32.dll")] public static extern bool EnumWindows(WindowProc proc,IntPtr l);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
    [DllImport("user32.dll",CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h,StringBuilder text,int size);
    [DllImport("user32.dll")] public static extern bool GetWindowRect(IntPtr h,out Rectangle rect);
    [DllImport("user32.dll")] public static extern bool PrintWindow(IntPtr h,IntPtr dc,uint flags);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h,int command);
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [StructLayout(LayoutKind.Sequential)] public struct Rectangle { public int Left,Top,Right,Bottom; }
    public static IntPtr FindDashboard(uint process) {
        IntPtr found=IntPtr.Zero;
        EnumWindows((h,l)=>{
            uint pid; GetWindowThreadProcessId(h,out pid);
            StringBuilder name=new StringBuilder(128); GetClassName(h,name,128);
            if (pid==process && name.ToString()=="SystemTransparency.Dashboard") { found=h; return false; }
            return true;
        },IntPtr.Zero);
        return found;
    }
}
'@
$helper = $null
$originalWindow = [DashboardCapture]::GetForegroundWindow()
try {
    New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
    if (!(Test-Path -LiteralPath build/ShellTap.dll)) {
        & ./build.ps1 -OutputPath build/SystemTransparency.preview-build.exe
        if ($LASTEXITCODE -ne 0) { throw 'Dashboard preview dependency build failed.' }
    }
    $destination = (Resolve-Path -LiteralPath $OutputDirectory).Path
    & windres res/app.rc -O coff -o build/dashboard.preview.res.o
    if ($LASTEXITCODE -ne 0) { throw 'Dashboard preview resource build failed.' }
    & gcc tools/previewDashboard.c build/dashboard.preview.res.o src/Installer.c src/Updater.c src/Settings.c src/Transparency.c src/Tracker.c src/InputShare.c -Iinc `
        -o build/previewDashboard.exe -mwindows -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 `
        -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Dashboard preview build failed.' }
    [DashboardCapture]::ShowWindow($originalWindow,6) | Out-Null
    $helper = Start-Process ./build/previewDashboard.exe -WindowStyle Hidden -PassThru
    Start-Sleep -Milliseconds 1200
    $window = [DashboardCapture]::FindDashboard($helper.Id)
    if (!$window) { throw 'Dashboard preview unavailable. Disable sharing before capturing its preview.' }
    [DashboardCapture]::ShowWindow($window,5) | Out-Null
    [DashboardCapture]::SetForegroundWindow($window) | Out-Null
    foreach ($language in @('ko','en')) {
        & ./build/previewDashboard.exe --language $language
        foreach ($page in @(0,1)) {
            & ./build/previewDashboard.exe --page $page
            Start-Sleep -Milliseconds 400
            $rect = New-Object DashboardCapture+Rectangle
            [DashboardCapture]::GetWindowRect($window,[ref]$rect) | Out-Null
            $bitmap = New-Object System.Drawing.Bitmap(($rect.Right-$rect.Left),($rect.Bottom-$rect.Top))
            $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
            try {
                $dc = $graphics.GetHdc()
                try {
                    if (![DashboardCapture]::PrintWindow($window,$dc,2)) { throw 'Native dashboard capture failed.' }
                } finally { $graphics.ReleaseHdc($dc) }
                $name = if ($page) { "pc-sharing-$language.png" } else { "dashboard-$language.png" }
                $bitmap.Save((Join-Path $destination $name),[System.Drawing.Imaging.ImageFormat]::Png)
            } finally { $graphics.Dispose(); $bitmap.Dispose() }
        }
    }
    Write-Output "Captured four production dashboard views in $destination"
} finally {
    if ($helper -and !$helper.HasExited) { & ./build/previewDashboard.exe --close; $helper.WaitForExit(5000) | Out-Null }
    [DashboardCapture]::ShowWindow($originalWindow,9) | Out-Null
    [DashboardCapture]::SetForegroundWindow($originalWindow) | Out-Null
    Pop-Location
}
