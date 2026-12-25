param([string]$OutputDirectory='docs/images/1.7.0',[int[]]$CardRect=@(2200,850,350,180))
$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot -Parent)
Add-Type -AssemblyName System.Drawing
Add-Type @'
using System;using System.Text;using System.Runtime.InteropServices;
public static class MediaCardCapture {
 [DllImport("user32.dll")]public static extern IntPtr GetForegroundWindow();
 [DllImport("user32.dll",CharSet=CharSet.Unicode)]public static extern int GetClassName(IntPtr h,StringBuilder text,int size);
 [DllImport("user32.dll")]public static extern void keybd_event(byte key,byte scan,uint flags,UIntPtr extra);
 [DllImport("user32.dll")]public static extern bool SetForegroundWindow(IntPtr h);
 [DllImport("user32.dll")]static extern IntPtr GetDC(IntPtr h);
 [DllImport("user32.dll")]static extern int ReleaseDC(IntPtr h,IntPtr dc);
 [DllImport("gdi32.dll")]static extern bool BitBlt(IntPtr target,int x,int y,int width,int height,IntPtr source,int sx,int sy,uint flags);
 public static bool Copy(IntPtr target,int x,int y,int width,int height){IntPtr source=GetDC(IntPtr.Zero);try{return BitBlt(target,0,0,width,height,source,x,y,0x40cc0020);}finally{ReleaseDC(IntPtr.Zero,source);}}
 public static string ForegroundClass(){var b=new StringBuilder(128);GetClassName(GetForegroundWindow(),b,128);return b.ToString();}
 public static void Escape(){keybd_event(27,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(40);keybd_event(27,0,2,UIntPtr.Zero);}
 public static void Open(){keybd_event(91,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(60);keybd_event(65,0,0,UIntPtr.Zero);System.Threading.Thread.Sleep(60);keybd_event(65,0,2,UIntPtr.Zero);System.Threading.Thread.Sleep(60);keybd_event(91,0,2,UIntPtr.Zero);}
}
'@
$helper=$null
$original=[MediaCardCapture]::GetForegroundWindow()
try {
    if($CardRect.Count -ne 4 -or $CardRect[2] -lt 1 -or $CardRect[3] -lt 1){throw 'CardRect requires x,y,width,height for an inspected screen layout.'}
    & ./tools/captureDashboard.ps1 -MediaOnly -OutputDirectory $OutputDirectory
    if(!$?){throw 'Dashboard/media preview build failed.'}
    $destination=(Resolve-Path -LiteralPath $OutputDirectory).Path
    foreach($language in @('ko','en')) {
        if([MediaCardCapture]::ForegroundClass() -eq 'ControlCenterWindow'){[MediaCardCapture]::Escape();Start-Sleep -Milliseconds 200}
        $helper=Start-Process ./build/previewDashboard.exe -WindowStyle Hidden -PassThru
        Start-Sleep -Milliseconds 700
        & ./build/previewDashboard.exe --language $language
        & ./build/previewDashboard.exe --media 1
        if($LASTEXITCODE -ne 0){throw 'Paused native metadata fixture failed.'}
        Start-Sleep -Milliseconds 300
        [MediaCardCapture]::Open()
        Start-Sleep -Milliseconds 1200
        if([MediaCardCapture]::ForegroundClass() -ne 'ControlCenterWindow'){
            [MediaCardCapture]::Open();Start-Sleep -Milliseconds 900
        }
        if([MediaCardCapture]::ForegroundClass() -ne 'ControlCenterWindow'){throw 'Quick Settings did not open.'}
        $bitmap=New-Object Drawing.Bitmap($CardRect[2],$CardRect[3])
        $graphics=[Drawing.Graphics]::FromImage($bitmap)
        try {
            $dc=$graphics.GetHdc()
            try{if(![MediaCardCapture]::Copy($dc,$CardRect[0],$CardRect[1],$CardRect[2],$CardRect[3])){throw 'Native media capture failed.'}}finally{$graphics.ReleaseHdc($dc)}
            $bitmap.Save((Join-Path $destination "quick-media-$language.png"),[Drawing.Imaging.ImageFormat]::Png)
        } finally {$graphics.Dispose();$bitmap.Dispose()}
        [MediaCardCapture]::Escape()
        & ./build/previewDashboard.exe --close
        if(!$helper.WaitForExit(3000)){throw 'Native media preview did not close.'}
        $helper=$null
    }
    'Captured six configuration views and two native paused media cards. Review card framing and fixture titles before publishing.'
} finally {
    if([MediaCardCapture]::ForegroundClass() -eq 'ControlCenterWindow'){[MediaCardCapture]::Escape()}
    if($helper -and !$helper.HasExited){& ./build/previewDashboard.exe --close;$helper.WaitForExit(3000)|Out-Null}
    [MediaCardCapture]::SetForegroundWindow($original)|Out-Null
    Pop-Location
}
