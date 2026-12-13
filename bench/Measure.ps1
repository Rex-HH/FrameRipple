#Requires -Version 5.1
# 每轮只在两个端点读取外部计数器。无实例时一律输出 NA，不把合成器成本归给本进程。
param(
    [ValidateSet(0,1,2,4,10)][int[]]$Rate=@(0,1,4),
    [ValidateRange(15,300)][int]$Seconds=20,
    [switch]$LiveHardware,
    [string]$Exe=(Join-Path $PSScriptRoot '../build/Release/FrameRipple.exe')
)
$ErrorActionPreference='Stop'
$root=Join-Path $PSScriptRoot '../local'
New-Item -ItemType Directory -Path $root -Force | Out-Null
function Read-RippleEngines([int]$ProcessId) {
    $map=@{}
    $items=Get-CimInstance -ClassName Win32_PerfRawData_GPUPerformanceCounters_GPUEngine -Filter "Name LIKE 'pid_$($ProcessId)_%'"
    foreach($item in $items){
        if($item.Name.StartsWith("pid_$($ProcessId)_")){ $map[$item.Name]=$item }
    }
    return $map
}
foreach($hz in $Rate){
    foreach($backend in 'D2D','GDI'){
        $opts=@('bench','--hz',$hz,'--seconds',$Seconds)
        if($LiveHardware){
            if($hz -eq 0){continue}
            $opts=@('live','--hardware','--hz',$hz,'--seconds',$Seconds)
        }
        if($backend -eq 'GDI'){$opts+='--gdi'}
        $log=Join-Path $root ("bench-"+[Guid]::NewGuid().ToString('N')+'.log')
        $p=Start-Process -FilePath $Exe -ArgumentList $opts -PassThru -WindowStyle Hidden -RedirectStandardOutput $log
        Start-Sleep -Seconds 2
        $a=Read-RippleEngines $p.Id
        Start-Sleep -Seconds ($Seconds-8)
        $b=Read-RippleEngines $p.Id
        $p.WaitForExit()
        if($p.ExitCode -ne 0){throw "Benchmark failed $backend $hz"}
        Get-Content -LiteralPath $log
        $results=foreach($key in $b.Keys){
            if(!$a.ContainsKey($key)){continue}
            $dt=$b[$key].Timestamp_Sys100NS-$a[$key].Timestamp_Sys100NS
            $du=$b[$key].UtilizationPercentage-$a[$key].UtilizationPercentage
            if($dt -le 0 -or $du -lt 0){continue}
            [pscustomobject]@{Engine=($key -split 'engtype_')[-1]; Percent=(100.0*$du/$dt); Interval=($dt/1e7)}
        }
        $top=$results | Sort-Object Percent -Descending | Select-Object -First 1
        if($null -eq $top){'gpu_engine=NA'}
        else {'engine={0} gpu_pct={1:F5} window_s={2:F2}' -f $top.Engine,$top.Percent,$top.Interval}
    }
}
