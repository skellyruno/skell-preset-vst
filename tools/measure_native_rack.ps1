param(
    [Parameter(Mandatory=$true)][string]$Renderer,
    [Parameter(Mandatory=$true)][string]$Output,
    [Parameter(Mandatory=$true)][string]$Commit,
    [int[]]$Rates=@(44100,48000,96000,192000),
    [int[]]$Instances=@(1,5,10,20,40),
    [int[]]$Blocks=@(32,64,128,256,512,1024),
    [ValidateRange(0.1,10.0)][double]$Seconds=2.0
)
$ErrorActionPreference='Stop'
$Renderer=(Resolve-Path -LiteralPath $Renderer).Path
if(Test-Path -LiteralPath (Join-Path $Output 'measurements.json')) { throw 'Choose a fresh output folder.' }
New-Item -ItemType Directory -Path $Output -Force | Out-Null
$Output=(Resolve-Path -LiteralPath $Output).Path
$freeBytes=[long](Get-CimInstance Win32_OperatingSystem).FreePhysicalMemory*1024
$budget=[Math]::Min(6GB,[long]($freeBytes*.5))
$rows=[System.Collections.Generic.List[object]]::new()
$perRack=@{}
$culture=[Globalization.CultureInfo]::InvariantCulture
foreach($rate in $Rates) { foreach($count in ($Instances | Sort-Object)) { foreach($block in $Blocks) {
    $stem="r${rate}_i${count}_b${block}"
    if($count -gt 1 -and $perRack.ContainsKey($rate) -and $perRack[$rate]*$count*1.15 -gt $budget) {
        $rows.Add([pscustomobject]@{status='Skipped';rate=$rate;instances=$count;block=$block;reason='Conservative memory budget';budgetBytes=$budget})
        continue
    }
    $stdout=Join-Path $Output "$stem.txt"
    $stderr=Join-Path $Output "$stem.err.txt"
    $argsList=@('--audit-rack',"$rate","$count","$block",$Seconds.ToString($culture),'-1')
    $p=Start-Process -FilePath $Renderer -ArgumentList $argsList -WindowStyle Hidden -PassThru -RedirectStandardOutput $stdout -RedirectStandardError $stderr
    $privatePeak=0L;$workingPeak=0L
    while(-not $p.HasExited) {
        $p.Refresh()
        if(-not $p.HasExited) {
            $privatePeak=[Math]::Max($privatePeak,$p.PrivateMemorySize64)
            $workingPeak=[Math]::Max($workingPeak,$p.PeakWorkingSet64)
        }
        Start-Sleep -Milliseconds 40
    }
    $p.WaitForExit()
    $code=$p.ExitCode
    $p.Dispose()
    if($code -ne 0) { throw "Native benchmark failed ($code): $stem. Inspect $stderr" }
    $line=Get-Content -LiteralPath $stdout | Where-Object { $_ -like 'RACK-PERF *' } | Select-Object -Last 1
    if(-not $line) { throw "No native measurement: $stem" }
    $fields=@{}
    foreach($m in [regex]::Matches($line,'(\w+)=(-?\d+(?:\.\d+)?)')) { $fields[$m.Groups[1].Value]=$m.Groups[2].Value }
    $miss=[regex]::Match($line,'misses=(\d+)/(\d+)')
    if(-not $miss.Success) { throw "No deadline result: $stem" }
    $ms=1000.0*$block/$rate
    $rows.Add([pscustomobject]@{
        status='Measured';sourceCommit=$Commit;rate=$rate;instances=$count;block=$block
        averageMs=[double]::Parse($fields.avg,$culture)*$ms
        p95Ms=[double]::Parse($fields.p95,$culture)*$ms
        p99Ms=[double]::Parse($fields.p99,$culture)*$ms
        worstMs=[double]::Parse($fields.max,$culture)*$ms
        deadlineMs=$ms;deadlineMisses=[int]$miss.Groups[1].Value;callbacks=[int]$miss.Groups[2].Value
        latency=[int]$fields.latency;prepareMs=[double]::Parse($fields.prepare_ms,$culture)
        sampledPeakPrivateBytes=$privatePeak;sampledPeakWorkingSetBytes=$workingPeak
        outputPeak=[double]::Parse($fields.peak,$culture);outputSum=$fields.sum
    })
    if($count -eq 1) { $perRack[$rate]=[Math]::Max($perRack[$rate],$privatePeak) }
    $rows | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $Output 'measurements.json') -Encoding UTF8
    Write-Output "$stem measured"
} } }
$rows | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath (Join-Path $Output 'measurements.json') -Encoding UTF8
Write-Output "Measured $(($rows | Where-Object status -eq 'Measured').Count); skipped $(($rows | Where-Object status -eq 'Skipped').Count). Serialized processBlock wall times, not DAW scheduler CPU percentages."
