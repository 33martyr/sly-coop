param(
 [Parameter(Mandatory=$true)][string]$Cxx,
 [Parameter(Mandatory=$true)][string]$OutDir
)
$ErrorActionPreference='Stop'
$Out=[IO.Path]::GetFullPath($OutDir)
if(Test-Path -LiteralPath $Out){throw 'Use a new empty QA output path.'}
& node (Join-Path $PSScriptRoot 'stage-transport.mjs') $Out
if($LASTEXITCODE -ne 0){throw 'Transport staging failed.'}
$exe=Join-Path $Out 'session-bus-test.exe'
& $Cxx '-std=c++20' '-O2' '-static' '-Wall' '-Wextra' '-Werror' "-I$PSScriptRoot" "-I$Out" (Join-Path $PSScriptRoot 'test.cpp') (Join-Path $Out 'net_transport.cpp') '-lws2_32' '-o' $exe
if($LASTEXITCODE -ne 0){throw 'Compilation failed.'}
& $exe
if($LASTEXITCODE -ne 0){throw 'Loopback fixture failed.'}
$root=(Get-Item -LiteralPath (Join-Path $PSScriptRoot '..\..')).FullName
$bridge=Join-Path $Out 'bridge-test.exe'
& $Cxx '-std=c++20' '-O2' '-static' '-Wall' '-Wextra' '-Werror' "-I$PSScriptRoot" "-I$Out" "-I$root\include" (Join-Path $PSScriptRoot 'bridge_test.cpp') (Join-Path $Out 'net_transport.cpp') (Join-Path $root 'src\coop_state.cpp') '-lws2_32' '-o' $bridge
if($LASTEXITCODE -ne 0){throw 'Bridge compilation failed.'}
& $bridge
if($LASTEXITCODE -ne 0){throw 'Bridge loopback failed.'}
Write-Output 'Source-only regression passed; no Sly 2 game process or installed data used.'
