#Requires -Version 5.1
# 仅记录指定进程。省略进程号时创建专用节拍窗口，不追踪其他应用。
param(
    [ValidateRange(0,2147483647)][int]$TargetPid=0,
    [ValidateRange(4,120)][int]$Seconds=10,
    [string]$Exe=(Join-Path $PSScriptRoot '../build/Release/FrameRipple.exe')
)
$ErrorActionPreference='Stop'
if (-not (Test-Path -LiteralPath $Exe -PathType Leaf)) {throw 'Build FrameRipple.exe first'}
$root=Join-Path $PSScriptRoot '../local'
$tools=Join-Path $root 'tools'
New-Item -ItemType Directory -Path $tools -Force | Out-Null
$tool=Join-Path $tools 'PresentMon-2.6.1-x64.exe'
$hash='809c339627136cb618b1c702a330045614d90bed42a9a4c74f0d817d8142845a'
if (-not (Test-Path -LiteralPath $tool)) {
    Invoke-WebRequest -UseBasicParsing -Uri 'https://github.com/GameTechDev/PresentMon/releases/download/v2.6.1/PresentMon-2.6.1-x64.exe' -OutFile $tool -TimeoutSec 90
}
if ((Get-FileHash -LiteralPath $tool -Algorithm SHA256).Hash -ne $hash) {throw 'Unexpected PresentMon binary'}
$id='FrameRipple-'+[Guid]::NewGuid().ToString('N')
$csv=Join-Path $root ($id+'.csv')
if ($TargetPid -eq 0) {
    $child=Start-Process -FilePath $Exe -ArgumentList @('pulse','--seconds',($Seconds+3)) -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $root ($id+'.log'))
    $TargetPid=$child.Id
} else {
    Get-Process -Id $TargetPid -ErrorAction Stop | Out-Null
}
Write-Output "Capture PID $TargetPid -> $csv"
& $tool --process_id $TargetPid --session_name $id --no_console_stats --no_track_input --v1_metrics --timed $Seconds --terminate_after_timed --output_file $csv
$code=$LASTEXITCODE
if ($child) { $child.WaitForExit(6000) | Out-Null; Get-Content -LiteralPath (Join-Path $root ($id+'.log')) }
if ($code -ne 0 -or !(Test-Path -LiteralPath $csv)) {throw "Capture failed ($code)"}
& $Exe analyze $csv
exit $LASTEXITCODE
