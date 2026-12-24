param([string]$OutputDirectory = 'docs/images/1.1.19', [switch]$MediaOnly)
$ErrorActionPreference = 'Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
Add-Type -AssemblyName System.Drawing
Add-Type -AssemblyName UIAutomationClient
Add-Type -AssemblyName UIAutomationTypes
Add-Type @'
using System;
using System.Runtime.InteropServices;
public static class CaptureNative {
    [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern IntPtr FindWindow(string cls,string title);
    [DllImport("user32.dll")] public static extern uint GetWindowThreadProcessId(IntPtr h,out uint pid);
    [DllImport("user32.dll")] public static extern bool PostThreadMessage(uint id,uint msg,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr h,uint msg,IntPtr w,IntPtr l);
    [DllImport("user32.dll")] public static extern void keybd_event(byte key,byte scan,uint flags,UIntPtr extra);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
    [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h,int command);
    [DllImport("user32.dll")] public static extern bool SetCursorPos(int x,int y);
    [DllImport("user32.dll")] public static extern void mouse_event(uint flags,uint x,uint y,uint data,UIntPtr extra);
}
'@
function Save-Capture([string]$Name,[int]$X,[int]$Y,[int]$Width,[int]$Height) {
    $bitmap = New-Object System.Drawing.Bitmap($Width,$Height)
    $graphics = [System.Drawing.Graphics]::FromImage($bitmap)
    try {
        $graphics.CopyFromScreen($X,$Y,0,0,$bitmap.Size)
        $bitmap.Save((Join-Path $script:destination "$Name.png"),[System.Drawing.Imaging.ImageFormat]::Png)
    } finally { $graphics.Dispose(); $bitmap.Dispose() }
}
function Press-Key([byte]$Key,[switch]$Windows) {
    if ($Windows) { [CaptureNative]::keybd_event(0x5b,0,0,[UIntPtr]::Zero) }
    [CaptureNative]::keybd_event($Key,0,0,[UIntPtr]::Zero)
    [CaptureNative]::keybd_event($Key,0,2,[UIntPtr]::Zero)
    if ($Windows) { [CaptureNative]::keybd_event(0x5b,0,2,[UIntPtr]::Zero) }
    Start-Sleep -Milliseconds 900
}
function Set-Background([int]$Area,[int]$Alpha) {
    & ./build/captureExamples.exe --set $Area $Alpha
    Start-Sleep -Milliseconds 700
}
function Click-Element($Element) {
    try {
        $invoke = $Element.GetCurrentPattern([System.Windows.Automation.InvokePattern]::Pattern)
        $invoke.Invoke()
        Start-Sleep -Milliseconds 1000
        return
    } catch { }
    $rect = $Element.Current.BoundingRectangle
    [CaptureNative]::SetCursorPos([int]($rect.X+$rect.Width/2),[int]($rect.Y+$rect.Height/2)) | Out-Null
    [CaptureNative]::mouse_event(2,0,0,0,[UIntPtr]::Zero)
    [CaptureNative]::mouse_event(4,0,0,0,[UIntPtr]::Zero)
    Start-Sleep -Milliseconds 900
}

$originalForeground = [CaptureNative]::GetForegroundWindow()
$running = Get-Process SystemTransparency -ErrorAction SilentlyContinue | Select-Object -First 1
$restartPath = if ($running) { $running.Path } else { $null }
$helper = $null
try {
    New-Item -ItemType Directory -Path $OutputDirectory -Force | Out-Null
    $script:destination = (Resolve-Path -LiteralPath $OutputDirectory).Path
    if ($running) {
        [uint32]$owner = 0
        $tray = [CaptureNative]::FindWindow('TransparencyTray',$null)
        $thread = [CaptureNative]::GetWindowThreadProcessId($tray,[ref]$owner)
        if (!$tray -or ![CaptureNative]::PostThreadMessage($thread,0x12,[IntPtr]::Zero,[IntPtr]::Zero)) { throw 'Unable to close the existing tray app normally.' }
        if (!$running.WaitForExit(5000)) { throw 'The running tray app did not exit.' }
    }
    [CaptureNative]::ShowWindow($originalForeground,6) | Out-Null
    $helper = Start-Process ./build/captureExamples.exe -WindowStyle Hidden -PassThru
    Start-Sleep -Seconds 2
    $previewWindow = [CaptureNative]::FindWindow('SystemTransparency.Capture',$null)
    [CaptureNative]::ShowWindow($previewWindow,5) | Out-Null
    [CaptureNative]::SetForegroundWindow($previewWindow) | Out-Null
    Start-Sleep -Milliseconds 500
    $taskbar = [System.Windows.Automation.AutomationElement]::FromHandle([CaptureNative]::FindWindow('Shell_TrayWnd',$null))
    $elements = $taskbar.FindAll([System.Windows.Automation.TreeScope]::Descendants,[System.Windows.Automation.Condition]::TrueCondition)
    $elements | ForEach-Object { '{0} | {1} | {2}' -f $_.Current.Name,$_.Current.AutomationId,$_.Current.BoundingRectangle } | Set-Content build/taskbar-elements.txt -Encoding utf8
    $taskbarRect = $taskbar.Current.BoundingRectangle
    $screenWidth = [int]$taskbarRect.Width
    $bottom = [int]($taskbarRect.Y+$taskbarRect.Height)
    $right = $screenWidth-620
    if ($MediaOnly) {
        Press-Key 0x41 -Windows
        Set-Background 4 255
        Set-Background 5 0
        Save-Capture media-clear ($screenWidth-400) ($bottom-610) 390 560
        Press-Key 0x1b
        return
    }
    $chevron = $elements | Where-Object { $_.Current.AutomationId -eq 'ChevronIcon' -or $_.Current.Name -match '숨겨진 아이콘|숨겨진 표시|Show hidden|Hidden icons' } | Select-Object -First 1
    if ($chevron) {
        Click-Element $chevron
        Save-Capture hidden-icons-before ($screenWidth-360) ($bottom-245) 340 195
        Set-Background 3 0
        Save-Capture hidden-icons-clear ($screenWidth-360) ($bottom-245) 340 195
        Press-Key 0x1b
    }
    $startButton = $elements | Where-Object { $_.Current.AutomationId -eq 'StartButton' } | Select-Object -First 1
    Click-Element $startButton
    Set-Background 0 -1
    Save-Capture taskbar-before 600 ([int]$taskbarRect.Y-24) ($screenWidth-600) ([int]$taskbarRect.Height+24)
    Set-Background 0 0
    Save-Capture taskbar-clear 600 ([int]$taskbarRect.Y-24) ($screenWidth-600) ([int]$taskbarRect.Height+24)
    Save-Capture start-before ([int]($screenWidth/2)-540) 520 790 750
    Set-Background 1 0
    Save-Capture start-clear ([int]($screenWidth/2)-540) 520 790 750
    Press-Key 0x1b
    Press-Key 0x41 -Windows
    Save-Capture quick-settings-before ($screenWidth-400) ($bottom-610) 390 560
    Set-Background 4 0
    Save-Capture quick-settings-clear ($screenWidth-400) ($bottom-610) 390 560
    Set-Background 4 255
    Set-Background 5 0
    Save-Capture media-clear ($screenWidth-400) ($bottom-610) 390 560
    Set-Background 4 255
    Set-Background 5 80
    Save-Capture media-independent ($screenWidth-400) ($bottom-610) 390 560
    Press-Key 0x1b
    Press-Key 0x4e -Windows
    Save-Capture notifications-before ($screenWidth-400) ($bottom-620) 390 570
    Set-Background 2 0
    Save-Capture notifications-clear ($screenWidth-400) ($bottom-620) 390 570
    Press-Key 0x1b
    & ./build/captureExamples.exe --menu
    Start-Sleep -Seconds 1
    Save-Capture settings-overview 1560 875 1000 395
    Press-Key 0x1b; Press-Key 0x1b; Press-Key 0x1b
    & ./build/captureExamples.exe --menu 5
    Start-Sleep -Seconds 1
    Save-Capture media-slider 1190 875 1370 395
    Press-Key 0x1b; Press-Key 0x1b; Press-Key 0x1b; Press-Key 0x1b; Press-Key 0x1b
    foreach ($entry in @(@(-2,'window-slider'),@(-3,'hotkeys'),@(-4,'language'))) {
        & ./build/captureExamples.exe --menu $entry[0]
        Start-Sleep -Seconds 1
        Save-Capture $entry[1] 1380 750 1180 600
        Press-Key 0x1b; Press-Key 0x1b; Press-Key 0x1b; Press-Key 0x1b
    }
    Write-Output "Captured real shell examples in $destination"
} finally {
    if ($helper -and !$helper.HasExited) {
        & ./build/captureExamples.exe --close
        if (!$helper.WaitForExit(5000)) { throw 'The capture helper did not exit normally.' }
    }
    if ($restartPath -and !(Get-Process SystemTransparency -ErrorAction SilentlyContinue)) { Start-Process -FilePath $restartPath -WindowStyle Hidden }
    [CaptureNative]::ShowWindow($originalForeground,9) | Out-Null
    [CaptureNative]::SetForegroundWindow($originalForeground) | Out-Null
    Pop-Location
}
