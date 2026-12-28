param(
 [Parameter(Mandatory=$true)][string]$Cxx,
 [Parameter(Mandatory=$true)][string]$OutDir,
 [string]$SafeHouseSource=''
)
$ErrorActionPreference='Stop'
$root=(Get-Item -LiteralPath (Join-Path $PSScriptRoot '..\..')).FullName
$out=[IO.Path]::GetFullPath($OutDir)
if(Test-Path -LiteralPath $out){throw 'Use a new empty temporary output directory.'}
[IO.Directory]::CreateDirectory($out)|Out-Null
$transport=Join-Path $out 'transport'
& node (Join-Path $root 'tools\session-bus-v05469\stage-transport.mjs') $transport
if($LASTEXITCODE -ne 0){throw 'Transport stage failed'}
& $Cxx -std=c++20 -Wall -Wextra -Werror -O2 "-I$transport" "-I$root\include" "$PSScriptRoot\test.cpp" "$transport\net_transport.cpp" "$root\src\coop_state.cpp" -lws2_32 -o "$out\r10bus-test.exe"
if($LASTEXITCODE -ne 0){throw 'Compile failed'}
& "$out\r10bus-test.exe" 30000
if($LASTEXITCODE -ne 0){throw 'R10 runtime fixture failed'}
if($SafeHouseSource){
 $up=(Get-Item -LiteralPath $SafeHouseSource).FullName
 if(!(Test-Path -LiteralPath (Join-Path $up 'Sly2-Release\bsp.cpp'))){throw 'Expected public pinned SafeHouse source checkout, not installed game.'}
 & $Cxx -std=c++20 -O2 "-I$transport" "-I$root\include" -iquote "$up\Sly2-Release" "-I$up\Libraries\include" -iquote "$up\platform" -iquote "$up\platform\render" -c "$PSScriptRoot\native_compile.cpp" -o "$out\native-runtime-r10bus.obj"
 if($LASTEXITCODE -ne 0){throw 'Native compile failed'}
}
'R10 independent tests passed; no game launched.'
