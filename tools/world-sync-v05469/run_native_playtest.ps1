param([Parameter(Mandatory=$true)][string]$Executable,[Parameter(Mandatory=$true)][string]$RuntimeBin,
      [Parameter(Mandatory=$true)][string]$DataDir,[ValidateRange(1,65534)][int]$Port=54445)
$ErrorActionPreference='Stop'
if((Split-Path -Leaf $Executable) -ne 'clue-local.exe'){throw 'Use the local production-hook test executable, not the fixture or original.'}
$exe=(Resolve-Path -LiteralPath $Executable).Path
$qa=Join-Path ([IO.Path]::GetDirectoryName($exe)) ('natural-run-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $qa|Out-Null
$env:PATH="$RuntimeBin;$env:PATH";$env:S2COOP_WORLD_SYNC='1';$env:S2COOP_ROOM='CLUE-LIVE';$env:S2COOP_WORLD_TRACE='1'
$env:S2COOP_ADDRESS='127.0.0.1';$env:S2COOP_PORT="$Port";$env:S2COOP_WORLD_PORT="$($Port+1)"
$steps=[Collections.Generic.List[string]]::new()
$steps.Add('after-warp 10');$steps.Add('wait 600')
foreach($round in 1..4){
  foreach($n in 0,1,2,3,4,5){
    foreach($dz in 35,0,-38,-75,-110){
      $steps.Add("onlo 27149 $dz $n");$steps.Add('input 52 SQUARE@4+3,SQUARE@25+3')
    }
  }
}
$file=Join-Path $qa 'native.route';[IO.File]::WriteAllLines($file,$steps,[Text.UTF8Encoding]::new($false))
function Game([string]$label,[int]$frames){
 $dir=Join-Path $qa $label;New-Item -ItemType Directory -Path $dir|Out-Null
 $env:S2COOP_ROLE=$label
 if($label -eq 'host'){$env:SLY2N_ROUTE=$file;$env:SLY2N_PICKUPPRINT='1'}
 else{Remove-Item Env:SLY2N_ROUTE -ErrorAction SilentlyContinue;Remove-Item Env:SLY2N_PICKUPPRINT -ErrorAction SilentlyContinue}
 Start-Process -WindowStyle Hidden -PassThru -WorkingDirectory $qa -FilePath $exe -ArgumentList @('--data-dir',('"'+$DataDir+'"'),'--user-dir',('"'+$dir+'"'),'--world','2','--map-state','start','--renderer','opengl','--headless','--frames',"$frames") -RedirectStandardOutput (Join-Path $qa "$label.out") -RedirectStandardError (Join-Path $qa "$label.err")
}
$hp=Game 'host' 26000
$tm=[Diagnostics.Stopwatch]::StartNew();$log=Join-Path $qa 'host.err'
while($tm.Elapsed.TotalSeconds -lt 35 -and -not $hp.HasExited){
 if((Test-Path -LiteralPath $log) -and (Select-String -LiteralPath $log -Pattern 'host world=2' -Quiet)){break}
 Start-Sleep -Milliseconds 80
}
$gp=Game 'guest' 17500
foreach($proc in @($hp,$gp)){if(!$proc.WaitForExit(60000)-or $proc.ExitCode -ne 0){throw 'Isolated game did not complete successfully.'}}
Write-Output ("Logs: "+$qa)
$game=Get-Content -LiteralPath (Join-Path $qa 'host.out')|Select-String 'the clue bottle [0-9]+ collected'
$h=Get-Content -LiteralPath $log|Select-String 'host world=2 .*mask=([0-9a-f]{8})'
$g=Get-Content -LiteralPath (Join-Path $qa 'guest.err')|Select-String 'guest world=2 .*actual=([0-9a-f]{8})'
$game|ForEach-Object {$_.Line}
$h|ForEach-Object {$_.Line}
$g|ForEach-Object {$_.Line}
$last=@($h)[-1].Matches[0].Groups[1].Value
if(!$game -or !$g -or $last -eq '00000000' -or @($g)[-1].Matches[0].Groups[1].Value -ne $last){throw 'No converged natural collection in this automated route; do not treat as passed.'}
Write-Output ("PASS production adapter: native player and guest share "+$last)
