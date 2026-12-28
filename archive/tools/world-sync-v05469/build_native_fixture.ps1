param(
  [Parameter(Mandatory=$true)][string]$SourceRoot,
  [Parameter(Mandatory=$true)][string]$NinjaBuild,
  [Parameter(Mandatory=$true)][string]$Clang,
  [string]$ScratchParent=[IO.Path]::GetTempPath()
)
# Private local reproduction for the exact existing v0.5.469 standalone Ninja presence build.
# Copies only two translation units to a new temp work directory; does not write into the original build.
$ErrorActionPreference='Stop'
function Check-Native {if($LASTEXITCODE){throw ('Command failed, exit '+$LASTEXITCODE)}}
$src=(Resolve-Path -LiteralPath $SourceRoot).Path
$b=(Resolve-Path -LiteralPath $NinjaBuild).Path
$cc=(Resolve-Path -LiteralPath $Clang).Path
$pkg=$PSScriptRoot;$q=Join-Path $ScratchParent ('sly-clues-qa-'+[Guid]::NewGuid().ToString('N'))
$qr=Join-Path $q 'source';$qs=Join-Path $qr 'Sly2-Release';$incdir=Join-Path $qs 'open-sly-clues'
$bn=Get-Content -LiteralPath (Join-Path $b 'build.ninja')
New-Item -ItemType Directory -Force -Path $qs|Out-Null
& node (Join-Path $pkg 'patch.mjs') --check $src; Check-Native
foreach($n in 'pickup.cpp','update.cpp'){Copy-Item -LiteralPath (Join-Path $src "Sly2-Release/$n") -Destination $qs}
foreach($mode in '--apply','--check','--remove','--check','--apply'){& node (Join-Path $pkg 'patch.mjs') $mode $qr;Check-Native}
$native=[IO.File]::ReadAllText((Join-Path $incdir 'native.inc'))
$fixture=[IO.File]::ReadAllText((Join-Path $pkg 'qa_native.inc'))
$needle='void OpenSlyWorldSyncTick(SW* sw){open_sly_clue_native::get().tick(sw);}'
if(!$native.Contains($needle)){throw 'QA seam changed; compare manually.'}
$native=$native.Replace($needle,$fixture+[Environment]::NewLine+'void OpenSlyWorldSyncTick(SW* sw){open_sly_clue_native::get().tick(sw);OpenSlyWorldSyncFixture(sw);}')
$body=[IO.File]::ReadAllText((Join-Path $qs 'pickup.cpp')).Replace('#include "open-sly-clues/native.inc"',$native)
[IO.File]::WriteAllText((Join-Path $qs 'qa_pickup.cpp'),$body,[Text.UTF8Encoding]::new($false))
foreach($u in 'pickup','update','qa_pickup'){
  $base=$u.Replace('qa_','')
  $found=($bn|Select-String "^build runtime/CMakeFiles/Sly2-Release.dir/$base\.cpp\.obj:"|Select-Object -First 1).LineNumber
  if(!$found){throw ('Expected native object rule for '+$base)}
  $defs=@(($bn[$found+1] -replace '^  DEFINES = ','') -split ' '|Where-Object {$_ -notlike '*SLY2N_DEV_ROOT*'})
  $flags=($bn[$found+3] -replace '^  FLAGS = ','') -split ' '
  $inc=($bn[$found+4] -replace '^  INCLUDES = ','') -split ' '
  & $cc @defs @flags @inc ('-I'+$incdir) -c (Join-Path $qs "$u.cpp") -o (Join-Path $q "$u.obj");Check-Native
}
$row=($bn|Select-String '^build runtime/Sly2-Release\.exe:'|Select-Object -First 1).LineNumber
if(!$row){throw 'Expected previously built native executable rule.'}
$objs=@((($bn[$row-1] -split ': CXX_EXECUTABLE_LINKER__Sly2-Release_Release ')[1] -split ' \| ')[0] -split ' ')
Push-Location -LiteralPath $b
try {
 foreach($which in 'local','fixture'){
  $lines=New-Object 'System.Collections.Generic.List[string]'
  foreach($obj in $objs){
   if($obj -like '*/pickup.cpp.obj'){$obj=(Join-Path $q $(if($which -eq 'local'){'pickup.obj'}else{'qa_pickup.obj'}))}
   if($obj -like '*/update.cpp.obj'){$obj=(Join-Path $q 'update.obj')}
   $lines.Add('"'+$obj.Replace('\','/')+'"')
  }
  $libs=($bn[$row+2] -replace '^  LINK_LIBRARIES = ','')+' '+($bn[$row+3] -replace '^  LINK_PATH = ','')
  foreach($lib in ($libs -split '\s+')){if($lib){$lines.Add($lib)}}
  $rsp=Join-Path $q ("link-"+$which+".rsp")
  [IO.File]::WriteAllLines($rsp,$lines,[Text.UTF8Encoding]::new($false))
  & $cc ('@'+$rsp) -o (Join-Path $q ("clue-"+$which+".exe")); Check-Native
 }
}finally{Pop-Location}
Write-Output ("QA executables (private, do not distribute): "+$q)
