#Requires -Version 5.1
# 手动集成验证。仅向刚创建的限时测试实例发消息，不读写本机偏好。
param([string]$Build=(Join-Path $PSScriptRoot '../build'))
$ErrorActionPreference='Stop'
$dir=Join-Path $Build 'studio-test'
$exe=Join-Path $Build 'Release/FrameRipple.exe'
$src=Join-Path $dir 'diagnostic-settings.json'
$data=Get-Content -LiteralPath $src -Encoding UTF8 -Raw | ConvertFrom-Json
if($data.capture -or $data.screen -or $data.hz -ne 4){throw 'Run studio_contract first'}
if(-not ('RippleCheck' -as [type])){
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class RippleCheck {
    [DllImport("user32.dll")] public static extern bool PostMessage(IntPtr hwnd,int msg,IntPtr w,IntPtr l);
}
'@
}
$file=Join-Path $dir 'reload-test.json'
$log=Join-Path $dir 'reload-test.log'
Copy-Item -LiteralPath $src -Destination $file -Force
$p=Start-Process -FilePath $exe -ArgumentList "live --seconds 6 --config `"$file`"" -WindowStyle Hidden -PassThru -RedirectStandardOutput $log
Start-Sleep -Milliseconds 1800
$p.Refresh()
$handle=$p.MainWindowHandle
if($handle -eq [IntPtr]::Zero){throw 'Test window not available'}
$data.hz=2
$data | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $file -Encoding UTF8
if(-not [RippleCheck]::PostMessage($handle,0x812f,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Reload failed'}
Start-Sleep -Milliseconds 1300
'{}' | Set-Content -LiteralPath $file -Encoding UTF8
if(-not [RippleCheck]::PostMessage($handle,0x812f,[IntPtr]::Zero,[IntPtr]::Zero)){throw 'Second reload failed'}
$p.WaitForExit()
$result=Get-Content -LiteralPath $log -Raw
if($p.ExitCode -ne 0 -or $result -notmatch 'hz=2 '){throw "Unexpected result $result"}
$result
