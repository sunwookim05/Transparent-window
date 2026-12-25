param([string]$OutputDirectory = 'docs/images/1.7.0',[switch]$AlphaOnly,[switch]$GamesOnly,[switch]$ClipboardOnly,[switch]$AudioOnly,[switch]$MediaOnly)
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
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h,IntPtr after,int x,int y,int width,int height,uint flags);
    [DllImport("user32.dll")] public static extern bool RedrawWindow(IntPtr h,IntPtr rect,IntPtr region,uint flags);
    [DllImport("dwmapi.dll")] public static extern int DwmGetWindowAttribute(IntPtr h,uint attribute,out Rectangle rect,int size);
    [StructLayout(LayoutKind.Sequential)] public struct Rectangle { public int Left,Top,Right,Bottom; }
    public static IntPtr FindSurface(uint process,string className) {
        IntPtr found=IntPtr.Zero;
        EnumWindows((h,l)=>{
            uint pid; GetWindowThreadProcessId(h,out pid);
            StringBuilder name=new StringBuilder(128); GetClassName(h,name,128);
            if ((process==0 || pid==process) && name.ToString()==className) { found=h; return false; }
            return true;
        },IntPtr.Zero);
        return found;
    }
}
'@
function Save-NativeCapture([IntPtr]$Handle,[string]$Path,[switch]$FromScreen) {
    if ($FromScreen) { [DashboardCapture]::SetWindowPos($Handle,[IntPtr](-1),0,0,0,0,0x53) | Out-Null }
    [DashboardCapture]::RedrawWindow($Handle,[IntPtr]::Zero,[IntPtr]::Zero,0x185) | Out-Null
    Start-Sleep -Milliseconds 120
    $rect = New-Object DashboardCapture+Rectangle
    [DashboardCapture]::GetWindowRect($Handle,[ref]$rect) | Out-Null
    if ($FromScreen) {
        $frame = New-Object DashboardCapture+Rectangle
        if ([DashboardCapture]::DwmGetWindowAttribute($Handle,9,[ref]$frame,16) -eq 0) { $rect=$frame }
    }
    $bitmap = New-Object System.Drawing.Bitmap(($rect.Right-$rect.Left),($rect.Bottom-$rect.Top))
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    try {
        if ($FromScreen) { $graphics.CopyFromScreen($rect.Left,$rect.Top,0,0,$bitmap.Size) }
        else {
            $dc = $graphics.GetHdc()
            try {
                if (![DashboardCapture]::PrintWindow($Handle,$dc,2)) { throw 'Native UI capture failed.' }
            } finally { $graphics.ReleaseHdc($dc) }
        }
        $bitmap.Save($Path,[System.Drawing.Imaging.ImageFormat]::Png)
    } finally { $graphics.Dispose(); $bitmap.Dispose() }
}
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
    & gcc tools/previewDashboard.c build/dashboard.preview.res.o src/Installer.c src/Updater.c src/Settings.c src/Transparency.c src/Tracker.c -Iinc `
        -o build/previewDashboard.exe -mwindows -luser32 -lgdi32 -lshell32 -lcomctl32 -lwinhttp -lshlwapi -ldwmapi -lole32 `
        -lws2_32 -liphlpapi -lsecur32 -lcrypt32 -lncrypt -Wall -Wextra -Werror
    if ($LASTEXITCODE -ne 0) { throw 'Dashboard preview build failed.' }
    [DashboardCapture]::ShowWindow($originalWindow,6) | Out-Null
    $helper = Start-Process ./build/previewDashboard.exe -WindowStyle Hidden -PassThru
    Start-Sleep -Milliseconds 1200
    $window = [DashboardCapture]::FindSurface($helper.Id,'SystemTransparency.Dashboard')
    if ($window -eq [IntPtr]::Zero) { throw 'Dashboard preview unavailable.' }
    [DashboardCapture]::ShowWindow($window,5) | Out-Null
    [DashboardCapture]::SetForegroundWindow($window) | Out-Null
    foreach ($language in @('ko','en')) {
        & ./build/previewDashboard.exe --language $language
        if($MediaOnly) {
            & ./build/previewDashboard.exe --layout row
            & ./build/previewDashboard.exe --audio-profile 1
            foreach($enabled in @(1,0)) {
                & ./build/previewDashboard.exe --media-enabled $enabled
                $name=if($enabled){'media-sharing'}else{'media-disabled'}
                Save-NativeCapture $window (Join-Path $destination "$name-$language.png") -FromScreen
            }
            & ./build/previewDashboard.exe --media-enabled 1
            & ./build/previewDashboard.exe --audio-menu 1
            Start-Sleep -Milliseconds 350
            $popup=[DashboardCapture]::FindSurface($helper.Id,'TransparencyContextSurface')
            if($popup -eq [IntPtr]::Zero){throw 'Media menu preview unavailable.'}
            Save-NativeCapture $popup (Join-Path $destination "media-menu-$language.png") -FromScreen
            & ./build/previewDashboard.exe --page 1
            Start-Sleep -Milliseconds 250
            continue
        }
        if ($AudioOnly) {
            & ./build/previewDashboard.exe --layout row
            foreach ($profile in @(1,2,3)) {
                & ./build/previewDashboard.exe --audio-profile $profile
                Start-Sleep -Milliseconds 250
                $name=@('audio-main','audio-sub','audio-muted')[$profile-1]
                Save-NativeCapture $window (Join-Path $destination "$name-$language.png") -FromScreen
            }
            & ./build/previewDashboard.exe --audio-profile 1
            foreach ($menu in @(0,1)) {
                & ./build/previewDashboard.exe --audio-menu $menu
                Start-Sleep -Milliseconds 350
                $popup=[DashboardCapture]::FindSurface($helper.Id,'TransparencyContextSurface')
                if ($popup -eq [IntPtr]::Zero) { throw 'Audio menu preview unavailable.' }
                $name=if ($menu) { 'audio-menu' } else { 'main-menu' }
                Save-NativeCapture $popup (Join-Path $destination "$name-$language.png") -FromScreen
                & ./build/previewDashboard.exe --page 1
                Start-Sleep -Milliseconds 250
            }
            continue
        }
        if ($ClipboardOnly) {
            & ./build/previewDashboard.exe --layout row
            foreach ($profile in @(1,2)) {
                & ./build/previewDashboard.exe --clipboard-profile $profile
                Start-Sleep -Milliseconds 250
                $name=if ($profile -eq 1) { "clipboard-sharing-$language.png" } else { "clipboard-profile-$language.png" }
                Save-NativeCapture $window (Join-Path $destination $name) -FromScreen
            }
            & ./build/previewDashboard.exe --clipboard-menu
            Start-Sleep -Milliseconds 400
            $popup=[DashboardCapture]::FindSurface($helper.Id,'TransparencyContextSurface')
            if ($popup -eq [IntPtr]::Zero) { throw 'Clipboard menu preview unavailable.' }
            Save-NativeCapture $popup (Join-Path $destination "clipboard-menu-$language.png") -FromScreen
            & ./build/previewDashboard.exe --page 1
            & ./build/previewDashboard.exe --layout grid
            & ./build/previewDashboard.exe --clipboard-profile 1
            Save-NativeCapture $window (Join-Path $destination "pc-grid-$language.png") -FromScreen
            continue
        }
        $pages = if ($GamesOnly) { @(2) } elseif ($AlphaOnly) { @(0) } else { @(0,1,2) }
        foreach ($page in $pages) {
            & ./build/previewDashboard.exe --page $page
            Start-Sleep -Milliseconds 400
            $name = if ($page -eq 2) { "settings-$language.png" } elseif ($page -eq 1) { "pc-sharing-$language.png" } else { "dashboard-$language.png" }
            Save-NativeCapture $window (Join-Path $destination $name) -FromScreen
            if ($page -eq 0) {
                & ./build/previewDashboard.exe --example 1
                Save-NativeCapture $window (Join-Path $destination "dashboard-values-$language.png") -FromScreen
                & ./build/previewDashboard.exe --example 0
            }
            if ($page -eq 1) {
                foreach ($layout in @('row','grid')) {
                    & ./build/previewDashboard.exe --layout $layout
                    Start-Sleep -Milliseconds 200
                    Save-NativeCapture $window (Join-Path $destination "pc-$layout-$language.png") -FromScreen
                }
            }
        }
        if ($GamesOnly) {
            & ./build/previewDashboard.exe --games-menu
            Start-Sleep -Milliseconds 400
            $popup = [DashboardCapture]::FindSurface($helper.Id,'TransparencyContextSurface')
            if (!$popup) { throw 'Game protection menu preview unavailable.' }
            Save-NativeCapture $popup (Join-Path $destination "game-menu-$language.png") -FromScreen
            & ./build/previewDashboard.exe --page 2
            continue
        }
        if ($AlphaOnly) {
            & ./build/previewDashboard.exe --window-alpha
            Start-Sleep -Milliseconds 400
            $popup = [DashboardCapture]::FindSurface($helper.Id,'TransparencyContextSurface')
            if (!$popup) { throw 'Window alpha preview unavailable.' }
            Save-NativeCapture $popup (Join-Path $destination "window-alpha-$language.png") -FromScreen
            & ./build/previewDashboard.exe --page 0
            continue
        }
        & ./build/previewDashboard.exe --shortcuts
        Start-Sleep -Milliseconds 400
        $popup = [DashboardCapture]::FindSurface($helper.Id,'TransparencyContextSurface')
        if (!$popup) { throw 'Shortcut menu preview unavailable.' }
        Save-NativeCapture $popup (Join-Path $destination "shortcut-menu-$language.png") -FromScreen
        & ./build/previewDashboard.exe --record-shortcut
        Start-Sleep -Milliseconds 200
        Save-NativeCapture $popup (Join-Path $destination "shortcut-recording-$language.png") -FromScreen
        & ./build/previewDashboard.exe --page 1
        Start-Sleep -Milliseconds 150
    }
    $viewCount = if ($MediaOnly) { 6 } elseif ($AudioOnly) { 10 } elseif ($ClipboardOnly) { 8 } elseif ($GamesOnly) { 4 } elseif ($AlphaOnly) { 6 } else { 16 }
    Write-Output "Captured $viewCount production UI views in $destination"
} finally {
    if ($helper -and !$helper.HasExited) { & ./build/previewDashboard.exe --close; $helper.WaitForExit(5000) | Out-Null }
    [DashboardCapture]::ShowWindow($originalWindow,9) | Out-Null
    [DashboardCapture]::SetForegroundWindow($originalWindow) | Out-Null
    Pop-Location
}
