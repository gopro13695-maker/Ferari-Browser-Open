[CmdletBinding()]
param(
    [ValidateSet('poc','glass','opaque','tint')][string]$Mode='poc',
    [int]$Runs=5, [int]$Settle=60, [int]$Observe=60, [int]$Tabs=1,
    [ValidateSet('blank','page','same','cross','frames')][string]$Scenario='blank',
    [string]$Output='results/perf', [int]$StartAt=1,
    [string]$BinaryDir='out/release'
)
$ErrorActionPreference='Stop'
Set-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
$null=New-Item -ItemType Directory -Force -Path $Output
if(-not ('GlassMetrics' -as [type])) {
Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
using System.Diagnostics;
public static class GlassMetrics {
 [StructLayout(LayoutKind.Sequential)] public struct Counters {
  public uint cb, faults;
  public ulong peakWS, ws, peakPaged, paged, peakNon, nonPaged, pagefile, peakFile, priv, pws, shared;
 }
 [DllImport("kernel32.dll",SetLastError=true)]
 static extern bool K32GetProcessMemoryInfo(IntPtr process, ref Counters counters, uint length);
 [DllImport("user32.dll")] public static extern uint GetDpiForWindow(IntPtr hwnd);
 [DllImport("user32.dll")] public static extern bool IsWindowVisible(IntPtr hwnd);
 [DllImport("user32.dll")] public static extern bool GetClientRect(IntPtr hwnd, out System.Drawing.Rectangle value);
 [DllImport("kernel32.dll")] public static extern bool GetSystemPowerStatus(out longPart value);
 [StructLayout(LayoutKind.Sequential)]public struct longPart {public byte ac, flags, percent, save; public int rem, life; }
 public static Counters Read(Process p) {
  Counters c=new Counters();
  c.cb=(uint)Marshal.SizeOf(c);
  if(!K32GetProcessMemoryInfo(p.Handle,ref c,c.cb)) throw new System.ComponentModel.Win32Exception(Marshal.GetLastWin32Error());
  return c;
 }
}
'@
}
$exe=if($Mode -eq 'poc') {'GlassPoC.exe'} else {'GlassLab.exe'}
$path=(Resolve-Path "$BinaryDir/$exe").Path
$base=Join-Path $Output "$Mode-$Scenario-$Tabs"
$ac=[GlassMetrics+longPart]::new()
$null=[GlassMetrics]::GetSystemPowerStatus([ref]$ac)
$display=Get-CimInstance Win32_VideoController | Where-Object CurrentHorizontalResolution | Select-Object Name,DriverVersion,CurrentHorizontalResolution,CurrentVerticalResolution,CurrentRefreshRate
@{exe=$exe; sha256=(Get-FileHash $path).Hash; mode=$Mode; tabCount=$Tabs; scenario=$Scenario;
start=(Get-Date).ToUniversalTime().ToString('o'); sdk='1.0.4402.50'; os=[Environment]::OSVersion.Version.ToString();
ac=$ac.ac;save=$ac.save;display=$display; cpu=(Get-CimInstance Win32_Processor).Name;
settleSeconds=$Settle;sampleSeconds=$Observe;command=$MyInvocation.Line} |
 ConvertTo-Json -Depth 4 | Set-Content -Encoding utf8 -Path "$base-machine.json"
for($i=$StartAt;$i -lt ($StartAt+$Runs);$i++){
 $procArgs=if($Mode -eq 'poc'){'--measure'}else{"--measure $Mode $Scenario $Tabs"}
 $p=Start-Process -FilePath $path -WindowStyle Hidden -ArgumentList $procArgs -PassThru
 $name="$base-$i"
 $root=$null
 $watch=[Diagnostics.Stopwatch]::StartNew()
 $problems=[Collections.Generic.List[string]]::new()
 $samples=[Collections.Generic.List[object]]::new()
 $included=@{};$excluded=@{};$baseline=@{};$crashSeen=$false;$retired=@{}
 try {
  do{
   Start-Sleep -Milliseconds 250
   $root=Get-ChildItem -LiteralPath $env:TEMP -Directory -Filter "GLASS-*-$($p.Id)-*" | Sort-Object CreationTime -Descending | Select-Object -First 1
   if($p.HasExited -or $watch.Elapsed.TotalSeconds -gt 40){throw "No process map for $exe $($p.Id)"}
  }until($root -and (Test-Path -LiteralPath (Join-Path $root.FullName 'pids.tsv')))
  $ready=$watch.Elapsed.TotalMilliseconds
  $p.Refresh(); $h=$p.MainWindowHandle
  $rect=[Drawing.Rectangle]::new(0,0,0,0); $null=[GlassMetrics]::GetClientRect($h,[ref]$rect)
  $dpi=[GlassMetrics]::GetDpiForWindow($h)
  if(![GlassMetrics]::IsWindowVisible($h)){ $problems.Add("hidden main HWND") }
  $started=$p.StartTime.ToUniversalTime()
  Start-Sleep -Seconds $Settle
  $clock=[Diagnostics.Stopwatch]::StartNew()
  $previous=0.0
  do{
   $sampleAt=$clock.Elapsed.TotalSeconds
   $map=@{}
   foreach($row in Get-Content -LiteralPath (Join-Path $root.FullName 'pids.tsv')){
    $fields=$row.Split([char]9)
    if($fields.Count -eq 2){$map[[int]$fields[0]]=[int]$fields[1]}
   }
   if($map.Count -lt 3){$problems.Add('incomplete map')}
   $all=Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'"
   foreach($pr in $all) {
    $id=[int]$pr.ProcessId
    if($pr.CommandLine -and $pr.CommandLine.Contains($root.FullName) -and $pr.CreationDate.ToUniversalTime() -ge $started.AddMilliseconds(-25)){
     if($pr.CommandLine -match '--type=crashpad-handler'){$map[$id]=-2;$crashSeen=$true}
     elseif(!$map.ContainsKey($id)){$map[$id]=-3}
     if($pr.CommandLine -match '--(no-sandbox|ignore-certificate-errors|disable-web-security|disable-site-isolation-trials)(\s|=|$)'){throw "unsafe launch flags"}
    } elseif(!$map.ContainsKey($id)) {$excluded[$id]=$true}
    elseif($pr.CommandLine -and !$pr.CommandLine.Contains($root.FullName)){$problems.Add("conflicting process $id")}
   }
   $ws=0L;$pws=0L;$commit=0L;$cpu=0.0;$group=@()
   foreach($id in $map.Keys) {
    try {
     $proc=Get-Process -Id $id
     $birth=$proc.StartTime.ToUniversalTime()
     if($birth -lt $started.AddMilliseconds(-25) -or ($included[$id] -and $included[$id].born -ne $birth.ToString('o'))){ throw "pid reused $id" }
     $included[$id]=@{born=$birth.ToString('o');kind=$map[$id]}
     $mem=[GlassMetrics]::Read($proc)
     $ws+=$mem.ws;$pws+=$mem.pws;$commit+=$mem.priv
     if($baseline.ContainsKey($id)) {$cpu+=$proc.CPU-$baseline[$id]}
     $baseline[$id]=$proc.CPU
     $group+=$id
    }catch{
      $reason=$_
      $running=Get-Process -Id $id -ErrorAction SilentlyContinue
      # The engine reports a snapshot. A normal short-lived helper can exit
      # between that snapshot and the counter call. Verify the transition
      # against a fresh map, and never suppress errors for a live PID.
      if(!$running -and $id -ne $p.Id){
        Start-Sleep -Milliseconds 520
        $entries=Get-Content -LiteralPath (Join-Path $root.FullName 'pids.tsv')
        if(!($entries -match "^$id\s") -and !(Get-Process -Id $id -ErrorAction SilentlyContinue)){
          $retired[$id]=$sampleAt
          continue
        }
      }
      $problems.Add("counter $id $reason")
    }
   }
   if($pws -le 0){$problems.Add('private WS unavailable')}
   $ded=0L;$shared=0L;$gpu=0.0
   try {
    foreach($m in Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUProcessMemory) {
     if($m.Name -match '^pid_(\d+)_' -and $map.ContainsKey([int]$Matches[1])){
      $ded+=$m.DedicatedUsage; $shared+=$m.SharedUsage
     }
    }
    foreach($g in Get-CimInstance Win32_PerfFormattedData_GPUPerformanceCounters_GPUEngine){
     if($g.Name -match '^pid_(\d+)_' -and $map.ContainsKey([int]$Matches[1])){$gpu=[Math]::Max($gpu,[double]$g.UtilizationPercentage)}
    }
   } catch {$gpu=$null;$ded=$null;$shared=$null}
   $samples.Add([pscustomobject]@{sec=$sampleAt;ws=$ws;privateWS=$pws;privateBytes=$commit;
      cpuPct=if($previous){100*$cpu/(($sampleAt-$previous)*[Environment]::ProcessorCount)}else{$null};
      gpuMaxEnginePct=$gpu;gpuDedicated=$ded;gpuShared=$shared;pids=($group -join '|')})
   $previous=$sampleAt
   $delay=[Math]::Min(2-($clock.Elapsed.TotalSeconds-$sampleAt),$Observe-$clock.Elapsed.TotalSeconds)
   if($delay -gt 0){Start-Sleep -Milliseconds ([int](1000*$delay))}
  }while($clock.Elapsed.TotalSeconds -lt $Observe -and !$p.HasExited)
  if($p.HasExited){$problems.Add('host exited early')}
  if($samples.Count -lt [Math]::Floor($Observe/2)-1){$problems.Add('sampling cadence')}
  if(!$crashSeen){$problems.Add('Crashpad unattributed')}
  $samples | Export-Csv -Encoding utf8 -Path "$name.csv"
 }finally{
  if(!$p.HasExited){
    if($Mode -ne 'poc' -and $root){Set-Content -LiteralPath (Join-Path $root.FullName 'stop') -Value 'done'}
    else {$null=$p.CloseMainWindow()}
    $null=$p.WaitForExit(12000)
  }
  $after=[Diagnostics.Stopwatch]::StartNew()
  do {
    Start-Sleep -Milliseconds 750
    $left=@(Get-CimInstance Win32_Process -Filter "Name='msedgewebview2.exe'" | Where-Object { $root -and $_.CommandLine -and $_.CommandLine.Contains($root.FullName) } | ForEach-Object ProcessId)
  }while($left.Count -and $after.Elapsed.TotalSeconds -lt 24)
  if($left.Count -or !$p.HasExited){$problems.Add("linger $($left -join ',')")}
  if($root){
    $runtime=Get-Content -LiteralPath (Join-Path $root.FullName 'poc.log') -TotalCount 1 -ErrorAction SilentlyContinue
    $effective=(Get-Content -LiteralPath (Join-Path $root.FullName 'poc.log') -ErrorAction SilentlyContinue | Where-Object { $_ -match '^requested=' } | Select-Object -First 1)
    if($Mode -ne 'poc' -and $effective -notmatch ("effective="+@{glass=0;tint=1;opaque=2}[$Mode])){$problems.Add('unexpected material')}
    @{run=$i;mode=$Mode;runtime=$runtime;pid=$p.Id;registeredAfterMs=$ready;dpi=$dpi;width=$rect.Width;height=$rect.Height;
     included=@($included.GetEnumerator() | ForEach-Object { @{pid=$_.Key;start=$_.Value.born;kind=$_.Value.kind} });
     effective=$effective;retired=@($retired.Keys);excluded=@($excluded.Keys);lingering=$left;problems=@($problems | Select-Object -Unique);comparable=($problems.Count -eq 0)} |
       ConvertTo-Json -Depth 6 | Set-Content -Encoding utf8 -Path "$name.json"
  }
 }
 Write-Output "$name $($samples.Count) samples, issues $(($problems | Select-Object -Unique) -join ', ')"
}
