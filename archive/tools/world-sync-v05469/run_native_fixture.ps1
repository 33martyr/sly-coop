param(
  [Parameter(Mandatory=$true)][string]$Executable,
  [Parameter(Mandatory=$true)][string]$RuntimeBin,
  [Parameter(Mandatory=$true)][string]$DataDir,
  [ValidateRange(1,65534)][int]$Port=54377
)
$ErrorActionPreference='Stop'
function Must([bool]$value,[string]$why){if(!$value){throw $why}}
Must ((Split-Path -Leaf $Executable) -eq 'clue-fixture.exe') 'Use the standalone native QA executable, not the original game.'
$exe=(Resolve-Path -LiteralPath $Executable).Path
Must (Test-Path -LiteralPath (Join-Path $DataDir 'Worlds') -PathType Container) 'No installed world data.'
$qa=Join-Path ([IO.Path]::GetDirectoryName($exe)) ('fixture-run-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $qa |Out-Null
$env:PATH="$RuntimeBin;$env:PATH"
$env:S2COOP_WORLD_SYNC='1';$env:S2COOP_ROOM='CLUE-FX';$env:S2COOP_WORLD_TRACE='1'
$env:S2COOP_ADDRESS='127.0.0.1';$env:S2COOP_PORT="$Port";$env:S2COOP_WORLD_PORT="$($Port+1)"
$env:S2COOP_CLUE_QA='probe'
function Spawn-Fixture([string]$label,[string]$role,[int]$frames) {
  $profile=Join-Path $qa $label
  New-Item -ItemType Directory -Path $profile|Out-Null
  $env:S2COOP_ROLE=$role
  Start-Process -WindowStyle Hidden -PassThru -WorkingDirectory $qa -FilePath $exe -ArgumentList @('--data-dir',('"'+$DataDir+'"'),'--user-dir',('"'+$profile+'"'),'--world','2','--map-state','start','--renderer','opengl','--headless','--frames',"$frames") -RedirectStandardOutput (Join-Path $qa "$label.out") -RedirectStandardError (Join-Path $qa "$label.err")
}
$processes=@()
$processes+=Spawn-Fixture 'host' 'host' 21000
$processes+=Spawn-Fixture 'early' 'guest' 9500
$watch=[Diagnostics.Stopwatch]::StartNew()
$found=$false
while($watch.Elapsed.TotalSeconds -lt 35 -and !$processes[0].HasExited) {
  Start-Sleep -Milliseconds 100
  $f=Join-Path $qa 'host.err'
  if((Test-Path -LiteralPath $f) -and (Select-String -LiteralPath $f -Pattern 'got=1' -Quiet)) {$found=$true;break}
}
if($found){$env:S2COOP_CLUE_QA='off';$processes+=Spawn-Fixture 'late' 'guest' 4500}
foreach($proc in $processes) {
  Must ($proc.WaitForExit(60000)) 'Timed out waiting for an isolated game.'
  Must ($proc.ExitCode -eq 0) ('Game exited '+$proc.ExitCode)
}
Write-Output ("Logs: "+$qa)
foreach($label in 'host','early','late'){
  $f=Join-Path $qa "$label.err"
  if(Test-Path -LiteralPath $f){Write-Output $label;(Get-Content -LiteralPath $f | Select-String 'Coop clues|Clue fixture'|ForEach-Object {$_.Line})|Select-Object -First 10}
}
Must $found 'No validated host collection.'
$h=[IO.File]::ReadAllText((Join-Path $qa 'host.err'))
$m=[regex]::Match($h,'stale=0 far=0 invalid=0 got=1 twice=0 before=00000000 after=([0-9a-f]{8})')
Must $m.Success 'Expected exactly one accepted real native collection, plus explicit duplicate/invalid rejections.'
$mask=$m.Groups[1].Value
Must ($mask -ne '00000000') 'Host did not collect a clue.'
$early=[IO.File]::ReadAllText((Join-Path $qa 'early.err'))
Must ($early -match 'guest local attempt blocked=1') 'Guest attempted native collection was not demonstrably suppressed.'
foreach($label in 'early','late'){
  $g=[IO.File]::ReadAllText((Join-Path $qa "$label.err"))
  Must ($g -match "actual=$mask") ("No matching applied mask on "+$label)
}
Write-Output ("PASS host, early guest and late guest converge on "+$mask)
