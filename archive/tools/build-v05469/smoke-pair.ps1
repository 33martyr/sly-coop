# Windows PowerShell smoke harness for an already-linked LOCAL Sly2 v0.5.469 candidate.
# Dry-run is read-only. Running opens two isolated real game instances; never use during play.
[CmdletBinding()]
param(
    [string]$Candidate,
    [string]$InstallRoot=(Join-Path $env:LOCALAPPDATA 'Programs\SafeHouse'),
    [string]$DataDir=(Join-Path $env:LOCALAPPDATA 'SafeHouse\installations\sly2'),
    [ValidateSet('Headless','OpenGL','Both')][string]$Mode='Headless',
    [string]$LogRoot,
    [ValidateRange(15,600)][int]$TimeoutSeconds=120,
    [switch]$DryRun
)
Set-StrictMode -Version Latest
$ErrorActionPreference='Stop'
$root=Split-Path (Split-Path $PSScriptRoot -Parent) -Parent
if(!$Candidate){$Candidate=Join-Path $root 'dist\safehouse-v05469\Sly2-Release.exe'}
if(!$LogRoot){$LogRoot=Join-Path $root 'local'}
$exe=(Get-Item -LiteralPath $Candidate -ErrorAction Stop).FullName
$bin=(Get-Item -LiteralPath (Join-Path $InstallRoot 'bin')).FullName
$data=(Get-Item -LiteralPath $DataDir).FullName
$installed=Get-Item -LiteralPath (Join-Path $bin 'Sly2-Release.exe')
if($installed.VersionInfo.ProductVersion -ne '0.5.469'){throw 'Only the matching installed version 0.5.469 is supported.'}
if((Get-Item -LiteralPath $exe).VersionInfo.ProductVersion -ne '0.5.469'){throw 'Candidate product version mismatch.'}
$hash=(Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash
if($hash -eq (Get-FileHash -LiteralPath $installed.FullName -Algorithm SHA256).Hash){throw 'Candidate must not be the original installed executable.'}
if(!(Test-Path -LiteralPath (Join-Path $data 'Worlds') -PathType Container)){throw 'Missing converted Sly2 Worlds directory.'}
foreach($dll in 'SDL2.dll','avcodec-61.dll','avutil-59.dll','swscale-8.dll','libc++.dll','libunwind.dll','libwinpthread-1.dll'){
    if(!(Test-Path -LiteralPath (Join-Path $bin $dll) -PathType Leaf)){throw "Missing matching dependency: $dll"}
}
# Log root is a private, ignored project-generated path; reject overlap with installed binaries/data.
function Is-Within([string]$child,[string]$parent){
    $p=[IO.Path]::GetFullPath($parent).TrimEnd('\')+'\'
    $c=[IO.Path]::GetFullPath($child).TrimEnd('\')+'\'
    return $c.StartsWith($p,[StringComparison]::OrdinalIgnoreCase)
}
$logPath=[IO.Path]::GetFullPath($LogRoot)
if(!(Is-Within $logPath (Join-Path $root 'local'))){throw 'LogRoot must stay inside this project local directory.'}
if((Is-Within $logPath $InstallRoot) -or (Is-Within $logPath $DataDir)){throw 'Log directory overlaps installed content.'}
# Existing ancestors under local must not redirect to unrelated files.
$check=Get-Item -LiteralPath $root
if($check.Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Project root is a junction or symlink.'}
$checkPath=$logPath
while(Is-Within $checkPath $root){
    if(Test-Path -LiteralPath $checkPath){
        if((Get-Item -LiteralPath $checkPath).Attributes -band [IO.FileAttributes]::ReparsePoint){throw 'Log directory redirects through a junction or symlink.'}
    }
    if($checkPath -eq $root){break}
    $checkPath=Split-Path $checkPath -Parent
}
$modes=@($Mode);if($Mode -eq 'Both'){$modes=@('Headless','OpenGL')}
foreach($m in $modes){
    $n=480;if($m -eq 'Headless'){$n=10000}
    Write-Host "$m test: two loopback instances, Paris world 2, $n frames each; separate empty host/guest profiles."
}
Write-Host "Candidate SHA256 $hash"
Write-Host "Logs in $logPath"
if($DryRun){Write-Host 'DRY RUN: no launched processes, no files written.';return}
if(Get-Process -Name 'Sly2-Release' -ErrorAction SilentlyContinue){throw 'Sly2 is already running. Close it before testing. No existing game was stopped.'}
function New-LoopbackPort {
    $l=[Net.Sockets.TcpListener]::new([Net.IPAddress]::Loopback,0)
    try{$l.Start();return $l.LocalEndpoint.Port}finally{$l.Stop()}
}
function Arg([string]$s){
    if($s -match '["\r\n]'){throw 'Unexpected quote or newline in argument.'}
    # Start-Process receives a single correctly quoted command line (paths have no trailing slash).
    return '"'+$s.TrimEnd('\')+'"'
}
function Read-IfExists([string]$p){
    if(Test-Path -LiteralPath $p){return [IO.File]::ReadAllText($p)}
    return ''
}
function Start-Instance([string]$role,[string]$folder,[string]$room,[int]$port,[string]$mode,[int]$frames){
    $profile=Join-Path $folder $role
    New-Item -ItemType Directory -Path $profile | Out-Null
    $args='--data-dir '+(Arg $data)+' --user-dir '+(Arg $profile)+' --renderer opengl --world 2 --map-state start --frames '+$frames
    if($mode -eq 'Headless'){$args+=' --headless'}
    $env:S2COOP_ROLE=$role
    $env:S2COOP_ADDRESS='127.0.0.1'
    $env:S2COOP_ROOM=$room
    $env:S2COOP_PORT=[string]$port
    return Start-Process -FilePath $exe -ArgumentList $args -WorkingDirectory $folder -PassThru -RedirectStandardOutput (Join-Path $folder "$role.out") -RedirectStandardError (Join-Path $folder "$role.err")
}
function Check-Logs([string]$folder,[string]$role,[int]$frames,[string]$mode,[int]$port,[int]$exitCode){
    $stdout=Read-IfExists (Join-Path $folder "$role.out")
    $stderr=Read-IfExists (Join-Path $folder "$role.err")
    if($exitCode -ne 0){throw "$role exited $exitCode."}
    if($stdout -notmatch '(?m)^world 2:'){throw "$role did not load Paris."}
    if($stdout -notmatch "(?m)^$frames frames:"){throw "$role did not complete $frames frames exactly."}
    $verb='Connecting to';if($role -eq 'host'){$verb='Listening on'}
    if($stderr -notmatch ('(?m)^\[Open presence\] '+$verb+' 127\.0\.0\.1:'+$port+'\b')){throw "$role did not log expected endpoint."}
    if($stderr -notmatch '(?m)^\[Open presence\] Ready\s*$'){throw "$role did not report Ready."}
    if($mode -eq 'OpenGL' -and $stdout -notmatch '(?m)^OpenGL: '){throw "$role did not initialize OpenGL."}
    if($stderr -match '(?im)^(?:fatal|assertion failed|unhandled exception)\b'){throw "$role logged a fatal error."}
}
$names=@('PATH','S2COOP_ROLE','S2COOP_ADDRESS','S2COOP_ROOM','S2COOP_PORT')
$old=@{};foreach($name in $names){$old[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
$env:PATH="$bin;$env:PATH"
try {
    New-Item -ItemType Directory -Path $logPath -Force | Out-Null
    foreach($m in $modes){
        $folder=Join-Path $logPath ('smoke-'+$m.ToLowerInvariant()+'-'+[guid]::NewGuid().ToString('N'))
        New-Item -ItemType Directory -Path $folder | Out-Null
        $frames=480;if($m -eq 'Headless'){$frames=10000}
        $port=New-LoopbackPort
        $room='smoke-'+[guid]::NewGuid().ToString('N').Substring(0,12)
        $hostProc=$null;$guestProc=$null;$passed=$false;$failure=$null
        $deadline=[DateTime]::UtcNow.AddSeconds($TimeoutSeconds)
        try {
            $hostProc=Start-Instance 'host' $folder $room $port $m $frames
            $hostErr=Join-Path $folder 'host.err'
            while((Read-IfExists $hostErr) -notmatch ('Listening on 127\.0\.0\.1:'+$port+'\b')){
                if($hostProc.HasExited){throw "Host exited before listen: $($hostProc.ExitCode)"}
                if([DateTime]::UtcNow -gt $deadline){throw 'Timed out before host listen.'}
                Start-Sleep -Milliseconds 40
            }
            $guestProc=Start-Instance 'guest' $folder $room $port $m $frames
            while(!$hostProc.HasExited -or !$guestProc.HasExited){
                if([DateTime]::UtcNow -gt $deadline){throw 'Timed out waiting for isolated pair.'}
                Start-Sleep -Milliseconds 100
            }
            $hostProc.WaitForExit();$guestProc.WaitForExit()
            Check-Logs $folder 'host' $frames $m $port $hostProc.ExitCode
            Check-Logs $folder 'guest' $frames $m $port $guestProc.ExitCode
            $passed=$true
        } catch { $failure=$_.Exception.Message } finally {
            # Never enumerate and terminate arbitrary game processes; only these two exact process handles.
            foreach($p in @($guestProc,$hostProc)){
                if($null -ne $p){try{if(!$p.HasExited){$p.Kill();$p.WaitForExit()}}catch{Write-Warning $_}}
            }
            $result=[ordered]@{
                schema=1
                mode=$m
                sha256=$hash
                frames=$frames
                world=2
                port=$port
                hostExit=if($null -ne $hostProc -and $hostProc.HasExited){$hostProc.ExitCode}else{$null}
                guestExit=if($null -ne $guestProc -and $guestProc.HasExited){$guestProc.ExitCode}else{$null}
                passed=$passed
                failure=$failure
                finishedUtc=[DateTime]::UtcNow.ToString('o')
            }
            $result|ConvertTo-Json|Set-Content -LiteralPath (Join-Path $folder 'result.json') -Encoding UTF8
        }
        if(!$passed){throw "Smoke failed ($m): $failure. Logs: $folder"}
        Write-Host "PASS ${m}: both Ready, both $frames frames, exit 0. Logs: $folder"
    }
} finally {
    foreach($name in $names){[Environment]::SetEnvironmentVariable($name,$old[$name],'Process')}
}
